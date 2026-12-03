/*
===========================================================================
Copyright (C) 1999-2005 Id Software, Inc.
Copyright (C) 1999-2010 id Software LLC, a ZeniMax Media company.

This file is part of Quake III Arena / Return to Castle Wolfenstein GPL Source Code.

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
===========================================================================
*/
// cg_flamethrower.c -- RTCW Flamethrower nozzle blowtorch, fuel stream & dynamic flame chunks

#include "cg_local.h"

typedef struct flameChunk_s {
	struct flameChunk_s *nextGlobal, *prevGlobal;
	struct flameChunk_s *nextFlameChunk;
	struct flameChunk_s *nextHead, *prevHead;

	qboolean	inuse;
	qboolean	dead;
	int			ownerCent;

	int			timeStart, timeEnd;
	float		sizeStart, sizeMax;
	float		sizeRand;
	float		sizeRate;
	int			sizeTime;
	vec3_t		baseOrg;
	int			baseOrgTime;
	vec3_t		velDir;
	float		velSpeed;
	float		rollAngle;
	qboolean	ignitionOnly;
	int			blueLife;
	float		gravity;
	vec3_t		startVelDir;
	float		speedScale;

	vec3_t		org;
	float		size;
	float		lifeFrac;

	int			lastFriction, lastFrictionTake;
	vec3_t		parentFwd;
} flameChunk_t;

#define MAX_FLAME_CHUNKS		2048
static flameChunk_t	flameChunks[MAX_FLAME_CHUNKS];
static flameChunk_t	*freeFlameChunks, *activeFlameChunks, *headFlameChunks;
static qboolean		initFlameChunks = qfalse;
static int			numFlameChunksInuse = 0;

typedef struct centFlameInfo_s {
	int				lastClientFrame;
	vec3_t			lastAngles;
	vec3_t			lastOrigin;
	flameChunk_t	*lastFlameChunk;
	int				lastSoundUpdate;
	qboolean		lastFiring;
	qboolean		silent;
} centFlameInfo_t;

static centFlameInfo_t centFlameInfo[MAX_GENTITIES];

typedef struct {
	float	blowVolume;
	float	streamVolume;
} flameSoundStatus_t;

static flameSoundStatus_t centFlameStatus[MAX_GENTITIES];

static vec3_t flameChunkMins = { -4.0f, -4.0f, -4.0f };
static vec3_t flameChunkMaxs = {  4.0f,  4.0f,  4.0f };

#define FLAME_START_SIZE			1.0f
#define FLAME_START_MAX_SIZE		140.0f
#define FLAME_START_MAX_SIZE_RAND	60.0f
#define FLAME_MAX_SIZE				200.0f
#define FLAME_MIN_MAXSIZE			40.0f
#define FLAME_START_SPEED			950.0f
#define FLAME_MIN_SPEED				60.0f
#define FLAME_CHUNK_DIST			4.0f

#define FLAME_BLUE_LENGTH			230.0f
#define FLAME_BLUE_MAX_ALPHA		1.0f

#define FLAME_LENGTH				( (float)FLAMETHROWER_RANGE + 50.0f )
#define FLAME_LIFETIME				( (int)( ( FLAME_LENGTH / FLAME_START_SPEED ) * 1000.0f ) )
#define FLAME_FRICTION_PER_SEC		( 1.0f * FLAME_START_SPEED )
#define FLAME_BLUE_LIFE				( (int)( ( FLAME_BLUE_LENGTH / FLAME_START_SPEED ) * 1000.0f ) )

#define FLAME_BLUE_FADEIN_TIME(x)		( 0.2f * (float)(x) )
#define FLAME_BLUE_FADEOUT_TIME(x)		( 0.05f * (float)(x) )
#define GET_FLAME_BLUE_SIZE_SPEED(x)	( ( (float)(x) / (float)FLAME_LIFETIME ) / 1.0f )
#define GET_FLAME_SIZE_SPEED(x)			( ( (float)(x) / (float)FLAME_LIFETIME ) / 0.6f )

#define NUM_FLAME_SPRITES			45
#define NUM_NOZZLE_SPRITES			8
#define MAX_CLIPPED_FLAMES			2
#define FLAME_SOUND_RANGE			1024.0f
#define FLAME_SPRITE_START_BLUE_SCALE	0.2f

static qhandle_t	flameShaders[NUM_FLAME_SPRITES];
static qhandle_t	nozzleShaders[NUM_NOZZLE_SPRITES];
static int			numClippedFlames = 0;
static int			rotatingFlames = 1;

static struct {
	vec3_t	vright, vup;
} flameOrientation;

static flameChunk_t *CG_SpawnFlameChunk( flameChunk_t *headFlameChunk );
static void CG_FreeFlameChunk( flameChunk_t *f );
static void CG_FlameCalcOrg( flameChunk_t *f, int time, vec3_t outOrg );

static void CG_FlameProjectPointOntoVector( const vec3_t point, const vec3_t vStart, const vec3_t vEnd, vec3_t vProj ) {
	vec3_t pVec, vec;

	VectorSubtract( point, vStart, pVec );
	VectorSubtract( vEnd, vStart, vec );
	VectorNormalize( vec );
	VectorMA( vStart, DotProduct( pVec, vec ), vec, vProj );
}

static void CG_FlameLerpVec( const vec3_t oldV, const vec3_t newV, float backLerp, vec3_t outV ) {
	VectorScale( newV, ( 1.0f - backLerp ), outV );
	VectorMA( outV, backLerp, oldV, outV );
}

static void CG_FlameAdjustSpeed( flameChunk_t *f, float change ) {
	if ( !f->velSpeed && !change ) {
		return;
	}
	f->velSpeed += change;
	if ( f->velSpeed < FLAME_MIN_SPEED ) {
		f->velSpeed = FLAME_MIN_SPEED;
	}
}

