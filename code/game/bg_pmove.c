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
// bg_pmove.c -- both games player movement code
// takes a playerstate and a usercmd as input and returns a modifed playerstate

#include "../qcommon/q_shared.h"
#include "bg_public.h"
#include "bg_local.h"

pmove_t		*pm;
pml_t		pml;

// movement parameters
float	pm_stopspeed = 100.0f;
float	pm_duckScale = 0.25f;
float	pm_swimScale = 0.50f;

float	pm_accelerate = 10.0f;
float	pm_airaccelerate = 1.0f;
float	pm_wateraccelerate = 4.0f;
float	pm_flyaccelerate = 8.0f;

float	pm_friction = 6.0f;
float	pm_waterfriction = 1.0f;
float	pm_flightfriction = 3.0f;
float	pm_ladderfriction = 14.0f;
float	pm_spectatorfriction = 5.0f;

int		c_pmove = 0;


/*
===============
PM_AddEvent

===============
*/
void PM_AddEvent( int newEvent ) {
	BG_AddPredictableEventToPlayerstate( newEvent, 0, pm->ps );
}

/*
===============
PM_AddTouchEnt
===============
*/
void PM_AddTouchEnt( int entityNum ) {
	int		i;

	if ( entityNum == ENTITYNUM_WORLD ) {
		return;
	}
	if ( pm->numtouch == MAXTOUCH ) {
		return;
	}

	// see if it is already added
	for ( i = 0 ; i < pm->numtouch ; i++ ) {
		if ( pm->touchents[ i ] == entityNum ) {
			return;
		}
	}

	// add it
	pm->touchents[pm->numtouch] = entityNum;
	pm->numtouch++;
}

/*
===================
PM_StartTorsoAnim
===================
*/
static void PM_StartTorsoAnim( int anim ) {
	if ( pm->ps->pm_type >= PM_DEAD ) {
		return;
	}
	pm->ps->torsoAnim = ( ( pm->ps->torsoAnim & ANIM_TOGGLEBIT ) ^ ANIM_TOGGLEBIT )
		| anim;
}
static void PM_StartLegsAnim( int anim ) {
	if ( pm->ps->pm_type >= PM_DEAD ) {
		return;
	}
	if ( pm->ps->legsTimer > 0 ) {
		return;		// a high priority animation is running
	}
	pm->ps->legsAnim = ( ( pm->ps->legsAnim & ANIM_TOGGLEBIT ) ^ ANIM_TOGGLEBIT )
		| anim;
}

static void PM_ContinueLegsAnim( int anim ) {
	if ( ( pm->ps->legsAnim & ~ANIM_TOGGLEBIT ) == anim ) {
		return;
	}
	if ( pm->ps->legsTimer > 0 ) {
		return;		// a high priority animation is running
	}
	PM_StartLegsAnim( anim );
}

static void PM_ContinueTorsoAnim( int anim ) {
	if ( ( pm->ps->torsoAnim & ~ANIM_TOGGLEBIT ) == anim ) {
		return;
	}
	if ( pm->ps->torsoTimer > 0 ) {
		return;		// a high priority animation is running
	}
	PM_StartTorsoAnim( anim );
}

static void PM_ForceLegsAnim( int anim ) {
	pm->ps->legsTimer = 0;
	PM_StartLegsAnim( anim );
}


/*
==================
PM_ClipVelocity

Slide off of the impacting surface
==================
*/
void PM_ClipVelocity( vec3_t in, vec3_t normal, vec3_t out, float overbounce ) {
	float	backoff;
	float	change;
	int		i;
	
	backoff = DotProduct (in, normal);
	
	if ( backoff < 0 ) {
		backoff *= overbounce;
	} else {
		backoff /= overbounce;
	}

	for ( i=0 ; i<3 ; i++ ) {
		change = normal[i]*backoff;
		out[i] = in[i] - change;
	}
}


/*
==================
PM_Friction

Handles both ground friction and water friction
==================
*/
static void PM_Friction( void ) {
	vec3_t	vec;
	float	*vel;
	float	speed, newspeed, control;
	float	drop;
	
	vel = pm->ps->velocity;
	
	VectorCopy( vel, vec );
	if ( pml.walking ) {
		vec[2] = 0;	// ignore slope movement
	}

	speed = VectorLength(vec);
	if (speed < 1) {
		vel[0] = 0;
		vel[1] = 0;		// allow sinking underwater
		// FIXME: still have z friction underwater?
		return;
	}

	drop = 0;

	// apply ground friction
	if ( pm->waterlevel <= 1 ) {
		if ( pml.walking && !(pml.groundTrace.surfaceFlags & SURF_SLICK) ) {
			// if getting knocked back, no friction
			if ( ! (pm->ps->pm_flags & PMF_TIME_KNOCKBACK) ) {
				control = speed < pm_stopspeed ? pm_stopspeed : speed;
				drop += control*pm_friction*pml.frametime;
			}
		}
	}

	// apply water friction even if just wading
	if ( pm->waterlevel ) {
		drop += speed*pm_waterfriction*pm->waterlevel*pml.frametime;
	}

	// apply flying friction
	if ( pm->ps->powerups[PW_FLIGHT]) {
		drop += speed*pm_flightfriction*pml.frametime;
	}

	if ( pm->ps->pm_type == PM_SPECTATOR) {
		drop += speed*pm_spectatorfriction*pml.frametime;
	}

	// apply ladder strafe friction
	if ( pml.ladder ) {
		drop += speed * pm_ladderfriction * pml.frametime;
	}

	// scale the velocity
	newspeed = speed - drop;
	if (newspeed < 0) {
		newspeed = 0;
	}
	newspeed /= speed;

	vel[0] = vel[0] * newspeed;
	vel[1] = vel[1] * newspeed;
	vel[2] = vel[2] * newspeed;
}


/*
==============
PM_Accelerate

Handles user intended acceleration
==============
*/
static void PM_Accelerate( vec3_t wishdir, float wishspeed, float accel ) {
#if 1
	// q2 style
	int			i;
	float		addspeed, accelspeed, currentspeed;

	currentspeed = DotProduct (pm->ps->velocity, wishdir);
	addspeed = wishspeed - currentspeed;
	if (addspeed <= 0) {
		return;
	}
	accelspeed = accel*pml.frametime*wishspeed;
	if (accelspeed > addspeed) {
		accelspeed = addspeed;
	}
	
	for (i=0 ; i<3 ; i++) {
		pm->ps->velocity[i] += accelspeed*wishdir[i];	
	}
#else
	// proper way (avoids strafe jump maxspeed bug), but feels bad
	vec3_t		wishVelocity;
	vec3_t		pushDir;
	float		pushLen;
	float		canPush;

	VectorScale( wishdir, wishspeed, wishVelocity );
	VectorSubtract( wishVelocity, pm->ps->velocity, pushDir );
	pushLen = VectorNormalize( pushDir );

	canPush = accel*pml.frametime*wishspeed;
	if (canPush > pushLen) {
		canPush = pushLen;
	}

	VectorMA( pm->ps->velocity, canPush, pushDir, pm->ps->velocity );
#endif
}



/*
============
PM_CmdScale

Returns the scale factor to apply to cmd movements
This allows the clients to use axial -127 to 127 values for all directions
without getting a sqrt(2) distortion in speed.
============
*/
static float PM_CmdScale( usercmd_t *cmd ) {
	int		max;
	float	total;
	float	scale;

	max = abs( cmd->forwardmove );
	if ( abs( cmd->rightmove ) > max ) {
		max = abs( cmd->rightmove );
	}
	if ( abs( cmd->upmove ) > max ) {
		max = abs( cmd->upmove );
	}
	if ( !max ) {
		return 0;
	}

	total = sqrt( cmd->forwardmove * cmd->forwardmove
		+ cmd->rightmove * cmd->rightmove + cmd->upmove * cmd->upmove );
	scale = (float)pm->ps->speed * max / ( 127.0 * total );

	if ( pm->ps->stats[STAT_RTCW_MODE] &&
		 ( cmd->buttons & BUTTON_SPRINT ) &&
		 !( cmd->buttons & BUTTON_WALKING ) &&
		 !( pm->ps->pm_flags & PMF_DUCKED ) &&
		 !pm->waterlevel &&
		 ( pm->ps->stats[STAT_SPRINTTIME] > 50 || pm->ps->powerups[PW_NOFATIGUE] > 0 ) ) {
		scale *= 1.375f;
	}

	return scale;
}


/*
================
PM_SetMovementDir

Determine the rotation of the legs relative
to the facing dir
================
*/
static void PM_SetMovementDir( void ) {
	if ( pm->cmd.forwardmove || pm->cmd.rightmove ) {
		if ( pm->cmd.rightmove == 0 && pm->cmd.forwardmove > 0 ) {
			pm->ps->movementDir = 0;
		} else if ( pm->cmd.rightmove < 0 && pm->cmd.forwardmove > 0 ) {
			pm->ps->movementDir = 1;
		} else if ( pm->cmd.rightmove < 0 && pm->cmd.forwardmove == 0 ) {
			pm->ps->movementDir = 2;
		} else if ( pm->cmd.rightmove < 0 && pm->cmd.forwardmove < 0 ) {
			pm->ps->movementDir = 3;
		} else if ( pm->cmd.rightmove == 0 && pm->cmd.forwardmove < 0 ) {
			pm->ps->movementDir = 4;
		} else if ( pm->cmd.rightmove > 0 && pm->cmd.forwardmove < 0 ) {
			pm->ps->movementDir = 5;
		} else if ( pm->cmd.rightmove > 0 && pm->cmd.forwardmove == 0 ) {
			pm->ps->movementDir = 6;
		} else if ( pm->cmd.rightmove > 0 && pm->cmd.forwardmove > 0 ) {
			pm->ps->movementDir = 7;
		}
	} else {
		// if they aren't actively going directly sideways,
		// change the animation to the diagonal so they
		// don't stop too crooked
		if ( pm->ps->movementDir == 2 ) {
			pm->ps->movementDir = 1;
		} else if ( pm->ps->movementDir == 6 ) {
			pm->ps->movementDir = 7;
		} 
	}
}


/*
=============
PM_CheckJump
=============
*/
static qboolean PM_CheckJump( void ) {
	if ( pm->ps->pm_flags & PMF_RESPAWNED ) {
		return qfalse;		// don't allow jump until all buttons are up
	}

	if ( pm->cmd.upmove < 10 ) {
		// not holding jump
		return qfalse;
	}

	// must wait for jump to be released
	if ( pm->ps->pm_flags & PMF_JUMP_HELD ) {
		// clear upmove so cmdscale doesn't lower running speed
		pm->cmd.upmove = 0;
		return qfalse;
	}

	pml.groundPlane = qfalse;		// jumping away
	pml.walking = qfalse;
	pm->ps->pm_flags |= PMF_JUMP_HELD;

	pm->ps->groundEntityNum = ENTITYNUM_NONE;
	pm->ps->velocity[2] = JUMP_VELOCITY;
	PM_AddEvent( EV_JUMP );

	if ( pm->cmd.forwardmove >= 0 ) {
		PM_ForceLegsAnim( LEGS_JUMP );
		pm->ps->pm_flags &= ~PMF_BACKWARDS_JUMP;
	} else {
		PM_ForceLegsAnim( LEGS_JUMPB );
		pm->ps->pm_flags |= PMF_BACKWARDS_JUMP;
	}

	return qtrue;
}

/*
=============
PM_CheckWaterJump
=============
*/
static qboolean	PM_CheckWaterJump( void ) {
	vec3_t	spot;
	int		cont;
	vec3_t	flatforward;

	if (pm->ps->pm_time) {
		return qfalse;
	}

	// check for water jump
	if ( pm->waterlevel != 2 ) {
		return qfalse;
	}

	flatforward[0] = pml.forward[0];
	flatforward[1] = pml.forward[1];
	flatforward[2] = 0;
	VectorNormalize (flatforward);

	VectorMA (pm->ps->origin, 30, flatforward, spot);
	spot[2] += 4;
	cont = pm->pointcontents (spot, pm->ps->clientNum );
	if ( !(cont & CONTENTS_SOLID) ) {
		return qfalse;
	}

	spot[2] += 16;
	cont = pm->pointcontents (spot, pm->ps->clientNum );
	if ( cont & (CONTENTS_SOLID|CONTENTS_PLAYERCLIP|CONTENTS_BODY) ) {
		return qfalse;
	}

	// jump out of water
	VectorScale (pml.forward, 200, pm->ps->velocity);
	pm->ps->velocity[2] = 350;

	pm->ps->pm_flags |= PMF_TIME_WATERJUMP;
	pm->ps->pm_time = 2000;

	return qtrue;
}

//============================================================================


/*
===================
PM_WaterJumpMove

Flying out of the water
===================
*/
static void PM_WaterJumpMove( void ) {
	// waterjump has no control, but falls

	PM_StepSlideMove( qtrue );

	pm->ps->velocity[2] -= pm->ps->gravity * pml.frametime;
	if (pm->ps->velocity[2] < 0) {
		// cancel as soon as we are falling down again
		pm->ps->pm_flags &= ~PMF_ALL_TIMES;
		pm->ps->pm_time = 0;
	}
}

