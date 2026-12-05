/*
===========================================================================
Copyright (C) 1999-2005 Id Software, Inc.

This file is part of Quake III Arena source code.

Quake III Arena source code is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the License,
or (at your option) any later version.

Quake III Arena source code is distributed in the hope that it will be
useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Quake III Arena source code; if not, write to the Free Software
Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA
===========================================================================
*/
//
// cg_view.c -- setup all the parameters (position, angle, etc)
// for a 3D rendering
#include "cg_local.h"
#include "cg_camera.h"


/*
=============================================================================

  MODEL TESTING

The viewthing and gun positioning tools from Q2 have been integrated and
enhanced into a single model testing facility.

Model viewing can begin with either "testmodel <modelname>" or "testgun <modelname>".

The names must be the full pathname after the basedir, like 
"models/weapons/v_launch/tris.md3" or "players/male/tris.md3"

Testmodel will create a fake entity 100 units in front of the current view
position, directly facing the viewer.  It will remain immobile, so you can
move around it to view it from different angles.

Testgun will cause the model to follow the player around and suppress the real
view weapon model.  The default frame 0 of most guns is completely off screen,
so you will probably have to cycle a couple frames to see it.

"nextframe", "prevframe", "nextskin", and "prevskin" commands will change the
frame or skin of the testmodel.  These are bound to F5, F6, F7, and F8 in
q3default.cfg.

If a gun is being tested, the "gun_x", "gun_y", and "gun_z" variables will let
you adjust the positioning.

Note that none of the model testing features update while the game is paused, so
it may be convenient to test with deathmatch set to 1 so that bringing down the
console doesn't pause the game.

=============================================================================
*/

static void CG_TestAnimClear( void ) {
	memset( &cg.testAnimation, 0, sizeof( cg.testAnimation ) );
	cg.testAnimation.speed = 1;
	cg.testAnimation.loopMode = -1;
}

static qboolean CG_TestAnimInfoValid( const refAnimationInfo_t *info ) {
	return info->numFrames > 0 && info->numFrames <= 65536 &&
		info->frameRate > 0 && info->frameRate <= 65535 &&
		info->loopFrames >= 0 && info->loopFrames <= info->numFrames;
}

static int CG_TestAnimCycle( const cgTestAnimation_t *anim ) {
	if ( anim->loopMode == 0 || ( anim->loopMode < 0 && !anim->info.loopFrames ) ) return 0;
	return anim->info.loopFrames ? anim->info.loopFrames : anim->info.numFrames;
}

/* Bound the floating sample before any integer conversion. This also handles
 * long demo seeks and clock rewind without signed time-subtraction overflow. */
static void CG_TestAnimUpdate( void ) {
	cgTestAnimation_t *anim = &cg.testAnimation;
	int cycle, low, high;
	float fraction;
	if ( !anim->model ) return;
	if ( cg.time < anim->lastTime ) anim->sample = 0;
	else if ( !anim->paused ) {
		unsigned elapsed = (unsigned)cg.time - (unsigned)anim->lastTime;
		anim->sample += (float)elapsed * 0.001f * anim->info.frameRate * anim->speed;
	}
	anim->lastTime = cg.time;
	cycle = CG_TestAnimCycle( anim );
	if ( cycle && !anim->paused ) {
		anim->sample -= cycle * floor( anim->sample / cycle );
		/* Large elapsed values can lose a fractional remainder in float math. */
		if ( !( anim->sample >= 0 && anim->sample < cycle ) ) anim->sample = 0;
	} else if ( !cycle && anim->sample >= anim->info.numFrames - 1 ) {
		anim->sample = anim->info.numFrames - 1;
		anim->paused = qtrue;
	}
	low = (int)anim->sample;
	fraction = anim->sample - low;
	high = low + 1;
	if ( high >= anim->info.numFrames ) high = cycle ? 0 : low;
	cg.testModelEntity.hModel = anim->model;
	cg.testModelEntity.oldframe = low;
	cg.testModelEntity.frame = fraction > 0 ? high : low;
	cg.testModelEntity.backlerp = fraction > 0 ? 1 - fraction : 0;
}

/* Decimal-only parsing avoids native/QVM atof differences and rejects junk,
 * infinities and unbounded numbers before they reach playback arithmetic. */
static qboolean CG_TestAnimNumber( const char *text, qboolean integer, float *out ) {
	float value = 0, scale = 0.1f;
	int digits = 0, decimals = 0, sign = 1;
	if ( *text == '-' || *text == '+' ) { if ( *text == '-' ) sign = -1; text++; }
	while ( *text ) {
		if ( *text == '.' && !integer && !decimals ) { decimals = 1; text++; continue; }
		if ( *text < '0' || *text > '9' || value > 1000000 ) return qfalse;
		if ( decimals ) { value += ( *text - '0' ) * scale; scale *= 0.1f; }
		else value = value * 10 + ( *text - '0' );
		digits++; text++;
	}
	if ( !digits ) return qfalse;
	*out = sign * value;
	return qtrue;
}

static qboolean CG_TestAnimMode( int argc, int index, int *mode ) {
	const char *arg;
	if ( argc == index ) return qtrue;
	if ( argc != index + 1 ) return qfalse;
	arg = CG_Argv( index );
	if ( !Q_stricmp( arg, "loop" ) ) *mode = 1;
	else if ( !Q_stricmp( arg, "once" ) ) *mode = 0;
	else return qfalse;
	return qtrue;
}

static qboolean CG_TestAnimName( const char *arg, char *out ) {
	const char *p = arg;
	if ( !Q_stricmpn( p, "xanim/", 6 ) ) p += 6;
	if ( !*p || *p == '/' || strlen( p ) + 6 >= MAX_QPATH || strstr( p, ".." ) ) return qfalse;
	for ( arg = p; *arg; arg++ ) {
		if ( (unsigned char)*arg <= 32 || (unsigned char)*arg >= 127 || *arg == '\\' || *arg == ':' ) return qfalse;
	}
	Com_sprintf( out, MAX_QPATH, "xanim/%s", p );
	return qtrue;
}

static void CG_TestAnimSetFrame( int frame ) {
	cgTestAnimation_t *anim = &cg.testAnimation;
	if ( frame < 0 ) frame = 0;
	if ( frame >= anim->info.numFrames ) frame = anim->info.numFrames - 1;
	anim->sample = frame;
	anim->paused = qtrue;
	anim->lastTime = cg.time;
	/* Manual stepping may select the duplicate endpoint of a looping clip. */
	cg.testModelEntity.hModel = anim->model;
	cg.testModelEntity.frame = cg.testModelEntity.oldframe = frame;
	cg.testModelEntity.backlerp = 0;
	CG_Printf( "animation frame %i/%i\n", frame, anim->info.numFrames - 1 );
}

