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

#include "g_local.h"



/*
===============================================================================

PUSHMOVE

===============================================================================
*/

typedef struct {
	gentity_t	*ent;
	vec3_t	origin;
	vec3_t	angles;
	float	deltayaw;
	int		groundEntityNum;
} pushed_t;
pushed_t	pushed[MAX_GENTITIES], *pushed_p;


/*
============
G_TestEntityPosition

============
*/
gentity_t	*G_TestEntityPosition( gentity_t *ent ) {
	trace_t	tr;
	int		mask;

	if ( ent->clipmask ) {
		mask = ent->clipmask;
	} else {
		mask = MASK_SOLID;
	}
	if ( ent->client ) {
		trap_Trace( &tr, ent->client->ps.origin, ent->r.mins, ent->r.maxs, ent->client->ps.origin, ent->s.number, mask );
	} else {
		trap_Trace( &tr, ent->s.pos.trBase, ent->r.mins, ent->r.maxs, ent->s.pos.trBase, ent->s.number, mask );
	}
	
	if (tr.startsolid)
		return &g_entities[ tr.entityNum ];
		
	return NULL;
}

/*
================
G_CreateRotationMatrix
================
*/
void G_CreateRotationMatrix(vec3_t angles, vec3_t matrix[3]) {
	AngleVectors(angles, matrix[0], matrix[1], matrix[2]);
	VectorInverse(matrix[1]);
}

/*
================
G_TransposeMatrix
================
*/
void G_TransposeMatrix(vec3_t matrix[3], vec3_t transpose[3]) {
	int i, j;
	for (i = 0; i < 3; i++) {
		for (j = 0; j < 3; j++) {
			transpose[i][j] = matrix[j][i];
		}
	}
}

/*
================
G_RotatePoint
================
*/
void G_RotatePoint(vec3_t point, vec3_t matrix[3]) {
	vec3_t tvec;

	VectorCopy(point, tvec);
	point[0] = DotProduct(matrix[0], tvec);
	point[1] = DotProduct(matrix[1], tvec);
	point[2] = DotProduct(matrix[2], tvec);
}

/*
==================
G_TryPushingEntity

Returns qfalse if the move is blocked
==================
*/
qboolean	G_TryPushingEntity( gentity_t *check, gentity_t *pusher, vec3_t move, vec3_t amove ) {
	vec3_t		matrix[3], transpose[3];
	vec3_t		org, org2, move2;
	gentity_t	*block;

	// EF_MOVER_STOP will just stop when contacting another entity
	// instead of pushing it, but entities can still ride on top of it
	if ( ( pusher->s.eFlags & EF_MOVER_STOP ) && 
		check->s.groundEntityNum != pusher->s.number ) {
		return qfalse;
	}

	// save off the old position
	if (pushed_p > &pushed[MAX_GENTITIES]) {
		G_Error( "pushed_p > &pushed[MAX_GENTITIES]" );
	}
	pushed_p->ent = check;
	pushed_p->groundEntityNum = check->s.groundEntityNum;
	VectorCopy (check->s.pos.trBase, pushed_p->origin);
	VectorCopy (check->s.apos.trBase, pushed_p->angles);
	if ( check->client ) {
		pushed_p->deltayaw = check->client->ps.delta_angles[YAW];
		VectorCopy (check->client->ps.origin, pushed_p->origin);
	}
	pushed_p++;

	// try moving the contacted entity 
	// figure movement due to the pusher's amove
	G_CreateRotationMatrix( amove, transpose );
	G_TransposeMatrix( transpose, matrix );
	if ( check->client ) {
		VectorSubtract (check->client->ps.origin, pusher->r.currentOrigin, org);
	}
	else {
		VectorSubtract (check->s.pos.trBase, pusher->r.currentOrigin, org);
	}
	VectorCopy( org, org2 );
	G_RotatePoint( org2, matrix );
	VectorSubtract (org2, org, move2);
	// add movement
	VectorAdd (check->s.pos.trBase, move, check->s.pos.trBase);
	VectorAdd (check->s.pos.trBase, move2, check->s.pos.trBase);
	if ( check->client ) {
		VectorAdd (check->client->ps.origin, move, check->client->ps.origin);
		VectorAdd (check->client->ps.origin, move2, check->client->ps.origin);
		// make sure the client's view rotates when on a rotating mover
		check->client->ps.delta_angles[YAW] += ANGLE2SHORT(amove[YAW]);
	}
	else if ( check->s.eType == ET_AI_CHARACTER ) {
		check->s.apos.trBase[YAW] += amove[YAW];
	}

	// may have pushed them off an edge
	if ( check->s.groundEntityNum != pusher->s.number ) {
		check->s.groundEntityNum = ENTITYNUM_NONE;
	}

	block = G_TestEntityPosition( check );
	if (!block) {
		// pushed ok
		if ( check->client ) {
			VectorCopy( check->client->ps.origin, check->r.currentOrigin );
		} else {
			VectorCopy( check->s.pos.trBase, check->r.currentOrigin );
		}
		if ( check->s.eType == ET_AI_CHARACTER ) {
			VectorCopy( check->r.currentOrigin, check->s.origin );
			VectorCopy( check->s.apos.trBase, check->r.currentAngles );
			VectorCopy( check->r.currentAngles, check->s.angles );
		}
		trap_LinkEntity (check);
		return qtrue;
	}

	// if it is ok to leave in the old position, do it
	// this is only relevant for riding entities, not pushed
	// Sliding trapdoors can cause this.
	VectorCopy( (pushed_p-1)->origin, check->s.pos.trBase);
	if ( check->client ) {
		VectorCopy( (pushed_p-1)->origin, check->client->ps.origin);
	}
	VectorCopy( (pushed_p-1)->angles, check->s.apos.trBase );
	block = G_TestEntityPosition (check);
	if ( !block ) {
		check->s.groundEntityNum = ENTITYNUM_NONE;
		if ( check->s.eType == ET_AI_CHARACTER ) {
			VectorCopy( check->s.pos.trBase, check->r.currentOrigin );
			VectorCopy( check->r.currentOrigin, check->s.origin );
			VectorCopy( check->s.apos.trBase, check->r.currentAngles );
			VectorCopy( check->r.currentAngles, check->s.angles );
			trap_LinkEntity( check );
		}
		pushed_p--;
		return qtrue;
	}

	// blocked
	return qfalse;
}

/*
==================
G_CheckProxMinePosition
==================
*/
qboolean G_CheckProxMinePosition( gentity_t *check ) {
	vec3_t		start, end;
	trace_t	tr;

	VectorMA(check->s.pos.trBase, 0.125, check->movedir, start);
	VectorMA(check->s.pos.trBase, 2, check->movedir, end);
	trap_Trace( &tr, start, NULL, NULL, end, check->s.number, MASK_SOLID );
	
	if (tr.startsolid || tr.fraction < 1)
		return qfalse;

	return qtrue;
}

/*
==================
G_TryPushingProxMine
==================
*/
qboolean G_TryPushingProxMine( gentity_t *check, gentity_t *pusher, vec3_t move, vec3_t amove ) {
	vec3_t		forward, right, up;
	vec3_t		org, org2, move2;
	int ret;

	// we need this for pushing things later
	VectorSubtract (vec3_origin, amove, org);
	AngleVectors (org, forward, right, up);

	// try moving the contacted entity 
	VectorAdd (check->s.pos.trBase, move, check->s.pos.trBase);

	// figure movement due to the pusher's amove
	VectorSubtract (check->s.pos.trBase, pusher->r.currentOrigin, org);
	org2[0] = DotProduct (org, forward);
	org2[1] = -DotProduct (org, right);
	org2[2] = DotProduct (org, up);
	VectorSubtract (org2, org, move2);
	VectorAdd (check->s.pos.trBase, move2, check->s.pos.trBase);

	ret = G_CheckProxMinePosition( check );
	if (ret) {
		VectorCopy( check->s.pos.trBase, check->r.currentOrigin );
		trap_LinkEntity (check);
	}
	return ret;
}

void G_ExplodeMissile( gentity_t *ent );

/*
============
G_MoverPush

Objects need to be moved back on a failed push,
otherwise riders would continue to slide.
If qfalse is returned, *obstacle will be the blocking entity
============
*/
qboolean G_MoverPush( gentity_t *pusher, vec3_t move, vec3_t amove, gentity_t **obstacle ) {
	int			i, e;
	gentity_t	*check;
	vec3_t		mins, maxs;
	pushed_t	*p;
	int			entityList[MAX_GENTITIES];
	int			listedEntities;
	vec3_t		totalMins, totalMaxs;

	*obstacle = NULL;


	// mins/maxs are the bounds at the destination
	// totalMins / totalMaxs are the bounds for the entire move
	if ( pusher->r.currentAngles[0] || pusher->r.currentAngles[1] || pusher->r.currentAngles[2]
		|| amove[0] || amove[1] || amove[2] ) {
		float		radius;

		radius = RadiusFromBounds( pusher->r.mins, pusher->r.maxs );
		for ( i = 0 ; i < 3 ; i++ ) {
			mins[i] = pusher->r.currentOrigin[i] + move[i] - radius;
			maxs[i] = pusher->r.currentOrigin[i] + move[i] + radius;
			totalMins[i] = mins[i] - move[i];
			totalMaxs[i] = maxs[i] - move[i];
		}
	} else {
		for (i=0 ; i<3 ; i++) {
			mins[i] = pusher->r.absmin[i] + move[i];
			maxs[i] = pusher->r.absmax[i] + move[i];
		}

		VectorCopy( pusher->r.absmin, totalMins );
		VectorCopy( pusher->r.absmax, totalMaxs );
		for (i=0 ; i<3 ; i++) {
			if ( move[i] > 0 ) {
				totalMaxs[i] += move[i];
			} else {
				totalMins[i] += move[i];
			}
		}
	}

	// unlink the pusher so we don't get it in the entityList
	trap_UnlinkEntity( pusher );

	listedEntities = trap_EntitiesInBox( totalMins, totalMaxs, entityList, MAX_GENTITIES );

	// move the pusher to its final position
	VectorAdd( pusher->r.currentOrigin, move, pusher->r.currentOrigin );
	VectorAdd( pusher->r.currentAngles, amove, pusher->r.currentAngles );
	trap_LinkEntity( pusher );

	// see if any solid entities are inside the final position
	for ( e = 0 ; e < listedEntities ; e++ ) {
		check = &g_entities[ entityList[ e ] ];

#ifdef MISSIONPACK
		if ( check->s.eType == ET_MISSILE ) {
			// if it is a prox mine
			if ( !strcmp(check->classname, "prox mine") ) {
				// if this prox mine is attached to this mover try to move it with the pusher
				if ( check->enemy == pusher ) {
					if (!G_TryPushingProxMine( check, pusher, move, amove )) {
						//explode
						check->s.loopSound = 0;
						G_AddEvent( check, EV_PROXIMITY_MINE_TRIGGER, 0 );
						G_ExplodeMissile(check);
						if (check->activator) {
							G_FreeEntity(check->activator);
							check->activator = NULL;
						}
						//G_Printf("prox mine explodes\n");
					}
				}
				else {
					//check if the prox mine is crushed by the mover
					if (!G_CheckProxMinePosition( check )) {
						//explode
						check->s.loopSound = 0;
						G_AddEvent( check, EV_PROXIMITY_MINE_TRIGGER, 0 );
						G_ExplodeMissile(check);
						if (check->activator) {
							G_FreeEntity(check->activator);
							check->activator = NULL;
						}
						//G_Printf("prox mine explodes\n");
					}
				}
				continue;
			}
		}
#endif
		// RTCW actors ride and collide with movers just like players.
		if ( check->s.eType != ET_ITEM && check->s.eType != ET_PLAYER &&
			check->s.eType != ET_AI_CHARACTER && !check->physicsObject ) {
			continue;
		}

		// if the entity is standing on the pusher, it will definitely be moved
		if ( check->s.groundEntityNum != pusher->s.number ) {
			// see if the ent needs to be tested
			if ( check->r.absmin[0] >= maxs[0]
			|| check->r.absmin[1] >= maxs[1]
			|| check->r.absmin[2] >= maxs[2]
			|| check->r.absmax[0] <= mins[0]
			|| check->r.absmax[1] <= mins[1]
			|| check->r.absmax[2] <= mins[2] ) {
				continue;
			}
			// see if the ent's bbox is inside the pusher's final position
			// this does allow a fast moving object to pass through a thin entity...
			if (!G_TestEntityPosition (check)) {
				continue;
			}
		}

		// the entity needs to be pushed
		if ( G_TryPushingEntity( check, pusher, move, amove ) ) {
			continue;
		}

		// the move was blocked an entity

		// bobbing entities are instant-kill and never get blocked
		if ( pusher->s.pos.trType == TR_SINE || pusher->s.apos.trType == TR_SINE ) {
			G_Damage( check, pusher, pusher, NULL, NULL, 99999, 0, MOD_CRUSH );
			continue;
		}

		
		// save off the obstacle so we can call the block function (crush, etc)
		*obstacle = check;

		// move back any entities we already moved
		// go backwards, so if the same entity was pushed
		// twice, it goes back to the original position
		for ( p=pushed_p-1 ; p>=pushed ; p-- ) {
			VectorCopy (p->origin, p->ent->s.pos.trBase);
			VectorCopy (p->angles, p->ent->s.apos.trBase);
			if ( p->ent->client ) {
				p->ent->client->ps.delta_angles[YAW] = p->deltayaw;
				VectorCopy (p->origin, p->ent->client->ps.origin);
			}
			if ( p->ent->s.eType == ET_AI_CHARACTER ) {
				VectorCopy( p->origin, p->ent->r.currentOrigin );
				VectorCopy( p->origin, p->ent->s.origin );
				VectorCopy( p->angles, p->ent->r.currentAngles );
				VectorCopy( p->angles, p->ent->s.angles );
				p->ent->s.groundEntityNum = p->groundEntityNum;
			}
			trap_LinkEntity (p->ent);
		}
		return qfalse;
	}

	return qtrue;
}


