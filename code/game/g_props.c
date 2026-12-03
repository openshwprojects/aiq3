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
//
// g_props.c -- RTCW interactive furniture, statues, decorations, and alarm boxes

#include "g_local.h"

static void G_ApplyEntityConstantLight( gentity_t *ent ) {
	float light;
	vec3_t color;
	qboolean lightSet, colorSet;

	lightSet = G_SpawnFloat( "light", "100", &light );
	colorSet = G_SpawnVector( "color", "1 1 1", color );
	if ( lightSet || colorSet ) {
		int r = (int)( color[0] * 255.0f );
		int g = (int)( color[1] * 255.0f );
		int b = (int)( color[2] * 255.0f );
		int i = (int)( light * 0.25f );

		if ( r > 255 ) r = 255;
		if ( g > 255 ) g = 255;
		if ( b > 255 ) b = 255;
		if ( i > 255 ) i = 255;
		ent->s.constantLight = r | ( g << 8 ) | ( b << 16 ) | ( i << 24 );
	}
}

/*
===============================================================================

SHARDS & CHAIRS (props_chair_hiback, props_chair_side, props_chair, props_chair_chat*)

===============================================================================
*/

enum {
	SHARD_GLASS = 0,
	SHARD_WOOD = 1,
	SHARD_METAL = 2,
	SHARD_CERAMIC = 3,
	SHARD_RUBBLE = 4
};

static int snd_boardbreak;
static int snd_glassbreak;
static int snd_metalbreak;
static int snd_ceramicbreak;
static int snd_chaircreak;
static int snd_chairmetalbreak;
static int snd_chairthrow;
static int snd_chairhitground;

static void G_SpawnPropShard( gentity_t *ent, gentity_t *inflictor, int quantity, int type ) {
	gentity_t *sfx;
	vec3_t dir, start;

	if ( quantity <= 0 ) {
		return;
	}

	VectorCopy( ent->r.currentOrigin, start );
	if ( inflictor ) {
		VectorSubtract( ent->r.currentOrigin, inflictor->r.currentOrigin, dir );
		VectorNormalize( dir );
	} else {
		VectorSet( dir, 0.0f, 0.0f, 1.0f );
	}

	if ( type < SHARD_RUBBLE ) {
		start[2] += 32.0f;
	}

	sfx = G_TempEntity( start, EV_SHARD );
	sfx->s.eventParm = DirToByte( dir );
	sfx->s.time2 = type;
	sfx->s.frame = quantity;
}

static void Prop_Check_Ground( gentity_t *self ) {
	vec3_t start, end;
	trace_t tr;

	VectorCopy( self->r.currentOrigin, start );
	VectorCopy( self->r.currentOrigin, end );
	end[2] -= 4.0f;

	trap_Trace( &tr, start, self->r.mins, self->r.maxs, end, self->s.number, MASK_SHOT );
	if ( tr.fraction == 1.0f ) {
		self->s.groundEntityNum = ENTITYNUM_NONE;
	} else {
		self->s.groundEntityNum = tr.entityNum;
	}
}

static qboolean Prop_Touch( gentity_t *self, gentity_t *other, vec3_t v ) {
	vec3_t forward, dest, angle, start, end, mins, maxs;
	trace_t tr;

	if ( !other || !other->client ) {
		return qfalse;
	}

	vectoangles( v, angle );
	angle[0] = 0.0f;
	AngleVectors( angle, forward, NULL, NULL );
	VectorScale( forward, 128.0f, dest );
	VectorMA( self->r.currentOrigin, 32.0f, forward, end );

	VectorCopy( self->r.currentOrigin, start );
	end[2] += 8.0f;
	start[2] += 8.0f;

	VectorCopy( self->r.mins, mins );
	VectorCopy( self->r.maxs, maxs );
	mins[2] += 1.0f;

	trap_Trace( &tr, start, mins, maxs, end, self->s.number, MASK_SHOT );
	if ( tr.fraction != 1.0f ) {
		return qfalse;
	}

	VectorCopy( dest, self->s.pos.trDelta );
	VectorCopy( self->r.currentOrigin, self->s.pos.trBase );
	self->s.pos.trDuration = level.time + 100;
	self->s.pos.trTime = level.time;
	self->s.pos.trType = TR_LINEAR;
	self->physicsObject = qtrue;

	return qtrue;
}

static void Props_Chair_Think( gentity_t *self );
static void Props_Chair_Touch( gentity_t *self, gentity_t *other, trace_t *trace );
static void Props_Chair_Die( gentity_t *ent, gentity_t *inflictor, gentity_t *attacker, int damage, int mod );

static void Props_ClearOwnerMelee( gentity_t *self ) {
	if ( self->r.ownerNum >= 0 && self->r.ownerNum < MAX_CLIENTS ) {
		gentity_t *owner = &g_entities[self->r.ownerNum];
		if ( owner->inuse && owner->melee == self ) {
			owner->melee = NULL;
			owner->active = qfalse;
			if ( owner->client ) {
				owner->client->ps.eFlags &= ~EF_MELEE_ACTIVE;
			}
		}
	}
}

