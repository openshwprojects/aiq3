/*
===========================================================================
Copyright (C) 1999-2010 id Software LLC, a ZeniMax Media company.

cg_camera.c -- RTCW .camera spline parser, arc-length velocity integrator,
camera event dispatcher, and cutscene camera lifecycle.
===========================================================================
*/

#include "cg_local.h"
#include "cg_camera.h"

#define MAX_CAM_CONTROL_POINTS	128
#define MAX_CAM_SPLINE_POINTS	4608
#define MAX_CAM_TARGETS			4
#define MAX_CAM_EVENTS			32
#define MAX_CAM_VELOCITIES		512

typedef enum {
	CAM_POS_FIXED = 0,
	CAM_POS_INTERPOLATED = 1,
	CAM_POS_SPLINE = 2
} cgCamPosType_t;

typedef enum {
	CAM_EVENT_NA = 0,
	CAM_EVENT_WAIT = 1,
	CAM_EVENT_TARGETWAIT = 2,
	CAM_EVENT_SPEED = 3,
	CAM_EVENT_TARGET = 4,
	CAM_EVENT_SNAPTARGET = 5,
	CAM_EVENT_FOV = 6,
	CAM_EVENT_CMD = 7,
	CAM_EVENT_TRIGGER = 8,
	CAM_EVENT_STOP = 9,
	CAM_EVENT_CAMERA = 10,
	CAM_EVENT_FADEOUT = 11,
	CAM_EVENT_FADEIN = 12,
	CAM_EVENT_FEATHER = 13
} cgCamEventType_t;

typedef struct {
	int		startTime;
	int		duration;
	float	speed;
} cgCamVelocity_t;

typedef struct {
	cgCamPosType_t	type;
	char			name[MAX_QPATH];
	int				startTime;
	int				durationMs;
	int				lastTime;
	float			baseVelocity;
	float			distSoFar;
	float			granularity;

	vec3_t			startPos;
	vec3_t			endPos;

	int				numControl;
	vec3_t			controlPoints[MAX_CAM_CONTROL_POINTS];

	qboolean		splineBuilt;
	int				numSpline;
	int				searchSegment;
	vec3_t			splinePoints[MAX_CAM_SPLINE_POINTS];
	float			cumDist[MAX_CAM_SPLINE_POINTS];

	int				numVelocities;
	cgCamVelocity_t	velocities[MAX_CAM_VELOCITIES];
} cgCamPos_t;

typedef struct {
	cgCamEventType_t	type;
	char				param[MAX_QPATH];
	int					timeMs;
	qboolean			triggered;
} cgCamEvent_t;

typedef struct {
	float	baseFov;
	float	fov;
	float	startFov;
	float	endFov;
	int		startTime;
	float	lengthMs;
} cgCamFov_t;

typedef struct {
	qboolean		loaded;
	qboolean		running;
	float			baseTimeSec;
	float			totalTimeSec;
	int				startTime;
	int				activeTarget;

	cgCamPos_t		cameraPos;
	int				numTargets;
	cgCamPos_t		targets[MAX_CAM_TARGETS];

	int				numEvents;
	cgCamEvent_t	events[MAX_CAM_EVENTS];

	cgCamFov_t		fov;
} cgCameraDef_t;

static cgCameraDef_t	s_activeCam;
static char				s_camFileBuf[32768];

/*
=================
CG_SetScreenFade
=================
*/
void CG_SetScreenFade( float targetAlpha, int startTime, int duration ) {
	if ( targetAlpha < 0.0f ) {
		targetAlpha = 0.0f;
	} else if ( targetAlpha > 1.0f ) {
		targetAlpha = 1.0f;
	}

	if ( duration <= 0 || startTime + duration <= cg.time ) {
		cg.screenFadeCurrentAlpha = targetAlpha;
		cg.screenFadeStartAlpha = targetAlpha;
		cg.screenFadeTargetAlpha = targetAlpha;
		cg.screenFadeStartTime = startTime;
		cg.screenFadeDuration = 0;
		return;
	}

	cg.screenFadeStartAlpha = cg.screenFadeCurrentAlpha;
	cg.screenFadeTargetAlpha = targetAlpha;
	cg.screenFadeStartTime = startTime;
	cg.screenFadeDuration = duration;
}

