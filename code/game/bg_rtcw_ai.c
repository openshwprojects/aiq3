/*
===========================================================================
Copyright (C) 1999-2010 id Software LLC, a ZeniMax Media company.

Shared RTCW AI character definitions and wolfanim.cfg parser used by
both qagame and cgame.
===========================================================================
*/
#include "../qcommon/q_shared.h"
#include "bg_public.h"
#include "bg_rtcw_ai.h"

static const rtcwAiCharDef_t s_rtcwAiCharDefs[RTCW_AICHAR_COUNT] = {
	{
		RTCW_AICHAR_NONE, "", "", "None", "", "default",
		{ -16.0f, -16.0f, -24.0f }, { 16.0f, 16.0f, 48.0f },
		100, WP_NONE, RTCW_AITEAM_NEUTRAL, 180.0f, 90.0f, 180.0f, qfalse, qfalse, NULL
	},
	{
		RTCW_AICHAR_LOPER, "ai_loper", "loper", "Loper", "loper", "default",
		{ -32.0f, -32.0f, -24.0f }, { 32.0f, 32.0f, 48.0f },
		500, WP_NONE, RTCW_AITEAM_MONSTER, 220.0f, 95.0f, 240.0f, qtrue, qtrue, "sound/world/electloop.wav"
	},
	{
		RTCW_AICHAR_SOLDIER, "ai_soldier", "soldier", "Soldier", "infantryss", "default",
		{ -16.0f, -16.0f, -24.0f }, { 16.0f, 16.0f, 48.0f },
		100, WP_MP40, RTCW_AITEAM_NAZI, 220.0f, 90.0f, 200.0f, qtrue, qfalse, NULL
	},
	{
		RTCW_AICHAR_AMERICAN, "ai_american", "american", "Allied Soldier", "bj2", "default",
		{ -16.0f, -16.0f, -24.0f }, { 16.0f, 16.0f, 48.0f },
		100, WP_THOMPSON, RTCW_AITEAM_ALLIES, 220.0f, 90.0f, 200.0f, qtrue, qfalse, NULL
	},
	{
		RTCW_AICHAR_ZOMBIE, "ai_zombie", "zombie", "Zombie", "zombie", "default",
		{ -16.0f, -16.0f, -24.0f }, { 16.0f, 16.0f, 48.0f },
		180, WP_NONE, RTCW_AITEAM_MONSTER, 180.0f, 80.0f, 180.0f, qtrue, qfalse, NULL
	},
	{
		RTCW_AICHAR_WARZOMBIE, "ai_warzombie", "warzombie", "Warrior Zombie", "warrior", "crypt2",
		{ -16.0f, -16.0f, -24.0f }, { 16.0f, 16.0f, 48.0f },
		180, WP_NONE, RTCW_AITEAM_MONSTER, 210.0f, 90.0f, 210.0f, qtrue, qfalse, NULL
	},
	{
		RTCW_AICHAR_VENOM, "ai_venom", "venom", "Venom Trooper", "venom", "default",
		{ -16.0f, -16.0f, -24.0f }, { 16.0f, 16.0f, 48.0f },
		240, WP_FLAMETHROWER, RTCW_AITEAM_NAZI, 150.0f, 80.0f, 160.0f, qtrue, qfalse, NULL
	},
	{
		RTCW_AICHAR_ELITEGUARD, "ai_eliteguard", "eliteguard", "Elite Guard", "eliteguard", "default",
		{ -16.0f, -16.0f, -24.0f }, { 16.0f, 16.0f, 48.0f },
		120, WP_STEN, RTCW_AITEAM_NAZI, 235.0f, 95.0f, 230.0f, qtrue, qfalse, NULL
	},
	{
		RTCW_AICHAR_BLACKGUARD, "ai_blackguard", "blackguard", "Black Guard", "blackguard", "default",
		{ -16.0f, -16.0f, -24.0f }, { 16.0f, 16.0f, 48.0f },
		160, WP_FG42, RTCW_AITEAM_NAZI, 230.0f, 95.0f, 220.0f, qtrue, qfalse, NULL
	},
	{
		RTCW_AICHAR_PARTISAN, "ai_partisan", "partisan", "Partisan", "partisan", "default",
		{ -16.0f, -16.0f, -24.0f }, { 16.0f, 16.0f, 48.0f },
		100, WP_MP40, RTCW_AITEAM_ALLIES, 220.0f, 90.0f, 200.0f, qtrue, qfalse, NULL
	},
	{
		RTCW_AICHAR_CIVILIAN, "ai_civilian", "civilian", "Civilian", "mechanic", "default",
		{ -16.0f, -16.0f, -24.0f }, { 16.0f, 16.0f, 48.0f },
		80, WP_LUGER, RTCW_AITEAM_NEUTRAL, 200.0f, 85.0f, 180.0f, qtrue, qfalse, NULL
	},
	{
		RTCW_AICHAR_DRZ, "ai_drz", "drz", "Surgeon", "drz", "default",
		{ -16.0f, -16.0f, -24.0f }, { 16.0f, 16.0f, 48.0f },
		60, WP_LUGER, RTCW_AITEAM_NAZI, 205.0f, 85.0f, 190.0f, qtrue, qfalse, NULL
	},
	{
		RTCW_AICHAR_DOC, "ai_doc", "doc", "Doctor", "doc", "default",
		{ -16.0f, -16.0f, -24.0f }, { 16.0f, 16.0f, 48.0f },
		60, WP_NONE, RTCW_AITEAM_NAZI, 195.0f, 85.0f, 185.0f, qtrue, qfalse, NULL
	},
	{
		RTCW_AICHAR_OFFICER, "ai_officer", "officer", "SS Officer", "officerss", "default",
		{ -16.0f, -16.0f, -24.0f }, { 16.0f, 16.0f, 48.0f },
		110, WP_LUGER, RTCW_AITEAM_NAZI, 220.0f, 90.0f, 205.0f, qtrue, qfalse, NULL
	},
	{
		RTCW_AICHAR_SUPERSOLDIER, "ai_supersoldier", "supersoldier", "Super Soldier", "supersoldier", "default",
		{ -32.0f, -32.0f, -24.0f }, { 32.0f, 32.0f, 64.0f },
		450, WP_VENOM, RTCW_AITEAM_NAZI, 170.0f, 90.0f, 160.0f, qtrue, qfalse, NULL
	},
	{
		RTCW_AICHAR_STIMSOLDIER_DUAL, "ai_stimsoldier_dual", "stimsoldier", "Stim Soldier", "protosoldier", "default",
		{ -32.0f, -32.0f, -24.0f }, { 32.0f, 32.0f, 64.0f },
		300, WP_MP40, RTCW_AITEAM_NAZI, 180.0f, 85.0f, 180.0f, qtrue, qfalse, NULL
	},
	{
		RTCW_AICHAR_STIMSOLDIER_ROCKET, "ai_stimsoldier_rocket", "stimsoldier_rocket", "Stim Soldier (Rocket)", "protosoldier", "default",
		{ -32.0f, -32.0f, -24.0f }, { 32.0f, 32.0f, 64.0f },
		300, WP_PANZERFAUST, RTCW_AITEAM_NAZI, 180.0f, 85.0f, 180.0f, qtrue, qfalse, NULL
	},
	{
		RTCW_AICHAR_STIMSOLDIER_TESLA, "ai_stimsoldier_tesla", "stimsoldier_tesla", "Stim Soldier (Tesla)", "protosoldier", "default",
		{ -32.0f, -32.0f, -24.0f }, { 32.0f, 32.0f, 64.0f },
		300, WP_TESLA, RTCW_AITEAM_NAZI, 180.0f, 85.0f, 180.0f, qtrue, qfalse, NULL
	},
	{
		RTCW_AICHAR_PROTOSOLDIER, "ai_protosoldier", "protosoldier", "Proto-Soldier", "protosoldier", "default",
		{ -32.0f, -32.0f, -24.0f }, { 32.0f, 32.0f, 64.0f },
		500, WP_VENOM, RTCW_AITEAM_NAZI, 170.0f, 80.0f, 160.0f, qtrue, qfalse, NULL
	},
	{
		RTCW_AICHAR_HELGA, "ai_boss_helga", "helga", "Helga von Bulow", "beast", "default",
		{ -32.0f, -32.0f, -24.0f }, { 32.0f, 32.0f, 64.0f },
		1000, WP_NONE, RTCW_AITEAM_MONSTER, 210.0f, 95.0f, 200.0f, qtrue, qfalse, NULL
	},
	{
		RTCW_AICHAR_HEINRICH, "ai_boss_heinrich", "heinrich", "Heinrich I", "heinrich", "default",
		{ -32.0f, -32.0f, -24.0f }, { 32.0f, 32.0f, 96.0f },
		2000, WP_NONE, RTCW_AITEAM_MONSTER, 175.0f, 85.0f, 160.0f, qtrue, qfalse, NULL
	},
	{
		RTCW_AICHAR_DEATHSHEAD, "ai_deathshead", "deathshead", "Deathshead", "deathshead1", "default",
		{ -16.0f, -16.0f, -24.0f }, { 16.0f, 16.0f, 48.0f },
		150, WP_LUGER, RTCW_AITEAM_NAZI, 205.0f, 85.0f, 190.0f, qtrue, qfalse, NULL
	},
	{
		RTCW_AICHAR_HIMMLER, "ai_himmler", "himmler", "Himmler", "himmler", "default",
		{ -16.0f, -16.0f, -24.0f }, { 16.0f, 16.0f, 48.0f },
		100, WP_NONE, RTCW_AITEAM_NAZI, 200.0f, 85.0f, 185.0f, qtrue, qfalse, NULL
	},
	{
		RTCW_AICHAR_ZEMPH, "ai_zemph", "zemph", "Professor Zemph", "zemph", "default",
		{ -16.0f, -16.0f, -24.0f }, { 16.0f, 16.0f, 48.0f },
		80, WP_NONE, RTCW_AITEAM_NAZI, 200.0f, 85.0f, 185.0f, qtrue, qfalse, NULL
	},
	{
		RTCW_AICHAR_DIRECTOR, "ai_director", "director", "OSA Director", "director", "default",
		{ -16.0f, -16.0f, -24.0f }, { 16.0f, 16.0f, 48.0f },
		100, WP_NONE, RTCW_AITEAM_ALLIES, 200.0f, 85.0f, 185.0f, qtrue, qfalse, NULL
	},
	{
		RTCW_AICHAR_HELGA_HUMAN, "ai_helga_human", "helga_human", "Helga von Bulow", "helga", "default",
		{ -16.0f, -16.0f, -24.0f }, { 16.0f, 16.0f, 48.0f },
		140, WP_LUGER, RTCW_AITEAM_NAZI, 215.0f, 90.0f, 200.0f, qtrue, qfalse, NULL
	},
	{
		RTCW_AICHAR_INGE, "ai_inge", "inge", "Frau Wagner", "inge", "default",
		{ -16.0f, -16.0f, -24.0f }, { 16.0f, 16.0f, 48.0f },
		80, WP_NONE, RTCW_AITEAM_ALLIES, 200.0f, 85.0f, 185.0f, qtrue, qfalse, NULL
	},
	{
		RTCW_AICHAR_EVA, "ai_eva", "eva", "Eva", "eva", "default",
		{ -16.0f, -16.0f, -24.0f }, { 16.0f, 16.0f, 48.0f },
		100, WP_NONE, RTCW_AITEAM_ALLIES, 210.0f, 90.0f, 200.0f, qtrue, qfalse, NULL
	},
	{
		RTCW_AICHAR_PRIESTESS, "ai_priestess", "priestess", "Marianna", "priestess", "default",
		{ -16.0f, -16.0f, -24.0f }, { 16.0f, 16.0f, 48.0f },
		160, WP_NONE, RTCW_AITEAM_NAZI, 220.0f, 90.0f, 210.0f, qtrue, qfalse, NULL
	},
	{
		RTCW_AICHAR_HANS, "ai_hans", "hans", "Hans", "hans", "default",
		{ -16.0f, -16.0f, -24.0f }, { 16.0f, 16.0f, 48.0f },
		100, WP_MP40, RTCW_AITEAM_NAZI, 215.0f, 90.0f, 200.0f, qtrue, qfalse, NULL
	},
	{
		RTCW_AICHAR_HIGGS, "ai_higgs", "higgs", "Higgs", "higgs", "default",
		{ -16.0f, -16.0f, -24.0f }, { 16.0f, 16.0f, 48.0f },
		100, WP_NONE, RTCW_AITEAM_ALLIES, 200.0f, 85.0f, 185.0f, qtrue, qfalse, NULL
	},
	{
		RTCW_AICHAR_JACK, "ai_jack", "jack", "Jack", "jack", "default",
		{ -16.0f, -16.0f, -24.0f }, { 16.0f, 16.0f, 48.0f },
		100, WP_NONE, RTCW_AITEAM_ALLIES, 200.0f, 85.0f, 185.0f, qtrue, qfalse, NULL
	},
	{
		RTCW_AICHAR_MURPHY, "ai_murphy", "murphy", "Sgt. Murphy", "murphy", "default",
		{ -16.0f, -16.0f, -24.0f }, { 16.0f, 16.0f, 48.0f },
		100, WP_NONE, RTCW_AITEAM_ALLIES, 200.0f, 85.0f, 185.0f, qtrue, qfalse, NULL
	},
	{
		RTCW_AICHAR_TRENCH, "ai_trench", "trench", "Gestapo Officer", "trench", "default",
		{ -16.0f, -16.0f, -24.0f }, { 16.0f, 16.0f, 48.0f },
		120, WP_LUGER, RTCW_AITEAM_NAZI, 215.0f, 90.0f, 200.0f, qtrue, qfalse, NULL
	},
	{
		RTCW_AICHAR_DARKKNIGHT, "ai_darkknight", "darkknight", "Dark Knight", "dark", "default",
		{ -24.0f, -24.0f, -24.0f }, { 24.0f, 24.0f, 64.0f },
		600, WP_NONE, RTCW_AITEAM_MONSTER, 195.0f, 90.0f, 190.0f, qtrue, qfalse, NULL
	},
	{
		RTCW_AICHAR_FEMZOMBIE, "ai_femzombie", "femzombie", "Female Zombie", "femzombie", "default",
		{ -16.0f, -16.0f, -24.0f }, { 16.0f, 16.0f, 48.0f },
		180, WP_NONE, RTCW_AITEAM_MONSTER, 190.0f, 85.0f, 190.0f, qtrue, qfalse, NULL
	},
	{
		RTCW_AICHAR_Q3_SARGE, "sarge", "ai_sarge", "Sarge", "sarge", "default",
		{ -15.0f, -15.0f, -24.0f }, { 15.0f, 15.0f, 32.0f },
		125, WP_MACHINEGUN, RTCW_AITEAM_NAZI, 240.0f, 110.0f, 240.0f, qfalse, qfalse, NULL
	},
	{
		RTCW_AICHAR_Q3_RANGER, "ranger", "ai_ranger", "Ranger", "ranger", "default",
		{ -15.0f, -15.0f, -24.0f }, { 15.0f, 15.0f, 32.0f },
		125, WP_SHOTGUN, RTCW_AITEAM_ALLIES, 240.0f, 110.0f, 240.0f, qfalse, qfalse, NULL
	},
	{
		RTCW_AICHAR_Q3_GRUNT, "grunt", "ai_grunt", "Grunt", "grunt", "default",
		{ -15.0f, -15.0f, -24.0f }, { 15.0f, 15.0f, 32.0f },
		125, WP_PLASMAGUN, RTCW_AITEAM_NAZI, 240.0f, 110.0f, 240.0f, qfalse, qfalse, NULL
	},
	{
		RTCW_AICHAR_Q3_VISOR, "visor", "ai_visor", "Visor", "visor", "default",
		{ -15.0f, -15.0f, -24.0f }, { 15.0f, 15.0f, 32.0f },
		125, WP_RAILGUN, RTCW_AITEAM_NAZI, 240.0f, 110.0f, 240.0f, qfalse, qfalse, NULL
	},
	{
		RTCW_AICHAR_Q3_MAJOR, "major", "ai_major", "Major", "major", "default",
		{ -15.0f, -15.0f, -24.0f }, { 15.0f, 15.0f, 32.0f },
		125, WP_ROCKET_LAUNCHER, RTCW_AITEAM_ALLIES, 240.0f, 110.0f, 240.0f, qfalse, qfalse, NULL
	}
};

