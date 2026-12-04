/*
===========================================================================
Copyright (C) 1999-2005 Id Software, Inc.
Copyright (C) 1999-2010 id Software LLC, a ZeniMax Media company.

This file is part of Quake III Arena / Return to Castle Wolfenstein GPL source.
===========================================================================
*/
// g_script.c -- RTCW entity brush scripting (.script), player .ai triggers,
// and level .sounds alias resolution

#include "g_local.h"

#define MAX_SOUND_SCRIPT_ALIASES	512
#define MAX_SOUND_SCRIPT_VARIANTS	4

typedef struct {
	char	alias[MAX_QPATH];
	int		numWavs;
	char	wavPaths[MAX_SOUND_SCRIPT_VARIANTS][MAX_QPATH];
} soundScriptAlias_t;

static soundScriptAlias_t	g_soundScriptAliases[MAX_SOUND_SCRIPT_ALIASES];
static int					g_numSoundScriptAliases;
static int					s_scriptChangeDepth;
static g_script_event_t		g_temp_events[G_MAX_SCRIPT_STACK_ITEMS];
static char					s_aiScriptFileBuf[131072];

const char *G_Script_GetAiScriptBuffer( void ) {
	return s_aiScriptFileBuf[0] ? s_aiScriptFileBuf : NULL;
}

static void G_Script_LinkEntity( gentity_t *ent ) {
	trap_LinkEntity( ent );
}

/*
================
G_ParseSoundScriptFile

Parses sound/scripts/<name>.sounds blocks:
  aliasName
  {
      ...
      sound sound/path/file.wav
  }
================
*/
static void G_ParseSoundScriptFile( const char *filename ) {
	static char		fileBuf[32768];
	fileHandle_t	f;
	int				len;
	char			*p, *token;
	char			curAlias[MAX_QPATH];
	char			curWavs[MAX_SOUND_SCRIPT_VARIANTS][MAX_QPATH];
	int				numCurWavs;
	int				depth;
	int				i;

	len = trap_FS_FOpenFile( filename, &f, FS_READ );
	if ( len <= 0 || !f ) {
		if ( f ) {
			trap_FS_FCloseFile( f );
		}
		return;
	}
	if ( len >= (int)sizeof( fileBuf ) ) {
		len = (int)sizeof( fileBuf ) - 1;
	}
	trap_FS_Read( fileBuf, len, f );
	fileBuf[len] = '\0';
	trap_FS_FCloseFile( f );

	p = fileBuf;
	while ( g_numSoundScriptAliases < MAX_SOUND_SCRIPT_ALIASES ) {
		token = COM_ParseExt( &p, qtrue );
		if ( !token[0] ) {
			break;
		}
		Q_strncpyz( curAlias, token, sizeof( curAlias ) );

		token = COM_ParseExt( &p, qtrue );
		if ( token[0] != '{' ) {
			continue;
		}

		numCurWavs = 0;
		depth = 1;
		while ( depth > 0 ) {
			token = COM_ParseExt( &p, qtrue );
			if ( !token[0] ) {
				break;
			}
			if ( token[0] == '{' ) {
				depth++;
			} else if ( token[0] == '}' ) {
				depth--;
			} else if ( depth == 1 && !Q_stricmp( token, "sound" ) ) {
				token = COM_ParseExt( &p, qfalse );
				if ( token[0] && numCurWavs < MAX_SOUND_SCRIPT_VARIANTS
					&& !Q_stristr( token, "blank.wav" ) ) {
					if ( trap_FS_FOpenFile( token, NULL, FS_READ ) > 0 ) {
						Q_strncpyz( curWavs[numCurWavs++], token, MAX_QPATH );
					}
				}
			}
		}

		if ( curAlias[0] && numCurWavs > 0 ) {
			Q_strncpyz( g_soundScriptAliases[g_numSoundScriptAliases].alias, curAlias, MAX_QPATH );
			g_soundScriptAliases[g_numSoundScriptAliases].numWavs = numCurWavs;
			for ( i = 0; i < numCurWavs; i++ ) {
				Q_strncpyz( g_soundScriptAliases[g_numSoundScriptAliases].wavPaths[i], curWavs[i], MAX_QPATH );
			}
			g_numSoundScriptAliases++;
		}
	}
}

qboolean G_ResolveSoundScript( const char *name, char *outBuf, int outSize ) {
	int i;

	if ( !name || !name[0] ) {
		return qfalse;
	}

	for ( i = 0; i < g_numSoundScriptAliases; i++ ) {
		if ( !Q_stricmp( name, g_soundScriptAliases[i].alias ) && g_soundScriptAliases[i].numWavs > 0 ) {
			int pick = ( g_soundScriptAliases[i].numWavs > 1 ) ? ( rand() % g_soundScriptAliases[i].numWavs ) : 0;
			Q_strncpyz( outBuf, g_soundScriptAliases[i].wavPaths[pick], outSize );
			return qtrue;
		}
	}

	return qfalse;
}

/*
================
G_LoadAiScriptFile

Reads maps/<mapname>.ai into static BSS buffer s_aiScriptFileBuf so both
the player controller and all map-placed AI characters (nazi1..N, etc.)
can parse their event/attribute blocks with zero G_Alloc text overhead.
================
*/
static void G_LoadAiScriptFile( const char *filename ) {
	fileHandle_t	f;
	int				len;

	s_aiScriptFileBuf[0] = '\0';
	len = trap_FS_FOpenFile( filename, &f, FS_READ );
	if ( len <= 0 || !f ) {
		if ( f ) {
			trap_FS_FCloseFile( f );
		}
		return;
	}
	if ( len >= (int)sizeof( s_aiScriptFileBuf ) ) {
		len = (int)sizeof( s_aiScriptFileBuf ) - 1;
	}
	trap_FS_Read( s_aiScriptFileBuf, len, f );
	s_aiScriptFileBuf[len] = '\0';
	trap_FS_FCloseFile( f );

	if ( s_aiScriptFileBuf[0] ) {
		level.playerScriptText = s_aiScriptFileBuf;
	}
}

/*
================
G_Script_ScriptLoad

Loads maps/<mapname>.script, maps/<mapname>.ai (player block), and
sound/scripts/<mapname>.sounds at level initialization.
================
*/
void G_Script_ScriptLoad( void ) {
	char			mapname[MAX_QPATH];
	char			filename[MAX_QPATH];
	fileHandle_t	f;
	int				len;

	g_numSoundScriptAliases = 0;
	s_scriptChangeDepth = 0;
	s_aiScriptFileBuf[0] = '\0';
	level.scriptEntity = NULL;
	level.playerScriptText = NULL;
	level.playerScriptEnt = NULL;
	level.scriptCameraEnt = NULL;
	level.playerStartFired = qfalse;
	level.cameraInterruptFired = qfalse;

	if ( trap_FS_FOpenFile( "sound/scripts/ai.sounds", NULL, FS_READ ) > 0
		|| trap_FS_FOpenFile( "sound/scripts/general.sounds", NULL, FS_READ ) > 0 ) {
		G_ParseSoundScriptFile( "sound/scripts/ai.sounds" );
		G_ParseSoundScriptFile( "sound/scripts/combat.sounds" );
		G_ParseSoundScriptFile( "sound/scripts/general.sounds" );
		G_ParseSoundScriptFile( "sound/scripts/movers.sounds" );
	}

	if ( !G_IsRtcwArchive() ) {
		return;
	}

	trap_Cvar_VariableStringBuffer( "mapname", mapname, sizeof( mapname ) );
	if ( !mapname[0] ) {
		return;
	}

	Com_sprintf( filename, sizeof( filename ), "sound/scripts/%s.sounds", mapname );
	G_ParseSoundScriptFile( filename );

	Com_sprintf( filename, sizeof( filename ), "maps/%s.script", mapname );
	len = trap_FS_FOpenFile( filename, &f, FS_READ );
	if ( len > 0 && f ) {
		level.scriptEntity = G_Alloc( len + 1 );
		trap_FS_Read( level.scriptEntity, len, f );
		level.scriptEntity[len] = '\0';
		trap_FS_FCloseFile( f );
	} else if ( f ) {
		trap_FS_FCloseFile( f );
	}

	Com_sprintf( filename, sizeof( filename ), "maps/%s.ai", mapname );
	G_LoadAiScriptFile( filename );
}

//============================================================================
// Script Actions
//============================================================================

static qboolean G_ScriptAction_Noop( gentity_t *ent, char *params ) {
	(void)ent;
	(void)params;
	return qtrue;
}

static g_script_stack_action_t gScriptNoopAction = { "noop", G_ScriptAction_Noop };

