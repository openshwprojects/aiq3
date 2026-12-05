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

qboolean	G_SpawnString( const char *key, const char *defaultString, char **out ) {
	int		i;

	if ( !level.spawning ) {
		*out = (char *)defaultString;
//		G_Error( "G_SpawnString() called while not spawning" );
	}

	for ( i = 0 ; i < level.numSpawnVars ; i++ ) {
		if ( !Q_stricmp( key, level.spawnVars[i][0] ) ) {
			*out = level.spawnVars[i][1];
			return qtrue;
		}
	}

	*out = (char *)defaultString;
	return qfalse;
}

qboolean	G_SpawnFloat( const char *key, const char *defaultString, float *out ) {
	char		*s;
	qboolean	present;

	present = G_SpawnString( key, defaultString, &s );
	*out = atof( s );
	return present;
}

qboolean	G_SpawnInt( const char *key, const char *defaultString, int *out ) {
	char		*s;
	qboolean	present;

	present = G_SpawnString( key, defaultString, &s );
	*out = atoi( s );
	return present;
}

qboolean	G_SpawnVector( const char *key, const char *defaultString, float *out ) {
	char		*s;
	qboolean	present;

	present = G_SpawnString( key, defaultString, &s );
	sscanf( s, "%f %f %f", &out[0], &out[1], &out[2] );
	return present;
}



//
// fields are needed for spawning from the entity string
//
typedef enum {
	F_INT,
	F_FLOAT,
	F_STRING,
	F_VECTOR,
	F_ANGLEHACK
} fieldtype_t;

typedef struct
{
	char	*name;
	size_t	ofs;
	fieldtype_t	type;
} field_t;

field_t fields[] = {
	{"classname", FOFS(classname), F_STRING},
	{"origin", FOFS(s.origin), F_VECTOR},
	{"model", FOFS(model), F_STRING},
	{"model2", FOFS(model2), F_STRING},
	{"spawnflags", FOFS(spawnflags), F_INT},
	{"speed", FOFS(speed), F_FLOAT},
	{"target", FOFS(target), F_STRING},
	{"targetname", FOFS(targetname), F_STRING},
	{"message", FOFS(message), F_STRING},
	{"team", FOFS(team), F_STRING},
	{"wait", FOFS(wait), F_FLOAT},
	{"delay", FOFS(delay), F_FLOAT},
	{"random", FOFS(random), F_FLOAT},
	{"count", FOFS(count), F_INT},
	{"health", FOFS(health), F_INT},
	{"dmg", FOFS(damage), F_INT},
	{"angles", FOFS(s.angles), F_VECTOR},
	{"angle", FOFS(s.angles), F_ANGLEHACK},
	{"closespeed", FOFS(closespeed), F_FLOAT},
	{"rotate", FOFS(rotate), F_VECTOR},
	{"degrees", FOFS(angle), F_FLOAT},
	{"stand", FOFS(s.frame), F_INT},
	{"targetShaderName", FOFS(targetShaderName), F_STRING},
	{"targetShaderNewName", FOFS(targetShaderNewName), F_STRING},
	{"scriptname", FOFS(scriptName), F_STRING},
	{"ainame", FOFS(aiName), F_STRING},
	{"skin", FOFS(aiSkin), F_STRING},
	{"head", FOFS(aiHead), F_STRING},
	{"start_size", FOFS(start_size), F_INT},
	{"end_size", FOFS(end_size), F_INT},
	{"stylestring", FOFS(dl_stylestring), F_STRING},
	{"_color", FOFS(dl_color), F_VECTOR},
	{"color", FOFS(dl_color), F_VECTOR},
	{"spawnitem", FOFS(spawnitem), F_STRING},
	{"targetdeath", FOFS(targetdeath), F_STRING},
	{"popup", FOFS(message), F_STRING},
	{"notebookpage", FOFS(count2), F_INT},

	{NULL}
};


typedef struct {
	char	*name;
	void	(*spawn)(gentity_t *ent);
} spawn_t;

void SP_info_player_start (gentity_t *ent);
void SP_info_player_deathmatch (gentity_t *ent);
void SP_info_player_intermission (gentity_t *ent);