static float CG_CalcSplineBasis( int step, float t ) {
	float t2 = t * t;
	float t3 = t2 * t;

	switch ( step ) {
	case 0: {
		float inv = 1.0f - t;
		return ( inv * inv * inv ) / 6.0f;
	}
	case 1:
		return ( 3.0f * t3 - 6.0f * t2 + 4.0f ) / 6.0f;
	case 2:
		return ( -3.0f * t3 + 3.0f * t2 + 3.0f * t + 1.0f ) / 6.0f;
	case 3:
		return t3 / 6.0f;
	default:
		return 0.0f;
	}
}

static void CG_CamPosInit( cgCamPos_t *pos, cgCamPosType_t type ) {
	memset( pos, 0, sizeof( *pos ) );
	pos->type = type;
	pos->granularity = 0.025f;
}

static void CG_CamPosAddVelocity( cgCamPos_t *pos, int startMs, int durMs, float speed ) {
	cgCamVelocity_t *v;

	if ( pos->numVelocities >= MAX_CAM_VELOCITIES ) {
		return;
	}
	v = &pos->velocities[pos->numVelocities++];
	v->startTime = startMs;
	v->duration = durMs;
	v->speed = speed;
}

static float CG_CamPosGetVelocity( const cgCamPos_t *pos, int time ) {
	int check = time - pos->startTime;
	int i;

	for ( i = 0; i < pos->numVelocities; i++ ) {
		if ( check >= pos->velocities[i].startTime &&
			 check <= pos->velocities[i].startTime + pos->velocities[i].duration ) {
			return pos->velocities[i].speed;
		}
	}
	return pos->baseVelocity;
}

static void CG_CamPosBuildSpline( cgCamPos_t *pos ) {
	int i, j;
	float tension, gran;

	pos->numSpline = 0;
	pos->searchSegment = 1;
	pos->splineBuilt = qtrue;

	if ( pos->numControl <= 0 ) {
		VectorClear( pos->splinePoints[0] );
		pos->cumDist[0] = 0.0f;
		pos->numSpline = 1;
		return;
	}

	if ( pos->numControl < 4 ) {
		for ( i = 0; i < pos->numControl && pos->numSpline < MAX_CAM_SPLINE_POINTS; i++ ) {
			VectorCopy( pos->controlPoints[i], pos->splinePoints[pos->numSpline] );
			if ( pos->numSpline == 0 ) {
				pos->cumDist[0] = 0.0f;
			} else {
				pos->cumDist[pos->numSpline] = pos->cumDist[pos->numSpline - 1]
					+ Distance( pos->splinePoints[pos->numSpline - 1], pos->splinePoints[pos->numSpline] );
			}
			pos->numSpline++;
		}
		return;
	}

	gran = ( pos->granularity > 0.002f ) ? pos->granularity : 0.025f;
	for ( i = 3; i < pos->numControl; i++ ) {
		for ( tension = 0.0f; tension < 1.001f; tension += gran ) {
			vec3_t pt;
			if ( pos->numSpline >= MAX_CAM_SPLINE_POINTS ) {
				break;
			}
			VectorClear( pt );
			for ( j = 0; j < 4; j++ ) {
				float b = CG_CalcSplineBasis( j, tension );
				pt[0] += pos->controlPoints[i - ( 3 - j )][0] * b;
				pt[1] += pos->controlPoints[i - ( 3 - j )][1] * b;
				pt[2] += pos->controlPoints[i - ( 3 - j )][2] * b;
			}
			VectorCopy( pt, pos->splinePoints[pos->numSpline] );
			if ( pos->numSpline == 0 ) {
				pos->cumDist[0] = 0.0f;
			} else {
				pos->cumDist[pos->numSpline] = pos->cumDist[pos->numSpline - 1]
					+ Distance( pos->splinePoints[pos->numSpline - 1], pt );
			}
			pos->numSpline++;
		}
	}
}

static float CG_CamPosTotalDistance( cgCamPos_t *pos ) {
	if ( pos->type == CAM_POS_FIXED ) {
		return 0.0f;
	}
	if ( pos->type == CAM_POS_INTERPOLATED ) {
		return Distance( pos->startPos, pos->endPos );
	}
	if ( !pos->splineBuilt ) {
		CG_CamPosBuildSpline( pos );
	}
	return ( pos->numSpline > 0 ) ? pos->cumDist[pos->numSpline - 1] : 0.0f;
}

static void CG_CamPosStart( cgCamPos_t *pos, int time ) {
	float dist;

	pos->startTime = time;
	pos->lastTime = time;
	pos->distSoFar = 0.0f;
	pos->searchSegment = 1;

	if ( pos->type == CAM_POS_SPLINE && !pos->splineBuilt ) {
		CG_CamPosBuildSpline( pos );
	}

	dist = CG_CamPosTotalDistance( pos );
	if ( pos->durationMs > 0 ) {
		pos->baseVelocity = dist / ( (float)pos->durationMs * 0.001f );
	}
}