/*
===================
PM_WaterMove

===================
*/
static void PM_WaterMove( void ) {
	int		i;
	vec3_t	wishvel;
	float	wishspeed;
	vec3_t	wishdir;
	float	scale;
	float	vel;

	if ( PM_CheckWaterJump() ) {
		PM_WaterJumpMove();
		return;
	}
#if 0
	// jump = head for surface
	if ( pm->cmd.upmove >= 10 ) {
		if (pm->ps->velocity[2] > -300) {
			if ( pm->watertype & CONTENTS_WATER ) {
				pm->ps->velocity[2] = 100;
			} else if ( pm->watertype & CONTENTS_SLIME ) {
				pm->ps->velocity[2] = 80;
			} else {
				pm->ps->velocity[2] = 50;
			}
		}
	}
#endif
	PM_Friction ();

	scale = PM_CmdScale( &pm->cmd );
	//
	// user intentions
	//
	if ( !scale ) {
		wishvel[0] = 0;
		wishvel[1] = 0;
		wishvel[2] = -60;		// sink towards bottom
	} else {
		for (i=0 ; i<3 ; i++)
			wishvel[i] = scale * pml.forward[i]*pm->cmd.forwardmove + scale * pml.right[i]*pm->cmd.rightmove;

		wishvel[2] += scale * pm->cmd.upmove;
	}

	VectorCopy (wishvel, wishdir);
	wishspeed = VectorNormalize(wishdir);

	if ( wishspeed > pm->ps->speed * pm_swimScale ) {
		wishspeed = pm->ps->speed * pm_swimScale;
	}

	PM_Accelerate (wishdir, wishspeed, pm_wateraccelerate);

	// make sure we can go up slopes easily under water
	if ( pml.groundPlane && DotProduct( pm->ps->velocity, pml.groundTrace.plane.normal ) < 0 ) {
		vel = VectorLength(pm->ps->velocity);
		// slide along the ground plane
		PM_ClipVelocity (pm->ps->velocity, pml.groundTrace.plane.normal, 
			pm->ps->velocity, OVERCLIP );

		VectorNormalize(pm->ps->velocity);
		VectorScale(pm->ps->velocity, vel, pm->ps->velocity);
	}

	PM_SlideMove( qfalse );
}

#ifdef MISSIONPACK
/*
===================
PM_InvulnerabilityMove

Only with the invulnerability powerup
===================
*/
static void PM_InvulnerabilityMove( void ) {
	pm->cmd.forwardmove = 0;
	pm->cmd.rightmove = 0;
	pm->cmd.upmove = 0;
	VectorClear(pm->ps->velocity);
}
#endif

/*
===================
PM_FlyMove

Only with the flight powerup
===================
*/
static void PM_FlyMove( void ) {
	int		i;
	vec3_t	wishvel;
	float	wishspeed;
	vec3_t	wishdir;
	float	scale;

	// normal slowdown
	PM_Friction ();

	scale = PM_CmdScale( &pm->cmd );
	//
	// user intentions
	//
	if ( !scale ) {
		wishvel[0] = 0;
		wishvel[1] = 0;
		wishvel[2] = 0;
	} else {
		for (i=0 ; i<3 ; i++) {
			wishvel[i] = scale * pml.forward[i]*pm->cmd.forwardmove + scale * pml.right[i]*pm->cmd.rightmove;
		}

		wishvel[2] += scale * pm->cmd.upmove;
	}

	VectorCopy (wishvel, wishdir);
	wishspeed = VectorNormalize(wishdir);

	PM_Accelerate (wishdir, wishspeed, pm_flyaccelerate);

	PM_StepSlideMove( qfalse );
}


/*
===================
PM_AirMove

===================
*/
static void PM_AirMove( void ) {
	int			i;
	vec3_t		wishvel;
	float		fmove, smove;
	vec3_t		wishdir;
	float		wishspeed;
	float		scale;
	usercmd_t	cmd;

	PM_Friction();

	fmove = pm->cmd.forwardmove;
	smove = pm->cmd.rightmove;

	cmd = pm->cmd;
	scale = PM_CmdScale( &cmd );

	// set the movementDir so clients can rotate the legs for strafing
	PM_SetMovementDir();

	// project moves down to flat plane
	pml.forward[2] = 0;
	pml.right[2] = 0;
	VectorNormalize (pml.forward);
	VectorNormalize (pml.right);

	for ( i = 0 ; i < 2 ; i++ ) {
		wishvel[i] = pml.forward[i]*fmove + pml.right[i]*smove;
	}
	wishvel[2] = 0;

	VectorCopy (wishvel, wishdir);
	wishspeed = VectorNormalize(wishdir);
	wishspeed *= scale;

	// not on ground, so little effect on velocity
	PM_Accelerate (wishdir, wishspeed, pm_airaccelerate);

	// we may have a ground plane that is very steep, even
	// though we don't have a groundentity
	// slide along the steep plane
	if ( pml.groundPlane ) {
		PM_ClipVelocity (pm->ps->velocity, pml.groundTrace.plane.normal, 
			pm->ps->velocity, OVERCLIP );
	}

#if 0
	//ZOID:  If we are on the grapple, try stair-stepping
	//this allows a player to use the grapple to pull himself
	//over a ledge
	if (pm->ps->pm_flags & PMF_GRAPPLE_PULL)
		PM_StepSlideMove ( qtrue );
	else
		PM_SlideMove ( qtrue );
#endif

	PM_StepSlideMove ( qtrue );
}

/*
===================
PM_GrappleMove

===================
*/
static void PM_GrappleMove( void ) {
	vec3_t vel, v;
	float vlen;

	VectorScale(pml.forward, -16, v);
	VectorAdd(pm->ps->grapplePoint, v, v);
	VectorSubtract(v, pm->ps->origin, vel);
	vlen = VectorLength(vel);
	VectorNormalize( vel );

	if (vlen <= 100)
		VectorScale(vel, 10 * vlen, vel);
	else
		VectorScale(vel, 800, vel);

	VectorCopy(vel, pm->ps->velocity);

	pml.groundPlane = qfalse;
}

/*
===================
PM_WalkMove

===================
*/
static void PM_WalkMove( void ) {
	int			i;
	vec3_t		wishvel;
	float		fmove, smove;
	vec3_t		wishdir;
	float		wishspeed;
	float		scale;
	usercmd_t	cmd;
	float		accelerate;
	float		vel;

	if ( pm->waterlevel > 2 && DotProduct( pml.forward, pml.groundTrace.plane.normal ) > 0 ) {
		// begin swimming
		PM_WaterMove();
		return;
	}


	if ( PM_CheckJump () ) {
		if ( pm->ps->stats[STAT_RTCW_MODE] ) {
			int jumpDrain = 2000;
			if ( pm->ps->powerups[PW_NOFATIGUE] > 0 ) {
				if ( pm->ps->powerups[PW_NOFATIGUE] >= jumpDrain ) {
					pm->ps->powerups[PW_NOFATIGUE] -= jumpDrain;
					jumpDrain = 0;
				} else {
					jumpDrain -= pm->ps->powerups[PW_NOFATIGUE];
					pm->ps->powerups[PW_NOFATIGUE] = 0;
				}
			}
			if ( jumpDrain > 0 ) {
				pm->ps->stats[STAT_SPRINTTIME] -= jumpDrain;
				if ( pm->ps->stats[STAT_SPRINTTIME] < 0 ) {
					pm->ps->stats[STAT_SPRINTTIME] = 0;
				}
			}
		}
		// jumped away
		if ( pm->waterlevel > 1 ) {
			PM_WaterMove();
		} else {
			PM_AirMove();
		}
		return;
	}

	PM_Friction ();

	fmove = pm->cmd.forwardmove;
	smove = pm->cmd.rightmove;

	cmd = pm->cmd;
	scale = PM_CmdScale( &cmd );

	// set the movementDir so clients can rotate the legs for strafing
	PM_SetMovementDir();

	// project moves down to flat plane
	pml.forward[2] = 0;
	pml.right[2] = 0;

	// project the forward and right directions onto the ground plane
	PM_ClipVelocity (pml.forward, pml.groundTrace.plane.normal, pml.forward, OVERCLIP );
	PM_ClipVelocity (pml.right, pml.groundTrace.plane.normal, pml.right, OVERCLIP );
	//
	VectorNormalize (pml.forward);
	VectorNormalize (pml.right);

	for ( i = 0 ; i < 3 ; i++ ) {
		wishvel[i] = pml.forward[i]*fmove + pml.right[i]*smove;
	}
	// when going up or down slopes the wish velocity should Not be zero
//	wishvel[2] = 0;

	VectorCopy (wishvel, wishdir);
	wishspeed = VectorNormalize(wishdir);
	wishspeed *= scale;

	// clamp the speed lower if ducking
	if ( pm->ps->pm_flags & PMF_DUCKED ) {
		if ( wishspeed > pm->ps->speed * pm_duckScale ) {
			wishspeed = pm->ps->speed * pm_duckScale;
		}
	}

	// clamp the speed lower if wading or walking on the bottom
	if ( pm->waterlevel ) {
		float	waterScale;

		waterScale = pm->waterlevel / 3.0;
		waterScale = 1.0 - ( 1.0 - pm_swimScale ) * waterScale;
		if ( wishspeed > pm->ps->speed * waterScale ) {
			wishspeed = pm->ps->speed * waterScale;
		}
	}

	// when a player gets hit, they temporarily lose
	// full control, which allows them to be moved a bit
	if ( ( pml.groundTrace.surfaceFlags & SURF_SLICK ) || pm->ps->pm_flags & PMF_TIME_KNOCKBACK ) {
		accelerate = pm_airaccelerate;
	} else {
		accelerate = pm_accelerate;
	}

	PM_Accelerate (wishdir, wishspeed, accelerate);

	//Com_Printf("velocity = %1.1f %1.1f %1.1f\n", pm->ps->velocity[0], pm->ps->velocity[1], pm->ps->velocity[2]);
	//Com_Printf("velocity1 = %1.1f\n", VectorLength(pm->ps->velocity));

	if ( ( pml.groundTrace.surfaceFlags & SURF_SLICK ) || pm->ps->pm_flags & PMF_TIME_KNOCKBACK ) {
		pm->ps->velocity[2] -= pm->ps->gravity * pml.frametime;
	} else {
		// don't reset the z velocity for slopes
//		pm->ps->velocity[2] = 0;
	}

	vel = VectorLength(pm->ps->velocity);

	// slide along the ground plane
	PM_ClipVelocity (pm->ps->velocity, pml.groundTrace.plane.normal, 
		pm->ps->velocity, OVERCLIP );

	// don't decrease velocity when going up or down a slope
	VectorNormalize(pm->ps->velocity);
	VectorScale(pm->ps->velocity, vel, pm->ps->velocity);

	// don't do anything if standing still
	if (!pm->ps->velocity[0] && !pm->ps->velocity[1]) {
		return;
	}

	PM_StepSlideMove( qfalse );

	//Com_Printf("velocity2 = %1.1f\n", VectorLength(pm->ps->velocity));

}


/*
==============
PM_DeadMove
==============
*/
static void PM_DeadMove( void ) {
	float	forward;

	if ( !pml.walking ) {
		return;
	}

	// extra friction

	forward = VectorLength (pm->ps->velocity);
	forward -= 20;
	if ( forward <= 0 ) {
		VectorClear (pm->ps->velocity);
	} else {
		VectorNormalize (pm->ps->velocity);
		VectorScale (pm->ps->velocity, forward, pm->ps->velocity);
	}
}


/*
===============
PM_NoclipMove
===============
*/
static void PM_NoclipMove( void ) {
	float	speed, drop, friction, control, newspeed;
	int			i;
	vec3_t		wishvel;
	float		fmove, smove;
	vec3_t		wishdir;
	float		wishspeed;
	float		scale;

	pm->ps->viewheight = DEFAULT_VIEWHEIGHT;

	// friction

	speed = VectorLength (pm->ps->velocity);
	if (speed < 1)
	{
		VectorCopy (vec3_origin, pm->ps->velocity);
	}
	else
	{
		drop = 0;

		friction = pm_friction*1.5;	// extra friction
		control = speed < pm_stopspeed ? pm_stopspeed : speed;
		drop += control*friction*pml.frametime;

		// scale the velocity
		newspeed = speed - drop;
		if (newspeed < 0)
			newspeed = 0;
		newspeed /= speed;

		VectorScale (pm->ps->velocity, newspeed, pm->ps->velocity);
	}

	// accelerate
	scale = PM_CmdScale( &pm->cmd );

	fmove = pm->cmd.forwardmove;
	smove = pm->cmd.rightmove;
	
	for (i=0 ; i<3 ; i++)
		wishvel[i] = pml.forward[i]*fmove + pml.right[i]*smove;
	wishvel[2] += pm->cmd.upmove;

	VectorCopy (wishvel, wishdir);
	wishspeed = VectorNormalize(wishdir);
	wishspeed *= scale;

	PM_Accelerate( wishdir, wishspeed, pm_accelerate );

	// move
	VectorMA (pm->ps->origin, pml.frametime, pm->ps->velocity, pm->ps->origin);
}

//============================================================================

