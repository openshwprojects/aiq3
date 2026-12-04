/*
===========================================================================
Copyright (C) 1999-2005 Id Software, Inc.

This file is part of Quake III Arena source code.

Quake III Arena source code is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the License,
or (at your option) any later version.
===========================================================================
*/

#include "client.h"
#include "cl_tour.h"
#include "../game/bg_rtcw_ai.h"

#define MAX_TOUR_WAYPOINTS 128
#define MAX_TOUR_WP_CMDS 4

typedef struct {
	vec3_t pos;
	float pitch;
	float pauseSec;
	float lookYaw;
	qboolean hasLookYaw;
	qboolean walkPace;
	float fireDelaySec;
	float fireDurationSec;
	qboolean hasFire;
	int numCmds;
	float cmdDelaySec[MAX_TOUR_WP_CMDS];
	char arrivalCmd[MAX_TOUR_WP_CMDS][128];
	qboolean cmdExecuted[MAX_TOUR_WP_CMDS];
} tourWaypoint_t;

static tourWaypoint_t s_waypoints[MAX_TOUR_WAYPOINTS];
static int s_numWaypoints = 0;
static int s_curWaypoint = 0;
static qboolean s_tourActive = qfalse;
static float s_pauseRemaining = 0.0f;
static float s_pauseTotal = 0.0f;
static float s_pauseBaseYaw = 0.0f;
static qboolean s_inPause = qfalse;
static float s_yawVel = 0.0f;
static float s_pitchVel = 0.0f;
static float s_elapsedSec = 0.0f;
static float s_wpTravelSec = 0.0f;
static float s_bestDist2d = 1e9f;
static float s_stuckTimer = 0.0f;
static float s_lastAutoActivateSec = -10.0f;
static int s_combatMode = 0;
static float s_combatRange = 210.0f;
static char s_finishCmd[256] = { 0 };

static float CL_TourAngleDelta( float target, float current )
{
	float diff = AngleNormalize180( target - current );
	return diff;
}

static float CL_TourSpringStep( float current, float target, float *vel, float stiffness, float damping, float maxSpeed, float dt )
{
	float diff = CL_TourAngleDelta( target, current );
	float accel = diff * stiffness - ( *vel ) * damping;

	*vel += accel * dt;
	if ( *vel > maxSpeed ) {
		*vel = maxSpeed;
	} else if ( *vel < -maxSpeed ) {
		*vel = -maxSpeed;
	}

	return current + ( *vel ) * dt;
}

static void CL_TourClear_f( void )
{
	s_numWaypoints = 0;
	s_curWaypoint = 0;
	s_tourActive = qfalse;
	s_inPause = qfalse;
	s_pauseRemaining = 0.0f;
	s_wpTravelSec = 0.0f;
	s_yawVel = 0.0f;
	s_pitchVel = 0.0f;
	s_combatMode = 0;
	s_combatRange = 210.0f;
	s_finishCmd[0] = '\0';
}

static void CL_TourCombat_f( void )
{
	if ( Cmd_Argc() < 2 ) {
		Com_Printf( "usage: tour_combat <0=off | 1=fight | 2=track_only> [preferredRange]\n" );
		return;
	}
	s_combatMode = atoi( Cmd_Argv( 1 ) );
	if ( Cmd_Argc() >= 3 ) {
		s_combatRange = (float)atof( Cmd_Argv( 2 ) );
		if ( s_combatRange < 60.0f ) {
			s_combatRange = 60.0f;
		}
	}
}

/*
 * tour_add <x> <y> <z> [pitch] [pauseSec] [lookYaw|auto] [walk:0|1]
 */