static void CG_CamPosEvaluate( cgCamPos_t *pos, int time, vec3_t outPos ) {
	float dtSec, vel, dist, pct;

	if ( pos->type == CAM_POS_FIXED ) {
		VectorCopy( pos->startPos, outPos );
		return;
	}

	dtSec = (float)( time - pos->lastTime ) * 0.001f;
	if ( dtSec < 0.0f ) {
		dtSec = 0.0f;
	}
	pos->lastTime = time;

	vel = CG_CamPosGetVelocity( pos, time );
	pos->distSoFar += dtSec * vel;

	if ( pos->type == CAM_POS_INTERPOLATED ) {
		dist = Distance( pos->startPos, pos->endPos );
		pct = ( dist > 0.0001f ) ? ( pos->distSoFar / dist ) : 1.0f;
		pct = Com_Clamp( 0.0f, 1.0f, pct );
		outPos[0] = pos->startPos[0] * ( 1.0f - pct ) + pos->endPos[0] * pct;
		outPos[1] = pos->startPos[1] * ( 1.0f - pct ) + pos->endPos[1] * pct;
		outPos[2] = pos->startPos[2] * ( 1.0f - pct ) + pos->endPos[2] * pct;
		return;
	}

	if ( !pos->splineBuilt ) {
		CG_CamPosBuildSpline( pos );
	}
	if ( pos->numSpline <= 1 ) {
		VectorCopy( pos->splinePoints[0], outPos );
		return;
	}

	dist = pos->cumDist[pos->numSpline - 1];
	if ( dist <= 0.0001f || pos->distSoFar >= dist ) {
		VectorCopy( pos->splinePoints[pos->numSpline - 1], outPos );
		return;
	}
	if ( pos->distSoFar <= 0.0f ) {
		VectorCopy( pos->splinePoints[0], outPos );
		return;
	}

	if ( pos->searchSegment < 1 || pos->searchSegment >= pos->numSpline ||
		 pos->cumDist[pos->searchSegment - 1] > pos->distSoFar ) {
		pos->searchSegment = 1;
	}
	while ( pos->searchSegment < pos->numSpline - 1 &&
			pos->cumDist[pos->searchSegment] < pos->distSoFar ) {
		pos->searchSegment++;
	}

	{
		int seg = pos->searchSegment;
		float dLo = pos->cumDist[seg - 1];
		float dHi = pos->cumDist[seg];
		float segLen = dHi - dLo;
		float f = ( segLen > 0.0001f ) ? ( ( pos->distSoFar - dLo ) / segLen ) : 0.0f;
		f = Com_Clamp( 0.0f, 1.0f, f );
		outPos[0] = pos->splinePoints[seg - 1][0] * ( 1.0f - f ) + pos->splinePoints[seg][0] * f;
		outPos[1] = pos->splinePoints[seg - 1][1] * ( 1.0f - f ) + pos->splinePoints[seg][1] * f;
		outPos[2] = pos->splinePoints[seg - 1][2] * ( 1.0f - f ) + pos->splinePoints[seg][2] * f;
	}
}

/*
=================
.camera Text Parser
=================
*/
static void CG_ParseCamVec3( char **p, vec3_t out ) {
	char *tok;

	VectorClear( out );
	tok = COM_ParseExt( p, qtrue );
	if ( strcmp( tok, "(" ) != 0 ) {
		return;
	}
	out[0] = atof( COM_ParseExt( p, qtrue ) );
	out[1] = atof( COM_ParseExt( p, qtrue ) );
	out[2] = atof( COM_ParseExt( p, qtrue ) );
	tok = COM_ParseExt( p, qtrue );
	(void)tok;
}

static void CG_SkipBracedBlock( char **p ) {
	int depth = 1;
	char *tok;

	while ( depth > 0 ) {
		tok = COM_ParseExt( p, qtrue );
		if ( !tok[0] ) {
			break;
		}
		if ( !strcmp( tok, "{" ) ) {
			depth++;
		} else if ( !strcmp( tok, "}" ) ) {
			depth--;
		}
	}
}

