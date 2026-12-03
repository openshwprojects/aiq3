/*
===========================================================================
Copyright (C) 1999-2010 id Software LLC, a ZeniMax Media company.

Server-side smart /spawn command (raw .mds/.mdc/.md3/.mdr paths, items/weapons,
props, and multi-part RTCW characters) and RTCW AI character entity management.
===========================================================================
*/
#include "g_local.h"
#include "bg_rtcw_ai.h"

static qboolean G_RtcwFileExists( const char *qpath ) {
	if ( !qpath || !qpath[0] ) {
		return qfalse;
	}
	return ( trap_FS_FOpenFile( qpath, NULL, FS_READ ) >= 0 ) ? qtrue : qfalse;
}

static qboolean G_RtcwReadTextFile( const char *qpath, char *outBuf, int outBufSize ) {
	fileHandle_t f;
	int len;

	if ( !outBuf || outBufSize <= 1 ) {
		return qfalse;
	}
	outBuf[0] = '\0';

	len = trap_FS_FOpenFile( qpath, &f, FS_READ );
	if ( len <= 0 || !f ) {
		if ( f ) {
			trap_FS_FCloseFile( f );
		}
		return qfalse;
	}
	if ( len >= outBufSize ) {
		len = outBufSize - 1;
	}
	trap_FS_Read( outBuf, len, f );
	outBuf[len] = '\0';
	trap_FS_FCloseFile( f );
	return qtrue;
}

static qboolean G_RtcwLooksLikeModelPath( const char *arg ) {
	int len;

	if ( !arg || !arg[0] ) {
		return qfalse;
	}
	if ( !Q_stricmpn( arg, "models/", 7 ) || strchr( arg, '/' ) || strchr( arg, '\\' ) ) {
		return qtrue;
	}
	len = (int)strlen( arg );
	if ( len > 4 ) {
		const char *ext = arg + len - 4;
		if ( !Q_stricmp( ext, ".mds" ) || !Q_stricmp( ext, ".mdc" )
			|| !Q_stricmp( ext, ".md3" ) || !Q_stricmp( ext, ".mdr" )
			|| !Q_stricmp( ext, ".iqm" ) ) {
			return qtrue;
		}
	}
	return qfalse;
}

static qboolean G_RtcwResolveModelPath( const char *inPath, char *outPath, int outSize ) {
	static const char *const exts[5] = { ".mds", ".mdc", ".md3", ".mdr", ".iqm" };
	char clean[MAX_QPATH];
	char stem[MAX_QPATH];
	int i;

	if ( !inPath || !inPath[0] ) {
		return qfalse;
	}

	Q_strncpyz( clean, inPath, sizeof( clean ) );
	for ( i = 0; clean[i]; i++ ) {
		if ( clean[i] == '\\' ) {
			clean[i] = '/';
		}
	}

	if ( G_RtcwFileExists( clean ) ) {
		Q_strncpyz( outPath, clean, outSize );
		return qtrue;
	}

	COM_StripExtension( clean, stem, sizeof( stem ) );
	for ( i = 0; i < 5; i++ ) {
		char candidate[MAX_QPATH];
		Com_sprintf( candidate, sizeof( candidate ), "%s%s", stem, exts[i] );
		if ( G_RtcwFileExists( candidate ) ) {
			Q_strncpyz( outPath, candidate, outSize );
			return qtrue;
		}
	}

	return qfalse;
}

static qboolean G_RtcwLoadWolfAnimForDir( const char *modelDir, rtcwWolfAnimTable_t *outTable ) {
	static char s_animBuf[24576];
	char cfgPath[MAX_QPATH];

	Com_sprintf( cfgPath, sizeof( cfgPath ), "models/players/%s/wolfanim.cfg", modelDir );
	if ( !G_RtcwReadTextFile( cfgPath, s_animBuf, sizeof( s_animBuf ) ) ) {
		return qfalse;
	}
	return BG_RtcwParseWolfAnimText( s_animBuf, outTable );
}