/*
================
PM_FootstepForSurface

Returns an event number appropriate for the groundsurface
================
*/
static int PM_FootstepForSurface( void ) {
	if ( pml.groundTrace.surfaceFlags & SURF_NOSTEPS ) {
		return 0;
	}
	if ( pml.groundTrace.surfaceFlags & SURF_METALSTEPS ) {
		return EV_FOOTSTEP_METAL;
	}
	return EV_FOOTSTEP;
}


/*
=================
PM_CrashLand

Check for hard landings that generate sound events
=================
*/
static void PM_CrashLand( void ) {
	float		delta;
	float		dist;
	float		vel, acc;
	float		t;
	float		a, b, c, den;

	// decide which landing animation to use
	if ( pm->ps->pm_flags & PMF_BACKWARDS_JUMP ) {
		PM_ForceLegsAnim( LEGS_LANDB );
	} else {
		PM_ForceLegsAnim( LEGS_LAND );
	}

	pm->ps->legsTimer = TIMER_LAND;

	// calculate the exact velocity on landing
	dist = pm->ps->origin[2] - pml.previous_origin[2];
	vel = pml.previous_velocity[2];
	acc = -pm->ps->gravity;

	a = acc / 2;
	b = vel;
	c = -dist;

	den =  b * b - 4 * a * c;
	if ( den < 0 ) {
		return;
	}
	t = (-b - sqrt( den ) ) / ( 2 * a );

	delta = vel + t * acc;
	delta = delta*delta * 0.0001;

	// ducking while falling doubles damage
	if ( pm->ps->pm_flags & PMF_DUCKED ) {
		delta *= 2;
	}

	// never take falling damage if completely underwater
	if ( pm->waterlevel == 3 ) {
		return;
	}

	// reduce falling damage if there is standing water
	if ( pm->waterlevel == 2 ) {
		delta *= 0.25;
	}
	if ( pm->waterlevel == 1 ) {
		delta *= 0.5;
	}

	if ( delta < 1 ) {
		return;
	}

	// create a local entity event to play the sound

	// SURF_NODAMAGE is used for bounce pads where you don't ever
	// want to take damage or play a crunch sound
	if ( !(pml.groundTrace.surfaceFlags & SURF_NODAMAGE) )  {
		if ( delta > 60 ) {
			PM_AddEvent( EV_FALL_FAR );
		} else if ( delta > 40 ) {
			// this is a pain grunt, so don't play it if dead
			if ( pm->ps->stats[STAT_HEALTH] > 0 ) {
				PM_AddEvent( EV_FALL_MEDIUM );
			}
		} else if ( delta > 7 ) {
			PM_AddEvent( EV_FALL_SHORT );
		} else {
			PM_AddEvent( PM_FootstepForSurface() );
		}
	}

	// start footstep cycle over
	pm->ps->bobCycle = 0;
}

/*
=============
PM_CheckStuck
=============
*/
/*
void PM_CheckStuck(void) {
	trace_t trace;

	pm->trace (&trace, pm->ps->origin, pm->mins, pm->maxs, pm->ps->origin, pm->ps->clientNum, pm->tracemask);
	if (trace.allsolid) {
		//int shit = qtrue;
	}
}
*/

/*
=============
PM_CorrectAllSolid
=============
*/
static int PM_CorrectAllSolid( trace_t *trace ) {
	int			i, j, k;
	vec3_t		point;

	if ( pm->debugLevel ) {
		Com_Printf("%i:allsolid\n", c_pmove);
	}

	// jitter around
	for (i = -1; i <= 1; i++) {
		for (j = -1; j <= 1; j++) {
			for (k = -1; k <= 1; k++) {
				VectorCopy(pm->ps->origin, point);
				point[0] += (float) i;
				point[1] += (float) j;
				point[2] += (float) k;
				pm->trace (trace, point, pm->mins, pm->maxs, point, pm->ps->clientNum, pm->tracemask);
				if ( !trace->allsolid ) {
					point[0] = pm->ps->origin[0];
					point[1] = pm->ps->origin[1];
					point[2] = pm->ps->origin[2] - 0.25;

					pm->trace (trace, pm->ps->origin, pm->mins, pm->maxs, point, pm->ps->clientNum, pm->tracemask);
					pml.groundTrace = *trace;
					return qtrue;
				}
			}
		}
	}

	pm->ps->groundEntityNum = ENTITYNUM_NONE;
	pml.groundPlane = qfalse;
	pml.walking = qfalse;

	return qfalse;
}


/*
=============
PM_GroundTraceMissed

The ground trace didn't hit a surface, so we are in freefall
=============
*/
static void PM_GroundTraceMissed( void ) {
	trace_t		trace;
	vec3_t		point;

	if ( pm->ps->groundEntityNum != ENTITYNUM_NONE ) {
		// we just transitioned into freefall
		if ( pm->debugLevel ) {
			Com_Printf("%i:lift\n", c_pmove);
		}

		// if they aren't in a jumping animation and the ground is a ways away, force into it
		// if we didn't do the trace, the player would be backflipping down staircases
		VectorCopy( pm->ps->origin, point );
		point[2] -= 64;

		pm->trace (&trace, pm->ps->origin, pm->mins, pm->maxs, point, pm->ps->clientNum, pm->tracemask);
		if ( trace.fraction == 1.0 ) {
			if ( pm->cmd.forwardmove >= 0 ) {
				PM_ForceLegsAnim( LEGS_JUMP );
				pm->ps->pm_flags &= ~PMF_BACKWARDS_JUMP;
			} else {
				PM_ForceLegsAnim( LEGS_JUMPB );
				pm->ps->pm_flags |= PMF_BACKWARDS_JUMP;
			}
		}
	}

	pm->ps->groundEntityNum = ENTITYNUM_NONE;
	pml.groundPlane = qfalse;
	pml.walking = qfalse;
}


/*
=============
PM_GroundTrace
=============
*/
static void PM_GroundTrace( void ) {
	vec3_t		point;
	trace_t		trace;

	point[0] = pm->ps->origin[0];
	point[1] = pm->ps->origin[1];
	point[2] = pm->ps->origin[2] - 0.25;

	pm->trace (&trace, pm->ps->origin, pm->mins, pm->maxs, point, pm->ps->clientNum, pm->tracemask);
	pml.groundTrace = trace;

	// do something corrective if the trace starts in a solid...
	if ( trace.allsolid ) {
		if ( !PM_CorrectAllSolid(&trace) )
			return;
	}

	// if the trace didn't hit anything, we are in free fall
	if ( trace.fraction == 1.0 ) {
		PM_GroundTraceMissed();
		pml.groundPlane = qfalse;
		pml.walking = qfalse;
		return;
	}

	// check if getting thrown off the ground
	if ( pm->ps->velocity[2] > 0 && DotProduct( pm->ps->velocity, trace.plane.normal ) > 10 ) {
		if ( pm->debugLevel ) {
			Com_Printf("%i:kickoff\n", c_pmove);
		}
		// go into jump animation
		if ( pm->cmd.forwardmove >= 0 ) {
			PM_ForceLegsAnim( LEGS_JUMP );
			pm->ps->pm_flags &= ~PMF_BACKWARDS_JUMP;
		} else {
			PM_ForceLegsAnim( LEGS_JUMPB );
			pm->ps->pm_flags |= PMF_BACKWARDS_JUMP;
		}

		pm->ps->groundEntityNum = ENTITYNUM_NONE;
		pml.groundPlane = qfalse;
		pml.walking = qfalse;
		return;
	}
	
	// slopes that are too steep will not be considered onground
	if ( trace.plane.normal[2] < MIN_WALK_NORMAL ) {
		if ( pm->debugLevel ) {
			Com_Printf("%i:steep\n", c_pmove);
		}
		// FIXME: if they can't slide down the slope, let them
		// walk (sharp crevices)
		pm->ps->groundEntityNum = ENTITYNUM_NONE;
		pml.groundPlane = qtrue;
		pml.walking = qfalse;
		return;
	}

	pml.groundPlane = qtrue;
	pml.walking = qtrue;

	// hitting solid ground will end a waterjump
	if (pm->ps->pm_flags & PMF_TIME_WATERJUMP)
	{
		pm->ps->pm_flags &= ~(PMF_TIME_WATERJUMP | PMF_TIME_LAND);
		pm->ps->pm_time = 0;
	}

	if ( pm->ps->groundEntityNum == ENTITYNUM_NONE ) {
		// just hit the ground
		if ( pm->debugLevel ) {
			Com_Printf("%i:Land\n", c_pmove);
		}
		
		PM_CrashLand();

		// don't do landing time if we were just going down a slope
		if ( pml.previous_velocity[2] < -200 ) {
			// don't allow another jump for a little while
			pm->ps->pm_flags |= PMF_TIME_LAND;
			pm->ps->pm_time = 250;
		}
	}

	pm->ps->groundEntityNum = trace.entityNum;

	// don't reset the z velocity for slopes
//	pm->ps->velocity[2] = 0;

	PM_AddTouchEnt( trace.entityNum );
}


/*
=============
PM_SetWaterLevel	FIXME: avoid this twice?  certainly if not moving
=============
*/
static void PM_SetWaterLevel( void ) {
	vec3_t		point;
	int			cont;
	int			sample1;
	int			sample2;

	//
	// get waterlevel, accounting for ducking
	//
	pm->waterlevel = 0;
	pm->watertype = 0;

	point[0] = pm->ps->origin[0];
	point[1] = pm->ps->origin[1];
	point[2] = pm->ps->origin[2] + MINS_Z + 1;	
	cont = pm->pointcontents( point, pm->ps->clientNum );

	if ( cont & MASK_WATER ) {
		sample2 = pm->ps->viewheight - MINS_Z;
		sample1 = sample2 / 2;

		pm->watertype = cont;
		pm->waterlevel = 1;
		point[2] = pm->ps->origin[2] + MINS_Z + sample1;
		cont = pm->pointcontents (point, pm->ps->clientNum );
		if ( cont & MASK_WATER ) {
			pm->waterlevel = 2;
			point[2] = pm->ps->origin[2] + MINS_Z + sample2;
			cont = pm->pointcontents (point, pm->ps->clientNum );
			if ( cont & MASK_WATER ){
				pm->waterlevel = 3;
			}
		}
	}

}

/*
==============
PM_CheckDuck

Sets mins, maxs, and pm->ps->viewheight
==============
*/
static void PM_CheckDuck (void)
{
	trace_t	trace;

	if ( pm->ps->powerups[PW_INVULNERABILITY] ) {
		if ( pm->ps->pm_flags & PMF_INVULEXPAND ) {
			// invulnerability sphere has a 42 units radius
			VectorSet( pm->mins, -INVUL_RADIUS, -INVUL_RADIUS, -INVUL_RADIUS );
			VectorSet( pm->maxs, INVUL_RADIUS, INVUL_RADIUS, INVUL_RADIUS );
		}
		else {
			VectorSet( pm->mins, -PLAYER_WIDTH, -PLAYER_WIDTH, MINS_Z );
			VectorSet( pm->maxs, PLAYER_WIDTH, PLAYER_WIDTH, 16 );
		}
		pm->ps->pm_flags |= PMF_DUCKED;
		pm->ps->viewheight = CROUCH_VIEWHEIGHT;
		return;
	}
	pm->ps->pm_flags &= ~PMF_INVULEXPAND;

	pm->mins[0] = -PLAYER_WIDTH;
	pm->mins[1] = -PLAYER_WIDTH;

	pm->maxs[0] = PLAYER_WIDTH;
	pm->maxs[1] = PLAYER_WIDTH;

	pm->mins[2] = MINS_Z;

	if (pm->ps->pm_type == PM_DEAD)
	{
		pm->maxs[2] = DEAD_HEIGHT;
		pm->ps->viewheight = DEAD_VIEWHEIGHT;
		return;
	}

	if (pm->cmd.upmove < 0)
	{	// duck
		pm->ps->pm_flags |= PMF_DUCKED;
	}
	else
	{	// stand up if possible
		if (pm->ps->pm_flags & PMF_DUCKED)
		{
			// try to stand up
			pm->maxs[2] = DEFAULT_HEIGHT;
			pm->trace (&trace, pm->ps->origin, pm->mins, pm->maxs, pm->ps->origin, pm->ps->clientNum, pm->tracemask );
			if (!trace.allsolid)
				pm->ps->pm_flags &= ~PMF_DUCKED;
		}
	}

	if (pm->ps->pm_flags & PMF_DUCKED)
	{
		pm->maxs[2] = CROUCH_HEIGHT;
		pm->ps->viewheight = CROUCH_VIEWHEIGHT;
	}
	else
	{
		pm->maxs[2] = DEFAULT_HEIGHT;
		pm->ps->viewheight = DEFAULT_VIEWHEIGHT;
	}
}



//===================================================================