void SP_func_plat (gentity_t *ent);
void SP_func_static (gentity_t *ent);
void SP_func_rotating (gentity_t *ent);
void SP_func_bobbing (gentity_t *ent);
void SP_func_pendulum( gentity_t *ent );
void SP_func_button (gentity_t *ent);
void SP_func_door (gentity_t *ent);
void SP_func_door_rotating (gentity_t *ent);
void SP_func_secret (gentity_t *ent);
void SP_func_invisible_user (gentity_t *ent);
void SP_func_explosive (gentity_t *ent);
void SP_func_leaky (gentity_t *ent);
void SP_Props_Flamebarrel (gentity_t *ent);
void SP_target_rumble (gentity_t *ent);
void SP_func_train (gentity_t *ent);
void SP_func_timer (gentity_t *self);

void SP_trigger_always (gentity_t *ent);
void SP_trigger_multiple (gentity_t *ent);
void SP_trigger_once (gentity_t *ent);
void SP_trigger_deathCheck( gentity_t *ent );
void SP_trigger_push (gentity_t *ent);
void SP_trigger_teleport (gentity_t *ent);
void SP_trigger_hurt (gentity_t *ent);

void SP_target_remove_powerups( gentity_t *ent );
void SP_target_give (gentity_t *ent);
void SP_target_delay (gentity_t *ent);
void SP_target_speaker (gentity_t *ent);
void SP_target_print (gentity_t *ent);
void SP_target_laser (gentity_t *self);
void SP_target_score( gentity_t *ent );
void SP_target_teleporter( gentity_t *ent );
void SP_target_relay (gentity_t *ent);
void SP_target_kill (gentity_t *ent);
void SP_target_position (gentity_t *ent);
void SP_target_location (gentity_t *ent);
void SP_target_push (gentity_t *ent);
void SP_target_lock (gentity_t *ent);
void SP_target_effect (gentity_t *ent);
void SP_target_smoke (gentity_t *ent);
void SP_target_script_trigger (gentity_t *ent);

void SP_Props_Chair (gentity_t *ent);
void SP_Props_ChairHiback (gentity_t *ent);
void SP_Props_ChairSide (gentity_t *ent);
void SP_Props_ChairChat (gentity_t *ent);
void SP_Props_ChairChatArm (gentity_t *ent);
void SP_props_statue (gentity_t *ent);
void SP_props_decoration (gentity_t *ent);
void SP_props_decorBRUSH (gentity_t *ent);
void SP_props_decor_Scale (gentity_t *ent);
void SP_props_sparks (gentity_t *ent);
void SP_props_gunsparks (gentity_t *ent);
void SP_SmokeDust (gentity_t *ent);
void SP_Dust (gentity_t *ent);
void SP_alarm_box (gentity_t *ent);
void SP_skyportal (gentity_t *ent);
void SP_misc_vis_dummy (gentity_t *ent);
void SP_misc_gamemodel (gentity_t *ent);
void SP_misc_spawner (gentity_t *ent);
void SP_shooter_tesla (gentity_t *ent);
void SP_dlight (gentity_t *ent);
void SP_corona (gentity_t *ent);

void SP_light (gentity_t *self);
void SP_info_null (gentity_t *self);
void SP_info_notnull (gentity_t *self);
void SP_info_camp (gentity_t *self);
void SP_path_corner (gentity_t *self);

void SP_misc_teleporter_dest (gentity_t *self);
void SP_misc_model(gentity_t *ent);
void SP_misc_portal_camera(gentity_t *ent);
void SP_misc_portal_surface(gentity_t *ent);

void SP_shooter_rocket( gentity_t *ent );
void SP_shooter_plasma( gentity_t *ent );
void SP_shooter_grenade( gentity_t *ent );

void SP_team_CTF_redplayer( gentity_t *ent );
void SP_team_CTF_blueplayer( gentity_t *ent );

void SP_team_CTF_redspawn( gentity_t *ent );
void SP_team_CTF_bluespawn( gentity_t *ent );

#ifdef MISSIONPACK
void SP_team_blueobelisk( gentity_t *ent );
void SP_team_redobelisk( gentity_t *ent );
void SP_team_neutralobelisk( gentity_t *ent );
#endif
void SP_item_botroam( gentity_t *ent ) { }