static void Just_Got_Thrown( gentity_t *self ) {
	float len = 0.0f;
	vec3_t vec;
	gentity_t *owner = ( self->r.ownerNum >= 0 && self->r.ownerNum < MAX_CLIENTS )
		? &g_entities[self->r.ownerNum] : NULL;

	if ( self->s.groundEntityNum == ENTITYNUM_NONE ) {
		vec3_t vel, ahead;
		trace_t tr;

		BG_EvaluateTrajectoryDelta( &self->s.pos, level.time, vel );
		VectorMA( self->r.currentOrigin, 0.06f, vel, ahead );
		trap_Trace( &tr, self->r.currentOrigin, self->r.mins, self->r.maxs, ahead, self->s.number, MASK_SHOT );
		if ( tr.fraction < 1.0f && tr.entityNum < ENTITYNUM_WORLD ) {
			gentity_t *hitEnt = &g_entities[tr.entityNum];
			if ( hitEnt != owner && hitEnt->takedamage ) {
				G_Damage( hitEnt, self, owner ? owner : self, vel, self->r.currentOrigin,
					self->count2 ? 15 : 8, 0, MOD_CRUSH );
				if ( snd_chairhitground ) {
					G_AddEvent( self, EV_GENERAL_SOUND, snd_chairhitground );
				}
				self->r.ownerNum = ENTITYNUM_NONE;
				Props_Chair_Die( self, self, owner, 10, MOD_CRUSH );
				return;
			}
		}

		// Power-hurled chair (+attack) shatters immediately upon slamming into a wall
		if ( self->count2 && self->s.pos.trTime > self->timestamp ) {
			if ( snd_chairhitground ) {
				G_AddEvent( self, EV_GENERAL_SOUND, snd_chairhitground );
			}
			self->r.ownerNum = ENTITYNUM_NONE;
			Props_Chair_Die( self, self, owner, 10, MOD_CRUSH );
			return;
		}

		self->nextthink = level.time + FRAMETIME;
		return;
	}

	if ( snd_chairhitground ) {
		G_AddEvent( self, EV_GENERAL_SOUND, snd_chairhitground );
	}

	VectorSubtract( self->r.currentOrigin, self->s.origin2, vec );
	len = VectorLength( vec );

	self->think = Props_Chair_Think;
	self->touch = Props_Chair_Touch;
	self->die = Props_Chair_Die;
	self->s.eType = ET_MOVER;
	self->s.frame = 0;
	self->s.generic1 = 0;
	self->physicsObject = qfalse;
	self->r.svFlags &= ~SVF_BROADCAST;
	self->r.ownerNum = ENTITYNUM_NONE;
	self->nextthink = level.time + FRAMETIME;
	trap_LinkEntity( self );

	if ( self->count2 || len > 256.0f ) {
		self->count2 = 0;
		Props_Chair_Die( self, self, owner, 10, MOD_CRUSH );
	}
}

static void Props_Activated( gentity_t *self ) {
	vec3_t angles;
	gentity_t *owner;

	if ( self->r.ownerNum < 0 || self->r.ownerNum >= MAX_CLIENTS ) {
		self->active = qfalse;
		return;
	}

	owner = &g_entities[self->r.ownerNum];
	if ( !owner->inuse || !owner->client || owner->health <= 0 || !owner->active || owner->melee != self ) {
		Props_ClearOwnerMelee( self );
		self->active = qfalse;
		self->s.eType = ET_MOVER;
		self->s.frame = 0;
		self->s.generic1 = 0;
		self->r.contents = CONTENTS_SOLID;
		self->clipmask = CONTENTS_SOLID;
		self->r.svFlags &= ~SVF_BROADCAST;
		self->r.ownerNum = ENTITYNUM_NONE;
		self->nextthink = level.time + FRAMETIME;
		trap_LinkEntity( self );
		return;
	}

	self->nextthink = level.time + FRAMETIME;

	if ( !Q_stricmp( self->classname, "props_chair" ) ) {
		self->s.frame = 28;
		self->s.generic1 = 1;
	} else {
		self->s.frame = 23;
		self->s.generic1 = 1;
	}

	trap_UnlinkEntity( self );

	self->physicsObject = qfalse;
	self->r.contents = 0;
	self->clipmask = 0;
	self->r.svFlags |= SVF_BROADCAST;

	VectorCopy( owner->client->ps.viewangles, angles );
	angles[PITCH] = 0.0f;
	angles[ROLL] = 0.0f;
	G_SetAngle( self, angles );

	VectorCopy( owner->r.currentOrigin, self->r.currentOrigin );
	VectorCopy( owner->r.currentOrigin, self->s.pos.trBase );
	self->s.pos.trType = TR_STATIONARY;

	self->s.eType = ET_PROP;
	self->s.otherEntityNum = owner->s.number + 1;

	trap_LinkEntity( self );
}

