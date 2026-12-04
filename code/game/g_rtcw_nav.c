/*
 * Controlled non-client reach traversal, following RTCW BotTravel_* semantics.
 * Botlib supplies topology; live collision and actor physics remain authoritative.
 */
#include "g_local.h"
#include "../botlib/aasfile.h"
#include "../botlib/be_aas.h"
#include "g_rtcw_nav.h"

#define NAV_WALK_NORMAL 0.7f
#define NAV_STEP 18.0f
#define NAV_JUMP_SPEED 270.0f
#define NAV_MAX_SPEED 320.0f

int G_RtcwNavTravelFlags( void ) {
	return AAS_ACTOR_ROUTE_EXTENDED | TFL_WALK | TFL_CROUCH | TFL_AIR |
		TFL_WATER | TFL_BARRIERJUMP | TFL_JUMP | TFL_LADDER |
		TFL_WALKOFFLEDGE | TFL_SWIM | TFL_WATERJUMP | TFL_ELEVATOR | TFL_FUNCBOB;
}

void G_RtcwNavReset( rtcwNavState_t *nav ) {
	Com_Memset( nav, 0, sizeof( *nav ) );
	nav->moverEnt = ENTITYNUM_NONE;
}

static void NavDebug( gentity_t *ent, const rtcwNavState_t *nav, const char *event ) {
	if ( trap_Cvar_VariableIntegerValue( "g_debugAAS" ) ) {
		G_Printf( "RTCW nav %s: %s type %d reach %d at %.1f %.1f %.1f end %.1f %.1f %.1f ground %d\n",
			ent->aiName ? ent->aiName : ent->classname, event, nav->travelType,
			nav->reachability, ent->r.currentOrigin[0], ent->r.currentOrigin[1],
			ent->r.currentOrigin[2], nav->end[0], nav->end[1], nav->end[2], ent->s.groundEntityNum );
	}
}

static qboolean NavSpecial( int type ) {
	return type == TRAVEL_LADDER || type == TRAVEL_BARRIERJUMP ||
		type == TRAVEL_JUMP || type == TRAVEL_WALKOFFLEDGE ||
		type == TRAVEL_SWIM || type == TRAVEL_WATERJUMP ||
		type == TRAVEL_ELEVATOR || type == TRAVEL_FUNCBOB;
}

static float NavFlatDistance( const vec3_t a, const vec3_t b ) {
	vec3_t d;
	VectorSubtract( a, b, d );
	d[2] = 0;
	return VectorLength( d );
}

static void NavSteer( const vec3_t origin, const vec3_t target, vec3_t velocity,
	float speed, float dt, qboolean vertical ) {
	vec3_t dir;
	float distance;
	VectorSubtract( target, origin, dir );
	if ( !vertical ) dir[2] = 0;
	distance = VectorNormalize( dir );
	if ( dt > 0 && speed * dt > distance ) speed = distance / dt;
	velocity[0] = dir[0] * speed;
	velocity[1] = dir[1] * speed;
	if ( vertical ) velocity[2] = dir[2] * speed;
}

/* Trigger volumes do not collide with hull sweeps. Never plan a voluntary
 * jump/exit through an enabled damage volume, lava, or slime. */
static qboolean NavHazard( gentity_t *ent, const vec3_t origin ) {
	vec3_t point, mins, maxs;
	int i, axis;
	VectorCopy( origin, point );
	point[2] += ent->r.mins[2] + 4;
	if ( trap_PointContents( point, ent->s.number ) & ( CONTENTS_LAVA | CONTENTS_SLIME ) ) return qtrue;
	VectorAdd( origin, ent->r.mins, mins );
	VectorAdd( origin, ent->r.maxs, maxs );
	for ( i = MAX_CLIENTS; i < level.num_entities; i++ ) {
		gentity_t *other = &g_entities[i];
		if ( !other->inuse || !other->r.linked || !( other->r.contents & CONTENTS_TRIGGER ) ||
			!other->classname || Q_stricmp( other->classname, "trigger_hurt" ) ) continue;
		for ( axis = 0; axis < 3; axis++ ) {
			if ( mins[axis] >= other->r.absmax[axis] || maxs[axis] <= other->r.absmin[axis] ) break;
		}
		if ( axis == 3 ) return qtrue;
	}
	return qfalse;
}