/*
===============
PM_Footsteps
===============
*/
static void PM_Footsteps( void ) {
	float		bobmove;
	int			old;
	qboolean	footstep;

	//
	// calculate speed and cycle to be used for
	// all cyclic walking effects
	//
	pm->xyspeed = sqrt( pm->ps->velocity[0] * pm->ps->velocity[0]
		+  pm->ps->velocity[1] * pm->ps->velocity[1] );

	if ( pm->ps->groundEntityNum == ENTITYNUM_NONE ) {

		if ( pm->ps->powerups[PW_INVULNERABILITY] ) {
			PM_ContinueLegsAnim( LEGS_IDLECR );
		}
		// RTCW ladder climbing rung footsteps
		if ( ( pm->ps->pm_flags & PMF_LADDER ) && fabs( pm->ps->velocity[2] ) > 10.0f ) {
			PM_ContinueLegsAnim( pm->ps->velocity[2] >= 0.0f ? LEGS_WALK : LEGS_BACKWALK );
			old = pm->ps->bobCycle;
			pm->ps->bobCycle = (int)( old + 0.36f * pml.msec ) & 255;
			if ( ( ( old + 64 ) ^ ( pm->ps->bobCycle + 64 ) ) & 128 ) {
				if ( !pm->noFootsteps ) {
					PM_AddEvent( EV_FOOTSTEP_METAL );
				}
			}
			return;
		}
		// airborne leaves position in cycle intact, but doesn't advance
		if ( pm->waterlevel > 1 ) {
			PM_ContinueLegsAnim( LEGS_SWIM );
		}
		return;
	}

	// if not trying to move
	if ( !pm->cmd.forwardmove && !pm->cmd.rightmove ) {
		if (  pm->xyspeed < 5 ) {
			pm->ps->bobCycle = 0;	// start at beginning of cycle again
			if ( pm->ps->pm_flags & PMF_DUCKED ) {
				PM_ContinueLegsAnim( LEGS_IDLECR );
			} else {
				PM_ContinueLegsAnim( LEGS_IDLE );
			}
		}
		return;
	}
	

	footstep = qfalse;

	if ( pm->ps->pm_flags & PMF_DUCKED ) {
		bobmove = 0.5;	// ducked characters bob much faster
		if ( pm->ps->pm_flags & PMF_BACKWARDS_RUN ) {
			PM_ContinueLegsAnim( LEGS_BACKCR );
		}
		else {
			PM_ContinueLegsAnim( LEGS_WALKCR );
		}
		// ducked characters never play footsteps
	/*
	} else 	if ( pm->ps->pm_flags & PMF_BACKWARDS_RUN ) {
		if ( !( pm->cmd.buttons & BUTTON_WALKING ) ) {
			bobmove = 0.4;	// faster speeds bob faster
			footstep = qtrue;
		} else {
			bobmove = 0.3;
		}
		PM_ContinueLegsAnim( LEGS_BACK );
	*/
	} else {
		if ( !( pm->cmd.buttons & BUTTON_WALKING ) ) {
			bobmove = 0.4f;	// faster speeds bob faster
			if ( pm->ps->pm_flags & PMF_BACKWARDS_RUN ) {
				PM_ContinueLegsAnim( LEGS_BACK );
			}
			else {
				PM_ContinueLegsAnim( LEGS_RUN );
			}
			footstep = qtrue;
		} else {
			bobmove = 0.3f;	// walking bobs slow
			if ( pm->ps->pm_flags & PMF_BACKWARDS_RUN ) {
				PM_ContinueLegsAnim( LEGS_BACKWALK );
			}
			else {
				PM_ContinueLegsAnim( LEGS_WALK );
			}
		}
	}

	// check for footstep / splash sounds
	old = pm->ps->bobCycle;
	pm->ps->bobCycle = (int)( old + bobmove * pml.msec ) & 255;

	// if we just crossed a cycle boundary, play an appropriate footstep event
	if ( ( ( old + 64 ) ^ ( pm->ps->bobCycle + 64 ) ) & 128 ) {
		if ( pm->waterlevel == 0 ) {
			// on ground will only play sounds if running
			if ( footstep && !pm->noFootsteps ) {
				PM_AddEvent( PM_FootstepForSurface() );
			}
		} else if ( pm->waterlevel == 1 ) {
			// splashing
			PM_AddEvent( EV_FOOTSPLASH );
		} else if ( pm->waterlevel == 2 ) {
			// wading / swimming at surface
			PM_AddEvent( EV_SWIM );
		} else if ( pm->waterlevel == 3 ) {
			// no sound when completely underwater

		}
	}
}

/*
==============
PM_WaterEvents

Generate sound events for entering and leaving water
==============
*/
static void PM_WaterEvents( void ) {		// FIXME?
	//
	// if just entered a water volume, play a sound
	//
	if (!pml.previous_waterlevel && pm->waterlevel) {
		PM_AddEvent( EV_WATER_TOUCH );
	}

	//
	// if just completely exited a water volume, play a sound
	//
	if (pml.previous_waterlevel && !pm->waterlevel) {
		PM_AddEvent( EV_WATER_LEAVE );
	}

	//
	// check for head just going under water
	//
	if (pml.previous_waterlevel != 3 && pm->waterlevel == 3) {
		PM_AddEvent( EV_WATER_UNDER );
	}

	//
	// check for head just coming out of water
	//
	if (pml.previous_waterlevel == 3 && pm->waterlevel != 3) {
		PM_AddEvent( EV_WATER_CLEAR );
	}
}


static void PM_StartWeaponAnim( int anim ) {
	if ( pm->ps->pm_type >= PM_DEAD ) {
		return;
	}
	pm->ps->weapAnim = ( ( pm->ps->weapAnim & ANIM_TOGGLEBIT ) ^ ANIM_TOGGLEBIT ) | anim;
}

static void PM_ContinueWeaponAnim( int anim ) {
	if ( ( pm->ps->weapAnim & ~ANIM_TOGGLEBIT ) == anim ) {
		return;
	}
	PM_StartWeaponAnim( anim );
}

/*
===============
PM_BeginWeaponChange
===============
*/
static void PM_BeginWeaponChange( int weapon ) {
	if ( weapon <= WP_NONE || weapon >= WP_NUM_WEAPONS ) {
		return;
	}

	if ( !BG_PlayerHasWeapon( pm->ps, weapon ) ) {
		return;
	}
	
	if ( pm->ps->weaponstate == WEAPON_DROPPING ) {
		return;
	}

	PM_AddEvent( EV_CHANGE_WEAPON );
	pm->ps->weaponstate = WEAPON_DROPPING;
	pm->ps->weaponTime += 200;
	PM_StartTorsoAnim( TORSO_DROP );
}


/*
===============
PM_FinishWeaponChange
===============
*/
static void PM_FinishWeaponChange( void ) {
	int		weapon;

	weapon = pm->cmd.weapon;
	if ( weapon < WP_NONE || weapon >= WP_NUM_WEAPONS ) {
		weapon = WP_NONE;
	}

	if ( !BG_PlayerHasWeapon( pm->ps, weapon ) ) {
		weapon = WP_NONE;
	}

	pm->ps->weapon = weapon;
	pm->ps->weaponstate = WEAPON_RAISING;
	pm->ps->weaponTime += 250;
	PM_StartTorsoAnim( TORSO_RAISE );
	if ( BG_IsRtcwWeapon( weapon ) ) {
		PM_StartWeaponAnim( WEAP_RAISE );
	}
}

/*
==============
RTCW Magazine Reload, Alt-Mode Switch, Barrel Heat & Accuracy Spread
==============
*/
static void PM_BeginWeaponReload( int weapon ) {
	if ( pm->ps->weaponstate != WEAPON_READY && pm->ps->weaponstate != WEAPON_FIRING ) {
		return;
	}
	if ( !BG_IsRtcwWeapon( weapon ) ) {
		return;
	}
	if ( pm->ps->eFlags & EF_MELEE_ACTIVE ) {
		return;
	}
	if ( weapon == WP_RTCW_KNIFE || weapon == WP_TESLA || weapon == WP_FLAMETHROWER ) {
		return;
	}

	PM_ContinueWeaponAnim( WEAP_RELOAD1 );
	PM_StartTorsoAnim( TORSO_DROP );

	if ( pm->ps->weaponstate == WEAPON_READY ) {
		pm->ps->weaponTime += ammoTable[weapon].reloadTime;
	} else if ( pm->ps->weaponTime < ammoTable[weapon].reloadTime ) {
		pm->ps->weaponTime += ( ammoTable[weapon].reloadTime - pm->ps->weaponTime );
	}

	pm->ps->weaponstate = WEAPON_RELOADING;
	PM_AddEvent( EV_FILL_CLIP );
}

static void PM_BeginWeaponChangeRtcw( int oldweapon, int newweapon, qboolean reload ) {
	int switchtime;
	qboolean altswitch, showdrop;

	if ( newweapon <= WP_NONE || newweapon >= WP_NUM_WEAPONS ) {
		return;
	}
	if ( !BG_PlayerHasWeapon( pm->ps, newweapon ) ) {
		return;
	}
	if ( pm->ps->weaponstate == WEAPON_DROPPING || pm->ps->weaponstate == WEAPON_DROPPING_TORELOAD ) {
		return;
	}

	pm->ps->stats[STAT_GRENADETIME] = 0;

	if ( !oldweapon ) {
		pm->ps->weaponDelay = 0;
		pm->ps->weaponTime = 0;
		pm->ps->weaponstate = WEAPON_RAISING;
		pm->ps->weapon = newweapon;
		PM_StartWeaponAnim( WEAP_RAISE );
		return;
	}

	altswitch = ( newweapon == weapAlts[oldweapon] ) ? qtrue : qfalse;
	showdrop = qtrue;
	if ( ( oldweapon == WP_RTCW_GRENADE || oldweapon == WP_RTCW_PINEAPPLE ||
		   oldweapon == WP_RTCW_DYNAMITE || oldweapon == WP_PANZERFAUST ) &&
		 !pm->ps->ammoclip[oldweapon] ) {
		showdrop = qfalse;
	}

	PM_AddEvent( EV_CHANGE_WEAPON );
	if ( altswitch ) {
		PM_StartWeaponAnim( WEAP_ALTSWITCHFROM );
	} else if ( showdrop ) {
		PM_StartWeaponAnim( WEAP_DROP );
	}
	PM_StartTorsoAnim( TORSO_DROP );

	pm->ps->weaponstate = reload ? WEAPON_DROPPING_TORELOAD : WEAPON_DROPPING;

	switchtime = 250;
	if ( altswitch ) {
		if ( oldweapon == WP_LUGER || oldweapon == WP_FG42 || oldweapon == WP_FG42SCOPE ) {
			switchtime = 50;
		} else if ( oldweapon == WP_SILENCER ) {
			switchtime = 1200;
		}
	}
	pm->ps->weaponTime += switchtime;
}

static void PM_FinishWeaponChangeRtcw( void ) {
	int oldweapon, newweapon, switchtime;

	newweapon = pm->cmd.weapon;
	if ( newweapon <= WP_NONE || newweapon >= WP_NUM_WEAPONS || !BG_PlayerHasWeapon( pm->ps, newweapon ) ) {
		newweapon = WP_NONE;
	}

	oldweapon = pm->ps->weapon;
	pm->ps->weapon = newweapon;

	if ( pm->ps->weaponstate == WEAPON_DROPPING_TORELOAD ) {
		pm->ps->weaponstate = WEAPON_RAISING_TORELOAD;
	} else {
		pm->ps->weaponstate = WEAPON_RAISING;
	}

	if ( newweapon == WP_SNOOPERSCOPE || newweapon == WP_SNIPERRIFLE || newweapon == WP_FG42SCOPE ) {
		pm->ps->aimSpreadScale = 255;
		pm->ps->aimSpreadScaleFloat = 255.0f;
	}

	if ( oldweapon == newweapon ) {
		return;
	}

	switchtime = 250;
	if ( newweapon == weapAlts[oldweapon] ) {
		if ( newweapon == WP_LUGER || newweapon == WP_FG42 || newweapon == WP_FG42SCOPE ) {
			switchtime = 50;
		} else if ( newweapon == WP_SILENCER ) {
			switchtime = 1190;
		}
	}
	pm->ps->weaponTime += switchtime;
	PM_StartTorsoAnim( TORSO_RAISE );

	if ( weapAlts[oldweapon] == newweapon ) {
		PM_StartWeaponAnim( WEAP_ALTSWITCHTO );
	} else {
		PM_StartWeaponAnim( WEAP_RAISE );
	}
}

static void PM_ReloadClip( int weapon ) {
	int ammoreserve, ammoclip, ammomove;
	int ammoWeap = BG_FindAmmoForWeapon( weapon );
	int clipWeap = BG_FindClipForWeapon( weapon );

	ammoreserve = pm->ps->ammo[ammoWeap];
	ammoclip = pm->ps->ammoclip[clipWeap];
	ammomove = ammoTable[weapon].maxclip - ammoclip;
	if ( ammoreserve < ammomove ) {
		ammomove = ammoreserve;
	}
	if ( ammomove > 0 ) {
		pm->ps->ammo[ammoWeap] -= ammomove;
		pm->ps->ammoclip[clipWeap] += ammomove;
	}
	if ( weapon == WP_AKIMBO ) {
		PM_ReloadClip( WP_COLT );
	}
}

static void PM_FinishWeaponReload( void ) {
	PM_ReloadClip( pm->ps->weapon );
	pm->ps->weaponstate = WEAPON_READY;
	PM_StartWeaponAnim( WEAP_IDLE1 );
}