qboolean G_ThrowChair( gentity_t *ent, vec3_t dir, qboolean force ) {
	trace_t trace;
	vec3_t start, end, launchOrg, velocity, propAng;
	qboolean canThrow = qtrue;
	gentity_t *chair;
	gentity_t *prop;
	qboolean powerThrow;

	if ( !ent || !ent->client || !ent->active || !ent->melee ) {
		return qfalse;
	}

	chair = ent->melee;
	powerThrow = ( chair->count2 != 0 ) ? qtrue : qfalse;

	VectorCopy( ent->r.currentOrigin, start );
	start[2] += 18.0f;
	VectorMA( start, 22.0f, dir, end );

	trap_Trace( &trace, start, chair->r.mins, chair->r.maxs, end, ent->s.number, MASK_SOLID );
	if ( trace.startsolid || trace.fraction < 1.0f ) {
		canThrow = qfalse;
	}

	if ( !canThrow && !force ) {
		return qfalse;
	}

	ent->melee = NULL;
	ent->active = qfalse;
	ent->client->ps.eFlags &= ~EF_MELEE_ACTIVE;

	if ( snd_chairthrow ) {
		G_AddEvent( ent, EV_GENERAL_SOUND, snd_chairthrow );
	}

	if ( canThrow ) {
		VectorCopy( end, launchOrg );
	} else {
		VectorCopy( start, launchOrg );
	}

	// Point-blank power hurl directly into a wall/door shatters immediately against it
	if ( powerThrow && !canThrow ) {
		VectorCopy( launchOrg, chair->r.currentOrigin );
		VectorCopy( launchOrg, chair->s.pos.trBase );
		chair->active = qfalse;
		chair->r.svFlags &= ~SVF_BROADCAST;
		chair->r.ownerNum = ENTITYNUM_NONE;
		if ( snd_chairhitground ) {
			G_AddEvent( chair, EV_GENERAL_SOUND, snd_chairhitground );
		}
		if ( trace.entityNum < ENTITYNUM_WORLD && g_entities[trace.entityNum].takedamage ) {
			G_Damage( &g_entities[trace.entityNum], chair, ent, dir, trace.endpos, 15, 0, MOD_CRUSH );
		}
		Props_Chair_Die( chair, chair, ent, 10, MOD_CRUSH );
		return qtrue;
	}

	AngleVectors( ent->client->ps.viewangles, velocity, NULL, NULL );
	if ( powerThrow ) {
		VectorScale( velocity, 460.0f, velocity );
		velocity[2] += 115.0f;
	} else {
		VectorScale( velocity, 250.0f, velocity );
		velocity[2] += 100.0f + crandom() * 20.0f;
	}

	prop = G_Spawn();
	prop->s.modelindex = chair->s.modelindex;
	prop->s.eType = ET_GENERAL;
	prop->s.frame = 0;
	prop->s.generic1 = 0;
	G_SetOrigin( prop, launchOrg );

	VectorCopy( ent->client->ps.viewangles, propAng );
	propAng[PITCH] = 0.0f;
	propAng[ROLL] = 0.0f;
	G_SetAngle( prop, propAng );

	prop->clipmask = MASK_SHOT;
	prop->r.contents = CONTENTS_SOLID;
	prop->isProp = qtrue;
	VectorSet( prop->r.mins, -12, -12, 0 );
	VectorSet( prop->r.maxs, 12, 12, 48 );

	prop->physicsObject = qtrue;
	prop->physicsBounce = 0.2f;
	VectorCopy( launchOrg, prop->s.pos.trBase );
	VectorCopy( velocity, prop->s.pos.trDelta );
	prop->s.pos.trType = TR_GRAVITY;
	prop->s.pos.trTime = level.time;
	prop->timestamp = level.time;

	prop->active = qfalse;
	prop->health = chair->health;
	prop->duration = chair->duration;
	prop->count = chair->count;
	prop->count2 = powerThrow ? 1 : 0;
	prop->wait = chair->wait;
	prop->classname = chair->classname;
	prop->target = chair->target;
	prop->takedamage = qtrue;
	prop->s.groundEntityNum = ENTITYNUM_NONE;
	VectorCopy( launchOrg, prop->s.origin2 );

	prop->think = Just_Got_Thrown;
	prop->nextthink = level.time + FRAMETIME;
	prop->die = Props_Chair_Die;
	prop->r.ownerNum = ent->s.number;
	prop->s.otherEntityNum = ENTITYNUM_WORLD;

	trap_LinkEntity( prop );
	G_FreeEntity( chair );
	return qtrue;
}

static void Props_Chair_FallThink( gentity_t *self ) {
	Prop_Check_Ground( self );
	if ( self->s.groundEntityNum == ENTITYNUM_NONE ) {
		self->nextthink = level.time + FRAMETIME;
		return;
	}

	self->s.pos.trType = TR_STATIONARY;
	self->s.pos.trTime = level.time;
	self->s.pos.trDuration = 0;
	VectorCopy( self->r.currentOrigin, self->s.pos.trBase );
	VectorClear( self->s.pos.trDelta );

	self->think = Props_Chair_Think;
	self->touch = Props_Chair_Touch;
	self->die = Props_Chair_Die;
	self->nextthink = level.time + FRAMETIME;
	trap_LinkEntity( self );
}

static void Props_Chair_Think( gentity_t *self ) {
	trace_t tr;

	if ( self->active ) {
		Props_Activated( self );
		return;
	}

	trap_UnlinkEntity( self );

	BG_EvaluateTrajectory( &self->s.pos, level.time, self->s.pos.trBase );

	if ( level.time > self->s.pos.trDuration ) {
		VectorClear( self->s.pos.trDelta );
		self->s.pos.trDuration = 0;
		self->s.pos.trType = TR_STATIONARY;
	} else {
		vec3_t mins, maxs;

		VectorCopy( self->r.mins, mins );
		VectorCopy( self->r.maxs, maxs );
		mins[2] += 1.0f;

		trap_Trace( &tr, self->r.currentOrigin, mins, maxs, self->s.pos.trBase, self->s.number, MASK_SHOT );
		if ( tr.fraction == 1.0f ) {
			VectorCopy( self->s.pos.trBase, self->r.currentOrigin );
		} else {
			VectorCopy( self->r.currentOrigin, self->s.pos.trBase );
			VectorClear( self->s.pos.trDelta );
			self->s.pos.trDuration = 0;
			self->s.pos.trType = TR_STATIONARY;
		}
	}

	if ( self->s.groundEntityNum == ENTITYNUM_NONE ) {
		self->physicsObject = qtrue;
		self->physicsBounce = 0.2f;
		self->s.pos.trDelta[2] -= 200.0f;
		self->s.pos.trType = TR_GRAVITY;
		self->s.pos.trTime = level.time;
		self->active = qfalse;
		self->think = Props_Chair_FallThink;
		self->nextthink = level.time + 50;
		trap_LinkEntity( self );
		return;
	}

	Prop_Check_Ground( self );
	self->nextthink = level.time + 50;
	trap_LinkEntity( self );
}

