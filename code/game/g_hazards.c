/*
 * RTCW environmental hazards. Shared damage/effect paths keep these usable
 * with either game's weapons without changing ordinary Quake III entities.
 * Based on iortcw SP g_props.c, g_mover.c and g_target.c (GPL v2 or later).
 */
#include "g_local.h"

#define MAX_RTCW_ACTIVE_LEAKS 32
#define MAX_RTCW_SOURCE_LEAKS 4
#define RTCW_LEAK_HIT_INTERVAL 100

static void G_LeakThink( gentity_t *self ) {
	gentity_t *event;
	if ( level.time >= self->timestamp ||
		( self->parent && ( !self->parent->inuse || !self->parent->takedamage ) ) ) {
		G_FreeEntity( self );
		return;
	}
	event = G_TempEntity( self->r.currentOrigin, EV_RTCW_LEAK );
	event->s.generic1 = self->count;
	event->s.time = self->count2;
	VectorCopy( self->movedir, event->s.origin2 );
	self->nextthink = level.time + 100;
}

static qboolean G_StartLeak( gentity_t *source, vec3_t point, vec3_t direction,
	int type, int pressure, int duration ) {
	gentity_t *leak, *existing;
	int activeCount = 0, sourceCount = 0;
	vec3_t normal, start, end;
	trace_t tr;
	if ( !point || !direction || duration <= 0 ) {
		return qfalse;
	}
	// Every stream owns a thinker and short-lived snapshot events. Limit their
	// combined entity cost even when automatic weapons hit several brush faces.
	if ( level.time < source->pain_debounce_time ) {
		return qfalse;
	}
	existing = NULL;
	while ( ( existing = G_Find( existing, FOFS( classname ), "rtcw_leak" ) ) != NULL ) {
		if ( existing->timestamp <= level.time || !existing->parent ||
			!existing->parent->inuse || !existing->parent->takedamage ) {
			continue;
		}
		activeCount++;
		if ( existing->parent == source ) sourceCount++;
	}
	if ( activeCount >= MAX_RTCW_ACTIVE_LEAKS || sourceCount >= MAX_RTCW_SOURCE_LEAKS ) {
		return qfalse;
	}
	VectorCopy( direction, normal );
	if ( VectorNormalize( normal ) == 0 ) {
		return qfalse;
	}
	/* G_Damage supplies the incoming ray, not the surface normal. Recover
	 * the plane locally so oblique shots still leak out of the hit face. */
	VectorMA( point, -8, normal, start );
	VectorMA( point, 8, normal, end );
	trap_Trace( &tr, start, NULL, NULL, end, ENTITYNUM_NONE, MASK_SHOT );
	if ( !tr.startsolid && tr.fraction < 1 && tr.entityNum == source->s.number ) {
		VectorCopy( tr.plane.normal, normal );
		VectorMA( tr.endpos, 2, normal, start );
	} else {
		VectorScale( normal, -1, normal );
		VectorMA( point, 2, normal, start );
	}
	leak = G_Spawn();
	leak->classname = "rtcw_leak";
	leak->parent = source;
	leak->r.svFlags = SVF_NOCLIENT;
	G_SetOrigin( leak, start );
	VectorCopy( normal, leak->movedir );
	leak->count = type;
	leak->count2 = pressure;
	leak->timestamp = level.time + duration;
	leak->think = G_LeakThink;
	source->pain_debounce_time = level.time + RTCW_LEAK_HIT_INTERVAL;
	G_LeakThink( leak );
	return qtrue;
}

qboolean G_RtcwHazardDamage( gentity_t *self, vec3_t point, vec3_t direction,
	int damage, int dflags ) {
	if ( !self->classname ) {
		return qfalse;
	}
	if ( !Q_stricmp( self->classname, "func_leaky" ) ) {
		/* The original brush is indestructible; explosions do not puncture
		 * it without an actual impact point. Each direct hit consumes a hole. */
		if ( self->count2 > 0 && point && direction && !( dflags & DAMAGE_RADIUS ) ) {
			if ( G_StartLeak( self, point, direction, self->count, (int)self->speed, self->duration ) ) {
				self->count2--;
			}
		}
		return qtrue;
	}
	if ( !Q_stricmp( self->classname, "props_flamebarrel" ) &&
		( self->spawnflags & 4 ) && self->takedamage && self->health > damage &&
		self->count2 < 5 && point && direction && !( dflags & DAMAGE_RADIUS ) ) {
		if ( G_StartLeak( self, point, direction, 1, 30, 5000 ) ) {
			self->count2++;
		}
	}
	return qfalse;
}