static void CL_TourAdd_f( void )
{
	tourWaypoint_t *wp;

	if ( Cmd_Argc() < 4 ) {
		Com_Printf( "usage: tour_add <x> <y> <z> [pitch] [pauseSec] [lookYaw|auto] [walk:0|1]\n" );
		return;
	}

	if ( s_numWaypoints >= MAX_TOUR_WAYPOINTS ) {
		Com_Printf( "tour_add: MAX_TOUR_WAYPOINTS (%d) reached\n", MAX_TOUR_WAYPOINTS );
		return;
	}

	wp = &s_waypoints[s_numWaypoints++];
	Com_Memset( wp, 0, sizeof( *wp ) );
	wp->pos[0] = (float)atof( Cmd_Argv( 1 ) );
	wp->pos[1] = (float)atof( Cmd_Argv( 2 ) );
	wp->pos[2] = (float)atof( Cmd_Argv( 3 ) );
	wp->pitch = ( Cmd_Argc() >= 5 ) ? (float)atof( Cmd_Argv( 4 ) ) : 2.0f;
	wp->pauseSec = ( Cmd_Argc() >= 6 ) ? (float)atof( Cmd_Argv( 5 ) ) : 0.0f;
	if ( Cmd_Argc() >= 7 && Q_stricmp( Cmd_Argv( 6 ), "auto" ) != 0 ) {
		wp->lookYaw = (float)atof( Cmd_Argv( 6 ) );
		wp->hasLookYaw = qtrue;
	}
	wp->walkPace = ( Cmd_Argc() >= 8 ) ? ( atoi( Cmd_Argv( 7 ) ) != 0 ) : qfalse;
}

static void CL_TourWpFire_f( void )
{
	tourWaypoint_t *wp;

	if ( s_numWaypoints <= 0 || Cmd_Argc() < 3 ) {
		Com_Printf( "usage: tour_wp_fire <delaySec> <durationSec>\n" );
		return;
	}
	wp = &s_waypoints[s_numWaypoints - 1];
	wp->fireDelaySec = (float)atof( Cmd_Argv( 1 ) );
	wp->fireDurationSec = (float)atof( Cmd_Argv( 2 ) );
	wp->hasFire = qtrue;
}

static void CL_TourWpCmd_f( void )
{
	tourWaypoint_t *wp;
	int slot;

	if ( s_numWaypoints <= 0 || Cmd_Argc() < 3 ) {
		Com_Printf( "usage: tour_wp_cmd <delaySec> <cmd>\n" );
		return;
	}
	wp = &s_waypoints[s_numWaypoints - 1];
	if ( wp->numCmds >= MAX_TOUR_WP_CMDS ) {
		Com_Printf( "tour_wp_cmd: MAX_TOUR_WP_CMDS (%d) reached on waypoint %d\n", MAX_TOUR_WP_CMDS, s_numWaypoints );
		return;
	}
	slot = wp->numCmds++;
	wp->cmdDelaySec[slot] = (float)atof( Cmd_Argv( 1 ) );
	if ( Cmd_Argc() == 3 ) {
		Q_strncpyz( wp->arrivalCmd[slot], Cmd_Argv( 2 ), sizeof( wp->arrivalCmd[slot] ) );
	} else {
		Q_strncpyz( wp->arrivalCmd[slot], Cmd_ArgsFrom( 2 ), sizeof( wp->arrivalCmd[slot] ) );
	}
	wp->cmdExecuted[slot] = qfalse;
}

static void CL_TourRunDueWaypointCmds( tourWaypoint_t *wp, float elapsedSec, qboolean runAllRemaining )
{
	int k;

	for ( k = 0; k < wp->numCmds; k++ ) {
		if ( !wp->cmdExecuted[k] && wp->arrivalCmd[k][0]
			&& ( runAllRemaining || elapsedSec >= wp->cmdDelaySec[k] ) ) {
			wp->cmdExecuted[k] = qtrue;
			Cbuf_AddText( va( "%s\n", wp->arrivalCmd[k] ) );
		}
	}
}

static void CL_TourFinishCmd_f( void )
{
	if ( Cmd_Argc() < 2 ) {
		s_finishCmd[0] = '\0';
		return;
	}
	if ( Cmd_Argc() == 2 ) {
		Q_strncpyz( s_finishCmd, Cmd_Argv( 1 ), sizeof( s_finishCmd ) );
	} else {
		Q_strncpyz( s_finishCmd, Cmd_Args(), sizeof( s_finishCmd ) );
	}
}