static qboolean G_ScriptAction_GotoMarker( gentity_t *ent, char *params ) {
	char		*pString, *token;
	gentity_t	*target;
	vec3_t		vec;
	float		speed, dist;
	qboolean	wait = qfalse, turntotarget = qfalse;
	int			trType;
	int			duration, i;
	vec3_t		diff, angles;

	if ( ent && ent->s.eType == ET_AI_CHARACTER ) {
		return G_RtcwAiScriptAction_GotoMarker( ent, params, qfalse );
	}

	if ( params && ( ent->scriptStatus.scriptFlags & SCFL_GOING_TO_MARKER ) ) {
		return qfalse;
	}

	if ( !params || ent->scriptStatus.scriptStackChangeTime < level.time ) {
		if ( ent->s.pos.trTime + ent->s.pos.trDuration <= level.time ) {
			ent->scriptStatus.scriptFlags &= ~SCFL_GOING_TO_MARKER;

			BG_EvaluateTrajectory( &ent->s.apos, ent->s.apos.trTime + ent->s.apos.trDuration, ent->s.angles );
			VectorCopy( ent->s.angles, ent->s.apos.trBase );
			VectorCopy( ent->s.angles, ent->r.currentAngles );
			ent->s.apos.trTime = level.time;
			ent->s.apos.trDuration = 0;
			ent->s.apos.trType = TR_STATIONARY;
			VectorClear( ent->s.apos.trDelta );

			BG_EvaluateTrajectory( &ent->s.pos, level.time, ent->s.origin );
			VectorCopy( ent->s.origin, ent->s.pos.trBase );
			VectorCopy( ent->s.origin, ent->r.currentOrigin );
			ent->s.pos.trTime = level.time;
			ent->s.pos.trDuration = 0;
			ent->s.pos.trType = TR_STATIONARY;
			VectorClear( ent->s.pos.trDelta );

			G_Script_LinkEntity( ent );
			return qtrue;
		}
	} else {
		pString = params;
		token = COM_ParseExt( &pString, qfalse );
		if ( !token[0] ) {
			return qtrue;
		}

		target = G_Find( NULL, FOFS( targetname ), token );
		if ( !target ) {
			return qtrue;
		}

		VectorSubtract( target->r.currentOrigin, ent->r.currentOrigin, vec );

		token = COM_ParseExt( &pString, qfalse );
		if ( !token[0] ) {
			return qtrue;
		}

		speed = atof( token );
		if ( speed <= 0.0f ) {
			speed = 1.0f;
		}
		trType = TR_LINEAR_STOP;

		while ( token[0] ) {
			token = COM_ParseExt( &pString, qfalse );
			if ( token[0] ) {
				if ( !Q_stricmp( token, "accel" ) ) {
					trType = TR_ACCELERATE;
				} else if ( !Q_stricmp( token, "deccel" ) ) {
					trType = TR_DECCELERATE;
				} else if ( !Q_stricmp( token, "wait" ) ) {
					wait = qtrue;
				} else if ( !Q_stricmp( token, "turntotarget" ) ) {
					turntotarget = qtrue;
				}
			}
		}

		if ( ent->s.eType == ET_MOVER ) {
			VectorCopy( vec, ent->movedir );
			VectorCopy( ent->r.currentOrigin, ent->pos1 );
			VectorCopy( target->r.currentOrigin, ent->pos2 );
			ent->speed = speed;
			dist = Distance( ent->pos1, ent->pos2 );

			InitMover( ent );
			SetMoverState( ent, MOVER_1TO2, level.time );
			if ( trType != TR_LINEAR_STOP ) {
				ent->s.pos.trDuration = (int)( 1000.0f * dist / ( speed / 2.0f ) );
				ent->s.pos.trType = trType;
			}
			ent->reached = NULL;

			if ( !( ent->spawnflags & 2 ) ) {
				ent->s.generic1 |= RTCW_MOVER_NONSOLID;
				ent->clipmask = 0;
				ent->r.contents = 0;
			}
		} else {
			ent->s.pos.trType = TR_LINEAR_STOP;
			ent->s.pos.trTime = level.time;
			VectorCopy( ent->r.currentOrigin, ent->s.pos.trBase );
			dist = VectorNormalize( vec );
			VectorScale( vec, speed, ent->s.pos.trDelta );
			ent->s.pos.trDuration = (int)( 1000.0f * ( dist / speed ) );
		}

		if ( turntotarget ) {
			duration = ent->s.pos.trDuration;
			VectorCopy( target->s.angles, angles );
			for ( i = 0; i < 3; i++ ) {
				diff[i] = AngleSubtract( angles[i], ent->s.angles[i] );
			}
			VectorCopy( ent->s.angles, ent->s.apos.trBase );
			if ( duration > 0 ) {
				VectorScale( diff, 1000.0f / (float)duration, ent->s.apos.trDelta );
			} else {
				VectorClear( ent->s.apos.trDelta );
			}
			ent->s.apos.trDuration = duration;
			ent->s.apos.trTime = level.time;
			ent->s.apos.trType = TR_LINEAR_STOP;
		}

		if ( !wait ) {
			if ( ent->s.pos.trDuration > 0 && ( ent->s.pos.trDuration % 50 ) ) {
				float frac = (float)( ( ( ent->s.pos.trDuration / 50 ) * 50 + 50 ) - ent->s.pos.trDuration ) / (float)ent->s.pos.trDuration;
				if ( frac < 1.0f ) {
					VectorScale( ent->s.pos.trDelta, 1.0f / ( 1.0f + frac ), ent->s.pos.trDelta );
					ent->s.pos.trDuration = ( ent->s.pos.trDuration / 50 ) * 50 + 50;
				}
			}
			ent->scriptStatus.scriptFlags |= SCFL_GOING_TO_MARKER;
			return qtrue;
		}
	}

	BG_EvaluateTrajectory( &ent->s.pos, level.time, ent->r.currentOrigin );
	BG_EvaluateTrajectory( &ent->s.apos, level.time, ent->r.currentAngles );
	G_Script_LinkEntity( ent );
	return qfalse;
}

static qboolean G_ScriptAction_WalkToMarker( gentity_t *ent, char *params ) {
	if ( ent && ent->s.eType == ET_AI_CHARACTER ) {
		return G_RtcwAiScriptAction_GotoMarker( ent, params, qtrue );
	}
	return qtrue;
}

static qboolean G_ScriptAction_RunToMarker( gentity_t *ent, char *params ) {
	if ( ent && ent->s.eType == ET_AI_CHARACTER ) {
		return G_RtcwAiScriptAction_GotoMarker( ent, params, qfalse );
	}
	return qtrue;
}

static qboolean G_ScriptAction_Wait( gentity_t *ent, char *params ) {
	char	*pString, *token;
	int		duration;

	if ( ent && ent->s.eType == ET_AI_CHARACTER ) {
		return G_RtcwAiScriptAction_Wait( ent, params );
	}

	if ( !params ) {
		return qtrue;
	}
	pString = params;
	token = COM_ParseExt( &pString, qfalse );
	if ( !token[0] ) {
		return qtrue;
	}
	if ( !Q_stricmp( token, "forever" ) ) {
		return qfalse;
	}
	duration = atoi( token );
	return ( ent->scriptStatus.scriptStackChangeTime + duration < level.time );
}

static qboolean G_ScriptAction_Trigger( gentity_t *ent, char *params ) {
	gentity_t	*trent;
	char		*pString, name[MAX_QPATH], trigger[MAX_QPATH], *token;
	int			oldId;

	if ( !params ) {
		return qtrue;
	}

	pString = params;
	token = COM_ParseExt( &pString, qfalse );
	Q_strncpyz( name, token, sizeof( name ) );
	token = COM_ParseExt( &pString, qfalse );
	Q_strncpyz( trigger, token, sizeof( trigger ) );
	if ( !name[0] || !trigger[0] ) {
		return qtrue;
	}

	if ( !Q_stricmp( name, "player" ) && level.playerScriptEnt ) {
		trent = level.playerScriptEnt;
		oldId = trent->scriptStatus.scriptId;
		G_Script_ScriptEvent( trent, "trigger", trigger );
		return ( ( trent != ent ) || ( oldId == trent->scriptStatus.scriptId ) );
	}

	trent = G_Find( &g_entities[MAX_CLIENTS], FOFS( scriptName ), name );
	if ( trent ) {
		oldId = trent->scriptStatus.scriptId;
		G_Script_ScriptEvent( trent, "trigger", trigger );
		return ( ( trent != ent ) || ( oldId == trent->scriptStatus.scriptId ) );
	}

	trent = G_RtcwFindSpawnedAiByName( name );
	if ( trent ) {
		oldId = trent->scriptStatus.scriptId;
		G_Script_ScriptEvent( trent, "trigger", trigger );
		return ( ( trent != ent ) || ( oldId == trent->scriptStatus.scriptId ) );
	}

	// Unspawned AI character script target: advance cleanly
	return qtrue;
}

static qboolean G_ScriptAction_PlaySound( gentity_t *ent, char *params ) {
	char	*pString, *token;
	char	sound[MAX_QPATH];
	char	resolved[MAX_QPATH];
	int		sndIndex;

	if ( !params ) {
		return qtrue;
	}

	pString = params;
	token = COM_ParseExt( &pString, qfalse );
	if ( !token[0] ) {
		return qtrue;
	}
	Q_strncpyz( sound, token, sizeof( sound ) );

	if ( !Q_stricmp( sound, "Blank" ) || !Q_stricmp( sound, "blank.wav" ) ) {
		return qtrue;
	}

	if ( G_ResolveSoundScript( sound, resolved, sizeof( resolved ) ) ) {
		Q_strncpyz( sound, resolved, sizeof( sound ) );
	}

	sndIndex = G_SoundIndexIfExists( sound );
	if ( !sndIndex ) {
		return qtrue;
	}

	token = COM_ParseExt( &pString, qfalse );
	if ( !token[0] || Q_stricmp( token, "looping" ) ) {
		if ( ent == level.playerScriptEnt ) {
			gentity_t *tent = G_TempEntity( g_entities[0].r.currentOrigin, EV_GLOBAL_SOUND );
			tent->s.eventParm = sndIndex;
			tent->r.svFlags |= SVF_BROADCAST;
		} else {
			G_AddEvent( ent, EV_GENERAL_SOUND, sndIndex );
		}
	} else {
		ent->s.loopSound = sndIndex;
	}

	return qtrue;
}

static qboolean G_ScriptAction_StopSound( gentity_t *ent, char *params ) {
	(void)params;
	ent->s.loopSound = 0;
	G_AddEvent( ent, EV_STOPLOOPINGSOUND, 0 );
	return qtrue;
}

static qboolean G_ScriptAction_PlayAnim( gentity_t *ent, char *params ) {
	char		*pString, *token, tokens[2][MAX_QPATH];
	int			i, endtime = 0;
	qboolean	looping = qfalse, forever = qfalse;
	int			startframe, endframe, idealframe;
	int			rate = 20;

	if ( ent && ent->s.eType == ET_AI_CHARACTER ) {
		return G_RtcwAiScriptAction_PlayAnim( ent, params );
	}

	if ( !params ) {
		return qtrue;
	}

	if ( ( ent->scriptStatus.scriptFlags & SCFL_ANIMATING ) && ( ent->scriptStatus.scriptStackChangeTime == level.time ) ) {
		ent->scriptStatus.scriptFlags &= ~SCFL_ANIMATING;
	}

	pString = params;
	for ( i = 0; i < 2; i++ ) {
		token = COM_ParseExt( &pString, qfalse );
		if ( !token[0] ) {
			return qtrue;
		}
		Q_strncpyz( tokens[i], token, sizeof( tokens[i] ) );
	}

	startframe = atoi( tokens[0] );
	endframe = atoi( tokens[1] );
	if ( endframe <= startframe ) {
		ent->s.frame = startframe;
		return qtrue;
	}

	token = COM_ParseExt( &pString, qfalse );
	if ( token[0] ) {
		if ( !Q_stricmp( token, "looping" ) ) {
			looping = qtrue;
			token = COM_ParseExt( &pString, qfalse );
			if ( !token[0] ) {
				return qtrue;
			}
			if ( !Q_stricmp( token, "untilreachmarker" ) ) {
				endtime = ( level.time < ent->s.pos.trTime + ent->s.pos.trDuration ) ? ( level.time + 100 ) : 0;
			} else if ( !Q_stricmp( token, "forever" ) ) {
				ent->scriptStatus.animatingParams = params;
				ent->scriptStatus.scriptFlags |= SCFL_ANIMATING;
				endtime = level.time + 100;
				forever = qtrue;
			} else {
				endtime = ent->scriptStatus.scriptStackChangeTime + atoi( token );
			}
			token = COM_ParseExt( &pString, qfalse );
		}
		if ( token[0] && !Q_stricmp( token, "rate" ) ) {
			token = COM_ParseExt( &pString, qfalse );
			if ( token[0] && atoi( token ) > 0 ) {
				rate = atoi( token );
			}
		}
	}

	if ( !looping ) {
		endtime = ent->scriptStatus.scriptStackChangeTime + ( ( endframe - startframe ) * ( 1000 / rate ) );
	}

	idealframe = startframe + (int)floor( (float)( level.time - ent->scriptStatus.scriptStackChangeTime ) / ( 1000.0f / (float)rate ) );
	if ( looping ) {
		ent->s.frame = startframe + ( idealframe - startframe ) % ( endframe - startframe );
	} else if ( idealframe > endframe ) {
		ent->s.frame = endframe;
	} else {
		ent->s.frame = idealframe;
	}

	if ( forever ) {
		return qtrue;
	}
	return ( endtime <= level.time );
}

