/* Basic, explicitly spawned native CoD character previews. */
#include "g_local.h"
#include "bg_cod_actor.h"

/* Ordered snapshot parts, never paths supplied by the console. */
static const char *const codActorModels[4] = {
	COD_ACTOR_BODY, COD_ACTOR_HEAD_MODEL, COD_ACTOR_HELMET_MODEL, COD_ACTOR_GEAR_MODEL
};

static const vec3_t codActorMins = { -16.0f, -16.0f, 0.0f };
static const vec3_t codActorMaxs = { 16.0f, 16.0f, 72.0f };

static void G_CodActorMessage( gentity_t *player, const char *message ) {
	trap_SendServerCommand( player - g_entities,
		va( "print \"/spawn cod_moody: %s\n\"", message ) );
}

/* The renderer owns the full xmodel/xanim parsers. Reject missing/foreign headers
 * here without publishing a model index or allocating an entity. */
static qboolean G_CodActorHasAsset( const char *path ) {
	fileHandle_t file = 0;
	byte version[2];
	int length = trap_FS_FOpenFile( path, &file, FS_READ );

	if ( length < 2 || !file ) {
		if ( file ) {
			trap_FS_FCloseFile( file );
		}
		return qfalse;
	}
	trap_FS_Read( version, sizeof( version ), file );
	trap_FS_FCloseFile( file );
	return version[0] == 14 && version[1] == 0;
}

static qboolean G_CodActorModelSlotsAvailable( int count ) {
	char name[MAX_STRING_CHARS];
	int i, j, freeSlots = 0, needed = 0;
	qboolean found[4] = { qfalse, qfalse, qfalse, qfalse };

	/* Preflight all requested registrations together. G_ModelIndex stops at
	 * the first empty configstring, so reuse only names preceding that gap.
	 * Counting all holes remains safe even for a sparse model table. */
	for ( i = 1; i < MAX_MODELS && i < 256; i++ ) {
		trap_GetConfigstring( CS_MODELS + i, name, sizeof( name ) );
		if ( !name[0] ) {
			freeSlots++;
		} else if ( !freeSlots ) {
			for ( j = 0; j < count; j++ ) {
				if ( !strcmp( name, codActorModels[j] ) ) found[j] = qtrue;
			}
		}
	}
	for ( j = 0; j < count; j++ ) {
		if ( !found[j] ) needed++;
	}
	return freeSlots >= needed;
}

static qboolean G_CodActorPlacement( gentity_t *player, vec3_t origin,
	vec3_t angles ) {
	vec3_t forward, start, target, down;
	trace_t trace;

	VectorClear( angles );
	angles[YAW] = player->client->ps.viewangles[YAW];
	AngleVectors( angles, forward, NULL, NULL );
	VectorCopy( player->r.currentOrigin, start );
	start[2] += player->r.mins[2] + 18.0f;
	VectorMA( start, 128.0f, forward, target );

	/* Do not place an actor through a wall or clamp it into the player. */
	trap_Trace( &trace, start, codActorMins, codActorMaxs, target,
		player->s.number, MASK_PLAYERSOLID );
	if ( trace.startsolid || trace.allsolid || trace.fraction < 1.0f ) {
		G_CodActorMessage( player, "not enough clear standing space in front of you." );
		return qfalse;
	}

	VectorCopy( target, down );
	down[2] -= 128.0f;
	trap_Trace( &trace, target, codActorMins, codActorMaxs, down,
		player->s.number, MASK_PLAYERSOLID );
	if ( trace.startsolid || trace.allsolid || trace.fraction == 1.0f
		|| trace.plane.normal[2] < 0.7f || trace.entityNum != ENTITYNUM_WORLD ) {
		/* Stationary previews have no platform-following or falling physics. */
		G_CodActorMessage( player, "no safe static floor within reach." );
		return qfalse;
	}
	VectorCopy( trace.endpos, origin );
	origin[2] += 0.25f;
	trap_Trace( &trace, origin, codActorMins, codActorMaxs, origin,
		ENTITYNUM_NONE, MASK_PLAYERSOLID );
	if ( trace.startsolid || trace.allsolid ) {
		G_CodActorMessage( player, "standing position is blocked." );
		return qfalse;
	}
	angles[YAW] = AngleNormalize360( angles[YAW] + 180.0f );
	return qtrue;
}