static void PM_CheckForReload( int weapon ) {
	qboolean reloadRequested;
	qboolean doReload = qfalse;
	int clipWeap, ammoWeap;

	if ( !BG_IsRtcwWeapon( weapon ) || BG_IsClipOnlyWeapon( weapon ) || weapon == WP_RTCW_KNIFE ) {
		return;
	}

	reloadRequested = ( pm->cmd.buttons & BUTTON_RELOAD ) ? qtrue : qfalse;

	switch ( pm->ps->weaponstate ) {
	case WEAPON_RAISING:
	case WEAPON_RAISING_TORELOAD:
	case WEAPON_DROPPING:
	case WEAPON_DROPPING_TORELOAD:
	case WEAPON_RELOADING:
		return;
	default:
		break;
	}

	clipWeap = BG_FindClipForWeapon( weapon );
	ammoWeap = BG_FindAmmoForWeapon( weapon );

	if ( weapon == WP_SNOOPERSCOPE || weapon == WP_SNIPERRIFLE || weapon == WP_FG42SCOPE ) {
		if ( reloadRequested ) {
			doReload = pm->ps->ammo[ammoWeap] > 0 ? qtrue : qfalse;
			PM_BeginWeaponChangeRtcw( weapon, weapAlts[weapon], doReload );
		}
		return;
	}

	if ( reloadRequested ) {
		if ( pm->ps->ammo[ammoWeap] > 0 ) {
			if ( pm->ps->ammoclip[clipWeap] < ammoTable[weapon].maxclip ) {
				doReload = qtrue;
			}
			if ( weapon == WP_AKIMBO && pm->ps->ammoclip[WP_COLT] < ammoTable[WP_COLT].maxclip ) {
				doReload = qtrue;
			}
		}
	} else if ( !pm->ps->ammoclip[clipWeap] && pm->ps->ammo[ammoWeap] > 0 ) {
		if ( weapon == WP_AKIMBO ) {
			if ( !pm->ps->ammoclip[WP_COLT] ) {
				doReload = qtrue;
			}
		} else {
			doReload = qtrue;
		}
	}

	if ( doReload ) {
		PM_BeginWeaponReload( weapon );
	}
}

static void PM_WeaponUseAmmo( int wp, int amount ) {
	int takeweapon = BG_FindClipForWeapon( wp );
	if ( wp == WP_AKIMBO ) {
		if ( !BG_AkimboFireSequence( wp, pm->ps->ammoclip[WP_AKIMBO], pm->ps->ammoclip[WP_COLT] ) ) {
			takeweapon = WP_COLT;
		}
	}
	pm->ps->ammoclip[takeweapon] -= amount;
}

static int PM_WeaponAmmoAvailable( int wp ) {
	int takeweapon = BG_FindClipForWeapon( wp );
	if ( wp == WP_AKIMBO ) {
		if ( !BG_AkimboFireSequence( wp, pm->ps->ammoclip[WP_AKIMBO], pm->ps->ammoclip[WP_COLT] ) ) {
			takeweapon = WP_COLT;
		}
	}
	return pm->ps->ammoclip[takeweapon];
}

static int PM_WeaponClipEmpty( int wp ) {
	if ( wp == WP_AKIMBO ) {
		return ( !pm->ps->ammoclip[WP_AKIMBO] && !pm->ps->ammoclip[WP_COLT] ) ? 1 : 0;
	}
	return ( !pm->ps->ammoclip[BG_FindClipForWeapon( wp )] ) ? 1 : 0;
}

static void PM_CoolWeapons( void ) {
	int wp;
	for ( wp = WP_RTCW_KNIFE; wp < WP_NUM_WEAPONS; wp++ ) {
		if ( BG_PlayerHasWeapon( pm->ps, wp ) && pm->ps->weapHeat[wp] > 0 ) {
			pm->ps->weapHeat[wp] -= (int)( (float)ammoTable[wp].coolRate * pml.frametime );
			if ( pm->ps->weapHeat[wp] < 0 ) {
				pm->ps->weapHeat[wp] = 0;
			}
		}
	}
	if ( pm->ps->weapon > 0 && pm->ps->weapon < MAX_WEAPONS && ammoTable[pm->ps->weapon].maxHeat > 0 ) {
		int cur = (int)( ( (float)pm->ps->weapHeat[pm->ps->weapon] / (float)ammoTable[pm->ps->weapon].maxHeat ) * 255.0f );
		if ( cur < 0 ) {
			cur = 0;
		} else if ( cur > 255 ) {
			cur = 255;
		}
		pm->ps->curWeapHeat = cur;
	} else {
		pm->ps->curWeapHeat = 0;
	}
}

static void PM_AdjustAimSpreadScale( void ) {
	float increase, decrease, wpnScale;

	if ( pml.frametime <= 0.0f ) {
		return;
	}

	wpnScale = 0.0f;
	switch ( pm->ps->weapon ) {
	case WP_LUGER:
	case WP_SILENCER:
	case WP_AKIMBO:
	case WP_MAUSER:
	case WP_GARAND:
	case WP_MP40:
		wpnScale = 0.5f;
		break;
	case WP_COLT:
	case WP_THOMPSON:
		wpnScale = 0.4f;
		break;
	case WP_STEN:
	case WP_PANZERFAUST:
		wpnScale = 0.6f;
		break;
	case WP_FG42SCOPE:
		wpnScale = 0.7f;
		break;
	case WP_FG42:
	case WP_VENOM:
		wpnScale = 0.9f;
		break;
	case WP_SNIPERRIFLE:
		wpnScale = 10.0f;
		break;
	case WP_SNOOPERSCOPE:
		wpnScale = 8.0f;
		break;
	default:
		break;
	}

	if ( wpnScale > 0.0f ) {
		if ( ( pm->ps->pm_flags & PMF_DUCKED ) && pm->ps->groundEntityNum != ENTITYNUM_NONE ) {
			wpnScale *= 0.5f;
		}
		decrease = ( pml.frametime * 200.0f ) / wpnScale;
		increase = 0.0f;
		if ( pm->ps->weapon == WP_SNIPERRIFLE || pm->ps->weapon == WP_SNOOPERSCOPE || pm->ps->weapon == WP_FG42SCOPE ) {
			float moveSpeed = fabs( pm->ps->velocity[0] ) + fabs( pm->ps->velocity[1] );
			if ( moveSpeed > 10.0f ) {
				increase = pml.frametime * moveSpeed * 2.5f;
			}
		}
	} else {
		increase = 0.0f;
		decrease = 200.0f * pml.frametime;
	}

	pm->ps->aimSpreadScaleFloat += ( increase - decrease );
	if ( pm->ps->aimSpreadScaleFloat < 0.0f ) {
		pm->ps->aimSpreadScaleFloat = 0.0f;
	} else if ( pm->ps->aimSpreadScaleFloat > 255.0f ) {
		pm->ps->aimSpreadScaleFloat = 255.0f;
	}
	pm->ps->aimSpreadScale = (int)pm->ps->aimSpreadScaleFloat;
}