static qboolean G_ScriptAction_AlertEntity( gentity_t *ent, char *params ) {
	char		*pString, *token;
	gentity_t	*alertent = NULL;
	int			found = 0;

	if ( !params || !params[0] ) {
		return qtrue;
	}

	pString = params;
	token = COM_ParseExt( &pString, qfalse );
	if ( !token[0] ) {
		return qtrue;
	}

	while ( ( alertent = G_Find( alertent, FOFS( targetname ), token ) ) != NULL ) {
		found++;
		if ( alertent->scriptAlert ) {
			alertent->scriptAlert( alertent );
		} else if ( alertent->use ) {
			alertent->use( alertent, ent, ent );
		}
	}

	if ( !found ) {
		alertent = NULL;
		while ( ( alertent = G_Find( alertent, FOFS( aiName ), token ) ) != NULL ) {
			if ( alertent->scriptAlert ) {
				alertent->scriptAlert( alertent );
			} else if ( alertent->use ) {
				alertent->use( alertent, ent, ent );
			}
		}
	}

	return qtrue;
}

static qboolean G_ScriptAction_Accum( gentity_t *ent, char *params ) {
	char	*pString, *token, lastToken[MAX_QPATH];
	int		bufferIndex;

	if ( !params ) {
		return qtrue;
	}

	pString = params;
	token = COM_ParseExt( &pString, qfalse );
	if ( !token[0] ) {
		return qtrue;
	}

	bufferIndex = atoi( token );
	if ( bufferIndex < 0 || bufferIndex >= G_MAX_SCRIPT_ACCUM_BUFFERS ) {
		return qtrue;
	}

	token = COM_ParseExt( &pString, qfalse );
	if ( !token[0] ) {
		return qtrue;
	}

	Q_strncpyz( lastToken, token, sizeof( lastToken ) );
	token = COM_ParseExt( &pString, qfalse );
	if ( !token[0] ) {
		return qtrue;
	}

	if ( !Q_stricmp( lastToken, "inc" ) ) {
		ent->scriptAccumBuffer[bufferIndex] += atoi( token );
	} else if ( !Q_stricmp( lastToken, "abort_if_less_than" ) ) {
		if ( ent->scriptAccumBuffer[bufferIndex] < atoi( token ) ) {
			ent->scriptStatus.scriptStackHead = ent->scriptEvents[ent->scriptStatus.scriptEventIndex].stack.numItems;
		}
	} else if ( !Q_stricmp( lastToken, "abort_if_greater_than" ) ) {
		if ( ent->scriptAccumBuffer[bufferIndex] > atoi( token ) ) {
			ent->scriptStatus.scriptStackHead = ent->scriptEvents[ent->scriptStatus.scriptEventIndex].stack.numItems;
		}
	} else if ( !Q_stricmp( lastToken, "abort_if_not_equal" ) ) {
		if ( ent->scriptAccumBuffer[bufferIndex] != atoi( token ) ) {
			ent->scriptStatus.scriptStackHead = ent->scriptEvents[ent->scriptStatus.scriptEventIndex].stack.numItems;
		}
	} else if ( !Q_stricmp( lastToken, "abort_if_equal" ) ) {
		if ( ent->scriptAccumBuffer[bufferIndex] == atoi( token ) ) {
			ent->scriptStatus.scriptStackHead = ent->scriptEvents[ent->scriptStatus.scriptEventIndex].stack.numItems;
		}
	} else if ( !Q_stricmp( lastToken, "bitset" ) ) {
		ent->scriptAccumBuffer[bufferIndex] |= ( 1 << atoi( token ) );
	} else if ( !Q_stricmp( lastToken, "bitreset" ) ) {
		ent->scriptAccumBuffer[bufferIndex] &= ~( 1 << atoi( token ) );
	} else if ( !Q_stricmp( lastToken, "abort_if_bitset" ) ) {
		if ( ent->scriptAccumBuffer[bufferIndex] & ( 1 << atoi( token ) ) ) {
			ent->scriptStatus.scriptStackHead = ent->scriptEvents[ent->scriptStatus.scriptEventIndex].stack.numItems;
		}
	} else if ( !Q_stricmp( lastToken, "abort_if_not_bitset" ) ) {
		if ( !( ent->scriptAccumBuffer[bufferIndex] & ( 1 << atoi( token ) ) ) ) {
			ent->scriptStatus.scriptStackHead = ent->scriptEvents[ent->scriptStatus.scriptEventIndex].stack.numItems;
		}
	} else if ( !Q_stricmp( lastToken, "set" ) ) {
		ent->scriptAccumBuffer[bufferIndex] = atoi( token );
	} else if ( !Q_stricmp( lastToken, "random" ) ) {
		int limit = atoi( token );
		if ( limit > 0 ) {
			ent->scriptAccumBuffer[bufferIndex] = rand() % limit;
		}
	}

	return qtrue;
}

static qboolean G_ScriptAction_Print( gentity_t *ent, char *params ) {
	if ( params && params[0] ) {
		G_Printf( "(G_Script) %s-> %s\n", ent->scriptName ? ent->scriptName : "entity", params );
	}
	return qtrue;
}

static qboolean G_ScriptAction_FaceAngles( gentity_t *ent, char *params ) {
	char	*pString, *token;
	int		duration, i;
	vec3_t	diff;
	vec3_t	angles;
	int		trType = TR_LINEAR_STOP;

	if ( !params || !params[0] ) {
		return qtrue;
	}

	if ( ent->scriptStatus.scriptStackChangeTime == level.time ) {
		pString = params;
		for ( i = 0; i < 3; i++ ) {
			token = COM_Parse( &pString );
			if ( !token[0] ) {
				return qtrue;
			}
			angles[i] = atoi( token );
		}

		token = COM_Parse( &pString );
		if ( !token[0] ) {
			return qtrue;
		}
		if ( !Q_stricmp( token, "gototime" ) ) {
			duration = ent->s.pos.trDuration;
		} else {
			duration = atoi( token );
		}

		token = COM_Parse( &pString );
		if ( token && token[0] ) {
			if ( !Q_stricmp( token, "accel" ) ) {
				trType = TR_ACCELERATE;
			} else if ( !Q_stricmp( token, "deccel" ) ) {
				trType = TR_DECCELERATE;
			}
		}

		for ( i = 0; i < 3; i++ ) {
			diff[i] = AngleSubtract( angles[i], ent->s.angles[i] );
		}

		VectorCopy( ent->s.angles, ent->s.apos.trBase );
		if ( duration > 0 ) {
			VectorScale( diff, 1000.0f / (float)duration, ent->s.apos.trDelta );
		} else {
			VectorClear( ent->s.apos.trDelta );
		}
		ent->s.apos.trDuration = duration;
		ent->s.apos.trTime = level.time;
		ent->s.apos.trType = TR_LINEAR_STOP;

		if ( trType != TR_LINEAR_STOP && duration > 0 ) {
			for ( i = 0; i < 3; i++ ) {
				ent->s.apos.trDelta[i] = 2.0f * 1000.0f * diff[i] / (float)duration;
			}
			ent->s.apos.trType = trType;
		}
	} else if ( ent->s.apos.trTime + ent->s.apos.trDuration <= level.time ) {
		BG_EvaluateTrajectory( &ent->s.apos, ent->s.apos.trTime + ent->s.apos.trDuration, ent->s.angles );
		VectorCopy( ent->s.angles, ent->s.apos.trBase );
		VectorCopy( ent->s.angles, ent->r.currentAngles );
		ent->s.apos.trTime = level.time;
		ent->s.apos.trDuration = 0;
		ent->s.apos.trType = TR_STATIONARY;
		VectorClear( ent->s.apos.trDelta );

		G_Script_LinkEntity( ent );
		return qtrue;
	}

	BG_EvaluateTrajectory( &ent->s.apos, level.time, ent->r.currentAngles );
	G_Script_LinkEntity( ent );
	return qfalse;
}

static qboolean G_ScriptAction_ResetScript( gentity_t *ent, char *params ) {
	(void)params;
	if ( ent && ent->s.eType == ET_AI_CHARACTER ) {
		G_RtcwAiScriptAction_ResetScript( ent );
	}
	if ( level.time == ent->scriptStatus.scriptStackChangeTime ) {
		return qfalse;
	}
	return qtrue;
}

static qboolean G_ScriptAction_Halt( gentity_t *ent, char *params ) {
	(void)params;
	if ( level.time == ent->scriptStatus.scriptStackChangeTime ) {
		ent->scriptStatus.scriptFlags &= ~SCFL_GOING_TO_MARKER;

		BG_EvaluateTrajectory( &ent->s.apos, level.time, ent->s.angles );
		VectorCopy( ent->s.angles, ent->s.apos.trBase );
		VectorCopy( ent->s.angles, ent->r.currentAngles );
		ent->s.apos.trTime = level.time;
		ent->s.apos.trDuration = 0;
		ent->s.apos.trType = TR_STATIONARY;
		VectorClear( ent->s.apos.trDelta );

		BG_EvaluateTrajectory( &ent->s.pos, level.time, ent->s.origin );
		VectorCopy( ent->s.origin, ent->s.pos.trBase );
		VectorCopy( ent->s.origin, ent->r.currentOrigin );
		ent->s.pos.trTime = level.time;
		ent->s.pos.trDuration = 0;
		ent->s.pos.trType = TR_STATIONARY;
		VectorClear( ent->s.pos.trDelta );

		G_Script_LinkEntity( ent );
		return qfalse;
	}
	return qtrue;
}

