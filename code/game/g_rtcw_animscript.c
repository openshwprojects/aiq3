/*
===========================================================================
Copyright (C) 1999-2010 id Software LLC, a ZeniMax Media company.

RTCW character animation script (models/players/<dir>/wolfanim.script)
parser and condition-driven animation/sound selector for qagame.
===========================================================================
*/
#include "g_local.h"
#include "g_rtcw_animscript.h"

#define WBIT_NONE			( 1u << 0 )
#define WBIT_KNIFE			( 1u << 1 )
#define WBIT_LUGER			( 1u << 2 )
#define WBIT_COLT			( 1u << 3 )
#define WBIT_SILENCER		( 1u << 4 )
#define WBIT_AKIMBO			( 1u << 5 )
#define WBIT_MP40			( 1u << 6 )
#define WBIT_THOMPSON		( 1u << 7 )
#define WBIT_STEN			( 1u << 8 )
#define WBIT_MAUSER			( 1u << 9 )
#define WBIT_SNIPER			( 1u << 10 )
#define WBIT_GARAND			( 1u << 11 )
#define WBIT_FG42			( 1u << 12 )
#define WBIT_FLAMETHROWER	( 1u << 13 )
#define WBIT_VENOM			( 1u << 14 )
#define WBIT_TESLA			( 1u << 15 )
#define WBIT_PANZERFAUST	( 1u << 16 )
#define WBIT_GRENADE		( 1u << 17 )
#define WBIT_PINEAPPLE		( 1u << 18 )
#define WBIT_DYNAMITE		( 1u << 19 )
#define WBIT_MONSTER1		( 1u << 20 )
#define WBIT_MONSTER2		( 1u << 21 )
#define WBIT_MONSTER3		( 1u << 22 )

#define WSET_DEFAULT_PISTOLS	( WBIT_LUGER | WBIT_COLT | WBIT_SILENCER | WBIT_AKIMBO )
#define WSET_DEFAULT_SMGS		( WBIT_MP40 | WBIT_THOMPSON | WBIT_STEN | WBIT_FG42 | WBIT_FLAMETHROWER )
#define WSET_DEFAULT_RIFLES		( WBIT_MAUSER | WBIT_SNIPER | WBIT_GARAND )
#define WSET_DEFAULT_THROWS		( WBIT_GRENADE | WBIT_PINEAPPLE | WBIT_DYNAMITE )
#define WSET_DEFAULT_1H			( WSET_DEFAULT_PISTOLS )
#define WSET_DEFAULT_2H			( WSET_DEFAULT_SMGS | WSET_DEFAULT_RIFLES | WBIT_PANZERFAUST | WBIT_VENOM | WBIT_TESLA )

#define RTCW_MAX_SCRIPT_MACROS	32

typedef struct {
	char			name[40];
	qboolean		isMoveMacro;
	unsigned int	mask;
} rtcwScriptMacro_t;

typedef struct {
	int					numMacros;
	rtcwScriptMacro_t	macros[RTCW_MAX_SCRIPT_MACROS];
} rtcwScriptMacroTable_t;

unsigned int G_RtcwWeaponToScriptMask( int weapon ) {
	switch ( weapon ) {
	case WP_NONE:
		return WBIT_NONE;
	case WP_GAUNTLET:
	case WP_RTCW_KNIFE:
		return WBIT_KNIFE;
	case WP_LUGER:
		return WBIT_LUGER;
	case WP_SILENCER:
		return WBIT_SILENCER;
	case WP_COLT:
		return WBIT_COLT;
	case WP_AKIMBO:
		return WBIT_AKIMBO | WBIT_COLT;
	case WP_MP40:
		return WBIT_MP40;
	case WP_THOMPSON:
		return WBIT_THOMPSON;
	case WP_STEN:
		return WBIT_STEN;
	case WP_MAUSER:
		return WBIT_MAUSER;
	case WP_SNIPERRIFLE:
		return WBIT_SNIPER | WBIT_MAUSER;
	case WP_GARAND:
	case WP_SNOOPERSCOPE:
		return WBIT_GARAND;
	case WP_FG42:
	case WP_FG42SCOPE:
		return WBIT_FG42 | WBIT_MP40;
	case WP_FLAMETHROWER:
		return WBIT_FLAMETHROWER;
	case WP_VENOM:
		return WBIT_VENOM;
	case WP_TESLA:
	case WP_LIGHTNING:
		return WBIT_TESLA | WBIT_MP40;
	case WP_PANZERFAUST:
	case WP_ROCKET_LAUNCHER:
	case WP_BFG:
		return WBIT_PANZERFAUST | WBIT_MP40;
	case WP_RTCW_GRENADE:
	case WP_GRENADE_LAUNCHER:
		return WBIT_GRENADE;
	case WP_RTCW_PINEAPPLE:
		return WBIT_PINEAPPLE;
	case WP_RTCW_DYNAMITE:
		return WBIT_DYNAMITE;
	case WP_RAILGUN:
		return WBIT_MAUSER;
	case WP_MACHINEGUN:
	case WP_SHOTGUN:
	case WP_PLASMAGUN:
#ifdef MISSIONPACK
	case WP_NAILGUN:
	case WP_CHAINGUN:
	case WP_PROX_LAUNCHER:
#endif
		return WBIT_MP40;
	case RTCW_MONSTER_WEAP_1:
		return WBIT_MONSTER1;
	case RTCW_MONSTER_WEAP_2:
		return WBIT_MONSTER2;
	case RTCW_MONSTER_WEAP_3:
		return WBIT_MONSTER3;
	default:
		return WBIT_NONE;
	}
}