void CG_ClearFlameChunks( void ) {
	int i;

	memset( flameChunks, 0, sizeof( flameChunks ) );
	memset( centFlameInfo, 0, sizeof( centFlameInfo ) );
	memset( centFlameStatus, 0, sizeof( centFlameStatus ) );

	freeFlameChunks = flameChunks;
	activeFlameChunks = NULL;
	headFlameChunks = NULL;

	for ( i = 0; i < MAX_FLAME_CHUNKS; i++ ) {
		flameChunks[i].nextGlobal = &flameChunks[i + 1];
		flameChunks[i].prevGlobal = ( i > 0 ) ? &flameChunks[i - 1] : NULL;
		flameChunks[i].inuse = qfalse;
	}
	flameChunks[MAX_FLAME_CHUNKS - 1].nextGlobal = NULL;

	initFlameChunks = qtrue;
	numFlameChunksInuse = 0;
}

void CG_InitFlameChunks( void ) {
	int		i;
	char	filename[MAX_QPATH];

	CG_ClearFlameChunks();

	for ( i = 0; i < NUM_FLAME_SPRITES; i++ ) {
		Com_sprintf( filename, sizeof( filename ), "flamethrowerFire%i", i + 1 );
		flameShaders[i] = trap_R_RegisterShader( filename );
	}
	for ( i = 0; i < NUM_NOZZLE_SPRITES; i++ ) {
		Com_sprintf( filename, sizeof( filename ), "nozzleFlame%i", i + 1 );
		nozzleShaders[i] = trap_R_RegisterShader( filename );
	}
}

void CG_EnsureFlameChunksInitialized( void ) {
	if ( !initFlameChunks ) {
		CG_InitFlameChunks();
	}
}

static flameChunk_t *CG_SpawnFlameChunk( flameChunk_t *headFlameChunk ) {
	flameChunk_t *f;

	if ( !freeFlameChunks ) {
		return NULL;
	}

	if ( headFlameChunks && headFlameChunks->dead ) {
		headFlameChunks = NULL;
	}

	f = freeFlameChunks;
	freeFlameChunks = f->nextGlobal;
	if ( freeFlameChunks ) {
		freeFlameChunks->prevGlobal = NULL;
	}

	f->nextGlobal = activeFlameChunks;
	if ( activeFlameChunks ) {
		activeFlameChunks->prevGlobal = f;
	}
	activeFlameChunks = f;
	f->prevGlobal = NULL;
	f->inuse = qtrue;
	f->dead = qfalse;

	if ( headFlameChunk ) {
		if ( headFlameChunk == headFlameChunks ) {
			headFlameChunks = headFlameChunks->nextHead;
			if ( headFlameChunks ) {
				headFlameChunks->prevHead = NULL;
			}
		} else {
			if ( headFlameChunk->nextHead ) {
				headFlameChunk->nextHead->prevHead = headFlameChunk->prevHead;
			}
			if ( headFlameChunk->prevHead ) {
				headFlameChunk->prevHead->nextHead = headFlameChunk->nextHead;
			}
		}
		headFlameChunk->prevHead = NULL;
		headFlameChunk->nextHead = NULL;
	}

	if ( headFlameChunks ) {
		headFlameChunks->prevHead = f;
	}
	f->nextHead = headFlameChunks;
	f->prevHead = NULL;
	headFlameChunks = f;

	f->nextFlameChunk = headFlameChunk;
	numFlameChunksInuse++;

	return f;
}

static void CG_FreeFlameChunk( flameChunk_t *f ) {
	if ( f->nextFlameChunk ) {
		CG_FreeFlameChunk( f->nextFlameChunk );
		f->nextFlameChunk = NULL;
	}

	f->inuse = qfalse;
	f->dead = qfalse;
	if ( f->nextGlobal ) {
		f->nextGlobal->prevGlobal = f->prevGlobal;
	}
	if ( f->prevGlobal ) {
		f->prevGlobal->nextGlobal = f->nextGlobal;
	}
	if ( f == activeFlameChunks ) {
		activeFlameChunks = f->nextGlobal;
	}

	if ( f == headFlameChunks ) {
		headFlameChunks = f->nextHead;
	}
	if ( f->nextHead ) {
		f->nextHead->prevHead = f->prevHead;
	}
	if ( f->prevHead ) {
		f->prevHead->nextHead = f->nextHead;
	}
	f->nextHead = NULL;
	f->prevHead = NULL;

	f->prevGlobal = NULL;
	f->nextGlobal = freeFlameChunks;
	if ( freeFlameChunks ) {
		freeFlameChunks->prevGlobal = f;
	}
	freeFlameChunks = f;

	numFlameChunksInuse--;
}

static void CG_MergeFlameChunks( flameChunk_t *f1, flameChunk_t *f2 ) {
	if ( f1->nextFlameChunk != f2 ) {
		return;
	}

	f1->nextFlameChunk = f2->nextFlameChunk;
	f2->nextFlameChunk = NULL;

	VectorCopy( f2->velDir, f1->velDir );
	VectorCopy( f2->baseOrg, f1->baseOrg );
	f1->baseOrgTime = f2->baseOrgTime;
	f1->velSpeed = f2->velSpeed;
	f1->sizeMax = f2->sizeMax;
	f1->size = f2->size;
	f1->timeStart = f2->timeStart;
	f1->timeEnd = f2->timeEnd;

	CG_FreeFlameChunk( f2 );
}

static void CG_FlameCalcOrg( flameChunk_t *f, int time, vec3_t outOrg ) {
	float dt = (float)( time - f->baseOrgTime ) * 0.001f;
	float gt = (float)( time - f->timeStart ) * 0.001f;

	VectorMA( f->baseOrg, f->velSpeed * dt, f->velDir, outOrg );
	outOrg[2] -= f->gravity * gt * gt;
}