spawn_t	spawns[] = {
	// info entities don't do anything at all, but provide positional
	// information for things controlled by other processes
	{"info_player_start", SP_info_player_start},
	{"info_player_deathmatch", SP_info_player_deathmatch},
	{"info_player_intermission", SP_info_player_intermission},
	{"info_null", SP_info_null},
	{"info_notnull", SP_info_notnull},		// use target_position instead
	{"info_camp", SP_info_camp},

	{"func_plat", SP_func_plat},
	{"func_button", SP_func_button},
	{"func_door", SP_func_door},
	{"func_door_rotating", SP_func_door_rotating},
	{"func_secret", SP_func_secret},
	{"func_invisible_user", SP_func_invisible_user},
	{"func_explosive", SP_func_explosive},
	{"func_leaky", SP_func_leaky},
	{"props_flamebarrel", SP_Props_Flamebarrel},
	{"target_rumble", SP_target_rumble},
	{"func_static", SP_func_static},
	{"func_rotating", SP_func_rotating},
	{"func_bobbing", SP_func_bobbing},
	{"func_pendulum", SP_func_pendulum},
	{"func_train", SP_func_train},
	{"func_group", SP_info_null},
	{"func_timer", SP_func_timer},			// rename trigger_timer?

	// Triggers are brush objects that cause an effect when contacted
	// by a living player, usually involving firing targets.
	// While almost everything could be done with
	// a single trigger class and different targets, triggered effects
	// could not be client side predicted (push and teleport).
	{"trigger_always", SP_trigger_always},
	{"trigger_multiple", SP_trigger_multiple},
	{"trigger_once", SP_trigger_once},
	{"trigger_deathCheck", SP_trigger_deathCheck},
	{"trigger_push", SP_trigger_push},
	{"trigger_teleport", SP_trigger_teleport},
	{"trigger_hurt", SP_trigger_hurt},

	// targets perform no action by themselves, but must be triggered
	// by another entity
	{"target_give", SP_target_give},
	{"target_remove_powerups", SP_target_remove_powerups},
	{"target_delay", SP_target_delay},
	{"target_speaker", SP_target_speaker},
	{"target_print", SP_target_print},
	{"target_laser", SP_target_laser},
	{"target_score", SP_target_score},
	{"target_teleporter", SP_target_teleporter},
	{"target_relay", SP_target_relay},
	{"target_kill", SP_target_kill},
	{"target_position", SP_target_position},
	{"target_location", SP_target_location},
	{"target_push", SP_target_push},
	{"target_lock", SP_target_lock},
	{"target_effect", SP_target_effect},
	{"target_smoke", SP_target_smoke},
	{"target_script_trigger", SP_target_script_trigger},
	{"trigger_aidoor", SP_trigger_aidoor},
	{"ai_marker", SP_ai_marker},
	{"ai_trigger", SP_ai_trigger},
	{"ai_effect", SP_info_null},

	{"ai_soldier", SP_rtcw_ai_character},
	{"ai_american", SP_rtcw_ai_character},
	{"ai_zombie", SP_rtcw_ai_character},
	{"ai_warzombie", SP_rtcw_ai_character},
	{"ai_venom", SP_rtcw_ai_character},
	{"ai_loper", SP_rtcw_ai_character},
	{"ai_eliteguard", SP_rtcw_ai_character},
	{"ai_blackguard", SP_rtcw_ai_character},
	{"ai_partisan", SP_rtcw_ai_character},
	{"ai_civilian", SP_rtcw_ai_character},
	{"ai_supersoldier", SP_rtcw_ai_character},
	{"ai_stimsoldier_dual", SP_rtcw_ai_character},
	{"ai_stimsoldier_rocket", SP_rtcw_ai_character},
	{"ai_stimsoldier_tesla", SP_rtcw_ai_character},
	{"ai_protosoldier", SP_rtcw_ai_character},
	{"ai_boss_helga", SP_rtcw_ai_character},
	{"ai_boss_heinrich", SP_rtcw_ai_character},

	{"light", SP_light},
	{"lightJunior", SP_light},
	{"dlight", SP_dlight},
	{"corona", SP_corona},
	{"path_corner", SP_path_corner},

	{"misc_teleporter_dest", SP_misc_teleporter_dest},
	{"misc_model", SP_misc_model},
	{"misc_gamemodel", SP_misc_gamemodel},
	{"misc_vis_dummy", SP_misc_vis_dummy},
	{"misc_vis_dummy_multiple", SP_misc_vis_dummy},
	{"misc_spawner", SP_misc_spawner},
	{"misc_portal_surface", SP_misc_portal_surface},
	{"misc_portal_camera", SP_misc_portal_camera},

	{"script_mover", SP_script_mover},
	{"script_model_med", SP_script_model_med},
	{"script_multiplayer", SP_script_multiplayer},
	{"script_camera", SP_script_camera},

	{"misc_mg42", SP_misc_mg42},
	{"props_chair", SP_Props_Chair},
	{"props_chair_hiback", SP_Props_ChairHiback},
	{"props_chair_side", SP_Props_ChairSide},
	{"props_chair_chat", SP_Props_ChairChat},
	{"props_chair_chatarm", SP_Props_ChairChatArm},
	{"props_statue", SP_props_statue},
	{"props_decoration", SP_props_decoration},
	{"props_decorBRUSH", SP_props_decorBRUSH},
	{"props_decoration_scale", SP_props_decor_Scale},
	{"props_sparks", SP_props_sparks},
	{"props_gunsparks", SP_props_gunsparks},
	{"props_smokedust", SP_SmokeDust},
	{"props_dust", SP_Dust},
	{"props_skyportal", SP_skyportal},
	{"alarm_box", SP_alarm_box},

	{"shooter_rocket", SP_shooter_rocket},
	{"shooter_grenade", SP_shooter_grenade},
	{"shooter_plasma", SP_shooter_plasma},
	{"shooter_tesla", SP_shooter_tesla},

	{"team_CTF_redplayer", SP_team_CTF_redplayer},
	{"team_CTF_blueplayer", SP_team_CTF_blueplayer},

	{"team_CTF_redspawn", SP_team_CTF_redspawn},
	{"team_CTF_bluespawn", SP_team_CTF_bluespawn},

#ifdef MISSIONPACK
	{"team_redobelisk", SP_team_redobelisk},
	{"team_blueobelisk", SP_team_blueobelisk},
	{"team_neutralobelisk", SP_team_neutralobelisk},
#endif
	{"item_botroam", SP_item_botroam},

	{NULL, 0}
};