unsigned int G_RtcwModToEnemyScriptMask( int mod ) {
	switch ( mod ) {
	case MOD_GAUNTLET:
	case MOD_RTCW_KNIFE:
		return WBIT_KNIFE;
	case MOD_FLAMETHROWER:
	case MOD_LAVA:
		return WBIT_FLAMETHROWER;
	case MOD_TESLA:
	case MOD_LIGHTNING:
	case MOD_LOPER_HIT:
	case MOD_LOPER_LEAP:
	case MOD_LOPER_GROUND:
		return WBIT_TESLA;
	case MOD_MAUSER:
	case MOD_SNIPERRIFLE:
	case MOD_GARAND:
	case MOD_SNOOPERSCOPE:
	case MOD_RAILGUN:
		return WBIT_MAUSER;
	case MOD_ROCKET:
	case MOD_ROCKET_SPLASH:
	case MOD_PANZERFAUST:
	case MOD_PANZERFAUST_SPLASH:
	case MOD_BFG:
	case MOD_BFG_SPLASH:
		return WBIT_PANZERFAUST;
	case MOD_LUGER:
		return WBIT_LUGER;
	case MOD_SILENCER:
		return WBIT_SILENCER;
	case MOD_COLT:
	case MOD_AKIMBO:
		return WBIT_COLT;
	default:
		return WBIT_MP40;
	}
}

static int G_RtcwLookupMoveTypeName( const char *name ) {
	if ( !Q_stricmp( name, "idle" ) ) return RTCW_AMOVE_IDLE;
	if ( !Q_stricmp( name, "idlecr" ) ) return RTCW_AMOVE_IDLECR;
	if ( !Q_stricmp( name, "walk" ) ) return RTCW_AMOVE_WALK;
	if ( !Q_stricmp( name, "walkcr" ) ) return RTCW_AMOVE_WALKCR;
	if ( !Q_stricmp( name, "walkcrbk" ) ) return RTCW_AMOVE_WALKCRBK;
	if ( !Q_stricmp( name, "walkbk" ) ) return RTCW_AMOVE_WALKBK;
	if ( !Q_stricmp( name, "run" ) ) return RTCW_AMOVE_RUN;
	if ( !Q_stricmp( name, "runbk" ) ) return RTCW_AMOVE_RUNBK;
	if ( !Q_stricmp( name, "straferight" ) ) return RTCW_AMOVE_STRAFERIGHT;
	if ( !Q_stricmp( name, "strafeleft" ) ) return RTCW_AMOVE_STRAFELEFT;
	if ( !Q_stricmp( name, "turnright" ) ) return RTCW_AMOVE_TURNRIGHT;
	if ( !Q_stricmp( name, "turnleft" ) ) return RTCW_AMOVE_TURNLEFT;
	return -1;
}

static int G_RtcwLookupStateName( const char *name ) {
	if ( !Q_stricmp( name, "relaxed" ) ) return RTCW_ASTATE_RELAXED;
	if ( !Q_stricmp( name, "query" ) ) return RTCW_ASTATE_QUERY;
	if ( !Q_stricmp( name, "alert" ) ) return RTCW_ASTATE_ALERT;
	if ( !Q_stricmp( name, "combat" ) ) return RTCW_ASTATE_COMBAT;
	return -1;
}

static int G_RtcwLookupEventName( const char *name ) {
	if ( !Q_stricmp( name, "fireweapon" ) ) return RTCW_AEVENT_FIREWEAPON;
	if ( !Q_stricmp( name, "raiseweapon" ) ) return RTCW_AEVENT_RAISEWEAPON;
	if ( !Q_stricmp( name, "reload" ) ) return RTCW_AEVENT_RELOAD;
	if ( !Q_stricmp( name, "death" ) ) return RTCW_AEVENT_DEATH;
	if ( !Q_stricmp( name, "pain" ) ) return RTCW_AEVENT_PAIN;
	if ( !Q_stricmp( name, "jump" ) ) return RTCW_AEVENT_JUMP;
	if ( !Q_stricmp( name, "jumpbk" ) ) return RTCW_AEVENT_JUMPBK;
	if ( !Q_stricmp( name, "land" ) ) return RTCW_AEVENT_LAND;
	if ( !Q_stricmp( name, "revive" ) ) return RTCW_AEVENT_REVIVE;
	return -1;
}

static int G_RtcwLookupImpactBit( const char *name ) {
	if ( !Q_stricmp( name, "head" ) ) return ( 1 << RTCW_IMPACT_HEAD );
	if ( !Q_stricmp( name, "chest" ) ) return ( 1 << RTCW_IMPACT_CHEST );
	if ( !Q_stricmp( name, "gut" ) ) return ( 1 << RTCW_IMPACT_GUT );
	if ( !Q_stricmp( name, "groin" ) ) return ( 1 << RTCW_IMPACT_GROIN );
	if ( !Q_stricmp( name, "shoulder_right" ) ) return ( 1 << RTCW_IMPACT_SHOULDER_RIGHT );
	if ( !Q_stricmp( name, "shoulder_left" ) ) return ( 1 << RTCW_IMPACT_SHOULDER_LEFT );
	if ( !Q_stricmp( name, "knee_right" ) ) return ( 1 << RTCW_IMPACT_KNEE_RIGHT );
	if ( !Q_stricmp( name, "knee_left" ) ) return ( 1 << RTCW_IMPACT_KNEE_LEFT );
	return 0;
}