static void CG_AdjustFlameSize( flameChunk_t *f, int t ) {
	if ( f->size < f->sizeMax ) {
		if ( ( t - f->timeStart ) < f->blueLife ) {
			f->sizeRate = GET_FLAME_BLUE_SIZE_SPEED( FLAME_START_MAX_SIZE );
		} else {
			f->sizeRate = GET_FLAME_SIZE_SPEED( f->sizeMax );
		}

		f->size += f->sizeRate * (float)( t - f->sizeTime );
		if ( f->size > f->sizeMax ) {
			f->size = f->sizeMax;
		}
	}
	f->sizeTime = t;
}

static void CG_MoveFlameChunk( flameChunk_t *f, int t ) {
	vec3_t	newOrigin, sOrg;
	trace_t	trace;
	float	dot;

	if ( f->velSpeed > 1.0f && f->lastFrictionTake < t - 50 ) {
		CG_FlameAdjustSpeed( f, -( (float)( t - f->lastFrictionTake ) * 0.001f ) * FLAME_FRICTION_PER_SEC );
		f->lastFrictionTake = t;
	}

	VectorCopy( f->baseOrg, sOrg );
	while ( f->velSpeed > 1.0f && ( ( t - f->baseOrgTime ) > 20 ) ) {
		CG_FlameCalcOrg( f, t, newOrigin );

		CG_Trace( &trace, sOrg, flameChunkMins, flameChunkMaxs, newOrigin, f->ownerCent, MASK_SHOT );

		if ( trace.startsolid ) {
			if ( f->lifeFrac < 0.4f ) {
				trace.fraction = 1.0f;
			} else {
				f->velSpeed = 0.0f;
				break;
			}
		}

		if ( trace.surfaceFlags & SURF_NOIMPACT ) {
			break;
		}

		VectorCopy( trace.endpos, f->baseOrg );
		f->baseOrgTime += (int)( (float)( t - f->baseOrgTime ) * trace.fraction );

		if ( trace.fraction == 1.0f ) {
			if ( cg.snap && ( f->ownerCent != cg.snap->ps.clientNum ) &&
				 !( cg.snap->ps.eFlags & EF_DEAD ) &&
				 Distance( newOrigin, cg.snap->ps.origin ) < 32.0f ) {
				VectorNegate( f->velDir, trace.plane.normal );
			} else {
				break;
			}
		}

		// Scorch wall/floor surfaces lightly where active flame stream washes against geometry
		if ( !f->ignitionOnly && cgs.media.burnMarkShader && trace.entityNum == ENTITYNUM_WORLD && !( rand() & 7 ) ) {
			CG_ImpactMark( cgs.media.burnMarkShader, trace.endpos, trace.plane.normal,
				random() * 360.0f, 1.0f, 1.0f, 1.0f, 0.65f, qfalse, 18.0f + random() * 14.0f, qfalse );
		}

		dot = DotProduct( f->velDir, trace.plane.normal );
		VectorMA( f->velDir, -1.3f * dot, trace.plane.normal, f->velDir );
		VectorNormalize( f->velDir );

		f->velSpeed *= 0.5f * ( 0.25f + 0.75f * ( ( dot + 1.0f ) * 0.5f ) );
		if ( f->velSpeed > 20.0f ) {
			f->velSpeed = 20.0f;
		}
		VectorCopy( f->velDir, f->parentFwd );
		VectorCopy( f->baseOrg, sOrg );
	}

	CG_FlameCalcOrg( f, t, f->org );
}