/*
===============
G_CallSpawn

Finds the spawn function for the entity and calls it,
returning qfalse if not found
===============
*/
qboolean G_CallSpawn( gentity_t *ent ) {
	spawn_t	*s;
	gitem_t	*item;

	if ( !ent->classname ) {
		G_Printf ("G_CallSpawn: NULL classname\n");
		return qfalse;
	}

	// check cross-game weapon aliases (wp_*_q3, wp_*_rtcw, wp_*, weapon_*) with DRY VFS remapping
	item = BG_FindItemForWeaponAlias( ent->classname, G_DetectActiveVfsGame(), qtrue );
	if ( item ) {
		ent->classname = item->classname;
		G_SpawnItem( ent, item );
		return qtrue;
	}

	// check item spawn functions
	for ( item=bg_itemlist+1 ; item->classname ; item++ ) {
		if ( !Q_stricmp(item->classname, ent->classname) ) {
			G_SpawnItem( ent, item );
			return qtrue;
		}
	}

	// check normal spawn functions
	for ( s=spawns ; s->name ; s++ ) {
		if ( !Q_stricmp(s->name, ent->classname) ) {
			// found it
			s->spawn(ent);
			if ( ent->inuse && ent->s.number >= MAX_CLIENTS && ent->scriptName ) {
				G_Script_ScriptParse( ent );
				G_Script_ScriptEvent( ent, "spawn", "" );
			}
			return qtrue;
		}
	}
	G_Printf ("%s doesn't have a spawn function\n", ent->classname);
	return qfalse;
}

/*
=============
G_NewString

Builds a copy of the string, translating \n to real linefeeds
so message texts can be multi-line
=============
*/
char *G_NewString( const char *string ) {
	char	*newb, *new_p;
	int		i,l;
	
	l = strlen(string) + 1;

	newb = G_Alloc( l );

	new_p = newb;

	// turn \n into a real linefeed
	for ( i=0 ; i< l ; i++ ) {
		if (string[i] == '\\' && i < l-1) {
			i++;
			if (string[i] == 'n') {
				*new_p++ = '\n';
			} else {
				*new_p++ = '\\';
			}
		} else {
			*new_p++ = string[i];
		}
	}
	
	return newb;
}