void SP_func_leaky( gentity_t *self ) {
	float seconds;
	trap_SetBrushModel( self, self->model );
	self->s.eType = ET_MOVER;
	self->isProp = qtrue;
	self->nopickup = qtrue;
	self->takedamage = qtrue;
	self->health = 1000000;
	if ( self->model2 ) {
		self->s.modelindex2 = G_ModelIndex( self->model2 );
	}
	G_SetOrigin( self, self->s.origin );
	G_SpawnInt( "type", "0", &self->count );
	if ( !self->count ) {
		G_SpawnInt( "leaktype", "3", &self->count );
	}
	G_SpawnFloat( "leakpressure", self->count == 3 ? "100" : "30", &self->speed );
	if ( self->speed < 0 ) self->speed = 0;
	if ( self->speed > 1000 ) self->speed = 1000;
	G_SpawnFloat( "leaktime", "10", &seconds );
	if ( seconds < 0 ) seconds = 0;
	if ( seconds > 120 ) seconds = 120;
	self->duration = (int)( seconds * 1000 );
	G_SpawnInt( "leakcount", "10", &self->count2 );
	if ( self->count2 < 0 ) self->count2 = 0;
	if ( self->count2 > 32 ) self->count2 = 32;
	trap_LinkEntity( self );
}

static void G_BarrelThink( gentity_t *self ) {
	if ( self->s.frame < 14 ) {
		self->s.frame++;
	}
	if ( ( self->spawnflags & 1 ) && level.time >= self->pain_debounce_time ) {
		gentity_t *event;
		vec3_t origin;
		VectorCopy( self->r.currentOrigin, origin );
		origin[2] += 24;
		event = G_TempEntity( origin, EV_SMOKE );
		VectorCopy( origin, event->s.origin );
		event->s.time = 3000;
		event->s.time2 = 500;
		event->s.generic1 = 3;
		VectorSet( event->s.angles2, 8, 64, 50 );
		self->pain_debounce_time = level.time + 200;
	}
	if ( level.time >= self->timestamp ) {
		G_FreeEntity( self );
		return;
	}
	self->nextthink = level.time + 50;
}

static void G_BarrelDie( gentity_t *self, gentity_t *inflictor,
	gentity_t *attacker, int damage, int mod ) {
	gentity_t *event;
	vec3_t origin, direction;
	if ( !self->takedamage ) return;
	self->takedamage = qfalse;
	self->die = NULL;
	self->use = NULL;
	self->r.contents = 0;
	self->clipmask = 0;
	self->s.solid = 0;
	VectorCopy( self->r.currentOrigin, origin );
	origin[2] += 20;
	AngleVectors( self->r.currentAngles, direction, NULL, NULL );
	direction[2] = 1;
	VectorNormalize( direction );
	event = G_TempEntity( origin, EV_RTCW_BARREL );
	event->s.eventParm = DirToByte( direction );
	event->s.generic1 = ( self->spawnflags & 2 ) ? 0 : 1;
	event = G_TempEntity( origin, EV_SHARD );
	event->s.eventParm = DirToByte( direction );
	event->s.time2 = 2;
	event->s.frame = self->count;
	trap_LinkEntity( self );
	/* Disable damage before radius damage so neighboring barrels can chain
	 * without re-entering this barrel's die callback. */
	G_RadiusDamage( origin, attacker ? attacker : self, self->splashDamage,
		self->splashRadius, self, MOD_GRENADE_SPLASH );
	G_UseTargets( self, attacker ? attacker : inflictor );
	if ( !self->inuse ) return;
	self->think = G_BarrelThink;
	self->timestamp = level.time + 25000;
	self->nextthink = level.time + 50;
}

static void G_BarrelUse( gentity_t *self, gentity_t *other, gentity_t *activator ) {
	G_BarrelDie( self, other, activator, self->health, MOD_GRENADE_SPLASH );
}