/*
=================
G_MoverTeam
=================
*/
void G_MoverTeam( gentity_t *ent ) {
	vec3_t		move, amove;
	gentity_t	*part, *obstacle;
	vec3_t		origin, angles;

	obstacle = NULL;

	// make sure all team members can move before committing
	// any moves or calling any think functions
	// if the move is blocked, all moved objects will be backed out
	pushed_p = pushed;
	for (part = ent ; part ; part=part->teamchain) {
		// get current position
		BG_EvaluateTrajectory( &part->s.pos, level.time, origin );
		BG_EvaluateTrajectory( &part->s.apos, level.time, angles );
		VectorSubtract( origin, part->r.currentOrigin, move );
		VectorSubtract( angles, part->r.currentAngles, amove );
		if ( !G_MoverPush( part, move, amove, &obstacle ) ) {
			break;	// move was blocked
		}
	}

	if (part) {
		// go back to the previous position
		for ( part = ent ; part ; part = part->teamchain ) {
			part->s.pos.trTime += level.time - level.previousTime;
			part->s.apos.trTime += level.time - level.previousTime;
			BG_EvaluateTrajectory( &part->s.pos, level.time, part->r.currentOrigin );
			BG_EvaluateTrajectory( &part->s.apos, level.time, part->r.currentAngles );
			trap_LinkEntity( part );
		}

		// if the pusher has a "blocked" function, call it
		if (ent->blocked) {
			ent->blocked( ent, obstacle );
		}
		return;
	}

	// the move succeeded
	for ( part = ent ; part ; part = part->teamchain ) {
		// call the reached function if time is at or past end point
		if ( part->s.pos.trType == TR_LINEAR_STOP ) {
			if ( level.time >= part->s.pos.trTime + part->s.pos.trDuration ) {
				if ( part->reached ) {
					part->reached( part );
				}
			}
		}
		if ( part->s.apos.trType == TR_LINEAR_STOP ) {
			if ( level.time >= part->s.apos.trTime + part->s.apos.trDuration ) {
				if ( part->reached ) {
					part->reached( part );
				}
			}
		}
	}
}

/*
================
G_RunMover

================
*/
void G_RunMover( gentity_t *ent ) {
	// if not a team captain, don't do anything, because
	// the captain will handle everything
	if ( ent->flags & FL_TEAMMEMBER ) {
		return;
	}

	// if stationary at one of the positions, don't move anything
	if ( ent->s.pos.trType != TR_STATIONARY || ent->s.apos.trType != TR_STATIONARY ) {
		G_MoverTeam( ent );
	}

	// check think function
	G_RunThink( ent );
}

/*
============================================================================

GENERAL MOVERS

Doors, plats, and buttons are all binary (two position) movers
Pos1 is "at rest", pos2 is "activated"
============================================================================
*/

/*
===============
SetMoverState
===============
*/
void SetMoverState( gentity_t *ent, moverState_t moverState, int time ) {
	vec3_t			delta;
	float			f;

	ent->moverState = moverState;

	ent->s.pos.trTime = time;
	switch( moverState ) {
	case MOVER_POS1:
		VectorCopy( ent->pos1, ent->s.pos.trBase );
		ent->s.pos.trType = TR_STATIONARY;
		ent->active = qfalse;
		break;
	case MOVER_POS2:
		VectorCopy( ent->pos2, ent->s.pos.trBase );
		ent->s.pos.trType = TR_STATIONARY;
		break;
	case MOVER_POS3:
		VectorCopy( ent->pos3, ent->s.pos.trBase );
		ent->s.pos.trType = TR_STATIONARY;
		break;
	case MOVER_2TO3:
		VectorCopy( ent->pos2, ent->s.pos.trBase );
		VectorSubtract( ent->pos3, ent->pos2, delta );
		f = 1000.0 / ent->s.pos.trDuration;
		VectorScale( delta, f, ent->s.pos.trDelta );
		ent->s.pos.trType = TR_LINEAR_STOP;
		break;
	case MOVER_3TO2:
		VectorCopy( ent->pos3, ent->s.pos.trBase );
		VectorSubtract( ent->pos2, ent->pos3, delta );
		f = 1000.0 / ent->s.pos.trDuration;
		VectorScale( delta, f, ent->s.pos.trDelta );
		ent->s.pos.trType = TR_LINEAR_STOP;
		break;
	case MOVER_1TO2:
		VectorCopy( ent->pos1, ent->s.pos.trBase );
		VectorSubtract( ent->pos2, ent->pos1, delta );
		if ( ent->closespeed > 0 && ent->gDuration > 0 ) {
			ent->s.pos.trDuration = ent->gDuration;
		}
		f = 1000.0 / ent->s.pos.trDuration;
		VectorScale( delta, f, ent->s.pos.trDelta );
		ent->s.pos.trType = TR_LINEAR_STOP;
		break;
	case MOVER_2TO1:
		VectorCopy( ent->pos2, ent->s.pos.trBase );
		VectorSubtract( ent->pos1, ent->pos2, delta );
		if ( ent->closespeed > 0 && ent->gDurationBack > 0 ) {
			ent->s.pos.trDuration = ent->gDurationBack;
		}
		f = 1000.0 / ent->s.pos.trDuration;
		VectorScale( delta, f, ent->s.pos.trDelta );
		ent->s.pos.trType = TR_LINEAR_STOP;
		break;
	case MOVER_POS1ROTATE:
		ent->s.apos.trTime = time;
		VectorClear( ent->s.apos.trBase );
		VectorClear( ent->s.apos.trDelta );
		ent->s.apos.trType = TR_STATIONARY;
		ent->active = qfalse;
		BG_EvaluateTrajectory( &ent->s.apos, level.time, ent->r.currentAngles );
		break;
	case MOVER_POS2ROTATE:
		ent->s.apos.trTime = time;
		VectorScale( ent->rotate, ent->angle, ent->s.apos.trBase );
		VectorClear( ent->s.apos.trDelta );
		ent->s.apos.trType = TR_STATIONARY;
		BG_EvaluateTrajectory( &ent->s.apos, level.time, ent->r.currentAngles );
		break;
	case MOVER_1TO2ROTATE:
		ent->s.apos.trTime = time;
		VectorClear( ent->s.apos.trBase );
		ent->s.apos.trDuration = ent->gDuration > 0 ? ent->gDuration : 1000;
		if ( ent->flags & FL_KICKACTIVATE ) {
			ent->s.apos.trDuration /= 2;
			if ( ent->s.apos.trDuration <= 0 ) {
				ent->s.apos.trDuration = 1;
			}
		}
		f = 1000.0f / ent->s.apos.trDuration;
		VectorScale( ent->rotate, f * ent->angle, ent->s.apos.trDelta );
		ent->s.apos.trType = TR_LINEAR_STOP;
		BG_EvaluateTrajectory( &ent->s.apos, level.time, ent->r.currentAngles );
		break;
	case MOVER_2TO1ROTATE:
		ent->flags &= ~FL_KICKACTIVATE;
		ent->s.apos.trTime = time;
		VectorScale( ent->rotate, ent->angle, ent->s.apos.trBase );
		ent->s.apos.trDuration = ent->gDurationBack > 0 ? ent->gDurationBack : ( ent->gDuration > 0 ? ent->gDuration : 1000 );
		f = 1000.0f / ent->s.apos.trDuration;
		VectorScale( ent->s.apos.trBase, -f, ent->s.apos.trDelta );
		ent->s.apos.trType = TR_LINEAR_STOP;
		ent->active = qfalse;
		BG_EvaluateTrajectory( &ent->s.apos, level.time, ent->r.currentAngles );
		break;
	}
	BG_EvaluateTrajectory( &ent->s.pos, level.time, ent->r.currentOrigin );
	trap_LinkEntity( ent );
}

/*
================
MatchTeam

All entities in a mover team will move from pos1 to pos2
in the same amount of time
================
*/
void MatchTeam( gentity_t *teamLeader, int moverState, int time ) {
	gentity_t		*member;

	for ( member = teamLeader ; member ; member = member->teamchain ) {
		if ( teamLeader->flags & FL_KICKACTIVATE ) {
			member->flags |= FL_KICKACTIVATE;
		} else {
			member->flags &= ~FL_KICKACTIVATE;
		}
		SetMoverState( member, moverState, time );
	}
}



static void MatchTeamReverseAngleOnSlaves( gentity_t *teamLeader, int moverState, int time ) {
	gentity_t *slave;

	for ( slave = teamLeader ; slave ; slave = slave->teamchain ) {
		if ( teamLeader->flags & FL_KICKACTIVATE ) {
			slave->flags |= FL_KICKACTIVATE;
		} else {
			slave->flags &= ~FL_KICKACTIVATE;
		}
		slave->angle *= -1.0f;
		SetMoverState( slave, moverState, time );
	}
}

static void ReturnToPos1Rotate( gentity_t *ent ) {
	MatchTeam( ent, MOVER_2TO1ROTATE, level.time );

	ent->s.loopSound = ent->sound3to2;
	if ( ent->sound2to1 ) {
		G_AddEvent( ent, EV_GENERAL_SOUND, ent->sound2to1 );
	}
}

static qboolean IsBinaryMoverBlocked( gentity_t *ent, gentity_t *other, gentity_t *activator ) {
	vec3_t dir, angles, pos, vec, forward;
	float dot;
	qboolean is_relay = qfalse;

	if ( Q_stricmp( ent->classname, "func_door_rotating" ) != 0 ) {
		return qfalse;
	}
	if ( ent->spawnflags & 32 ) { // FORCE
		return qfalse;
	}
	if ( !activator ) {
		if ( other && Q_stricmp( other->classname, "target_relay" ) == 0 ) {
			is_relay = qtrue;
		} else {
			return qfalse;
		}
	}

	VectorAdd( ent->r.absmin, ent->r.absmax, pos );
	VectorScale( pos, 0.5f, pos );

	VectorSubtract( pos, ent->s.origin, dir );
	vectoangles( dir, angles );

	if ( ent->rotate[YAW] ) {
		angles[YAW] += ent->angle;
	} else if ( ent->rotate[PITCH] ) {
		angles[PITCH] += ent->angle;
	} else if ( ent->rotate[ROLL] ) {
		angles[ROLL] += ent->angle;
	}

	AngleVectors( angles, forward, NULL, NULL );
	if ( is_relay ) {
		VectorSubtract( other->r.currentOrigin, pos, vec );
	} else {
		VectorSubtract( activator->r.currentOrigin, pos, vec );
	}
	VectorNormalize( vec );
	dot = DotProduct( vec, forward );
	return ( dot >= 0.0f ) ? qtrue : qfalse;
}