/*
===============
G_ParseField

Takes a key/value pair and sets the binary values
in a gentity
===============
*/
void G_ParseField( const char *key, const char *value, gentity_t *ent ) {
	field_t	*f;
	byte	*b;
	float	v;
	vec3_t	vec;

	for ( f=fields ; f->name ; f++ ) {
		if ( !Q_stricmp(f->name, key) ) {
			// found it
			b = (byte *)ent;

			switch( f->type ) {
			case F_STRING:
				*(char **)(b+f->ofs) = G_NewString (value);
				break;
			case F_VECTOR:
				sscanf (value, "%f %f %f", &vec[0], &vec[1], &vec[2]);
				((float *)(b+f->ofs))[0] = vec[0];
				((float *)(b+f->ofs))[1] = vec[1];
				((float *)(b+f->ofs))[2] = vec[2];
				break;
			case F_INT:
				*(int *)(b+f->ofs) = atoi(value);
				break;
			case F_FLOAT:
				*(float *)(b+f->ofs) = atof(value);
				break;
			case F_ANGLEHACK:
				v = atof(value);
				((float *)(b+f->ofs))[0] = 0;
				((float *)(b+f->ofs))[1] = v;
				((float *)(b+f->ofs))[2] = 0;
				break;
			}
			return;
		}
	}
}

#define ADJUST_AREAPORTAL() \
	if(ent->s.eType == ET_MOVER) \
	{ \
		trap_LinkEntity(ent); \
		trap_AdjustAreaPortalState(ent, qtrue); \
	}

/* CoD mortar terrain is removed from the world BSP and supplied as paired
 * script_brushmodels.  Until GSC is supported, preserve only the initial
 * terrain explicitly referenced by a mortar, not arbitrary scripted walls,
 * blockers or replacement craters.  Collect after the normal spawn filters;
 * unsupported candidates never retain a gentity slot. */
typedef struct codTerrainBrush_s {
	struct codTerrainBrush_s *next;
	char *name, *model;
	int modelNum;
	vec3_t origin, angles;
	qboolean hidden, spawned;
} codTerrainBrush_t;

typedef struct codTerrainMortar_s {
	struct codTerrainMortar_s *next;
	char *initial, *replacement;
} codTerrainMortar_t;

#define MAX_COD_TERRAIN_BRUSHES 512
#define MAX_COD_TERRAIN_MORTARS 128
static codTerrainBrush_t *codTerrainBrushes;
static codTerrainMortar_t *codTerrainMortars;
static int codTerrainBrushCount, codTerrainMortarCount, codTerrainModelCount;
static qboolean codTerrainCollecting;

static unsigned int G_CoDTerrainReadInt( const byte *p ) {
	return (unsigned int)p[0] | ( (unsigned int)p[1] << 8 ) |
		( (unsigned int)p[2] << 16 ) | ( (unsigned int)p[3] << 24 );
}

static void G_CoDTerrainInit( void ) {
	char mapName[MAX_QPATH], path[MAX_QPATH + 16];
	byte header[8 + 33 * 8];
	fileHandle_t file;
	int length;
	unsigned int modelBytes, modelOffset;

	codTerrainBrushes = NULL;
	codTerrainMortars = NULL;
	codTerrainBrushCount = codTerrainMortarCount = codTerrainModelCount = 0;
	codTerrainCollecting = qfalse;
	if ( G_DetectActiveVfsGame() != ASSET_GAME_COD ) return;

	/* Validate against the actual map's CoD v59 model lump, not the mounted
	 * game's default.cfg.  Model indices are still eight bits on the wire. */
	trap_Cvar_VariableStringBuffer( "mapname", mapName, sizeof( mapName ) );
	Com_sprintf( path, sizeof( path ), "maps/%s.bsp", mapName );
	length = trap_FS_FOpenFile( path, &file, FS_READ );
	if ( !file ) return;
	if ( length < (int)sizeof( header ) ) {
		trap_FS_FCloseFile( file );
		return;
	}
	trap_FS_Read( header, sizeof( header ), file );
	trap_FS_FCloseFile( file );
	if ( header[0] != 'I' || header[1] != 'B' || header[2] != 'S' || header[3] != 'P' ||
		G_CoDTerrainReadInt( header + 4 ) != 59 ) return;
	/* CoD lump 27: length then offset; each inline model is 48 bytes. */
	modelBytes = G_CoDTerrainReadInt( header + 8 + 27 * 8 );
	modelOffset = G_CoDTerrainReadInt( header + 12 + 27 * 8 );
	if ( modelOffset > (unsigned int)length || modelBytes > (unsigned int)length - modelOffset ||
		modelBytes % 48 || modelBytes / 48 < 2 ) return;
	codTerrainModelCount = modelBytes / 48;
	codTerrainCollecting = qtrue;
}