const rtcwAiCharDef_t *BG_RtcwGetAiCharDef( int charId ) {
	if ( charId <= RTCW_AICHAR_NONE || charId >= RTCW_AICHAR_COUNT ) {
		return NULL;
	}
	return &s_rtcwAiCharDefs[charId];
}

rtcwAiChar_t BG_RtcwFindAiCharByName( const char *name ) {
	int i;

	if ( !name || !name[0] ) {
		return RTCW_AICHAR_NONE;
	}
	for ( i = 1; i < RTCW_AICHAR_COUNT; i++ ) {
		if ( !Q_stricmp( name, s_rtcwAiCharDefs[i].classname )
			|| !Q_stricmp( name, s_rtcwAiCharDefs[i].shortAlias )
			|| !Q_stricmp( name, s_rtcwAiCharDefs[i].modelDir ) ) {
			return (rtcwAiChar_t)i;
		}
	}
	if ( !Q_stricmp( name, "nazi" ) ) {
		return RTCW_AICHAR_SOLDIER;
	}
	return RTCW_AICHAR_NONE;
}

static qboolean BG_RtcwIsNumberToken( const char *tok ) {
	int i = 0;

	if ( !tok || !tok[0] ) {
		return qfalse;
	}
	if ( tok[0] == '-' || tok[0] == '+' ) {
		i = 1;
	}
	if ( !tok[i] ) {
		return qfalse;
	}
	for ( ; tok[i]; i++ ) {
		if ( ( tok[i] < '0' || tok[i] > '9' ) && tok[i] != '.' ) {
			return qfalse;
		}
	}
	return qtrue;
}