static int G_RtcwDefaultFrameForModelPath( const char *resolvedPath, float *outFloorOffsetZ ) {
	static char s_animBuf[24576];
	int len = (int)strlen( resolvedPath );
	const char *slash;

	if ( outFloorOffsetZ ) {
		*outFloorOffsetZ = 18.0f;
	}

	if ( len > 4 && !Q_stricmp( resolvedPath + len - 4, ".mds" ) ) {
		if ( outFloorOffsetZ ) {
			*outFloorOffsetZ = 24.0f;
		}
		slash = strrchr( resolvedPath, '/' );
		if ( slash ) {
			char dirPath[MAX_QPATH];
			char cfgPath[MAX_QPATH];
			int dirLen = (int)( slash - resolvedPath );
			rtcwWolfAnimTable_t animTable;

			if ( dirLen > 0 && dirLen < (int)sizeof( dirPath ) ) {
				Com_Memcpy( dirPath, resolvedPath, dirLen );
				dirPath[dirLen] = '\0';
				Com_sprintf( cfgPath, sizeof( cfgPath ), "%s/wolfanim.cfg", dirPath );
				if ( G_RtcwReadTextFile( cfgPath, s_animBuf, sizeof( s_animBuf ) )
					&& BG_RtcwParseWolfAnimText( s_animBuf, &animTable ) ) {
					if ( animTable.baseFrame > 0 ) {
						return animTable.baseFrame;
					}
					if ( animTable.legsIdleIndex >= 0 ) {
						return animTable.anims[animTable.legsIdleIndex].firstFrame;
					}
				}
			}
		}
	}

	return 0;
}

static void G_RtcwFindSpawnPointInFront( gentity_t *player, float dist,
	const vec3_t mins, const vec3_t maxs, float floorOffsetZ,
	vec3_t outOrigin, vec3_t outAngles )
{
	vec3_t viewYawAngles;
	vec3_t forward;
	vec3_t start, target, downEnd;
	trace_t tr;
	vec3_t traceMins, traceMaxs;

	VectorClear( viewYawAngles );
	viewYawAngles[YAW] = player->client->ps.viewangles[YAW];
	AngleVectors( viewYawAngles, forward, NULL, NULL );

	VectorCopy( player->r.currentOrigin, start );
	start[2] += 20.0f;
	VectorMA( start, dist, forward, target );

	if ( mins && maxs ) {
		VectorCopy( mins, traceMins );
		VectorCopy( maxs, traceMaxs );
		if ( traceMins[2] < -12.0f ) {
			traceMins[2] = -12.0f;
		}
	} else {
		VectorSet( traceMins, -12.0f, -12.0f, -12.0f );
		VectorSet( traceMaxs, 12.0f, 12.0f, 24.0f );
	}

	trap_Trace( &tr, start, traceMins, traceMaxs, target, player->s.number, MASK_SOLID );
	VectorCopy( tr.endpos, outOrigin );
	if ( tr.fraction < 1.0f ) {
		VectorMA( outOrigin, -8.0f, forward, outOrigin );
	}

	VectorCopy( outOrigin, downEnd );
	downEnd[2] -= 256.0f;
	trap_Trace( &tr, outOrigin, mins ? mins : traceMins, maxs ? maxs : traceMaxs,
		downEnd, player->s.number, MASK_SOLID );
	if ( !tr.allsolid && !tr.startsolid ) {
		if ( mins ) {
			/* tr.endpos already sits -mins[2] above the floor; add any extra offset beyond -mins[2] */
			outOrigin[2] = tr.endpos[2] + ( floorOffsetZ + mins[2] );
		} else {
			outOrigin[2] = tr.endpos[2] + floorOffsetZ;
		}
	}

	VectorClear( outAngles );
	outAngles[YAW] = AngleNormalize360( viewYawAngles[YAW] + 180.0f );
}

gentity_t *G_SpawnRtcwCharacterEntity( const vec3_t origin, const vec3_t angles,
	rtcwAiChar_t charId, int weaponOverride, qboolean friendly )
{
	const rtcwAiCharDef_t *def;
	gentity_t *ai;
	rtcwWolfAnimTable_t animTable;
	int baseFrame = 0;
	int legsAnimIdx = -1;
	int torsoAnimIdx = -1;

	def = BG_RtcwGetAiCharDef( (int)charId );
	if ( !def ) {
		return NULL;
	}

	if ( def->isSkeletal && G_RtcwLoadWolfAnimForDir( def->modelDir, &animTable ) ) {
		baseFrame = animTable.baseFrame;
		legsAnimIdx = animTable.legsIdleIndex;
		torsoAnimIdx = animTable.torsoStandIndex;
	}

	ai = G_Spawn();
	ai->classname = (char *)def->classname;
	ai->s.eType = ET_AI_CHARACTER;
	ai->s.modelindex = (int)charId;
	ai->s.modelindex2 = 0;
	ai->s.weapon = ( weaponOverride > WP_NONE ) ? weaponOverride : def->defaultWeapon;
	ai->s.generic1 = friendly ? 1 : 0;
	ai->s.frame = baseFrame;
	ai->s.time = ( legsAnimIdx >= 0 ) ? legsAnimIdx : RTCW_AI_ANIM_MASK;
	ai->s.time2 = ( torsoAnimIdx >= 0 ) ? torsoAnimIdx : RTCW_AI_ANIM_MASK;

	if ( def->ambientLoopSound && def->ambientLoopSound[0] ) {
		ai->s.loopSound = G_SoundIndexIfExists( def->ambientLoopSound );
	}

	VectorCopy( def->mins, ai->r.mins );
	VectorCopy( def->maxs, ai->r.maxs );
	ai->r.contents = CONTENTS_BODY;
	ai->clipmask = MASK_PLAYERSOLID;
	ai->health = def->defaultHealth;
	ai->takedamage = qfalse;

	G_SetOrigin( ai, (float *)origin );
	G_SetAngle( ai, (float *)angles );
	VectorCopy( angles, ai->s.angles );
	trap_LinkEntity( ai );

	return ai;
}