void Blocked_DoorRotate( gentity_t *ent, gentity_t *other );

/*
================
ReturnToPos1
================
*/
void ReturnToPos1( gentity_t *ent ) {
	MatchTeam( ent, MOVER_2TO1, level.time );

	// looping sound
	ent->s.loopSound = ent->sound3to2 ? ent->sound3to2 : ent->soundLoop;

	// starting sound
	if ( ent->sound2to1 ) {
		G_AddEvent( ent, EV_GENERAL_SOUND, ent->sound2to1 );
	}
}


/*
================
Reached_BinaryMover
================
*/
void Reached_BinaryMover( gentity_t *ent ) {

	// stop the looping sound
	ent->s.loopSound = ent->soundLoop;

	if ( ent->moverState == MOVER_1TO2 ) {
		// reached pos2
		SetMoverState( ent, MOVER_POS2, level.time );

		// play sound
		if ( ent->soundPos2 ) {
			G_AddEvent( ent, EV_GENERAL_SOUND, ent->soundPos2 );
		}

		// fire targets
		if ( !ent->activator ) {
			ent->activator = ent;
		}
		G_UseTargets( ent, ent->activator );

		if ( ent->flags & FL_TOGGLE ) {
			ent->active = qfalse;
			ent->think = ReturnToPos1;
			ent->nextthink = 0;
			return;
		}

		// return to pos1 after a delay
		if ( ent->wait != -1000 ) {
			ent->think = ReturnToPos1;
			ent->nextthink = level.time + ent->wait;
		}
	} else if ( ent->moverState == MOVER_2TO1 ) {
		// reached pos1
		SetMoverState( ent, MOVER_POS1, level.time );

		// play sound
		if ( ent->soundPos1 ) {
			G_AddEvent( ent, EV_GENERAL_SOUND, ent->soundPos1 );
		}

		// close areaportals
		if ( ent->teammaster == ent || !ent->teammaster ) {
			trap_AdjustAreaPortalState( ent, qfalse );
		}
	} else if ( ent->moverState == MOVER_1TO2ROTATE ) {
		SetMoverState( ent, MOVER_POS2ROTATE, level.time );

		if ( ( ent->flags & FL_KICKACTIVATE ) && ent->soundKickedEnd ) {
			G_AddEvent( ent, EV_GENERAL_SOUND, ent->soundKickedEnd );
		} else if ( ent->soundPos2 ) {
			G_AddEvent( ent, EV_GENERAL_SOUND, ent->soundPos2 );
		}
		ent->flags &= ~FL_KICKACTIVATE;

		if ( !ent->activator ) {
			ent->activator = ent;
		}
		G_UseTargets( ent, ent->activator );

		if ( ent->flags & FL_TOGGLE ) {
			ent->active = qfalse;
			ent->think = ReturnToPos1Rotate;
			ent->nextthink = 0;
			return;
		}

		if ( ent->wait != -1000 ) {
			ent->think = ReturnToPos1Rotate;
			ent->nextthink = level.time + ent->wait;
		}
	} else if ( ent->moverState == MOVER_2TO1ROTATE ) {
		SetMoverState( ent, MOVER_POS1ROTATE, level.time );

		if ( ent->soundPos1 ) {
			G_AddEvent( ent, EV_GENERAL_SOUND, ent->soundPos1 );
		}

		if ( ent->teammaster == ent || !ent->teammaster ) {
			trap_AdjustAreaPortalState( ent, qfalse );
		}
	} else {
		G_Error( "Reached_BinaryMover: bad moverState" );
	}
}


/*
================
Use_BinaryMover
================
*/
void Use_BinaryMover( gentity_t *ent, gentity_t *other, gentity_t *activator ) {
	int		total;
	int		partial;

	// only the master should be used
	if ( ent->flags & FL_TEAMMEMBER ) {
		Use_BinaryMover( ent->teammaster, other, activator );
		return;
	}

	ent->activator = activator;

	if ( ( ent->moverState == MOVER_POS1 || ent->moverState == MOVER_POS1ROTATE ) &&
		 IsBinaryMoverBlocked( ent, other, activator ) ) {
		MatchTeamReverseAngleOnSlaves( ent, MOVER_1TO2ROTATE, level.time + 50 );
		if ( ( ent->flags & FL_KICKACTIVATE ) && ent->soundKicked ) {
			G_AddEvent( ent, EV_GENERAL_SOUND, ent->soundKicked );
		} else if ( ent->sound1to2 ) {
			G_AddEvent( ent, EV_GENERAL_SOUND, ent->sound1to2 );
		}
		ent->s.loopSound = ent->sound2to3;
		if ( ent->teammaster == ent || !ent->teammaster ) {
			trap_AdjustAreaPortalState( ent, qtrue );
		}
		return;
	}

	if ( ent->moverState == MOVER_POS1 ) {
		// start moving 50 msec later, becase if this was player
		// triggered, level.time hasn't been advanced yet
		MatchTeam( ent, MOVER_1TO2, level.time + 50 );

		// starting sound
		if ( ent->sound1to2 ) {
			G_AddEvent( ent, EV_GENERAL_SOUND, ent->sound1to2 );
		}

		// looping sound
		ent->s.loopSound = ent->sound2to3 ? ent->sound2to3 : ent->soundLoop;

		// open areaportal
		if ( ent->teammaster == ent || !ent->teammaster ) {
			trap_AdjustAreaPortalState( ent, qtrue );
		}
		return;
	}

	if ( ent->moverState == MOVER_POS1ROTATE ) {
		MatchTeam( ent, MOVER_1TO2ROTATE, level.time + 50 );

		if ( ( ent->flags & FL_KICKACTIVATE ) && ent->soundKicked ) {
			G_AddEvent( ent, EV_GENERAL_SOUND, ent->soundKicked );
		} else if ( ent->sound1to2 ) {
			G_AddEvent( ent, EV_GENERAL_SOUND, ent->sound1to2 );
		}

		ent->s.loopSound = ent->sound2to3;

		if ( ent->teammaster == ent || !ent->teammaster ) {
			trap_AdjustAreaPortalState( ent, qtrue );
		}
		return;
	}

	// if all the way up, just delay before coming down
	if ( ent->moverState == MOVER_POS2 ) {
		if ( ent->flags & FL_TOGGLE ) {
			ent->nextthink = level.time + 50;
		} else if ( ent->wait != -1000 ) {
			ent->nextthink = level.time + ent->wait;
		}
		return;
	}

	if ( ent->moverState == MOVER_POS2ROTATE ) {
		if ( ent->flags & FL_TOGGLE ) {
			ent->nextthink = level.time + 50;
		} else if ( ent->wait != -1000 ) {
			ent->nextthink = level.time + ent->wait;
		}
		return;
	}

	// only partway down before reversing
	if ( ent->moverState == MOVER_2TO1 ) {
		total = ent->s.pos.trDuration;
		partial = level.time - ent->s.pos.trTime;
		if ( partial > total ) {
			partial = total;
		}

		MatchTeam( ent, MOVER_1TO2, level.time - ( total - partial ) );

		if ( ent->sound1to2 ) {
			G_AddEvent( ent, EV_GENERAL_SOUND, ent->sound1to2 );
		}
		return;
	}

	// only partway up before reversing
	if ( ent->moverState == MOVER_1TO2 ) {
		total = ent->s.pos.trDuration;
		partial = level.time - ent->s.pos.trTime;
		if ( partial > total ) {
			partial = total;
		}

		MatchTeam( ent, MOVER_2TO1, level.time - ( total - partial ) );

		if ( ent->sound2to1 ) {
			G_AddEvent( ent, EV_GENERAL_SOUND, ent->sound2to1 );
		}
		return;
	}

	if ( ent->moverState == MOVER_2TO1ROTATE ) {
		Blocked_DoorRotate( ent, NULL );
		if ( ent->sound1to2 ) {
			G_AddEvent( ent, EV_GENERAL_SOUND, ent->sound1to2 );
		}
		return;
	}

	if ( ent->moverState == MOVER_1TO2ROTATE ) {
		Blocked_DoorRotate( ent, NULL );
		if ( ent->sound2to1 ) {
			G_AddEvent( ent, EV_GENERAL_SOUND, ent->sound2to1 );
		}
		return;
	}
}



/*
================
InitMover

"pos1", "pos2", and "speed" should be set before calling,
so the movement delta can be calculated
================
*/
void InitMover( gentity_t *ent ) {
	vec3_t		move;
	float		distance;
	float		light;
	vec3_t		color;
	qboolean	lightSet, colorSet;
	char		*sound;

	// if the "model2" key is set, use a separate model
	// for drawing, but clip against the brushes
	if ( ent->model2 ) {
		ent->s.modelindex2 = G_ModelIndex( ent->model2 );
	}

	// if the "loopsound" key is set, use a constant looping sound when moving
	if ( G_SpawnString( "noise", "100", &sound ) ) {
		ent->s.loopSound = G_SoundIndex( sound );
	}

	// if the "color" or "light" keys are set, setup constantLight
	lightSet = G_SpawnFloat( "light", "100", &light );
	colorSet = G_SpawnVector( "color", "1 1 1", color );
	if ( lightSet || colorSet ) {
		int		r, g, b, i;

		r = color[0] * 255;
		if ( r > 255 ) {
			r = 255;
		}
		g = color[1] * 255;
		if ( g > 255 ) {
			g = 255;
		}
		b = color[2] * 255;
		if ( b > 255 ) {
			b = 255;
		}
		i = light / 4;
		if ( i > 255 ) {
			i = 255;
		}
		ent->s.constantLight = r | ( g << 8 ) | ( b << 16 ) | ( i << 24 );
	}


	ent->use = Use_BinaryMover;
	ent->reached = Reached_BinaryMover;

	ent->moverState = MOVER_POS1;
	ent->r.svFlags = SVF_USE_CURRENT_ORIGIN;
	ent->s.eType = ET_MOVER;
	VectorCopy (ent->pos1, ent->r.currentOrigin);
	trap_LinkEntity (ent);

	ent->s.pos.trType = TR_STATIONARY;
	VectorCopy( ent->pos1, ent->s.pos.trBase );

	// calculate time to reach second position from speed
	VectorSubtract( ent->pos2, ent->pos1, move );
	distance = VectorLength( move );
	if ( ! ent->speed ) {
		ent->speed = 100;
	}
	VectorScale( move, ent->speed, ent->s.pos.trDelta );
	ent->s.pos.trDuration = distance * 1000 / ent->speed;
	if ( ent->s.pos.trDuration <= 0 ) {
		ent->s.pos.trDuration = 1;
	}
	ent->gDuration = ent->s.pos.trDuration;
	if ( ent->closespeed > 0 ) {
		ent->gDurationBack = (int)( distance * 1000.0f / ent->closespeed );
		if ( ent->gDurationBack <= 0 ) {
			ent->gDurationBack = 1;
		}
	} else {
		ent->gDurationBack = ent->gDuration;
	}
}


/*
===============================================================================

DOOR

A use can be triggered either by a touch function, by being shot, or by being
targeted by another entity.

===============================================================================
*/