static void CG_ParseSplineTargetList( char **p, cgCamPos_t *pos ) {
	char *tok;

	tok = COM_ParseExt( p, qtrue );
	if ( strcmp( tok, "{" ) != 0 ) {
		return;
	}

	while ( 1 ) {
		tok = COM_ParseExt( p, qtrue );
		if ( !tok[0] || !strcmp( tok, "}" ) ) {
			break;
		}
		if ( !strcmp( tok, "(" ) ) {
			vec3_t pt;
			pt[0] = atof( COM_ParseExt( p, qtrue ) );
			pt[1] = atof( COM_ParseExt( p, qtrue ) );
			pt[2] = atof( COM_ParseExt( p, qtrue ) );
			COM_ParseExt( p, qtrue ); /* ')' */
			if ( pos->numControl < MAX_CAM_CONTROL_POINTS ) {
				VectorCopy( pt, pos->controlPoints[pos->numControl++] );
			}
		} else if ( !Q_stricmp( tok, "granularity" ) ) {
			pos->granularity = atof( COM_ParseExt( p, qfalse ) );
		} else if ( !Q_stricmp( tok, "name" ) ) {
			Q_strncpyz( pos->name, COM_ParseExt( p, qfalse ), sizeof( pos->name ) );
		} else {
			SkipRestOfLine( p );
		}
	}
}

static void CG_ParseCamPosBlock( char **p, cgCamPos_t *pos, cgCamPosType_t type ) {
	char *tok;

	CG_CamPosInit( pos, type );
	tok = COM_ParseExt( p, qtrue );
	if ( strcmp( tok, "{" ) != 0 ) {
		return;
	}

	while ( 1 ) {
		tok = COM_ParseExt( p, qtrue );
		if ( !tok[0] || !strcmp( tok, "}" ) ) {
			break;
		}
		if ( !strcmp( tok, "(" ) ) {
			/* Editor brush epair inside camera block: skip to closing ')' */
			while ( tok[0] && strcmp( tok, ")" ) != 0 ) {
				tok = COM_ParseExt( p, qtrue );
			}
			continue;
		}
		if ( !Q_stricmp( tok, "time" ) ) {
			pos->durationMs = atoi( COM_ParseExt( p, qfalse ) );
		} else if ( !Q_stricmp( tok, "type" ) ) {
			COM_ParseExt( p, qfalse );
		} else if ( !Q_stricmp( tok, "name" ) ) {
			Q_strncpyz( pos->name, COM_ParseExt( p, qfalse ), sizeof( pos->name ) );
		} else if ( !Q_stricmp( tok, "baseVelocity" ) ) {
			pos->baseVelocity = atof( COM_ParseExt( p, qfalse ) );
		} else if ( !Q_stricmp( tok, "velocity" ) ) {
			int vStart = atoi( COM_ParseExt( p, qfalse ) );
			int vDur = atoi( COM_ParseExt( p, qfalse ) );
			float vSpd = atof( COM_ParseExt( p, qfalse ) );
			CG_CamPosAddVelocity( pos, vStart, vDur, vSpd );
		} else if ( !Q_stricmp( tok, "pos" ) || !Q_stricmp( tok, "startPos" ) ) {
			CG_ParseCamVec3( p, pos->startPos );
		} else if ( !Q_stricmp( tok, "endPos" ) ) {
			CG_ParseCamVec3( p, pos->endPos );
		} else if ( !Q_stricmp( tok, "target" ) ) {
			CG_ParseSplineTargetList( p, pos );
		} else if ( !strcmp( tok, "{" ) ) {
			CG_SkipBracedBlock( p );
		} else {
			SkipRestOfLine( p );
		}
	}
}

static void CG_ParseCamEventBlock( char **p, cgCameraDef_t *cam ) {
	char *tok;
	cgCamEvent_t ev;

	memset( &ev, 0, sizeof( ev ) );
	tok = COM_ParseExt( p, qtrue );
	if ( strcmp( tok, "{" ) != 0 ) {
		return;
	}

	while ( 1 ) {
		tok = COM_ParseExt( p, qtrue );
		if ( !tok[0] || !strcmp( tok, "}" ) ) {
			break;
		}
		if ( !Q_stricmp( tok, "type" ) ) {
			ev.type = (cgCamEventType_t)atoi( COM_ParseExt( p, qfalse ) );
		} else if ( !Q_stricmp( tok, "param" ) ) {
			Q_strncpyz( ev.param, COM_ParseExt( p, qfalse ), sizeof( ev.param ) );
		} else if ( !Q_stricmp( tok, "time" ) ) {
			ev.timeMs = atoi( COM_ParseExt( p, qfalse ) );
		} else if ( !strcmp( tok, "{" ) ) {
			CG_SkipBracedBlock( p );
		} else {
			SkipRestOfLine( p );
		}
	}

	if ( cam->numEvents < MAX_CAM_EVENTS ) {
		cam->events[cam->numEvents++] = ev;
	}
}