static qboolean G_ScriptAction_BackupScript( gentity_t *ent, char *params ) {
	(void)params;
	if ( level.time != ent->scriptStatus.scriptStackChangeTime ) {
		ent->scriptStatusBackup = ent->scriptStatus;
	}
	return qtrue;
}

static qboolean G_ScriptAction_RestoreScript( gentity_t *ent, char *params ) {
	(void)params;
	ent->scriptStatus = ent->scriptStatusBackup;
	ent->scriptStatus.scriptStackChangeTime = level.time;
	return qfalse;
}

static qboolean G_ScriptAction_SetHealth( gentity_t *ent, char *params ) {
	char *pString, *token;
	if ( params ) {
		pString = params;
		token = COM_ParseExt( &pString, qfalse );
		if ( token[0] ) {
			ent->health = atoi( token );
		}
	}
	return qtrue;
}

static qboolean G_ScriptAction_Remove( gentity_t *ent, char *params ) {
	(void)params;
	if ( ent != level.playerScriptEnt ) {
		trap_UnlinkEntity( ent );
		G_FreeEntity( ent );
		return qfalse;
	}
	return qtrue;
}

static gentity_t *G_EnsureScriptCameraEnt( void ) {
	gentity_t *cam;

	if ( level.scriptCameraEnt && level.scriptCameraEnt->inuse ) {
		return level.scriptCameraEnt;
	}

	cam = G_Spawn();
	cam->classname = "script_camera_portal";
	cam->scriptName = "scriptcamera";
	cam->s.eType = ET_INVISIBLE;
	cam->s.apos.trType = TR_STATIONARY;
	cam->r.svFlags = SVF_NOCLIENT;
	cam->scriptStatus.scriptEventIndex = -1;
	level.scriptCameraEnt = cam;

	if ( level.scriptEntity ) {
		G_Script_ScriptParse( cam );
		if ( cam->numScriptEvents > 0 ) {
			G_Script_ScriptEvent( cam, "spawn", "" );
		}
	}
	return cam;
}

static qboolean G_ReadInitialCameraOrigin( const char *camPath, vec3_t outOrigin ) {
	static char		camBuf[16384];
	fileHandle_t	f;
	int				len;
	char			*p, *tok;

	len = trap_FS_FOpenFile( camPath, &f, FS_READ );
	if ( len <= 0 || !f ) {
		if ( f ) {
			trap_FS_FCloseFile( f );
		}
		return qfalse;
	}
	if ( len >= (int)sizeof( camBuf ) ) {
		len = (int)sizeof( camBuf ) - 1;
	}
	trap_FS_Read( camBuf, len, f );
	camBuf[len] = '\0';
	trap_FS_FCloseFile( f );

	p = camBuf;
	while ( 1 ) {
		tok = COM_ParseExt( &p, qtrue );
		if ( !tok[0] ) {
			break;
		}
		if ( !strcmp( tok, "(" ) ) {
			outOrigin[0] = atof( COM_ParseExt( &p, qfalse ) );
			outOrigin[1] = atof( COM_ParseExt( &p, qfalse ) );
			outOrigin[2] = atof( COM_ParseExt( &p, qfalse ) );
			return qtrue;
		}
	}
	return qfalse;
}

void G_StartPlayerCamera( gentity_t *player, const char *camName, qboolean startBlack ) {
	char		lname[MAX_QPATH];
	char		camPath[MAX_QPATH];
	gentity_t	*camEnt;
	vec3_t		initOrg;

	if ( !player || !player->inuse || !player->client || !camName || !camName[0] ) {
		return;
	}

	COM_StripExtension( camName, lname, sizeof( lname ) );
	Com_sprintf( camPath, sizeof( camPath ), "cameras/%s.camera", lname );

	if ( !G_ReadInitialCameraOrigin( camPath, initOrg ) ) {
		if ( level.playerScriptEnt && !level.cameraInterruptFired ) {
			level.cameraInterruptFired = qtrue;
			G_Script_ScriptEvent( level.playerScriptEnt, "trigger", "camerainterrupt" );
		}
		return;
	}

	level.cameraInterruptFired = qfalse;
	camEnt = G_EnsureScriptCameraEnt();
	camEnt->r.svFlags |= SVF_PORTAL;
	camEnt->r.svFlags &= ~SVF_NOCLIENT;
	G_SetOrigin( camEnt, player->client->ps.origin );
	VectorCopy( initOrg, player->client->cameraOrigin );
	VectorCopy( initOrg, camEnt->s.origin2 );
	trap_LinkEntity( camEnt );

	player->client->cameraPortal = camEnt;
	player->client->ps.eFlags |= EF_VIEWING_CAMERA;
	player->s.eFlags |= EF_VIEWING_CAMERA;
	player->r.svFlags &= ~SVF_NOCLIENT;

	trap_SendServerCommand( (int)( player - g_entities ),
		va( "startCam \"%s\" %d", lname, startBlack ? 1 : 0 ) );
}

void G_StopPlayerCamera( gentity_t *player, qboolean sendClientCmd ) {
	if ( !player || !player->client ) {
		return;
	}

	if ( player->client->cameraPortal ) {
		gentity_t *camEnt = player->client->cameraPortal;
		player->client->cameraPortal = NULL;

		G_Script_ScriptEvent( camEnt, "stopcam", "" );
		G_PlayerScript_Event( "stopcam", "" );

		camEnt->r.svFlags &= ~SVF_PORTAL;
		camEnt->r.svFlags |= SVF_NOCLIENT;
		trap_UnlinkEntity( camEnt );
	}

	player->client->ps.eFlags &= ~EF_VIEWING_CAMERA;
	player->s.eFlags &= ~EF_VIEWING_CAMERA;
	if ( !player->client->noclip && player->client->ps.stats[STAT_HEALTH] > 0 ) {
		player->client->ps.pm_type = PM_NORMAL;
	}

	if ( sendClientCmd ) {
		trap_SendServerCommand( (int)( player - g_entities ), "stopCam" );
	}
}

static qboolean G_ScriptAction_StartCam( gentity_t *ent, char *params ) {
	char *pString, *token;

	(void)ent;
	if ( !params || !params[0] ) {
		return qtrue;
	}
	pString = params;
	token = COM_ParseExt( &pString, qfalse );
	if ( token[0] && g_entities[0].inuse && g_entities[0].client ) {
		G_StartPlayerCamera( &g_entities[0], token, qfalse );
	}
	return qtrue;
}

static qboolean G_ScriptAction_StartCamBlack( gentity_t *ent, char *params ) {
	char *pString, *token;

	(void)ent;
	if ( !params || !params[0] ) {
		return qtrue;
	}
	pString = params;
	token = COM_ParseExt( &pString, qfalse );
	if ( token[0] && g_entities[0].inuse && g_entities[0].client ) {
		G_StartPlayerCamera( &g_entities[0], token, qtrue );
	}
	return qtrue;
}

static qboolean G_ScriptAction_StopCam( gentity_t *ent, char *params ) {
	(void)ent;
	(void)params;
	if ( g_entities[0].inuse && g_entities[0].client ) {
		G_StopPlayerCamera( &g_entities[0], qtrue );
	}
	return qtrue;
}

static qboolean G_ScriptAction_TagConnect( gentity_t *ent, char *params ) {
	char		*pString, *token;
	char		parentName[MAX_QPATH];
	gentity_t	*parent;
	int			len;

	if ( !ent || !params || !params[0] ) {
		return qtrue;
	}

	pString = params;
	token = COM_Parse( &pString );
	if ( !token[0] ) {
		return qtrue;
	}
	Q_strncpyz( parentName, token, sizeof( parentName ) );

	parent = G_Find( NULL, FOFS( targetname ), parentName );
	if ( !parent ) {
		parent = G_Find( NULL, FOFS( scriptName ), parentName );
		if ( !parent ) {
			G_Printf( S_COLOR_YELLOW "WARNING: attachtotag unable to find parent \"%s\"\n", parentName );
			return qtrue;
		}
	}

	token = COM_Parse( &pString );
	if ( !token[0] ) {
		return qtrue;
	}

	ent->tagParent = parent;
	len = (int)strlen( token ) + 1;
	ent->tagName = G_Alloc( len );
	Q_strncpyz( ent->tagName, token, len );

	G_ProcessTagConnect( ent, qtrue );
	return qtrue;
}

static qboolean G_RtcwMusicTrackExists( const char *track, char *outPath, int outSize ) {
	if ( !track || !track[0] ) {
		return qfalse;
	}
	if ( trap_FS_FOpenFile( track, NULL, FS_READ ) > 0 ) {
		Q_strncpyz( outPath, track, outSize );
		return qtrue;
	}
	Com_sprintf( outPath, outSize, "%s.wav", track );
	return ( trap_FS_FOpenFile( outPath, NULL, FS_READ ) > 0 ) ? qtrue : qfalse;
}

static qboolean G_ScriptAction_MusicStart( gentity_t *ent, char *params ) {
	char *pString, *token;
	char resolved[MAX_QPATH];

	(void)ent;
	if ( !params || !params[0] ) {
		return qtrue;
	}
	pString = params;
	token = COM_ParseExt( &pString, qfalse );
	if ( G_RtcwMusicTrackExists( token, resolved, sizeof( resolved ) ) ) {
		trap_SendServerCommand( -1, va( "mu_start \"%s\"", resolved ) );
	}
	return qtrue;
}

static qboolean G_ScriptAction_MusicPlay( gentity_t *ent, char *params ) {
	char *pString, *token;
	char resolved[MAX_QPATH];

	(void)ent;
	if ( !params || !params[0] ) {
		return qtrue;
	}
	pString = params;
	token = COM_ParseExt( &pString, qfalse );
	if ( G_RtcwMusicTrackExists( token, resolved, sizeof( resolved ) ) ) {
		trap_SendServerCommand( -1, va( "mu_play \"%s\"", resolved ) );
	}
	return qtrue;
}

static qboolean G_ScriptAction_MusicStop( gentity_t *ent, char *params ) {
	(void)ent;
	(void)params;
	trap_SendServerCommand( -1, "mu_stop" );
	return qtrue;
}