void SP_Props_Flamebarrel( gentity_t *self ) {
	self->s.modelindex = G_ModelIndex( ( self->spawnflags & 4 ) ?
		"models/furniture/barrel/barrel_c.md3" : ( self->spawnflags & 1 ) ?
		"models/furniture/barrel/barrel_d.md3" : "models/furniture/barrel/barrel_b.md3" );
	self->s.eType = ET_MOVER;
	self->isProp = qtrue;
	self->nopickup = qtrue;
	self->r.contents = CONTENTS_SOLID;
	self->clipmask = MASK_SOLID;
	VectorSet( self->r.mins, -13, -13, 0 );
	VectorSet( self->r.maxs, 13, 13, 36 );
	G_SetOrigin( self, self->s.origin );
	G_SetAngle( self, self->s.angles );
	G_SpawnInt( "health", "20", &self->health );
	if ( self->health < 1 ) self->health = 20;
	G_SpawnInt( "mass", "10", &self->count );
	if ( self->count < 1 ) self->count = 1;
	if ( self->count > 20 ) self->count = 20;
	G_SpawnInt( "dmg", "100", &self->splashDamage );
	self->splashRadius = 150;
	self->takedamage = qtrue;
	self->die = G_BarrelDie;
	self->use = G_BarrelUse;
	trap_LinkEntity( self );
}

static void G_RumbleStop( gentity_t *self ) {
	self->active = qfalse;
	self->spawnflags |= 1;
	self->nextthink = 0;
	self->s.loopSound = 0;
	if ( self->soundPos2 ) G_AddEvent( self, EV_GENERAL_SOUND, self->soundPos2 );
}

static void G_RumbleThink( gentity_t *self ) {
	float scale = 1;
	int elapsed = level.time - self->timestamp;
	gentity_t *event;
	if ( elapsed >= self->duration ) {
		G_RumbleStop( self );
		return;
	}
	if ( self->start_size > 0 && elapsed < self->start_size ) {
		scale = (float)elapsed / self->start_size;
	}
	if ( self->end_size > 0 && self->duration - elapsed < self->end_size ) {
		float down = (float)( self->duration - elapsed ) / self->end_size;
		if ( down < scale ) scale = down;
	}
	event = G_TempEntity( self->r.currentOrigin, EV_RTCW_RUMBLE );
	event->r.svFlags |= SVF_BROADCAST;
	event->s.angles2[0] = self->delay * scale / 24.0f;
	self->s.loopSound = self->soundLoop;
	self->nextthink = level.time + 100;
}

static void G_RumbleUse( gentity_t *self, gentity_t *other, gentity_t *activator ) {
	if ( self->active ) {
		G_RumbleStop( self );
		return;
	}
	self->active = qtrue;
	self->spawnflags &= ~1;
	self->timestamp = level.time;
	if ( self->soundPos1 ) G_AddEvent( self, EV_GENERAL_SOUND, self->soundPos1 );
	self->think = G_RumbleThink;
	G_RumbleThink( self );
}

void SP_target_rumble( gentity_t *self ) {
	char *sound;
	float seconds, pitch, yaw;
	G_SpawnFloat( "pitch", "5", &pitch );
	G_SpawnFloat( "yaw", "5", &yaw );
	/* The shared camera shaker moves all axes. Preserve either authored
	 * strength rather than ignoring yaw-only earthquakes. */
	self->delay = MAX( fabs( pitch ), fabs( yaw ) );
	if ( self->delay > 10 ) self->delay = 10;
	G_SpawnFloat( "rampup", "1", &seconds );
	self->start_size = (int)( MAX( 0, seconds ) * 1000 );
	G_SpawnFloat( "rampdown", "1", &seconds );
	self->end_size = (int)( MAX( 0, seconds ) * 1000 );
	if ( !G_SpawnFloat( "duration", "2", &seconds ) && self->wait > 0 ) seconds = self->wait;
	self->duration = (int)( MAX( 0.1f, seconds ) * 1000 );
	if ( G_SpawnString( "noise", "", &sound ) && sound[0] ) self->soundLoop = G_SoundIndex( sound );
	if ( G_SpawnString( "startnoise", "", &sound ) && sound[0] ) self->soundPos1 = G_SoundIndex( sound );
	if ( G_SpawnString( "endnoise", "", &sound ) && sound[0] ) self->soundPos2 = G_SoundIndex( sound );
	G_SetOrigin( self, self->s.origin );
	self->s.eType = ET_GENERAL;
	self->r.svFlags |= SVF_BROADCAST;
	self->use = G_RumbleUse;
	trap_LinkEntity( self );
	if ( !( self->spawnflags & 1 ) ) G_RumbleUse( self, NULL, NULL );
}