static int NavWaterLevel( gentity_t *ent ) {
	vec3_t point;
	int water = 0;
	VectorCopy( ent->r.currentOrigin, point );
	point[2] += ent->r.mins[2] + 1;
	if ( trap_PointContents( point, ent->s.number ) & CONTENTS_WATER ) {
		water = 1;
		point[2] = ent->r.currentOrigin[2] + ( ent->r.mins[2] + ent->r.maxs[2] ) * 0.5f;
		if ( trap_PointContents( point, ent->s.number ) & CONTENTS_WATER ) water = 2;
	}
	return water;
}

static qboolean NavFloor( gentity_t *ent, const vec3_t point, float drop, vec3_t floor ) {
	vec3_t start, end;
	trace_t tr;
	VectorCopy( point, start );
	start[2] += 1;
	VectorCopy( point, end );
	end[2] -= drop;
	trap_Trace( &tr, start, ent->r.mins, ent->r.maxs, end, ent->s.number, ent->clipmask );
	if ( tr.startsolid || tr.allsolid || tr.fraction == 1 || tr.plane.normal[2] < NAV_WALK_NORMAL ) return qfalse;
	if ( NavHazard( ent, tr.endpos ) ) return qfalse;
	VectorCopy( tr.endpos, floor );
	return qtrue;
}

static qboolean NavSupportedSegment( gentity_t *ent, const vec3_t target ) {
	vec3_t start, point, floor;
	trace_t tr;
	int i, count;
	VectorCopy( ent->r.currentOrigin, start );
	start[2] += 1;
	VectorCopy( target, point );
	point[2] = start[2];
	trap_Trace( &tr, start, ent->r.mins, ent->r.maxs, point, ent->s.number, ent->clipmask );
	if ( tr.startsolid || tr.allsolid || tr.fraction < 1 ) return qfalse;
	count = (int)( NavFlatDistance( start, point ) / 16 ) + 1;
	if ( count > 64 ) return qfalse;
	for ( i = 1; i <= count; i++ ) {
		point[0] = start[0] + ( target[0] - start[0] ) * i / count;
		point[1] = start[1] + ( target[1] - start[1] ) * i / count;
		if ( !NavFloor( ent, point, NAV_STEP + 2, floor ) ) return qfalse;
	}
	return qtrue;
}

static qboolean NavClearSegment( gentity_t *ent, const vec3_t target ) {
	trace_t tr;
	trap_Trace( &tr, ent->r.currentOrigin, ent->r.mins, ent->r.maxs,
		target, ent->s.number, ent->clipmask );
	return !tr.startsolid && !tr.allsolid && tr.fraction == 1 && !NavHazard( ent, target );
}

static int NavFinish( gentity_t *ent, rtcwNavState_t *nav ) {
	NavDebug( ent, nav, "complete" );
	nav->phase = 0;
	nav->travelType = 0;
	return RTCW_NAV_COMPLETE;
}

static int NavBlock( gentity_t *ent, rtcwNavState_t *nav, vec3_t velocity ) {
	NavDebug( ent, nav, "blocked" );
	nav->failedReach = nav->reachability;
	nav->failedWorld = nav->world;
	nav->failUntil = level.time + 1000;
	nav->phase = 0;
	nav->travelType = 0;
	velocity[0] = velocity[1] = 0;
	return RTCW_NAV_CONTROLLED;
}

/* Use the exact same semi-implicit gravity order as the actor slide mover.
 * A launch is accepted only if its full hull reaches a real landing surface.
 * This checks dynamic doors/bodies too; failed prediction waits and retries. */