static unsigned int G_RtcwResolveWeaponPhrase( const char *phrase, const rtcwScriptMacroTable_t *macros ) {
	int i;

	if ( !phrase || !phrase[0] ) {
		return 0;
	}
	for ( i = 0; macros && i < macros->numMacros; i++ ) {
		if ( !macros->macros[i].isMoveMacro && !Q_stricmp( phrase, macros->macros[i].name ) ) {
			return macros->macros[i].mask;
		}
	}

	if ( !Q_stricmp( phrase, "all" ) ) return 0xFFFFFFFFu;
	if ( !Q_stricmp( phrase, "none" ) ) return WBIT_NONE;
	if ( !Q_stricmp( phrase, "knife" ) ) return WBIT_KNIFE;
	if ( !Q_stricmp( phrase, "luger" ) ) return WBIT_LUGER;
	if ( !Q_stricmp( phrase, "colt" ) ) return WBIT_COLT;
	if ( !Q_stricmp( phrase, "sp5 pistol" ) || !Q_stricmp( phrase, "silencer" ) ) return WBIT_SILENCER;
	if ( !Q_stricmp( phrase, "dual colts" ) || !Q_stricmp( phrase, "akimbo" ) ) return WBIT_AKIMBO;
	if ( !Q_stricmp( phrase, "mp40" ) ) return WBIT_MP40;
	if ( !Q_stricmp( phrase, "thompson" ) ) return WBIT_THOMPSON;
	if ( !Q_stricmp( phrase, "sten" ) ) return WBIT_STEN;
	if ( !Q_stricmp( phrase, "mauser rifle" ) || !Q_stricmp( phrase, "mauser" ) ) return WBIT_MAUSER;
	if ( !Q_stricmp( phrase, "sniper scope" ) || !Q_stricmp( phrase, "sniper rifle" ) ) return WBIT_SNIPER;
	if ( !Q_stricmp( phrase, "snooper rifle" ) || !Q_stricmp( phrase, "garand" ) ) return WBIT_GARAND;
	if ( !Q_stricmp( phrase, "fg42" ) || !Q_stricmp( phrase, "fg42 paratroop rifle" )
		|| !Q_stricmp( phrase, "fg42 scope" ) ) return WBIT_FG42;
	if ( !Q_stricmp( phrase, "flamethrower" ) ) return WBIT_FLAMETHROWER;
	if ( !Q_stricmp( phrase, "venom" ) ) return WBIT_VENOM;
	if ( !Q_stricmp( phrase, "tesla gun" ) || !Q_stricmp( phrase, "tesla" ) ) return WBIT_TESLA;
	if ( !Q_stricmp( phrase, "panzerfaust" ) ) return WBIT_PANZERFAUST;
	if ( !Q_stricmp( phrase, "grenade" ) ) return WBIT_GRENADE;
	if ( !Q_stricmp( phrase, "pineapple" ) ) return WBIT_PINEAPPLE;
	if ( !Q_stricmp( phrase, "dynamite weapon" ) || !Q_stricmp( phrase, "dynamite" ) ) return WBIT_DYNAMITE;
	if ( !Q_stricmp( phrase, "monsterattack1" ) || !Q_stricmp( phrase, "monster1" ) ) return WBIT_MONSTER1;
	if ( !Q_stricmp( phrase, "monsterattack2" ) || !Q_stricmp( phrase, "monster2" ) ) return WBIT_MONSTER2;
	if ( !Q_stricmp( phrase, "monsterattack3" ) || !Q_stricmp( phrase, "monster3" ) ) return WBIT_MONSTER3;

	if ( !Q_stricmp( phrase, "pistols" ) ) return WSET_DEFAULT_PISTOLS;
	if ( !Q_stricmp( phrase, "machineguns" ) ) return WSET_DEFAULT_SMGS;
	if ( !Q_stricmp( phrase, "rifles" ) ) return WSET_DEFAULT_RIFLES;
	if ( !Q_stricmp( phrase, "throwables" ) ) return WSET_DEFAULT_THROWS;
	if ( !Q_stricmp( phrase, "one_handed_weapons" ) ) return WSET_DEFAULT_1H;
	if ( !Q_stricmp( phrase, "two_handed_weapons" ) ) return WSET_DEFAULT_2H;

	return 0;
}

static unsigned int G_RtcwResolveMovePhrase( const char *phrase, const rtcwScriptMacroTable_t *macros ) {
	int i;
	int mt;

	if ( !phrase || !phrase[0] ) {
		return 0;
	}
	for ( i = 0; macros && i < macros->numMacros; i++ ) {
		if ( macros->macros[i].isMoveMacro && !Q_stricmp( phrase, macros->macros[i].name ) ) {
			return macros->macros[i].mask;
		}
	}

	mt = G_RtcwLookupMoveTypeName( phrase );
	if ( mt >= 0 ) {
		return ( 1u << mt );
	}
	if ( !Q_stricmp( phrase, "crouching" ) ) {
		return ( 1u << RTCW_AMOVE_IDLECR ) | ( 1u << RTCW_AMOVE_WALKCR ) | ( 1u << RTCW_AMOVE_WALKCRBK );
	}
	if ( !Q_stricmp( phrase, "backstep" ) ) {
		return ( 1u << RTCW_AMOVE_WALKBK ) | ( 1u << RTCW_AMOVE_RUNBK ) | ( 1u << RTCW_AMOVE_WALKCRBK );
	}
	if ( !Q_stricmp( phrase, "moving" ) ) {
		return ( 1u << RTCW_AMOVE_WALK ) | ( 1u << RTCW_AMOVE_WALKCR ) | ( 1u << RTCW_AMOVE_WALKCRBK )
			| ( 1u << RTCW_AMOVE_WALKBK ) | ( 1u << RTCW_AMOVE_RUN ) | ( 1u << RTCW_AMOVE_RUNBK )
			| ( 1u << RTCW_AMOVE_STRAFERIGHT ) | ( 1u << RTCW_AMOVE_STRAFELEFT );
	}
	return 0;
}