/*
================
Blocked_Door
================
*/
void Blocked_Door( gentity_t *ent, gentity_t *other ) {
	// remove anything other than a client or AI character
	if ( !other->client && other->s.eType != ET_AI_CHARACTER ) {
		// except CTF flags!!!!
		if( other->s.eType == ET_ITEM && other->item->giType == IT_TEAM ) {
			Team_DroppedFlagThink( other );
			return;
		}
		G_TempEntity( other->s.origin, EV_ITEM_POP );
		G_FreeEntity( other );
		return;
	}

	if ( ent->damage ) {
		G_Damage( other, ent, ent, NULL, NULL, ent->damage, 0, MOD_CRUSH );
	}
	if ( ent->spawnflags & 4 ) {
		return;		// crushers don't reverse
	}

	// reverse direction
	Use_BinaryMover( ent, ent, other );
}

/*
================
Touch_DoorTriggerSpectator
================
*/
static void Touch_DoorTriggerSpectator( gentity_t *ent, gentity_t *other, trace_t *trace ) {
	int axis;
	float doorMin, doorMax;
	vec3_t origin;

	axis = ent->count;
	// the constants below relate to constants in Think_SpawnNewDoorTrigger()
	doorMin = ent->r.absmin[axis] + 100;
	doorMax = ent->r.absmax[axis] - 100;

	VectorCopy(other->client->ps.origin, origin);

	if (origin[axis] < doorMin || origin[axis] > doorMax) return;

	if (fabs(origin[axis] - doorMax) < fabs(origin[axis] - doorMin)) {
		origin[axis] = doorMin - 10;
	} else {
		origin[axis] = doorMax + 10;
	}

	TeleportPlayer(other, origin, tv(10000000.0, 0, 0));
}

/*
================
Touch_DoorTrigger
================
*/
void Touch_DoorTrigger( gentity_t *ent, gentity_t *other, trace_t *trace ) {
	if ( ent->parent && !Q_stricmp( ent->parent->classname, "func_door_rotating" ) ) {
		if ( !other->client || other->client->sess.sessionTeam == TEAM_SPECTATOR ) {
			return;
		}
		// Human players open hinged RTCW doors explicitly via +activate or +kick (cl_tour auto-sends activate when blocked)
		if ( ( other->r.svFlags & SVF_BOT ) && ent->parent->moverState == MOVER_POS1ROTATE ) {
			G_TryDoor( ent->parent, ent, other );
		} else if ( ent->parent->moverState == MOVER_POS2ROTATE &&
					!( ent->parent->flags & FL_TOGGLE ) &&
					ent->parent->wait != -1000 ) {
			ent->parent->nextthink = level.time + ent->parent->wait;
		}
		return;
	}

	if ( other->client && other->client->sess.sessionTeam == TEAM_SPECTATOR ) {
		// if the door is not open and not opening
		if ( ent->parent->moverState != MOVER_1TO2 &&
			ent->parent->moverState != MOVER_POS2) {
			Touch_DoorTriggerSpectator( ent, other, trace );
		}
	}
	else if ( ent->parent->moverState != MOVER_1TO2 ) {
		Use_BinaryMover( ent->parent, ent, other );
	}
}


/*
======================
Think_SpawnNewDoorTrigger

All of the parts of a door have been spawned, so create
a trigger that encloses all of them
======================
*/
void Think_SpawnNewDoorTrigger( gentity_t *ent ) {
	gentity_t		*other;
	vec3_t		mins, maxs;
	int			i, best;

	if (!ent) {
		return;
	}

	// set all of the members as shootable
	for ( other = ent ; other ; other = other->teamchain ) {
		other->takedamage = qtrue;
	}

	// find the bounds of everything on the team
	VectorCopy (ent->r.absmin, mins);
	VectorCopy (ent->r.absmax, maxs);

	for (other = ent->teamchain ; other ; other=other->teamchain) {
		AddPointToBounds (other->r.absmin, mins, maxs);
		AddPointToBounds (other->r.absmax, mins, maxs);
	}

	// find the thinnest axis, which will be the one we expand
	best = 0;
	for ( i = 1 ; i < 3 ; i++ ) {
		if ( maxs[i] - mins[i] < maxs[best] - mins[best] ) {
			best = i;
		}
	}
	maxs[best] += 120;
	mins[best] -= 120;

	// create a trigger with this size
	other = G_Spawn ();
	other->classname = "door_trigger";
	VectorCopy (mins, other->r.mins);
	VectorCopy (maxs, other->r.maxs);
	other->parent = ent;
	other->r.contents = CONTENTS_TRIGGER;
	other->touch = Touch_DoorTrigger;
	// remember the thinnest axis
	other->count = best;
	trap_LinkEntity (other);

	MatchTeam( ent, ent->moverState, level.time );
}

void Think_MatchTeam( gentity_t *ent ) {
	MatchTeam( ent, ent->moverState, level.time );
}

/*
===============================================================================

RTCW ROTATING & KEYED DOORS (func_door_rotating)

===============================================================================
*/

int G_SoundIndexIfExists( const char *path ) {
	char resolved[MAX_QPATH];

	if ( !path || !path[0] ) {
		return 0;
	}
	if ( !strstr( path, ".wav" ) && path[0] != '*' ) {
		if ( G_ResolveSoundScript( path, resolved, sizeof( resolved ) ) ) {
			path = resolved;
		}
	}
	if ( trap_FS_FOpenFile( path, NULL, FS_READ ) <= 0 ) {
		return 0;
	}
	return G_SoundIndex( (char *)path );
}

assetGame_t G_DetectActiveVfsGame( void ) {
	static char cachedMap[MAX_QPATH] = { 0 };
	static assetGame_t cachedGame = ASSET_GAME_UNKNOWN;
	char mapName[MAX_QPATH];
	char bspQuery[MAX_QPATH];
	char originPath[MAX_OSPATH];
	assetGame_t detected = ASSET_GAME_UNKNOWN;

	trap_Cvar_VariableStringBuffer( "mapname", mapName, sizeof( mapName ) );
	if ( mapName[0] && cachedGame != ASSET_GAME_UNKNOWN && !Q_stricmp( cachedMap, mapName ) ) {
		return cachedGame;
	}

	if ( mapName[0] ) {
		Com_sprintf( bspQuery, sizeof( bspQuery ), "maps/%s.bsp", mapName );
		if ( trap_FS_GetOriginPath( bspQuery, originPath, sizeof( originPath ) ) ) {
			detected = COM_DetectAssetGameFromPath( originPath );
		}
	}
	if ( detected == ASSET_GAME_UNKNOWN &&
		 trap_FS_GetOriginPath( "default.cfg", originPath, sizeof( originPath ) ) ) {
		detected = COM_DetectAssetGameFromPath( originPath );
	}
	if ( detected == ASSET_GAME_UNKNOWN ) {
		detected = ( trap_FS_FOpenFile( "models/weapons2/mp40/mp40.mdc", NULL, FS_READ ) > 0 )
			? ASSET_GAME_RTCW
			: ASSET_GAME_Q3;
	}

	if ( mapName[0] ) {
		Q_strncpyz( cachedMap, mapName, sizeof( cachedMap ) );
		cachedGame = detected;
	}
	return detected;
}

qboolean G_IsRtcwArchive( void ) {
	return ( G_DetectActiveVfsGame() == ASSET_GAME_RTCW ) ? qtrue : qfalse;
}

static int G_DoorSoundIndex( int doortype, const char *suffix ) {
	int mappedType = ( doortype == 1 ) ? 5 : doortype; // movers.sounds maps door1_* -> door5_*.wav
	int idx = G_SoundIndexIfExists( va( "sound/movers/doors/door%i_%s.wav", mappedType, suffix ) );
	if ( !idx && !Q_stricmp( suffix, "locked" ) ) {
		idx = G_SoundIndexIfExists( "sound/movers/doors/default_door_locked.wav" );
	}
	return idx;
}

static void DoorSetSounds( gentity_t *ent, int doortype, qboolean isRotating ) {
	ent->sound1to2 = G_DoorSoundIndex( doortype, "open" );
	ent->soundPos2 = G_DoorSoundIndex( doortype, "endo" );
	ent->sound2to1 = G_DoorSoundIndex( doortype, "close" );
	ent->soundPos1 = G_DoorSoundIndex( doortype, "endc" );
	ent->sound2to3 = G_DoorSoundIndex( doortype, "loopo" );
	if ( !ent->sound2to3 ) {
		ent->sound2to3 = G_DoorSoundIndex( doortype, "loop" );
	}
	ent->sound3to2 = G_DoorSoundIndex( doortype, "loopc" );
	if ( !ent->sound3to2 ) {
		ent->sound3to2 = G_DoorSoundIndex( doortype, "loop" );
	}
	ent->soundPos3 = G_DoorSoundIndex( doortype, "locked" );

	if ( isRotating ) {
		ent->soundKicked = G_DoorSoundIndex( doortype, "kicked" );
		ent->soundKickedEnd = G_DoorSoundIndex( doortype, "kickedend" );
	}
}

static void Door_reverse_sounds( gentity_t *ent ) {
	int stemp;

	stemp = ent->sound1to2;
	ent->sound1to2 = ent->sound2to1;
	ent->sound2to1 = stemp;

	stemp = ent->soundPos1;
	ent->soundPos1 = ent->soundPos2;
	ent->soundPos2 = stemp;

	stemp = ent->sound2to3;
	ent->sound2to3 = ent->sound3to2;
	ent->sound3to2 = stemp;
}

void Blocked_DoorRotate( gentity_t *ent, gentity_t *other ) {
	gentity_t *slave;
	int time;

	if ( other ) {
		if ( !other->client && other->s.eType != ET_AI_CHARACTER ) {
			if ( other->s.eType == ET_ITEM && other->item && other->item->giType == IT_TEAM ) {
				Team_DroppedFlagThink( other );
				return;
			}
			G_TempEntity( other->s.origin, EV_ITEM_POP );
			G_FreeEntity( other );
			return;
		}
		if ( ent->damage ) {
			G_Damage( other, ent, ent, NULL, NULL, ent->damage, 0, MOD_CRUSH );
		}
	}

	// If the opener walks up right behind an outward-swinging door, let it keep opening rather than slamming back
	if ( ent->moverState == MOVER_1TO2ROTATE && other && other == ent->activator ) {
		return;
	}

	for ( slave = ent ; slave ; slave = slave->teamchain ) {
		time = level.time - ( slave->s.apos.trDuration - ( level.time - slave->s.apos.trTime ) );
		if ( slave->moverState == MOVER_1TO2ROTATE ) {
			SetMoverState( slave, MOVER_2TO1ROTATE, time );
		} else {
			SetMoverState( slave, MOVER_1TO2ROTATE, time );
		}
		trap_LinkEntity( slave );
	}
}

static qboolean G_FindNonAIBrushTargeter( gentity_t *ent ) {
	gentity_t *targeter = NULL;

	if ( !ent->targetname ) {
		return qfalse;
	}

	while ( ( targeter = G_Find( targeter, FOFS( target ), ent->targetname ) ) != NULL ) {
		if ( Q_stricmp( targeter->classname, "trigger_aidoor" ) &&
			 Q_stricmp( targeter->classname, "func_invisible_user" ) &&
			 Q_stricmp( targeter->classname, "target_lock" ) ) {
			return qtrue;
		}
	}

	return qfalse;
}

static void Think_SpawnRotatingDoorTrigger( gentity_t *ent ) {
	gentity_t *other;
	vec3_t mins, maxs;
	int i, best;

	if ( !ent ) {
		return;
	}

	VectorCopy( ent->r.absmin, mins );
	VectorCopy( ent->r.absmax, maxs );

	for ( other = ent->teamchain ; other ; other = other->teamchain ) {
		AddPointToBounds( other->r.absmin, mins, maxs );
		AddPointToBounds( other->r.absmax, mins, maxs );
	}

	// Expand horizontally across the thinnest horizontal axis so approaching players swing it open smoothly
	best = ( ( maxs[1] - mins[1] ) < ( maxs[0] - mins[0] ) ) ? 1 : 0;
	for ( i = 0 ; i < 2 ; i++ ) {
		if ( i == best ) {
			maxs[i] += 84.0f;
			mins[i] -= 84.0f;
		} else {
			maxs[i] += 14.0f;
			mins[i] -= 14.0f;
		}
	}

	other = G_Spawn();
	other->classname = "door_trigger";
	VectorCopy( mins, other->r.mins );
	VectorCopy( maxs, other->r.maxs );
	other->parent = ent;
	other->r.contents = CONTENTS_TRIGGER;
	other->touch = Touch_DoorTrigger;
	other->count = best;
	trap_LinkEntity( other );

	MatchTeam( ent, ent->moverState, level.time );
}