void CG_FireFlameChunks( centity_t *cent, vec3_t origin, vec3_t angles, float speedScale, qboolean firing, int flags ) {
	centFlameInfo_t	*centInfo;
	flameChunk_t	*f, *of;
	vec3_t			lastFwd, thisFwd, fwd;
	vec3_t			lastUp, thisUp, up;
	vec3_t			lastRight, thisRight, right;
	vec3_t			thisOrg, lastOrg, org;
	float			timeInc, backLerp, fracInc, ft;
	int				t, flameLife, ownerNum;
	trace_t			trace;
	vec3_t			parentFwd;
#define MAX_CHUNKS_PER_CALL 30

	if ( !initFlameChunks ) {
		return;
	}

	ownerNum = ( cent == &cg.predictedPlayerEntity && cg.snap ) ? cg.snap->ps.clientNum : cent->currentState.number;
	if ( ownerNum < 0 || ownerNum >= MAX_GENTITIES ) {
		return;
	}

	centInfo = &centFlameInfo[ownerNum];

	if ( flags & 2 ) {
		centInfo->silent = qtrue;
	}

	if ( CG_PointContents( origin, ownerNum ) & ( CONTENTS_WATER | CONTENTS_SLIME | CONTENTS_LAVA ) ) {
		return;
	}

	// Play ignition whoosh on transition from idle pilot to active flame stream
	if ( firing && !centInfo->lastFiring && !centInfo->silent && cgs.media.flameStartSound ) {
		trap_S_StartSound( NULL, ownerNum, CHAN_WEAPON, cgs.media.flameStartSound );
	}

	if ( cg.snap && ownerNum != cg.snap->ps.clientNum ) {
		if ( flags & 1 ) {
			AngleVectors( angles, parentFwd, NULL, NULL );
		} else {
			AngleVectors( cent->currentState.angles, parentFwd, NULL, NULL );
		}
	} else {
		AngleVectors( angles, parentFwd, NULL, NULL );
	}

	AngleVectors( angles, thisFwd, thisRight, thisUp );
	VectorCopy( origin, thisOrg );

	if ( centInfo->lastClientFrame > 0 && ( cg.clientFrame - centInfo->lastClientFrame <= 1 ) &&
		 centInfo->lastFlameChunk && centInfo->lastFiring == firing ) {
		AngleVectors( centInfo->lastAngles, lastFwd, lastRight, lastUp );
		VectorCopy( centInfo->lastOrigin, lastOrg );
		centInfo->lastFiring = firing;

		flameLife = (int)( (float)FLAME_LIFETIME * ( 1.0f / ( 0.5f + 0.5f * speedScale ) ) );
		of = centInfo->lastFlameChunk;
		timeInc = 1000.0f * ( firing ? 1.0f : 0.5f ) * ( FLAME_CHUNK_DIST / ( FLAME_START_SPEED * speedScale ) );
		ft = (float)of->timeStart;
		if ( timeInc <= 0.1f ) {
			timeInc = 1.0f;
		}
		if ( ( ( (float)cg.time - ft ) / timeInc ) > (float)MAX_CHUNKS_PER_CALL ) {
			timeInc = ( (float)cg.time - ft ) / (float)MAX_CHUNKS_PER_CALL;
		}
		ft += timeInc;
		t = (int)ft;
		if ( cg.time > of->timeStart ) {
			fracInc = timeInc / (float)( cg.time - of->timeStart );
		} else {
			fracInc = 1.0f;
		}
		backLerp = 1.0f - fracInc;

		while ( t <= cg.time ) {
			CG_FlameLerpVec( lastOrg, thisOrg, backLerp, org );

			CG_Trace( &trace, org, flameChunkMins, flameChunkMaxs, org, ownerNum, MASK_SHOT );
			if ( trace.startsolid && trace.entityNum >= cgs.maxclients ) {
				centInfo->lastFlameChunk = NULL;
				return;
			}

			f = CG_SpawnFlameChunk( of );
			if ( !f ) {
				return;
			}

			CG_FlameLerpVec( lastFwd, thisFwd, backLerp, fwd );
			VectorNormalize( fwd );
			CG_FlameLerpVec( lastRight, thisRight, backLerp, right );
			VectorNormalize( right );
			CG_FlameLerpVec( lastUp, thisUp, backLerp, up );
			VectorNormalize( up );

			f->timeStart = t;
			f->timeEnd = t + flameLife;
			f->sizeStart = f->size = FLAME_START_SIZE * speedScale;
			f->sizeRand = firing ? ( crandom() * FLAME_START_MAX_SIZE_RAND * 0.25f ) : 0.0f;
			f->sizeMax = ( 0.3f + 0.7f * speedScale ) * ( FLAME_START_MAX_SIZE + f->sizeRand );
			if ( f->sizeMax > FLAME_MAX_SIZE ) {
				f->sizeMax = FLAME_MAX_SIZE;
			}
			if ( f->sizeMax < FLAME_MIN_MAXSIZE ) {
				f->sizeMax = FLAME_MIN_MAXSIZE;
			}

			f->sizeRate = GET_FLAME_BLUE_SIZE_SPEED( f->sizeMax * speedScale * ( 1.0f + ( 0.5f * (float)( !firing ) ) ) );
			f->sizeTime = t;
			VectorCopy( org, f->baseOrg );
			f->baseOrgTime = t;
			VectorCopy( fwd, f->velDir );
			VectorCopy( fwd, f->startVelDir );
			f->speedScale = speedScale;

			VectorNormalize( f->velDir );
			f->velSpeed = FLAME_START_SPEED * ( 0.3f + 0.7f * speedScale );
			f->ownerCent = ownerNum;
			f->rollAngle = crandom() * 179.0f;
			f->ignitionOnly = !firing;

			if ( !firing ) {
				f->gravity = -150.0f;
				f->blueLife = (int)( (float)FLAME_BLUE_LIFE * 0.5f );
			} else {
				f->gravity = 0.0f;
				f->blueLife = FLAME_BLUE_LIFE;
			}
			f->lastFriction = cg.time;
			f->lastFrictionTake = cg.time;
			VectorCopy( parentFwd, f->parentFwd );

			ft += timeInc;
			if ( (int)ft > cg.time && t < cg.time ) {
				ft = (float)cg.time;
				t = cg.time;
				backLerp = 0.0f;
			} else {
				t = (int)ft;
				backLerp -= fracInc;
			}
			centInfo->lastFlameChunk = of = f;
		}
	} else {
		centInfo->lastFiring = firing;
		VectorCopy( thisOrg, org );

		CG_Trace( &trace, org, flameChunkMins, flameChunkMaxs, org, ownerNum, MASK_SHOT );
		if ( trace.startsolid && trace.entityNum >= cgs.maxclients ) {
			centInfo->lastFlameChunk = NULL;
			return;
		}

		f = CG_SpawnFlameChunk( NULL );
		if ( !f ) {
			return;
		}

		VectorCopy( thisFwd, fwd );
		VectorCopy( thisUp, up );
		VectorCopy( thisRight, right );

		f->timeStart = cg.time;
		f->timeEnd = cg.time + (int)( (float)FLAME_LIFETIME * ( 1.0f / ( 0.5f + 0.5f * speedScale ) ) );
		f->sizeStart = f->size = FLAME_START_SIZE * speedScale;
		f->sizeMax = FLAME_START_MAX_SIZE * ( 0.3f + 0.7f * speedScale );
		if ( f->sizeMax > FLAME_MAX_SIZE ) {
			f->sizeMax = FLAME_MAX_SIZE;
		}

		f->sizeRand = 0.0f;
		f->sizeRate = GET_FLAME_BLUE_SIZE_SPEED( f->sizeMax * speedScale );
		f->sizeTime = cg.time;
		VectorCopy( org, f->baseOrg );
		f->baseOrgTime = cg.time;
		VectorCopy( fwd, f->velDir );
		VectorCopy( fwd, f->startVelDir );
		f->velSpeed = FLAME_START_SPEED * ( 0.3f + 0.7f * speedScale );
		f->ownerCent = ownerNum;
		f->rollAngle = crandom() * 179.0f;
		f->ignitionOnly = !firing;
		f->speedScale = speedScale;
		if ( !firing ) {
			f->gravity = -100.0f;
			f->blueLife = (int)( 0.3f * ( 1.0f / speedScale ) * (float)FLAME_BLUE_LIFE );
		} else {
			f->gravity = 0.0f;
			f->blueLife = FLAME_BLUE_LIFE;
		}
		f->lastFriction = cg.time;
		f->lastFrictionTake = cg.time;
		VectorCopy( parentFwd, f->parentFwd );

		centInfo->lastFlameChunk = f;
	}

	{
		float frametime, dot, dot2, dot4;

		f = centInfo->lastFlameChunk;
		while ( f ) {
			if ( f->lastFriction < cg.time - 50 ) {
				frametime = (float)( cg.time - f->lastFriction ) * 0.001f;
				f->lastFriction = cg.time;
				dot = DotProduct( parentFwd, f->parentFwd );
				if ( dot >= 0.99f ) {
					dot -= 0.99f;
					dot *= ( 1.0f / ( 1.0f - 0.99f ) );
					dot2 = dot * dot;
					dot4 = dot2 * dot2;
					CG_FlameAdjustSpeed( f, 0.5f * frametime * FLAME_FRICTION_PER_SEC * dot4 );
				}
			}
			f = f->nextFlameChunk;
		}
	}

	VectorCopy( angles, centInfo->lastAngles );
	VectorCopy( origin, centInfo->lastOrigin );
	centInfo->lastClientFrame = cg.clientFrame;
}