static qboolean G_ScriptAction_Cvar( gentity_t *ent, char *params ) {
	char *pString, *tok;
	char cvarName[MAX_QPATH];
	char cvarValue[MAX_QPATH];

	(void)ent;
	if ( !params || !params[0] ) {
		return qtrue;
	}
	pString = params;
	tok = COM_ParseExt( &pString, qfalse );
	if ( !tok[0] ) {
		return qtrue;
	}
	Q_strncpyz( cvarName, tok, sizeof( cvarName ) );
	tok = COM_ParseExt( &pString, qfalse );
	Q_strncpyz( cvarValue, tok, sizeof( cvarValue ) );
	trap_Cvar_Set( cvarName, cvarValue );
	return qtrue;
}

static qboolean G_ScriptAction_ObjectiveMet( gentity_t *ent, char *params ) {
	char *pString, *tok;
	int num;
	qboolean noDisplay = qfalse;

	(void)ent;
	if ( params && params[0] ) {
		pString = params;
		tok = COM_ParseExt( &pString, qfalse );
		num = atoi( tok );
		tok = COM_ParseExt( &pString, qfalse );
		if ( tok[0] && !Q_stricmp( tok, "nodisplay" ) ) {
			noDisplay = qtrue;
		}
		if ( num >= 1 && num <= 16 && level.playerScriptEnt ) {
			int bit = ( 1 << ( num - 1 ) );
			if ( !( level.playerScriptEnt->count & bit ) ) {
				level.playerScriptEnt->count |= bit;
				trap_Cvar_Set( va( "g_objective%d", num ), "1" );
				if ( !noDisplay ) {
					trap_Cvar_Set( "cg_youGotMail", "2" );
					trap_SendServerCommand( -1, va( "print \"^2Objective #%d Accomplished!\n\"", num ) );
				}
			}
		}
	}
	return qtrue;
}

static qboolean G_ScriptAction_FoundSecret( gentity_t *ent, char *params ) {
	(void)ent;
	(void)params;
	level.numSecretsFound++;
	trap_SendServerCommand( -1, "cp \"You found a Secret Area!\n\"" );
	trap_SendServerCommand( -1, "print \"^3You found a Secret Area!\n\"" );
	return qtrue;
}

static qboolean G_ScriptAction_GiveInventory( gentity_t *ent, char *params ) {
	gentity_t *recipient = ent == level.playerScriptEnt ? &g_entities[0] : ent;
	int i;
	char *text, *name;

	if ( !recipient || !recipient->inuse || !recipient->client || !params ) {
		return qtrue;
	}
	text = params;
	name = COM_ParseExt( &text, qfalse );
	for ( i = 1; i < bg_numItems; i++ ) {
		gitem_t *item = &bg_itemlist[i];
		if ( !Q_stricmp( name, item->classname ) || !Q_stricmp( params, item->pickup_name ) ) {
			if ( item->giType == IT_KEY && item->giTag >= 0 && item->giTag < 16 ) {
				recipient->client->ps.stats[STAT_KEYS] |= 1 << item->giTag;
				G_EnsureItemRegistered( item );
			}
			return qtrue;
		}
	}
	G_Printf( S_COLOR_YELLOW "WARNING: giveinventory: unknown item %s\n", params );
	return qtrue;
}

#define RTCW_PERSIST_MAGIC 0x57535052 /* 'RPSW' */

typedef struct {
	int		magic;
	int		persId;
	char	nextMap[MAX_QPATH];
	int		health;
	int		armor;
	int		weapon;
	int		weapons[MAX_WEAPONS / ( sizeof( int ) * 8 )];
	int		ammo[MAX_WEAPONS];
	int		ammoclip[MAX_WEAPONS];
	int		holdable;
	int		sprintTime;
	int		noFatigue;
	int		keys;		// appended to accept existing part047-053 campaign files
} rtcwPersistPlayer_t;

qboolean G_RtcwSavePersistant( const char *nextMap ) {
	rtcwPersistPlayer_t	data;
	fileHandle_t		f;
	gentity_t			*player;
	gclient_t			*cl;

	if ( !nextMap || !nextMap[0] ) {
		return qfalse;
	}
	player = &g_entities[0];
	if ( !player->inuse || !player->client ) {
		return qfalse;
	}
	cl = player->client;

	memset( &data, 0, sizeof( data ) );
	data.magic = RTCW_PERSIST_MAGIC;
	data.persId = ( trap_Milliseconds() & 0x3fffffff ) ^ ( ( level.time + 1 ) * 2654435761u & 0x3fffffff );
	if ( data.persId == 0 ) {
		data.persId = 1;
	}
	Q_strncpyz( data.nextMap, nextMap, sizeof( data.nextMap ) );

	data.health = player->health > 0 ? player->health : cl->ps.stats[STAT_HEALTH];
	if ( data.health < 1 ) {
		data.health = 100;
	}
	data.armor = cl->ps.stats[STAT_ARMOR];
	data.weapon = cl->ps.weapon;
	memcpy( data.weapons, cl->ps.weapons, sizeof( data.weapons ) );
	memcpy( data.ammo, cl->ps.ammo, sizeof( data.ammo ) );
	memcpy( data.ammoclip, cl->ps.ammoclip, sizeof( data.ammoclip ) );
	data.holdable = cl->ps.stats[STAT_HOLDABLE_ITEM];
	data.sprintTime = cl->ps.stats[STAT_SPRINTTIME];
	data.noFatigue = cl->ps.powerups[PW_NOFATIGUE];
	data.keys = cl->ps.stats[STAT_KEYS];

	if ( trap_FS_FOpenFile( "save/current.psw", &f, FS_WRITE ) < 0 ) {
		G_Printf( S_COLOR_YELLOW "WARNING: G_RtcwSavePersistant: could not open save/current.psw\n" );
		return qfalse;
	}
	trap_FS_Write( &data, sizeof( data ), f );
	trap_FS_FCloseFile( f );

	trap_Cvar_Set( "persid", va( "%i", data.persId ) );
	return qtrue;
}

qboolean G_RtcwLoadPersistant( gentity_t *ent ) {
	rtcwPersistPlayer_t	data;
	fileHandle_t		f;
	int					len;
	int					expectedPersId;
	char				currentMap[MAX_QPATH];
	gclient_t			*cl;
	int					w;

	if ( !ent || !ent->client ) {
		return qfalse;
	}

	expectedPersId = trap_Cvar_VariableIntegerValue( "persid" );
	if ( expectedPersId == 0 ) {
		return qfalse;
	}

	// Consume persid so manual map loads later do not stale-load old campaign data
	trap_Cvar_Set( "persid", "0" );

	len = trap_FS_FOpenFile( "save/current.psw", &f, FS_READ );
	if ( len < (int)sizeof( data ) - (int)sizeof( data.keys ) ) {
		if ( len >= 0 && f ) {
			trap_FS_FCloseFile( f );
		}
		return qfalse;
	}

	memset( &data, 0, sizeof( data ) );
	trap_FS_Read( &data, len < (int)sizeof( data ) ? len : (int)sizeof( data ), f );
	trap_FS_FCloseFile( f );

	if ( data.magic != RTCW_PERSIST_MAGIC || data.persId != expectedPersId ) {
		return qfalse;
	}

	trap_Cvar_VariableStringBuffer( "mapname", currentMap, sizeof( currentMap ) );
	if ( Q_stricmp( currentMap, data.nextMap ) != 0 ) {
		return qfalse;
	}

	level.campaignEntryPersId = expectedPersId;
	cl = ent->client;
	ent->health = data.health;
	cl->ps.stats[STAT_HEALTH] = data.health;
	cl->ps.stats[STAT_ARMOR] = data.armor;
	memcpy( cl->ps.weapons, data.weapons, sizeof( cl->ps.weapons ) );
	memcpy( cl->ps.ammo, data.ammo, sizeof( cl->ps.ammo ) );
	memcpy( cl->ps.ammoclip, data.ammoclip, sizeof( cl->ps.ammoclip ) );
	cl->ps.stats[STAT_HOLDABLE_ITEM] = data.holdable;
	cl->ps.stats[STAT_SPRINTTIME] = ( data.sprintTime > 0 ) ? data.sprintTime : RTCW_SPRINTTIME;
	cl->ps.powerups[PW_NOFATIGUE] = data.noFatigue;
	cl->ps.stats[STAT_KEYS] |= data.keys & 0xffff;

	if ( data.weapon > WP_NONE && data.weapon < WP_NUM_WEAPONS && BG_PlayerHasWeapon( &cl->ps, data.weapon ) ) {
		cl->ps.weapon = data.weapon;
		cl->ps.weaponstate = WEAPON_READY;
	}

	for ( w = 1; w < WP_NUM_WEAPONS; w++ ) {
		if ( BG_PlayerHasWeapon( &cl->ps, w ) ) {
			G_EnsureItemRegistered( BG_FindItemForWeapon( w ) );
		}
	}

	trap_SetConfigstring( CS_SCREENFADE, va( "0 %i 600", level.time ) );
	return qtrue;
}

static qboolean G_ScriptAction_ObjectivesNeeded( gentity_t *ent, char *params ) {
	char *pString, *tok;

	(void)ent;
	if ( params && params[0] ) {
		pString = params;
		tok = COM_ParseExt( &pString, qfalse );
		if ( tok[0] ) {
			level.numObjectives = atoi( tok );
		}
	}
	return qtrue;
}

static qboolean G_ScriptAction_SavePersistant( gentity_t *ent, char *params ) {
	char *pString, *mapTok;

	(void)ent;
	if ( params && params[0] ) {
		pString = params;
		mapTok = COM_ParseExt( &pString, qfalse );
		if ( mapTok[0] ) {
			G_RtcwSavePersistant( mapTok );
		}
	}
	return qtrue;
}