static void CL_TourStart_f( void )
{
	if ( s_numWaypoints <= 0 ) {
		Com_Printf( "tour_start: no waypoints added\n" );
		return;
	}

	s_curWaypoint = 0;
	s_tourActive = qtrue;
	s_inPause = qfalse;
	s_pauseRemaining = 0.0f;
	s_wpTravelSec = 0.0f;
	s_yawVel = 0.0f;
	s_pitchVel = 0.0f;
	s_elapsedSec = 0.0f;
	s_stuckTimer = 0.0f;
	s_lastAutoActivateSec = -10.0f;
	s_bestDist2d = 1e9f;
	Com_Printf( "Started human tour with %d waypoints\n", s_numWaypoints );
}

static void CL_TourStop_f( void )
{
	s_tourActive = qfalse;
	s_combatMode = 0;
}

static qboolean CL_TourFindHostileTarget( const vec3_t eyePos, vec3_t outAimPos, float *outDist2d )
{
	int i;
	float bestVisDist = 1e9f;
	qboolean foundVis = qfalse;

	for ( i = 0; i < cl.snap.numEntities; i++ ) {
		const entityState_t *es = &cl.parseEntities[( cl.snap.parseEntitiesNum + i ) & ( MAX_PARSE_ENTITIES - 1 )];
		vec3_t entOrg, aimPos;
		float dx, dy, dist3d;
		trace_t tr;

		if ( es->number == cl.snap.ps.clientNum ) {
			continue;
		}
		if ( es->eFlags & ( EF_DEAD | EF_NODRAW ) ) {
			continue;
		}
		// Match live enemy players/bots or hostile RTCW AI characters
		if ( es->eType == ET_PLAYER ) {
			/* hostile player/bot */
		} else if ( es->eType == ET_AI_CHARACTER ) {
			if ( es->generic1 & RTCW_AIFLAG_FRIENDLY ) {
				continue;
			}
		} else {
			continue;
		}

		VectorCopy( es->pos.trBase, entOrg );
		if ( es->pos.trType == TR_LINEAR || es->pos.trType == TR_GRAVITY ) {
			float dtPos = (float)( cl.serverTime - es->pos.trTime ) * 0.001f;
			if ( dtPos > 0.0f && dtPos < 0.25f ) {
				VectorMA( entOrg, dtPos, es->pos.trDelta, entOrg );
			}
		}
		VectorCopy( entOrg, aimPos );
		aimPos[2] += 10.0f;

		dx = aimPos[0] - eyePos[0];
		dy = aimPos[1] - eyePos[1];
		dist3d = Distance( eyePos, aimPos );
		if ( dist3d < 8.0f || dist3d > 1400.0f ) {
			continue;
		}

		CM_BoxTrace( &tr, eyePos, aimPos, NULL, NULL, 0, CONTENTS_SOLID, qfalse );
		if ( tr.fraction >= 0.98f && dist3d < bestVisDist ) {
			bestVisDist = dist3d;
			VectorCopy( aimPos, outAimPos );
			*outDist2d = sqrtf( dx * dx + dy * dy );
			foundVis = qtrue;
		}
	}

	return foundVis;
}

void CL_TourInit( void )
{
	Cmd_AddCommand( "tour_clear", CL_TourClear_f );
	Cmd_AddCommand( "tour_add", CL_TourAdd_f );
	Cmd_AddCommand( "tour_wp_fire", CL_TourWpFire_f );
	Cmd_AddCommand( "tour_wp_cmd", CL_TourWpCmd_f );
	Cmd_AddCommand( "tour_combat", CL_TourCombat_f );
	Cmd_AddCommand( "tour_finish_cmd", CL_TourFinishCmd_f );
	Cmd_AddCommand( "tour_start", CL_TourStart_f );
	Cmd_AddCommand( "tour_stop", CL_TourStop_f );
}

void CL_TourShutdown( void )
{
	s_tourActive = qfalse;
	s_combatMode = 0;
	Cmd_RemoveCommand( "tour_clear" );
	Cmd_RemoveCommand( "tour_add" );
	Cmd_RemoveCommand( "tour_wp_fire" );
	Cmd_RemoveCommand( "tour_wp_cmd" );
	Cmd_RemoveCommand( "tour_combat" );
	Cmd_RemoveCommand( "tour_finish_cmd" );
	Cmd_RemoveCommand( "tour_start" );
	Cmd_RemoveCommand( "tour_stop" );
}