static int G_CoDTerrainModelNum( const char *model ) {
	int number = 0;
	if ( !model || *model++ != '*' || !*model ) return 0;
	for ( ; *model; model++ ) {
		if ( *model < '0' || *model > '9' ) return 0;
		number = number * 10 + *model - '0';
		if ( number >= MAX_MODELS ) return 0;
	}
	return number > 0 && number < codTerrainModelCount ? number : 0;
}

static void G_CoDTerrainCollect( gentity_t *ent ) {
	char *hidden;
	codTerrainBrush_t *brush;
	codTerrainMortar_t *mortar;
	int modelNum;

	if ( !codTerrainCollecting || !ent->classname ) return;
	if ( !Q_stricmp( ent->classname, "script_brushmodel" ) ) {
		modelNum = G_CoDTerrainModelNum( ent->model );
		if ( !modelNum || !ent->targetname || !ent->targetname[0] || ent->spawnflags ) return;
		if ( codTerrainBrushCount == MAX_COD_TERRAIN_BRUSHES ) goto overflow;
		brush = G_Alloc( sizeof( *brush ) );
		memset( brush, 0, sizeof( *brush ) );
		brush->name = ent->targetname;
		brush->model = ent->model;
		brush->modelNum = modelNum;
		VectorCopy( ent->s.origin, brush->origin );
		VectorCopy( ent->s.angles, brush->angles );
		brush->next = codTerrainBrushes;
		codTerrainBrushes = brush;
		codTerrainBrushCount++;
	} else if ( !Q_stricmp( ent->classname, "script_origin" ) && ent->targetname &&
		!Q_stricmp( ent->targetname, "mortar" ) && ent->target && ent->target[0] ) {
		if ( !G_SpawnString( "script_hidden", "", &hidden ) || !hidden[0] ||
			!Q_stricmp( ent->target, hidden ) ) return;
		if ( codTerrainMortarCount == MAX_COD_TERRAIN_MORTARS ) goto overflow;
		mortar = G_Alloc( sizeof( *mortar ) );
		mortar->initial = ent->target;
		mortar->replacement = G_NewString( hidden );
		mortar->next = codTerrainMortars;
		codTerrainMortars = mortar;
		codTerrainMortarCount++;
	}
	return;
overflow:
	/* Never restore a partial set when its exclusion records were truncated. */
	G_Printf( "CoD terrain: too many candidate records; skipping static fallback\n" );
	codTerrainCollecting = qfalse;
}

static void G_CoDTerrainFinish( void ) {
	codTerrainBrush_t *brush, *other;
	codTerrainMortar_t *mortar;
	gentity_t *ent;
	qboolean replacementFound, excluded;
	int restored = 0;

	if ( !codTerrainCollecting ) return;
	codTerrainCollecting = qfalse;
	/* A brush designated as a replacement must never become initial terrain,
	 * even through another mortar reference or an alias of its model number. */
	for ( mortar = codTerrainMortars; mortar; mortar = mortar->next ) {
		for ( brush = codTerrainBrushes; brush; brush = brush->next ) {
			if ( !Q_stricmp( brush->name, mortar->replacement ) ) brush->hidden = qtrue;
		}
	}
	level.numSpawnVars = level.numSpawnVarChars = 0;
	for ( mortar = codTerrainMortars; mortar; mortar = mortar->next ) {
		replacementFound = qfalse;
		for ( brush = codTerrainBrushes; brush; brush = brush->next ) {
			if ( !Q_stricmp( brush->name, mortar->replacement ) ) replacementFound = qtrue;
		}
		if ( !replacementFound ) continue;
		for ( brush = codTerrainBrushes; brush; brush = brush->next ) {
			if ( Q_stricmp( brush->name, mortar->initial ) ) continue;
			excluded = qfalse;
			for ( other = codTerrainBrushes; other; other = other->next ) {
				if ( other->modelNum == brush->modelNum && ( other->hidden || other->spawned ) ) excluded = qtrue;
			}
			if ( excluded ) continue;
			ent = G_Spawn();
			ent->classname = "script_brushmodel";
			ent->targetname = brush->name;
			ent->model = brush->model;
			VectorCopy( brush->origin, ent->s.origin );
			VectorCopy( brush->origin, ent->pos1 );
			VectorCopy( brush->origin, ent->pos2 );
			VectorCopy( brush->angles, ent->s.angles );
			G_SetAngle( ent, brush->angles );
			SP_func_static( ent );
			ent->use = NULL;
			ent->reached = NULL;
			trap_LinkEntity( ent );
			brush->spawned = qtrue;
			restored++;
		}
	}
	if ( restored ) G_Printf( "CoD terrain: restored %i initial mortar terrain models (static fallback)\n", restored );
}