static void G_RtcwSkipBracedSection( char **p ) {
	int depth = 1;
	char *tok;

	while ( depth > 0 ) {
		tok = COM_ParseExt( p, qtrue );
		if ( !tok[0] ) {
			break;
		}
		if ( tok[0] == '{' && !tok[1] ) {
			depth++;
		} else if ( tok[0] == '}' && !tok[1] ) {
			depth--;
		}
	}
}

static short G_RtcwInternSoundAlias( rtcwAnimScript_t *script, const char *alias ) {
	int i;

	if ( !alias || !alias[0] ) {
		return -1;
	}
	for ( i = 0; i < script->numSounds; i++ ) {
		if ( !Q_stricmp( script->soundAliases[i], alias ) ) {
			return (short)i;
		}
	}
	if ( script->numSounds >= RTCW_MAX_SCRIPT_SOUNDS ) {
		return -1;
	}
	Q_strncpyz( script->soundAliases[script->numSounds], alias, sizeof( script->soundAliases[0] ) );
	return (short)( script->numSounds++ );
}

/*
==================
G_RtcwReadPhraseListOnLine

Reads `<phrase1> [AND <phrase2> ...]` up to `,`, `{`, or end-of-line.
Returns trailing delimiter (',' or '{' or '\0').
==================
*/
static char G_RtcwReadPhraseListOnLine( char **p, const rtcwScriptMacroTable_t *macros,
	qboolean isMoveList, unsigned int *outMask )
{
	char phrase[64];
	char delim = '\0';

	*outMask = 0;
	phrase[0] = '\0';

	while ( 1 ) {
		char *tok = COM_ParseExt( p, qfalse );
		char word[48];
		char *comma;

		if ( !tok[0] ) {
			delim = '\0';
			break;
		}
		if ( tok[0] == '{' && !tok[1] ) {
			delim = '{';
			break;
		}
		if ( tok[0] == ',' && !tok[1] ) {
			delim = ',';
			break;
		}
		if ( !Q_stricmp( tok, "AND" ) ) {
			if ( phrase[0] ) {
				*outMask |= isMoveList
					? G_RtcwResolveMovePhrase( phrase, macros )
					: G_RtcwResolveWeaponPhrase( phrase, macros );
				phrase[0] = '\0';
			}
			continue;
		}

		Q_strncpyz( word, tok, sizeof( word ) );
		comma = strchr( word, ',' );
		if ( comma ) {
			*comma = '\0';
			delim = ',';
		}
		if ( word[0] ) {
			if ( phrase[0] ) {
				Q_strcat( phrase, sizeof( phrase ), " " );
			}
			Q_strcat( phrase, sizeof( phrase ), word );
		}
		if ( delim == ',' ) {
			break;
		}
	}

	if ( phrase[0] ) {
		*outMask |= isMoveList
			? G_RtcwResolveMovePhrase( phrase, macros )
			: G_RtcwResolveWeaponPhrase( phrase, macros );
	}
	return delim;
}

static void G_RtcwParseChoiceBody( char **p, const rtcwWolfAnimTable_t *animTable,
	rtcwAnimScript_t *script, rtcwAnimScriptRule_t *rule )
{
	rule->firstChoice = script->numChoices;
	rule->numChoices = 0;

	while ( 1 ) {
		char *tok = COM_ParseExt( p, qtrue );
		int legsIdx = -1;
		int torsoIdx = -1;
		int durMs = 0;
		short soundSlot = -1;
		qboolean hasAny = qfalse;
		qboolean missingAnim = qfalse;

		if ( !tok[0] || ( tok[0] == '}' && !tok[1] ) ) {
			break;
		}
		if ( tok[0] == '{' && !tok[1] ) {
			G_RtcwSkipBracedSection( p );
			continue;
		}

		/* Parse first directive + any same-line modifiers (`legs X torso Y duration Z sound W`) */
		while ( tok && tok[0] ) {
			if ( !Q_stricmp( tok, "both" ) ) {
				char *aName = COM_ParseExt( p, qfalse );
				int idx = BG_RtcwFindWolfAnimIndex( animTable, aName );
				if ( idx >= 0 && animTable->anims[idx].numFrames > 0 ) {
					legsIdx = idx;
					torsoIdx = idx;
					hasAny = qtrue;
				} else {
					missingAnim = qtrue;
				}
			} else if ( !Q_stricmp( tok, "legs" ) ) {
				char *aName = COM_ParseExt( p, qfalse );
				int idx = BG_RtcwFindWolfAnimIndex( animTable, aName );
				if ( idx >= 0 && animTable->anims[idx].numFrames > 0 ) {
					legsIdx = idx;
					hasAny = qtrue;
				} else {
					missingAnim = qtrue;
				}
			} else if ( !Q_stricmp( tok, "torso" ) ) {
				char *aName = COM_ParseExt( p, qfalse );
				int idx = BG_RtcwFindWolfAnimIndex( animTable, aName );
				if ( idx >= 0 && animTable->anims[idx].numFrames > 0 ) {
					torsoIdx = idx;
					hasAny = qtrue;
				} else {
					missingAnim = qtrue;
				}
			} else if ( !Q_stricmp( tok, "duration" ) ) {
				char *dTok = COM_ParseExt( p, qfalse );
				durMs = atoi( dTok );
			} else if ( !Q_stricmp( tok, "sound" ) ) {
				char *sTok = COM_ParseExt( p, qfalse );
				soundSlot = G_RtcwInternSoundAlias( script, sTok );
				if ( soundSlot >= 0 ) {
					hasAny = qtrue;
				}
			} else {
				SkipRestOfLine( p );
				break;
			}
			tok = COM_ParseExt( p, qfalse );
		}

		if ( hasAny && !missingAnim && script->numChoices < RTCW_MAX_SCRIPT_CHOICES ) {
			rtcwAnimScriptChoice_t *ch = &script->choices[script->numChoices++];
			ch->legsAnimIdx = (short)legsIdx;
			ch->torsoAnimIdx = (short)torsoIdx;
			ch->durationMs = (short)( durMs > 30000 ? 30000 : durMs );
			ch->soundSlot = soundSlot;
			rule->numChoices++;
		}
	}
}