void CG_FlamethrowerFlame( centity_t *cent, vec3_t origin, const vec3_t viewAngles ) {
	vec3_t fireAngles;

	if ( cent->currentState.weapon != WP_FLAMETHROWER ) {
		return;
	}

	if ( cg.snap && ( cent == &cg.predictedPlayerEntity || cent->currentState.number == cg.snap->ps.clientNum ) ) {
		if ( cg.predictedPlayerState.weapon != WP_FLAMETHROWER ||
			 ( cg.predictedPlayerState.weaponstate != WEAPON_FIRING && cg.predictedPlayerState.weaponstate != WEAPON_READY ) ) {
			return;
		}
	}

	VectorCopy( viewAngles, fireAngles );
	CG_FireFlameChunks( cent, origin, fireAngles, 1.0f, qtrue, 1 );
}

static void CG_AddFlameSpriteToScene( flameChunk_t *f, float lifeFrac, float alpha ) {
	vec3_t			point, p2, projVec, sProj;
	polyVert_t		verts[4];
	float			radius, sdist, x;
	int				frameNum;
	vec3_t			vec, rotate_ang;
	unsigned char	alphaChar;
	vec2_t			fovRadius;
	vec2_t			rdist, rST;
	int				rollAngleClamped;
	vec3_t			rright, rup;

	if ( alpha < 0.0f ) {
		return;
	}

	radius = f->size * 0.5f;
	if ( radius < 6.0f ) {
		radius = 6.0f;
	}
	rST[0] = radius;
	rST[1] = radius / 1.481f;
	if ( alpha > 1.0f ) {
		alpha = 1.0f;
	}
	alphaChar = (unsigned char)( 255.0f * alpha );

	verts[0].modulate[0] = alphaChar;
	verts[0].modulate[1] = alphaChar;
	verts[0].modulate[2] = alphaChar;
	verts[0].modulate[3] = alphaChar;
	verts[1] = verts[0];
	verts[2] = verts[0];
	verts[3] = verts[0];

	VectorMA( cg.refdef.vieworg, 1024.0f, cg.refdef.viewaxis[0], p2 );
	CG_FlameProjectPointOntoVector( f->org, cg.refdef.vieworg, p2, sProj );

	VectorSubtract( sProj, cg.refdef.vieworg, vec );
	sdist = VectorNormalize( vec );
	if ( !sdist || DotProduct( vec, cg.refdef.viewaxis[0] ) < 0.0f ) {
		return;
	}

	if ( sdist < f->size * 0.6f ) {
		if ( numClippedFlames++ > MAX_CLIPPED_FLAMES ) {
			return;
		}

		rollAngleClamped = 0;
		if ( rotatingFlames ) {
			vectoangles( cg.refdef.viewaxis[0], rotate_ang );
			rollAngleClamped = ( (int)( f->rollAngle ) / 90 ) * 90;
			rotate_ang[ROLL] += (float)rollAngleClamped;
			AngleVectors( rotate_ang, NULL, rright, rup );
		} else {
			VectorCopy( flameOrientation.vright, rright );
			VectorCopy( flameOrientation.vup, rup );
		}

		VectorSubtract( sProj, f->org, projVec );
		rdist[0] = -1.0f * DotProduct( rright, projVec );
		rdist[1] = -1.0f * DotProduct( rup, projVec );

		if ( fabs( rdist[0] ) > radius || fabs( rdist[1] ) > radius ) {
			return;
		}

		fovRadius[0] = tan( DEG2RAD( cg.refdef.fov_x * 0.52f ) ) * sdist;
		fovRadius[1] = fovRadius[0];

		// BOTTOM LEFT
		x = -radius + rdist[0];
		if ( x < -fovRadius[0] ) {
			VectorMA( f->org, -radius + ( -fovRadius[0] - x ), rright, point );
			verts[0].st[0] = ( -fovRadius[0] - x ) / ( radius * 2.0f );
		} else {
			VectorMA( f->org, -radius, rright, point );
			verts[0].st[0] = 0.0f;
		}
		x = -radius + rdist[1];
		if ( x < -fovRadius[1] ) {
			VectorMA( point, -radius + ( -fovRadius[1] - x ), rup, point );
			verts[0].st[1] = ( -fovRadius[1] - x ) / ( radius * 2.0f );
		} else {
			VectorMA( point, -radius, rup, point );
			verts[0].st[1] = 0.0f;
		}
		VectorCopy( point, verts[0].xyz );

		// TOP LEFT
		x = -radius + rdist[0];
		if ( x < -fovRadius[0] ) {
			VectorMA( f->org, -radius + ( -fovRadius[0] - x ), rright, point );
			verts[1].st[0] = ( -fovRadius[0] - x ) / ( radius * 2.0f );
		} else {
			VectorMA( f->org, -radius, rright, point );
			verts[1].st[0] = 0.0f;
		}
		x = radius + rdist[1];
		if ( x > fovRadius[1] ) {
			VectorMA( point, radius + ( fovRadius[1] - x ), rup, point );
			verts[1].st[1] = 1.0f + ( fovRadius[1] - x ) / ( radius * 2.0f );
		} else {
			VectorMA( point, radius, rup, point );
			verts[1].st[1] = 1.0f;
		}
		VectorCopy( point, verts[1].xyz );

		// TOP RIGHT
		x = radius + rdist[0];
		if ( x > fovRadius[0] ) {
			VectorMA( f->org, radius + ( fovRadius[0] - x ), rright, point );
			verts[2].st[0] = 1.0f + ( fovRadius[0] - x ) / ( radius * 2.0f );
		} else {
			VectorMA( f->org, radius, rright, point );
			verts[2].st[0] = 1.0f;
		}
		x = radius + rdist[1];
		if ( x > fovRadius[1] ) {
			VectorMA( point, radius + ( fovRadius[1] - x ), rup, point );
			verts[2].st[1] = 1.0f + ( fovRadius[1] - x ) / ( radius * 2.0f );
		} else {
			VectorMA( point, radius, rup, point );
			verts[2].st[1] = 1.0f;
		}
		VectorCopy( point, verts[2].xyz );

		// BOTTOM RIGHT
		x = radius + rdist[0];
		if ( x > fovRadius[0] ) {
			VectorMA( f->org, radius + ( fovRadius[0] - x ), rright, point );
			verts[3].st[0] = 1.0f + ( fovRadius[0] - x ) / ( radius * 2.0f );
		} else {
			VectorMA( f->org, radius, rright, point );
			verts[3].st[0] = 1.0f;
		}
		x = -radius + rdist[1];
		if ( x < -fovRadius[1] ) {
			VectorMA( point, -radius + ( -fovRadius[1] - x ), rup, point );
			verts[3].st[1] = ( -fovRadius[1] - x ) / ( radius * 2.0f );
		} else {
			VectorMA( point, -radius, rup, point );
			verts[3].st[1] = 0.0f;
		}
		VectorCopy( point, verts[3].xyz );
	} else {
		if ( rotatingFlames ) {
			vectoangles( cg.refdef.viewaxis[0], rotate_ang );
			rotate_ang[ROLL] += f->rollAngle;
			AngleVectors( rotate_ang, NULL, rright, rup );
		} else {
			VectorCopy( flameOrientation.vright, rright );
			VectorCopy( flameOrientation.vup, rup );
		}

		VectorMA( f->org, -rST[1], rup, point );
		VectorMA( point, -rST[0], rright, point );
		VectorCopy( point, verts[0].xyz );
		verts[0].st[0] = 0.0f;
		verts[0].st[1] = 0.0f;

		VectorMA( point, rST[1] * 2.0f, rup, point );
		VectorCopy( point, verts[1].xyz );
		verts[1].st[0] = 0.0f;
		verts[1].st[1] = 1.0f;

		VectorMA( point, rST[0] * 2.0f, rright, point );
		VectorCopy( point, verts[2].xyz );
		verts[2].st[0] = 1.0f;
		verts[2].st[1] = 1.0f;

		VectorMA( point, -rST[1] * 2.0f, rup, point );
		VectorCopy( point, verts[3].xyz );
		verts[3].st[0] = 1.0f;
		verts[3].st[1] = 0.0f;
	}

	if ( lifeFrac < 0.0f ) {
		lifeFrac = 0.0f;
	}
	frameNum = (int)( lifeFrac * (float)NUM_FLAME_SPRITES );
	if ( frameNum < 0 ) {
		frameNum = 0;
	} else if ( frameNum > NUM_FLAME_SPRITES - 1 ) {
		frameNum = NUM_FLAME_SPRITES - 1;
	}

	if ( flameShaders[frameNum] ) {
		trap_R_AddPolyToScene( flameShaders[frameNum], 4, verts );
	}
}