static qboolean NavPredictJump( gentity_t *ent, rtcwNavState_t *nav,
	const vec3_t launchOrigin, vec3_t launch, float dt ) {
	vec3_t delta, origin, next, velocity, target, floor;
	float gravity = g_gravity.value, vz, time, discriminant, horizontal;
	int i, maxsteps, supportedSteps = 0;
	qboolean landing = qfalse;
	qboolean dropping = nav->travelType == TRAVEL_WALKOFFLEDGE;
	if ( gravity < 1 || dt <= 0 || dt > 0.2f ) return qfalse;
	/* Compiled RTCW human hulls are 18 units wide; some cast hulls are 16.
	 * Their reach endpoint can therefore be a couple of units short of real
	 * floor contact. Try a bounded forward inset, always checking the real hull. */
	VectorSubtract( nav->end, nav->start, delta );
	delta[2] = 0;
	VectorNormalize( delta );
	for ( i = 0; i <= 4; i++ ) {
		VectorMA( nav->end, i * 4.0f, delta, target );
		if ( NavFloor( ent, target, 64, floor ) ) {
			VectorCopy( floor, target );
			landing = qtrue;
			break;
		}
		if ( trap_PointContents( target, ent->s.number ) & CONTENTS_WATER ) {
			landing = qtrue;
			break;
		}
	}
	if ( !landing ) return qfalse;
	VectorSubtract( target, launchOrigin, delta );
	if ( dropping && ( delta[2] > NAV_STEP || delta[2] < -256 ) ) return qfalse;
	vz = dropping ? 0 : ( nav->travelType == TRAVEL_WATERJUMP ? 350.0f : NAV_JUMP_SPEED );
	/* RTCW barrier jumps combine the ordinary jump with a step over a 49-unit
	 * lip. Our collision-only actor mover needs that clearance in its launch;
	 * the entire resulting arc is still checked before leaving the ground. */
	if ( nav->travelType == TRAVEL_BARRIERJUMP && delta[2] > 37 ) {
		if ( delta[2] > 49.5f ) return qfalse;
		vz = sqrt( 2 * gravity * ( delta[2] + 8 ) );
	}
	/* Half-frame compensation makes the trajectory independent of sv_fps. */
	discriminant = vz * vz - 2 * gravity * delta[2];
	if ( discriminant <= 0 ) return qfalse;
	time = ( vz + sqrt( discriminant ) ) / gravity;
	if ( time < dt || time > 3 ) return qfalse;
	launch[0] = delta[0] / time;
	launch[1] = delta[1] / time;
	launch[2] = vz + ( dropping ? 0 : 0.5f * gravity * dt );
	horizontal = sqrt( launch[0] * launch[0] + launch[1] * launch[1] );
	if ( horizontal > NAV_MAX_SPEED ) return qfalse;
	VectorCopy( launchOrigin, origin );
	VectorCopy( launch, velocity );
	maxsteps = (int)( time / dt ) + 4;
	for ( i = 0; i < maxsteps; i++ ) {
		trace_t tr;
		/* The live controller stops horizontal motion at its landing target.
		 * Mirror that steering when source/intermediate floors delay a drop. */
		if ( i ) NavSteer( origin, target, velocity, horizontal, dt, qfalse );
		velocity[2] -= gravity * dt;
		VectorMA( origin, dt, velocity, next );
		trap_Trace( &tr, origin, ent->r.mins, ent->r.maxs, next, ent->s.number, ent->clipmask );
		if ( tr.startsolid || tr.allsolid || NavHazard( ent, tr.endpos ) ) return qfalse;
		if ( tr.fraction < 1 ) {
			if ( velocity[2] <= 0 && tr.plane.normal[2] >= NAV_WALK_NORMAL &&
				NavFlatDistance( tr.endpos, target ) <= 32 && fabs( tr.endpos[2] - target[2] ) <= NAV_STEP ) {
				nav->flightTime = ( i + tr.fraction ) * dt;
				VectorCopy( target, nav->end );
				return qtrue;
			}
			/* A ledge launch begins on its old floor. Slide horizontally to the
			 * lip during prediction, just as grounded step-slide does in game. */
			if ( dropping && supportedSteps < 10 && tr.plane.normal[2] >= NAV_WALK_NORMAL ) {
				VectorMA( origin, dt, velocity, next );
				next[2] = origin[2];
				trap_Trace( &tr, origin, ent->r.mins, ent->r.maxs, next, ent->s.number, ent->clipmask );
				if ( tr.startsolid || tr.allsolid || tr.fraction < 1 ) return qfalse;
				velocity[2] = 0;
				/* Walking across a shelf consumes no ballistic flight time. */
				supportedSteps++;
				maxsteps++;
			} else return qfalse;
		}
		VectorCopy( tr.endpos, origin );
		if ( velocity[2] <= 0 && NavFlatDistance( origin, target ) <= 32 &&
			fabs( origin[2] - target[2] ) <= 24 &&
			( trap_PointContents( origin, ent->s.number ) & CONTENTS_WATER ) ) {
			nav->flightTime = ( i + 1 ) * dt;
			VectorCopy( target, nav->end );
			return qtrue;
		}
	}
	return qfalse;
}