static void CG_ParseCamFovBlock( char **p, cgCamFov_t *fov ) {
	char *tok;

	tok = COM_ParseExt( p, qtrue );
	if ( strcmp( tok, "{" ) != 0 ) {
		return;
	}

	while ( 1 ) {
		tok = COM_ParseExt( p, qtrue );
		if ( !tok[0] || !strcmp( tok, "}" ) ) {
			break;
		}
		if ( !Q_stricmp( tok, "fov" ) ) {
			fov->baseFov = atof( COM_ParseExt( p, qfalse ) );
			fov->fov = fov->baseFov;
		} else if ( !Q_stricmp( tok, "startFOV" ) ) {
			fov->startFov = atof( COM_ParseExt( p, qfalse ) );
		} else if ( !Q_stricmp( tok, "endFOV" ) ) {
			fov->endFov = atof( COM_ParseExt( p, qfalse ) );
		} else if ( !Q_stricmp( tok, "time" ) ) {
			COM_ParseExt( p, qfalse );
		} else {
			SkipRestOfLine( p );
		}
	}
}

static int CG_FindCameraTargetByName( const cgCameraDef_t *cam, const char *name ) {
	int i;

	if ( !name || !name[0] ) {
		return 0;
	}
	for ( i = 0; i < cam->numTargets; i++ ) {
		if ( !Q_stricmp( name, cam->targets[i].name ) ) {
			return i;
		}
	}
	return 0;
}

static qboolean CG_LoadCameraFile( const char *qpath, cgCameraDef_t *cam ) {
	fileHandle_t f;
	int len;
	char *p, *tok;

	memset( cam, 0, sizeof( *cam ) );
	cam->baseTimeSec = 30.0f;
	cam->fov.baseFov = 90.0f;
	cam->fov.fov = 90.0f;
	CG_CamPosInit( &cam->cameraPos, CAM_POS_FIXED );

	len = trap_FS_FOpenFile( qpath, &f, FS_READ );
	if ( len <= 0 || !f ) {
		if ( f ) {
			trap_FS_FCloseFile( f );
		}
		return qfalse;
	}
	if ( len >= (int)sizeof( s_camFileBuf ) ) {
		len = (int)sizeof( s_camFileBuf ) - 1;
	}
	trap_FS_Read( s_camFileBuf, len, f );
	s_camFileBuf[len] = '\0';
	trap_FS_FCloseFile( f );

	p = s_camFileBuf;
	tok = COM_ParseExt( &p, qtrue );
	if ( !Q_stricmp( tok, "cameraPathDef" ) ) {
		tok = COM_ParseExt( &p, qtrue ); /* '{' */
	}

	while ( 1 ) {
		tok = COM_ParseExt( &p, qtrue );
		if ( !tok[0] || !strcmp( tok, "}" ) ) {
			break;
		}
		if ( !Q_stricmp( tok, "time" ) ) {
			cam->baseTimeSec = atof( COM_ParseExt( &p, qfalse ) );
		} else if ( !Q_stricmp( tok, "camera_fixed" ) ) {
			CG_ParseCamPosBlock( &p, &cam->cameraPos, CAM_POS_FIXED );
		} else if ( !Q_stricmp( tok, "camera_interpolated" ) ) {
			CG_ParseCamPosBlock( &p, &cam->cameraPos, CAM_POS_INTERPOLATED );
		} else if ( !Q_stricmp( tok, "camera_spline" ) ) {
			CG_ParseCamPosBlock( &p, &cam->cameraPos, CAM_POS_SPLINE );
		} else if ( !Q_stricmp( tok, "target_fixed" ) ) {
			if ( cam->numTargets < MAX_CAM_TARGETS ) {
				CG_ParseCamPosBlock( &p, &cam->targets[cam->numTargets++], CAM_POS_FIXED );
			} else {
				tok = COM_ParseExt( &p, qtrue );
				if ( !strcmp( tok, "{" ) ) CG_SkipBracedBlock( &p );
			}
		} else if ( !Q_stricmp( tok, "target_interpolated" ) ) {
			if ( cam->numTargets < MAX_CAM_TARGETS ) {
				CG_ParseCamPosBlock( &p, &cam->targets[cam->numTargets++], CAM_POS_INTERPOLATED );
			} else {
				tok = COM_ParseExt( &p, qtrue );
				if ( !strcmp( tok, "{" ) ) CG_SkipBracedBlock( &p );
			}
		} else if ( !Q_stricmp( tok, "target_spline" ) ) {
			if ( cam->numTargets < MAX_CAM_TARGETS ) {
				CG_ParseCamPosBlock( &p, &cam->targets[cam->numTargets++], CAM_POS_SPLINE );
			} else {
				tok = COM_ParseExt( &p, qtrue );
				if ( !strcmp( tok, "{" ) ) CG_SkipBracedBlock( &p );
			}
		} else if ( !Q_stricmp( tok, "event" ) ) {
			CG_ParseCamEventBlock( &p, cam );
		} else if ( !Q_stricmp( tok, "fov" ) ) {
			CG_ParseCamFovBlock( &p, &cam->fov );
		} else if ( !strcmp( tok, "{" ) ) {
			CG_SkipBracedBlock( &p );
		} else {
			SkipRestOfLine( &p );
		}
	}

	cam->loaded = qtrue;
	return qtrue;
}