static void G_RtcwParseConditionBlock( char **p, const rtcwScriptMacroTable_t *macros,
	const rtcwWolfAnimTable_t *animTable, rtcwAnimScript_t *script, rtcwAnimScriptBlock_t *block )
{
	block->firstRule = script->numRules;
	block->numRules = 0;

	while ( 1 ) {
		char *tok = COM_ParseExt( p, qtrue );
		rtcwAnimScriptRule_t tempRule;
		char pendingDelim = '\0';

		if ( !tok[0] || ( tok[0] == '}' && !tok[1] ) ) {
			break;
		}
		if ( tok[0] == '{' && !tok[1] ) {
			G_RtcwSkipBracedSection( p );
			continue;
		}

		Com_Memset( &tempRule, 0, sizeof( tempRule ) );

		/* Parse one or more comma-separated condition clauses until '{' */
		while ( tok && tok[0] ) {
			char condKey[48];
			char *comma;

			if ( tok[0] == '{' && !tok[1] ) {
				pendingDelim = '{';
				break;
			}
			Q_strncpyz( condKey, tok, sizeof( condKey ) );
			comma = strchr( condKey, ',' );
			if ( comma ) {
				*comma = '\0';
				pendingDelim = ',';
			} else {
				pendingDelim = '\0';
			}

			if ( !Q_stricmp( condKey, "default" ) ) {
				/* Matches unconditionally */
			} else if ( !Q_stricmp( condKey, "weapons" ) ) {
				unsigned int m = 0;
				pendingDelim = G_RtcwReadPhraseListOnLine( p, macros, qfalse, &m );
				tempRule.weapMask = m ? m : 0x80000000u;
			} else if ( !Q_stricmp( condKey, "enemy_weapon" ) ) {
				unsigned int m = 0;
				pendingDelim = G_RtcwReadPhraseListOnLine( p, macros, qfalse, &m );
				tempRule.enemyWeapMask = m ? m : 0x80000000u;
			} else if ( !Q_stricmp( condKey, "movetype" ) ) {
				unsigned int m = 0;
				pendingDelim = G_RtcwReadPhraseListOnLine( p, macros, qtrue, &m );
				tempRule.moveMask = m ? m : 0x80000000u;
			} else if ( !Q_stricmp( condKey, "impact_point" ) ) {
				char *ipTok = COM_ParseExt( p, qfalse );
				char ipClean[40];
				char *c2;
				Q_strncpyz( ipClean, ipTok, sizeof( ipClean ) );
				c2 = strchr( ipClean, ',' );
				if ( c2 ) {
					*c2 = '\0';
					pendingDelim = ',';
				}
				tempRule.impactMask |= G_RtcwLookupImpactBit( ipClean );
				if ( !tempRule.impactMask ) {
					tempRule.reqFlags |= RTCW_ACOND_UNMATCHABLE;
				}
			} else if ( !Q_stricmp( condKey, "special_condition" ) ) {
				char *special = COM_ParseExt( p, qfalse );
				char *separator;
				Q_strncpyz( tempRule.specialCondition, special, sizeof( tempRule.specialCondition ) );
				separator = strchr( tempRule.specialCondition, ',' );
				if ( separator ) {
					*separator = '\0';
					pendingDelim = ',';
				}
				if ( !tempRule.specialCondition[0] ) tempRule.reqFlags |= RTCW_ACOND_UNMATCHABLE;
			} else if ( !Q_stricmp( condKey, "firing" ) ) {
				tempRule.reqFlags |= RTCW_ACOND_FIRING;
			} else if ( !Q_stricmp( condKey, "charging" ) ) {
				tempRule.reqFlags |= RTCW_ACOND_CHARGING;
			} else if ( !Q_stricmp( condKey, "secondlife" ) ) {
				tempRule.reqFlags |= RTCW_ACOND_SECONDLIFE;
			} else if ( !Q_stricmp( condKey, "underhand" ) ) {
				tempRule.reqFlags |= RTCW_ACOND_UNDERHAND;
			} else if ( !Q_stricmp( condKey, "stunned" ) ) {
				tempRule.reqFlags |= RTCW_ACOND_STUNNED;
			} else if ( !Q_stricmp( condKey, "health_level" ) ) {
				char *hlTok = COM_ParseExt( p, qfalse );
				int hl = atoi( hlTok );
				if ( strchr( hlTok, ',' ) ) {
					pendingDelim = ',';
				}
				if ( hl == 1 ) tempRule.reqFlags |= RTCW_ACOND_HEALTH_LVL1;
				else if ( hl == 2 ) tempRule.reqFlags |= RTCW_ACOND_HEALTH_LVL2;
				else if ( hl == 3 ) tempRule.reqFlags |= RTCW_ACOND_HEALTH_LVL3;
				else tempRule.reqFlags |= RTCW_ACOND_UNMATCHABLE;
			} else if ( !Q_stricmp( condKey, "mounted" ) ) {
				COM_ParseExt( p, qfalse );
				tempRule.reqFlags |= RTCW_ACOND_MOUNTED;
			} else if ( !Q_stricmp( condKey, "enemy_team" ) ) {
				/* Match enemy_team defaults in single-player/sandbox combat */
				char *etTok = COM_ParseExt( p, qfalse );
				if ( strchr( etTok, ',' ) ) {
					pendingDelim = ',';
				}
			} else {
				/* Unmodeled leaning / underwater -> mark unmatchable so default wins */
				tempRule.reqFlags |= RTCW_ACOND_UNMATCHABLE;
				while ( 1 ) {
					char *skipTok = COM_ParseExt( p, qfalse );
					if ( !skipTok[0] ) {
						break;
					}
					if ( skipTok[0] == '{' && !skipTok[1] ) {
						pendingDelim = '{';
						break;
					}
					if ( strchr( skipTok, ',' ) ) {
						pendingDelim = ',';
						break;
					}
				}
			}

			if ( pendingDelim == '{' ) {
				break;
			}
			if ( pendingDelim == ',' ) {
				tok = COM_ParseExt( p, qfalse );
				continue;
			}
			tok = COM_ParseExt( p, qfalse );
			if ( tok[0] == ',' && !tok[1] ) {
				tok = COM_ParseExt( p, qfalse );
				continue;
			}
			if ( tok[0] == '{' && !tok[1] ) {
				pendingDelim = '{';
				break;
			}
			if ( !tok[0] ) {
				break;
			}
		}

		if ( pendingDelim != '{' ) {
			tok = COM_ParseExt( p, qtrue );
			if ( tok[0] != '{' ) {
				continue;
			}
		}

		G_RtcwParseChoiceBody( p, animTable, script, &tempRule );
		if ( tempRule.numChoices > 0 && script->numRules < RTCW_MAX_SCRIPT_RULES ) {
			script->rules[script->numRules++] = tempRule;
			block->numRules++;
		}
	}
}