static qboolean G_ScriptAction_MissionFailed( gentity_t *ent, char *params ) {
	static const char *reasons[] = {
		"", "You Killed a Civilian", "You Killed a Kreisau Agent",
		"You Killed Kessler", "You Killed Karl", "You Have Been Detected",
		"Rocket Launched", "The Scientist Has Been Killed"
	};
	char *p = params, *token;
	int seconds = 6, reason = 0;
	(void)ent;
	if ( level.missionFailed ) {
		return qtrue;
	}
	if ( p && p[0] ) {
		token = COM_ParseExt( &p, qfalse );
		if ( token[0] ) seconds = atoi( token );
		token = COM_ParseExt( &p, qfalse );
		if ( token[0] ) reason = atoi( token );
	}
	seconds = Com_Clamp( 0, 60, seconds );
	if ( reason < 0 || reason >= ARRAY_LEN( reasons ) ) reason = 0;
	level.missionFailed = qtrue;
	level.changeLevelPending = qtrue;
	level.changeLevelEndgame = qfalse;
	level.changeLevelStartTime = level.time;
	level.changeLevelTime = level.time + 1000 + seconds * 1000;
	trap_Cvar_VariableStringBuffer( "mapname", level.nextMapName, sizeof( level.nextMapName ) );
	// Full RTCW savegames are not implemented yet. Restart the mission, restoring
	// the campaign entry inventory when a valid transition record is available.
	trap_Cvar_Set( "persid", va( "%d", level.campaignEntryPersId ) );
	trap_SendServerCommand( -1, "mu_stop" );
	trap_SendServerCommand( -1, "mu_play sound/music/l_failed_1.wav" );
	trap_SendServerCommand( -1, va( "cp \"Mission Failed\n%s\"", reasons[reason] ) );
	G_Printf( "Mission Failed: %s; restarting %s in %d ms\n", reasons[reason],
		level.nextMapName, 1000 + seconds * 1000 );
	trap_SetConfigstring( CS_SCREENFADE, va( "1 %i %i", level.time + 250, seconds * 1000 ) );
	return qtrue;
}

static qboolean G_ScriptAction_EndGame( gentity_t *ent, char *params ) {
	(void)ent;
	(void)params;
	if ( !level.changeLevelPending ) {
		level.changeLevelPending = qtrue;
		level.changeLevelEndgame = qtrue;
		level.changeLevelStartTime = level.time;
		level.changeLevelTime = level.time + 1500;
		trap_SetConfigstring( CS_SCREENFADE, va( "1 %i 1200", level.time + 100 ) );
	}
	return qtrue;
}

static qboolean G_ScriptAction_EndRound( gentity_t *ent, char *params ) {
	(void)ent;
	(void)params;
	LogExit( "Wolf EndRound." );
	return qtrue;
}

static qboolean G_ScriptAction_ChangeLevel( gentity_t *ent, char *params ) {
	char			*pString;
	char			*tok;
	char			mapName[MAX_QPATH];
	qboolean		savePersist;
	qboolean		silent;
	qboolean		endgame;
	qboolean		hasExplicitTime;
	int				exitTime;
	int				delayMs;
	int				i;
	fileHandle_t	bspFile;

	(void)ent;
	if ( !params || !params[0] ) {
		return qtrue;
	}
	if ( level.changeLevelPending ) {
		return qtrue;
	}
	if ( g_entities[0].inuse && g_entities[0].client && g_entities[0].health <= 0 ) {
		return qtrue;
	}

	pString = params;
	tok = COM_ParseExt( &pString, qfalse );
	if ( !tok[0] ) {
		return qtrue;
	}
	Q_strncpyz( mapName, tok, sizeof( mapName ) );

	savePersist = qfalse;
	silent = qfalse;
	hasExplicitTime = qfalse;
	exitTime = 2200;

	while ( 1 ) {
		tok = COM_ParseExt( &pString, qfalse );
		if ( !tok[0] ) {
			break;
		}
		if ( !Q_stricmp( tok, "persistent" ) || !Q_stricmp( tok, "persistant" ) ) {
			savePersist = qtrue;
		} else if ( !Q_stricmp( tok, "silent" ) ) {
			silent = qtrue;
		} else if ( tok[0] >= '0' && tok[0] <= '9' ) {
			hasExplicitTime = qtrue;
			exitTime = atoi( tok );
		}
	}

	endgame = ( Q_stricmp( mapName, "gamefinished" ) == 0 ) ? qtrue : qfalse;

	if ( !endgame ) {
		// Enforce required mission objectives during normal play (unless noclip/setviewpos was used)
		if ( level.numObjectives > 0 && level.playerScriptEnt
			&& g_entities[0].inuse && g_entities[0].client
			&& !g_entities[0].client->noclip && !level.playerUsedTeleportCheat ) {
			for ( i = 0; i < level.numObjectives && i < 16; i++ ) {
				if ( !( level.playerScriptEnt->count & ( 1 << i ) ) ) {
					if ( level.time >= level.nextObjectiveWarnTime ) {
						level.nextObjectiveWarnTime = level.time + 3000;
						trap_SendServerCommand( -1, "cp \"Objectives Not Complete!\n\"" );
						trap_SendServerCommand( -1, "print \"^3Objectives Not Complete!\n\"" );
					}
					return qtrue;
				}
			}
		}

		bspFile = 0;
		if ( trap_FS_FOpenFile( va( "maps/%s.bsp", mapName ), &bspFile, FS_READ ) < 0 ) {
			if ( level.time >= level.nextObjectiveWarnTime ) {
				level.nextObjectiveWarnTime = level.time + 5000;
				G_Printf( S_COLOR_YELLOW "WARNING: changelevel cannot find maps/%s.bsp\n", mapName );
			}
			return qtrue;
		}
		if ( bspFile ) {
			trap_FS_FCloseFile( bspFile );
		}

		if ( savePersist ) {
			G_RtcwSavePersistant( mapName );
		}
	}

	if ( hasExplicitTime && exitTime <= 500 ) {
		delayMs = exitTime < 50 ? 50 : exitTime;
	} else if ( silent ) {
		delayMs = ( hasExplicitTime && exitTime < 1500 ) ? exitTime : 1200;
	} else {
		delayMs = ( hasExplicitTime && exitTime < 2200 ) ? exitTime : 2200;
	}

	level.changeLevelPending = qtrue;
	level.changeLevelEndgame = endgame;
	Q_strncpyz( level.nextMapName, mapName, sizeof( level.nextMapName ) );
	level.changeLevelStartTime = level.time;
	level.changeLevelTime = level.time + delayMs;

	if ( g_entities[0].inuse && g_entities[0].client ) {
		g_entities[0].flags |= FL_GODMODE;
		VectorClear( g_entities[0].client->ps.velocity );
	}

	if ( !silent && !endgame ) {
		trap_SendServerCommand( -1, "mu_play sound/music/l_complete_1.wav" );
		trap_SendServerCommand( -1, va( "cp \"Mission Complete!\nLoading %s...\n\"", mapName ) );
		trap_SendServerCommand( -1, va( "print \"^2Mission Complete! Loading %s...\n\"", mapName ) );
	} else if ( endgame ) {
		trap_SendServerCommand( -1, "cp \"Victory! Mission Accomplished!\n\"" );
		trap_SendServerCommand( -1, "print \"^2Victory! Mission Accomplished!\n\"" );
	}

	if ( delayMs >= 250 ) {
		trap_SetConfigstring( CS_SCREENFADE, va( "1 %i %i", level.time + 100, delayMs - 150 ) );
	}

	return qtrue;
}

static g_script_stack_action_t gScriptActions[] = {
	{ "gotomarker",				G_ScriptAction_GotoMarker },
	{ "walktomarker",			G_ScriptAction_WalkToMarker },
	{ "runtomarker",			G_ScriptAction_RunToMarker },
	{ "crouchtomarker",          G_RtcwAiScriptAction_CrouchToMarker },
	{ "gotocast",                G_RtcwAiScriptAction_GotoCast },
	{ "runtocast",               G_RtcwAiScriptAction_GotoCast },
	{ "walktocast",              G_RtcwAiScriptAction_WalkToCast },
	{ "crouchtocast",             G_RtcwAiScriptAction_CrouchToCast },
	{ "followcast",              G_RtcwAiScriptAction_FollowCast },
	{ "godmode",                 G_RtcwAiScriptAction_GodMode },
	{ "noaidamage",              G_RtcwAiScriptAction_NoAIDamage },
	{ "knockback",               G_RtcwAiScriptAction_KnockBack },
	{ "facetargetangles",		G_RtcwAiScriptAction_FaceTargetAngles },
	{ "playsound",				G_ScriptAction_PlaySound },
	{ "playanim",				G_ScriptAction_PlayAnim },
	{ "clearanim",				G_RtcwAiScriptAction_ClearAnim },
	{ "wait",					G_ScriptAction_Wait },
	{ "trigger",				G_ScriptAction_Trigger },
	{ "alertentity",			G_ScriptAction_AlertEntity },
	{ "accum",					G_ScriptAction_Accum },
	{ "print",					G_ScriptAction_Print },
	{ "faceangles",				G_ScriptAction_FaceAngles },
	{ "resetscript",			G_ScriptAction_ResetScript },
	{ "halt",					G_ScriptAction_Halt },
	{ "stopsound",				G_ScriptAction_StopSound },
	{ "backupscript",			G_ScriptAction_BackupScript },
	{ "restorescript",			G_ScriptAction_RestoreScript },
	{ "sethealth",				G_ScriptAction_SetHealth },
	{ "remove",					G_ScriptAction_Remove },
	{ "startcam",				G_ScriptAction_StartCam },
	{ "startcamblack",			G_ScriptAction_StartCamBlack },
	{ "stopcam",				G_ScriptAction_StopCam },
	{ "stopcamblack",			G_ScriptAction_StopCam },
	{ "attachtotag",			G_ScriptAction_TagConnect },
	{ "missionfailed",			G_ScriptAction_MissionFailed },
	{ "missionsuccess",			G_ScriptAction_ObjectiveMet },
	{ "objectivemet",			G_ScriptAction_ObjectiveMet },
	{ "objectivesneeded",		G_ScriptAction_ObjectivesNeeded },
	{ "foundsecret",			G_ScriptAction_FoundSecret },
	{ "abort_if_loadgame",		G_ScriptAction_Noop },
	{ "cvar",					G_ScriptAction_Cvar },
	{ "giveweapon",				G_RtcwAiScriptAction_GiveWeapon },
	{ "takeweapon",				G_RtcwAiScriptAction_TakeWeapon },
	{ "selectweapon",			G_RtcwAiScriptAction_SelectWeapon },
	{ "suggestweapon",			G_RtcwAiScriptAction_SuggestWeapon },
	{ "giveinventory",			G_ScriptAction_GiveInventory },
	{ "setammo",				G_RtcwAiScriptAction_SetAmmo },
	{ "setclip",				G_RtcwAiScriptAction_SetClip },
	{ "setarmor",				G_RtcwAiScriptAction_SetArmor },
	{ "statetype",				G_RtcwAiScriptAction_StateType },
	{ "movetype",				G_RtcwAiScriptAction_MoveType },
	{ "nosight",				G_RtcwAiScriptAction_NoSight },
	{ "sight",					G_RtcwAiScriptAction_Sight },
	{ "noattack",				G_RtcwAiScriptAction_NoAttack },
	{ "attack",					G_RtcwAiScriptAction_Attack },
	{ "fireattarget",			G_RtcwAiScriptAction_FireAtTarget },
	{ "attrib",					G_RtcwAiScriptAction_Attrib },
	{ "deny",					G_RtcwAiScriptAction_Deny },
	{ "explicit_routing",		G_RtcwAiScriptAction_ExplicitRouting },
	{ "noavoid",				G_RtcwAiScriptAction_NoAvoid },
	{ "avoid",					G_RtcwAiScriptAction_Avoid },
	{ "anim_condition",			G_RtcwAiScriptAction_AnimCondition },
	{ "headlook",				G_RtcwAiScriptAction_HeadLook },
	{ "zoom",					G_ScriptAction_Noop },
	{ "savepersistant",			G_ScriptAction_SavePersistant },
	{ "endgame",				G_ScriptAction_EndGame },
	{ "wm_endround",			G_ScriptAction_EndRound },
	{ "changelevel",			G_ScriptAction_ChangeLevel },
	{ "teleport",				G_RtcwAiScriptAction_Teleport },
	{ "mount",					G_RtcwAiScriptAction_Mount },
	{ "unmount",				G_RtcwAiScriptAction_Unmount },
	{ "mu_start",				G_ScriptAction_MusicStart },
	{ "mu_play",				G_ScriptAction_MusicPlay },
	{ "mu_stop",				G_ScriptAction_MusicStop },
	{ "mu_fade",				G_ScriptAction_Noop },
	{ "mu_queue",				G_ScriptAction_MusicStart },
	{ NULL,						NULL }
};