void CG_TestAnim_f( void ) {
	cgTestAnimation_t *anim = &cg.testAnimation;
	char command[MAX_QPATH], clip[MAX_QPATH];
	int argc = trap_Argc(), mode;
	float value;
	qhandle_t base, model;
	refAnimationInfo_t info;
	if ( argc < 2 ) goto usage;
	if ( strlen( CG_Argv( 1 ) ) >= sizeof( command ) ) goto usage;
	Q_strncpyz( command, CG_Argv( 1 ), sizeof( command ) );
	if ( !Q_stricmp( command, "stop" ) ) {
		if ( argc != 2 ) goto usage;
		base = cg.testModelName[0] ? trap_R_RegisterModel( cg.testModelName ) : 0;
		CG_TestAnimClear();
		cg.testModelEntity.hModel = base;
		cg.testModelEntity.frame = cg.testModelEntity.oldframe = 0;
		cg.testModelEntity.backlerp = 0;
		return;
	}
	if ( !Q_stricmp( command, "pause" ) || !Q_stricmp( command, "resume" ) ||
		!Q_stricmp( command, "play" ) || !Q_stricmp( command, "frame" ) ||
		!Q_stricmp( command, "speed" ) ) {
		if ( !anim->model ) { CG_Printf( "Select a clip with testanim <clip> first\n" ); return; }
		mode = anim->loopMode;
		if ( !Q_stricmp( command, "frame" ) || !Q_stricmp( command, "speed" ) ) {
			qboolean frame = !Q_stricmp( command, "frame" );
			if ( argc != 3 || !CG_TestAnimNumber( CG_Argv( 2 ), frame, &value ) ||
				( !frame && ( value < 0.01f || value > 16 ) ) ) goto usage;
			CG_TestAnimUpdate();
			if ( frame ) CG_TestAnimSetFrame( (int)value );
			else anim->speed = value;
			return;
		}
		if ( !Q_stricmp( command, "pause" ) ) {
			if ( argc != 2 ) goto usage;
			CG_TestAnimUpdate(); anim->paused = qtrue;
			return;
		}
		if ( !CG_TestAnimMode( argc, 2, &mode ) ) goto usage;
		CG_TestAnimUpdate();
		anim->loopMode = mode; anim->paused = qfalse;
		if ( !Q_stricmp( command, "play" ) ) anim->sample = 0;
		CG_TestAnimUpdate();
		return;
	}
	mode = -1;
	if ( !CG_TestAnimMode( argc, 2, &mode ) || !CG_TestAnimName( command, clip ) ) goto usage;
	if ( !cg.testModelName[0] || !cg.testModelEntity.hModel ) {
		CG_Printf( "Select a model with testmodel <model> first\n" ); return;
	}
	base = trap_R_RegisterModel( cg.testModelName );
	memset( &info, 0, sizeof( info ) );
	model = base ? trap_R_RegisterModelAnimation( base, clip, &info ) : 0;
	if ( !model || !CG_TestAnimInfoValid( &info ) ) {
		CG_Printf( "Can't register animation %s for %s\n", clip, cg.testModelName );
		return;
	}
	/* Commit only after successful registration; a bad clip leaves the current
 * preview and its playback state intact. */
	CG_TestAnimClear();
	Q_strncpyz( anim->clip, clip, sizeof( anim->clip ) );
	anim->baseModel = base; anim->model = model; anim->info = info;
	anim->lastTime = cg.time; anim->loopMode = mode;
	CG_TestAnimUpdate();
	CG_Printf( "Animation %s: %i samples at %.3f fps\n", clip, info.numFrames, info.frameRate );
	return;
usage:
	CG_Printf( "testanim <clip> [loop|once] | play [loop|once] | pause | resume [loop|once] | stop | frame <N> | speed <0.01..16>\n" );
}

/*
=================
CG_TestModel_f

Creates an entity in front of the current position, which
can then be moved around
=================
*/
void CG_TestModel_f (void) {
	vec3_t		angles;

	cg.testGun = qfalse;
	CG_TestAnimClear();
	cg.testModelName[0] = '\0';
	memset( &cg.testModelEntity, 0, sizeof(cg.testModelEntity) );
	if ( trap_Argc() < 2 ) {
		return;
	}

	Q_strncpyz (cg.testModelName, CG_Argv( 1 ), MAX_QPATH );
	cg.testModelEntity.hModel = trap_R_RegisterModel( cg.testModelName );

	if ( trap_Argc() == 3 ) {
		cg.testModelEntity.backlerp = atof( CG_Argv( 2 ) );
		cg.testModelEntity.frame = 1;
		cg.testModelEntity.oldframe = 0;
	}
	if (! cg.testModelEntity.hModel ) {
		CG_Printf( "Can't register model\n" );
		return;
	}

	VectorMA( cg.refdef.vieworg, 100, cg.refdef.viewaxis[0], cg.testModelEntity.origin );

	angles[PITCH] = 0;
	angles[YAW] = 180 + cg.refdefViewAngles[1];
	angles[ROLL] = 0;

	AnglesToAxis( angles, cg.testModelEntity.axis );
}

/*
=================
CG_TestGun_f

Replaces the current view weapon with the given model
=================
*/
void CG_TestGun_f (void) {
	CG_TestModel_f();

	if ( !cg.testModelEntity.hModel ) {
		return;
	}

	cg.testGun = qtrue;
	cg.testModelEntity.renderfx = RF_MINLIGHT | RF_DEPTHHACK | RF_FIRST_PERSON;
}


void CG_TestModelNextFrame_f (void) {
	if ( cg.testAnimation.model ) {
		CG_TestAnimUpdate();
		CG_TestAnimSetFrame( (int)cg.testAnimation.sample + 1 );
		return;
	}
	cg.testModelEntity.frame++;
	CG_Printf( "frame %i\n", cg.testModelEntity.frame );
}

void CG_TestModelPrevFrame_f (void) {
	if ( cg.testAnimation.model ) {
		CG_TestAnimUpdate();
		CG_TestAnimSetFrame( (int)cg.testAnimation.sample - 1 );
		return;
	}
	cg.testModelEntity.frame--;
	if ( cg.testModelEntity.frame < 0 ) {
		cg.testModelEntity.frame = 0;
	}
	CG_Printf( "frame %i\n", cg.testModelEntity.frame );
}

void CG_TestModelNextSkin_f (void) {
	cg.testModelEntity.skinNum++;
	CG_Printf( "skin %i\n", cg.testModelEntity.skinNum );
}

void CG_TestModelPrevSkin_f (void) {
	cg.testModelEntity.skinNum--;
	if ( cg.testModelEntity.skinNum < 0 ) {
		cg.testModelEntity.skinNum = 0;
	}
	CG_Printf( "skin %i\n", cg.testModelEntity.skinNum );
}

