/*
===========================================================================
Copyright (C) 1999-2010 id Software LLC, a ZeniMax Media company.

g_mg42.c -- RTCW mounted misc_mg42 machine-gun emplacements.

A misc_mg42 becomes the swivelling gun (ET_MG42, mg42a model) plus a solid
tripod base (mg42b model, skipped with the NOTRIPOD spawnflag). A player
mounts it with +activate from behind, an AI with the .ai "mount" action.
The gun turns toward its gunner's aim inside harc / varc at a limited
traverse speed, holds the gunner behind it and fires 10 rounds per second.
Follows iortcw SP g_misc.c (SP_mg42, mg42_spawn, mg42_think, mg42_track,
clamp_hweapontofirearc, clamp_playerbehindgun, Fire_Lead) and the misc_mg42
branch of Cmd_Activate_f.
===========================================================================
*/
#include "g_local.h"
#include "bg_mg42.h"

#define MG42_DEFAULT_HARC		115.0f
#define MG42_MIN_HARC			45.0f
#define MG42_DEFAULT_VARC		90.0f
#define MG42_DEFAULT_HEALTH		100
#define MG42_PLAYER_SPREAD		200.0f	// iortcw MG42_SPREAD
#define MG42_PLAYER_DAMAGE		18		// iortcw MG42_DAMAGE
#define MG42_YAW_SPEED			300.0f	// degrees per second while manned
#define MG42_IDLE_YAW_SPEED		80.0f	// degrees per second returning to rest
#define MG42_THINK_MS			50

/*
================
G_Mg42IsDestroyed
================
*/
qboolean G_Mg42IsDestroyed( const gentity_t *gun ) {
	return ( !gun || gun->s.frame == MG42_FRAME_DESTROYED ) ? qtrue : qfalse;
}

/*
================
G_Mg42FindByName
================
*/
gentity_t *G_Mg42FindByName( const char *targetname ) {
	gentity_t *ent = NULL;

	if ( !targetname || !targetname[0] ) {
		return NULL;
	}
	while ( ( ent = G_Find( ent, FOFS( targetname ), targetname ) ) != NULL ) {
		if ( ent->s.eType == ET_MG42 ) {
			return ent;
		}
	}
	return NULL;
}

/*
================
G_Mg42FindMountedBy
================
*/
gentity_t *G_Mg42FindMountedBy( const gentity_t *gunner ) {
	int i;

	if ( !gunner ) {
		return NULL;
	}
	for ( i = MAX_CLIENTS; i < level.num_entities; i++ ) {
		gentity_t *gun = &g_entities[i];
		if ( gun->inuse && gun->s.eType == ET_MG42 && gun->mg42Gunner == gunner ) {
			return gun;
		}
	}
	return NULL;
}

/*
================
G_Mg42PitchLimits

iortcw clamp_hweapontofirearc: up to varc above the horizon; below it varc/2
for players, 10 degrees (20 with the HIGH spawnflag) for AI gunners.
================
*/
static void G_Mg42PitchLimits( const gentity_t *gun, qboolean aiGunner, float *upLimit, float *downLimit ) {
	*upLimit = -gun->mg42Varc;
	if ( aiGunner ) {
		*downLimit = ( gun->spawnflags & 1 ) ? 20.0f : 10.0f;
	} else {
		*downLimit = gun->mg42Varc * 0.5f;
	}
}

/*
================
G_Mg42ClampAngles

Clamps ang to the gun's fire arc; returns qtrue when it had to clamp.
================
*/
static qboolean G_Mg42ClampAngles( const gentity_t *gun, qboolean aiGunner, vec3_t ang ) {
	qboolean clamped = qfalse;
	float upLimit, downLimit, yawDiff;

	G_Mg42PitchLimits( gun, aiGunner, &upLimit, &downLimit );
	ang[PITCH] = AngleNormalize180( ang[PITCH] );
	if ( ang[PITCH] < upLimit ) {
		ang[PITCH] = upLimit;
		clamped = qtrue;
	} else if ( ang[PITCH] > downLimit ) {
		ang[PITCH] = downLimit;
		clamped = qtrue;
	}

	yawDiff = AngleNormalize180( ang[YAW] - gun->s.angles2[YAW] );
	if ( yawDiff > gun->mg42Harc ) {
		ang[YAW] = AngleMod( gun->s.angles2[YAW] + gun->mg42Harc );
		clamped = qtrue;
	} else if ( yawDiff < -gun->mg42Harc ) {
		ang[YAW] = AngleMod( gun->s.angles2[YAW] - gun->mg42Harc );
		clamped = qtrue;
	}
	ang[ROLL] = 0.0f;
	return clamped;
}