qboolean BG_RtcwParseWolfAnimText( const char *text, rtcwWolfAnimTable_t *outTable ) {
	char *text_p;
	char *token;
	qboolean inAnims = qfalse;

	if ( !outTable ) {
		return qfalse;
	}
	Com_Memset( outTable, 0, sizeof( *outTable ) );
	outTable->legsIdleIndex = -1;
	outTable->torsoStandIndex = -1;

	if ( !text || !text[0] ) {
		return qfalse;
	}

	text_p = (char *)text;
	while ( 1 ) {
		token = COM_Parse( &text_p );
		if ( !token || !token[0] ) {
			break;
		}

		if ( !inAnims ) {
			if ( !Q_stricmp( token, "VERSION" ) ) {
				token = COM_ParseExt( &text_p, qfalse );
				outTable->version = atoi( token );
				continue;
			}
			if ( !Q_stricmp( token, "SKELETAL" ) ) {
				outTable->isSkeletal = qtrue;
				continue;
			}
			if ( !Q_stricmp( token, "STARTANIMS" ) ) {
				inAnims = qtrue;
				continue;
			}
			continue;
		}

		if ( !Q_stricmp( token, "ENDANIMS" ) ) {
			break;
		}

		/*
		 * Note: Loper wolfanim.cfg has a typo "both dead3" (space instead of underscore)
		 * on two lines, so merge non-numeric name continuations before the 5 numbers.
		 */
		{
			char animName[48];
			char nextTok[MAX_QPATH];
			int firstFrame, numFrames, loopFrames, fps, moveSpeed;

			Q_strncpyz( animName, token, sizeof( animName ) );
			token = COM_ParseExt( &text_p, qfalse );
			if ( !token[0] ) {
				continue;
			}
			if ( !BG_RtcwIsNumberToken( token ) ) {
				Q_strncpyz( nextTok, token, sizeof( nextTok ) );
				Q_strcat( animName, sizeof( animName ), "_" );
				Q_strcat( animName, sizeof( animName ), nextTok );
				token = COM_ParseExt( &text_p, qfalse );
				if ( !BG_RtcwIsNumberToken( token ) ) {
					SkipRestOfLine( &text_p );
					continue;
				}
			}

			firstFrame = atoi( token );
			token = COM_ParseExt( &text_p, qfalse );
			numFrames = atoi( token );
			token = COM_ParseExt( &text_p, qfalse );
			loopFrames = atoi( token );
			token = COM_ParseExt( &text_p, qfalse );
			fps = atoi( token );
			token = COM_ParseExt( &text_p, qfalse );
			moveSpeed = token[0] ? atoi( token ) : 0;
			SkipRestOfLine( &text_p );

			if ( !Q_stricmp( animName, "base_frame" ) ) {
				outTable->baseFrame = firstFrame;
				continue;
			}

			if ( outTable->numAnims < RTCW_MAX_WOLFANIMS ) {
				int idx = outTable->numAnims++;
				rtcwAnimSpan_t *sp = &outTable->anims[idx];

				Q_strncpyz( sp->name, animName, sizeof( sp->name ) );
				sp->firstFrame = firstFrame;
				sp->numFrames = numFrames;
				sp->loopFrames = loopFrames;
				sp->frameLerp = ( fps > 0 ) ? ( 1000 / fps ) : 100;
				sp->moveSpeed = moveSpeed;

				if ( !Q_stricmp( animName, "legs_idle" ) && outTable->legsIdleIndex < 0 ) {
					outTable->legsIdleIndex = idx;
				} else if ( !Q_stricmp( animName, "torso_stand" ) && outTable->torsoStandIndex < 0 ) {
					outTable->torsoStandIndex = idx;
				}
			}
		}
	}

	outTable->valid = ( outTable->numAnims > 0 ) ? qtrue : qfalse;
	return outTable->valid;
}