qboolean G_RtcwParseWolfAnimScript( const char *text, const rtcwWolfAnimTable_t *animTable,
	rtcwAnimScript_t *outScript )
{
	rtcwScriptMacroTable_t macros;
	char *p;
	int section = 0; /* 0=none, 1=DEFINES, 2=ANIMATIONS, 3=CANNED, 4=STATECHANGES, 5=EVENTS */

	if ( !outScript || !animTable || !animTable->valid ) {
		return qfalse;
	}
	Com_Memset( outScript, 0, sizeof( *outScript ) );
	Com_Memset( &macros, 0, sizeof( macros ) );

	if ( !text || !text[0] ) {
		return qfalse;
	}

	p = (char *)text;
	while ( 1 ) {
		char *tok = COM_ParseExt( &p, qtrue );
		if ( !tok[0] ) {
			break;
		}

		if ( !Q_stricmp( tok, "DEFINES" ) ) {
			section = 1;
			continue;
		}
		if ( !Q_stricmp( tok, "ANIMATIONS" ) ) {
			section = 2;
			continue;
		}
		if ( !Q_stricmp( tok, "CANNED_ANIMATIONS" ) ) {
			section = 3;
			continue;
		}
		if ( !Q_stricmp( tok, "STATECHANGES" ) ) {
			section = 4;
			continue;
		}
		if ( !Q_stricmp( tok, "EVENTS" ) ) {
			section = 5;
			continue;
		}

		if ( section == 1 ) {
			/* set <weapons|movetype> <macroName> = <val1> AND <val2> ... */
			if ( !Q_stricmp( tok, "set" ) ) {
				char kind[32];
				char mName[40];
				char *eq;
				qboolean isMove;
				unsigned int mask = 0;

				Q_strncpyz( kind, COM_ParseExt( &p, qfalse ), sizeof( kind ) );
				Q_strncpyz( mName, COM_ParseExt( &p, qfalse ), sizeof( mName ) );
				eq = COM_ParseExt( &p, qfalse );
				if ( strcmp( eq, "=" ) != 0 ) {
					SkipRestOfLine( &p );
					continue;
				}
				isMove = !Q_stricmp( kind, "movetype" );
				G_RtcwReadPhraseListOnLine( &p, &macros, isMove, &mask );
				if ( mName[0] && macros.numMacros < RTCW_MAX_SCRIPT_MACROS ) {
					rtcwScriptMacro_t *mc = &macros.macros[macros.numMacros++];
					Q_strncpyz( mc->name, mName, sizeof( mc->name ) );
					mc->isMoveMacro = isMove;
					mc->mask = mask;
				}
			} else {
				SkipRestOfLine( &p );
			}
			continue;
		}

		if ( section == 2 ) {
			if ( !Q_stricmp( tok, "state" ) ) {
				int stIdx = G_RtcwLookupStateName( COM_ParseExt( &p, qfalse ) );
				tok = COM_ParseExt( &p, qtrue );
				if ( tok[0] != '{' ) {
					continue;
				}
				if ( stIdx < 0 ) {
					G_RtcwSkipBracedSection( &p );
					continue;
				}
				while ( 1 ) {
					int mvIdx;
					tok = COM_ParseExt( &p, qtrue );
					if ( !tok[0] || ( tok[0] == '}' && !tok[1] ) ) {
						break;
					}
					mvIdx = G_RtcwLookupMoveTypeName( tok );
					tok = COM_ParseExt( &p, qtrue );
					if ( tok[0] != '{' ) {
						continue;
					}
					if ( mvIdx < 0 ) {
						G_RtcwSkipBracedSection( &p );
						continue;
					}
					G_RtcwParseConditionBlock( &p, &macros, animTable, outScript, &outScript->moveBlocks[stIdx][mvIdx] );
				}
			} else if ( tok[0] == '{' && !tok[1] ) {
				G_RtcwSkipBracedSection( &p );
			}
			continue;
		}

		if ( section == 3 ) {
			if ( tok[0] == '{' && !tok[1] ) {
				G_RtcwSkipBracedSection( &p );
			}
			continue;
		}

		if ( section == 4 ) {
			if ( !Q_stricmp( tok, "statechange" ) ) {
				int sFrom = G_RtcwLookupStateName( COM_ParseExt( &p, qfalse ) );
				int sTo = G_RtcwLookupStateName( COM_ParseExt( &p, qfalse ) );
				tok = COM_ParseExt( &p, qtrue );
				if ( tok[0] != '{' ) {
					continue;
				}
				if ( sFrom >= 0 && sTo >= 0 && outScript->numStateChanges < RTCW_MAX_STATECHANGES ) {
					rtcwAnimStateChange_t *sc = &outScript->stateChanges[outScript->numStateChanges++];
					sc->fromState = (byte)sFrom;
					sc->toState = (byte)sTo;
					G_RtcwParseConditionBlock( &p, &macros, animTable, outScript, &sc->block );
				} else {
					G_RtcwSkipBracedSection( &p );
				}
			} else if ( tok[0] == '{' && !tok[1] ) {
				G_RtcwSkipBracedSection( &p );
			}
			continue;
		}

		if ( section == 5 ) {
			int evIdx = G_RtcwLookupEventName( tok );
			tok = COM_ParseExt( &p, qtrue );
			if ( tok[0] != '{' ) {
				continue;
			}
			if ( evIdx < 0 ) {
				G_RtcwSkipBracedSection( &p );
				continue;
			}
			G_RtcwParseConditionBlock( &p, &macros, animTable, outScript, &outScript->eventBlocks[evIdx] );
		}
	}

	outScript->valid = ( outScript->numRules > 0 && outScript->numChoices > 0 ) ? qtrue : qfalse;
	return outScript->valid;
}