static void CG_AddFlameToScene( flameChunk_t *fHead ) {
	flameChunk_t	*f, *fNext;
	int				blueTrailHead = 0, fuelTrailHead = 0;
	static vec3_t	whiteColor = { 1.0f, 1.0f, 1.0f };
	vec3_t			c;
	float			alpha;
	float			lived;
	int				headTimeStart;
	float			vdist, bdot;
	flameChunk_t	*lastBlowChunk = NULL;
	qboolean		isClientFlame;
	qhandle_t		shader;
	flameChunk_t	*lastBlueChunk = NULL;
	qboolean		skip = qfalse, droppedTrail;
	vec3_t			v, lastDrawPos;
	vec3_t			lightOrg;
	float			lightSize;
	float			lightFlameCount;
	float			lastFuelAlpha;

	isClientFlame = ( fHead == centFlameInfo[fHead->ownerCent].lastFlameChunk ) ? qtrue : qfalse;

	if ( ( cg_entities[fHead->ownerCent].currentState.eFlags & EF_FIRING ) && isClientFlame ) {
		headTimeStart = fHead->timeStart;
	} else {
		headTimeStart = cg.time;
	}

	VectorClear( lightOrg );
	lightSize = 0.0f;
	lightFlameCount = 0.0f;
	lastFuelAlpha = 1.0f;
	VectorClear( lastDrawPos );

	f = fHead;
	while ( f ) {
		if ( f->nextFlameChunk && f->nextFlameChunk->dead ) {
			CG_FreeFlameChunk( f->nextFlameChunk );
			f->nextFlameChunk = NULL;
		}

		fNext = f->nextFlameChunk;
		lived = (float)( headTimeStart - f->timeStart );

		vdist = Distance( cg.refdef.vieworg, f->org );
		if ( lastBlowChunk && ( centFlameStatus[f->ownerCent].blowVolume < 1.0f ) &&
			 ( ( bdot = DotProduct( lastBlowChunk->startVelDir, f->startVelDir ) ) < 1.0f ) ) {
			if ( vdist < FLAME_SOUND_RANGE ) {
				centFlameStatus[f->ownerCent].blowVolume += 500.0f * ( 1.0f - bdot ) * ( 1.0f - ( vdist / FLAME_SOUND_RANGE ) );
				if ( centFlameStatus[f->ownerCent].blowVolume > 1.0f ) {
					centFlameStatus[f->ownerCent].blowVolume = 1.0f;
				}
			}
		}
		lastBlowChunk = f;

		VectorMA( lightOrg, f->size / 20.0f, f->org, lightOrg );
		lightSize += f->size;
		lightFlameCount += f->size / 20.0f;

		droppedTrail = qfalse;

		if ( !f->ignitionOnly && f->velSpeed < 1.0f ) {
			CG_AddFlameSpriteToScene( f, f->lifeFrac, 1.0f );
		} else if ( isClientFlame && (float)f->blueLife > ( lived * 0.5f ) ) {
			skip = qfalse;

			if ( fNext && f != fHead && lastBlueChunk ) {
				VectorSubtract( f->org, lastBlueChunk->org, v );
				if ( VectorNormalize( v ) < f->size * 0.5f ) {
					skip = qtrue;
				} else if ( DotProduct( v, f->velDir ) < 0.0f ) {
					skip = qtrue;
				}
			}

			if ( !f->ignitionOnly ) {
				centFlameStatus[f->ownerCent].streamVolume += 0.05f;
				if ( centFlameStatus[f->ownerCent].streamVolume > 1.0f ) {
					centFlameStatus[f->ownerCent].streamVolume = 1.0f;
				}
			}

			if ( !skip ) {
				lastBlueChunk = f;

				alpha = 1.0f;
				VectorScale( whiteColor, alpha, c );

				if ( (float)f->blueLife > lived * 3.0f ) {
					shader = nozzleShaders[( cg.time / 50 + ( ( cg.time / 50 ) >> 1 ) ) % NUM_NOZZLE_SPRITES];
					if ( shader ) {
						blueTrailHead = CG_AddTrailJunc(
							blueTrailHead,
							shader,
							cg.time,
							STYPE_STRETCH,
							f->org,
							1,
							alpha, alpha,
							f->size * ( f->ignitionOnly ? 2.0f : 1.0f ),
							FLAME_MAX_SIZE,
							TJFL_NOCULL | TJFL_FIXDISTORT,
							c, c, 1.0f, 5.0f );
					}
				}

				if ( !f->ignitionOnly && cgs.media.flamethrowerFireStream ) {
					float		bscale = 1.0f;
					qboolean	fskip = qfalse;

					if ( !f->nextFlameChunk ) {
						alpha = 0.0f;
					} else if ( lived / 1.3f < bscale * FLAME_BLUE_FADEIN_TIME( f->blueLife ) ) {
						alpha = FLAME_BLUE_MAX_ALPHA * ( ( lived / 1.3f ) / ( bscale * FLAME_BLUE_FADEIN_TIME( f->blueLife ) ) );
					} else if ( lived / 1.3f < ( (float)f->blueLife - FLAME_BLUE_FADEOUT_TIME( f->blueLife ) ) ) {
						alpha = FLAME_BLUE_MAX_ALPHA;
					} else {
						alpha = FLAME_BLUE_MAX_ALPHA * ( 1.0f - ( ( lived / 1.3f - ( (float)f->blueLife - FLAME_BLUE_FADEOUT_TIME( f->blueLife ) ) ) / FLAME_BLUE_FADEOUT_TIME( f->blueLife ) ) );
					}
					if ( alpha <= 0.0f ) {
						alpha = 0.0f;
						if ( lastFuelAlpha <= 0.0f ) {
							fskip = qtrue;
						}
					}

					if ( !fskip ) {
						lastFuelAlpha = alpha;
						VectorScale( whiteColor, alpha, c );
						droppedTrail = qtrue;

						fuelTrailHead = CG_AddTrailJunc(
							fuelTrailHead,
							cgs.media.flamethrowerFireStream,
							cg.time,
							STYPE_REPEAT,
							f->org,
							1,
							alpha, alpha,
							( f->size * 0.5f < f->sizeMax * 0.25f ? f->size * 0.5f : f->sizeMax * 0.25f ),
							FLAME_MAX_SIZE,
							TJFL_NOCULL | TJFL_FIXDISTORT | TJFL_CROSSOVER,
							c, c, 0.5f, 1.5f );
					}
				}
			}
		}

		if ( !f->ignitionOnly && ( FLAME_SPRITE_START_BLUE_SCALE * (float)f->blueLife < lived ) ) {
			float		sAlpha, lifeFrac;
			qboolean	sSkip = qfalse;
			vec3_t		v1, v2;
			float		fDist, vDist;

			while ( fNext && !droppedTrail ) {
				if ( ( Distance( f->org, fNext->org ) < ( ( 0.2f + 0.8f * f->lifeFrac ) * f->size * ( isClientFlame ? 0.2f : 0.1f ) ) ) &&
					 ( fabs( f->size - fNext->size ) < 40.0f ) &&
					 ( abs( f->timeStart - fNext->timeStart ) < 50 ) &&
					 ( DotProduct( f->velDir, fNext->velDir ) > 0.999f ) ) {
					CG_MergeFlameChunks( f, fNext );
					fNext = f->nextFlameChunk;
				} else {
					break;
				}
			}

			lifeFrac = ( lived - FLAME_SPRITE_START_BLUE_SCALE * (float)f->blueLife ) /
				( (float)FLAME_LIFETIME - FLAME_SPRITE_START_BLUE_SCALE * (float)f->blueLife );

			sAlpha = ( 1.0f - lifeFrac ) * 1.4f;
			if ( sAlpha > 1.0f ) {
				sAlpha = 1.0f;
			}

			if ( !sSkip && VectorLengthSquared( lastDrawPos ) > 0.0f ) {
				VectorSubtract( cg.refdef.vieworg, lastDrawPos, v1 );
				VectorSubtract( f->org, lastDrawPos, v2 );
				fDist = VectorNormalize( v2 );
				vDist = VectorNormalize( v1 );
				if ( ( vDist / f->size ) * fDist * ( 0.1f + 0.9f * ( 1.0f - fabs( DotProduct( v1, v2 ) ) ) ) <
					 ( 2.0f * ( f->size / 30.0f < 1.0f ? f->size / 30.0f : 1.0f ) ) ) {
					sSkip = qtrue;
				}
			}

			if ( !sSkip ) {
				CG_AddFlameSpriteToScene( f, lifeFrac, sAlpha );
				VectorCopy( f->org, lastDrawPos );
			}
			f->sizeRate = GET_FLAME_SIZE_SPEED( f->sizeMax );
		}

		f = fNext;
	}

	if ( lightFlameCount > 0.001f ) {
		if ( lightSize < 80.0f ) {
			lightSize = 80.0f;
		}
		if ( lightSize > 500.0f ) {
			lightSize = 500.0f;
		}
		lightSize *= 1.0f + 0.2f * ( sin( (float)cg.time / 50.0f ) * cos( (float)cg.time / 43.0f ) );
		alpha = lightSize / 500.0f;
		if ( alpha > 1.0f ) {
			alpha = 1.0f;
		}
		VectorScale( lightOrg, 1.0f / lightFlameCount, lightOrg );

		if ( fHead->ignitionOnly ) {
			trap_R_AddLightToScene( lightOrg, 75.0f, 0.08f, 0.18f, alpha * 0.55f );
		} else {
			trap_R_AddLightToScene( lightOrg, 130.0f + lightSize * 0.7f, 1.0f * alpha, 0.6f * alpha, 0.2f * alpha );
		}
	}
}