/*
================
G_Mg42AnglesInArc
================
*/
qboolean G_Mg42AnglesInArc( const gentity_t *gun, const vec3_t angles, qboolean aiGunner ) {
	float upLimit, downLimit, pitch;

	if ( !gun ) {
		return qfalse;
	}
	G_Mg42PitchLimits( gun, aiGunner, &upLimit, &downLimit );
	pitch = AngleNormalize180( angles[PITCH] );
	if ( pitch < upLimit - 5.0f || pitch > downLimit + 5.0f ) {
		return qfalse;
	}
	return ( fabs( AngleNormalize180( angles[YAW] - gun->s.angles2[YAW] ) ) <= gun->mg42Harc ) ? qtrue : qfalse;
}

/*
================
G_Mg42AimAt

Sets where an AI-manned gun should turn to (clamped to its fire arc).
================
*/
void G_Mg42AimAt( gentity_t *gun, const vec3_t angles ) {
	if ( !gun ) {
		return;
	}
	VectorCopy( angles, gun->mg42TargetAngles );
	G_Mg42ClampAngles( gun, qtrue, gun->mg42TargetAngles );
}

/*
================
G_Mg42TurnToward

Moves the gun's angle trajectory toward ideal at most speed degrees per second,
interpolated by the client over the next think (TR_LINEAR_STOP).
================
*/
static void G_Mg42TurnToward( gentity_t *gun, const vec3_t ideal, float speed ) {
	vec3_t cur, delta;
	float maxStep = speed * ( (float)MG42_THINK_MS / 1000.0f );
	int i;

	BG_EvaluateTrajectory( &gun->s.apos, level.time, cur );
	for ( i = 0; i < 3; i++ ) {
		float d = AngleNormalize180( ideal[i] - cur[i] );
		if ( d > maxStep ) {
			d = maxStep;
		} else if ( d < -maxStep ) {
			d = -maxStep;
		}
		delta[i] = d;
	}
	VectorCopy( cur, gun->s.apos.trBase );
	VectorScale( delta, 1000.0f / (float)MG42_THINK_MS, gun->s.apos.trDelta );
	gun->s.apos.trType = TR_LINEAR_STOP;
	gun->s.apos.trTime = level.time;
	gun->s.apos.trDuration = MG42_THINK_MS;
	VectorCopy( cur, gun->r.currentAngles );
}

/*
================
G_Mg42GunnerPosition

Where the gunner stands: behind the pivot along the gun's current yaw.
================
*/
void G_Mg42GunnerPosition( const gentity_t *gun, vec3_t outOrigin ) {
	vec3_t ang, fwd;

	BG_EvaluateTrajectory( &gun->s.apos, level.time, ang );
	ang[PITCH] = 0.0f;
	ang[ROLL] = 0.0f;
	AngleVectors( ang, fwd, NULL, NULL );
	VectorMA( gun->r.currentOrigin, -MG42_GUNNER_BACK, fwd, outOrigin );
}

/*
================
G_Mg42HoldGunnerBehindGun

iortcw clamp_playerbehindgun, with a hull trace so a traversing gun can't
push its gunner into the sandbags or a wall.
================
*/
static void G_Mg42HoldGunnerBehindGun( gentity_t *gun, gentity_t *gunner ) {
	vec3_t want, cur;
	trace_t tr;

	G_Mg42GunnerPosition( gun, want );
	if ( gunner->client ) {
		VectorCopy( gunner->client->ps.origin, cur );
	} else {
		VectorCopy( gunner->r.currentOrigin, cur );
	}
	want[2] = cur[2];

	trap_Trace( &tr, cur, gunner->r.mins, gunner->r.maxs, want, gunner->s.number,
		gunner->clipmask ? gunner->clipmask : MASK_PLAYERSOLID );
	if ( tr.allsolid || tr.startsolid ) {
		return;
	}

	if ( gunner->client ) {
		VectorCopy( tr.endpos, gunner->client->ps.origin );
		VectorClear( gunner->client->ps.velocity );
		BG_PlayerStateToEntityState( &gunner->client->ps, &gunner->s, qtrue );
		VectorCopy( gunner->client->ps.origin, gunner->r.currentOrigin );
	} else {
		G_SetOrigin( gunner, tr.endpos );
	}
	trap_LinkEntity( gunner );
}