static void CG_BuildAndStartCamera( cgCameraDef_t *cam, int startTime ) {
	int i;
	int targetEvents[MAX_CAM_EVENTS];
	int numTargetEvents = 0;
	float extraWaitSec = 0.0f;

	cam->totalTimeSec = cam->baseTimeSec;
	cam->cameraPos.numVelocities = 0;
	cam->cameraPos.durationMs = (int)( cam->totalTimeSec * 1000.0f );
	CG_CamPosStart( &cam->cameraPos, startTime );

	for ( i = 0; i < cam->numEvents; i++ ) {
		cgCamEvent_t *ev = &cam->events[i];
		ev->triggered = qfalse;

		if ( ev->type == CAM_EVENT_TARGET ) {
			targetEvents[numTargetEvents++] = i;
		} else if ( ev->type == CAM_EVENT_FEATHER ) {
			int tMs = 0;
			int loopMs = 10;
			float baseVel = cam->cameraPos.baseVelocity;
			float stepGoal = baseVel / ( 1000.0f / (float)loopMs );
			float spd = 0.0f;
			int endStart, endLimit;

			while ( tMs <= 1000 ) {
				CG_CamPosAddVelocity( &cam->cameraPos, tMs, loopMs, spd );
				spd += stepGoal;
				if ( spd > baseVel ) {
					spd = baseVel;
				}
				tMs += loopMs;
			}

			endStart = (int)( cam->totalTimeSec * 1000.0f ) - 1000;
			if ( endStart < 0 ) {
				endStart = 0;
			}
			endLimit = endStart + 1000;
			spd = baseVel;
			while ( endStart < endLimit ) {
				spd -= stepGoal;
				if ( spd < 0.0f ) {
					spd = 0.0f;
				}
				CG_CamPosAddVelocity( &cam->cameraPos, endStart, loopMs, spd );
				endStart += loopMs;
			}
		} else if ( ev->type == CAM_EVENT_WAIT ) {
			float waitSec = atof( ev->param );
			int waitMs = (int)( waitSec * 1000.0f );
			int rampStart = ev->timeMs - 1000;
			int loopMs = 10;
			float baseVel = cam->cameraPos.baseVelocity;
			int rampSpan;
			float step, spd;
			int resumeMs, resumeEnd;

			extraWaitSec += waitSec;
			if ( rampStart < 0 ) {
				rampStart = 0;
			}
			rampSpan = ev->timeMs - rampStart;
			step = ( rampSpan >= loopMs ) ? ( baseVel / (float)( rampSpan / loopMs ) ) : baseVel;
			spd = baseVel;
			while ( rampStart <= ev->timeMs - loopMs ) {
				CG_CamPosAddVelocity( &cam->cameraPos, rampStart, loopMs, spd );
				spd -= step;
				if ( spd < 0.0f ) {
					spd = 0.0f;
				}
				rampStart += loopMs;
			}
			CG_CamPosAddVelocity( &cam->cameraPos, ev->timeMs, waitMs, 0.0f );

			resumeMs = ev->timeMs + waitMs;
			resumeEnd = resumeMs + 1000;
			spd = 0.0f;
			while ( resumeMs <= resumeEnd ) {
				CG_CamPosAddVelocity( &cam->cameraPos, resumeMs, loopMs, spd );
				spd += step;
				if ( spd > baseVel ) {
					spd = baseVel;
				}
				resumeMs += loopMs;
			}
		}
	}

	cam->totalTimeSec += extraWaitSec;

	if ( cam->numTargets > 0 ) {
		int timeSoFar = 0;
		int totalMs = (int)( cam->totalTimeSec * 1000.0f );
		for ( i = 0; i < numTargetEvents; i++ ) {
			int tDur;
			int tIdx;
			if ( i < numTargetEvents - 1 ) {
				tDur = cam->events[targetEvents[i + 1]].timeMs - timeSoFar;
			} else {
				tDur = totalMs - timeSoFar;
			}
			tIdx = CG_FindCameraTargetByName( cam, cam->events[targetEvents[i]].param );
			cam->targets[tIdx].durationMs = tDur;
			timeSoFar += tDur;
		}

		cam->activeTarget = 0;
		if ( cam->targets[0].durationMs <= 0 ) {
			cam->targets[0].durationMs = totalMs;
		}
		CG_CamPosStart( &cam->targets[0], startTime );
	}

	cam->fov.fov = ( cam->fov.baseFov > 1.0f ) ? cam->fov.baseFov : 90.0f;
	cam->fov.startFov = cam->fov.fov;
	cam->fov.endFov = cam->fov.fov;
	cam->fov.startTime = startTime;
	cam->fov.lengthMs = 0.0f;

	cam->startTime = startTime;
	cam->running = qtrue;
}