static void CG_AddTestModel (void) {
	int		i;
	qhandle_t base;

	// re-register the model, because the level may have changed
	base = trap_R_RegisterModel( cg.testModelName );
	if ( !base ) {
		CG_Printf ("Can't register model\n");
		return;
	}
	cg.testModelEntity.hModel = base;
	if ( cg.testAnimation.model ) {
		cgTestAnimation_t *anim = &cg.testAnimation;
		if ( base != anim->baseModel ) {
			refAnimationInfo_t info;
			qhandle_t model;
			memset( &info, 0, sizeof( info ) );
			model = trap_R_RegisterModelAnimation( base, anim->clip, &info );
			if ( model && CG_TestAnimInfoValid( &info ) ) {
				anim->baseModel = base; anim->model = model; anim->info = info;
				anim->sample = 0; anim->lastTime = cg.time;
			} else {
				CG_Printf( "Animation unavailable after model reload: %s\n", anim->clip );
				CG_TestAnimClear();
				cg.testModelEntity.frame = cg.testModelEntity.oldframe = 0;
				cg.testModelEntity.backlerp = 0;
			}
		}
		CG_TestAnimUpdate();
	}

	// if testing a gun, set the origin relative to the view origin
	if ( cg.testGun ) {
		VectorCopy( cg.refdef.vieworg, cg.testModelEntity.origin );
		VectorCopy( cg.refdef.viewaxis[0], cg.testModelEntity.axis[0] );
		VectorCopy( cg.refdef.viewaxis[1], cg.testModelEntity.axis[1] );
		VectorCopy( cg.refdef.viewaxis[2], cg.testModelEntity.axis[2] );

		// allow the position to be adjusted
		for (i=0 ; i<3 ; i++) {
			cg.testModelEntity.origin[i] += cg.refdef.viewaxis[0][i] * cg_gun_x.value;
			cg.testModelEntity.origin[i] += cg.refdef.viewaxis[1][i] * cg_gun_y.value;
			cg.testModelEntity.origin[i] += cg.refdef.viewaxis[2][i] * cg_gun_z.value;
		}
	}

	trap_R_AddRefEntityToScene( &cg.testModelEntity );
}



//============================================================================


/*
=================
CG_CalcVrect

Sets the coordinates of the rendered window
=================
*/
static void CG_CalcVrect (void) {
	int		xsize, ysize;

	// the intermission should allways be full screen
	if ( cg.snap->ps.pm_type == PM_INTERMISSION ) {
		xsize = ysize = 100;
	} else {
		// bound normal viewsize
		if (cg_viewsize.integer < 30) {
			trap_Cvar_Set ("cg_viewsize","30");
			xsize = ysize = 30;
		} else if (cg_viewsize.integer > 100) {
			trap_Cvar_Set ("cg_viewsize","100");
			xsize = ysize = 100;
		} else {
			xsize = ysize = cg_viewsize.integer;
		}

	}
	if ( cg.letterbox || cg_letterbox.integer ) {
		ysize = ( ysize * 85 ) / 100;
	}
	cg.refdef.width = cgs.glconfig.vidWidth*xsize/100;
	cg.refdef.width &= ~1;

	cg.refdef.height = cgs.glconfig.vidHeight*ysize/100;
	cg.refdef.height &= ~1;

	cg.refdef.x = (cgs.glconfig.vidWidth - cg.refdef.width)/2;
	cg.refdef.y = (cgs.glconfig.vidHeight - cg.refdef.height)/2;
}

//==============================================================================


/*
===============
CG_OffsetThirdPersonView

===============
*/
#define	FOCUS_DISTANCE	512
static void CG_OffsetThirdPersonView( void ) {
	vec3_t		forward, right, up;
	vec3_t		view;
	vec3_t		focusAngles;
	trace_t		trace;
	static vec3_t	mins = { -4, -4, -4 };
	static vec3_t	maxs = { 4, 4, 4 };
	vec3_t		focusPoint;
	float		focusDist;
	float		forwardScale, sideScale;

	cg.refdef.vieworg[2] += cg.predictedPlayerState.viewheight;

	VectorCopy( cg.refdefViewAngles, focusAngles );

	// if dead, look at killer
	if ( cg.predictedPlayerState.stats[STAT_HEALTH] <= 0 ) {
		focusAngles[YAW] = cg.predictedPlayerState.stats[STAT_DEAD_YAW];
		cg.refdefViewAngles[YAW] = cg.predictedPlayerState.stats[STAT_DEAD_YAW];
	}

	if ( focusAngles[PITCH] > 45 ) {
		focusAngles[PITCH] = 45;		// don't go too far overhead
	}
	AngleVectors( focusAngles, forward, NULL, NULL );

	VectorMA( cg.refdef.vieworg, FOCUS_DISTANCE, forward, focusPoint );

	VectorCopy( cg.refdef.vieworg, view );

	view[2] += 8;

	cg.refdefViewAngles[PITCH] *= 0.5;

	AngleVectors( cg.refdefViewAngles, forward, right, up );

	forwardScale = cos( cg_thirdPersonAngle.value / 180 * M_PI );
	sideScale = sin( cg_thirdPersonAngle.value / 180 * M_PI );
	VectorMA( view, -cg_thirdPersonRange.value * forwardScale, forward, view );
	VectorMA( view, -cg_thirdPersonRange.value * sideScale, right, view );

	// trace a ray from the origin to the viewpoint to make sure the view isn't
	// in a solid block.  Use an 8 by 8 block to prevent the view from near clipping anything

	if (!cg_cameraMode.integer) {
		CG_Trace( &trace, cg.refdef.vieworg, mins, maxs, view, cg.predictedPlayerState.clientNum, MASK_SOLID );

		if ( trace.fraction != 1.0 ) {
			VectorCopy( trace.endpos, view );
			view[2] += (1.0 - trace.fraction) * 32;
			// try another trace to this position, because a tunnel may have the ceiling
			// close enough that this is poking out

			CG_Trace( &trace, cg.refdef.vieworg, mins, maxs, view, cg.predictedPlayerState.clientNum, MASK_SOLID );
			VectorCopy( trace.endpos, view );
		}
	}


	VectorCopy( view, cg.refdef.vieworg );

	// select pitch to look at focus point from vieword
	VectorSubtract( focusPoint, cg.refdef.vieworg, focusPoint );
	focusDist = sqrt( focusPoint[0] * focusPoint[0] + focusPoint[1] * focusPoint[1] );
	if ( focusDist < 1 ) {
		focusDist = 1;	// should never happen
	}
	cg.refdefViewAngles[PITCH] = -180 / M_PI * atan2( focusPoint[2], focusDist );
	cg.refdefViewAngles[YAW] -= cg_thirdPersonAngle.value;
}


// this causes a compiler bug on mac MrC compiler
static void CG_StepOffset( void ) {
	int		timeDelta;
	
	// smooth out stair climbing
	timeDelta = cg.time - cg.stepTime;
	if ( timeDelta < STEP_TIME ) {
		cg.refdef.vieworg[2] -= cg.stepChange 
			* (STEP_TIME - timeDelta) / STEP_TIME;
	}
}

#define ZOOM_PITCH_FREQUENCY		0.7f
#define ZOOM_PITCH_AMPLITUDE		0.18f
#define ZOOM_PITCH_MIN_AMPLITUDE	0.10f
#define ZOOM_YAW_FREQUENCY			0.45f
#define ZOOM_YAW_AMPLITUDE			0.22f
#define ZOOM_YAW_MIN_AMPLITUDE		0.10f