/*
================
G_Mg42GunnerValid
================
*/
static qboolean G_Mg42GunnerValid( const gentity_t *gunner ) {
	if ( !gunner || !gunner->inuse || gunner->health <= 0 ) {
		return qfalse;
	}
	if ( gunner->client ) {
		return ( gunner->client->ps.eFlags & EF_MG42_ACTIVE ) ? qtrue : qfalse;
	}
	return ( gunner->s.eType == ET_AI_CHARACTER && !( gunner->s.eFlags & EF_DEAD ) ) ? qtrue : qfalse;
}

/*
================
G_Mg42Mount
================
*/
qboolean G_Mg42Mount( gentity_t *gun, gentity_t *gunner ) {
	if ( !gun || !gunner || gun->s.eType != ET_MG42 || gun->mg42Gunner || G_Mg42IsDestroyed( gun ) ) {
		return qfalse;
	}

	gun->mg42Gunner = gunner;
	gun->s.otherEntityNum = gunner->s.number;
	gun->s.eFlags |= EF_MG42_ACTIVE;
	gun->s.eFlags &= ~EF_FIRING;
	BG_EvaluateTrajectory( &gun->s.apos, level.time, gun->mg42TargetAngles );

	if ( gunner->client ) {
		gunner->client->ps.eFlags |= EF_MG42_ACTIVE;
		VectorClear( gunner->client->ps.velocity );
		SetClientViewAngle( gunner, gun->mg42TargetAngles );
	} else {
		gunner->s.eFlags |= EF_MG42_ACTIVE;
	}
	G_Mg42HoldGunnerBehindGun( gun, gunner );
	return qtrue;
}

/*
================
G_Mg42Dismount
================
*/
void G_Mg42Dismount( gentity_t *gun ) {
	gentity_t *gunner;

	if ( !gun ) {
		return;
	}
	gunner = gun->mg42Gunner;
	if ( gunner && gunner->inuse ) {
		if ( gunner->client ) {
			gunner->client->ps.eFlags &= ~EF_MG42_ACTIVE;
		} else {
			gunner->s.eFlags &= ~( EF_MG42_ACTIVE | EF_FIRING );
		}
	}
	gun->mg42Gunner = NULL;
	gun->s.otherEntityNum = ENTITYNUM_NONE;
	gun->s.eFlags &= ~( EF_MG42_ACTIVE | EF_FIRING );
}

/*
================
G_Mg42PlayerActivate

+activate on a free gun from behind it (iortcw Cmd_Activate_f misc_mg42 branch).
================
*/
void G_Mg42PlayerActivate( gentity_t *gun, gentity_t *player ) {
	vec3_t fwd, toPlayer;
	playerState_t *ps;

	if ( !gun || !player || !player->client || gun->mg42Gunner || G_Mg42IsDestroyed( gun ) ) {
		return;
	}
	ps = &player->client->ps;

	// no mounting while crouched, scoped, carrying a prop or cooking a grenade
	if ( ( ps->pm_flags & PMF_DUCKED ) || ( ps->eFlags & EF_MELEE_ACTIVE ) || ps->stats[STAT_GRENADETIME] > 0 ) {
		return;
	}
	if ( ps->weapon == WP_SNIPERRIFLE || ps->weapon == WP_SNOOPERSCOPE || ps->weapon == WP_FG42SCOPE ) {
		return;
	}

	// must stand behind the gun (iortcw !infront( gun, player ))
	AngleVectors( gun->s.angles2, fwd, NULL, NULL );
	fwd[2] = 0.0f;
	VectorNormalize( fwd );
	VectorSubtract( player->r.currentOrigin, gun->r.currentOrigin, toPlayer );
	toPlayer[2] = 0.0f;
	VectorNormalize( toPlayer );
	if ( DotProduct( fwd, toPlayer ) > 0.0f ) {
		return;
	}

	if ( G_Mg42Mount( gun, player ) ) {
		// mounting a gun can be a map trigger event (baseout, dark, etc.)
		G_UseTargets( gun, player );
	}
}