static float CG_EvaluateCamFov( cgCamFov_t *fov, int time ) {
	if ( fov->lengthMs > 0.0f ) {
		float pct = (float)( time - fov->startTime ) / fov->lengthMs;
		pct = Com_Clamp( 0.0f, 1.0f, pct );
		fov->fov = fov->startFov + ( fov->endFov - fov->startFov ) * pct;
		if ( pct >= 1.0f ) {
			fov->lengthMs = 0.0f;
		}
	}
	return fov->fov;
}

void CG_ClearCameraState( void ) {
	memset( &s_activeCam, 0, sizeof( s_activeCam ) );
	cg.cameraMode = qfalse;
	cg.letterbox = qfalse;
}

void CG_StartCamera( const char *name, qboolean startBlack ) {
	char lname[MAX_QPATH];
	char qpath[MAX_QPATH];

	if ( !name || !name[0] ) {
		return;
	}

	COM_StripExtension( name, lname, sizeof( lname ) );
	Com_sprintf( qpath, sizeof( qpath ), "cameras/%s.camera", lname );

	if ( CG_LoadCameraFile( qpath, &s_activeCam ) ) {
		cg.cameraMode = qtrue;
		cg.letterbox = qtrue;
		trap_Cvar_Set( "cg_letterbox", "1" );
		if ( startBlack ) {
			CG_SetScreenFade( 1.0f, cg.time, 0 );
		}
		trap_SendClientCommand( "startCamera" );
		CG_BuildAndStartCamera( &s_activeCam, cg.time );
		VectorClear( cg.lastSentCamOrigin );
		cg.lastCamOriginSentTime = 0;
	} else {
		cg.cameraMode = qfalse;
		cg.letterbox = qfalse;
		trap_Cvar_Set( "cg_letterbox", "0" );
		trap_SendClientCommand( "stopCamera" );
		CG_SetScreenFade( 0.0f, cg.time, 0 );
		CG_Printf( S_COLOR_YELLOW "Unable to load camera %s\n", qpath );
	}
}

void CG_StopCamera( void ) {
	s_activeCam.running = qfalse;
	cg.cameraMode = qfalse;
	cg.letterbox = qfalse;
	trap_Cvar_Set( "cg_letterbox", "0" );
	trap_SendClientCommand( "stopCamera" );

	/* Smooth fade from black back into first-person gameplay */
	CG_SetScreenFade( 1.0f, cg.time, 0 );
	CG_SetScreenFade( 0.0f, cg.time + 150, 1200 );
}