static void CG_KickAngles( void ) {
	const vec3_t centerSpeed = { 2400.0f, 2400.0f, 2400.0f };
	const float recoilCenterSpeed = 200.0f;
	const float recoilIgnoreCutoff = 15.0f;
	const float recoilMaxSpeed = 50.0f;
	const vec3_t maxKickAngles = { 10.0f, 10.0f, 10.0f };
	float idealCenterSpeed, kickChange, ft;
	int i, frametime, t;

	cg.recoilPitchAngle = 0.0f;
	for ( t = cg.frametime; t > 0; t -= 20 ) {
		frametime = ( t > 20 ) ? 20 : t;
		ft = (float)frametime * 0.001f;

		for ( i = 0; i < 3; i++ ) {
			if ( cg.kickAVel[i] || cg.kickAngles[i] ) {
				if ( cg.kickAngles[i] && frametime ) {
					idealCenterSpeed = -( 2.0f * ( cg.kickAngles[i] > 0.0f ) - 1.0f ) * centerSpeed[i];
					cg.kickAVel[i] += idealCenterSpeed * ft;
				}
				kickChange = cg.kickAVel[i] * ft;
				if ( cg.kickAngles[i] && ( cg.kickAngles[i] < 0.0f ) != ( kickChange < 0.0f ) ) {
					kickChange *= 0.06f;
				}
				if ( !cg.kickAngles[i] || ( ( cg.kickAngles[i] + kickChange ) < 0.0f ) == ( cg.kickAngles[i] < 0.0f ) ) {
					cg.kickAngles[i] += kickChange;
					if ( !cg.kickAngles[i] && frametime ) {
						cg.kickAVel[i] = 0.0f;
					} else if ( fabs( cg.kickAngles[i] ) > maxKickAngles[i] ) {
						cg.kickAngles[i] = maxKickAngles[i] * ( ( 2.0f * ( cg.kickAngles[i] > 0.0f ) ) - 1.0f );
						cg.kickAVel[i] = 0.0f;
					}
				} else {
					cg.kickAngles[i] = 0.0f;
					cg.kickAVel[i] = 0.0f;
				}
			}
		}

		if ( cg.recoilPitch ) {
			if ( fabs( cg.recoilPitch ) > recoilMaxSpeed ) {
				cg.recoilPitch = ( cg.recoilPitch > 0.0f ) ? recoilMaxSpeed : -recoilMaxSpeed;
			}
			if ( frametime ) {
				idealCenterSpeed = -( 2.0f * ( cg.recoilPitch > 0.0f ) - 1.0f ) * recoilCenterSpeed * ft;
				if ( fabs( idealCenterSpeed ) < fabs( cg.recoilPitch ) ) {
					cg.recoilPitch += idealCenterSpeed;
				} else {
					cg.recoilPitch = 0.0f;
				}
			}
		}
		if ( fabs( cg.recoilPitch ) > recoilIgnoreCutoff ) {
			cg.recoilPitchAngle += cg.recoilPitch * ft;
		}
	}
}

void CG_WeaponFireRecoil( int weapon ) {
	float pitchRecoilAdd = 0.0f;
	float pitchAdd = 0.0f;
	float yawRandom = 0.0f;
	vec3_t recoil;

	switch ( weapon ) {
	case WP_MAUSER:
	case WP_GARAND:
		pitchAdd = 2.0f;
		yawRandom = 1.0f;
		break;
	case WP_SNIPERRIFLE:
	case WP_SNOOPERSCOPE:
		pitchAdd = 0.7f;
		yawRandom = 0.25f;
		break;
	case WP_FG42SCOPE:
	case WP_FG42:
	case WP_MP40:
	case WP_THOMPSON:
	case WP_STEN:
		pitchAdd = ( 1.0f + (float)( rand() % 3 ) ) * 0.3f;
		yawRandom = 0.6f;
		break;
	case WP_VENOM:
		{
			float r = random();
			float r2 = r * r;
			float r4 = r2 * r2;
			float r8 = r4 * r4;
			pitchRecoilAdd = r8 * ( 10.0f + VectorLength( cg.predictedPlayerState.velocity ) * 0.2f ) * 0.5f;
			pitchAdd = ( (float)( rand() % 5 ) - 2.0f ) * 0.5f;
			yawRandom = 1.0f;
		}
		break;
	default:
		return;
	}

	recoil[YAW] = crandom() * yawRandom;
	recoil[ROLL] = -recoil[YAW];
	recoil[PITCH] = -pitchAdd;
	VectorScale( recoil, 30.0f, recoil );
	VectorCopy( recoil, cg.kickAVel );
	cg.recoilPitch -= pitchRecoilAdd;
}

static void CG_ZoomSway( void ) {
	float spreadfrac, phase;

	if ( !cg.zoomval ) {
		return;
	}
	spreadfrac = (float)cg.predictedPlayerState.aimSpreadScale / 255.0f;

	phase = ( cg.time * 0.001f ) * ZOOM_PITCH_FREQUENCY * M_PI * 2.0f;
	cg.refdefViewAngles[PITCH] += ZOOM_PITCH_AMPLITUDE * sin( phase ) * ( spreadfrac + ZOOM_PITCH_MIN_AMPLITUDE );

	phase = ( cg.time * 0.001f ) * ZOOM_YAW_FREQUENCY * M_PI * 2.0f;
	cg.refdefViewAngles[YAW] += ZOOM_YAW_AMPLITUDE * sin( phase ) * ( spreadfrac + ZOOM_YAW_MIN_AMPLITUDE );
}