void CL_TourApplyMove( usercmd_t *cmd, int frameMsec )
{
	float dt;
	vec3_t playerPos;
	float deltaYawOffset, deltaPitchOffset;
	float curWorldYaw, curWorldPitch;
	float desiredWorldYaw, desiredWorldPitch;
	float newWorldYaw, newWorldPitch;
	tourWaypoint_t *wp;
	float dx, dy, dz, dist2d;

	if ( !s_tourActive || clc.state != CA_ACTIVE || !cl.snap.valid ) {
		return;
	}

	if ( s_curWaypoint >= s_numWaypoints ) {
		s_tourActive = qfalse;
		if ( s_finishCmd[0] ) {
			Cbuf_AddText( va( "%s\n", s_finishCmd ) );
		}
		return;
	}

	dt = (float)frameMsec * 0.001f;
	if ( dt <= 0.0f ) {
		dt = 0.001f;
	} else if ( dt > 0.1f ) {
		dt = 0.1f;
	}
	s_elapsedSec += dt;
	s_wpTravelSec += dt;

	VectorCopy( cl.snap.ps.origin, playerPos );
	deltaYawOffset = SHORT2ANGLE( cl.snap.ps.delta_angles[YAW] );
	deltaPitchOffset = SHORT2ANGLE( cl.snap.ps.delta_angles[PITCH] );
	curWorldYaw = AngleNormalize180( cl.viewangles[YAW] + deltaYawOffset );
	curWorldPitch = AngleNormalize180( cl.viewangles[PITCH] + deltaPitchOffset );

	if ( s_combatMode ) {
		vec3_t eyePos, targPos;
		float targDist2d = 0.0f;
		float wpDist2d;

		VectorCopy( playerPos, eyePos );
		eyePos[2] += (float)cl.snap.ps.viewheight;

		wp = &s_waypoints[s_curWaypoint];
		wpDist2d = sqrtf(
			( wp->pos[0] - playerPos[0] ) * ( wp->pos[0] - playerPos[0] ) +
			( wp->pos[1] - playerPos[1] ) * ( wp->pos[1] - playerPos[1] ) );

		// Only fire waypoint arrival commands & pause timers once near the waypoint (or in single-anchor arena mode)
		if ( s_inPause || wpDist2d < 56.0f || s_numWaypoints == 1 ) {
			CL_TourRunDueWaypointCmds( wp, s_wpTravelSec, qfalse );
			if ( wp->pauseSec > 0.05f && s_wpTravelSec >= wp->pauseSec ) {
				CL_TourRunDueWaypointCmds( wp, s_wpTravelSec, qtrue );
				s_inPause = qfalse;
				s_curWaypoint++;
				s_wpTravelSec = 0.0f;
				s_stuckTimer = 0.0f;
				s_bestDist2d = 1e9f;
				if ( s_curWaypoint >= s_numWaypoints ) {
					s_tourActive = qfalse;
					s_combatMode = 0;
					if ( s_finishCmd[0] ) {
						Cbuf_AddText( va( "%s\n", s_finishCmd ) );
					}
					return;
				}
			}
		}

		if ( CL_TourFindHostileTarget( eyePos, targPos, &targDist2d ) ) {
			float tdx = targPos[0] - eyePos[0];
			float tdy = targPos[1] - eyePos[1];
			float tdz = targPos[2] - eyePos[2];
			float tDist2d = sqrtf( tdx * tdx + tdy * tdy );
			float aimErr;
			float fwd = 0.0f;
			float strafe;

			if ( !s_inPause && wpDist2d >= 56.0f && s_numWaypoints > 1 ) {
				s_wpTravelSec -= dt;
			}

			desiredWorldYaw = (float)( atan2( tdy, tdx ) * 180.0 / M_PI );
			desiredWorldPitch = (float)( -atan2( tdz, tDist2d > 1.0f ? tDist2d : 1.0f ) * 180.0 / M_PI );

			newWorldYaw = CL_TourSpringStep( curWorldYaw, desiredWorldYaw, &s_yawVel, 34.0f, 10.0f, 210.0f, dt );
			newWorldPitch = CL_TourSpringStep( curWorldPitch, desiredWorldPitch, &s_pitchVel, 28.0f, 9.5f, 130.0f, dt );

			cl.viewangles[YAW] = newWorldYaw - deltaYawOffset;
			cl.viewangles[PITCH] = Com_Clamp( -70.0f, 70.0f, newWorldPitch ) - deltaPitchOffset;

			if ( targDist2d > s_combatRange + 45.0f ) {
				fwd = 110.0f;
			} else if ( targDist2d < s_combatRange - 55.0f ) {
				fwd = -95.0f;
			}
			strafe = 72.0f * sinf( s_elapsedSec * 1.85f );
			cmd->forwardmove = ClampChar( (int)fwd );
			cmd->rightmove = ClampChar( (int)strafe );

			aimErr = fabsf( CL_TourAngleDelta( desiredWorldYaw, newWorldYaw ) );
			if ( s_combatMode == 1 && aimErr < 45.0f && targDist2d < 950.0f ) {
				cmd->buttons |= BUTTON_ATTACK;
			} else {
				cmd->buttons &= ~BUTTON_ATTACK;
			}
			return;
		}
	}

	wp = &s_waypoints[s_curWaypoint];
	dx = wp->pos[0] - playerPos[0];
	dy = wp->pos[1] - playerPos[1];
	dz = wp->pos[2] - playerPos[2];
	dist2d = sqrtf( dx * dx + dy * dy );

	if ( !s_inPause && dist2d < 34.0f && fabsf( dz ) < 36.0f ) {
		if ( wp->pauseSec > 0.05f ) {
			s_inPause = qtrue;
			s_pauseTotal = wp->pauseSec;
			s_pauseRemaining = wp->pauseSec;
			s_pauseBaseYaw = wp->hasLookYaw ? wp->lookYaw : curWorldYaw;
		} else {
			CL_TourRunDueWaypointCmds( wp, s_wpTravelSec, qtrue );
			Com_Printf( "[skipnotify]tour: reached wp %d/%d at (%.0f, %.0f, %.0f)\n",
				s_curWaypoint + 1, s_numWaypoints, playerPos[0], playerPos[1], playerPos[2] );
			s_curWaypoint++;
			s_wpTravelSec = 0.0f;
			s_stuckTimer = 0.0f;
			s_bestDist2d = 1e9f;
			if ( s_curWaypoint >= s_numWaypoints ) {
				s_tourActive = qfalse;
				Com_Printf( "[skipnotify]tour: completed all %d waypoints\n", s_numWaypoints );
				if ( s_finishCmd[0] ) {
					Cbuf_AddText( va( "%s\n", s_finishCmd ) );
				}
				return;
			}
			wp = &s_waypoints[s_curWaypoint];
			dx = wp->pos[0] - playerPos[0];
			dy = wp->pos[1] - playerPos[1];
			dz = wp->pos[2] - playerPos[2];
			dist2d = sqrtf( dx * dx + dy * dy );
		}
	}

	if ( s_inPause ) {
		float progress = 1.0f - ( s_pauseRemaining / ( s_pauseTotal > 0.01f ? s_pauseTotal : 1.0f ) );
		float pauseElapsed = s_pauseTotal - s_pauseRemaining;
		qboolean steadyAim = ( wp->hasFire || wp->numCmds > 0 ) ? qtrue : qfalse;

		CL_TourRunDueWaypointCmds( wp, pauseElapsed, qfalse );

		if ( wp->hasLookYaw ) {
			float swayScale = steadyAim ? 0.25f : 1.0f;
			desiredWorldYaw = AngleNormalize180( wp->lookYaw + 2.0f * swayScale * sinf( s_elapsedSec * 1.6f ) );
			desiredWorldPitch = wp->pitch + 1.2f * swayScale * sinf( s_elapsedSec * 1.9f );
		} else {
			float panOffset = 22.0f * sinf( progress * 6.2831853f );
			desiredWorldYaw = AngleNormalize180( s_pauseBaseYaw + panOffset );
			desiredWorldPitch = wp->pitch + 3.5f * sinf( progress * 3.1415926f );
		}

		newWorldYaw = CL_TourSpringStep( curWorldYaw, desiredWorldYaw, &s_yawVel, steadyAim ? 26.0f : 14.0f, 8.5f, 135.0f, dt );
		newWorldPitch = CL_TourSpringStep( curWorldPitch, desiredWorldPitch, &s_pitchVel, steadyAim ? 22.0f : 12.0f, 8.0f, 90.0f, dt );

		cl.viewangles[YAW] = newWorldYaw - deltaYawOffset;
		cl.viewangles[PITCH] = Com_Clamp( -70.0f, 70.0f, newWorldPitch ) - deltaPitchOffset;

		cmd->forwardmove = 0;
		cmd->rightmove = 0;
		cmd->upmove = 0;

		if ( wp->hasFire && pauseElapsed >= wp->fireDelaySec &&
			 pauseElapsed <= ( wp->fireDelaySec + wp->fireDurationSec ) ) {
			cmd->buttons |= BUTTON_ATTACK;
		} else if ( wp->hasFire ) {
			cmd->buttons &= ~BUTTON_ATTACK;
		}

		s_pauseRemaining -= dt;
		if ( s_pauseRemaining <= 0.0f ) {
			CL_TourRunDueWaypointCmds( wp, s_pauseTotal, qtrue );
			Com_Printf( "[skipnotify]tour: finished pause wp %d/%d at (%.0f, %.0f, %.0f)\n",
				s_curWaypoint + 1, s_numWaypoints, playerPos[0], playerPos[1], playerPos[2] );
			s_inPause = qfalse;
			s_curWaypoint++;
			s_wpTravelSec = 0.0f;
			s_stuckTimer = 0.0f;
			s_bestDist2d = 1e9f;
		}
		return;
	}

	// Vertical ladder climbing support when on a ladder or climbing to an overhead waypoint
	if ( ( cl.snap.ps.pm_flags & PMF_LADDER ) && fabsf( dz ) >= 20.0f ) {
		desiredWorldYaw = wp->hasLookYaw ? wp->lookYaw : curWorldYaw;
		desiredWorldPitch = ( dz >= 0.0f ) ? ( wp->pitch != 0.0f ? wp->pitch : -28.0f ) : 52.0f;

		newWorldYaw = CL_TourSpringStep( curWorldYaw, desiredWorldYaw, &s_yawVel, 20.0f, 9.0f, 125.0f, dt );
		newWorldPitch = CL_TourSpringStep( curWorldPitch, desiredWorldPitch, &s_pitchVel, 18.0f, 8.5f, 95.0f, dt );

		cl.viewangles[YAW] = newWorldYaw - deltaYawOffset;
		cl.viewangles[PITCH] = Com_Clamp( -70.0f, 70.0f, newWorldPitch ) - deltaPitchOffset;

		cmd->forwardmove = 118;
		cmd->rightmove = 0;
		cmd->upmove = 0;
		s_stuckTimer = 0.0f;
		return;
	}

	desiredWorldYaw = (float)( atan2( dy, dx ) * 180.0 / M_PI );

	if ( wp->hasLookYaw ) {
		if ( wp->pauseSec <= 0.05f ) {
			// Sideways / point-of-interest glance while walking through a room or hallway
			desiredWorldYaw = wp->lookYaw;
		} else if ( dist2d < 85.0f ) {
			// Smoothly begin turning gaze toward the pause target as we slow to a stop
			float blend = ( 85.0f - dist2d ) / 85.0f;
			desiredWorldYaw = AngleNormalize180( desiredWorldYaw + CL_TourAngleDelta( wp->lookYaw, desiredWorldYaw ) * blend );
		}
	} else if ( dist2d < 110.0f && s_curWaypoint + 1 < s_numWaypoints && wp->pauseSec <= 0.05f ) {
		// Smoothly blend look-ahead toward next waypoint as we approach a corner
		tourWaypoint_t *nextWp = &s_waypoints[s_curWaypoint + 1];
		float ndx = nextWp->pos[0] - wp->pos[0];
		float ndy = nextWp->pos[1] - wp->pos[1];
		if ( ndx * ndx + ndy * ndy > 100.0f ) {
			float nextYaw = (float)( atan2( ndy, ndx ) * 180.0 / M_PI );
			float blend = ( 110.0f - dist2d ) / 110.0f * 0.55f;
			desiredWorldYaw = AngleNormalize180( desiredWorldYaw + CL_TourAngleDelta( nextYaw, desiredWorldYaw ) * blend );
		}
	}

	// Add subtle natural human head/hand drift while walking down corridors
	desiredWorldYaw = AngleNormalize180( desiredWorldYaw + 2.2f * sinf( s_elapsedSec * 1.35f ) );

	// Look naturally up/down stairs based on elevation delta, plus waypoint pitch
	{
		float slopePitch = 0.0f;
		if ( dist2d > 20.0f ) {
			slopePitch = (float)( -atan2( dz, dist2d ) * 180.0 / M_PI ) * 0.55f;
			slopePitch = Com_Clamp( -18.0f, 18.0f, slopePitch );
		}
		desiredWorldPitch = wp->pitch + slopePitch + 1.2f * sinf( s_elapsedSec * 2.1f );
	}

	newWorldYaw = CL_TourSpringStep( curWorldYaw, desiredWorldYaw, &s_yawVel, 20.0f, 9.0f, 125.0f, dt );
	newWorldPitch = CL_TourSpringStep( curWorldPitch, desiredWorldPitch, &s_pitchVel, 16.0f, 8.0f, 70.0f, dt );

	cl.viewangles[YAW] = newWorldYaw - deltaYawOffset;
	cl.viewangles[PITCH] = Com_Clamp( -70.0f, 70.0f, newWorldPitch ) - deltaPitchOffset;

	// Decompose world movement direction into player-local forwardmove + rightmove so corners feel fluid
	{
		float moveAngleRad = (float)( ( atan2( dy, dx ) * 180.0 / M_PI - newWorldYaw ) * M_PI / 180.0 );
		float speedScale = wp->walkPace ? 68.0f : 112.0f;
		float fwd = cosf( moveAngleRad ) * speedScale;
		float right = -sinf( moveAngleRad ) * speedScale;

		// Slow down slightly when approaching a stop/pause waypoint
		if ( wp->pauseSec > 0.05f && dist2d < 90.0f ) {
			float slow = 0.45f + 0.55f * ( dist2d / 90.0f );
			fwd *= slow;
			right *= slow;
		}

		cmd->forwardmove = ClampChar( (int)fwd );
		cmd->rightmove = ClampChar( (int)right );
		if ( wp->walkPace ) {
			cmd->buttons |= BUTTON_WALKING;
		} else {
			cmd->buttons &= ~BUTTON_WALKING;
		}
	}

	// Support arrival commands and burst firing while running through non-pause waypoints
	if ( wp->pauseSec <= 0.05f ) {
		CL_TourRunDueWaypointCmds( wp, s_wpTravelSec, qfalse );
		if ( wp->hasFire ) {
			if ( s_wpTravelSec >= wp->fireDelaySec && s_wpTravelSec <= ( wp->fireDelaySec + wp->fireDurationSec ) ) {
				cmd->buttons |= BUTTON_ATTACK;
			} else {
				cmd->buttons &= ~BUTTON_ATTACK;
			}
		}
	}

	// Unstick helper if waiting on a sliding door or brushing a step/pillar
	if ( dist2d < s_bestDist2d - 4.0f ) {
		s_bestDist2d = dist2d;
		s_stuckTimer = 0.0f;
	} else {
		s_stuckTimer += dt;
		if ( s_stuckTimer >= 0.28f && ( s_elapsedSec - s_lastAutoActivateSec ) >= 2.0f ) {
			s_lastAutoActivateSec = s_elapsedSec;
			Cbuf_AddText( "activate\n" );
		}
		if ( s_stuckTimer > 1.0f && s_stuckTimer < 1.4f ) {
			cmd->rightmove = ( ( s_curWaypoint & 1 ) ? 80 : -80 );
			cmd->upmove = 60;
		} else if ( s_stuckTimer > 2.8f ) {
			// Skip unreachable waypoint rather than getting stuck forever
			Com_Printf( "[skipnotify]tour: advancing past stalled waypoint %d\n", s_curWaypoint + 1 );
			s_curWaypoint++;
			s_wpTravelSec = 0.0f;
			s_stuckTimer = 0.0f;
			s_bestDist2d = 1e9f;
		}
	}
}