static void Props_Chair_Touch( gentity_t *self, gentity_t *other, trace_t *trace ) {
	vec3_t v;
	qboolean has_moved;

	if ( !other || !other->client ) {
		return;
	}
	if ( other->r.currentOrigin[2] > ( self->r.currentOrigin[2] + 25.0f ) ) {
		return;
	}
	if ( self->active ) {
		return;
	}

	VectorSubtract( self->r.currentOrigin, other->r.currentOrigin, v );
	has_moved = Prop_Touch( self, other, v );
	Prop_Check_Ground( self );

	if ( has_moved && level.time > self->random && snd_chaircreak ) {
		G_AddEvent( self, EV_GENERAL_SOUND, snd_chaircreak );
		self->random = level.time + 1000 + ( rand() % 200 );
	}
}

static void Props_Chair_Animate( gentity_t *ent ) {
	int maxFrame = 20;

	ent->touch = NULL;

	if ( !Q_stricmp( ent->classname, "props_chair" ) ) {
		maxFrame = 27;
	}

	if ( ent->s.frame >= maxFrame ) {
		ent->s.frame = maxFrame;
		G_UseTargets( ent, ent->activator );
		ent->think = G_FreeEntity;
		ent->nextthink = level.time + 2000;
		ent->s.time = level.time;
		ent->s.time2 = level.time + 2000;
		return;
	}

	ent->s.frame++;
	ent->nextthink = level.time + ( FRAMETIME / 2 );
}

static void Props_Chair_Die( gentity_t *ent, gentity_t *inflictor, gentity_t *attacker, int damage, int mod ) {
	int deathSound = 0;

	if ( ent->active ) {
		Props_ClearOwnerMelee( ent );
		ent->active = qfalse;
	}
	ent->r.svFlags &= ~SVF_BROADCAST;
	ent->s.frame = 0;
	ent->s.generic1 = 0;
	ent->physicsObject = qfalse;

	ent->takedamage = qfalse;
	ent->touch = NULL;
	ent->activator = attacker ? attacker : inflictor;

	ent->think = Props_Chair_Animate;
	ent->nextthink = level.time + ( FRAMETIME / 2 );
	ent->health = ent->duration;
	ent->delay = (float)damage;

	G_SpawnPropShard( ent, inflictor, (int)ent->wait, ent->count );

	switch ( ent->count ) {
	case SHARD_WOOD:
		deathSound = snd_boardbreak;
		break;
	case SHARD_GLASS:
		deathSound = snd_glassbreak;
		break;
	case SHARD_METAL:
		deathSound = ( !Q_stricmp( ent->classname, "props_chair" ) && snd_chairmetalbreak )
			? snd_chairmetalbreak : snd_metalbreak;
		break;
	case SHARD_CERAMIC:
		deathSound = snd_ceramicbreak;
		break;
	default:
		break;
	}

	if ( deathSound ) {
		G_AddEvent( ent, EV_GENERAL_SOUND, deathSound );
	}

	trap_UnlinkEntity( ent );
	ent->clipmask = 0;
	ent->r.contents = 0;
	ent->s.eType = ET_GENERAL;
	ent->s.pos.trType = TR_STATIONARY;
	VectorCopy( ent->r.currentOrigin, ent->s.pos.trBase );
	VectorClear( ent->s.pos.trDelta );
	trap_LinkEntity( ent );
}

static void SP_Props_GenericChair( gentity_t *ent, const char *defaultModel, int defaultShardType ) {
	trace_t tr;
	vec3_t dest;
	int mass, shard;

	if ( !ent->model || !ent->model[0] ) {
		ent->model = (char *)defaultModel;
	}
	ent->s.modelindex = G_ModelIndex( ent->model );
	ent->s.eType = ET_MOVER;
	ent->isProp = qtrue;
	ent->clipmask = CONTENTS_SOLID;
	ent->r.contents = CONTENTS_SOLID;

	if ( G_SpawnInt( "mass", "5", &mass ) ) {
		ent->wait = (float)mass;
	} else if ( !ent->wait ) {
		ent->wait = 5.0f;
	}

	if ( G_SpawnInt( "shard", "-1", &shard ) && shard >= 0 ) {
		ent->count = shard;
	} else {
		ent->count = defaultShardType;
	}

	VectorSet( ent->r.mins, -12, -12, 0 );
	VectorSet( ent->r.maxs, 12, 12, 48 );

	// Drop onto floor if placed slightly above ground
	VectorSet( dest, ent->s.origin[0], ent->s.origin[1], ent->s.origin[2] - 128.0f );
	trap_Trace( &tr, ent->s.origin, ent->r.mins, ent->r.maxs, dest, ent->s.number, MASK_SOLID );
	if ( !tr.startsolid && tr.fraction < 1.0f ) {
		G_SetOrigin( ent, tr.endpos );
		ent->s.groundEntityNum = tr.entityNum;
	} else {
		G_SetOrigin( ent, ent->s.origin );
		ent->s.groundEntityNum = 0;
	}
	G_SetAngle( ent, ent->s.angles );

	if ( !ent->health ) {
		ent->health = 10;
	}
	ent->duration = ent->health;
	ent->takedamage = qtrue;
	ent->think = Props_Chair_Think;
	ent->nextthink = level.time + FRAMETIME;
	ent->touch = Props_Chair_Touch;
	ent->die = Props_Chair_Die;

	snd_boardbreak = G_SoundIndexIfExists( "sound/world/boardbreak.wav" );
	snd_glassbreak = G_SoundIndexIfExists( "sound/world/glassbreak.wav" );
	snd_metalbreak = G_SoundIndexIfExists( "sound/world/metalbreak.wav" );
	snd_ceramicbreak = G_SoundIndexIfExists( "sound/world/ceramicbreak.wav" );
	snd_chaircreak = G_SoundIndexIfExists( "sound/world/chaircreak.wav" );
	snd_chairmetalbreak = G_SoundIndexIfExists( "sound/world/metal_chair_break.wav" );
	snd_chairthrow = G_SoundIndexIfExists( "sound/props/throw/chairthudgrunt.wav" );
	snd_chairhitground = G_SoundIndexIfExists( "sound/props/chair/chairthud.wav" );

	trap_LinkEntity( ent );
}