/*
================
G_Mg42FireRound
================
*/
void G_Mg42FireRound( gentity_t *gun, gentity_t *gunner, float spread, int damage ) {
	vec3_t ang, fwd, muzzleOrg;

	if ( !gun || !gunner ) {
		return;
	}
	BG_EvaluateTrajectory( &gun->s.apos, level.time, ang );
	AngleVectors( ang, fwd, NULL, NULL );
	VectorMA( gun->r.currentOrigin, MG42_MUZZLE_FORWARD, fwd, muzzleOrg );

	G_FireMountedGun( gunner, muzzleOrg, ang, spread, damage, MOD_MG42 );
	G_AddEvent( gun, EV_FIRE_WEAPON_MG42, 0 );

	if ( gunner->client ) {
		G_RtcwNotifyPlayerGunshot( gunner );
	}
}

/*
================
G_Mg42Think
================
*/
static void G_Mg42Think( gentity_t *gun ) {
	gentity_t *gunner = gun->mg42Gunner;

	gun->nextthink = level.time + MG42_THINK_MS;

	if ( gunner && !G_Mg42GunnerValid( gunner ) ) {
		G_Mg42Dismount( gun );
		gunner = NULL;
	}

	if ( !gunner ) {
		G_Mg42TurnToward( gun, gun->s.angles2, MG42_IDLE_YAW_SPEED );
		return;
	}

	if ( gunner->client ) {
		vec3_t want;

		// the gun follows the gunner's aim; keep the input angles inside the fire arc
		VectorCopy( gunner->client->ps.viewangles, want );
		if ( G_Mg42ClampAngles( gun, qfalse, want ) ) {
			SetClientViewAngle( gunner, want );
		}
		VectorCopy( want, gun->mg42TargetAngles );

		if ( gunner->client->buttons & BUTTON_ATTACK ) {
			if ( G_Mg42IsDestroyed( gun ) ) {
				if ( level.time >= gun->mg42NextClickTime ) {
					G_AddEvent( gun, EV_GENERAL_SOUND, G_SoundIndex( "sound/weapons/noammo.wav" ) );
					gun->mg42NextClickTime = level.time + 500;
				}
				gun->s.eFlags &= ~EF_FIRING;
			} else {
				if ( level.time >= gun->mg42NextFireTime ) {
					G_Mg42FireRound( gun, gunner, MG42_PLAYER_SPREAD, MG42_PLAYER_DAMAGE );
					gun->mg42NextFireTime = level.time + MG42_FIRE_INTERVAL;
				}
				gun->s.eFlags |= EF_FIRING;
			}
		} else {
			gun->s.eFlags &= ~EF_FIRING;
		}
	}
	// AI gunners set mg42TargetAngles and fire from G_RtcwRunMountedGunBrain

	G_Mg42TurnToward( gun, gun->mg42TargetAngles, MG42_YAW_SPEED );
	G_Mg42HoldGunnerBehindGun( gun, gunner );
}

/*
================
G_Mg42Wreck
================
*/
static void G_Mg42Wreck( gentity_t *gun ) {
	if ( !gun || G_Mg42IsDestroyed( gun ) ) {
		return;
	}
	if ( gun->soundPos3 ) {
		G_AddEvent( gun, EV_GENERAL_SOUND, gun->soundPos3 );
	}
	gun->s.frame = MG42_FRAME_DESTROYED;
	gun->takedamage = qfalse;
	G_Mg42Dismount( gun );
}

static void G_Mg42GunDie( gentity_t *self, gentity_t *inflictor, gentity_t *attacker, int damage, int mod ) {
	(void)inflictor; (void)attacker; (void)damage; (void)mod;
	G_Mg42Wreck( self );
}

static void G_Mg42BaseDie( gentity_t *self, gentity_t *inflictor, gentity_t *attacker, int damage, int mod ) {
	(void)inflictor; (void)attacker; (void)damage; (void)mod;
	self->takedamage = qfalse;
	G_Mg42Wreck( self->mg42Gun );
}

static void G_Mg42Use( gentity_t *gun, gentity_t *other, gentity_t *activator ) {
	(void)other; (void)activator;
	G_Mg42Dismount( gun );		// iortcw mg42_use: script / trigger forces the gunner off
}