qboolean BG_RtcwParseQ3AnimText( const char *text, rtcwWolfAnimTable_t *outTable ) {
	static const char *const q3AnimNames[MAX_ANIMATIONS] = {
		"both_death1",
		"both_dead1",
		"both_death2",
		"both_dead2",
		"both_death3",
		"both_dead3",
		"torso_gesture",
		"torso_attack",
		"torso_attack2",
		"torso_drop",
		"torso_raise",
		"torso_stand",
		"torso_stand2",
		"legs_walkcr",
		"legs_walk",
		"legs_run",
		"legs_back",
		"legs_swim",
		"legs_jump",
		"legs_land",
		"legs_jumpb",
		"legs_landb",
		"legs_idle",
		"legs_idlecr",
		"legs_turn",
		"torso_getflag",
		"torso_guardbase",
		"torso_patrol",
		"torso_followme",
		"torso_affirmative",
		"torso_negative"
	};
	char *text_p;
	char *prev;
	char *token;
	int skip = 0;
	int i;

	if ( !outTable ) {
		return qfalse;
	}
	Com_Memset( outTable, 0, sizeof( *outTable ) );
	outTable->legsIdleIndex = -1;
	outTable->torsoStandIndex = -1;

	if ( !text || !text[0] ) {
		return qfalse;
	}

	text_p = (char *)text;
	while ( 1 ) {
		prev = text_p;
		token = COM_Parse( &text_p );
		if ( !token || !token[0] ) {
			break;
		}
		if ( !Q_stricmp( token, "footsteps" ) || !Q_stricmp( token, "sex" ) ) {
			COM_Parse( &text_p );
			continue;
		}
		if ( !Q_stricmp( token, "headoffset" ) ) {
			COM_Parse( &text_p );
			COM_Parse( &text_p );
			COM_Parse( &text_p );
			continue;
		}
		if ( !Q_stricmp( token, "fixedlegs" ) || !Q_stricmp( token, "fixedtorso" ) ) {
			continue;
		}
		if ( BG_RtcwIsNumberToken( token ) ) {
			text_p = prev;
			break;
		}
	}

	for ( i = 0; i < MAX_ANIMATIONS; i++ ) {
		rtcwAnimSpan_t *sp = &outTable->anims[i];
		int firstFrame, numFrames, loopFrames, fps;

		Q_strncpyz( sp->name, q3AnimNames[i], sizeof( sp->name ) );
		token = COM_Parse( &text_p );
		if ( !token || !token[0] ) {
			if ( i >= TORSO_GETFLAG && i <= TORSO_NEGATIVE ) {
				*sp = outTable->anims[TORSO_GESTURE];
				Q_strncpyz( sp->name, q3AnimNames[i], sizeof( sp->name ) );
				outTable->numAnims = i + 1;
				continue;
			}
			break;
		}

		firstFrame = atoi( token );
		if ( i == LEGS_WALKCR ) {
			skip = firstFrame - outTable->anims[TORSO_GESTURE].firstFrame;
		}
		if ( i >= LEGS_WALKCR && i < TORSO_GETFLAG ) {
			firstFrame -= skip;
		}

		token = COM_Parse( &text_p );
		if ( !token || !token[0] ) {
			break;
		}
		numFrames = atoi( token );
		if ( numFrames < 0 ) {
			numFrames = -numFrames;
		}

		token = COM_Parse( &text_p );
		if ( !token || !token[0] ) {
			break;
		}
		loopFrames = atoi( token );

		token = COM_Parse( &text_p );
		if ( !token || !token[0] ) {
			break;
		}
		fps = atoi( token );
		if ( fps <= 0 ) {
			fps = 15;
		}

		sp->firstFrame = firstFrame;
		sp->numFrames = numFrames;
		sp->loopFrames = loopFrames;
		sp->frameLerp = 1000 / fps;
		sp->moveSpeed = ( i >= LEGS_WALKCR && i <= LEGS_BACK ) ? 120 : 0;
		outTable->numAnims = i + 1;
	}

	if ( outTable->numAnims <= LEGS_IDLE ) {
		return qfalse;
	}

	outTable->isSkeletal = qfalse;
	outTable->legsIdleIndex = LEGS_IDLE;
	outTable->torsoStandIndex = TORSO_STAND;
	outTable->baseFrame = outTable->anims[LEGS_IDLE].firstFrame;
	outTable->valid = qtrue;
	return qtrue;
}

int BG_RtcwFindWolfAnimIndex( const rtcwWolfAnimTable_t *table, const char *animName ) {
	int i;

	if ( !table || !table->valid || !animName || !animName[0] ) {
		return -1;
	}
	for ( i = 0; i < table->numAnims; i++ ) {
		if ( !Q_stricmp( table->anims[i].name, animName ) ) {
			return i;
		}
	}
	return -1;
}

int BG_RtcwWolfAnimDurationMs( const rtcwAnimSpan_t *span ) {
	if ( !span || span->numFrames <= 0 ) {
		return 0;
	}
	return span->numFrames * ( span->frameLerp > 0 ? span->frameLerp : 66 );
}