void SP_Props_Chair( gentity_t *ent ) {
	SP_Props_GenericChair( ent, "models/furniture/chair/chair_office3.md3", SHARD_METAL );
}

void SP_Props_ChairHiback( gentity_t *ent ) {
	SP_Props_GenericChair( ent, "models/furniture/chair/hiback5.md3", SHARD_WOOD );
}

void SP_Props_ChairSide( gentity_t *ent ) {
	SP_Props_GenericChair( ent, "models/furniture/chair/sidechair3.md3", SHARD_WOOD );
}

void SP_Props_ChairChat( gentity_t *ent ) {
	SP_Props_GenericChair( ent, "models/furniture/chair/chair_chat.md3", SHARD_WOOD );
}

void SP_Props_ChairChatArm( gentity_t *ent ) {
	SP_Props_GenericChair( ent, "models/furniture/chair/chair_chatarm.md3", SHARD_WOOD );
}

/*
===============================================================================

STATUES / SUITS OF KNIGHT ARMOR (props_statue)

===============================================================================
*/

static void Props_Statue_Animate( gentity_t *ent ) {
	ent->s.frame++;
	if ( ent->s.frame >= ent->count2 ) {
		ent->s.frame = ent->count2;
		ent->think = NULL;
		ent->nextthink = 0;
		return;
	}
	ent->nextthink = level.time + 50;
}

static void Props_Statue_Die( gentity_t *ent, gentity_t *inflictor, gentity_t *attacker, int damage, int mod ) {
	ent->takedamage = qfalse;
	ent->touch = NULL;
	if ( !( ent->spawnflags & 8 ) ) {
		ent->clipmask = 0;
		ent->r.contents = 0;
		ent->s.eType = ET_GENERAL;
		trap_LinkEntity( ent );
	}
	if ( ent->noise_index ) {
		G_AddEvent( ent, EV_GENERAL_SOUND, ent->noise_index );
	}
	G_UseTargets( ent, attacker ? attacker : inflictor );

	if ( ent->spawnflags & 2 ) {
		G_SpawnPropShard( ent, inflictor, ent->count ? ent->count : 5, ent->key );
	}

	if ( ( ent->spawnflags & 4 ) && ent->count2 > 0 ) {
		ent->think = Props_Statue_Animate;
		ent->nextthink = level.time + 50;
		return;
	}
	trap_UnlinkEntity( ent );
	G_FreeEntity( ent );
}

static void Props_Statue_Touch( gentity_t *self, gentity_t *other, trace_t *trace ) {
	if ( !other || !other->client ) {
		return;
	}
	Props_Statue_Die( self, other, other, 9999, MOD_CRUSH );
}

void SP_props_statue( gentity_t *ent ) {
	char *sound;
	char *type;
	char *high;
	char *wide;
	char *frames;
	float height, width;

	if ( ent->model2 && ent->model2[0] ) {
		ent->s.modelindex = G_ModelIndex( ent->model2 );
	}
	if ( G_SpawnString( "noise", "", &sound ) && sound[0] ) {
		ent->noise_index = G_SoundIndexIfExists( sound );
	}
	G_ApplyEntityConstantLight( ent );

	G_SpawnString( "type", "wood", &type );
	if ( !Q_stricmp( type, "glass" ) ) {
		ent->key = SHARD_GLASS;
	} else if ( !Q_stricmp( type, "metal" ) ) {
		ent->key = SHARD_METAL;
	} else if ( !Q_stricmp( type, "ceramic" ) ) {
		ent->key = SHARD_CERAMIC;
	} else if ( !Q_stricmp( type, "rubble" ) ) {
		ent->key = SHARD_RUBBLE;
	} else {
		ent->key = SHARD_WOOD;
	}

	G_SpawnString( "high", "0", &high );
	height = (float)atof( high );
	if ( !height ) {
		height = 64.0f;
	}
	G_SpawnString( "wide", "0", &wide );
	width = (float)atof( wide );
	if ( !width ) {
		width = 24.0f;
	}
	width *= 0.5f;

	VectorSet( ent->r.mins, -width, -width, 0 );
	VectorSet( ent->r.maxs, width, width, height );

	G_SpawnString( "frames", "0", &frames );
	ent->count2 = atoi( frames );

	if ( !ent->health ) {
		ent->health = 15;
	}
	ent->isProp = qtrue;
	ent->takedamage = qtrue;
	ent->die = Props_Statue_Die;
	ent->touch = Props_Statue_Touch;
	ent->clipmask = CONTENTS_SOLID;
	ent->r.contents = CONTENTS_SOLID;
	ent->s.eType = ET_MOVER;

	G_SetOrigin( ent, ent->s.origin );
	G_SetAngle( ent, ent->s.angles );
	trap_LinkEntity( ent );
}

/*
===============================================================================

DECORATIONS (props_decoration, props_decorBRUSH, props_decoration_scale)

===============================================================================
*/

static void Props_Decoration_Animate( gentity_t *ent ) {
	ent->s.frame++;
	if ( ent->s.frame > ent->count2 ) {
		if ( ( ent->spawnflags & 32 ) || ( ent->spawnflags & 64 ) ) {
			ent->s.frame = ent->props_frame_state;
		} else {
			ent->s.frame = ent->count2;
			ent->takedamage = qfalse;
			return;
		}
	}
	ent->nextthink = level.time + 50;
}