static int NavJump( gentity_t *ent, rtcwNavState_t *nav, vec3_t velocity, float speed, float dt ) {
	qboolean ground = ent->s.groundEntityNum != ENTITYNUM_NONE;
	if ( nav->phase == 1 || nav->phase == 4 ) {
		vec3_t approach;
		if ( nav->phase == 4 ) VectorCopy( nav->launchVelocity, approach );
		else VectorCopy( nav->start, approach );
		/* Water-jump starts are at the water surface. Reach them by swimming,
		 * including their height, before switching to ballistic motion. Using
		 * the dry approach here sinks a cast while it aligns with the lip. */
		if ( nav->travelType == TRAVEL_WATERJUMP && NavWaterLevel( ent ) >= 2 &&
			( NavFlatDistance( ent->r.currentOrigin, approach ) > 12 ||
				fabs( ent->r.currentOrigin[2] - approach[2] ) > 8 ) ) {
			NavSteer( ent->r.currentOrigin, approach, velocity, 160, dt, qtrue );
			ent->s.groundEntityNum = ENTITYNUM_NONE;
			return RTCW_NAV_CONTROLLED | RTCW_NAV_NO_GRAVITY | RTCW_NAV_NO_STEP;
		}
		if ( NavFlatDistance( ent->r.currentOrigin, approach ) > ( nav->phase == 4 ? 2 : 12 ) ) {
			vec3_t next, approachVelocity;
			NavSteer( ent->r.currentOrigin, approach, approachVelocity, speed, dt, qfalse );
			VectorCopy( ent->r.currentOrigin, next );
			next[0] += approachVelocity[0] * dt;
			next[1] += approachVelocity[1] * dt;
			/* Compiled reach starts can overhang the real cast hull's ledge.
			 * Validate the launch before an approach step leaves supported floor,
			 * including shelves that precede the nominal reach start. */
			if ( nav->travelType == TRAVEL_WATERJUMP ||
				( ground && NavSupportedSegment( ent, next ) ) ) {
				velocity[0] = approachVelocity[0];
				velocity[1] = approachVelocity[1];
				return RTCW_NAV_CONTROLLED;
			}
		}
		if ( !ground && !( nav->travelType == TRAVEL_WATERJUMP && NavWaterLevel( ent ) ) ) {
			velocity[0] = velocity[1] = 0;
			return RTCW_NAV_CONTROLLED;
		}
		if ( !NavPredictJump( ent, nav, ent->r.currentOrigin, nav->launchVelocity, dt ) ) {
			/* The compiled barrier start can sit right against the riser. RTCW
			 * takes a short run-up; make room only on a verified supported floor
			 * and only if an arc from there really clears the obstacle. */
			if ( nav->phase == 1 && ( nav->travelType == TRAVEL_BARRIERJUMP || nav->travelType == TRAVEL_JUMP ) ) {
				vec3_t dir, candidate, floor, launch;
				int back;
				VectorSubtract( nav->end, nav->start, dir );
				dir[2] = 0;
				VectorNormalize( dir );
				for ( back = 16; back <= 48; back += 16 ) {
					VectorMA( nav->start, -back, dir, candidate );
					candidate[2] = ent->r.currentOrigin[2];
					if ( NavSupportedSegment( ent, candidate ) && NavFloor( ent, candidate, NAV_STEP, floor ) &&
						NavPredictJump( ent, nav, floor, launch, dt ) ) {
						VectorCopy( floor, nav->launchVelocity );
						nav->phase = 4;
						NavSteer( ent->r.currentOrigin, floor, velocity, speed, dt, qfalse );
						return RTCW_NAV_CONTROLLED;
					}
				}
			}
			return NavBlock( ent, nav, velocity );
		}
		VectorCopy( nav->launchVelocity, velocity );
		nav->phase = 2;
		nav->startTime = level.time;
		if ( nav->travelType != TRAVEL_WALKOFFLEDGE ) ent->s.groundEntityNum = ENTITYNUM_NONE;
		NavDebug( ent, nav, "launch" );
		return RTCW_NAV_CONTROLLED | RTCW_NAV_NO_STEP;
	}
	if ( level.time > nav->startTime + 100 && ground ) {
		if ( NavFlatDistance( ent->r.currentOrigin, nav->end ) <= 36 &&
			fabs( ent->r.currentOrigin[2] - nav->end[2] ) <= NAV_STEP + 2 ) return NavFinish( ent, nav );
		/* Walking off the ledge can spend a few frames on its source floor. */
		if ( nav->travelType != TRAVEL_WALKOFFLEDGE || level.time > nav->startTime + 500 )
			return NavBlock( ent, nav, velocity );
	}
	if ( level.time > nav->startTime + (int)( nav->flightTime * 1000 ) + 2000 ) return NavBlock( ent, nav, velocity );
	if ( NavWaterLevel( ent ) >= 2 && NavFlatDistance( ent->r.currentOrigin, nav->end ) <= 36 &&
		fabs( ent->r.currentOrigin[2] - nav->end[2] ) <= 32 ) return NavFinish( ent, nav );
	/* Correct toward the validated landing at bounded air speed; do not cancel
	 * gravity or overwrite vertical impact/knockback velocity. */
	NavSteer( ent->r.currentOrigin, nav->end, velocity,
		Com_Clamp( 0, NAV_MAX_SPEED, sqrt( nav->launchVelocity[0] * nav->launchVelocity[0] +
			nav->launchVelocity[1] * nav->launchVelocity[1] ) ), dt, qfalse );
	return RTCW_NAV_CONTROLLED | RTCW_NAV_NO_STEP;
}