static const rtcwAnimScriptChoice_t *G_RtcwEvalBlock( const rtcwAnimScript_t *script,
	const rtcwAnimScriptBlock_t *block, const rtcwAnimQuery_t *q, qboolean deterministicFirst )
{
	unsigned int weapBit;
	unsigned int enemyWeapBit;
	unsigned int moveBit;
	int impactBit;
	int i;

	if ( !script || !script->valid || !block || block->numRules == 0 || !q ) {
		return NULL;
	}

	weapBit = G_RtcwWeaponToScriptMask( q->weapon );
	enemyWeapBit = G_RtcwModToEnemyScriptMask( q->enemyWeaponMod );
	moveBit = ( q->moveType >= 0 && q->moveType < RTCW_AMOVE_COUNT ) ? ( 1u << q->moveType ) : 0u;
	impactBit = ( q->impactPoint > RTCW_IMPACT_NONE && q->impactPoint < RTCW_IMPACT_COUNT )
		? ( 1 << q->impactPoint ) : 0;

	for ( i = 0; i < (int)block->numRules; i++ ) {
		const rtcwAnimScriptRule_t *r = &script->rules[block->firstRule + i];
		int pick;

		if ( r->numChoices == 0 ) {
			continue;
		}
		if ( r->reqFlags & RTCW_ACOND_UNMATCHABLE ) {
			continue;
		}
		if ( r->specialCondition[0] && ( !q->specialCondition
			|| Q_stricmp( r->specialCondition, q->specialCondition ) ) ) {
			continue;
		}
		if ( ( r->reqFlags & q->condFlags ) != r->reqFlags ) {
			continue;
		}
		if ( r->weapMask && !( r->weapMask & weapBit ) ) {
			continue;
		}
		if ( r->enemyWeapMask && !( r->enemyWeapMask & enemyWeapBit ) ) {
			continue;
		}
		if ( r->moveMask && !( r->moveMask & moveBit ) ) {
			continue;
		}
		if ( r->impactMask && !( r->impactMask & impactBit ) ) {
			continue;
		}

		pick = ( deterministicFirst || r->numChoices == 1 ) ? 0 : ( rand() % r->numChoices );
		return &script->choices[r->firstChoice + pick];
	}

	return NULL;
}

qboolean G_RtcwSelectMoveAnim( const rtcwAnimScript_t *script, const rtcwWolfAnimTable_t *animTable,
	const rtcwAnimQuery_t *query, int *outLegsIdx, int *outTorsoIdx )
{
	static const rtcwAnimState_t stateFallbacks[RTCW_ASTATE_COUNT][3] = {
		{ RTCW_ASTATE_RELAXED, RTCW_ASTATE_ALERT, RTCW_ASTATE_COMBAT },
		{ RTCW_ASTATE_QUERY,   RTCW_ASTATE_ALERT, RTCW_ASTATE_RELAXED },
		{ RTCW_ASTATE_ALERT,   RTCW_ASTATE_RELAXED, RTCW_ASTATE_COMBAT },
		{ RTCW_ASTATE_COMBAT,  RTCW_ASTATE_ALERT, RTCW_ASTATE_RELAXED }
	};
	int sTry;
	rtcwAnimMoveType_t mv;

	(void)animTable;
	if ( outLegsIdx ) *outLegsIdx = -1;
	if ( outTorsoIdx ) *outTorsoIdx = -1;

	if ( !script || !script->valid || !query ) {
		return qfalse;
	}

	if ( animTable && animTable->valid && query->state == RTCW_ASTATE_COMBAT
		&& query->moveType == RTCW_AMOVE_IDLE
		&& ( query->weapon == WP_PANZERFAUST || query->weapon == WP_ROCKET_LAUNCHER ) ) {
		int bazIdx = BG_RtcwFindWolfAnimIndex( animTable, "stand_bazooka" );
		if ( bazIdx >= 0 ) {
			if ( outLegsIdx ) *outLegsIdx = bazIdx;
			if ( outTorsoIdx ) *outTorsoIdx = bazIdx;
			return qtrue;
		}
	}

	mv = query->moveType;
	for ( sTry = 0; sTry < 3; sTry++ ) {
		rtcwAnimState_t st = stateFallbacks[query->state][sTry];
		const rtcwAnimScriptChoice_t *ch = G_RtcwEvalBlock( script, &script->moveBlocks[st][mv], query, qtrue );

		/* In RTCW infantryss/wolfanim.script, STATE COMBAT stores combat run inside `walk` */
		if ( !ch && st == RTCW_ASTATE_COMBAT && mv == RTCW_AMOVE_RUN ) {
			ch = G_RtcwEvalBlock( script, &script->moveBlocks[st][RTCW_AMOVE_WALK], query, qtrue );
		}
		if ( !ch && mv == RTCW_AMOVE_RUNBK ) {
			ch = G_RtcwEvalBlock( script, &script->moveBlocks[st][RTCW_AMOVE_WALKBK], query, qtrue );
		}
		if ( !ch && ( mv == RTCW_AMOVE_STRAFELEFT || mv == RTCW_AMOVE_STRAFERIGHT ) ) {
			ch = G_RtcwEvalBlock( script, &script->moveBlocks[st][RTCW_AMOVE_RUN], query, qtrue );
		}

		if ( ch && ( ch->legsAnimIdx >= 0 || ch->torsoAnimIdx >= 0 ) ) {
			if ( outLegsIdx ) *outLegsIdx = ch->legsAnimIdx;
			if ( outTorsoIdx ) *outTorsoIdx = ch->torsoAnimIdx;
			return qtrue;
		}
	}

	return qfalse;
}