static void Props_Decoration_Die( gentity_t *ent, gentity_t *inflictor, gentity_t *attacker, int damage, int mod ) {
	ent->takedamage = qfalse;
	if ( !( ent->spawnflags & 8 ) ) {
		ent->clipmask = 0;
		ent->r.contents = 0;
		trap_LinkEntity( ent );
	}
	if ( ent->noise_index ) {
		G_AddEvent( ent, EV_GENERAL_SOUND, ent->noise_index );
	}
	G_UseTargets( ent, attacker ? attacker : inflictor );

	if ( ent->spawnflags & 2 ) {
		G_SpawnPropShard( ent, inflictor, ent->count ? ent->count : 5, ent->key );
	}

	if ( ( ent->spawnflags & 4 ) && ent->count2 > 0 ) {
		ent->think = Props_Decoration_Animate;
		ent->nextthink = level.time + 50;
		return;
	}
	trap_UnlinkEntity( ent );
	G_FreeEntity( ent );
}

static void Use_Props_Decoration( gentity_t *ent, gentity_t *other, gentity_t *activator ) {
	if ( ent->spawnflags & 1 ) {
		trap_LinkEntity( ent );
		ent->spawnflags &= ~1;
	} else if ( ent->spawnflags & 4 ) {
		ent->think = Props_Decoration_Animate;
		ent->nextthink = level.time + 50;
	} else {
		trap_UnlinkEntity( ent );
		ent->spawnflags |= 1;
	}
}

void SP_props_decoration( gentity_t *ent ) {
	char *sound;
	char *type;
	char *high;
	char *wide;
	char *frames;
	char *loop;
	char *startonframe;
	float height, width;

	if ( G_SpawnString( "startonframe", "0", &startonframe ) ) {
		ent->s.frame = atoi( startonframe );
	}
	if ( ent->model2 && ent->model2[0] ) {
		ent->s.modelindex = G_ModelIndex( ent->model2 );
	}
	if ( G_SpawnString( "noise", "", &sound ) && sound[0] ) {
		ent->s.loopSound = G_SoundIndexIfExists( sound );
	}
	if ( ( ent->spawnflags & 32 ) && G_SpawnString( "loop", "0", &loop ) ) {
		ent->props_frame_state = atoi( loop );
	}
	G_SpawnString( "frames", "0", &frames );
	ent->count2 = atoi( frames );

	G_ApplyEntityConstantLight( ent );
	ent->s.eType = ET_MOVER;
	ent->isProp = qtrue;

	if ( ent->health > 0 ) {
		ent->takedamage = qtrue;
		ent->die = Props_Decoration_Die;

		G_SpawnString( "type", "wood", &type );
		if ( !Q_stricmp( type, "glass" ) ) {
			ent->key = SHARD_GLASS;
			ent->noise_index = G_SoundIndexIfExists( "sound/world/glassbreak.wav" );
		} else if ( !Q_stricmp( type, "metal" ) ) {
			ent->key = SHARD_METAL;
			ent->noise_index = G_SoundIndexIfExists( "sound/world/metalbreak.wav" );
		} else if ( !Q_stricmp( type, "ceramic" ) ) {
			ent->key = SHARD_CERAMIC;
			ent->noise_index = G_SoundIndexIfExists( "sound/world/ceramicbreak.wav" );
		} else if ( !Q_stricmp( type, "rubble" ) ) {
			ent->key = SHARD_RUBBLE;
			ent->noise_index = G_SoundIndexIfExists( "sound/world/stonefall.wav" );
		} else {
			ent->key = SHARD_WOOD;
			ent->noise_index = G_SoundIndexIfExists( "sound/world/boardbreak.wav" );
		}

		G_SpawnString( "high", "0", &high );
		height = (float)atof( high );
		if ( !height ) {
			height = 4.0f;
		}
		G_SpawnString( "wide", "0", &wide );
		width = (float)atof( wide );
		if ( !width ) {
			width = 4.0f;
		}
		width *= 0.5f;

		if ( Q_stricmp( ent->classname, "props_decorBRUSH" ) != 0 ) {
			VectorSet( ent->r.mins, -width, -width, 0 );
			VectorSet( ent->r.maxs, width, width, height );
		}
		ent->clipmask = CONTENTS_SOLID;
		ent->r.contents = CONTENTS_SOLID;
	}

	if ( ent->targetname ) {
		ent->use = Use_Props_Decoration;
	}
	if ( ( ent->spawnflags & 64 ) && ent->count2 > 0 ) {
		ent->think = Props_Decoration_Animate;
		ent->nextthink = level.time + 50;
	}

	G_SetOrigin( ent, ent->s.origin );
	G_SetAngle( ent, ent->s.angles );

	if ( !( ent->spawnflags & 1 ) ) {
		trap_LinkEntity( ent );
	} else {
		ent->use = Use_Props_Decoration;
	}
}

void SP_props_decorBRUSH( gentity_t *self ) {
	trap_SetBrushModel( self, self->model );
	SP_props_decoration( self );
	if ( self->model2 && self->model2[0] ) {
		self->s.modelindex2 = G_ModelIndex( self->model2 );
	}
}

void SP_props_decor_Scale( gentity_t *ent ) {
	SP_props_decoration( ent );
}

/*
===============================================================================

ALARM BOX & MAP MODEL HELPERS (alarm_box, props_skyportal, misc_gamemodel)

===============================================================================
*/