static qboolean NavLadderSurface( gentity_t *ent, rtcwNavState_t *nav,
	const vec3_t origin, trace_t *best ) {
	static const vec3_t directions[4] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 } };
	vec3_t point, dir;
	trace_t tr;
	int i;
	float distance = 1;
	qboolean found = qfalse;
	for ( i = 0; i < 5; i++ ) {
		if ( i < 4 ) VectorCopy( directions[i], dir );
		else {
			VectorSubtract( nav->end, nav->start, dir );
			dir[2] = 0;
			VectorNormalize( dir );
		}
		VectorMA( origin, 48, dir, point );
		trap_Trace( &tr, origin, ent->r.mins, ent->r.maxs, point, ent->s.number, ent->clipmask );
		if ( !tr.startsolid && !tr.allsolid && tr.fraction < distance && ( tr.surfaceFlags & SURF_LADDER ) ) {
			*best = tr;
			distance = tr.fraction;
			found = qtrue;
		}
	}
	return found;
}

static int NavLadder( gentity_t *ent, rtcwNavState_t *nav, vec3_t velocity, float speed, float dt ) {
	trace_t ladder;
	vec3_t target, dir, floor;
	qboolean up = nav->end[2] >= nav->start[2];
	qboolean contact = NavLadderSurface( ent, nav, ent->r.currentOrigin, &ladder );
	float vertical = nav->end[2] - ent->r.currentOrigin[2];
	if ( nav->phase == 3 ) {
		NavSteer( ent->r.currentOrigin, nav->end, velocity, 100, dt, qfalse );
		if ( NavFlatDistance( ent->r.currentOrigin, nav->end ) < 8 &&
			fabs( ent->r.currentOrigin[2] - nav->end[2] ) <= NAV_STEP + 2 &&
			ent->s.groundEntityNum != ENTITYNUM_NONE ) return NavFinish( ent, nav );
		return RTCW_NAV_CONTROLLED;
	}
	/* Once the hull can physically stand beyond the lip, step away from the
	 * ladder. Its AAS endpoint intentionally sits above the real landing. */
	VectorCopy( nav->end, target );
	target[2] = ent->r.currentOrigin[2];
	if ( nav->phase >= 2 && fabs( vertical ) < 64 &&
		NavFloor( ent, target, 48, floor ) &&
		fabs( floor[2] - ent->r.currentOrigin[2] ) <= NAV_STEP &&
		NavClearSegment( ent, target ) ) {
		nav->phase = 3;
		VectorCopy( floor, nav->end );
		NavSteer( ent->r.currentOrigin, target, velocity, 100, dt, qfalse );
		velocity[2] = 0;
		if ( NavFlatDistance( ent->r.currentOrigin, target ) < 6 &&
			ent->s.groundEntityNum != ENTITYNUM_NONE ) return NavFinish( ent, nav );
		return RTCW_NAV_CONTROLLED;
	}
	/* RTCW joins a ladder to its upper landing with WALKOFFLEDGE. That
	 * reversed reach ends partway down the ladder area, not on the floor.
	 * Hand off only after real contact and reaching that intermediate height;
	 * the next area route then continues the ladder or chooses its side exit. */
	if ( nav->phase == 2 && contact && ladder.fraction * 48 <= 2 && nav->reachability &&
		( nav->endFlags & AREA_LADDER ) && fabs( vertical ) <= 8 ) {
		VectorClear( velocity );
		return NavFinish( ent, nav ) | RTCW_NAV_CONTROLLED | RTCW_NAV_NO_GRAVITY | RTCW_NAV_NO_STEP;
	}
	if ( !contact ) {
		if ( nav->phase >= 2 ) return NavBlock( ent, nav, velocity );
		NavSteer( ent->r.currentOrigin, nav->start, velocity, speed, dt, qfalse );
		if ( !up && ent->s.groundEntityNum != ENTITYNUM_NONE ) {
			vec3_t next, below;
			trace_t descent, surface;
			VectorCopy( ent->r.currentOrigin, next );
			next[0] += velocity[0] * dt;
			next[1] += velocity[1] * dt;
			if ( !NavSupportedSegment( ent, next ) ) {
				/* The upper floor can sit just above the ladder's surface. It
				 * takes a few units of descent to touch it, but never leave the
				 * landing unless that real surface is present below the edge. */
				VectorCopy( next, below );
				below[2] -= 8;
				trap_Trace( &descent, next, ent->r.mins, ent->r.maxs, below, ent->s.number, ent->clipmask );
				if ( !NavClearSegment( ent, next ) || descent.startsolid || descent.allsolid ||
					descent.fraction < 1 || NavHazard( ent, below ) ||
					!NavLadderSurface( ent, nav, below, &surface ) || surface.fraction * 48 > 24 )
					return NavBlock( ent, nav, velocity );
			}
		}
		return RTCW_NAV_CONTROLLED;
	}
	/* Pull into physical ladder contact before granting gravity-free climb. */
	if ( ladder.fraction * 48 > 2 ) {
		VectorScale( ladder.plane.normal, -80, dir );
		velocity[0] = dir[0];
		velocity[1] = dir[1];
		return RTCW_NAV_CONTROLLED;
	}
	nav->phase = 2;
	VectorSubtract( nav->start, ent->r.currentOrigin, dir );
	dir[2] = 0;
	/* Keep centered along the ladder tangent while pressing against its face. */
	VectorMA( dir, -DotProduct( dir, ladder.plane.normal ), ladder.plane.normal, dir );
	if ( VectorLength( dir ) > 24 ) VectorNormalize( dir );
	velocity[0] = Com_Clamp( -40, 40, dir[0] * 4 ) - ladder.plane.normal[0] * 16;
	velocity[1] = Com_Clamp( -40, 40, dir[1] * 4 ) - ladder.plane.normal[1] * 16;
	velocity[2] = up ? 160 : -160;
	if ( fabs( vertical ) < 12 ) velocity[2] = vertical / dt;
	ent->s.groundEntityNum = ENTITYNUM_NONE;
	return RTCW_NAV_CONTROLLED | RTCW_NAV_NO_GRAVITY | RTCW_NAV_NO_STEP;
}