static void PM_WeaponRtcw( void ) {
	int addTime;
	int ammoNeeded;
	qboolean delayedFire = qfalse;
	int aimSpreadScaleAdd = 0;
	int weapattackanim;
	qboolean akimboFire;
	qboolean isFiringState;

	if ( pm->ps->pm_flags & PMF_RESPAWNED ) {
		return;
	}
	if ( pm->ps->persistant[PERS_TEAM] == TEAM_SPECTATOR ) {
		return;
	}
	if ( pm->ps->stats[STAT_HEALTH] <= 0 ) {
		pm->ps->stats[STAT_GRENADETIME] = 0;
		pm->ps->weapon = WP_NONE;
		return;
	}

	if ( pm->ps->venomTime > 0 ) {
		pm->ps->venomTime -= pml.msec;
		if ( pm->ps->venomTime < 0 ) {
			pm->ps->venomTime = 0;
		}
	}

	PM_CoolWeapons();
	PM_AdjustAimSpreadScale();

	// check for item using
	if ( pm->cmd.buttons & BUTTON_USE_HOLDABLE ) {
		if ( !( pm->ps->pm_flags & PMF_USE_ITEM_HELD ) ) {
			if ( pm->ps->stats[STAT_HOLDABLE_ITEM] ) {
				int holdTag = bg_itemlist[pm->ps->stats[STAT_HOLDABLE_ITEM]].giTag;
				pm->ps->pm_flags |= PMF_USE_ITEM_HELD;
				PM_AddEvent( EV_USE_ITEM0 + holdTag );
				if ( holdTag == HI_STAMINA ) {
					pm->ps->powerups[PW_NOFATIGUE] += RTCW_SPRINTTIME;
					if ( pm->ps->powerups[PW_NOFATIGUE] > RTCW_BONUSTIME ) {
						pm->ps->powerups[PW_NOFATIGUE] = RTCW_BONUSTIME;
					}
				}
				pm->ps->stats[STAT_HOLDABLE_ITEM] = 0;
			}
			return;
		}
	} else {
		pm->ps->pm_flags &= ~PMF_USE_ITEM_HELD;
	}

	// cannot fire or switch weapons while carrying an RTCW prop in both hands
	if ( pm->ps->eFlags & EF_MELEE_ACTIVE ) {
		if ( pm->ps->weaponTime > 0 ) {
			pm->ps->weaponTime -= pml.msec;
			if ( pm->ps->weaponTime < 0 ) {
				pm->ps->weaponTime = 0;
			}
		}
		return;
	}

	akimboFire = BG_AkimboFireSequence( pm->ps->weapon, pm->ps->ammoclip[WP_AKIMBO], pm->ps->ammoclip[WP_COLT] );
	isFiringState = ( pm->ps->weaponstate == WEAPON_FIRING || pm->ps->weaponstate == WEAPON_FIRINGALT ) ? qtrue : qfalse;

	// RTCW hand grenades & timed dynamite: cook fuse while holding +attack, release to hurl/plant
	if ( pm->ps->weapon == WP_RTCW_GRENADE ||
		 pm->ps->weapon == WP_RTCW_PINEAPPLE ||
		 pm->ps->weapon == WP_RTCW_DYNAMITE ) {
		if ( pm->ps->stats[STAT_GRENADETIME] > 0 ) {
			if ( pm->ps->weapon == WP_RTCW_DYNAMITE ) {
				pm->ps->stats[STAT_GRENADETIME] += pml.msec;
				if ( pm->ps->stats[STAT_GRENADETIME] > 8000 ) {
					int fuseTicks = 160;
					pm->ps->stats[STAT_GRENADETIME] = 0;
					pm->ps->weaponDelay = 0;
					PM_WeaponUseAmmo( pm->ps->weapon, 1 );
					PM_StartTorsoAnim( TORSO_ATTACK );
					BG_AddPredictableEventToPlayerstate(
						PM_WeaponClipEmpty( pm->ps->weapon ) ? EV_FIRE_WEAPON_LASTSHOT : EV_FIRE_WEAPON,
						fuseTicks, pm->ps );
					if ( !PM_WeaponClipEmpty( pm->ps->weapon ) ) {
						pm->ps->weaponstate = WEAPON_RAISING;
						pm->ps->weaponTime = 750;
						PM_StartWeaponAnim( WEAP_RAISE );
					} else {
						pm->ps->weaponstate = WEAPON_READY;
						pm->ps->weaponTime = 500;
						PM_AddEvent( EV_NOAMMO );
					}
					return;
				}
			} else {
				pm->ps->stats[STAT_GRENADETIME] -= pml.msec;
				if ( pm->ps->stats[STAT_GRENADETIME] <= 0 ) {
					pm->ps->stats[STAT_GRENADETIME] = 0;
					pm->ps->weaponDelay = 0;
					PM_WeaponUseAmmo( pm->ps->weapon, 1 );
					PM_AddEvent( EV_GRENADE_SUICIDE );
					if ( !PM_WeaponClipEmpty( pm->ps->weapon ) ) {
						pm->ps->weaponstate = WEAPON_RAISING;
						pm->ps->weaponTime = 900;
						PM_StartWeaponAnim( WEAP_RAISE );
					} else {
						pm->ps->weaponstate = WEAPON_READY;
						pm->ps->weaponTime = 600;
						PM_AddEvent( EV_NOAMMO );
					}
					return;
				}
			}

			if ( pm->cmd.buttons & BUTTON_ATTACK ) {
				pm->ps->weaponDelay = ammoTable[pm->ps->weapon].fireDelayTime;
				return;
			}
			if ( pm->ps->weaponDelay == ammoTable[pm->ps->weapon].fireDelayTime ) {
				PM_StartWeaponAnim( WEAP_DROP );
			}
		}
	}

	if ( pm->ps->weaponDelay > 0 ) {
		if ( pm->ps->weapon == WP_VENOM && pm->ps->weaponstate == WEAPON_FIRING && !( pm->cmd.buttons & BUTTON_ATTACK ) ) {
			pm->ps->weaponDelay = 0;
			pm->ps->weaponstate = WEAPON_READY;
			PM_ContinueWeaponAnim( WEAP_IDLE1 );
		} else {
			pm->ps->weaponDelay -= pml.msec;
			if ( pm->ps->weaponDelay <= 0 ) {
				pm->ps->weaponDelay = 0;
				delayedFire = qtrue;
				if ( pm->ps->weapon == WP_VENOM && pm->ps->weaponstate == WEAPON_FIRING && !( pm->cmd.buttons & BUTTON_ATTACK ) ) {
					delayedFire = qfalse;
				}
			}
		}
	}

	if ( pm->ps->weaponTime > 0 ) {
		pm->ps->weaponTime -= pml.msec;
		if ( pm->ps->weaponTime < 0 ) {
			pm->ps->weaponTime = 0;
		}
	}

	if ( pm->ps->weaponTime <= 0 || ( !isFiringState && pm->ps->weaponDelay <= 0 ) ) {
		if ( pm->ps->weapon != pm->cmd.weapon ) {
			PM_BeginWeaponChangeRtcw( pm->ps->weapon, pm->cmd.weapon, qfalse );
		}
	}

	PM_CheckForReload( pm->ps->weapon );

	if ( pm->ps->weaponTime > 0 || pm->ps->weaponDelay > 0 ) {
		return;
	}

	if ( pm->ps->weaponstate == WEAPON_RELOADING ) {
		PM_FinishWeaponReload();
		return;
	}

	if ( pm->ps->weaponstate == WEAPON_DROPPING || pm->ps->weaponstate == WEAPON_DROPPING_TORELOAD ) {
		PM_FinishWeaponChangeRtcw();
		return;
	}

	if ( pm->ps->weaponstate == WEAPON_RAISING ) {
		pm->ps->weaponstate = WEAPON_READY;
		PM_StartWeaponAnim( WEAP_IDLE1 );
		return;
	}
	if ( pm->ps->weaponstate == WEAPON_RAISING_TORELOAD ) {
		pm->ps->weaponstate = WEAPON_READY;
		PM_BeginWeaponReload( pm->ps->weapon );
		return;
	}

	if ( pm->ps->weapon == WP_NONE ) {
		return;
	}

	if ( !( pm->cmd.buttons & BUTTON_ATTACK ) && !delayedFire ) {
		pm->ps->weaponTime = 0;
		pm->ps->weaponDelay = 0;
		if ( isFiringState ) {
			PM_ContinueWeaponAnim( WEAP_IDLE1 );
		}
		pm->ps->weaponstate = WEAPON_READY;
		return;
	}

	if ( pm->waterlevel == 3 &&
		 pm->ps->weapon != WP_RTCW_KNIFE &&
		 pm->ps->weapon != WP_RTCW_GRENADE &&
		 pm->ps->weapon != WP_RTCW_PINEAPPLE ) {
		PM_AddEvent( EV_NOFIRE_UNDERWATER );
		PM_ContinueWeaponAnim( WEAP_IDLE1 );
		pm->ps->weaponTime = 500;
		return;
	}

	if ( pm->ps->weapon == WP_RTCW_GRENADE ||
		 pm->ps->weapon == WP_RTCW_PINEAPPLE ||
		 pm->ps->weapon == WP_RTCW_DYNAMITE ) {
		if ( !delayedFire ) {
			if ( PM_WeaponAmmoAvailable( pm->ps->weapon ) < 1 ) {
				PM_AddEvent( EV_NOAMMO );
				PM_ContinueWeaponAnim( WEAP_IDLE1 );
				pm->ps->weaponstate = WEAPON_READY;
				pm->ps->weaponDelay = 0;
				pm->ps->weaponTime = 500;
				return;
			}
			pm->ps->stats[STAT_GRENADETIME] = ( pm->ps->weapon == WP_RTCW_DYNAMITE ) ? 50 : 4000;
			pm->ps->weaponDelay = ammoTable[pm->ps->weapon].fireDelayTime;
			pm->ps->weaponstate = WEAPON_FIRING;
			PM_StartWeaponAnim( WEAP_ATTACK1 );
			return;
		} else {
			int fuseTicks = ( pm->ps->stats[STAT_GRENADETIME] + 25 ) / 50;
			if ( fuseTicks < 1 ) {
				fuseTicks = 1;
			} else if ( fuseTicks > 200 ) {
				fuseTicks = 200;
			}
			pm->ps->stats[STAT_GRENADETIME] = 0;
			if ( PM_WeaponAmmoAvailable( pm->ps->weapon ) > 0 ) {
				PM_WeaponUseAmmo( pm->ps->weapon, 1 );
			}
			PM_StartTorsoAnim( TORSO_ATTACK );
			BG_AddPredictableEventToPlayerstate(
				PM_WeaponClipEmpty( pm->ps->weapon ) ? EV_FIRE_WEAPON_LASTSHOT : EV_FIRE_WEAPON,
				fuseTicks, pm->ps );
			if ( !PM_WeaponClipEmpty( pm->ps->weapon ) ) {
				pm->ps->weaponstate = WEAPON_RAISING;
				pm->ps->weaponTime = 750;
				PM_StartWeaponAnim( WEAP_RAISE );
			} else {
				pm->ps->weaponstate = WEAPON_READY;
				pm->ps->weaponTime = 500;
				PM_AddEvent( EV_NOAMMO );
			}
			return;
		}
	}

	if ( !isFiringState && !delayedFire ) {
		pm->ps->weaponDelay = ammoTable[pm->ps->weapon].fireDelayTime;
	}

	pm->ps->weaponstate = WEAPON_FIRING;
	ammoNeeded = ammoTable[pm->ps->weapon].uses;

	if ( ammoNeeded > 0 ) {
		int ammoAvailable = PM_WeaponAmmoAvailable( pm->ps->weapon );
		if ( ammoNeeded > ammoAvailable ) {
			int reserve = pm->ps->ammo[BG_FindAmmoForWeapon( pm->ps->weapon )];
			qboolean reloadingW = ( ammoNeeded <= reserve ) ? qtrue : qfalse;
			if ( pm->ps->weapon == WP_SNOOPERSCOPE || pm->ps->weapon == WP_SNIPERRIFLE || pm->ps->weapon == WP_FG42SCOPE ) {
				reloadingW = qfalse;
			}
			if ( reloadingW ) {
				PM_AddEvent( EV_EMPTYCLIP );
				PM_BeginWeaponReload( pm->ps->weapon );
			} else {
				PM_AddEvent( EV_NOAMMO );
				PM_ContinueWeaponAnim( WEAP_IDLE1 );
				pm->ps->weaponTime += 500;
			}
			pm->ps->weaponDelay = 0;
			return;
		}
	}

	if ( pm->ps->weaponDelay > 0 ) {
		return;
	}

	if ( ammoNeeded > 0 && PM_WeaponAmmoAvailable( pm->ps->weapon ) != -1 ) {
		PM_WeaponUseAmmo( pm->ps->weapon, ammoNeeded );
	}

	if ( ammoTable[pm->ps->weapon].maxHeat > 0 ) {
		pm->ps->weapHeat[pm->ps->weapon] += ammoTable[pm->ps->weapon].nextShotTime;
		if ( pm->ps->weapHeat[pm->ps->weapon] > ammoTable[pm->ps->weapon].maxHeat ) {
			pm->ps->weapHeat[pm->ps->weapon] = ammoTable[pm->ps->weapon].maxHeat;
		}
		pm->ps->curWeapHeat = (int)( ( (float)pm->ps->weapHeat[pm->ps->weapon] / (float)ammoTable[pm->ps->weapon].maxHeat ) * 255.0f );
	}

	if ( pm->ps->weapon == WP_AKIMBO ) {
		weapattackanim = akimboFire ? WEAP_ATTACK1 : WEAP_ATTACK2;
	} else if ( ammoNeeded > 0 && PM_WeaponClipEmpty( pm->ps->weapon ) ) {
		weapattackanim = WEAP_ATTACK_LASTSHOT;
	} else {
		weapattackanim = WEAP_ATTACK1;
	}

	switch ( pm->ps->weapon ) {
	case WP_VENOM:
	case WP_MP40:
	case WP_THOMPSON:
	case WP_STEN:
	case WP_FLAMETHROWER:
	case WP_TESLA:
		PM_ContinueWeaponAnim( weapattackanim );
		break;
	default:
		PM_StartWeaponAnim( weapattackanim );
		break;
	}

	if ( pm->ps->weapon == WP_RTCW_KNIFE ) {
		PM_StartTorsoAnim( TORSO_ATTACK2 );
	} else {
		PM_StartTorsoAnim( TORSO_ATTACK );
	}

	if ( pm->ps->weapon == WP_AKIMBO ) {
		PM_AddEvent( akimboFire ? EV_FIRE_WEAPON : EV_FIRE_WEAPONB );
	} else if ( ammoNeeded > 0 && PM_WeaponClipEmpty( pm->ps->weapon ) ) {
		PM_AddEvent( EV_FIRE_WEAPON_LASTSHOT );
	} else {
		PM_AddEvent( EV_FIRE_WEAPON );
	}

	addTime = ammoTable[pm->ps->weapon].nextShotTime;

	switch ( pm->ps->weapon ) {
	case WP_PANZERFAUST:
		aimSpreadScaleAdd = 30;
		break;
	case WP_LUGER:
	case WP_SILENCER:
		aimSpreadScaleAdd = 35;
		break;
	case WP_COLT:
		aimSpreadScaleAdd = 20;
		break;
	case WP_AKIMBO:
		if ( !pm->ps->ammoclip[WP_AKIMBO] || !pm->ps->ammoclip[WP_COLT] ) {
			if ( ( !pm->ps->ammoclip[WP_AKIMBO] && !akimboFire ) || ( !pm->ps->ammoclip[WP_COLT] && akimboFire ) ) {
				addTime = 2 * ammoTable[pm->ps->weapon].nextShotTime;
			}
		}
		aimSpreadScaleAdd = 20;
		break;
	case WP_MAUSER:
	case WP_GARAND:
		aimSpreadScaleAdd = 50;
		break;
	case WP_SNIPERRIFLE:
		aimSpreadScaleAdd = 20;
		break;
	case WP_SNOOPERSCOPE:
	case WP_FG42SCOPE:
	case WP_VENOM:
		aimSpreadScaleAdd = 10;
		break;
	case WP_FG42:
	case WP_MP40:
	case WP_THOMPSON:
	case WP_STEN:
		aimSpreadScaleAdd = 15 + ( ( pm->cmd.serverTime >> 4 ) & 7 );
		break;
	default:
		break;
	}

	if ( ammoTable[pm->ps->weapon].maxHeat > 0 &&
		 pm->ps->weapHeat[pm->ps->weapon] >= ammoTable[pm->ps->weapon].maxHeat ) {
		pm->ps->weapHeat[pm->ps->weapon] = ammoTable[pm->ps->weapon].maxHeat;
		pm->ps->curWeapHeat = 255;
		PM_AddEvent( EV_WEAP_OVERHEAT );
		addTime = 2000;
	}

	if ( pm->ps->powerups[PW_HASTE] ) {
		addTime = (int)( (float)addTime / 1.3f );
	}

	pm->ps->aimSpreadScaleFloat += 3.0f * (float)aimSpreadScaleAdd;
	if ( pm->ps->aimSpreadScaleFloat > 255.0f ) {
		pm->ps->aimSpreadScaleFloat = 255.0f;
	}
	pm->ps->aimSpreadScale = (int)pm->ps->aimSpreadScaleFloat;
	pm->ps->weaponTime += addTime;
}


/*
==============
PM_TorsoAnimation

==============
*/
static void PM_TorsoAnimation( void ) {
	if ( pm->ps->weaponstate == WEAPON_READY ) {
		if ( pm->ps->weapon == WP_GAUNTLET || pm->ps->weapon == WP_RTCW_KNIFE ) {
			PM_ContinueTorsoAnim( TORSO_STAND2 );
		} else {
			PM_ContinueTorsoAnim( TORSO_STAND );
		}
		return;
	}
}