static void FinishSpawningKeyedMover( gentity_t *ent ) {
	gentity_t *slave;

	if ( ent->key == KEY_UNLOCKED_ENT ) {
		if ( ent->targetname && G_FindNonAIBrushTargeter( ent ) ) {
			ent->key = KEY_LOCKED_TARGET;
		} else {
			ent->key = KEY_NONE;
		}
	}

	if ( !( ent->flags & FL_TEAMMEMBER ) ) {
		for ( slave = ent ; slave ; slave = slave->teamchain ) {
			if ( slave != ent ) {
				slave->key = ent->key;
			}
		}

		// Standard unlocked hinged room doors also get an approach trigger so players and tours walk cleanly through
		if ( !Q_stricmp( ent->classname, "func_door_rotating" ) &&
			 ent->key == KEY_NONE &&
			 !ent->takedamage &&
			 !( ent->spawnflags & ( 4 | 8 | 64 ) ) ) {
			Think_SpawnRotatingDoorTrigger( ent );
		} else {
			Think_MatchTeam( ent );
		}
	}
}

void G_TryDoor( gentity_t *ent, gentity_t *other, gentity_t *activator ) {
	qboolean locked = qfalse;

	if ( !ent ) {
		return;
	}

	if ( ent->s.apos.trType == TR_STATIONARY && ent->s.pos.trType == TR_STATIONARY ) {
		if ( ( ent->moverState == MOVER_POS2ROTATE || ent->moverState == MOVER_POS2 ) && !( ent->flags & FL_TOGGLE ) ) {
			// Manual close when already open; non-toggle button re-triggers refresh wait timer
			if ( other == activator ) {
				if ( ent->teammaster && ent->team && ent != ent->teammaster ) {
					if ( ent->teammaster->moverState == MOVER_POS2ROTATE ) {
						ReturnToPos1Rotate( ent->teammaster );
					} else {
						ReturnToPos1( ent->teammaster );
					}
				} else {
					if ( ent->moverState == MOVER_POS2ROTATE ) {
						ReturnToPos1Rotate( ent );
					} else {
						ReturnToPos1( ent );
					}
				}
			} else {
				Use_BinaryMover( ent, other, activator );
			}
			return;
		}

		if ( !ent->active ) {
			if ( ent->key >= KEY_LOCKED_ENT ) {
				locked = qtrue;
			} else if ( ent->key == KEY_LOCKED_TARGET ) {
				if ( !other || !other->target || !ent->targetname || Q_stricmp( other->target, ent->targetname ) != 0 ) {
					locked = qtrue;
				}
			}

			if ( locked ) {
				if ( ent->soundPos3 ) {
					G_AddEvent( ent, EV_GENERAL_SOUND, ent->soundPos3 );
				}
				return;
			}

			if ( ent->teammaster && ent->team && ent != ent->teammaster ) {
				ent->teammaster->active = qtrue;
				Use_BinaryMover( ent->teammaster, activator, activator );
				G_UseTargets( ent->teammaster, activator );
			} else {
				ent->active = qtrue;
				Use_BinaryMover( ent, activator, activator );
				G_UseTargets( ent, activator );
			}
		}
	}
}

static void InitMoverRotate( gentity_t *ent ) {
	float light;
	vec3_t color;
	qboolean lightSet, colorSet;

	if ( ent->model2 ) {
		ent->s.modelindex2 = G_ModelIndex( ent->model2 );
	}

	lightSet = G_SpawnFloat( "light", "100", &light );
	colorSet = G_SpawnVector( "color", "1 1 1", color );
	if ( lightSet || colorSet ) {
		int r = (int)( color[0] * 255 );
		int g = (int)( color[1] * 255 );
		int b = (int)( color[2] * 255 );
		int i = (int)( light / 4 );
		if ( r > 255 ) r = 255;
		if ( g > 255 ) g = 255;
		if ( b > 255 ) b = 255;
		if ( i > 255 ) i = 255;
		ent->s.constantLight = r | ( g << 8 ) | ( b << 16 ) | ( i << 24 );
	}

	ent->use = Use_BinaryMover;
	if ( !( ent->spawnflags & 64 ) ) { // STAYOPEN
		ent->reached = Reached_BinaryMover;
	}

	ent->moverState = MOVER_POS1ROTATE;
	ent->r.svFlags = SVF_USE_CURRENT_ORIGIN;
	ent->s.eType = ET_MOVER;
	VectorCopy( ent->s.origin, ent->pos1 );
	VectorCopy( ent->s.origin, ent->pos2 );
	VectorCopy( ent->s.origin, ent->s.pos.trBase );
	VectorCopy( ent->pos1, ent->r.currentOrigin );
	ent->s.pos.trType = TR_STATIONARY;
	ent->s.apos.trType = TR_STATIONARY;
	VectorClear( ent->s.apos.trBase );
	VectorClear( ent->r.currentAngles );
	trap_LinkEntity( ent );

	if ( !ent->speed ) {
		ent->speed = 1000;
	}
	ent->s.apos.trDuration = (int)ent->speed;
	if ( ent->s.apos.trDuration <= 0 ) {
		ent->s.apos.trDuration = 1;
	}
	ent->gDuration = ent->s.apos.trDuration;
	ent->gDurationBack = ent->closespeed > 0 ? (int)ent->closespeed : ent->gDuration;
}

void SP_func_door_rotating( gentity_t *ent ) {
	int key, doortype;
	float doorTime;

	G_SpawnInt( "type", "0", &doortype );
	if ( doortype ) {
		DoorSetSounds( ent, doortype, qtrue );
		if ( doortype == 5 ) {
			ent->flags |= FL_DOORNOISE;
		}
	}

	if ( !ent->speed ) {
		if ( G_SpawnFloat( "time", "0", &doorTime ) && doorTime > 0 ) {
			ent->speed = doorTime;
		} else {
			ent->speed = 1000;
		}
	}

	if ( !ent->angle ) {
		ent->angle = 90.0f;
	}

	// REVERSE
	if ( ent->spawnflags & 16 ) {
		ent->angle *= -1.0f;
	}

	// TOGGLE
	if ( ent->spawnflags & 2 ) {
		ent->flags |= FL_TOGGLE;
	}

	if ( G_SpawnInt( "key", "", &key ) ) {
		if ( key == -1 ) {
			ent->key = KEY_LOCKED_ENT;
		} else if ( key > KEY_NUM_KEYS || key < KEY_NONE ) {
			ent->key = KEY_UNLOCKED_ENT;
		} else {
			ent->key = key;
		}
	} else {
		ent->key = KEY_UNLOCKED_ENT;
	}

	VectorClear( ent->rotate );
	if ( ent->spawnflags & 4 ) {
		ent->rotate[2] = 1.0f; // X_AXIS (roll)
	} else if ( ent->spawnflags & 8 ) {
		ent->rotate[0] = 1.0f; // Y_AXIS (pitch)
	} else {
		ent->rotate[1] = 1.0f; // Z_AXIS (yaw)
	}

	if ( !ent->wait ) {
		ent->wait = 2.0f;
	}
	ent->wait *= 1000.0f;

	trap_SetBrushModel( ent, ent->model );
	InitMoverRotate( ent );

	if ( !( ent->flags & FL_TEAMMEMBER ) ) {
		int health;
		G_SpawnInt( "health", "0", &health );
		if ( health ) {
			ent->takedamage = qtrue;
		}
	}

	ent->nextthink = level.time + FRAMETIME;
	ent->think = FinishSpawningKeyedMover;

	VectorCopy( ent->s.origin, ent->s.pos.trBase );
	VectorCopy( ent->s.pos.trBase, ent->r.currentOrigin );
	VectorCopy( ent->s.apos.trBase, ent->r.currentAngles );
	ent->blocked = Blocked_DoorRotate;

	trap_LinkEntity( ent );
}


/*QUAKED func_door (0 .5 .8) ? START_OPEN x CRUSHER
TOGGLE		wait in both the start and end states for a trigger event.
START_OPEN	the door to moves to its destination when spawned, and operate in reverse.  It is used to temporarily or permanently close off an area when triggered (not useful for touch or takedamage doors).
NOMONSTER	monsters will not trigger this door

"model2"	.md3 model to also draw
"angle"		determines the opening direction
"targetname" if set, no touch field will be spawned and a remote button or trigger field activates the door.
"speed"		movement speed (100 default)
"wait"		wait before returning (3 default, -1 = never return)
"lip"		lip remaining at end of move (8 default)
"dmg"		damage to inflict when blocked (2 default)
"color"		constantLight color
"light"		constantLight radius
"health"	if set, the door must be shot open
*/
void SP_func_door (gentity_t *ent) {
	vec3_t	abs_movedir;
	float	distance;
	vec3_t	size;
	float	lip;
	int		key, doortype;
	qboolean hasKey;

	G_SpawnInt( "type", "0", &doortype );
	if ( doortype ) {
		DoorSetSounds( ent, doortype, qfalse );
	} else {
		ent->sound1to2 = ent->sound2to1 = G_SoundIndexIfExists( "sound/movers/doors/dr1_strt.wav" );
		ent->soundPos1 = ent->soundPos2 = G_SoundIndexIfExists( "sound/movers/doors/dr1_end.wav" );
	}

	ent->blocked = Blocked_Door;

	// default speed of 400
	if (!ent->speed)
		ent->speed = 400;

	// default wait of 2 seconds
	if (!ent->wait)
		ent->wait = 2;
	ent->wait *= 1000;

	hasKey = G_SpawnInt( "key", "", &key );
	if ( hasKey ) {
		if ( key == -1 ) {
			ent->key = KEY_LOCKED_ENT;
		} else if ( key > KEY_NUM_KEYS || key < KEY_NONE ) {
			ent->key = KEY_UNLOCKED_ENT;
		} else {
			ent->key = key;
		}
	} else if ( doortype || ( ent->spawnflags & 2 ) ) {
		ent->key = KEY_UNLOCKED_ENT;
	} else {
		ent->key = KEY_NONE;
	}

	// default lip of 8 units
	G_SpawnFloat( "lip", "8", &lip );

	// default damage of 2 points
	G_SpawnInt( "dmg", "2", &ent->damage );

	// first position at start
	VectorCopy( ent->s.origin, ent->pos1 );

	// calculate second position
	trap_SetBrushModel( ent, ent->model );
	G_SetMovedir (ent->s.angles, ent->movedir);
	abs_movedir[0] = fabs(ent->movedir[0]);
	abs_movedir[1] = fabs(ent->movedir[1]);
	abs_movedir[2] = fabs(ent->movedir[2]);
	VectorSubtract( ent->r.maxs, ent->r.mins, size );
	distance = DotProduct( abs_movedir, size ) - lip;
	VectorMA( ent->pos1, distance, ent->movedir, ent->pos2 );

	// if "start_open", reverse position 1 and 2
	if ( ent->spawnflags & 1 ) {
		vec3_t	temp;

		VectorCopy( ent->pos2, temp );
		VectorCopy( ent->s.origin, ent->pos2 );
		VectorCopy( temp, ent->pos1 );

		if ( ent->closespeed > 0 ) {
			float tempSpeed = ent->speed;
			ent->speed = ent->closespeed;
			ent->closespeed = tempSpeed;
		}
		if ( doortype ) {
			Door_reverse_sounds( ent );
		}
	}

	// TOGGLE
	if ( ent->spawnflags & 2 ) {
		ent->flags |= FL_TOGGLE;
	}

	InitMover( ent );

	ent->nextthink = level.time + FRAMETIME;

	if ( ! (ent->flags & FL_TEAMMEMBER ) ) {
		int health;

		G_SpawnInt( "health", "0", &health );
		if ( health ) {
			ent->takedamage = qtrue;
		}
		if ( doortype || hasKey || ( ent->spawnflags & 2 ) ) {
			ent->think = FinishSpawningKeyedMover;
		} else if ( ent->targetname || health ) {
			// non touch/shoot doors
			ent->think = Think_MatchTeam;
		} else {
			ent->think = Think_SpawnNewDoorTrigger;
		}
	}
}