static int NavSwim( gentity_t *ent, rtcwNavState_t *nav, vec3_t velocity, float speed, float dt ) {
	if ( NavHazard( ent, nav->end ) ) return NavBlock( ent, nav, velocity );
	if ( NavWaterLevel( ent ) < 2 ) {
		if ( nav->phase >= 2 ) return NavFinish( ent, nav );
		NavSteer( ent->r.currentOrigin, nav->end, velocity, speed, dt, qfalse );
		return RTCW_NAV_CONTROLLED;
	}
	nav->phase = 2;
	/* Water reaches cross area planes in three dimensions. Stopping several
	 * units short, or applying gravity during handoff, can leave the cast in
	 * the source area and select the same reach forever. */
	if ( DistanceSquared( ent->r.currentOrigin, nav->end ) <= 0.25f ) {
		VectorClear( velocity );
		ent->s.groundEntityNum = ENTITYNUM_NONE;
		return NavFinish( ent, nav ) | RTCW_NAV_CONTROLLED | RTCW_NAV_NO_GRAVITY | RTCW_NAV_NO_STEP;
	}
	NavSteer( ent->r.currentOrigin, nav->end, velocity, 160, dt, qtrue );
	ent->s.groundEntityNum = ENTITYNUM_NONE;
	return RTCW_NAV_CONTROLLED | RTCW_NAV_NO_GRAVITY | RTCW_NAV_NO_STEP;
}