/*
==============
PM_Weapon

Generates weapon events and modifes the weapon counter
==============
*/
static void PM_Weapon( void ) {
	int		addTime;

	if ( pm->ps->eFlags & EF_MG42_ACTIVE ) {
		return;		// hands are on the mounted MG42; no weapon changes or fire
	}

	if ( pm->ps->stats[STAT_BINOCULARS] & BINOCULARS_ACTIVE ) {
		PM_CoolWeapons();
		if ( pm->ps->weaponTime > 0 ) {
			pm->ps->weaponTime -= pml.msec;
			if ( pm->ps->weaponTime < 0 ) {
				pm->ps->weaponTime = 0;
			}
		}
		// Cancel an uncommitted shot/spin-up instead of firing it after lowering.
		pm->ps->weaponDelay = 0;
		if ( pm->ps->weaponstate == WEAPON_FIRING ) {
			pm->ps->weaponstate = WEAPON_READY;
		}
		return;
	}

	if ( BG_IsRtcwWeapon( pm->ps->weapon ) ) {
		PM_WeaponRtcw();
		return;
	}

	if ( pm->ps->venomTime > 0 ) {
		pm->ps->venomTime -= pml.msec;
		if ( pm->ps->venomTime < 0 ) {
			pm->ps->venomTime = 0;
		}
	}
	PM_CoolWeapons();

	// don't allow attack until all buttons are up
	if ( pm->ps->pm_flags & PMF_RESPAWNED ) {
		return;
	}

	// ignore if spectator
	if ( pm->ps->persistant[PERS_TEAM] == TEAM_SPECTATOR ) {
		return;
	}

	// check for dead player
	if ( pm->ps->stats[STAT_HEALTH] <= 0 ) {
		pm->ps->stats[STAT_GRENADETIME] = 0;
		pm->ps->weapon = WP_NONE;
		return;
	}

	// check for item using
	if ( pm->cmd.buttons & BUTTON_USE_HOLDABLE ) {
		if ( ! ( pm->ps->pm_flags & PMF_USE_ITEM_HELD ) ) {
			if ( bg_itemlist[pm->ps->stats[STAT_HOLDABLE_ITEM]].giTag == HI_MEDKIT
				&& pm->ps->stats[STAT_HEALTH] >= (pm->ps->stats[STAT_MAX_HEALTH] + 25) ) {
				// don't use medkit if at max health
			} else {
				int holdTag = bg_itemlist[pm->ps->stats[STAT_HOLDABLE_ITEM]].giTag;
				pm->ps->pm_flags |= PMF_USE_ITEM_HELD;
				PM_AddEvent( EV_USE_ITEM0 + holdTag );
				if ( holdTag == HI_STAMINA ) {
					pm->ps->powerups[PW_NOFATIGUE] += RTCW_SPRINTTIME;
					if ( pm->ps->powerups[PW_NOFATIGUE] > RTCW_BONUSTIME ) {
						pm->ps->powerups[PW_NOFATIGUE] = RTCW_BONUSTIME;
					}
				}
				pm->ps->stats[STAT_HOLDABLE_ITEM] = 0;
			}
			return;
		}
	} else {
		pm->ps->pm_flags &= ~PMF_USE_ITEM_HELD;
	}


	// make weapon function
	if ( pm->ps->weaponTime > 0 ) {
		pm->ps->weaponTime -= pml.msec;
	}

	// cannot fire or switch weapons while carrying an RTCW prop in both hands
	if ( pm->ps->eFlags & EF_MELEE_ACTIVE ) {
		return;
	}

	// check for weapon change
	// can't change if weapon is firing, but can change
	// again if lowering or raising
	if ( pm->ps->weaponTime <= 0 || pm->ps->weaponstate != WEAPON_FIRING ) {
		if ( pm->ps->weapon != pm->cmd.weapon ) {
			PM_BeginWeaponChange( pm->cmd.weapon );
		}
	}

	if ( pm->ps->weaponTime > 0 ) {
		return;
	}

	// change weapon if time
	if ( pm->ps->weaponstate == WEAPON_DROPPING ) {
		PM_FinishWeaponChange();
		return;
	}

	if ( pm->ps->weaponstate == WEAPON_RAISING ) {
		pm->ps->weaponstate = WEAPON_READY;
		if ( pm->ps->weapon == WP_GAUNTLET ) {
			PM_StartTorsoAnim( TORSO_STAND2 );
		} else {
			PM_StartTorsoAnim( TORSO_STAND );
		}
		return;
	}

	// check for fire
	if ( ! (pm->cmd.buttons & BUTTON_ATTACK) ) {
		pm->ps->weaponTime = 0;
		pm->ps->weaponstate = WEAPON_READY;
		return;
	}

	// start the animation even if out of ammo
	if ( pm->ps->weapon == WP_GAUNTLET ) {
		// the Q3 gauntlet only fires on contact
		if ( !pm->gauntletHit ) {
			pm->ps->weaponTime = 0;
			pm->ps->weaponstate = WEAPON_READY;
			return;
		}
		PM_StartTorsoAnim( TORSO_ATTACK2 );
	} else {
		PM_StartTorsoAnim( TORSO_ATTACK );
	}

	pm->ps->weaponstate = WEAPON_FIRING;

	// check for out of ammo
	if ( ! pm->ps->ammo[ pm->ps->weapon ] ) {
		PM_AddEvent( EV_NOAMMO );
		pm->ps->weaponTime += 500;
		return;
	}

	// take an ammo away if not infinite
	if ( pm->ps->ammo[ pm->ps->weapon ] != -1 ) {
		pm->ps->ammo[ pm->ps->weapon ]--;
	}

	// fire weapon
	PM_AddEvent( EV_FIRE_WEAPON );

	switch( pm->ps->weapon ) {
	default:
	case WP_GAUNTLET:
		addTime = 400;
		break;
	case WP_LIGHTNING:
		addTime = 50;
		break;
	case WP_SHOTGUN:
		addTime = 1000;
		break;
	case WP_MACHINEGUN:
		addTime = 100;
		break;
	case WP_GRENADE_LAUNCHER:
		addTime = 800;
		break;
	case WP_ROCKET_LAUNCHER:
		addTime = 800;
		break;
	case WP_PLASMAGUN:
		addTime = 100;
		break;
	case WP_RAILGUN:
		addTime = 1500;
		break;
	case WP_BFG:
		addTime = 200;
		break;
	case WP_GRAPPLING_HOOK:
		addTime = 400;
		break;
#ifdef MISSIONPACK
	case WP_NAILGUN:
		addTime = 1000;
		break;
	case WP_PROX_LAUNCHER:
		addTime = 800;
		break;
	case WP_CHAINGUN:
		addTime = 30;
		break;
#endif
	}

#ifdef MISSIONPACK
	if( bg_itemlist[pm->ps->stats[STAT_PERSISTANT_POWERUP]].giTag == PW_SCOUT ) {
		addTime /= 1.5;
	}
	else
	if( bg_itemlist[pm->ps->stats[STAT_PERSISTANT_POWERUP]].giTag == PW_AMMOREGEN ) {
		addTime /= 1.3;
	}
	else
#endif
	if ( pm->ps->powerups[PW_HASTE] ) {
		addTime /= 1.3;
	}

	pm->ps->weaponTime += addTime;
}

static void PM_Sprint( void ) {
	if ( !pm->ps->stats[STAT_RTCW_MODE] || pm->ps->pm_type != PM_NORMAL || pm->ps->stats[STAT_HEALTH] <= 0 ) {
		return;
	}

	if ( ( pm->cmd.buttons & BUTTON_SPRINT ) &&
		 ( pm->cmd.forwardmove || pm->cmd.rightmove ) &&
		 !( pm->cmd.buttons & BUTTON_WALKING ) &&
		 !( pm->ps->pm_flags & PMF_DUCKED ) &&
		 !pm->waterlevel ) {
		if ( pm->ps->powerups[PW_NOFATIGUE] > 0 ) {
			int rec = ( pml.msec + 1 ) / 2;
			pm->ps->powerups[PW_NOFATIGUE] -= 2 * pml.msec;
			if ( pm->ps->powerups[PW_NOFATIGUE] < 0 ) {
				pm->ps->powerups[PW_NOFATIGUE] = 0;
			}
			pm->ps->stats[STAT_SPRINTTIME] += rec;
			if ( pm->ps->stats[STAT_SPRINTTIME] > RTCW_SPRINTTIME ) {
				pm->ps->stats[STAT_SPRINTTIME] = RTCW_SPRINTTIME;
			}
		} else if ( pm->ps->velocity[0] * pm->ps->velocity[0] + pm->ps->velocity[1] * pm->ps->velocity[1] > 128.0f * 128.0f ) {
			pm->ps->stats[STAT_SPRINTTIME] -= 3 * pml.msec;
			if ( pm->ps->stats[STAT_SPRINTTIME] < 0 ) {
				pm->ps->stats[STAT_SPRINTTIME] = 0;
			}
		}
	} else {
		int addRate = 500;
		int delta;

		if ( pm->ps->stats[STAT_SPRINTTIME] > 5000 || pm->ps->powerups[PW_NOFATIGUE] > 0 ) {
			addRate += 500;
		}
		if ( !( pm->cmd.forwardmove || pm->cmd.rightmove ) ) {
			addRate += 500;
		}
		delta = ( addRate * pml.msec ) / 1000;
		if ( delta < 1 && pml.msec > 0 ) {
			delta = 1;
		}
		pm->ps->stats[STAT_SPRINTTIME] += delta;
		if ( pm->ps->stats[STAT_SPRINTTIME] > RTCW_SPRINTTIME ) {
			pm->ps->stats[STAT_SPRINTTIME] = RTCW_SPRINTTIME;
		}
	}
}

/*
================
PM_Animate
================
*/

static void PM_Animate( void ) {
	if ( pm->cmd.buttons & BUTTON_GESTURE ) {
		if ( pm->ps->torsoTimer == 0 ) {
			PM_StartTorsoAnim( TORSO_GESTURE );
			pm->ps->torsoTimer = TIMER_GESTURE;
			PM_AddEvent( EV_TAUNT );
		}
#ifdef MISSIONPACK
	} else if ( pm->cmd.buttons & BUTTON_GETFLAG ) {
		if ( pm->ps->torsoTimer == 0 ) {
			PM_StartTorsoAnim( TORSO_GETFLAG );
			pm->ps->torsoTimer = 600;	//TIMER_GESTURE;
		}
	} else if ( pm->cmd.buttons & BUTTON_GUARDBASE ) {
		if ( pm->ps->torsoTimer == 0 ) {
			PM_StartTorsoAnim( TORSO_GUARDBASE );
			pm->ps->torsoTimer = 600;	//TIMER_GESTURE;
		}
	} else if ( pm->cmd.buttons & BUTTON_PATROL ) {
		if ( pm->ps->torsoTimer == 0 ) {
			PM_StartTorsoAnim( TORSO_PATROL );
			pm->ps->torsoTimer = 600;	//TIMER_GESTURE;
		}
	} else if ( pm->cmd.buttons & BUTTON_FOLLOWME ) {
		if ( pm->ps->torsoTimer == 0 ) {
			PM_StartTorsoAnim( TORSO_FOLLOWME );
			pm->ps->torsoTimer = 600;	//TIMER_GESTURE;
		}
	} else if ( pm->cmd.buttons & BUTTON_AFFIRMATIVE ) {
		if ( pm->ps->torsoTimer == 0 ) {
			PM_StartTorsoAnim( TORSO_AFFIRMATIVE);
			pm->ps->torsoTimer = 600;	//TIMER_GESTURE;
		}
	} else if ( pm->cmd.buttons & BUTTON_NEGATIVE ) {
		if ( pm->ps->torsoTimer == 0 ) {
			PM_StartTorsoAnim( TORSO_NEGATIVE );
			pm->ps->torsoTimer = 600;	//TIMER_GESTURE;
		}
#endif
	}
}


/*
================
PM_DropTimers
================
*/
static void PM_DropTimers( void ) {
	// drop misc timing counter
	if ( pm->ps->pm_time ) {
		if ( pml.msec >= pm->ps->pm_time ) {
			pm->ps->pm_flags &= ~PMF_ALL_TIMES;
			pm->ps->pm_time = 0;
		} else {
			pm->ps->pm_time -= pml.msec;
		}
	}

	// drop animation counter
	if ( pm->ps->legsTimer > 0 ) {
		pm->ps->legsTimer -= pml.msec;
		if ( pm->ps->legsTimer < 0 ) {
			pm->ps->legsTimer = 0;
		}
	}

	if ( pm->ps->torsoTimer > 0 ) {
		pm->ps->torsoTimer -= pml.msec;
		if ( pm->ps->torsoTimer < 0 ) {
			pm->ps->torsoTimer = 0;
		}
	}
}

/*
================
PM_UpdateViewAngles

This can be used as another entry point when only the viewangles
are being updated instead of a full move
================
*/
void PM_UpdateViewAngles( playerState_t *ps, const usercmd_t *cmd ) {
	short		temp;
	int		i;

	if ( ps->pm_type == PM_INTERMISSION || ps->pm_type == PM_SPINTERMISSION) {
		return;		// no view changes at all
	}

	if ( ps->pm_type != PM_SPECTATOR && ps->stats[STAT_HEALTH] <= 0 ) {
		return;		// no view changes at all
	}

	// circularly clamp the angles with deltas
	for (i=0 ; i<3 ; i++) {
		temp = cmd->angles[i] + ps->delta_angles[i];
		if ( i == PITCH ) {
			// don't let the player look up or down more than 90 degrees
			if ( temp > 16000 ) {
				ps->delta_angles[i] = 16000 - cmd->angles[i];
				temp = 16000;
			} else if ( temp < -16000 ) {
				ps->delta_angles[i] = -16000 - cmd->angles[i];
				temp = -16000;
			}
		}
		ps->viewangles[i] = SHORT2ANGLE(temp);
	}

}


/*
================
PmoveSingle

================
*/
void trap_SnapVector( float *v );

static qboolean s_ladderForward;
static vec3_t s_ladderVec;

#define TRACE_LADDER_DIST	48.0f