/*
===============
CG_OffsetFirstPersonView

===============
*/
static void CG_OffsetFirstPersonView( void ) {
	float			*origin;
	float			*angles;
	float			bob;
	float			ratio;
	float			delta;
	float			speed;
	float			f;
	vec3_t			predictedVelocity;
	int				timeDelta;
	
	if ( cg.snap->ps.pm_type == PM_INTERMISSION ) {
		return;
	}

	origin = cg.refdef.vieworg;
	angles = cg.refdefViewAngles;

	// if dead, fix the angle and don't add any kick
	if ( cg.snap->ps.stats[STAT_HEALTH] <= 0 ) {
		angles[ROLL] = 40;
		angles[PITCH] = -15;
		angles[YAW] = cg.snap->ps.stats[STAT_DEAD_YAW];
		origin[2] += cg.predictedPlayerState.viewheight;
		return;
	}

	CG_KickAngles();
	VectorAdd( angles, cg.kickAngles, angles );

	// add angles based on damage kick
	if ( cg.damageTime ) {
		ratio = cg.time - cg.damageTime;
		if ( ratio < DAMAGE_DEFLECT_TIME ) {
			ratio /= DAMAGE_DEFLECT_TIME;
			angles[PITCH] += ratio * cg.v_dmg_pitch;
			angles[ROLL] += ratio * cg.v_dmg_roll;
		} else {
			ratio = 1.0 - ( ratio - DAMAGE_DEFLECT_TIME ) / DAMAGE_RETURN_TIME;
			if ( ratio > 0 ) {
				angles[PITCH] += ratio * cg.v_dmg_pitch;
				angles[ROLL] += ratio * cg.v_dmg_roll;
			}
		}
	}

	// add pitch based on fall kick
#if 0
	ratio = ( cg.time - cg.landTime) / FALL_TIME;
	if (ratio < 0)
		ratio = 0;
	angles[PITCH] += ratio * cg.fall_value;
#endif

	// add angles based on velocity
	VectorCopy( cg.predictedPlayerState.velocity, predictedVelocity );

	delta = DotProduct ( predictedVelocity, cg.refdef.viewaxis[0]);
	angles[PITCH] += delta * cg_runpitch.value;
	
	delta = DotProduct ( predictedVelocity, cg.refdef.viewaxis[1]);
	angles[ROLL] -= delta * cg_runroll.value;

	// add angles based on bob

	// make sure the bob is visible even at low speeds
	speed = cg.xyspeed > 200 ? cg.xyspeed : 200;

	delta = cg.bobfracsin * cg_bobpitch.value * speed;
	if (cg.predictedPlayerState.pm_flags & PMF_DUCKED)
		delta *= 3;		// crouching
	angles[PITCH] += delta;
	delta = cg.bobfracsin * cg_bobroll.value * speed;
	if (cg.predictedPlayerState.pm_flags & PMF_DUCKED)
		delta *= 3;		// crouching accentuates roll
	if (cg.bobcycle & 1)
		delta = -delta;
	angles[ROLL] += delta;

//===================================

	// add view height
	origin[2] += cg.predictedPlayerState.viewheight;

	// smooth out duck height changes
	timeDelta = cg.time - cg.duckTime;
	if ( timeDelta < DUCK_TIME) {
		cg.refdef.vieworg[2] -= cg.duckChange 
			* (DUCK_TIME - timeDelta) / DUCK_TIME;
	}

	// add bob height
	bob = cg.bobfracsin * cg.xyspeed * cg_bobup.value;
	if (bob > 6) {
		bob = 6;
	}

	origin[2] += bob;


	// add fall height
	delta = cg.time - cg.landTime;
	if ( delta < LAND_DEFLECT_TIME ) {
		f = delta / LAND_DEFLECT_TIME;
		cg.refdef.vieworg[2] += cg.landChange * f;
	} else if ( delta < LAND_DEFLECT_TIME + LAND_RETURN_TIME ) {
		delta -= LAND_DEFLECT_TIME;
		f = 1.0 - ( delta / LAND_RETURN_TIME );
		cg.refdef.vieworg[2] += cg.landChange * f;
	}

	// add step offset
	CG_StepOffset();
	CG_ZoomSway();

	// pivot the eye based on a neck length
#if 0
	{
#define	NECK_LENGTH		8
	vec3_t			forward, up;
 
	cg.refdef.vieworg[2] -= NECK_LENGTH;
	AngleVectors( cg.refdefViewAngles, forward, NULL, up );
	VectorMA( cg.refdef.vieworg, 3, forward, cg.refdef.vieworg );
	VectorMA( cg.refdef.vieworg, NECK_LENGTH, up, cg.refdef.vieworg );
	}
#endif
}

//======================================================================

static qboolean CG_UsesBinocularZoom( void ) {
	return ( cg.snap && ( cg.predictedPlayerState.stats[STAT_RTCW_MODE] ||
		( cg.predictedPlayerState.stats[STAT_KEYS] & RTCW_KEY_BINOCULARS ) ) ) ? qtrue : qfalse;
}

void CG_ZoomDown_f( void ) {
	if ( CG_UsesBinocularZoom() ) {
		if ( !cg.binocularsHeld ) {
			cg.binocularsHeld = qtrue;
			trap_SendClientCommand( "rtcw_binoculars 1" );
		}
		return;
	}
	if ( cg.zoomed ) {
		return;
	}
	cg.zoomed = qtrue;
	cg.zoomTime = cg.time;
}

void CG_ZoomUp_f( void ) {
	if ( cg.binocularsHeld ) {
		cg.binocularsHeld = qfalse;
		trap_SendClientCommand( "rtcw_binoculars 0" );
		return;
	}
	if ( !cg.zoomed ) {
		return;
	}
	cg.zoomed = qfalse;
	cg.zoomTime = cg.time;
}

static void CG_UpdateScopeZoom( void ) {
	int weap = cg.predictedPlayerState.weapon;

	if ( cg.predictedPlayerState.stats[STAT_HEALTH] <= 0 ) {
		cg.zoomed = qfalse;
		cg.zoomTime = 0;
		cg.zoomval = 0.0f;
		cg.lastScopedWeapon = WP_NONE;
		return;
	}

	if ( weap != cg.lastScopedWeapon ) {
		if ( weap == WP_SNIPERRIFLE ) {
			cg.zoomval = 20.0f;
			cg.zoomed = qfalse;
			cg.zoomTime = 0;
		} else if ( weap == WP_SNOOPERSCOPE ) {
			cg.zoomval = 50.0f;
			cg.zoomed = qfalse;
			cg.zoomTime = 0;
		} else if ( weap == WP_FG42SCOPE ) {
			cg.zoomval = 55.0f;
			cg.zoomed = qfalse;
			cg.zoomTime = 0;
		} else {
			cg.zoomval = 0.0f;
		}
		cg.lastScopedWeapon = weap;
	}
}

static void CG_UpdateBinocularZoom( void ) {
	qboolean active = ( ( cg.predictedPlayerState.stats[STAT_BINOCULARS] & BINOCULARS_ACTIVE ) &&
		BG_CanUseBinoculars( &cg.predictedPlayerState ) && !cg.cameraMode ) ? qtrue : qfalse;

	if ( cg.predictedPlayerState.stats[STAT_HEALTH] <= 0 ||
		cg.predictedPlayerState.pm_type != PM_NORMAL || cg.cameraMode ) {
		cg.zoomedBinoc = qfalse;
		cg.binocZoomTime = 0;
		return;
	}
	if ( active != cg.zoomedBinoc ) {
		cg.zoomedBinoc = active;
		cg.binocZoomTime = cg.time;
		cg.binocZoomFrom = cg.binocLastFov > 0.0f ? cg.binocLastFov : Com_Clamp( 1.0f, 160.0f, cg_fov.value );
		if ( active ) {
			cg.binocZoomFov = Com_Clamp( 8.0f, 36.0f, cg_zoomDefaultBinoc.value );
			cg.zoomed = qfalse;
			cg.zoomTime = 0;
		}
	}
}

void CG_ZoomIn_f( void ) {
	int weap;
	if ( cg.zoomedBinoc ) {
		cg.binocZoomFov = Com_Clamp( 8.0f, 36.0f, cg.binocZoomFov -
			Com_Clamp( 1.0f, 28.0f, cg_zoomStepBinoc.value ) );
		return;
	}
	if ( !cg.snap ) {
		return;
	}
	weap = cg.predictedPlayerState.weapon;
	CG_UpdateScopeZoom();
	if ( weap == WP_SNIPERRIFLE ) {
		cg.zoomval -= 4.0f;
		if ( cg.zoomval < 4.0f ) {
			cg.zoomval = 4.0f;
		}
	} else if ( weap == WP_SNOOPERSCOPE ) {
		cg.zoomval -= 10.0f;
		if ( cg.zoomval < 20.0f ) {
			cg.zoomval = 20.0f;
		}
	} else if ( weap == WP_FG42SCOPE ) {
		cg.zoomval -= 10.0f;
		if ( cg.zoomval < 35.0f ) {
			cg.zoomval = 35.0f;
		}
	}
}