/*
===================
G_SpawnGEntityFromSpawnVars

Spawn an entity and fill in all of the level fields from
level.spawnVars[], then call the class specific spawn function
===================
*/
void G_SpawnGEntityFromSpawnVars( void ) {
	int			i;
	gentity_t	*ent;
	char		*s, *value, *gametypeName;
	static char *gametypeNames[] = {"ffa", "tournament", "single", "team", "ctf", "oneflag", "obelisk", "harvester"};

	// get the next free entity
	ent = G_Spawn();

	for ( i = 0 ; i < level.numSpawnVars ; i++ ) {
		G_ParseField( level.spawnVars[i][0], level.spawnVars[i][1], ent );
	}

	// check for "notsingle" flag
	if ( g_gametype.integer == GT_SINGLE_PLAYER ) {
		G_SpawnInt( "notsingle", "0", &i );
		if ( i ) {
			ADJUST_AREAPORTAL();
			G_FreeEntity( ent );
			return;
		}
	}
	// check for "notteam" flag (GT_FFA, GT_TOURNAMENT, GT_SINGLE_PLAYER)
	if ( g_gametype.integer >= GT_TEAM ) {
		G_SpawnInt( "notteam", "0", &i );
		if ( i ) {
			ADJUST_AREAPORTAL();
			G_FreeEntity( ent );
			return;
		}
	} else {
		G_SpawnInt( "notfree", "0", &i );
		if ( i ) {
			ADJUST_AREAPORTAL();
			G_FreeEntity( ent );
			return;
		}
	}

#ifdef MISSIONPACK
	G_SpawnInt( "notta", "0", &i );
	if ( i ) {
		ADJUST_AREAPORTAL();
		G_FreeEntity( ent );
		return;
	}
#else
	G_SpawnInt( "notq3a", "0", &i );
	if ( i ) {
		ADJUST_AREAPORTAL();
		G_FreeEntity( ent );
		return;
	}
#endif

	if( G_SpawnString( "gametype", NULL, &value ) ) {
		if( g_gametype.integer >= GT_FFA && g_gametype.integer < GT_MAX_GAME_TYPE ) {
			gametypeName = gametypeNames[g_gametype.integer];

			s = strstr( value, gametypeName );
			if( !s ) {
				ADJUST_AREAPORTAL();
				G_FreeEntity( ent );
				return;
			}
		}
	}

	// move editor origin to pos
	VectorCopy( ent->s.origin, ent->s.pos.trBase );
	VectorCopy( ent->s.origin, ent->r.currentOrigin );

	G_CoDTerrainCollect( ent );

	// if we didn't get a classname, don't bother spawning anything
	if ( !G_CallSpawn( ent ) ) {
		G_FreeEntity( ent );
	}
}



/*
====================
G_AddSpawnVarToken
====================
*/
char *G_AddSpawnVarToken( const char *string ) {
	int		l;
	char	*dest;

	l = strlen( string );
	if ( level.numSpawnVarChars + l + 1 > MAX_SPAWN_VARS_CHARS ) {
		G_Error( "G_AddSpawnVarToken: MAX_SPAWN_VARS_CHARS" );
	}

	dest = level.spawnVarChars + level.numSpawnVarChars;
	memcpy( dest, string, l+1 );

	level.numSpawnVarChars += l + 1;

	return dest;
}