static gitem_t *G_RtcwFindSpawnableItem( const char *name ) {
	gitem_t *item;

	if ( !name || !name[0] ) {
		return NULL;
	}

	item = BG_FindItemForWeaponAlias( name, G_DetectActiveVfsGame(), qtrue );
	if ( item ) {
		return item;
	}

	for ( item = bg_itemlist + 1; item->classname; item++ ) {
		if ( !Q_stricmp( item->classname, name ) ) {
			return item;
		}
	}

	item = BG_FindItem( name );
	if ( item ) {
		return item;
	}

	return NULL;
}

static int G_RtcwResolveWeaponArg( const char *arg ) {
	gitem_t *item;

	if ( !arg || !arg[0] ) {
		return WP_NONE;
	}
	item = BG_FindItemForWeaponAlias( arg, G_DetectActiveVfsGame(), qfalse );
	if ( item && item->giType == IT_WEAPON ) {
		return item->giTag;
	}
	return WP_NONE;
}

void Cmd_Spawn_f( gentity_t *ent ) {
	char arg1[MAX_QPATH];
	char arg2[MAX_QPATH];
	char resolvedPath[MAX_QPATH];
	rtcwAiChar_t charId;
	gitem_t *item;
	vec3_t spawnOrigin, spawnAngles;

	if ( !ent || !ent->client ) {
		return;
	}
	if ( !ent->client->pers.localClient && g_gametype.integer != GT_SINGLE_PLAYER && !CheatsOk( ent ) ) {
		return;
	}

	if ( trap_Argc() < 2 ) {
		trap_SendServerCommand( ent - g_entities,
			"print \"Usage: /spawn <model_path | ai_character | item_or_weapon | prop_classname> [frame|weapon]\n\"" );
		return;
	}

	trap_Argv( 1, arg1, sizeof( arg1 ) );
	arg2[0] = '\0';
	if ( trap_Argc() >= 3 ) {
		trap_Argv( 2, arg2, sizeof( arg2 ) );
	}

	/* 1. Raw model path (.mds, .mdc, .md3, .mdr, .iqm) for inspecting individual parts */
	if ( G_RtcwLooksLikeModelPath( arg1 ) ) {
		gentity_t *preview;
		float floorOfsZ = 18.0f;
		int chosenFrame;
		vec3_t pMins = { -12.0f, -12.0f, -18.0f };
		vec3_t pMaxs = { 12.0f, 12.0f, 24.0f };

		if ( !G_RtcwResolveModelPath( arg1, resolvedPath, sizeof( resolvedPath ) ) ) {
			trap_SendServerCommand( ent - g_entities,
				va( "print \"/spawn: model not found '%s'\n\"", arg1 ) );
			return;
		}

		chosenFrame = G_RtcwDefaultFrameForModelPath( resolvedPath, &floorOfsZ );
		if ( arg2[0] ) {
			chosenFrame = atoi( arg2 );
		}
		pMins[2] = -floorOfsZ;

		G_RtcwFindSpawnPointInFront( ent, 108.0f, pMins, pMaxs, floorOfsZ, spawnOrigin, spawnAngles );

		preview = G_Spawn();
		preview->classname = "spawned_model_preview";
		preview->s.eType = ET_GENERAL;
		preview->s.modelindex = G_ModelIndex( resolvedPath );
		preview->s.frame = chosenFrame;
		preview->s.generic1 = RTCW_SPAWNMODEL_PREVIEW;
		G_SetOrigin( preview, spawnOrigin );
		G_SetAngle( preview, spawnAngles );
		VectorCopy( spawnAngles, preview->s.angles );
		trap_LinkEntity( preview );

		trap_SendServerCommand( ent - g_entities,
			va( "print \"Spawned model '%s' (frame %d) at (%.0f %.0f %.0f)\n\"",
				resolvedPath, chosenFrame, spawnOrigin[0], spawnOrigin[1], spawnOrigin[2] ) );
		return;
	}

	/* 2. Multi-part AI character (e.g. /spawn ai_loper, /spawn ai_soldier [wp_mp40]) */
	charId = BG_RtcwFindAiCharByName( arg1 );
	if ( charId != RTCW_AICHAR_NONE ) {
		const rtcwAiCharDef_t *def = BG_RtcwGetAiCharDef( (int)charId );
		int weapOverride = G_RtcwResolveWeaponArg( arg2 );
		gentity_t *ai;

		G_RtcwFindSpawnPointInFront( ent, 124.0f, def->mins, def->maxs, -def->mins[2], spawnOrigin, spawnAngles );
		ai = G_SpawnRtcwCharacterEntity( spawnOrigin, spawnAngles, charId, weapOverride, qfalse );
		if ( ai ) {
			trap_SendServerCommand( ent - g_entities,
				va( "print \"Spawned %s (%s) at (%.0f %.0f %.0f)\n\"",
					def->displayName, def->classname,
					spawnOrigin[0], spawnOrigin[1], spawnOrigin[2] ) );
		}
		return;
	}

	/* 3. Weapon, ammo, health, or armor pickup (e.g. /spawn wp_shotgun, /spawn wp_mp40) */
	item = G_RtcwFindSpawnableItem( arg1 );
	if ( item ) {
		vec3_t iMins = { -15.0f, -15.0f, -15.0f };
		vec3_t iMaxs = { 15.0f, 15.0f, 15.0f };
		gentity_t *dropped;

		RegisterItem( item );
		SaveRegisteredItems();

		G_RtcwFindSpawnPointInFront( ent, 96.0f, iMins, iMaxs, 16.0f, spawnOrigin, spawnAngles );
		dropped = LaunchItem( item, spawnOrigin, vec3_origin );
		if ( dropped ) {
			dropped->nextthink = 0; /* keep spawned test pickup persistent */
			trap_SendServerCommand( ent - g_entities,
				va( "print \"Spawned pickup '%s' (%s) at (%.0f %.0f %.0f)\n\"",
					item->pickup_name ? item->pickup_name : item->classname,
					item->classname, spawnOrigin[0], spawnOrigin[1], spawnOrigin[2] ) );
		}
		return;
	}

	/* 4. Map entity / prop classname (e.g. /spawn props_chair_hiback) */
	{
		static char s_spawnClassBuf[64][MAX_QPATH];
		static int s_spawnClassRing = 0;
		vec3_t eMins = { -16.0f, -16.0f, -24.0f };
		vec3_t eMaxs = { 16.0f, 16.0f, 32.0f };
		gentity_t *spawned;
		char *persistedClass;

		persistedClass = s_spawnClassBuf[s_spawnClassRing & 63];
		s_spawnClassRing++;
		Q_strncpyz( persistedClass, arg1, MAX_QPATH );

		G_RtcwFindSpawnPointInFront( ent, 108.0f, eMins, eMaxs, 24.0f, spawnOrigin, spawnAngles );
		spawned = G_Spawn();
		spawned->classname = persistedClass;
		VectorCopy( spawnOrigin, spawned->s.origin );
		VectorCopy( spawnOrigin, spawned->r.currentOrigin );
		VectorCopy( spawnAngles, spawned->s.angles );

		if ( G_CallSpawn( spawned ) ) {
			trap_SendServerCommand( ent - g_entities,
				va( "print \"Spawned entity '%s' at (%.0f %.0f %.0f)\n\"",
					persistedClass, spawnOrigin[0], spawnOrigin[1], spawnOrigin[2] ) );
			return;
		}
		if ( spawned->inuse ) {
			G_FreeEntity( spawned );
		}
	}

	trap_SendServerCommand( ent - g_entities,
		va( "print \"/spawn: unknown model, character, item, or entity '%s'\n\"", arg1 ) );
}

void Cmd_SpawnClear_f( gentity_t *ent ) {
	int i;
	int removed = 0;

	if ( !ent || !ent->client ) {
		return;
	}
	if ( !ent->client->pers.localClient && g_gametype.integer != GT_SINGLE_PLAYER && !CheatsOk( ent ) ) {
		return;
	}

	for ( i = MAX_CLIENTS; i < level.num_entities; i++ ) {
		gentity_t *check = &g_entities[i];
		if ( !check->inuse ) {
			continue;
		}
		if ( check->s.eType == ET_AI_CHARACTER
			|| ( check->classname && !Q_stricmp( check->classname, "spawned_model_preview" ) )
			|| ( check->s.eType == ET_ITEM && ( check->flags & FL_DROPPED_ITEM ) ) ) {
			G_FreeEntity( check );
			removed++;
		}
	}

	trap_SendServerCommand( ent - g_entities,
		va( "print \"Cleared %d spawned entities.\n\"", removed ) );
}