static gentity_t *NavMover( rtcwNavState_t *nav ) {
	int i;
	for ( i = MAX_CLIENTS; i < level.num_entities; i++ ) {
		gentity_t *mover = &g_entities[i];
		if ( mover->inuse && mover->r.linked && mover->r.bmodel && mover->s.eType == ET_MOVER &&
			mover->s.modelindex == nav->moverModel ) return mover;
	}
	return NULL;
}

static int NavElevator( gentity_t *ent, rtcwNavState_t *nav, vec3_t velocity, float speed, float dt ) {
	gentity_t *mover = NavMover( nav );
	vec3_t center, exit;
	qboolean riding, boardable = qfalse;
	if ( !mover ) return NavBlock( ent, nav, velocity );
	nav->moverEnt = mover->s.number;
	riding = ent->s.groundEntityNum == mover->s.number;
	VectorAdd( mover->r.absmin, mover->r.absmax, center );
	VectorScale( center, 0.5f, center );
	center[2] = ent->r.currentOrigin[2];
	if ( riding ) {
		if ( nav->phase < 2 ) NavDebug( ent, nav, "board" );
		nav->phase = 2;
		VectorCopy( nav->end, exit );
		if ( fabs( ent->r.currentOrigin[2] - nav->end[2] ) <= NAV_STEP + 2 &&
			NavSupportedSegment( ent, exit ) ) {
			nav->phase = 3;
			NavSteer( ent->r.currentOrigin, exit, velocity, speed, dt, qfalse );
		} else {
			NavSteer( ent->r.currentOrigin, center, velocity, 80, dt, qfalse );
		}
		return RTCW_NAV_CONTROLLED;
	}
	if ( nav->phase >= 2 && NavFlatDistance( ent->r.currentOrigin, nav->end ) < 24 &&
		fabs( ent->r.currentOrigin[2] - nav->end[2] ) <= NAV_STEP + 2 &&
		ent->s.groundEntityNum != ENTITYNUM_NONE ) return NavFinish( ent, nav );
	/* A wide landing changes the ground entity before the cast reaches the
	 * exit marker. Continue the verified exit instead of boarding again. */
	if ( nav->phase == 3 && ent->s.groundEntityNum != ENTITYNUM_NONE &&
		fabs( ent->r.currentOrigin[2] - nav->end[2] ) <= NAV_STEP + 2 &&
		NavSupportedSegment( ent, nav->end ) ) {
		NavSteer( ent->r.currentOrigin, nav->end, velocity, speed, dt, qfalse );
		return RTCW_NAV_CONTROLLED;
	}
	/* Cage elevators contain a roof as well as a floor: absmax is the roof,
	 * not the boarding surface. Trace the actual actor hull at the landing's
	 * height and require contact with this car's walkable collision surface. */
	{
		vec3_t probe, down;
		trace_t tr;
		int offset;
		for ( offset = 18; offset >= 0; offset -= 9 ) {
			VectorCopy( center, probe );
			probe[2] += offset + 1;
			VectorCopy( center, down );
			down[2] -= NAV_STEP;
			trap_Trace( &tr, probe, ent->r.mins, ent->r.maxs, down, ent->s.number, ent->clipmask );
			if ( tr.startsolid || tr.allsolid || tr.fraction == 1 || tr.entityNum != mover->s.number ||
				tr.plane.normal[2] < NAV_WALK_NORMAL ) continue;
			if ( fabs( ent->r.currentOrigin[2] - tr.endpos[2] ) <= NAV_STEP ) {
				center[2] = tr.endpos[2];
				boardable = qtrue;
				break;
			}
		}
	}
	if ( boardable && NavSupportedSegment( ent, center ) ) {
		NavSteer( ent->r.currentOrigin, center, velocity, speed, dt, qfalse );
	} else {
		/* A missing elevator is not a walkable floor. Wait on the approach
		 * landing until the car actually arrives at a boardable height. */
		if ( NavFlatDistance( ent->r.currentOrigin, nav->start ) > 8 && NavSupportedSegment( ent, nav->start ) )
			NavSteer( ent->r.currentOrigin, nav->start, velocity, speed, dt, qfalse );
		else velocity[0] = velocity[1] = 0;
	}
	return RTCW_NAV_CONTROLLED;
}