/*
====================
G_ParseSpawnVars

Parses a brace bounded set of key / value pairs out of the
level's entity strings into level.spawnVars[]

This does not actually spawn an entity.
====================
*/
qboolean G_ParseSpawnVars( void ) {
	char		keyname[MAX_TOKEN_CHARS];
	char		com_token[MAX_TOKEN_CHARS];

	level.numSpawnVars = 0;
	level.numSpawnVarChars = 0;

	// parse the opening brace
	if ( !trap_GetEntityToken( com_token, sizeof( com_token ) ) ) {
		// end of spawn string
		return qfalse;
	}
	if ( com_token[0] != '{' ) {
		G_Error( "G_ParseSpawnVars: found %s when expecting {",com_token );
	}

	// go through all the key / value pairs
	while ( 1 ) {	
		// parse key
		if ( !trap_GetEntityToken( keyname, sizeof( keyname ) ) ) {
			G_Error( "G_ParseSpawnVars: EOF without closing brace" );
		}

		if ( keyname[0] == '}' ) {
			break;
		}
		
		// parse value	
		if ( !trap_GetEntityToken( com_token, sizeof( com_token ) ) ) {
			G_Error( "G_ParseSpawnVars: EOF without closing brace" );
		}

		if ( com_token[0] == '}' ) {
			G_Error( "G_ParseSpawnVars: closing brace without data" );
		}
		if ( level.numSpawnVars == MAX_SPAWN_VARS ) {
			G_Error( "G_ParseSpawnVars: MAX_SPAWN_VARS" );
		}
		level.spawnVars[ level.numSpawnVars ][0] = G_AddSpawnVarToken( keyname );
		level.spawnVars[ level.numSpawnVars ][1] = G_AddSpawnVarToken( com_token );
		level.numSpawnVars++;
	}

	return qtrue;
}



/*QUAKED worldspawn (0 0 0) ?

Every map should have exactly one worldspawn.
"music"		music wav file
"gravity"	800 is default gravity
"message"	Text to print during connection process
*/
void SP_worldspawn( void ) {
	char	*s;

	G_SpawnString( "classname", "", &s );
	if ( Q_stricmp( s, "worldspawn" ) ) {
		G_Error( "SP_worldspawn: The first entity isn't 'worldspawn'" );
	}

	// make some data visible to connecting client
	trap_SetConfigstring( CS_GAME_VERSION, GAME_VERSION );

	trap_SetConfigstring( CS_LEVEL_START_TIME, va("%i", level.startTime ) );

	G_SpawnString( "music", "", &s );
	trap_SetConfigstring( CS_MUSIC, s );

	G_SpawnString( "message", "", &s );
	trap_SetConfigstring( CS_MESSAGE, s );				// map specific message

	trap_SetConfigstring( CS_MOTD, g_motd.string );		// message of the day

	G_SpawnString( "gravity", "800", &s );
	trap_Cvar_Set( "g_gravity", s );

	G_SpawnString( "enableDust", "0", &s );
	trap_Cvar_Set( "g_enableDust", s );

	G_SpawnString( "enableBreath", "0", &s );
	trap_Cvar_Set( "g_enableBreath", s );

	g_entities[ENTITYNUM_WORLD].s.number = ENTITYNUM_WORLD;
	g_entities[ENTITYNUM_WORLD].r.ownerNum = ENTITYNUM_NONE;
	g_entities[ENTITYNUM_WORLD].classname = "worldspawn";

	g_entities[ENTITYNUM_NONE].s.number = ENTITYNUM_NONE;
	g_entities[ENTITYNUM_NONE].r.ownerNum = ENTITYNUM_NONE;
	g_entities[ENTITYNUM_NONE].classname = "nothing";

	// see if we want a warmup time
	trap_SetConfigstring( CS_WARMUP, "" );
	if ( g_restarted.integer ) {
		trap_Cvar_Set( "g_restarted", "0" );
		level.warmupTime = 0;
	} else if ( g_doWarmup.integer ) { // Turn it on
		level.warmupTime = -1;
		trap_SetConfigstring( CS_WARMUP, va("%i", level.warmupTime) );
		G_LogPrintf( "Warmup:\n" );
	}

}


/*
==============
G_SpawnEntitiesFromString

Parses textual entity definitions out of an entstring and spawns gentities.
==============
*/
void G_SpawnEntitiesFromString( void ) {
	// allow calls to G_Spawn*()
	level.spawning = qtrue;
	level.numSpawnVars = 0;
	G_CoDTerrainInit();

	// the worldspawn is not an actual entity, but it still
	// has a "spawn" function to perform any global setup
	// needed by a level (setting configstrings or cvars, etc)
	if ( !G_ParseSpawnVars() ) {
		G_Error( "SpawnEntities: no entities" );
	}
	SP_worldspawn();

	// parse ents
	while( G_ParseSpawnVars() ) {
		G_SpawnGEntityFromSpawnVars();
	}	
	G_CoDTerrainFinish();

	// Initialize synthetic player script controller from maps/<mapname>.ai if present
	G_PlayerScript_Init();

	level.spawning = qfalse;			// any future calls to G_Spawn*() will be errors
}