static void ReturnToPos2( gentity_t *ent ) {
	MatchTeam( ent, MOVER_3TO2, level.time );
	ent->s.loopSound = ent->soundLoop;
	if ( ent->sound3to2 ) {
		G_AddEvent( ent, EV_GENERAL_SOUND, ent->sound3to2 );
	}
}

static void GotoPos3( gentity_t *ent ) {
	MatchTeam( ent, MOVER_2TO3, level.time );
	ent->s.loopSound = ent->soundLoop;
	if ( ent->sound2to3 ) {
		G_AddEvent( ent, EV_GENERAL_SOUND, ent->sound2to3 );
	}
}

static void Reached_TrinaryMover( gentity_t *ent ) {
	ent->s.loopSound = ent->soundLoop;

	if ( ent->moverState == MOVER_1TO2 ) {
		SetMoverState( ent, MOVER_POS2, level.time );
		ent->think = GotoPos3;
		ent->nextthink = level.time + 1000;
		if ( ent->soundPos2 ) {
			G_AddEvent( ent, EV_GENERAL_SOUND, ent->soundPos2 );
		}
	} else if ( ent->moverState == MOVER_2TO1 ) {
		SetMoverState( ent, MOVER_POS1, level.time );
		if ( ent->soundPos1 ) {
			G_AddEvent( ent, EV_GENERAL_SOUND, ent->soundPos1 );
		}
		if ( ent->teammaster == ent || !ent->teammaster ) {
			trap_AdjustAreaPortalState( ent, qfalse );
		}
	} else if ( ent->moverState == MOVER_2TO3 ) {
		SetMoverState( ent, MOVER_POS3, level.time );
		if ( ent->soundPos3 ) {
			G_AddEvent( ent, EV_GENERAL_SOUND, ent->soundPos3 );
		}
		if ( ent->wait != -1000 ) {
			ent->think = ReturnToPos2;
			ent->nextthink = level.time + ent->wait;
		}
		if ( !ent->activator ) {
			ent->activator = ent;
		}
		G_UseTargets( ent, ent->activator );
	} else if ( ent->moverState == MOVER_3TO2 ) {
		SetMoverState( ent, MOVER_POS2, level.time );
		ent->think = ReturnToPos1;
		ent->nextthink = level.time + 1000;
		if ( ent->soundPos3 ) {
			G_AddEvent( ent, EV_GENERAL_SOUND, ent->soundPos3 );
		}
	}
}

static void Use_TrinaryMover( gentity_t *ent, gentity_t *other, gentity_t *activator ) {
	if ( ent->flags & FL_TEAMMEMBER ) {
		Use_TrinaryMover( ent->teammaster, other, activator );
		return;
	}
	ent->activator = activator;
	if ( ent->moverState == MOVER_POS1 ) {
		MatchTeam( ent, MOVER_1TO2, level.time + 50 );
		if ( ent->sound1to2 ) {
			G_AddEvent( ent, EV_GENERAL_SOUND, ent->sound1to2 );
		}
		ent->s.loopSound = ent->soundLoop;
		if ( ent->teammaster == ent || !ent->teammaster ) {
			trap_AdjustAreaPortalState( ent, qtrue );
		}
	} else if ( ent->moverState == MOVER_POS2 ) {
		MatchTeam( ent, MOVER_2TO3, level.time + 50 );
		if ( ent->sound2to3 ) {
			G_AddEvent( ent, EV_GENERAL_SOUND, ent->sound2to3 );
		}
	} else if ( ent->moverState == MOVER_POS3 && ent->wait != -1000 ) {
		ent->nextthink = level.time + ent->wait;
	}
}

void SP_func_secret( gentity_t *ent ) {
	vec3_t abs_movedir, angles2, size;
	float distance, lip;
	int key;

	ent->sound1to2 = ent->sound2to1 = ent->sound2to3 = G_SoundIndexIfExists( "sound/movers/doors/dr1_strt.wav" );
	ent->soundPos1 = ent->soundPos3 = G_SoundIndexIfExists( "sound/movers/doors/dr1_end.wav" );
	ent->blocked = Blocked_Door;

	if ( !ent->speed ) {
		ent->speed = 100;
	}
	if ( !ent->wait ) {
		ent->wait = 2;
	}
	ent->wait *= 1000;

	if ( G_SpawnInt( "key", "", &key ) ) {
		ent->key = ( key == -1 ) ? KEY_LOCKED_ENT : key;
	} else {
		ent->key = KEY_UNLOCKED_ENT;
	}

	G_SpawnFloat( "lip", "8", &lip );
	G_SpawnInt( "dmg", "2", &ent->damage );

	VectorCopy( ent->s.origin, ent->pos1 );
	VectorCopy( ent->s.angles, angles2 );
	angles2[1] += ( ent->spawnflags & 1 ) ? -90.0f : 90.0f;

	trap_SetBrushModel( ent, ent->model );
	G_SetMovedir( ent->s.angles, ent->movedir );
	abs_movedir[0] = fabs( ent->movedir[0] );
	abs_movedir[1] = fabs( ent->movedir[1] );
	abs_movedir[2] = fabs( ent->movedir[2] );
	VectorSubtract( ent->r.maxs, ent->r.mins, size );
	distance = DotProduct( abs_movedir, size ) - lip;
	VectorMA( ent->pos1, distance, ent->movedir, ent->pos2 );

	G_SetMovedir( angles2, ent->movedir );
	abs_movedir[0] = fabs( ent->movedir[0] );
	abs_movedir[1] = fabs( ent->movedir[1] );
	abs_movedir[2] = fabs( ent->movedir[2] );
	distance = DotProduct( abs_movedir, size ) - lip;
	VectorMA( ent->pos2, distance, ent->movedir, ent->pos3 );

	InitMover( ent );
	ent->use = Use_TrinaryMover;
	ent->reached = Reached_TrinaryMover;

	ent->nextthink = level.time + FRAMETIME;
	ent->think = FinishSpawningKeyedMover;
}

static void Use_InvisibleUser( gentity_t *ent, gentity_t *other, gentity_t *activator ) {
	if ( ent->wait > level.time ) {
		return;
	}
	ent->wait = level.time + ent->delay;

	if ( !other || !other->client ) {
		// Script or relay toggle of STARTOFF flag
		ent->spawnflags ^= 1;
		if ( ( ent->spawnflags & 2 ) && !( ent->spawnflags & 1 ) ) {
			if ( ent->aiName && ent->target ) {
				G_PlayerScript_Event( "trigger", ent->target );
			}
			G_UseTargets( ent, activator ? activator : other );
		}
		return;
	}

	if ( ent->spawnflags & 1 ) { // STARTOFF
		if ( ent->soundPos1 ) {
			G_AddEvent( ent, EV_GENERAL_SOUND, ent->soundPos1 );
		}
		return;
	}

	if ( ent->aiName && ent->target ) {
		G_PlayerScript_Event( "trigger", ent->target );
	}

	G_UseTargets( ent, other );
}

void SP_func_invisible_user( gentity_t *ent ) {
	char *sound;

	VectorCopy( ent->s.origin, ent->pos1 );
	trap_SetBrushModel( ent, ent->model );
	VectorCopy( ent->pos1, ent->r.currentOrigin );
	ent->s.pos.trType = TR_STATIONARY;
	VectorCopy( ent->pos1, ent->s.pos.trBase );
	ent->r.contents = CONTENTS_TRIGGER;
	ent->r.svFlags = SVF_NOCLIENT;
	ent->delay *= 1000.0f;
	ent->use = Use_InvisibleUser;
	trap_LinkEntity( ent );

	if ( !( ent->spawnflags & 4 ) ) {
		if ( G_SpawnString( "offnoise", "0", &sound ) ) {
			ent->soundPos1 = G_SoundIndexIfExists( sound );
		} else {
			ent->soundPos1 = G_SoundIndexIfExists( "sound/movers/invis_user_off.wav" );
		}
	}
}

static int G_ParseExplosiveType( const char *type, int defaultType ) {
	if ( !type || !type[0] ) {
		return defaultType;
	}
	if ( !Q_stricmp( type, "wood" ) ) {
		return 0;
	}
	if ( !Q_stricmp( type, "glass" ) ) {
		return 1;
	}
	if ( !Q_stricmp( type, "metal" ) ) {
		return 2;
	}
	if ( !Q_stricmp( type, "gibs" ) ) {
		return 3;
	}
	if ( !Q_stricmp( type, "brick" ) ) {
		return 4;
	}
	if ( !Q_stricmp( type, "rock" ) || !Q_stricmp( type, "stone" ) ) {
		return 5;
	}
	if ( !Q_stricmp( type, "fabric" ) ) {
		return 6;
	}
	return defaultType;
}

static void Use_TargetEffect( gentity_t *self, gentity_t *other, gentity_t *activator ) {
	gentity_t *tent;

	tent = G_TempEntity( self->s.origin, EV_EFFECT );
	VectorCopy( self->s.origin, tent->s.origin );
	VectorCopy( self->s.origin, tent->s.origin2 );
	tent->s.eventParm = self->spawnflags & 0xFF;
	tent->s.time2 = self->health;
	tent->s.generic1 = ( self->key & RTCW_EXPLODE_TYPE_MASK ) |
		( ( self->spawnflags & 32 ) ? RTCW_EXPLODE_LOWGRAV : 0 ) |
		( ( self->spawnflags & 128 ) ? RTCW_EXPLODE_DAMAGE : 0 );

	if ( self->damage > 0 ) {
		G_RadiusDamage( self->s.origin, activator ? activator : self, self->damage, self->damage + 40, self, MOD_GRENADE_SPLASH );
	}

	G_UseTargets( self, activator ? activator : other );
}

void SP_target_effect( gentity_t *ent ) {
	int mass, dam;
	char *type;

	G_SetOrigin( ent, ent->s.origin );
	ent->use = Use_TargetEffect;

	G_SpawnInt( "mass", "15", &mass );
	ent->health = mass;
	G_SpawnInt( "dmg", "0", &dam );
	ent->damage = dam;

	if ( G_SpawnString( "type", "", &type ) && type[0] ) {
		ent->key = G_ParseExplosiveType( type, 0 );
	} else {
		ent->key = 5; // default to rock
	}
}

static void FuncExplosive_Clear( gentity_t *self ) {
	trap_UnlinkEntity( self );
	G_FreeEntity( self );
}