void CG_ZoomOut_f( void ) {
	int weap;
	if ( cg.zoomedBinoc ) {
		cg.binocZoomFov = Com_Clamp( 8.0f, 36.0f, cg.binocZoomFov +
			Com_Clamp( 1.0f, 28.0f, cg_zoomStepBinoc.value ) );
		return;
	}
	if ( !cg.snap ) {
		return;
	}
	weap = cg.predictedPlayerState.weapon;
	CG_UpdateScopeZoom();
	if ( weap == WP_SNIPERRIFLE ) {
		cg.zoomval += 4.0f;
		if ( cg.zoomval > 20.0f ) {
			cg.zoomval = 20.0f;
		}
	} else if ( weap == WP_SNOOPERSCOPE ) {
		cg.zoomval += 10.0f;
		if ( cg.zoomval > 60.0f ) {
			cg.zoomval = 60.0f;
		}
	} else if ( weap == WP_FG42SCOPE ) {
		cg.zoomval += 10.0f;
		if ( cg.zoomval > 55.0f ) {
			cg.zoomval = 55.0f;
		}
	}
}


/*
====================
CG_CalcFov

Fixed fov at intermissions, otherwise account for fov variable and zooms.
====================
*/
#define	WAVE_AMPLITUDE	1
#define	WAVE_FREQUENCY	0.4

static int CG_CalcFov( void ) {
	float	x;
	float	phase;
	float	v;
	int		contents;
	float	fov_x, fov_y;
	float	zoomFov;
	float	f;
	int		inwater;

	CG_UpdateScopeZoom();
	CG_UpdateBinocularZoom();

	if ( cg.predictedPlayerState.pm_type == PM_INTERMISSION ) {
		// if in intermission, use a fixed value
		fov_x = 90;
	} else {
		// user selectable
		if ( cgs.dmflags & DF_FIXED_FOV ) {
			// dmflag to prevent wide fov for all clients
			fov_x = 90;
		} else {
			fov_x = cg_fov.value;
			if ( fov_x < 1 ) {
				fov_x = 1;
			} else if ( fov_x > 160 ) {
				fov_x = 160;
			}
		}

		if ( cg.zoomval > 0.0f ) {
			fov_x = cg.zoomval;
		} else {
			// account for Q3 +zoom
			zoomFov = cg_zoomFov.value;
			if ( zoomFov < 1 ) {
				zoomFov = 1;
			} else if ( zoomFov > 160 ) {
				zoomFov = 160;
			}

			if ( cg.zoomed ) {
				f = ( cg.time - cg.zoomTime ) / (float)ZOOM_TIME;
				if ( f > 1.0 ) {
					fov_x = zoomFov;
				} else {
					fov_x = fov_x + f * ( zoomFov - fov_x );
				}
			} else if ( cg.zoomTime > 0 ) {
				f = ( cg.time - cg.zoomTime ) / (float)ZOOM_TIME;
				if ( f <= 1.0 ) {
					fov_x = zoomFov + f * ( fov_x - zoomFov );
				}
			}
		}
	}

	if ( cg.zoomedBinoc || cg.binocZoomTime > 0 ) {
		float targetFov = cg.zoomedBinoc ? cg.binocZoomFov : fov_x;
		f = Com_Clamp( 0.0f, 1.0f, ( cg.time - cg.binocZoomTime ) / (float)ZOOM_TIME );
		fov_x = cg.binocZoomFrom + f * ( targetFov - cg.binocZoomFrom );
		if ( !cg.zoomedBinoc && f >= 1.0f ) {
			cg.binocZoomTime = 0;
		}
	}

	// Preserve the actual transition FOV before refdef is cleared next frame,
	// excluding underwater wobble so repeated toggles cannot accumulate it.
	cg.binocLastFov = fov_x;
	x = cg.refdef.width / tan( fov_x / 360 * M_PI );
	fov_y = atan2( cg.refdef.height, x );
	fov_y = fov_y * 360 / M_PI;

	// warp if underwater
	contents = CG_PointContents( cg.refdef.vieworg, -1 );
	if ( contents & ( CONTENTS_WATER | CONTENTS_SLIME | CONTENTS_LAVA ) ){
		phase = cg.time / 1000.0 * WAVE_FREQUENCY * M_PI * 2;
		v = WAVE_AMPLITUDE * sin( phase );
		fov_x += v;
		fov_y -= v;
		inwater = qtrue;
	}
	else {
		inwater = qfalse;
	}


	// set it
	cg.refdef.fov_x = fov_x;
	cg.refdef.fov_y = fov_y;

	if ( !cg.zoomed && cg.zoomval <= 0.0f && !cg.zoomedBinoc && !cg.binocZoomTime ) {
		cg.zoomSensitivity = 1;
	} else {
		cg.zoomSensitivity = cg.refdef.fov_y / 75.0;
	}

	return inwater;
}



/*
===============
CG_DamageBlendBlob

===============
*/
static void CG_DamageBlendBlob( void ) {
	int			t;
	int			maxTime;
	refEntity_t		ent;

	if (!cg_blood.integer) {
		return;
	}

	if ( !cg.damageValue ) {
		return;
	}

	//if (cg.cameraMode) {
	//	return;
	//}

	// ragePro systems can't fade blends, so don't obscure the screen
	if ( cgs.glconfig.hardwareType == GLHW_RAGEPRO ) {
		return;
	}

	maxTime = DAMAGE_TIME;
	t = cg.time - cg.damageTime;
	if ( t <= 0 || t >= maxTime ) {
		return;
	}


	memset( &ent, 0, sizeof( ent ) );
	ent.reType = RT_SPRITE;
	ent.renderfx = RF_FIRST_PERSON;

	VectorMA( cg.refdef.vieworg, 8, cg.refdef.viewaxis[0], ent.origin );
	VectorMA( ent.origin, cg.damageX * -8, cg.refdef.viewaxis[1], ent.origin );
	VectorMA( ent.origin, cg.damageY * 8, cg.refdef.viewaxis[2], ent.origin );

	ent.radius = cg.damageValue * 3;
	ent.customShader = cgs.media.viewBloodShader;
	ent.shaderRGBA[0] = 255;
	ent.shaderRGBA[1] = 255;
	ent.shaderRGBA[2] = 255;
	ent.shaderRGBA[3] = 200 * ( 1.0 - ((float)t / maxTime) );
	trap_R_AddRefEntityToScene( &ent );
}