static void AlarmBox_UpdateParts( gentity_t *ent, qboolean propagateTeam, gentity_t *activator ) {
	gentity_t *t, *mate;
	qboolean alarming;

	if ( !ent ) {
		return;
	}
	alarming = ( ent->s.frame == 1 && ent->active ) ? qtrue : qfalse;
	ent->s.loopSound = alarming ? ent->soundLoop : 0;

	if ( propagateTeam && ent->teammaster ) {
		for ( mate = ent->teammaster; mate; mate = mate->teamchain ) {
			if ( mate == ent || !mate->active ) {
				continue;
			}
			mate->s.frame = ent->active ? ent->s.frame : 0;
			AlarmBox_UpdateParts( mate, qfalse, activator );
		}
	}

	if ( !ent->target ) {
		return;
	}

	t = NULL;
	while ( ( t = G_Find( t, FOFS( targetname ), ent->target ) ) != NULL ) {
		if ( t == ent || !t->classname || !t->use ) {
			continue;
		}
		if ( !Q_stricmp( t->classname, "dlight" ) ) {
			t->soundLoop = ent->soundLoop;
			t->r.svFlags |= SVF_BROADCAST;
			if ( alarming && !t->r.linked ) {
				t->use( t, ent, activator );
			} else if ( !alarming && t->r.linked ) {
				t->use( t, ent, activator );
			}
		} else if ( !Q_stricmp( t->classname, "target_script_trigger" ) ) {
			if ( ent->active && propagateTeam ) {
				t->use( t, ent, activator );
			}
		} else if ( ent->active && propagateTeam ) {
			t->use( t, ent, activator );
		}
	}
}

static void AlarmBox_Use( gentity_t *ent, gentity_t *other, gentity_t *activator ) {
	if ( !ent->active ) {
		return;
	}
	ent->s.frame = ent->s.frame ? 0 : 1;
	AlarmBox_UpdateParts( ent, qtrue, activator ? activator : other );
	if ( other && other->client && ent->soundPos3 ) {
		G_AddEvent( ent, EV_GENERAL_SOUND, ent->soundPos3 );
	}
}

static void AlarmBox_Die( gentity_t *ent, gentity_t *inflictor, gentity_t *attacker, int damage, int mod ) {
	gentity_t *t;
	(void)inflictor;
	(void)damage;
	(void)mod;

	ent->active = qfalse;
	ent->takedamage = qfalse;
	ent->s.frame = 2;
	ent->s.loopSound = 0;
	AlarmBox_UpdateParts( ent, qtrue, attacker );
	if ( ent->sound1to2 ) {
		G_AddEvent( ent, EV_GENERAL_SOUND, ent->sound1to2 );
	}
	if ( ent->damage > 0 ) {
		G_RadiusDamage( ent->r.currentOrigin, attacker ? attacker : ent, ent->damage, ent->damage, ent, MOD_GRENADE_SPLASH );
	}
	if ( ent->targetdeath && ent->targetdeath[0] ) {
		t = NULL;
		while ( ( t = G_Find( t, FOFS( targetname ), ent->targetdeath ) ) != NULL ) {
			if ( t != ent && t->use ) {
				t->use( t, ent, attacker );
			}
		}
	}
}

void SP_alarm_box( gentity_t *ent ) {
	char *s;

	if ( !ent->model ) {
		G_FreeEntity( ent );
		return;
	}
	trap_SetBrushModel( ent, ent->model );
	ent->s.modelindex2 = G_ModelIndex( "models/mapobjects/electronics/alarmbox.md3" );

	if ( G_SpawnString( "noise", "", &s ) && s[0] ) {
		ent->soundLoop = G_SoundIndexIfExists( s );
	}
	ent->soundPos3 = G_SoundIndexIfExists( "sound/world/alarmswitch.wav" );
	ent->sound1to2 = G_SoundIndexIfExists( "sound/world/alarmdeath.wav" );

	G_SetOrigin( ent, ent->s.origin );
	G_SetAngle( ent, ent->s.angles );

	if ( !ent->health ) {
		ent->health = 10;
	}
	ent->s.frame = ( ent->spawnflags & 1 ) ? 1 : 0;
	ent->s.loopSound = ( ent->s.frame == 1 ) ? ent->soundLoop : 0;
	ent->active = qtrue;
	ent->isProp = qtrue;
	ent->s.eType = ET_MOVER;
	ent->takedamage = qtrue;
	ent->use = AlarmBox_Use;
	ent->die = AlarmBox_Die;

	trap_LinkEntity( ent );
}

void SP_skyportal( gentity_t *ent ) {
	G_SetOrigin( ent, ent->s.origin );
}

void SP_misc_vis_dummy( gentity_t *ent ) {
	G_SetOrigin( ent, ent->s.origin );
	trap_LinkEntity( ent );
}

void SP_misc_gamemodel( gentity_t *ent ) {
	if ( !ent->model || !ent->model[0] ) {
		G_FreeEntity( ent );
		return;
	}
	ent->s.eType = ET_GENERAL;
	ent->s.modelindex = G_ModelIndex( ent->model );
	G_SetOrigin( ent, ent->s.origin );
	G_SetAngle( ent, ent->s.angles );
	trap_LinkEntity( ent );
}

/*
===============================================================================

SPARKS & DUST PROPS (props_sparks, props_gunsparks, props_smokedust, props_dust)

===============================================================================
*/

static void think_sparks( gentity_t *ent ) {
	gentity_t *tent;

	if ( !( ent->spawnflags & 1 ) ) { // !START_ON -> currently off
		return;
	}

	if ( ent->health < 0 ) {
		return;
	}

	tent = G_TempEntity( ent->r.currentOrigin, ( ent->spawnflags & 2 ) ? EV_SPARKS_ELECTRIC : EV_SPARKS );
	VectorCopy( ent->r.currentOrigin, tent->s.origin );
	VectorCopy( ent->pos3, tent->s.origin2 );
	tent->s.time = ( ent->speed > 0 ) ? (int)ent->speed : 1000;
	tent->s.angles2[0] = ( ent->start_size > 0 ) ? (float)ent->start_size : 8.0f;
	tent->s.angles2[1] = ( ent->end_size > 0 ) ? (float)ent->end_size : 8.0f;
	tent->s.angles2[2] = ( ent->wait > 0 ) ? ent->wait : 2.0f;

	ent->nextthink = level.time + FRAMETIME + (int)( random() * ( ent->delay > 0 ? ent->delay : 200.0f ) );
}

