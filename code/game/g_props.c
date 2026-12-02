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

CHAIRS (props_chair_hiback, props_chair_side, props_chair, props_chair_chat*)

===============================================================================
*/

static void Props_Chair_Die( gentity_t *ent, gentity_t *inflictor, gentity_t *attacker, int damage, int mod ) {
	ent->takedamage = qfalse;
	if ( ent->noise_index ) {
		gentity_t *te = G_TempEntity( ent->r.currentOrigin, EV_GENERAL_SOUND );
		te->s.eventParm = ent->noise_index;
	}
	G_UseTargets( ent, attacker ? attacker : inflictor );
	trap_UnlinkEntity( ent );
	G_FreeEntity( ent );
}

static void SP_Props_GenericChair( gentity_t *ent, const char *defaultModel ) {
	trace_t tr;
	vec3_t dest;

	if ( !ent->model || !ent->model[0] ) {
		ent->model = (char *)defaultModel;
	}
	ent->s.modelindex = G_ModelIndex( ent->model );
	ent->s.eType = ET_MOVER;
	ent->clipmask = CONTENTS_SOLID;
	ent->r.contents = CONTENTS_SOLID;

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
	}
	G_SetAngle( ent, ent->s.angles );

	if ( !ent->health ) {
		ent->health = 10;
	}
	ent->takedamage = qtrue;
	ent->die = Props_Chair_Die;
	ent->noise_index = G_SoundIndexIfExists( "sound/world/boardbreak.wav" );

	trap_LinkEntity( ent );
}

void SP_Props_Chair( gentity_t *ent ) {
	SP_Props_GenericChair( ent, "models/furniture/chair/chair_office3.md3" );
}

void SP_Props_ChairHiback( gentity_t *ent ) {
	SP_Props_GenericChair( ent, "models/furniture/chair/hiback5.md3" );
}

void SP_Props_ChairSide( gentity_t *ent ) {
	SP_Props_GenericChair( ent, "models/furniture/chair/sidechair3.md3" );
}

void SP_Props_ChairChat( gentity_t *ent ) {
	SP_Props_GenericChair( ent, "models/furniture/chair/chair_chat.md3" );
}

void SP_Props_ChairChatArm( gentity_t *ent ) {
	SP_Props_GenericChair( ent, "models/furniture/chair/chair_chatarm.md3" );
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
		trap_LinkEntity( ent );
	}
	if ( ent->noise_index ) {
		G_AddEvent( ent, EV_GENERAL_SOUND, ent->noise_index );
	}
	G_UseTargets( ent, attacker ? attacker : inflictor );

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

	if ( ent->health > 0 ) {
		ent->takedamage = qtrue;
		ent->die = Props_Decoration_Die;

		G_SpawnString( "type", "wood", &type );
		if ( !Q_stricmp( type, "glass" ) ) {
			ent->noise_index = G_SoundIndexIfExists( "sound/world/glassbreak.wav" );
		} else if ( !Q_stricmp( type, "metal" ) ) {
			ent->noise_index = G_SoundIndexIfExists( "sound/world/metalbreak.wav" );
		} else {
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

static void AlarmBox_Use( gentity_t *ent, gentity_t *other, gentity_t *activator ) {
	if ( !ent->active ) {
		return;
	}
	ent->s.frame = ent->s.frame ? 0 : 1;
	ent->s.loopSound = ( ent->s.frame == 1 ) ? ent->soundLoop : 0;
	if ( other && other->client && ent->soundPos3 ) {
		G_AddEvent( ent, EV_GENERAL_SOUND, ent->soundPos3 );
	}
	G_UseTargets( ent, activator ? activator : other );
}

static void AlarmBox_Die( gentity_t *ent, gentity_t *inflictor, gentity_t *attacker, int damage, int mod ) {
	ent->active = qfalse;
	ent->takedamage = qfalse;
	ent->s.frame = 2;
	ent->s.loopSound = 0;
	if ( ent->sound1to2 ) {
		G_AddEvent( ent, EV_GENERAL_SOUND, ent->sound1to2 );
	}
	if ( ent->damage > 0 ) {
		G_RadiusDamage( ent->r.currentOrigin, attacker ? attacker : ent, ent->damage, ent->damage, ent, MOD_GRENADE_SPLASH );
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