/*
===============
CG_CalcViewValues

Sets cg.refdef view values
===============
*/
static int CG_CalcViewValues( void ) {
	playerState_t	*ps;

	memset( &cg.refdef, 0, sizeof( cg.refdef ) );

	// strings for in game rendering
	// Q_strncpyz( cg.refdef.text[0], "Park Ranger", sizeof(cg.refdef.text[0]) );
	// Q_strncpyz( cg.refdef.text[1], "19", sizeof(cg.refdef.text[1]) );

	// calculate size of 3D view
	CG_CalcVrect();

	ps = &cg.predictedPlayerState;

	if ( cg.cameraMode ) {
		vec3_t origin, angles;
		float fov = 90.0f;
		float x;

		VectorCopy( cg.refdef.vieworg, origin );
		if ( CG_GetCameraInfo( cg.time, origin, angles, &fov ) ) {
			VectorCopy( origin, cg.refdef.vieworg );
			angles[ROLL] = 0.0f;
			VectorCopy( angles, cg.refdefViewAngles );
			AnglesToAxis( cg.refdefViewAngles, cg.refdef.viewaxis );

			if ( fov < 1.0f ) {
				fov = 1.0f;
			} else if ( fov > 160.0f ) {
				fov = 160.0f;
			}
			/* Hor+ widescreen scaling matching iortcw cg_fixedAspect so 4:3-authored
			   cutscene close-ups (e.g. xlabs07 40-deg Deathshead shot) preserve full headroom */
			if ( cg.refdef.height > 0 ) {
				const float baseAspect = 0.75f;
				const float aspect = (float)cg.refdef.width / (float)cg.refdef.height;
				if ( baseAspect * aspect > 1.0f ) {
					fov = atan2( tan( fov * M_PI / 360.0 ) * ( baseAspect * aspect ), 1.0 ) * 360.0 / M_PI;
				}
			}
			x = cg.refdef.width / tan( fov / 360.0 * M_PI );
			cg.refdef.fov_y = atan2( cg.refdef.height, x ) * 360.0 / M_PI;
			cg.refdef.fov_x = fov;

			if ( cg.time - cg.lastCamOriginSentTime >= 50 &&
				 ( cg.lastCamOriginSentTime == 0 || DistanceSquared( origin, cg.lastSentCamOrigin ) > 16.0f ) ) {
				VectorCopy( origin, cg.lastSentCamOrigin );
				cg.lastCamOriginSentTime = cg.time;
				trap_SendClientCommand( va( "setCameraOrigin %f %f %f", origin[0], origin[1], origin[2] ) );
			}
			return 0;
		} else {
			CG_StopCamera();
		}
	}
	// intermission view
	if ( ps->pm_type == PM_INTERMISSION ) {
		VectorCopy( ps->origin, cg.refdef.vieworg );
		VectorCopy( ps->viewangles, cg.refdefViewAngles );
		AnglesToAxis( cg.refdefViewAngles, cg.refdef.viewaxis );
		return CG_CalcFov();
	}

	cg.bobcycle = ( ps->bobCycle & 128 ) >> 7;
	cg.bobfracsin = fabs( sin( ( ps->bobCycle & 127 ) / 127.0 * M_PI ) );
	cg.xyspeed = sqrt( ps->velocity[0] * ps->velocity[0] +
		ps->velocity[1] * ps->velocity[1] );


	VectorCopy( ps->origin, cg.refdef.vieworg );
	VectorCopy( ps->viewangles, cg.refdefViewAngles );

	if (cg_cameraOrbit.integer) {
		if (cg.time > cg.nextOrbitTime) {
			cg.nextOrbitTime = cg.time + cg_cameraOrbitDelay.integer;
			cg_thirdPersonAngle.value += cg_cameraOrbit.value;
		}
	}
	// add error decay
	if ( cg_errorDecay.value > 0 ) {
		int		t;
		float	f;

		t = cg.time - cg.predictedErrorTime;
		f = ( cg_errorDecay.value - t ) / cg_errorDecay.value;
		if ( f > 0 && f < 1 ) {
			VectorMA( cg.refdef.vieworg, f, cg.predictedError, cg.refdef.vieworg );
		} else {
			cg.predictedErrorTime = 0;
		}
	}

	if ( cg.renderingThirdPerson ) {
		// back away from character
		CG_OffsetThirdPersonView();
	} else {
		// offset for local bobbing and kicks
		CG_OffsetFirstPersonView();
	}

	// RTCW mounted MG42: eye locked behind the gun, looking along the barrel
	CG_Mg42OffsetView();

	// apply RTCW distance-attenuated camera shake (Tesla coil tremor, Panzerfaust/grenade explosions)
	{
		float val, scale, dist, x, sx;
		float bx = 0.0f;
		int i;

		scale = 0.0f;
		sx = (float)cg.time / 600.0f;
		for ( i = 0; i < MAX_CAMERA_SHAKE; i++ ) {
			if ( cg.cameraShake[i].length > 0 &&
				 cg.cameraShake[i].time <= cg.time &&
				 cg.cameraShake[i].time + cg.cameraShake[i].length > cg.time &&
				 cg.cameraShake[i].radius > 0.0f ) {
				dist = Distance( cg.cameraShake[i].src, cg.refdef.vieworg );
				if ( dist < cg.cameraShake[i].radius ) {
					val = cg.cameraShake[i].scale * ( 1.0f - ( dist / cg.cameraShake[i].radius ) );
					x = 1.0f - ( (float)( cg.time - cg.cameraShake[i].time ) / (float)cg.cameraShake[i].length );
					val *= x;
					if ( val > scale ) {
						scale = val;
						bx = x;
					}
				}
			}
		}

		if ( scale <= 0.0f ) {
			VectorClear( cg.cameraShakeAngles );
			cg.cameraShakePhase = crandom() * M_PI;
		} else {
			if ( scale > 1.0f ) {
				scale = 1.0f;
			}
			cg.cameraShakeAngles[0] = sin( M_PI * 8.0f * sx + cg.cameraShakePhase ) * bx * 18.0f * scale;
			cg.cameraShakeAngles[1] = sin( M_PI * 15.0f * sx + cg.cameraShakePhase ) * bx * 16.0f * scale;
			cg.cameraShakeAngles[2] = sin( M_PI * 12.0f * sx + cg.cameraShakePhase ) * bx * 10.0f * scale;
			VectorAdd( cg.refdefViewAngles, cg.cameraShakeAngles, cg.refdefViewAngles );
		}
	}

	// position eye relative to origin
	AnglesToAxis( cg.refdefViewAngles, cg.refdef.viewaxis );

	if ( cg.hyperspace ) {
		cg.refdef.rdflags |= RDF_NOWORLDMODEL | RDF_HYPERSPACE;
	}

	// field of view
	return CG_CalcFov();
}


/*
====================
CG_StartShakeCamera
====================
*/
void CG_StartShakeCamera( float p, int duration, vec3_t src, float radius ) {
	int i;

	for ( i = 0; i < MAX_CAMERA_SHAKE; i++ ) {
		if ( cg.cameraShake[i].time > cg.time || cg.cameraShake[i].time + cg.cameraShake[i].length <= cg.time ) {
			break;
		}
	}
	if ( i == MAX_CAMERA_SHAKE ) {
		return;
	}

	cg.cameraShake[i].scale = p;
	cg.cameraShake[i].length = duration;
	cg.cameraShake[i].time = cg.time;
	VectorCopy( src, cg.cameraShake[i].src );
	cg.cameraShake[i].radius = radius;
}