static void use_sparks( gentity_t *ent, gentity_t *other, gentity_t *activator ) {
	(void)other;
	(void)activator;
	ent->spawnflags ^= 1;
	if ( ent->spawnflags & 1 ) {
		ent->think = think_sparks;
		ent->nextthink = level.time + FRAMETIME;
	} else {
		ent->nextthink = 0;
	}
}

static void sparks_init( gentity_t *ent ) {
	if ( ent->target ) {
		gentity_t *target = G_Find( NULL, FOFS( targetname ), ent->target );
		if ( target ) {
			VectorSubtract( target->s.origin, ent->s.origin, ent->pos3 );
			VectorNormalize( ent->pos3 );
		} else {
			VectorSet( ent->pos3, 0, 0, 1 );
		}
	} else {
		VectorSet( ent->pos3, 0, 0, 1 );
	}

	if ( ent->spawnflags & 1 ) {
		ent->think = think_sparks;
		ent->nextthink = level.time + FRAMETIME;
	}
}

void SP_props_sparks( gentity_t *ent ) {
	G_SetOrigin( ent, ent->s.origin );
	ent->r.svFlags = SVF_USE_CURRENT_ORIGIN;
	ent->s.eType = ET_GENERAL;
	if ( !ent->delay ) {
		ent->delay = 100.0f;
	} else if ( ent->delay < 10.0f ) {
		ent->delay *= 1000.0f;
	}
	ent->use = use_sparks;
	ent->think = sparks_init;
	ent->nextthink = level.time + FRAMETIME;
	trap_LinkEntity( ent );
}

static void use_gunsparks( gentity_t *ent, gentity_t *other, gentity_t *activator ) {
	gentity_t *tent;
	(void)other;
	(void)activator;

	tent = G_TempEntity( ent->r.currentOrigin, EV_GUNSPARKS );
	VectorCopy( ent->r.currentOrigin, tent->s.origin );
	VectorCopy( ent->pos3, tent->s.origin2 );
	tent->s.generic1 = ent->count ? ent->count : 8;
	tent->s.angles2[2] = ent->speed ? ent->speed : 4.0f;
}

static void gunsparks_init( gentity_t *ent ) {
	if ( ent->target ) {
		gentity_t *target = G_Find( NULL, FOFS( targetname ), ent->target );
		if ( target ) {
			VectorSubtract( target->s.origin, ent->s.origin, ent->pos3 );
			VectorNormalize( ent->pos3 );
		} else {
			VectorSet( ent->pos3, 0, 0, 1 );
		}
	} else {
		VectorSet( ent->pos3, 0, 0, 1 );
	}
}

void SP_props_gunsparks( gentity_t *ent ) {
	G_SetOrigin( ent, ent->s.origin );
	ent->r.svFlags = SVF_USE_CURRENT_ORIGIN;
	ent->s.eType = ET_GENERAL;
	ent->use = use_gunsparks;
	ent->think = gunsparks_init;
	ent->nextthink = level.time + FRAMETIME;
	trap_LinkEntity( ent );
}

static void smokedust_use( gentity_t *ent, gentity_t *other, gentity_t *activator ) {
	int i;
	gentity_t *tent;
	vec3_t forward;
	(void)other;
	(void)activator;

	AngleVectors( ent->s.angles, forward, NULL, NULL );
	for ( i = 0; i < 16; i++ ) {
		tent = G_TempEntity( ent->r.currentOrigin, EV_SMOKE );
		VectorCopy( ent->r.currentOrigin, tent->s.origin );
		VectorCopy( forward, tent->s.origin2 );
		tent->s.time = 1000;
		tent->s.time2 = 750;
		tent->s.generic1 = 3;
		tent->s.angles2[0] = 8.0f;
		tent->s.angles2[1] = 24.0f;
		tent->s.angles2[2] = 10.0f;
	}
}

void SP_SmokeDust( gentity_t *ent ) {
	ent->use = smokedust_use;
	G_SetOrigin( ent, ent->s.origin );
	ent->r.svFlags = SVF_USE_CURRENT_ORIGIN;
	ent->s.eType = ET_GENERAL;
	trap_LinkEntity( ent );
}

static void dust_use( gentity_t *ent, gentity_t *other, gentity_t *activator ) {
	gentity_t *tent;
	(void)other;
	(void)activator;

	if ( ent->target ) {
		gentity_t *target = G_Find( NULL, FOFS( targetname ), ent->target );
		if ( target ) {
			tent = G_TempEntity( ent->s.origin, EV_DUST );
			VectorCopy( ent->s.origin, tent->s.origin );
			VectorCopy( target->s.origin, tent->s.origin2 );
			return;
		}
	}
	tent = G_TempEntity( ent->s.origin, EV_DUST );
	VectorCopy( ent->s.origin, tent->s.origin );
	VectorCopy( ent->s.origin, tent->s.origin2 );
}

void SP_Dust( gentity_t *ent ) {
	ent->use = dust_use;
	G_SetOrigin( ent, ent->s.origin );
	ent->r.svFlags = SVF_USE_CURRENT_ORIGIN;
	ent->s.eType = ET_GENERAL;
	trap_LinkEntity( ent );
}