int G_RtcwNavUpdate( gentity_t *ent, rtcwNavState_t *nav,
	const aas_actorroute_t *route, vec3_t velocity, float speed, float dt ) {
	int type;
	if ( !ent || !route || ent->health <= 0 || ( ent->s.eFlags & EF_DEAD ) ) {
		G_RtcwNavReset( nav );
		return 0;
	}
	speed = Com_Clamp( 40, NAV_MAX_SPEED, speed );
	if ( !nav->phase ) {
		type = route->travelType;
		/* The descending half of a ladder-top connection is encoded as a
		 * ledge reach. Its destination still belongs to the ladder column.
		 * Approach with normal gravity, then require a live ladder surface
		 * before permitting controlled descent. In-area vertical goals need
		 * the same controller after the intermediate reach has completed. */
		if ( ( type == TRAVEL_WALKOFFLEDGE && ( route->endFlags & AREA_LADDER ) ) ||
			( ( !type || type == TRAVEL_WALK || type == TRAVEL_CROUCH ) &&
				( route->startFlags & AREA_LADDER ) &&
				fabs( route->reachEnd[2] - ent->r.currentOrigin[2] ) > NAV_STEP ) ) type = TRAVEL_LADDER;
		/* Final in-area goals can still be submerged. Walking physics cannot
		 * reach a goal above/below the actor in an open water area. */
		if ( !NavSpecial( type ) && NavWaterLevel( ent ) >= 2 ) type = TRAVEL_SWIM;
		if ( !NavSpecial( type ) ) return 0;
		if ( nav->failUntil > level.time && nav->failedReach == route->reachability && nav->failedWorld == route->world ) {
			velocity[0] = velocity[1] = 0;
			return RTCW_NAV_CONTROLLED;
		}
		nav->phase = 1;
		nav->travelType = type;
		nav->reachability = route->reachability;
		nav->world = route->world;
		nav->startTime = level.time;
		nav->moverModel = route->moverModel;
		nav->endFlags = route->endFlags;
		VectorCopy( route->reachStart, nav->start );
		VectorCopy( route->reachEnd, nav->end );
		if ( type == TRAVEL_LADDER && !route->reachability ) {
			nav->start[0] = nav->end[0];
			nav->start[1] = nav->end[1];
			nav->start[2] = ent->r.currentOrigin[2];
		}
		NavDebug( ent, nav, "begin" );
	}
	/* A timeout invalidates the reach, never the authored script goal. Mover
	 * waits are longer because a car may start at the opposite landing. */
	if ( level.time - nav->startTime > ( nav->travelType == TRAVEL_ELEVATOR ||
		nav->travelType == TRAVEL_FUNCBOB ? 30000 : 15000 ) ) return NavBlock( ent, nav, velocity );
	switch ( nav->travelType ) {
	case TRAVEL_LADDER: return NavLadder( ent, nav, velocity, speed, dt );
	case TRAVEL_SWIM: return NavSwim( ent, nav, velocity, speed, dt );
	case TRAVEL_ELEVATOR:
	case TRAVEL_FUNCBOB: return NavElevator( ent, nav, velocity, speed, dt );
	default: return NavJump( ent, nav, velocity, speed, dt );
	}
}