static void FuncExplosive_Explode( gentity_t *self, gentity_t *inflictor, gentity_t *attacker, int damage, int mod ) {
	vec3_t origin;
	vec3_t dir = { 0.0f, 0.0f, 1.0f };
	gentity_t *tent = NULL;
	int submodelIndex;

	self->takedamage = qfalse;
	self->touch = NULL;
	self->use = NULL;
	self->die = NULL;

	VectorAdd( self->r.absmin, self->r.absmax, origin );
	VectorScale( origin, 0.5f, origin );
	VectorCopy( origin, self->s.origin2 );

	G_UseTargets( self, attacker ? attacker : inflictor );
	if ( self->targetdeath && self->targetdeath[0] ) {
		gentity_t *dt = NULL;
		while ( ( dt = G_Find( dt, FOFS( targetname ), self->targetdeath ) ) != NULL ) {
			if ( dt != self && dt->use ) {
				dt->use( dt, self, attacker ? attacker : inflictor );
			}
		}
	}

	if ( self->item ) {
		Drop_Item( self, self->item, 0 );
	}

	if ( self->damage > 0 ) {
		G_RadiusDamage( origin, attacker ? attacker : self, self->damage, self->damage + 40, self, MOD_GRENADE_SPLASH );
	}

	if ( self->target ) {
		while ( ( tent = G_Find( tent, FOFS( targetname ), self->target ) ) != NULL ) {
			if ( !Q_stricmp( tent->classname, "info_notnull" ) ) {
				VectorSubtract( tent->s.pos.trBase, origin, dir );
				VectorNormalize( dir );
				break;
			}
		}
	}

	if ( !tent && !self->model2 && self->s.angles[1] ) {
		if ( self->s.angles[1] == -2 ) {
			dir[2] = -1.0f;
		} else if ( self->s.angles[1] != -1 ) {
			vec3_t xAxis = { 1.0f, 0.0f, 0.0f };
			vec3_t baseDir = { 0.0f, 0.0f, 1.0f };
			RotatePointAroundVector( dir, xAxis, baseDir, self->s.angles[1] );
		}
	}

	submodelIndex = self->s.modelindex;
	if ( self->model && self->model[0] == '*' ) {
		submodelIndex = atoi( self->model + 1 );
	}

	self->s.time2 = self->count;
	self->s.generic1 = ( self->key & RTCW_EXPLODE_TYPE_MASK ) |
		( self->duration ? RTCW_EXPLODE_LOWGRAV : 0 ) |
		( ( ( self->spawnflags & 4 ) && self->model && self->model[0] ) ? RTCW_EXPLODE_INHERITSHADER : 0 ) |
		( ( self->damage > 0 ) ? RTCW_EXPLODE_DAMAGE : 0 );
	self->s.otherEntityNum2 = self->noise_index;
	self->s.frame = submodelIndex;
	self->s.legsAnim = 0;

	self->r.contents = 0;
	self->clipmask = 0;
	self->r.bmodel = qfalse;
	self->s.solid = 0;
	if ( !self->model2 ) {
		self->s.eFlags |= EF_NODRAW;
	}

	G_AddEvent( self, EV_EXPLODE, DirToByte( dir ) );

	self->think = FuncExplosive_Clear;
	self->nextthink = level.time + EVENT_VALID_MSEC;
	trap_LinkEntity( self );
}

static void FuncExplosive_Use( gentity_t *self, gentity_t *other, gentity_t *activator ) {
	FuncExplosive_Explode( self, other, activator, self->damage, 0 );
}

static void FuncExplosive_Touch( gentity_t *self, gentity_t *other, trace_t *trace ) {
	if ( !other || !other->client ) {
		return;
	}
	FuncExplosive_Explode( self, self, other, self->damage, 0 );
}

static void FuncExplosive_Spawn( gentity_t *self, gentity_t *other, gentity_t *activator ) {
	trap_LinkEntity( self );
	self->use = FuncExplosive_Use;
}

void SP_func_explosive( gentity_t *ent ) {
	int health, mass, dam;
	char *s;
	char *type;
	char *damageStr;
	char *itemName;

	trap_SetBrushModel( ent, ent->model );
	if ( ent->model2 ) {
		ent->s.modelindex2 = G_ModelIndex( ent->model2 );
	}
	ent->s.eType = ET_MOVER;
	ent->isProp = qtrue;
	ent->s.pos.trType = TR_STATIONARY;
	VectorCopy( ent->s.origin, ent->s.pos.trBase );
	VectorCopy( ent->s.origin, ent->r.currentOrigin );

	if ( ent->spawnflags & 1 ) { // START_INVIS
		ent->use = FuncExplosive_Spawn;
		trap_UnlinkEntity( ent );
	} else {
		if ( ent->targetname ) {
			ent->use = FuncExplosive_Use;
		}
		trap_LinkEntity( ent );
	}

	if ( ent->spawnflags & 2 ) { // TOUCHABLE
		ent->touch = FuncExplosive_Touch;
	}

	if ( ent->spawnflags & 8 ) { // LOWGRAV
		ent->duration = 1;
	}

	G_SpawnInt( "health", "100", &health );
	ent->health = health;
	G_SpawnInt( "dmg", "0", &dam );
	ent->damage = dam;
	if ( G_SpawnString( "damage", "0", &damageStr ) ) {
		ent->damage = atoi( damageStr );
	}
	G_SpawnInt( "mass", "75", &mass );
	ent->count = mass;

	G_SpawnString( "type", "wood", &type );
	ent->key = G_ParseExplosiveType( type, 0 );

	if ( ent->health > 0 ) {
		ent->takedamage = qtrue;
		if ( !( ent->spawnflags & ( 32 | 64 ) ) ) {
			ent->s.legsAnim = 1;
		}
	}
	ent->die = FuncExplosive_Explode;

	if ( G_SpawnString( "item", "", &itemName ) && itemName[0] ) {
		gitem_t *it;
		for ( it = bg_itemlist + 1 ; it->classname ; it++ ) {
			if ( !Q_stricmp( it->classname, itemName ) ) {
				ent->item = it;
				RegisterItem( it );
				break;
			}
		}
	}

	if ( G_SpawnString( "noise", "NOSOUND", &s ) ) {
		if ( Q_stricmp( s, "nosound" ) != 0 ) {
			ent->noise_index = G_SoundIndexIfExists( s );
		}
	} else {
		switch ( ent->key ) {
		case 0: // wood
			ent->noise_index = G_SoundIndexIfExists( "sound/world/boardbreak.wav" );
			break;
		case 1: // glass
			ent->noise_index = G_SoundIndexIfExists( "sound/world/glassbreak.wav" );
			break;
		case 2: // metal
			ent->noise_index = G_SoundIndexIfExists( "sound/world/metalbreak.wav" );
			break;
		case 3: // gibs
			ent->noise_index = G_SoundIndexIfExists( "sound/player/gibsplt1.wav" );
			break;
		case 4: // brick
			ent->noise_index = G_SoundIndexIfExists( "sound/world/brickfall.wav" );
			break;
		case 5: // rock / stone
			ent->noise_index = G_SoundIndexIfExists( "sound/world/stonefall.wav" );
			break;
		default: // fabric (silent tear unless noise specified)
			ent->noise_index = 0;
			break;
		}
	}
}

/*
===============================================================================

PLAT

===============================================================================
*/

/*
==============
Touch_Plat

Don't allow decent if a living player is on it
===============
*/
void Touch_Plat( gentity_t *ent, gentity_t *other, trace_t *trace ) {
	if ( other->client ? other->client->ps.stats[STAT_HEALTH] <= 0 :
		other->s.eType != ET_AI_CHARACTER || other->health <= 0 ) {
		return;
	}

	// delay return-to-pos1 by one second
	if ( ent->moverState == MOVER_POS2 ) {
		ent->nextthink = level.time + 1000;
	}
}

/*
==============
Touch_PlatCenterTrigger

If the plat is at the bottom position, start it going up
===============
*/
void Touch_PlatCenterTrigger(gentity_t *ent, gentity_t *other, trace_t *trace ) {
	if ( !other->client && ( other->s.eType != ET_AI_CHARACTER || other->health <= 0 ) ) {
		return;
	}

	if ( ent->parent->moverState == MOVER_POS1 ) {
		Use_BinaryMover( ent->parent, ent, other );
	}
}


/*
================
SpawnPlatTrigger

Spawn a trigger in the middle of the plat's low position
Elevator cars require that the trigger extend through the entire low position,
not just sit on top of it.
================
*/
void SpawnPlatTrigger( gentity_t *ent ) {
	gentity_t	*trigger;
	vec3_t	tmin, tmax;

	// the middle trigger will be a thin trigger just
	// above the starting position
	trigger = G_Spawn();
	trigger->classname = "plat_trigger";
	trigger->touch = Touch_PlatCenterTrigger;
	trigger->r.contents = CONTENTS_TRIGGER;
	trigger->parent = ent;
	
	tmin[0] = ent->pos1[0] + ent->r.mins[0] + 33;
	tmin[1] = ent->pos1[1] + ent->r.mins[1] + 33;
	tmin[2] = ent->pos1[2] + ent->r.mins[2];

	tmax[0] = ent->pos1[0] + ent->r.maxs[0] - 33;
	tmax[1] = ent->pos1[1] + ent->r.maxs[1] - 33;
	tmax[2] = ent->pos1[2] + ent->r.maxs[2] + 8;

	if ( tmax[0] <= tmin[0] ) {
		tmin[0] = ent->pos1[0] + (ent->r.mins[0] + ent->r.maxs[0]) *0.5;
		tmax[0] = tmin[0] + 1;
	}
	if ( tmax[1] <= tmin[1] ) {
		tmin[1] = ent->pos1[1] + (ent->r.mins[1] + ent->r.maxs[1]) *0.5;
		tmax[1] = tmin[1] + 1;
	}
	
	VectorCopy (tmin, trigger->r.mins);
	VectorCopy (tmax, trigger->r.maxs);

	trap_LinkEntity (trigger);
}


/*QUAKED func_plat (0 .5 .8) ?
Plats are always drawn in the extended position so they will light correctly.

"lip"		default 8, protrusion above rest position
"height"	total height of movement, defaults to model height
"speed"		overrides default 200.
"dmg"		overrides default 2
"model2"	.md3 model to also draw
"color"		constantLight color
"light"		constantLight radius
*/
void SP_func_plat (gentity_t *ent) {
	float		lip, height;

	ent->sound1to2 = ent->sound2to1 = G_SoundIndex("sound/movers/plats/pt1_strt.wav");
	ent->soundPos1 = ent->soundPos2 = G_SoundIndex("sound/movers/plats/pt1_end.wav");

	VectorClear (ent->s.angles);

	G_SpawnFloat( "speed", "200", &ent->speed );
	G_SpawnInt( "dmg", "2", &ent->damage );
	G_SpawnFloat( "wait", "1", &ent->wait );
	G_SpawnFloat( "lip", "8", &lip );

	ent->wait = 1000;

	// create second position
	trap_SetBrushModel( ent, ent->model );

	if ( !G_SpawnFloat( "height", "0", &height ) ) {
		height = (ent->r.maxs[2] - ent->r.mins[2]) - lip;
	}

	// pos1 is the rest (bottom) position, pos2 is the top
	VectorCopy( ent->s.origin, ent->pos2 );
	VectorCopy( ent->pos2, ent->pos1 );
	ent->pos1[2] -= height;

	InitMover( ent );

	// touch function keeps the plat from returning while
	// a live player is standing on it
	ent->touch = Touch_Plat;

	ent->blocked = Blocked_Door;

	ent->parent = ent;	// so it can be treated as a door

	// spawn the trigger if one hasn't been custom made
	if ( !ent->targetname ) {
		SpawnPlatTrigger(ent);
	}
}


/*
===============================================================================

BUTTON

===============================================================================
*/

/*
==============
Touch_Button

===============
*/
void Touch_Button(gentity_t *ent, gentity_t *other, trace_t *trace ) {
	if ( !other->client ) {
		return;
	}

	if ( ent->moverState == MOVER_POS1 ) {
		Use_BinaryMover( ent, other, other );
	}
}