static qboolean G_Script_EventMatch_StringEqual( g_script_event_t *event, char *eventParm ) {
	if ( eventParm && event->params && !Q_stricmp( event->params, eventParm ) ) {
		return qtrue;
	}
	return qfalse;
}

static qboolean G_Script_EventMatch_IntInRange( g_script_event_t *event, char *eventParm ) {
	char	*pString, *token;
	int		int1, int2, eInt;

	if ( !eventParm || !event->params ) {
		return qfalse;
	}
	pString = eventParm;
	token = COM_ParseExt( &pString, qfalse );
	int1 = atoi( token );
	token = COM_ParseExt( &pString, qfalse );
	int2 = atoi( token );
	eInt = atoi( event->params );

	return ( eInt > int1 && eInt <= int2 );
}

static g_script_event_define_t gScriptEvents[] = {
	{ "spawn",						NULL },
	{ "playerstart",				NULL },
	{ "trigger",					G_Script_EventMatch_StringEqual },
	{ "pain",						G_Script_EventMatch_IntInRange },
	{ "death",						G_Script_EventMatch_StringEqual },
	{ "activate",					G_Script_EventMatch_StringEqual },
	{ "stopcam",					NULL },
	{ "enemysight",					G_Script_EventMatch_StringEqual },
	{ "sight",						G_Script_EventMatch_StringEqual },
	{ "bulletimpact",				NULL },
	{ "inspectsoundstart",			NULL },
	{ "inspectfriendlycombatstart",	NULL },
	{ "inspectbodystart",			G_Script_EventMatch_StringEqual },
	{ "inspectbodyend",				G_Script_EventMatch_StringEqual },
	{ "attacksound",				NULL },
	{ "avoiddanger",				G_Script_EventMatch_StringEqual },
	{ "blocked",					G_Script_EventMatch_StringEqual },
	{ "statechange",				G_Script_EventMatch_StringEqual },
	{ "forced_mg42_unmount",		NULL },
	{ NULL,							NULL }
};

static int G_Script_EventForString( const char *string ) {
	int i;
	for ( i = 0; gScriptEvents[i].eventStr; i++ ) {
		if ( !Q_stricmp( string, gScriptEvents[i].eventStr ) ) {
			return i;
		}
	}
	return -1;
}

static g_script_stack_action_t *G_Script_ActionForString( const char *string ) {
	int i;
	for ( i = 0; gScriptActions[i].actionString; i++ ) {
		if ( !Q_stricmp( string, gScriptActions[i].actionString ) ) {
			return &gScriptActions[i];
		}
	}
	return &gScriptNoopAction;
}

/*
================
G_Script_ScriptParse
================
*/
void G_Script_ScriptParse( gentity_t *ent ) {
	const char				*blockName;
	char					*pScript;
	char					*token;
	qboolean				buildScript;
	qboolean				inScript;
	int						bracketLevel;
	int						numEventItems;
	int						eventNum;
	char					params[MAX_QPATH];
	g_script_event_t		*curEvent;
	g_script_stack_action_t	*action;

	if ( !ent ) {
		return;
	}
	if ( ent == level.playerScriptEnt ) {
		blockName = "player";
		pScript = s_aiScriptFileBuf[0] ? s_aiScriptFileBuf : level.playerScriptText;
	} else if ( ent->s.eType == ET_AI_CHARACTER && ent->aiName && ent->aiName[0] ) {
		blockName = ent->aiName;
		pScript = s_aiScriptFileBuf[0] ? s_aiScriptFileBuf : NULL;
	} else if ( ent->scriptName && ent->scriptName[0] ) {
		blockName = ent->scriptName;
		pScript = level.scriptEntity;
	} else {
		return;
	}
	if ( !pScript ) {
		return;
	}

	buildScript = qtrue;
	inScript = qfalse;
	bracketLevel = 0;
	numEventItems = 0;

	memset( g_temp_events, 0, sizeof( g_temp_events ) );

	while ( 1 ) {
		token = COM_ParseExt( &pScript, qtrue );
		if ( !token[0] ) {
			break;
		}

		if ( !inScript ) {
			if ( token[0] == '}' ) {
				continue;
			}
			buildScript = ( Q_stricmp( token, blockName ) == 0 );
			token = COM_ParseExt( &pScript, qtrue );
			if ( token[0] != '{' ) {
				continue;
			}
			inScript = qtrue;
			bracketLevel = 1;

			if ( !buildScript ) {
				while ( bracketLevel > 0 ) {
					token = COM_ParseExt( &pScript, qtrue );
					if ( !token[0] ) {
						break;
					}
					if ( token[0] == '{' ) {
						bracketLevel++;
					} else if ( token[0] == '}' ) {
						bracketLevel--;
					}
				}
				inScript = qfalse;
			}
			continue;
		}

		if ( token[0] == '}' ) {
			bracketLevel--;
			if ( bracketLevel <= 0 ) {
				inScript = qfalse;
				break;
			}
			continue;
		}

		if ( ent->s.eType == ET_AI_CHARACTER && !Q_stricmp( token, "attributes" ) ) {
			token = COM_ParseExt( &pScript, qtrue );
			if ( token[0] == '{' ) {
				while ( 1 ) {
					char attrKey[MAX_QPATH];
					char attrVal[MAX_QPATH];
					token = COM_ParseExt( &pScript, qtrue );
					if ( !token[0] || token[0] == '}' ) {
						break;
					}
					Q_strncpyz( attrKey, token, sizeof( attrKey ) );
					token = COM_ParseExt( &pScript, qfalse );
					Q_strncpyz( attrVal, token, sizeof( attrVal ) );
					G_RtcwAiApplyScriptAttribute( ent, attrKey, attrVal );
					SkipRestOfLine( &pScript );
				}
			}
			continue;
		}

		eventNum = G_Script_EventForString( token );
		if ( eventNum < 0 ) {
			// Skip unrecognized event block cleanly
			while ( 1 ) {
				token = COM_ParseExt( &pScript, qtrue );
				if ( !token[0] ) {
					break;
				}
				if ( token[0] == '{' ) {
					int subDepth = 1;
					while ( subDepth > 0 ) {
						token = COM_ParseExt( &pScript, qtrue );
						if ( !token[0] ) {
							break;
						}
						if ( token[0] == '{' ) {
							subDepth++;
						} else if ( token[0] == '}' ) {
							subDepth--;
						}
					}
					break;
				}
			}
			continue;
		}

		if ( numEventItems >= G_MAX_SCRIPT_STACK_ITEMS ) {
			break;
		}

		curEvent = &g_temp_events[numEventItems];
		curEvent->eventNum = eventNum;
		memset( params, 0, sizeof( params ) );

		// Parse event header parameters up to '{'
		token = COM_ParseExt( &pScript, qtrue );
		while ( token[0] && token[0] != '{' ) {
			if ( params[0] ) {
				Q_strcat( params, sizeof( params ), " " );
			}
			Q_strcat( params, sizeof( params ), token );
			token = COM_ParseExt( &pScript, qtrue );
		}

		if ( token[0] != '{' ) {
			break;
		}
		bracketLevel++;

		if ( params[0] ) {
			int len = (int)strlen( params ) + 1;
			curEvent->params = G_Alloc( len );
			Q_strncpyz( curEvent->params, params, len );
		}

		// Parse action lines inside event block
		while ( bracketLevel >= 2 ) {
			token = COM_ParseExt( &pScript, qtrue );
			if ( !token[0] ) {
				break;
			}
			if ( token[0] == '}' ) {
				bracketLevel--;
				break;
			}
			if ( token[0] == '{' ) {
				// Defensive skip if stray nested brace appears
				int sub = 1;
				while ( sub > 0 ) {
					token = COM_ParseExt( &pScript, qtrue );
					if ( !token[0] ) {
						break;
					}
					if ( token[0] == '{' ) {
						sub++;
					} else if ( token[0] == '}' ) {
						sub--;
					}
				}
				continue;
			}

			action = G_Script_ActionForString( token );
			params[0] = '\0';

			token = COM_ParseExt( &pScript, qfalse );
			while ( token[0] ) {
				if ( params[0] ) {
					Q_strcat( params, sizeof( params ), " " );
				}
				if ( strchr( token, ' ' ) ) {
					Q_strcat( params, sizeof( params ), "\"" );
					Q_strcat( params, sizeof( params ), token );
					Q_strcat( params, sizeof( params ), "\"" );
				} else {
					Q_strcat( params, sizeof( params ), token );
				}
				token = COM_ParseExt( &pScript, qfalse );
			}

			if ( curEvent->stack.numItems < G_MAX_SCRIPT_STACK_ITEMS ) {
				g_script_stack_item_t *item = &curEvent->stack.items[curEvent->stack.numItems];
				item->action = action;
				if ( params[0] ) {
					int len = (int)strlen( params ) + 1;
					item->params = G_Alloc( len );
					Q_strncpyz( item->params, params, len );
				}
				curEvent->stack.numItems++;
			}
		}

		numEventItems++;
	}

	if ( numEventItems > 0 ) {
		ent->scriptEvents = G_Alloc( sizeof( g_script_event_t ) * numEventItems );
		memcpy( ent->scriptEvents, g_temp_events, sizeof( g_script_event_t ) * numEventItems );
		ent->numScriptEvents = numEventItems;
		ent->scriptStatus.scriptEventIndex = -1;
	}
}