void CG_AddFlameChunks( void ) {
	flameChunk_t *f, *fNext;

	if ( !initFlameChunks ) {
		return;
	}

	VectorCopy( cg.refdef.viewaxis[1], flameOrientation.vright );
	VectorCopy( cg.refdef.viewaxis[2], flameOrientation.vup );

	memset( centFlameStatus, 0, sizeof( centFlameStatus ) );
	numClippedFlames = 0;

	f = activeFlameChunks;
	while ( f ) {
		if ( !f->dead ) {
			if ( cg.time > f->timeEnd ) {
				f->dead = qtrue;
			} else if ( f->ignitionOnly && ( f->blueLife < ( cg.time - f->timeStart ) ) ) {
				f->dead = qtrue;
			} else {
				if ( ( f->sizeTime - f->timeStart < f->blueLife ) != ( cg.time - f->timeStart < f->blueLife ) ) {
					CG_AdjustFlameSize( f, f->timeStart + f->blueLife );
				}
				CG_AdjustFlameSize( f, cg.time );
				CG_MoveFlameChunk( f, cg.time );
				if ( f->timeEnd > f->timeStart ) {
					f->lifeFrac = (float)( f->baseOrgTime - f->timeStart ) / (float)( f->timeEnd - f->timeStart );
				} else {
					f->lifeFrac = 1.0f;
				}
			}
		}
		f = f->nextGlobal;
	}

	f = headFlameChunks;
	while ( f ) {
		fNext = f->nextHead;
		if ( f->dead ) {
			if ( centFlameInfo[f->ownerCent].lastFlameChunk == f ) {
				centFlameInfo[f->ownerCent].lastFlameChunk = NULL;
				centFlameInfo[f->ownerCent].lastClientFrame = 0;
			}
			CG_FreeFlameChunk( f );
		} else if ( !f->ignitionOnly || ( centFlameInfo[f->ownerCent].lastFlameChunk == f ) ) {
			CG_AddFlameToScene( f );
		}
		f = fNext;
	}
}

void CG_UpdateFlamethrowerSounds( void ) {
	flameChunk_t *f;

	if ( !initFlameChunks ) {
		return;
	}

	f = headFlameChunks;
	while ( f ) {
		if ( !centFlameInfo[f->ownerCent].silent && centFlameInfo[f->ownerCent].lastSoundUpdate != cg.time ) {
			if ( centFlameStatus[f->ownerCent].streamVolume > 0.0f ) {
				if ( cgs.media.flameStreamSound ) {
					trap_S_AddLoopingSound( f->ownerCent, f->org, vec3_origin, cgs.media.flameStreamSound );
				}
				if ( cgs.media.flameSound ) {
					trap_S_AddLoopingSound( f->ownerCent, f->org, vec3_origin, cgs.media.flameSound );
				}
			} else if ( centFlameStatus[f->ownerCent].blowVolume > 0.35f && cgs.media.flameBlowSound ) {
				trap_S_AddLoopingSound( f->ownerCent, f->org, vec3_origin, cgs.media.flameBlowSound );
			}
			centFlameInfo[f->ownerCent].lastSoundUpdate = cg.time;
		}
		f = f->nextHead;
	}
}