/*QUAKED func_button (0 .5 .8) ?
When a button is touched, it moves some distance in the direction of its angle, triggers all of its targets, waits some time, then returns to its original position where it can be triggered again.

"model2"	.md3 model to also draw
"angle"		determines the opening direction
"target"	all entities with a matching targetname will be used
"speed"		override the default 40 speed
"wait"		override the default 1 second wait (-1 = never return)
"lip"		override the default 4 pixel lip remaining at end of move
"health"	if set, the button must be killed instead of touched
"color"		constantLight color
"light"		constantLight radius
*/
void SP_func_button( gentity_t *ent ) {
	vec3_t		abs_movedir;
	float		distance;
	vec3_t		size;
	float		lip;

	ent->sound1to2 = G_SoundIndex("sound/movers/switches/butn2.wav");
	
	if ( !ent->speed ) {
		ent->speed = 40;
	}

	if ( !ent->wait ) {
		ent->wait = 1;
	}
	ent->wait *= 1000;

	// first position
	VectorCopy( ent->s.origin, ent->pos1 );

	// calculate second position
	trap_SetBrushModel( ent, ent->model );

	G_SpawnFloat( "lip", "4", &lip );

	G_SetMovedir( ent->s.angles, ent->movedir );
	abs_movedir[0] = fabs(ent->movedir[0]);
	abs_movedir[1] = fabs(ent->movedir[1]);
	abs_movedir[2] = fabs(ent->movedir[2]);
	VectorSubtract( ent->r.maxs, ent->r.mins, size );
	distance = abs_movedir[0] * size[0] + abs_movedir[1] * size[1] + abs_movedir[2] * size[2] - lip;
	VectorMA (ent->pos1, distance, ent->movedir, ent->pos2);

	if (ent->health) {
		// shootable button
		ent->takedamage = qtrue;
	} else {
		// touchable button
		ent->touch = Touch_Button;
	}

	InitMover( ent );
}



/*
===============================================================================

TRAIN

===============================================================================
*/


#define TRAIN_START_ON		1
#define TRAIN_TOGGLE		2
#define TRAIN_BLOCK_STOPS	4

/*
===============
Think_BeginMoving

The wait time at a corner has completed, so start moving again
===============
*/
void Think_BeginMoving( gentity_t *ent ) {
	ent->s.pos.trTime = level.time;
	ent->s.pos.trType = TR_LINEAR_STOP;
}

/*
===============
Reached_Train
===============
*/
void Reached_Train( gentity_t *ent ) {
	gentity_t		*next;
	float			speed;
	vec3_t			move;
	float			length;

	// copy the appropriate values
	next = ent->nextTrain;
	if ( !next || !next->nextTrain ) {
		return;		// just stop
	}

	// fire all other targets
	G_UseTargets( next, NULL );

	// set the new trajectory
	ent->nextTrain = next->nextTrain;
	VectorCopy( next->s.origin, ent->pos1 );
	VectorCopy( next->nextTrain->s.origin, ent->pos2 );

	// if the path_corner has a speed, use that
	if ( next->speed ) {
		speed = next->speed;
	} else {
		// otherwise use the train's speed
		speed = ent->speed;
	}
	if ( speed < 1 ) {
		speed = 1;
	}

	// calculate duration
	VectorSubtract( ent->pos2, ent->pos1, move );
	length = VectorLength( move );

	ent->s.pos.trDuration = length * 1000 / speed;

	// Tequila comment: Be sure to send to clients after any fast move case
	ent->r.svFlags &= ~SVF_NOCLIENT;

	// Tequila comment: Fast move case
	if(ent->s.pos.trDuration<1) {
		// Tequila comment: As trDuration is used later in a division, we need to avoid that case now
		// With null trDuration,
		// the calculated rocks bounding box becomes infinite and the engine think for a short time
		// any entity is riding that mover but not the world entity... In rare case, I found it
		// can also stuck every map entities after func_door are used.
		// The desired effect with very very big speed is to have instant move, so any not null duration
		// lower than a frame duration should be sufficient.
		// Afaik, the negative case don't have to be supported.
		ent->s.pos.trDuration=1;

		// Tequila comment: Don't send entity to clients so it becomes really invisible 
		ent->r.svFlags |= SVF_NOCLIENT;
	}

	// looping sound
	ent->s.loopSound = next->soundLoop;

	// start it going
	SetMoverState( ent, MOVER_1TO2, level.time );

	// if there is a "wait" value on the target, don't start moving yet
	if ( next->wait ) {
		ent->nextthink = level.time + next->wait * 1000;
		ent->think = Think_BeginMoving;
		ent->s.pos.trType = TR_STATIONARY;
	}
}


/*
===============
Think_SetupTrainTargets

Link all the corners together
===============
*/
void Think_SetupTrainTargets( gentity_t *ent ) {
	gentity_t		*path, *next, *start;

	ent->nextTrain = G_Find( NULL, FOFS(targetname), ent->target );
	if ( !ent->nextTrain ) {
		G_Printf( "func_train at %s with an unfound target\n",
			vtos(ent->r.absmin) );
		return;
	}

	start = NULL;
	for ( path = ent->nextTrain ; path != start ; path = next ) {
		if ( !start ) {
			start = path;
		}

		if ( !path->target ) {
			G_Printf( "Train corner at %s without a target\n",
				vtos(path->s.origin) );
			return;
		}

		// find a path_corner among the targets
		// there may also be other targets that get fired when the corner
		// is reached
		next = NULL;
		do {
			next = G_Find( next, FOFS(targetname), path->target );
			if ( !next ) {
				G_Printf( "Train corner at %s without a target path_corner\n",
					vtos(path->s.origin) );
				return;
			}
		} while ( strcmp( next->classname, "path_corner" ) );

		path->nextTrain = next;
	}

	// start the train moving from the first corner
	Reached_Train( ent );
}



/*QUAKED path_corner (.5 .3 0) (-8 -8 -8) (8 8 8)
Train path corners.
Target: next path corner and other targets to fire
"speed" speed to move to the next corner
"wait" seconds to wait before behining move to next corner
*/
void SP_path_corner( gentity_t *self ) {
	if ( !self->targetname ) {
		G_Printf ("path_corner with no targetname at %s\n", vtos(self->s.origin));
		G_FreeEntity( self );
		return;
	}
	// path corners don't need to be linked in
}



/*QUAKED func_train (0 .5 .8) ? START_ON TOGGLE BLOCK_STOPS
A train is a mover that moves between path_corner target points.
Trains MUST HAVE AN ORIGIN BRUSH.
The train spawns at the first target it is pointing at.
"model2"	.md3 model to also draw
"speed"		default 100
"dmg"		default	2
"noise"		looping sound to play when the train is in motion
"target"	next path corner
"color"		constantLight color
"light"		constantLight radius
*/
void SP_func_train (gentity_t *self) {
	VectorClear (self->s.angles);

	if (self->spawnflags & TRAIN_BLOCK_STOPS) {
		self->damage = 0;
	} else {
		if (!self->damage) {
			self->damage = 2;
		}
	}

	if ( !self->speed ) {
		self->speed = 100;
	}

	if ( !self->target ) {
		G_Printf ("func_train without a target at %s\n", vtos(self->r.absmin));
		G_FreeEntity( self );
		return;
	}

	trap_SetBrushModel( self, self->model );
	InitMover( self );

	self->reached = Reached_Train;

	// start trains on the second frame, to make sure their targets have had
	// a chance to spawn
	self->nextthink = level.time + FRAMETIME;
	self->think = Think_SetupTrainTargets;
}

/*
===============================================================================

STATIC

===============================================================================
*/


/*QUAKED func_static (0 .5 .8) ?
A bmodel that just sits there, doing nothing.  Can be used for conditional walls and models.
"model2"	.md3 model to also draw
"color"		constantLight color
"light"		constantLight radius
*/
void SP_func_static( gentity_t *ent ) {
	trap_SetBrushModel( ent, ent->model );
	InitMover( ent );
	VectorCopy( ent->s.origin, ent->s.pos.trBase );
	VectorCopy( ent->s.origin, ent->r.currentOrigin );
}


/*
===============================================================================

ROTATING

===============================================================================
*/


/*QUAKED func_rotating (0 .5 .8) ? START_ON - X_AXIS Y_AXIS
You need to have an origin brush as part of this entity.  The center of that brush will be
the point around which it is rotated. It will rotate around the Z axis by default.  You can
check either the X_AXIS or Y_AXIS box to change that.

"model2"	.md3 model to also draw
"speed"		determines how fast it moves; default value is 100.
"dmg"		damage to inflict when blocked (2 default)
"color"		constantLight color
"light"		constantLight radius
*/
void SP_func_rotating (gentity_t *ent) {
	if ( !ent->speed ) {
		ent->speed = 100;
	}

	// set the axis of rotation
	ent->s.apos.trType = TR_LINEAR;
	if ( ent->spawnflags & 4 ) {
		ent->s.apos.trDelta[2] = ent->speed;
	} else if ( ent->spawnflags & 8 ) {
		ent->s.apos.trDelta[0] = ent->speed;
	} else {
		ent->s.apos.trDelta[1] = ent->speed;
	}

	if (!ent->damage) {
		ent->damage = 2;
	}

	trap_SetBrushModel( ent, ent->model );
	InitMover( ent );

	VectorCopy( ent->s.origin, ent->s.pos.trBase );
	VectorCopy( ent->s.pos.trBase, ent->r.currentOrigin );
	VectorCopy( ent->s.apos.trBase, ent->r.currentAngles );

	trap_LinkEntity( ent );
}


/*
===============================================================================

BOBBING

===============================================================================
*/


/*QUAKED func_bobbing (0 .5 .8) ? X_AXIS Y_AXIS
Normally bobs on the Z axis
"model2"	.md3 model to also draw
"height"	amplitude of bob (32 default)
"speed"		seconds to complete a bob cycle (4 default)
"phase"		the 0.0 to 1.0 offset in the cycle to start at
"dmg"		damage to inflict when blocked (2 default)
"color"		constantLight color
"light"		constantLight radius
*/
void SP_func_bobbing (gentity_t *ent) {
	float		height;
	float		phase;

	G_SpawnFloat( "speed", "4", &ent->speed );
	G_SpawnFloat( "height", "32", &height );
	G_SpawnInt( "dmg", "2", &ent->damage );
	G_SpawnFloat( "phase", "0", &phase );

	trap_SetBrushModel( ent, ent->model );
	InitMover( ent );

	VectorCopy( ent->s.origin, ent->s.pos.trBase );
	VectorCopy( ent->s.origin, ent->r.currentOrigin );

	ent->s.pos.trDuration = ent->speed * 1000;
	ent->s.pos.trTime = ent->s.pos.trDuration * phase;
	ent->s.pos.trType = TR_SINE;

	// set the axis of bobbing
	if ( ent->spawnflags & 1 ) {
		ent->s.pos.trDelta[0] = height;
	} else if ( ent->spawnflags & 2 ) {
		ent->s.pos.trDelta[1] = height;
	} else {
		ent->s.pos.trDelta[2] = height;
	}
}

/*
===============================================================================

PENDULUM

===============================================================================
*/


/*QUAKED func_pendulum (0 .5 .8) ?
You need to have an origin brush as part of this entity.
Pendulums always swing north / south on unrotated models.  Add an angles field to the model to allow rotation in other directions.
Pendulum frequency is a physical constant based on the length of the beam and gravity.
"model2"	.md3 model to also draw
"speed"		the number of degrees each way the pendulum swings, (30 default)
"phase"		the 0.0 to 1.0 offset in the cycle to start at
"dmg"		damage to inflict when blocked (2 default)
"color"		constantLight color
"light"		constantLight radius
*/
void SP_func_pendulum(gentity_t *ent) {
	float		freq;
	float		length;
	float		phase;
	float		speed;

	G_SpawnFloat( "speed", "30", &speed );
	G_SpawnInt( "dmg", "2", &ent->damage );
	G_SpawnFloat( "phase", "0", &phase );

	trap_SetBrushModel( ent, ent->model );

	// find pendulum length
	length = fabs( ent->r.mins[2] );
	if ( length < 8 ) {
		length = 8;
	}

	freq = 1 / ( M_PI * 2 ) * sqrt( g_gravity.value / ( 3 * length ) );

	ent->s.pos.trDuration = ( 1000 / freq );

	InitMover( ent );

	VectorCopy( ent->s.origin, ent->s.pos.trBase );
	VectorCopy( ent->s.origin, ent->r.currentOrigin );

	VectorCopy( ent->s.angles, ent->s.apos.trBase );

	ent->s.apos.trDuration = 1000 / freq;
	ent->s.apos.trTime = ent->s.apos.trDuration * phase;
	ent->s.apos.trType = TR_SINE;
	ent->s.apos.trDelta[2] = speed;
}