static void G_Script_ScriptChange( gentity_t *ent, int newScriptNum ) {
	g_script_status_t scriptStatusBackup;

	if ( s_scriptChangeDepth >= 16 ) {
		return;
	}

	memcpy( &scriptStatusBackup, &ent->scriptStatus, sizeof( g_script_status_t ) );

	ent->scriptStatus.scriptEventIndex = newScriptNum;
	ent->scriptStatus.scriptStackHead = 0;
	ent->scriptStatus.scriptStackChangeTime = level.time;
	ent->scriptStatus.scriptId = scriptStatusBackup.scriptId + 1;

	s_scriptChangeDepth++;
	if ( G_Script_ScriptRun( ent ) ) {
		memcpy( &ent->scriptStatus, &scriptStatusBackup, sizeof( g_script_status_t ) );
	}
	s_scriptChangeDepth--;
}

void G_Script_ScriptEvent( gentity_t *ent, const char *eventStr, const char *params ) {
	int i, eventNum;

	if ( !ent || !ent->numScriptEvents || !eventStr ) {
		return;
	}

	eventNum = G_Script_EventForString( eventStr );
	if ( eventNum < 0 ) {
		return;
	}

	for ( i = 0; i < ent->numScriptEvents; i++ ) {
		if ( ent->scriptEvents[i].eventNum == eventNum ) {
			if ( !ent->scriptEvents[i].params ||
				 !gScriptEvents[eventNum].eventMatch ||
				 gScriptEvents[eventNum].eventMatch( &ent->scriptEvents[i], (char *)params ) ) {
				G_Script_ScriptChange( ent, i );
				break;
			}
		}
	}
}

qboolean G_Script_ScriptRun( gentity_t *ent ) {
	g_script_stack_t *stack;

	if ( !ent || !ent->scriptEvents ) {
		if ( ent ) {
			ent->scriptStatus.scriptEventIndex = -1;
		}
		return qtrue;
	}

	if ( ent->scriptStatus.scriptFlags & SCFL_GOING_TO_MARKER ) {
		G_ScriptAction_GotoMarker( ent, NULL );
	}

	if ( ent->scriptStatus.scriptFlags & SCFL_ANIMATING ) {
		G_ScriptAction_PlayAnim( ent, ent->scriptStatus.animatingParams );
	}

	if ( ent->scriptStatus.scriptEventIndex < 0 ) {
		return qtrue;
	}

	stack = &ent->scriptEvents[ent->scriptStatus.scriptEventIndex].stack;
	if ( !stack->numItems ) {
		ent->scriptStatus.scriptEventIndex = -1;
		return qtrue;
	}

	while ( ent->scriptStatus.scriptStackHead < stack->numItems ) {
		g_script_stack_item_t *item = &stack->items[ent->scriptStatus.scriptStackHead];
		if ( !item->action->actionFunc( ent, item->params ) ) {
			return qfalse;
		}
		ent->scriptStatus.scriptStackHead++;
		ent->scriptStatus.scriptStackChangeTime = level.time;
	}

	ent->scriptStatus.scriptEventIndex = -1;
	return qtrue;
}

void G_PlayerScript_Init( void ) {
	gentity_t *ent;

	if ( !level.playerScriptText ) {
		return;
	}

	ent = G_Spawn();
	ent->classname = "player_script_controller";
	ent->scriptName = "player";
	ent->s.eType = ET_INVISIBLE;
	ent->r.svFlags = SVF_NOCLIENT;
	ent->scriptStatus.scriptEventIndex = -1;

	level.playerScriptEnt = ent;
	G_Script_ScriptParse( ent );
}

void G_PlayerScript_Event( const char *eventStr, const char *params ) {
	if ( level.playerScriptEnt ) {
		G_Script_ScriptEvent( level.playerScriptEnt, eventStr, params );
	}
}

//============================================================================
// Scripted Entities (script_mover, script_model_med, script_multiplayer, script_camera)
//============================================================================

static void script_mover_die( gentity_t *self, gentity_t *inflictor, gentity_t *attacker, int damage, int mod ) {
	(void)inflictor;
	(void)attacker;
	if ( self->spawnflags & 4 ) {
		switch ( mod ) {
		case MOD_GRENADE:
		case MOD_GRENADE_SPLASH:
		case MOD_ROCKET:
		case MOD_ROCKET_SPLASH:
		case MOD_PANZERFAUST:
		case MOD_PANZERFAUST_SPLASH:
		case MOD_DYNAMITE:
		case MOD_DYNAMITE_SPLASH:
			break;
		default:
			self->health += damage;
			return;
		}
	}

	G_Script_ScriptEvent( self, "death", "" );
	self->die = NULL;

	trap_UnlinkEntity( self );
	G_FreeEntity( self );
}

static void script_mover_pain( gentity_t *self, gentity_t *attacker, int damage ) {
	(void)attacker;
	G_Script_ScriptEvent( self, "pain", va( "%d %d", self->health, self->health + damage ) );
}

static void script_mover_spawn( gentity_t *ent ) {
	if ( ent->spawnflags & 2 ) {
		ent->s.generic1 &= ~RTCW_MOVER_NONSOLID;
		ent->clipmask = CONTENTS_SOLID;
		ent->r.contents = CONTENTS_SOLID;
	} else {
		ent->s.generic1 |= RTCW_MOVER_NONSOLID;
		ent->clipmask = 0;
		ent->r.contents = 0;
	}

	G_Script_LinkEntity( ent );
}

static void script_mover_use( gentity_t *ent, gentity_t *other, gentity_t *activator ) {
	(void)other;
	(void)activator;
	script_mover_spawn( ent );
}

static void script_mover_blocked( gentity_t *ent, gentity_t *other ) {
	if ( !other->client && other->s.eType != ET_AI_CHARACTER ) {
		G_TempEntity( other->s.origin, EV_ITEM_POP );
		G_FreeEntity( other );
		return;
	}

	G_Damage( other, ent, ent, NULL, NULL, 9999, 0, MOD_CRUSH );
}

void SP_script_mover( gentity_t *ent ) {
	float	scale[3] = { 1.0f, 1.0f, 1.0f };
	vec3_t	scalevec;

	if ( !ent->model || !ent->scriptName ) {
		G_FreeEntity( ent );
		return;
	}

	ent->blocked = script_mover_blocked;

	VectorCopy( ent->s.origin, ent->pos1 );
	VectorCopy( ent->pos1, ent->pos2 );

	trap_SetBrushModel( ent, ent->model );

	InitMover( ent );
	ent->reached = NULL;
	ent->use = NULL;
	ent->scriptStatus.scriptEventIndex = -1;

	G_SetAngle( ent, ent->s.angles );

	G_SpawnInt( "health", "0", &ent->health );
	if ( ent->health ) {
		ent->takedamage = qtrue;
	}
	ent->die = script_mover_die;
	ent->pain = script_mover_pain;

	if ( G_SpawnFloat( "modelscale", "1", &scale[0] ) ) {
		scale[2] = scale[1] = scale[0];
	}
	if ( G_SpawnVector( "modelscale_vec", "1 1 1", &scalevec[0] ) ) {
		VectorCopy( scalevec, scale );
	}
	if ( scale[0] != 1.0f || scale[1] != 1.0f || scale[2] != 1.0f ) {
		ent->s.generic1 |= RTCW_MOVER_SCALED;
		VectorCopy( scale, ent->s.angles2 );
	}

	if ( ent->spawnflags & 1 ) {
		ent->use = script_mover_use;
		trap_UnlinkEntity( ent );
		return;
	}

	script_mover_spawn( ent );
}

static void script_model_med_spawn( gentity_t *ent ) {
	if ( ent->spawnflags & 2 ) {
		ent->clipmask = CONTENTS_SOLID;
		ent->r.contents = CONTENTS_SOLID;
	}
	ent->s.eType = ET_GENERAL;
	ent->s.modelindex = G_ModelIndex( ent->model );
	ent->s.frame = 0;
	VectorCopy( ent->s.origin, ent->s.pos.trBase );
	ent->s.pos.trType = TR_STATIONARY;
	trap_LinkEntity( ent );
}

static void script_model_med_use( gentity_t *ent, gentity_t *other, gentity_t *activator ) {
	(void)other;
	(void)activator;
	script_model_med_spawn( ent );
}

void SP_script_model_med( gentity_t *ent ) {
	if ( !ent->model || !ent->scriptName ) {
		G_FreeEntity( ent );
		return;
	}

	ent->s.eType = ET_GENERAL;
	ent->s.apos.trType = TR_STATIONARY;
	ent->s.apos.trTime = 0;
	ent->s.apos.trDuration = 0;
	VectorCopy( ent->s.angles, ent->s.apos.trBase );
	VectorClear( ent->s.apos.trDelta );
	ent->scriptStatus.scriptEventIndex = -1;

	if ( ent->spawnflags & 1 ) {
		ent->use = script_model_med_use;
		trap_UnlinkEntity( ent );
		return;
	}

	script_model_med_spawn( ent );
}

void SP_script_camera( gentity_t *ent ) {
	if ( !ent->scriptName ) {
		G_FreeEntity( ent );
		return;
	}
	ent->s.eType = ET_INVISIBLE;
	ent->s.apos.trType = TR_STATIONARY;
	VectorCopy( ent->s.angles, ent->s.apos.trBase );
	VectorClear( ent->s.apos.trDelta );
	ent->r.svFlags |= SVF_NOCLIENT;
	ent->scriptStatus.scriptEventIndex = -1;
}

void SP_script_multiplayer( gentity_t *ent ) {
	if ( !ent->scriptName ) {
		G_FreeEntity( ent );
		return;
	}
	ent->s.eType = ET_INVISIBLE;
	ent->r.svFlags |= SVF_NOCLIENT;
	ent->scriptStatus.scriptEventIndex = -1;
}