static void PM_CheckLadderMove( void ) {
	vec3_t spot;
	vec3_t flatforward;
	trace_t trace;
	float tracedist;

	if ( pm->ps->pm_time ) {
		return;
	}

	tracedist = pml.walking ? 1.0f : TRACE_LADDER_DIST;

	pml.ladder = qfalse;
	pm->ps->pm_flags &= ~PMF_LADDER;
	s_ladderForward = qfalse;

	if ( pm->ps->stats[STAT_HEALTH] <= 0 ) {
		pm->ps->groundEntityNum = ENTITYNUM_NONE;
		pml.groundPlane = qfalse;
		pml.walking = qfalse;
		return;
	}

	flatforward[0] = pml.forward[0];
	flatforward[1] = pml.forward[1];
	flatforward[2] = 0.0f;
	VectorNormalize( flatforward );

	VectorMA( pm->ps->origin, tracedist, flatforward, spot );
	pm->trace( &trace, pm->ps->origin, pm->mins, pm->maxs, spot, pm->ps->clientNum, pm->tracemask );
	if ( ( trace.fraction < 1.0f ) && ( trace.surfaceFlags & SURF_LADDER ) ) {
		pml.ladder = qtrue;
	}

	if ( pml.ladder ) {
		VectorCopy( trace.plane.normal, s_ladderVec );
	}

	if ( pml.ladder && !pml.walking && ( trace.fraction * tracedist > 1.0f ) ) {
		vec3_t mins;
		pml.ladder = qfalse;
		VectorCopy( pm->mins, mins );
		mins[2] = -1.0f;
		VectorMA( pm->ps->origin, -tracedist, s_ladderVec, spot );
		pm->trace( &trace, pm->ps->origin, mins, pm->maxs, spot, pm->ps->clientNum, pm->tracemask );
		if ( ( trace.fraction < 1.0f ) && ( trace.surfaceFlags & SURF_LADDER ) ) {
			s_ladderForward = qtrue;
			pml.ladder = qtrue;
			pm->ps->pm_flags |= PMF_LADDER;
		}
	} else if ( pml.ladder ) {
		pm->ps->pm_flags |= PMF_LADDER;
	}

	if ( pml.ladder && pml.walking ) {
		if ( pm->cmd.forwardmove <= 0 ) {
			pml.ladder = qfalse;
			pm->ps->pm_flags &= ~PMF_LADDER;
		}
	}
}

static void PM_LadderMove( void ) {
	float wishspeed, scale;
	vec3_t wishdir, wishvel;
	float upscale;

	// Allow pressing Jump to push cleanly off a ladder
	if ( pm->cmd.upmove >= 10 && !( pm->ps->pm_flags & PMF_JUMP_HELD ) ) {
		pml.ladder = qfalse;
		pm->ps->pm_flags &= ~PMF_LADDER;
		pm->ps->pm_flags |= PMF_JUMP_HELD;
		pm->ps->groundEntityNum = ENTITYNUM_NONE;
		VectorScale( s_ladderVec, 150.0f, pm->ps->velocity );
		pm->ps->velocity[2] = 160.0f;
		PM_AddEvent( EV_JUMP );
		PM_StepSlideMove( qtrue );
		return;
	}

	if ( s_ladderForward ) {
		VectorScale( s_ladderVec, -200.0f, wishvel );
		pm->ps->velocity[0] = wishvel[0];
		pm->ps->velocity[1] = wishvel[1];
	}

	upscale = ( pml.forward[2] + 0.5f ) * 2.5f;
	if ( upscale > 1.0f ) {
		upscale = 1.0f;
	} else if ( upscale < -1.0f ) {
		upscale = -1.0f;
	}

	pml.forward[2] = 0.0f;
	pml.right[2] = 0.0f;
	VectorNormalize( pml.forward );
	VectorNormalize( pml.right );

	scale = PM_CmdScale( &pm->cmd );
	VectorClear( wishvel );

	if ( pm->cmd.forwardmove ) {
		wishvel[2] = 0.9f * upscale * scale * (float)pm->cmd.forwardmove;
	}

	if ( pm->cmd.rightmove ) {
		VectorMA( wishvel, 0.5f * scale * (float)pm->cmd.rightmove, pml.right, wishvel );
	}

	PM_Friction();

	wishspeed = VectorNormalize2( wishvel, wishdir );
	PM_Accelerate( wishdir, wishspeed, pm_accelerate );

	if ( !wishvel[2] ) {
		if ( pm->ps->velocity[2] > 0.0f ) {
			pm->ps->velocity[2] -= pm->ps->gravity * pml.frametime;
			if ( pm->ps->velocity[2] < 0.0f ) {
				pm->ps->velocity[2] = 0.0f;
			}
		} else {
			pm->ps->velocity[2] += pm->ps->gravity * pml.frametime;
			if ( pm->ps->velocity[2] > 0.0f ) {
				pm->ps->velocity[2] = 0.0f;
			}
		}
	}

	PM_StepSlideMove( qfalse );
	pm->ps->movementDir = 0;
}

void PmoveSingle (pmove_t *pmove) {
	pm = pmove;

	// this counter lets us debug movement problems with a journal
	// by setting a conditional breakpoint fot the previous frame
	c_pmove++;

	// clear results
	pm->numtouch = 0;
	pm->watertype = 0;
	pm->waterlevel = 0;

	if ( pm->ps->stats[STAT_HEALTH] <= 0 ) {
		pm->tracemask &= ~CONTENTS_BODY;	// corpses can fly through bodies
	}

	// make sure walking button is clear if they are running, to avoid
	// proxy no-footsteps cheats
	if ( abs( pm->cmd.forwardmove ) > 64 || abs( pm->cmd.rightmove ) > 64 ) {
		pm->cmd.buttons &= ~BUTTON_WALKING;
	}

	// set the talk balloon flag
	if ( pm->cmd.buttons & BUTTON_TALK ) {
		pm->ps->eFlags |= EF_TALK;
	} else {
		pm->ps->eFlags &= ~EF_TALK;
	}

	// RTCW binocular hold state arrives through a reliable client command. The
	// shared movement code validates it and suppresses attacks on both sides.
	pm->ps->stats[STAT_BINOCULARS] &= ~BINOCULARS_ACTIVE;
	if ( pm->ps->pm_type != PM_NORMAL || pm->ps->stats[STAT_HEALTH] <= 0 ) {
		pm->ps->stats[STAT_BINOCULARS] = 0;
	} else if ( ( pm->ps->stats[STAT_BINOCULARS] & BINOCULARS_HELD ) &&
		BG_CanUseBinoculars( pm->ps ) ) {
		pm->ps->stats[STAT_BINOCULARS] |= BINOCULARS_ACTIVE;
		pm->cmd.buttons &= ~( BUTTON_ATTACK | BUTTON_RELOAD );
	}

	// RTCW mounted MG42: the gunner is held behind the gun by the server and the
	// gun fires from the server-side misc_mg42 think, so no movement or own weapon fire
	if ( pm->ps->eFlags & EF_MG42_ACTIVE ) {
		pm->cmd.forwardmove = 0;
		pm->cmd.rightmove = 0;
		pm->cmd.upmove = 0;
		pm->cmd.buttons &= ~BUTTON_ATTACK;
	}

	// set the firing flag for continuous beam and rotary weapons
	if ( !(pm->ps->pm_flags & PMF_RESPAWNED) && pm->ps->pm_type != PM_INTERMISSION && pm->ps->pm_type != PM_NOCLIP
		&& ( pm->cmd.buttons & BUTTON_ATTACK ) ) {
		qboolean hasAmmoToFire;
		if ( BG_IsRtcwWeapon( pm->ps->weapon ) ) {
			hasAmmoToFire = ( !( pm->ps->eFlags & EF_MELEE_ACTIVE ) && PM_WeaponAmmoAvailable( pm->ps->weapon ) != 0 ) ? qtrue : qfalse;
		} else {
			hasAmmoToFire = pm->ps->ammo[ pm->ps->weapon ] ? qtrue : qfalse;
		}
		if ( hasAmmoToFire ) {
			pm->ps->eFlags |= EF_FIRING;
		} else {
			pm->ps->eFlags &= ~EF_FIRING;
		}
	} else {
		pm->ps->eFlags &= ~EF_FIRING;
	}

	// clear the respawned flag if attack and use are cleared
	if ( pm->ps->stats[STAT_HEALTH] > 0 && 
		!( pm->cmd.buttons & (BUTTON_ATTACK | BUTTON_USE_HOLDABLE) ) ) {
		pm->ps->pm_flags &= ~PMF_RESPAWNED;
	}

	// if talk button is down, dissallow all other input
	// this is to prevent any possible intercept proxy from
	// adding fake talk balloons
	if ( pmove->cmd.buttons & BUTTON_TALK ) {
		// keep the talk button set tho for when the cmd.serverTime > 66 msec
		// and the same cmd is used multiple times in Pmove
		pmove->cmd.buttons = BUTTON_TALK;
		pmove->cmd.forwardmove = 0;
		pmove->cmd.rightmove = 0;
		pmove->cmd.upmove = 0;
	}

	// clear all pmove local vars
	memset (&pml, 0, sizeof(pml));

	// determine the time
	pml.msec = pmove->cmd.serverTime - pm->ps->commandTime;
	if ( pml.msec < 1 ) {
		pml.msec = 1;
	} else if ( pml.msec > 200 ) {
		pml.msec = 200;
	}
	pm->ps->commandTime = pmove->cmd.serverTime;

	// save old org in case we get stuck
	VectorCopy (pm->ps->origin, pml.previous_origin);

	// save old velocity for crashlanding
	VectorCopy (pm->ps->velocity, pml.previous_velocity);

	pml.frametime = pml.msec * 0.001;

	// update the viewangles
	PM_UpdateViewAngles( pm->ps, &pm->cmd );

	AngleVectors (pm->ps->viewangles, pml.forward, pml.right, pml.up);

	if ( pm->cmd.upmove < 10 ) {
		// not holding jump
		pm->ps->pm_flags &= ~PMF_JUMP_HELD;
	}

	// decide if backpedaling animations should be used
	if ( pm->cmd.forwardmove < 0 ) {
		pm->ps->pm_flags |= PMF_BACKWARDS_RUN;
	} else if ( pm->cmd.forwardmove > 0 || ( pm->cmd.forwardmove == 0 && pm->cmd.rightmove ) ) {
		pm->ps->pm_flags &= ~PMF_BACKWARDS_RUN;
	}

	if ( pm->ps->pm_type >= PM_DEAD ) {
		pm->cmd.forwardmove = 0;
		pm->cmd.rightmove = 0;
		pm->cmd.upmove = 0;
	}

	if ( pm->ps->pm_type == PM_SPECTATOR ) {
		PM_CheckDuck ();
		PM_FlyMove ();
		PM_DropTimers ();
		return;
	}

	if ( pm->ps->pm_type == PM_NOCLIP ) {
		PM_NoclipMove ();
		PM_DropTimers ();
		return;
	}

	if (pm->ps->pm_type == PM_FREEZE) {
		return;		// no movement at all
	}

	if ( pm->ps->pm_type == PM_INTERMISSION || pm->ps->pm_type == PM_SPINTERMISSION) {
		return;		// no movement at all
	}

	// set watertype, and waterlevel
	PM_SetWaterLevel();
	pml.previous_waterlevel = pmove->waterlevel;

	// set mins, maxs, and viewheight
	PM_CheckDuck ();

	// set groundentity
	PM_GroundTrace();

	if ( pm->ps->pm_type == PM_DEAD ) {
		PM_DeadMove ();
	}

	PM_CheckLadderMove();

	PM_DropTimers();

#ifdef MISSIONPACK
	if ( pm->ps->powerups[PW_INVULNERABILITY] ) {
		PM_InvulnerabilityMove();
	} else
#endif
	if ( pm->ps->powerups[PW_FLIGHT] ) {
		// flight powerup doesn't allow jump and has different friction
		PM_FlyMove();
	} else if (pm->ps->pm_flags & PMF_GRAPPLE_PULL) {
		PM_GrappleMove();
		// We can wiggle a bit
		PM_AirMove();
	} else if ( pml.ladder ) {
		PM_LadderMove();
	} else if (pm->ps->pm_flags & PMF_TIME_WATERJUMP) {
		PM_WaterJumpMove();
	} else if ( pm->waterlevel > 1 ) {
		// swimming
		PM_WaterMove();
	} else if ( pml.walking ) {
		// walking on ground
		PM_WalkMove();
	} else {
		// airborne
		PM_AirMove();
	}

	PM_Sprint();
	PM_Animate();

	// set groundentity, watertype, and waterlevel
	PM_GroundTrace();
	PM_SetWaterLevel();

	// weapons
	PM_Weapon();

	// torso animation
	PM_TorsoAnimation();

	// footstep events / legs animations
	PM_Footsteps();

	// entering / leaving water splashes
	PM_WaterEvents();

	// snap some parts of playerstate to save network bandwidth
	trap_SnapVector( pm->ps->velocity );
}


/*
================
Pmove

Can be called by either the server or the client
================
*/
void Pmove (pmove_t *pmove) {
	int			finalTime;

	finalTime = pmove->cmd.serverTime;

	if ( finalTime < pmove->ps->commandTime ) {
		return;	// should not happen
	}

	if ( finalTime > pmove->ps->commandTime + 1000 ) {
		pmove->ps->commandTime = finalTime - 1000;
	}

	pmove->ps->pmove_framecount = (pmove->ps->pmove_framecount+1) & ((1<<PS_PMOVEFRAMECOUNTBITS)-1);

	// chop the move up if it is too long, to prevent framerate
	// dependent behavior
	while ( pmove->ps->commandTime != finalTime ) {
		int		msec;

		msec = finalTime - pmove->ps->commandTime;

		if ( pmove->pmove_fixed ) {
			if ( msec > pmove->pmove_msec ) {
				msec = pmove->pmove_msec;
			}
		}
		else {
			if ( msec > 66 ) {
				msec = 66;
			}
		}
		pmove->cmd.serverTime = pmove->ps->commandTime + msec;
		PmoveSingle( pmove );

		if ( pmove->ps->pm_flags & PMF_JUMP_HELD ) {
			pmove->cmd.upmove = 20;
		}
	}

	//PM_CheckStuck();

}