static void G_RtcwFillChoiceResult( const rtcwAnimScript_t *script, const rtcwWolfAnimTable_t *animTable,
	const rtcwAnimScriptChoice_t *ch, int *outLegsIdx, int *outTorsoIdx,
	int *outDurationMs, char *outSoundAlias, int soundAliasSize )
{
	int dur = ch->durationMs;

	if ( outLegsIdx ) *outLegsIdx = ch->legsAnimIdx;
	if ( outTorsoIdx ) *outTorsoIdx = ch->torsoAnimIdx;

	if ( dur <= 0 && animTable && animTable->valid ) {
		int refIdx = ( ch->torsoAnimIdx >= 0 ) ? ch->torsoAnimIdx : ch->legsAnimIdx;
		if ( refIdx >= 0 && refIdx < animTable->numAnims ) {
			dur = BG_RtcwWolfAnimDurationMs( &animTable->anims[refIdx] );
		}
	}
	if ( outDurationMs ) *outDurationMs = dur;

	if ( outSoundAlias && soundAliasSize > 0 ) {
		if ( ch->soundSlot >= 0 && ch->soundSlot < script->numSounds ) {
			Q_strncpyz( outSoundAlias, script->soundAliases[ch->soundSlot], soundAliasSize );
		} else {
			outSoundAlias[0] = '\0';
		}
	}
}

qboolean G_RtcwSelectEventAnim( const rtcwAnimScript_t *script, const rtcwWolfAnimTable_t *animTable,
	rtcwAnimEventType_t eventType, const rtcwAnimQuery_t *query,
	int *outLegsIdx, int *outTorsoIdx, int *outDurationMs,
	char *outSoundAlias, int soundAliasSize )
{
	const rtcwAnimScriptChoice_t *ch;

	if ( outLegsIdx ) *outLegsIdx = -1;
	if ( outTorsoIdx ) *outTorsoIdx = -1;
	if ( outDurationMs ) *outDurationMs = 0;
	if ( outSoundAlias && soundAliasSize > 0 ) outSoundAlias[0] = '\0';

	if ( !script || !script->valid || eventType < 0 || eventType >= RTCW_AEVENT_COUNT ) {
		return qfalse;
	}

	if ( animTable && animTable->valid && eventType == RTCW_AEVENT_FIREWEAPON
		&& ( query->weapon == WP_PANZERFAUST || query->weapon == WP_ROCKET_LAUNCHER ) ) {
		int bazFire = BG_RtcwFindWolfAnimIndex( animTable, "firing_bazooka" );
		if ( bazFire >= 0 ) {
			if ( outTorsoIdx ) *outTorsoIdx = bazFire;
			if ( outDurationMs ) *outDurationMs = BG_RtcwWolfAnimDurationMs( &animTable->anims[bazFire] );
			return qtrue;
		}
	}

	ch = G_RtcwEvalBlock( script, &script->eventBlocks[eventType], query, qfalse );
	if ( !ch ) {
		return qfalse;
	}

	G_RtcwFillChoiceResult( script, animTable, ch, outLegsIdx, outTorsoIdx,
		outDurationMs, outSoundAlias, soundAliasSize );
	return qtrue;
}

qboolean G_RtcwSelectStateChangeAnim( const rtcwAnimScript_t *script,
	rtcwAnimState_t fromState, rtcwAnimState_t toState, const rtcwAnimQuery_t *query,
	int *outLegsIdx, int *outTorsoIdx, int *outDurationMs,
	char *outSoundAlias, int soundAliasSize )
{
	int i;

	if ( outLegsIdx ) *outLegsIdx = -1;
	if ( outTorsoIdx ) *outTorsoIdx = -1;
	if ( outDurationMs ) *outDurationMs = 0;
	if ( outSoundAlias && soundAliasSize > 0 ) outSoundAlias[0] = '\0';

	if ( !script || !script->valid ) {
		return qfalse;
	}

	for ( i = 0; i < script->numStateChanges; i++ ) {
		if ( script->stateChanges[i].fromState == (byte)fromState
			&& script->stateChanges[i].toState == (byte)toState ) {
			const rtcwAnimScriptChoice_t *ch = G_RtcwEvalBlock( script, &script->stateChanges[i].block, query, qfalse );
			if ( ch ) {
				G_RtcwFillChoiceResult( script, NULL, ch, outLegsIdx, outTorsoIdx,
					outDurationMs, outSoundAlias, soundAliasSize );
				return qtrue;
			}
		}
	}

	return qfalse;
}