/*
=====================
CG_PowerupTimerSounds
=====================
*/
static void CG_PowerupTimerSounds( void ) {
	int		i;
	int		t;

	// powerup timers going away
	for ( i = 0 ; i < MAX_POWERUPS ; i++ ) {
		if ( i == PW_NOFATIGUE ) {
			continue;
		}
		t = cg.snap->ps.powerups[i];
		if ( t <= cg.time ) {
			continue;
		}
		if ( t - cg.time >= POWERUP_BLINKS * POWERUP_BLINK_TIME ) {
			continue;
		}
		if ( ( t - cg.time ) / POWERUP_BLINK_TIME != ( t - cg.oldTime ) / POWERUP_BLINK_TIME ) {
			trap_S_StartSound( NULL, cg.snap->ps.clientNum, CHAN_ITEM, cgs.media.wearOffSound );
		}
	}
}

/*
=====================
CG_AddBufferedSound
=====================
*/
void CG_AddBufferedSound( sfxHandle_t sfx ) {
	if ( !sfx )
		return;
	cg.soundBuffer[cg.soundBufferIn] = sfx;
	cg.soundBufferIn = (cg.soundBufferIn + 1) % MAX_SOUNDBUFFER;
	if (cg.soundBufferIn == cg.soundBufferOut) {
		cg.soundBufferOut++;
	}
}

/*
=====================
CG_PlayBufferedSounds
=====================
*/
static void CG_PlayBufferedSounds( void ) {
	if ( cg.soundTime < cg.time ) {
		if (cg.soundBufferOut != cg.soundBufferIn && cg.soundBuffer[cg.soundBufferOut]) {
			trap_S_StartLocalSound(cg.soundBuffer[cg.soundBufferOut], CHAN_ANNOUNCER);
			cg.soundBuffer[cg.soundBufferOut] = 0;
			cg.soundBufferOut = (cg.soundBufferOut + 1) % MAX_SOUNDBUFFER;
			cg.soundTime = cg.time + 750;
		}
	}
}

//=========================================================================

/*
=================
CG_DrawActiveFrame

Generates and draws a game scene and status information at the given time.
=================
*/
void CG_DrawActiveFrame( int serverTime, stereoFrame_t stereoView, qboolean demoPlayback ) {
	int		inwater;

	CG_CoDModelsBeginFrame( stereoView );
	cg.time = serverTime;
	cg.demoPlayback = demoPlayback;

	// update cvars
	CG_UpdateCvars();

	// if we are only updating the screen as a loading
	// pacifier, don't even try to read snapshots
	if ( cg.infoScreenText[0] != 0 ) {
		CG_DrawInformation();
		return;
	}

	// any looped sounds will be respecified as entities
	// are added to the render list
	trap_S_ClearLoopingSounds(qfalse);

	// clear all the render lists
	trap_R_ClearScene();

	// set up cg.snap and possibly cg.nextSnap
	CG_ProcessSnapshots();

	// if we haven't received any snapshots yet, all
	// we can draw is the information screen
	if ( !cg.snap || ( cg.snap->snapFlags & SNAPFLAG_NOT_ACTIVE ) ) {
		CG_DrawInformation();
		return;
	}

	// let the client system know what our weapon and zoom settings are
	trap_SetUserCmdValue( cg.weaponSelect, cg.zoomSensitivity );

	// this counter will be bumped for every valid scene we generate
	cg.clientFrame++;

	// update cg.predictedPlayerState
	CG_PredictPlayerState();

	// RTCW scopes are lowered back to the base rifle when the player starts running
	CG_CheckScopeMovementExit();

	// decide on third person view
	cg.renderingThirdPerson = cg.snap->ps.persistant[PERS_TEAM] != TEAM_SPECTATOR
							&& (cg_thirdPerson.integer || (cg.snap->ps.stats[STAT_HEALTH] <= 0));

	// build cg.refdef
	inwater = CG_CalcViewValues();

	// first person blend blobs, done after AnglesToAxis
	if ( !cg.renderingThirdPerson && !cg.cameraMode ) {
		CG_DamageBlendBlob();
	}

	// build the render lists
	if ( !cg.hyperspace ) {
		CG_AddPacketEntities();			// adter calcViewValues, so predicted player state is correct
		CG_AddMarks();
		CG_AddParticles ();
		CG_AddLocalEntities();
	}
	if ( !cg.cameraMode ) {
		CG_AddViewWeapon( &cg.predictedPlayerState );
	}

	if ( !cg.hyperspace ) {
		CG_AddFlameChunks();
		CG_UpdateFlamethrowerSounds();
		CG_AddTrails();
	}

	// add buffered sounds
	CG_PlayBufferedSounds();

#ifdef MISSIONPACK
	// play buffered voice chats
	CG_PlayBufferedVoiceChats();
#endif

	// finish up the rest of the refdef
	if ( cg.testModelEntity.hModel ) {
		CG_AddTestModel();
	}
	if ( !cg.hyperspace ) {
		CG_CoDModelsAdd( CG_FrameRefEntityCount() );
	}
	cg.refdef.time = cg.time;
	memcpy( cg.refdef.areamask, cg.snap->areamask, sizeof( cg.refdef.areamask ) );

	// warning sounds when powerup is wearing off
	CG_PowerupTimerSounds();

	// update audio positions
	trap_S_Respatialize( cg.cameraMode ? ENTITYNUM_NONE : cg.snap->ps.clientNum, cg.refdef.vieworg, cg.refdef.viewaxis, inwater );

	// make sure the lagometerSample and frame timing isn't done twice when in stereo
	if ( stereoView != STEREO_RIGHT ) {
		cg.frametime = cg.time - cg.oldTime;
		if ( cg.frametime < 0 ) {
			cg.frametime = 0;
		}
		cg.oldTime = cg.time;
		CG_AddLagometerFrameInfo();
	}
	if (cg_timescale.value != cg_timescaleFadeEnd.value) {
		if (cg_timescale.value < cg_timescaleFadeEnd.value) {
			cg_timescale.value += cg_timescaleFadeSpeed.value * ((float)cg.frametime) / 1000;
			if (cg_timescale.value > cg_timescaleFadeEnd.value)
				cg_timescale.value = cg_timescaleFadeEnd.value;
		}
		else {
			cg_timescale.value -= cg_timescaleFadeSpeed.value * ((float)cg.frametime) / 1000;
			if (cg_timescale.value < cg_timescaleFadeEnd.value)
				cg_timescale.value = cg_timescaleFadeEnd.value;
		}
		if (cg_timescaleFadeSpeed.value) {
			trap_Cvar_Set("timescale", va("%f", cg_timescale.value));
		}
	}

	// actually issue the rendering calls
	CG_DrawActive( stereoView );

	if ( cg_stats.integer ) {
		CG_Printf( "cg.clientFrame:%i\n", cg.clientFrame );
	}


}