/*QUAKED misc_mg42 (1 0 0) (-16 -16 -24) (16 16 24) HIGH NOTRIPOD
harc - horizontal fire arc (each side of the rest yaw). Default is 115
varc - vertical fire arc. Default is 90
health - how much damage it can take. Default is 100
damage - per-round damage when an AI uses it (default 9)
accuracy - AI spread divisor; 0.5 makes an AI gunner half as accurate
*/
void SP_misc_mg42( gentity_t *ent ) {
	gentity_t *base;
	vec3_t spawnOrigin, org;
	float harc, varc, accuracy;

	G_SpawnFloat( "harc", "0", &harc );
	if ( harc <= 0.0f ) {
		harc = MG42_DEFAULT_HARC;
	} else if ( harc < MG42_MIN_HARC ) {
		harc = MG42_MIN_HARC;
	}
	G_SpawnFloat( "varc", "0", &varc );
	if ( varc <= 0.0f ) {
		varc = MG42_DEFAULT_VARC;
	}
	G_SpawnFloat( "accuracy", "1.0", &accuracy );
	if ( accuracy <= 0.0f ) {
		accuracy = 1.0f;
	}
	G_SpawnInt( "damage", "0", &ent->damage );
	if ( ent->health <= 0 ) {
		ent->health = MG42_DEFAULT_HEALTH;
	}

	VectorCopy( ent->s.origin, spawnOrigin );

	// the swivelling gun keeps the map entity (and its targetname for .ai "mount")
	ent->classname = "misc_mg42";
	ent->s.eType = ET_MG42;
	ent->s.modelindex = G_ModelIndex( "models/mapobjects/weapons/mg42a.md3" );
	ent->s.otherEntityNum = ENTITYNUM_NONE;
	ent->s.frame = 0;
	ent->mg42Harc = harc;
	ent->mg42Varc = varc;
	ent->mg42Accuracy = accuracy;
	ent->mg42Gunner = NULL;
	ent->soundPos3 = G_SoundIndexIfExists( "sound/weapons/mg42/mg42_death.wav" );

	VectorCopy( spawnOrigin, org );
	org[2] += MG42_GUN_Z_OFFSET;
	G_SetOrigin( ent, org );
	VectorSet( ent->r.mins, -24, -24, -8 );
	VectorSet( ent->r.maxs, 24, 24, 48 );
	ent->r.contents = CONTENTS_TRIGGER;		// +activate trace target; bullets pass through
	ent->clipmask = CONTENTS_SOLID;

	ent->s.angles[PITCH] = 0.0f;
	ent->s.angles[ROLL] = 0.0f;
	VectorCopy( ent->s.angles, ent->s.angles2 );		// rest angles / fire arc centre
	VectorCopy( ent->s.angles, ent->s.apos.trBase );
	VectorClear( ent->s.apos.trDelta );
	ent->s.apos.trType = TR_STATIONARY;
	VectorCopy( ent->s.angles, ent->r.currentAngles );
	VectorCopy( ent->s.angles, ent->mg42TargetAngles );

	ent->takedamage = qtrue;
	ent->die = G_Mg42GunDie;
	ent->use = G_Mg42Use;
	ent->think = G_Mg42Think;
	ent->nextthink = level.time + MG42_THINK_MS;
	trap_LinkEntity( ent );

	if ( !( ent->spawnflags & 2 ) ) {	// NOTRIPOD guns sit on sandbags with no base
		base = G_Spawn();
		base->classname = "misc_mg42_base";
		base->s.eType = ET_GENERAL;
		base->s.modelindex = G_ModelIndex( "models/mapobjects/weapons/mg42b.md3" );
		VectorCopy( spawnOrigin, org );
		org[2] += MG42_BASE_Z_OFFSET;
		G_SetOrigin( base, org );
		VectorSet( base->r.mins, -8, -8, -8 );
		VectorSet( base->r.maxs, 8, 8, 48 );
		base->r.contents = CONTENTS_SOLID;
		base->clipmask = CONTENTS_SOLID;
		VectorCopy( ent->s.angles, base->s.angles );
		VectorCopy( ent->s.angles, base->s.apos.trBase );
		VectorCopy( ent->s.angles, base->r.currentAngles );
		base->s.apos.trType = TR_STATIONARY;
		base->health = ent->health;
		base->takedamage = qtrue;
		base->die = G_Mg42BaseDie;
		base->mg42Gun = ent;
		trap_LinkEntity( base );
	}
}