qboolean G_CodActorSpawnCommand( gentity_t *player, const char *name ) {
	char stage[MAX_QPATH];
	vec3_t origin, angles;
	gentity_t *actor;
	int modelIndexes[4] = { 0, 0, 0, 0 };
	int modelCount, i;
	int appearance = COD_ACTOR_BARE;

	if ( !name || Q_stricmp( name, "cod_moody" ) ) {
		return qfalse;
	}
	if ( !player || !player->client || !CheatsOk( player ) ) {
		return qtrue;
	}
	stage[0] = '\0';
	if ( trap_Argc() == 3 ) {
		trap_Argv( 2, stage, sizeof( stage ) );
	}
	if ( trap_Argc() < 2 || trap_Argc() > 3
		|| ( trap_Argc() == 3 && Q_stricmp( stage, "bare" ) && Q_stricmp( stage, "head" )
			&& Q_stricmp( stage, "equipped" ) && Q_stricmp( stage, "idle" ) ) ) {
		G_CodActorMessage( player, "usage: /spawn cod_moody [bare|head|equipped|idle]" );
		return qtrue;
	}
	if ( !Q_stricmp( stage, "head" ) ) {
		appearance = COD_ACTOR_HEAD;
	} else if ( !Q_stricmp( stage, "equipped" ) ) {
		appearance = COD_ACTOR_EQUIPPED;
	} else if ( !Q_stricmp( stage, "idle" ) ) {
		appearance = COD_ACTOR_IDLE;
	}
	modelCount = appearance == COD_ACTOR_BARE ? 1 : ( appearance == COD_ACTOR_HEAD ? 2 : 4 );
	for ( i = 0; i < modelCount; i++ ) {
		if ( !G_CodActorHasAsset( codActorModels[i] ) ) {
			G_CodActorMessage( player, va( "CoD v14 model '%s' is missing or unsupported in the mounted files.",
				codActorModels[i] ) );
			return qtrue;
		}
	}
	if ( appearance == COD_ACTOR_IDLE && !G_CodActorHasAsset( COD_ACTOR_IDLE_CLIP ) ) {
		G_CodActorMessage( player, "CoD v14 Training breathing idle clip is missing or unsupported in the mounted files." );
		return qtrue;
	}
	if ( !G_CodActorPlacement( player, origin, angles ) ) {
		return qtrue;
	}
	if ( !G_EntitiesFree() || !G_CodActorModelSlotsAvailable( modelCount ) ) {
		G_CodActorMessage( player, "no free entity or network model slot." );
		return qtrue;
	}
	for ( i = 0; i < modelCount; i++ ) {
		modelIndexes[i] = G_ModelIndex( (char *)codActorModels[i] );
		if ( modelIndexes[i] <= 0 || modelIndexes[i] >= 256 ) {
			G_CodActorMessage( player, "model index is outside the network range." );
			return qtrue;
		}
	}

	actor = G_Spawn();
	actor->classname = "spawned_cod_actor";
	actor->s.eType = ET_GENERAL;
	actor->s.generic1 = COD_ACTOR_MARKER;
	actor->s.clientNum = COD_ACTOR_MOODY;
	actor->s.frame = appearance;
	actor->s.time = level.time;
	actor->s.modelindex = modelIndexes[0];
	actor->s.modelindex2 = modelIndexes[1];
	actor->s.torsoAnim = modelIndexes[2];
	actor->s.legsAnim = modelIndexes[3];
	actor->s.groundEntityNum = ENTITYNUM_WORLD;
	VectorCopy( codActorMins, actor->r.mins );
	VectorCopy( codActorMaxs, actor->r.maxs );
	actor->r.contents = CONTENTS_BODY;
	actor->clipmask = MASK_PLAYERSOLID;
	G_SetOrigin( actor, origin );
	G_SetAngle( actor, angles );
	trap_LinkEntity( actor );
	G_CodActorMessage( player, va( "spawned %s %s at (%.1f %.1f %.1f); no AI or campaign scripts.",
		appearance >= COD_ACTOR_EQUIPPED ? "equipped body and head" :
		( appearance == COD_ACTOR_HEAD ? "body and head" : "bare body" ),
		appearance == COD_ACTOR_IDLE ? "with Training breathing idle" : "in bind pose", origin[0], origin[1], origin[2] ) );
	return qtrue;
}