qboolean CG_GetCameraInfo( int time, vec3_t origin, vec3_t angles, float *fov ) {
	int i;
	vec3_t targetOrg, dir;

	if ( !s_activeCam.loaded || !s_activeCam.running ) {
		return qfalse;
	}

	if ( (float)( time - s_activeCam.startTime ) * 0.001f > s_activeCam.totalTimeSec ) {
		s_activeCam.running = qfalse;
		return qfalse;
	}

	for ( i = 0; i < s_activeCam.numEvents; i++ ) {
		cgCamEvent_t *ev = &s_activeCam.events[i];
		if ( !ev->triggered && time >= s_activeCam.startTime + ev->timeMs ) {
			ev->triggered = qtrue;
			switch ( ev->type ) {
			case CAM_EVENT_TARGET:
				if ( s_activeCam.numTargets > 0 ) {
					s_activeCam.activeTarget = CG_FindCameraTargetByName( &s_activeCam, ev->param );
					CG_CamPosStart( &s_activeCam.targets[s_activeCam.activeTarget], s_activeCam.startTime + ev->timeMs );
				}
				break;
			case CAM_EVENT_FOV: {
				char *p = ev->param;
				char tok1[MAX_QPATH];
				char tok2[MAX_QPATH];
				float newFov, lenSec;
				Q_strncpyz( tok1, COM_ParseExt( &p, qfalse ), sizeof( tok1 ) );
				Q_strncpyz( tok2, COM_ParseExt( &p, qfalse ), sizeof( tok2 ) );
				newFov = tok1[0] ? atof( tok1 ) : 90.0f;
				lenSec = tok2[0] ? atof( tok2 ) : 0.0f;
				if ( newFov < 1.0f ) {
					newFov = s_activeCam.fov.baseFov > 1.0f ? s_activeCam.fov.baseFov : 90.0f;
				}
				s_activeCam.fov.startFov = CG_EvaluateCamFov( &s_activeCam.fov, time );
				s_activeCam.fov.endFov = newFov;
				s_activeCam.fov.startTime = time;
				s_activeCam.fov.lengthMs = lenSec * 1000.0f;
				if ( s_activeCam.fov.lengthMs <= 0.0f ) {
					s_activeCam.fov.fov = newFov;
				}
				break;
			}
			case CAM_EVENT_FADEIN: {
				int durMs = (int)( atof( ev->param ) * 1000.0f );
				CG_SetScreenFade( 0.0f, time, durMs );
				break;
			}
			case CAM_EVENT_FADEOUT: {
				int durMs = (int)( atof( ev->param ) * 1000.0f );
				CG_SetScreenFade( 1.0f, time, durMs );
				break;
			}
			case CAM_EVENT_CAMERA: {
				char *p = ev->param;
				char tok1[MAX_QPATH];
				char tok2[MAX_QPATH];
				const char *nextName;
				char nextPath[MAX_QPATH];
				Q_strncpyz( tok1, COM_ParseExt( &p, qfalse ), sizeof( tok1 ) );
				Q_strncpyz( tok2, COM_ParseExt( &p, qfalse ), sizeof( tok2 ) );
				nextName = tok2[0] ? tok2 : tok1;
				if ( nextName[0] ) {
					Com_sprintf( nextPath, sizeof( nextPath ), "cameras/%s.camera", nextName );
					if ( CG_LoadCameraFile( nextPath, &s_activeCam ) ) {
						CG_BuildAndStartCamera( &s_activeCam, time );
					} else {
						s_activeCam.running = qfalse;
						return qfalse;
					}
				}
				break;
			}
			case CAM_EVENT_STOP:
				s_activeCam.running = qfalse;
				return qfalse;
			default:
				break;
			}
		}
	}

	CG_CamPosEvaluate( &s_activeCam.cameraPos, time, origin );
	*fov = CG_EvaluateCamFov( &s_activeCam.fov, time );

	if ( s_activeCam.numTargets > 0 ) {
		CG_CamPosEvaluate( &s_activeCam.targets[s_activeCam.activeTarget], time, targetOrg );
		VectorSubtract( targetOrg, origin, dir );
		if ( VectorNormalize( dir ) > 0.0001f ) {
			vectoangles( dir, angles );
			angles[ROLL] = 0.0f;
		} else {
			VectorClear( angles );
		}
	} else {
		VectorClear( angles );
	}

	return qtrue;
}

void CG_Camera_f( void ) {
	char name[MAX_QPATH];

	if ( trap_Argc() < 2 ) {
		CG_Printf( "usage: cam <camera_name>\n" );
		return;
	}
	trap_Argv( 1, name, sizeof( name ) );
	CG_StartCamera( name, qfalse );
}

void CG_Fade_f( void ) {
	float alpha;
	int durationMs;

	if ( trap_Argc() < 6 ) {
		return;
	}
	alpha = atof( CG_Argv( 4 ) ) / 255.0f;
	durationMs = (int)( atof( CG_Argv( 5 ) ) * 1000.0f );
	CG_SetScreenFade( alpha, cg.time, durationMs );
}
