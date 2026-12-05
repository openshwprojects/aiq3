/*
===========================================================================
Copyright (C) 1999-2010 id Software LLC, a ZeniMax Media company.

Server-side smart /spawn command, DRY RTCW monster step-slide physics,
wolfanim.cfg + wolfanim.script state/event animation controller, hit-location
pain/death/corpse handling, and live combat AI (Loper, Zombie, WarZombie, Soldier).
===========================================================================
*/
#include "g_local.h"
#include "bg_rtcw_ai.h"
#include "g_rtcw_animscript.h"
#include "g_rtcw_nav.h"
#include "bg_mg42.h"
#include "../botlib/be_aas.h"
#include "../botlib/aasfile.h"

#define RTCW_AI_STEPSIZE		18.0f
#define RTCW_AI_MIN_WALK_NORMAL	0.7f
#define RTCW_AI_MAX_CLIP_PLANES	4

typedef enum {
	AI_BRAIN_RELAXED = 0,
	AI_BRAIN_COMBAT,
	AI_BRAIN_DEAD
} rtcwAiBrainState_t;

typedef enum {
	AI_ACT_NONE = 0,
	AI_ACT_MELEE_STRIKE,
	AI_ACT_RELOAD,
	AI_ACT_COMBAT_ROLL,
	AI_ACT_ZOMBIE_SPIRIT,
	AI_ACT_LOPER_MELEE,
	AI_ACT_LOPER_LEAP_PREP,
	AI_ACT_LOPER_LEAP_AIR,
	AI_ACT_LOPER_LEAP_LAND,
	AI_ACT_LOPER_GROUND_SLAM,
	AI_ACT_BOSS_EARTHQUAKE,
	AI_ACT_BOSS_SPIRITS
} rtcwAiAction_t;

typedef struct {
	qboolean			loaded;
	rtcwWolfAnimTable_t	animTable;
	rtcwAnimScript_t	*animScript;
	int					animLegsIdle;
	int					animLegsWalk;
	int					animLegsRun;
	int					animLegsBack;
	int					animLegsJump;
	int					animLegsLand;
	int					animLegsExtra[5];
	int					animTorsoStand;
	int					animTorsoMove;
	int					animTorsoAttack[5];
	int					animMeleeAttacks[9];
	int					numMeleeAttacks;
	int					animBossAttacks[9];
	int					animZombieSpirit;
	int					animSoldierKick;
	int					animCombatRoll;
	int					animDeaths[4];
	int					numDeaths;
	int					animPains[4];
	int					numPains;
	int					sfxSight[4];
	int					numSfxSight;
	int					sfxAttack[4];
	int					numSfxAttack;
	int					sfxPain[4];
	int					numSfxPain;
	int					sfxDeath[4];
	int					numSfxDeath;
	int					sfxZap[3];
	int					sfxElectrocute;
	int					sfxSpiritStart;
	int					sfxSpiritLoop;
	int					sfxSwordSwing;
	int					sfxSwordImpact;
	int					modelSpiritSkull;
} svRtcwCharCache_t;

typedef struct {
	qboolean			active;
	rtcwAiChar_t		charId;
	qboolean			friendly;
	qboolean			passive;
	rtcwAiBrainState_t	brainState;
	rtcwAnimState_t		aiState;		/* logical RTCW cs->aiState: driven by statetype / combat wake-up, feeds "statechange <old> <new>" */
	rtcwAnimState_t		animState;		/* animation state last applied by locomotion (rewritten every frame) */
	rtcwAnimMoveType_t	animMoveType;
	rtcwAiAction_t		action;
	int					actionStartTime;
	int					actionEndTime;
	int					actionHitDelayMs;
	int					actionDamage;
	int					actionMod;
	qboolean			actionHitDone;
	int					lastGroundPulseTime;
	vec3_t				velocity;
	vec3_t				leapDir;
	float				idealYaw;
	float				frameStartYaw;
	float				aimPitch;
	int					enemyNum;
	vec3_t				lastEnemyPos;
	int					lastEnemySeenTime;
	int					enemyNotVisibleTime;	/* last time the enemy was out of sight (RTCW accuracy warm-up) */
	int					legsAnimIdx;
	int					legsToggle;
	int					legsLockEndTime;
	int					torsoAnimIdx;
	int					torsoToggle;
	int					torsoLockEndTime;
	int					nextMeleeTime;
	int					nextSpecialTime;
	int					nextLeapTime;
	int					nextGroundSlamTime;
	int					nextPainTime;
	int					lastPainTime;
	int					knockbackEndTime;
	int					nextVoiceTime;
	int					nextTacticTime;
	int					tacticMode;
	int					electricZapEndTime;
	int					groundZapEndTime;
	int					blockedTime;
	aas_actorroute_t		route;
	rtcwNavState_t		nav;
	int					navFlags;
	int					routeUsedTime;
	qboolean			routeExplicit;
	qboolean			routeValid;
	qboolean			routeLocal;
	qboolean			routeMarker;
	int					routeNextTime;
	int					routeCrouchTime;
	int					routeDebugTime;
	int					routeDebugKey;
	vec3_t				routeGoal;
	vec3_t				routeOrigin;
	vec3_t				routeMins;
	vec3_t				routeMaxs;
	int					crowdNextTime;
	int					crowdAvoidUntil;
	int					crowdYieldUntil;
	vec3_t				crowdAvoidGoal;
	vec3_t				crowdYieldGoal;
	int					scriptGoalProgressTime;
	int					scriptGoalWarningTime;
	vec3_t				scriptGoalProgressOrigin;
	float				strafeSign;
	int					lastHitMod;
	rtcwImpactPoint_t	lastImpactPoint;
	int					maxHealth;
	qboolean			flameVulnerable;
	int					clipAmmo;
	int					burstShotsLeft;
	int					nextShotTime;
	int					nextBurstTime;
	int					leaderEntNum;
	int					scriptFollowEnt;
	qboolean			scriptFollowNoAttack;
	int					followMoveMode;
	qboolean			mapScripted;
	float				fovDeg;
	float				innerDetectRadius;
	float				aimAccuracy;
	float				hearingScale;
	float				tactical;
	qboolean			noHeadLook;
	int					nosightEndTime;
	int					noattackEndTime;
	int					scriptGoalEnt;
	int					scriptGoalStepKey;
	qboolean			scriptGoalWalk;
	qboolean			scriptGoalNoStop;
	qboolean			scriptGoalCast;
	qboolean			scriptGoalCrouch;
	qboolean			scriptGoalVertical;
	qboolean			scriptGoalNoAttack;
	qboolean			explicitRouting;
	int					scriptMoveMode;
	int					scriptFireTargetEnt;
	qboolean			noAvoid;
	char				scriptSpecialCondition[48];
	qboolean			scriptForceFire;
	qboolean			scriptFireHasShot;
	int					scriptFireStepKey;
	int					scriptFireStartTime;
	int					scriptFireDuration;
	int					lastWeaponShotTime;
	unsigned int		scriptAmmoKnown[MAX_WEAPONS / 32];
	int					scriptAmmo[MAX_WEAPONS];
	int					inspectBodyEntPlusOne;
	int					inspectNextScanTime;
	int					inspectEventScriptId;
	qboolean			inspectOwnsScript;
	g_script_status_t	inspectScriptBackup;
	int					scriptLookEnt;
	int					scriptWaitEndTime;
	qboolean			scriptWaitForever;
	qboolean			scriptWaitNoMove;
	int					scriptWaitStepKey;
	int					scriptAnimEndTime;
	qboolean			scriptAnimForever;
	int					scriptAnimStepKey;
	int					scriptAnimBodyPart;
	int					scriptAnimIndex;
	qboolean			scriptDenyEvent;
	int					mountedGunEnt;			/* misc_mg42 this AI is manning (-1 = none) */
	int					mg42TriggerReleaseTime;	/* iortcw AIFunc_BattleMG42 trigger hold / release pacing */
	int					mg42OutOfArcSince;		/* enemy known but outside the gun's arc since */
	int					mg42NextUnmountEventTime;
} svRtcwAiState_t;

static svRtcwCharCache_t	s_svCharCache[RTCW_AICHAR_COUNT];
static svRtcwAiState_t		s_svAiStates[MAX_GENTITIES];
static char					s_svAiSkinSpecs[MAX_LOCATIONS][MAX_QPATH];
/* Per-observer memory, like RTCW's AIVIS_INSPECTED. Reused entity slots are
 * cleared explicitly so a later corpse in the same slot can be investigated. */
static unsigned int		s_svInspectedBodies[MAX_GENTITIES][MAX_GENTITIES / 32];

/* iortcw aiDefaults uses tactical >= 0.5 for ambient head movement.
 * Named cinematic humans inherit the ordinary soldier/civilian behavior. */
static float G_RtcwAiDefaultTactical( int charId ) {
	switch ( charId ) {
	case RTCW_AICHAR_ELITEGUARD:
	case RTCW_AICHAR_BLACKGUARD: return 1.0f;
	case RTCW_AICHAR_VENOM: return 0.2f;
	case RTCW_AICHAR_LOPER:
	case RTCW_AICHAR_STIMSOLDIER_DUAL:
	case RTCW_AICHAR_STIMSOLDIER_ROCKET:
	case RTCW_AICHAR_STIMSOLDIER_TESLA:
	case RTCW_AICHAR_PROTOSOLDIER: return 0.1f;
	case RTCW_AICHAR_ZOMBIE:
	case RTCW_AICHAR_WARZOMBIE:
	case RTCW_AICHAR_DARKKNIGHT:
	case RTCW_AICHAR_FEMZOMBIE:
	case RTCW_AICHAR_SUPERSOLDIER:
	case RTCW_AICHAR_HELGA:
	case RTCW_AICHAR_HEINRICH: return 0.0f;
	default: return 0.8f;
	}
}

/* Head glances are client presentation, never a change to body facing, aim,
 * sight tests or navigation. Recompute the transmitted permission each think. */
static void G_RtcwAiUpdateHeadLook( gentity_t *ent, const svRtcwAiState_t *st ) {
	if ( ent->s.eType != ET_AI_CHARACTER ) return;
	ent->s.eFlags &= ~EF_RTCW_HEADLOOK;
	if ( st->active && ent->health > 0 && !( ent->s.eFlags & ( EF_DEAD | EF_FIRING ) )
		&& st->brainState != AI_BRAIN_DEAD && st->enemyNum < 0 && st->tactical >= 0.5f
		&& !st->noHeadLook && !st->scriptForceFire && st->mountedGunEnt < 0 ) {
		ent->s.eFlags |= EF_RTCW_HEADLOOK;
	}
}

/* Script ownership changes cancel an old climb/platform approach. A launched
 * jump must retain its validated landing, while ordinary gravity still applies. */
static void G_RtcwAiCancelNavigation( svRtcwAiState_t *st ) {
	if ( st->nav.phase != 2 || ( st->nav.travelType != TRAVEL_JUMP &&
		st->nav.travelType != TRAVEL_BARRIERJUMP && st->nav.travelType != TRAVEL_WALKOFFLEDGE &&
		st->nav.travelType != TRAVEL_WATERJUMP ) ) G_RtcwNavReset( &st->nav );
	st->routeUsedTime = -1;
	st->routeNextTime = 0;
	st->routeValid = qfalse;
	st->navFlags = 0;
}

void G_InitRtcwAiSystem( void ) {
	Com_Memset( s_svCharCache, 0, sizeof( s_svCharCache ) );
	Com_Memset( s_svAiStates, 0, sizeof( s_svAiStates ) );
	Com_Memset( s_svAiSkinSpecs, 0, sizeof( s_svAiSkinSpecs ) );
	Com_Memset( s_svInspectedBodies, 0, sizeof( s_svInspectedBodies ) );
}

void G_RtcwClearAiState( gentity_t *ent ) {
	if ( ent && ent->s.number >= 0 && ent->s.number < MAX_GENTITIES ) {
		int i;
		for ( i = 0; i < MAX_GENTITIES; i++ ) {
			s_svInspectedBodies[i][ent->s.number / 32] &= ~( 1u << ( ent->s.number & 31 ) );
		}
		Com_Memset( s_svInspectedBodies[ent->s.number], 0, sizeof( s_svInspectedBodies[0] ) );
		s_svAiStates[ent->s.number].active = qfalse;
	}
}

static int G_RtcwRegisterSkinOverride( const char *modelDir, const char *bodySkin, const char *headSkin ) {
	char spec[MAX_QPATH];
	int i;

	if ( !modelDir || !modelDir[0] ) {
		return 0;
	}
	Com_sprintf( spec, sizeof( spec ), "%s|%s|%s",
		modelDir,
		( bodySkin && bodySkin[0] ) ? bodySkin : "default",
		( headSkin && headSkin[0] ) ? headSkin : "default" );

	for ( i = 1; i < MAX_LOCATIONS; i++ ) {
		if ( !s_svAiSkinSpecs[i][0] ) {
			Q_strncpyz( s_svAiSkinSpecs[i], spec, sizeof( s_svAiSkinSpecs[i] ) );
			trap_SetConfigstring( CS_AI_SKINS + i, spec );
			return i;
		}
		if ( !Q_stricmp( s_svAiSkinSpecs[i], spec ) ) {
			return i;
		}
	}
	return 0;
}

qboolean G_IsRtcwFriendlyAi( const gentity_t *ent ) {
	if ( !ent || ent->s.eType != ET_AI_CHARACTER ) {
		return qfalse;
	}
	return ( ent->s.generic1 & RTCW_AIFLAG_FRIENDLY ) ? qtrue : qfalse;
}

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

static int G_RtcwFindNonEmptyAnim( const rtcwWolfAnimTable_t *table, const char *name ) {
	int idx = BG_RtcwFindWolfAnimIndex( table, name );
	if ( idx >= 0 && table->anims[idx].numFrames > 0 ) {
		return idx;
	}
	return -1;
}

static void G_RtcwAddCachedSfx( int *arr, int *count, int maxCount, const char *path ) {
	int sfx;

	if ( *count >= maxCount ) {
		return;
	}
	sfx = G_SoundIndexIfExists( path );
	if ( sfx > 0 ) {
		arr[( *count )++] = sfx;
	}
}

static void G_RtcwInitDefaultMoveSpeeds( rtcwAiChar_t charId, rtcwWolfAnimTable_t *table ) {
	int i;

	if ( !table || !table->valid ) {
		return;
	}

	for ( i = 0; i < table->numAnims; i++ ) {
		rtcwAnimSpan_t *a = &table->anims[i];
		const char *n = a->name;

		if ( a->moveSpeed >= 0 || a->numFrames <= 0 ) {
			continue;
		}

		if ( !Q_stricmp( n, "relaxed_walk_no" ) ) {
			a->moveSpeed = 39;
		} else if ( !Q_strncmp( n, "relaxed_walk", 12 ) ) {
			if ( charId == RTCW_AICHAR_VENOM ) {
				a->moveSpeed = 30;
			} else if ( charId == RTCW_AICHAR_ELITEGUARD ) {
				a->moveSpeed = 50;
			} else {
				a->moveSpeed = 47;
			}
		} else if ( !Q_stricmp( n, "alert_walk_no" ) ) {
			a->moveSpeed = 63;
		} else if ( !Q_strncmp( n, "alert_walk", 10 ) ) {
			if ( charId == RTCW_AICHAR_VENOM ) {
				a->moveSpeed = 33;
			} else if ( charId == RTCW_AICHAR_ELITEGUARD ) {
				a->moveSpeed = ( strstr( n, "1h" ) != NULL ) ? 70 : 55;
			} else if ( charId == RTCW_AICHAR_PROTOSOLDIER || charId == RTCW_AICHAR_SUPERSOLDIER ) {
				a->moveSpeed = 48;
			} else {
				a->moveSpeed = 46;
			}
		} else if ( !Q_stricmp( n, "combat_walk_1" ) ) {
			a->moveSpeed = 65;
		} else if ( !Q_stricmp( n, "combat_walk_run_1" ) ) {
			a->moveSpeed = 85;
		} else if ( !Q_stricmp( n, "combat_walk_2" ) ) {
			a->moveSpeed = 38;
		} else if ( !Q_stricmp( n, "combat_walk_3" ) ) {
			a->moveSpeed = 26;
		} else if ( strstr( n, "_crbk" ) != NULL || strstr( n, "walkbk" ) != NULL || !Q_stricmp( n, "legs_back" ) ) {
			a->moveSpeed = 65;
		} else if ( strstr( n, "_crch" ) != NULL || strstr( n, "crouch" ) != NULL ) {
			a->moveSpeed = 114;
		} else if ( strstr( n, "strafe" ) != NULL ) {
			a->moveSpeed = 118;
		} else if ( strstr( n, "walk" ) != NULL ) {
			a->moveSpeed = 46;
		} else if ( strstr( n, "run" ) != NULL || strstr( n, "sprint" ) != NULL ) {
			a->moveSpeed = ( charId == RTCW_AICHAR_ELITEGUARD ) ? 175 : 131;
		}
	}
}

static const svRtcwCharCache_t *G_RtcwEnsureCharCache( rtcwAiChar_t charId ) {
	const rtcwAiCharDef_t *def;
	svRtcwCharCache_t *cc;
	static char s_textBuf[24576];
	char path[MAX_QPATH];
	int i;

	def = BG_RtcwGetAiCharDef( (int)charId );
	if ( !def ) {
		return NULL;
	}

	cc = &s_svCharCache[charId];
	if ( cc->loaded ) {
		return cc;
	}
	cc->loaded = qtrue;
	cc->animLegsIdle = -1;
	cc->animLegsWalk = -1;
	cc->animLegsRun = -1;
	cc->animLegsBack = -1;
	cc->animLegsJump = -1;
	cc->animLegsLand = -1;
	cc->animTorsoStand = -1;
	cc->animTorsoMove = -1;
	cc->animZombieSpirit = -1;
	cc->animSoldierKick = -1;
	cc->animCombatRoll = -1;
	for ( i = 0; i < 9; i++ ) {
		cc->animBossAttacks[i] = -1;
	}
	for ( i = 0; i < 5; i++ ) {
		cc->animLegsExtra[i] = -1;
		cc->animTorsoAttack[i] = -1;
	}

	if ( def->isSkeletal ) {
		Com_sprintf( path, sizeof( path ), "models/players/%s/wolfanim.cfg", def->modelDir );
		if ( G_RtcwReadTextFile( path, s_textBuf, sizeof( s_textBuf ) )
			&& BG_RtcwParseWolfAnimText( s_textBuf, &cc->animTable ) ) {
			G_RtcwInitDefaultMoveSpeeds( charId, &cc->animTable );
			{
			static const char *const legExtras[5] = {
				"legs_extra", "legs_extra2", "legs_extra3", "legs_extra4", "legs_extra5"
			};
			static const char *const torsoAttacks[5] = {
				"torso_attack", "torso_attack2", "torso_attack3", "torso_attack4", "torso_attack5"
			};
			static const char *const meleeNames[7] = {
				"attack1", "attack2", "attack3", "attack4", "attack5", "attack6", "attack7"
			};
			static const char *const fallbackDeaths[4] = {
				"both_death1", "both_death2", "both_death3", "death_1"
			};
			static const char *const fallbackPains[4] = {
				"both_pain1", "pain1", "pain_chest", "pain_shoulderL"
			};

			cc->animLegsIdle = G_RtcwFindNonEmptyAnim( &cc->animTable, "legs_idle" );
			if ( cc->animLegsIdle < 0 ) {
				cc->animLegsIdle = G_RtcwFindNonEmptyAnim( &cc->animTable, "alert_idle" );
			}
			if ( cc->animLegsIdle < 0 ) {
				cc->animLegsIdle = G_RtcwFindNonEmptyAnim( &cc->animTable, "idle_1" );
			}
			if ( cc->animLegsIdle < 0 ) {
				cc->animLegsIdle = G_RtcwFindNonEmptyAnim( &cc->animTable, "idle" );
			}
			cc->animLegsWalk = G_RtcwFindNonEmptyAnim( &cc->animTable, "legs_walk" );
			if ( cc->animLegsWalk < 0 ) {
				cc->animLegsWalk = G_RtcwFindNonEmptyAnim( &cc->animTable, "walk_1" );
			}
			if ( cc->animLegsWalk < 0 ) {
				cc->animLegsWalk = G_RtcwFindNonEmptyAnim( &cc->animTable, "walk" );
			}
			cc->animLegsRun = G_RtcwFindNonEmptyAnim( &cc->animTable, "legs_run" );
			if ( cc->animLegsRun < 0 ) {
				cc->animLegsRun = G_RtcwFindNonEmptyAnim( &cc->animTable, "run" );
			}
			if ( cc->animLegsRun < 0 ) {
				cc->animLegsRun = G_RtcwFindNonEmptyAnim( &cc->animTable, "run_1" );
			}
			cc->animLegsBack = G_RtcwFindNonEmptyAnim( &cc->animTable, "legs_back" );
			cc->animLegsJump = G_RtcwFindNonEmptyAnim( &cc->animTable, "legs_jump" );
			cc->animLegsLand = G_RtcwFindNonEmptyAnim( &cc->animTable, "legs_land" );
			cc->animTorsoStand = G_RtcwFindNonEmptyAnim( &cc->animTable, "torso_stand" );
			if ( cc->animTorsoStand < 0 ) {
				cc->animTorsoStand = cc->animLegsIdle;
			}
			cc->animTorsoMove = G_RtcwFindNonEmptyAnim( &cc->animTable, "torso_move" );
			if ( cc->animTorsoMove < 0 ) {
				cc->animTorsoMove = cc->animTorsoStand;
			}

			cc->animZombieSpirit = G_RtcwFindNonEmptyAnim( &cc->animTable, "both_attack1" );
			cc->animSoldierKick = G_RtcwFindNonEmptyAnim( &cc->animTable, "kick" );
			cc->animCombatRoll = G_RtcwFindNonEmptyAnim( &cc->animTable, "roll" );

			for ( i = 0; i < 9; i++ ) {
				cc->animBossAttacks[i] = G_RtcwFindNonEmptyAnim( &cc->animTable, va( "attack%d", i + 1 ) );
			}

			for ( i = 0; i < 5; i++ ) {
				cc->animLegsExtra[i] = G_RtcwFindNonEmptyAnim( &cc->animTable, legExtras[i] );
				cc->animTorsoAttack[i] = G_RtcwFindNonEmptyAnim( &cc->animTable, torsoAttacks[i] );
			}
			for ( i = 0; i < 7; i++ ) {
				int mIdx = G_RtcwFindNonEmptyAnim( &cc->animTable, meleeNames[i] );
				if ( mIdx >= 0 ) {
					cc->animMeleeAttacks[cc->numMeleeAttacks++] = mIdx;
				}
			}
			for ( i = 0; i < 4; i++ ) {
				int dIdx = G_RtcwFindNonEmptyAnim( &cc->animTable, fallbackDeaths[i] );
				if ( dIdx >= 0 ) {
					cc->animDeaths[cc->numDeaths++] = dIdx;
				}
				{
					int pIdx = G_RtcwFindNonEmptyAnim( &cc->animTable, fallbackPains[i] );
					if ( pIdx >= 0 ) {
						cc->animPains[cc->numPains++] = pIdx;
					}
				}
			}

			Com_sprintf( path, sizeof( path ), "models/players/%s/wolfanim.script", def->modelDir );
			if ( G_RtcwReadTextFile( path, s_textBuf, sizeof( s_textBuf ) ) ) {
				rtcwAnimScript_t *parsed = (rtcwAnimScript_t *)G_Alloc( sizeof( rtcwAnimScript_t ) );
				if ( parsed && G_RtcwParseWolfAnimScript( s_textBuf, &cc->animTable, parsed ) ) {
					cc->animScript = parsed;
				}
			}
			}
		}
	} else {
		/* Quake 3 3-part .md3 character (lower.md3 + upper.md3 + head.md3 + animation.cfg) */
		Com_sprintf( path, sizeof( path ), "models/players/%s/animation.cfg", def->modelDir );
		if ( G_RtcwReadTextFile( path, s_textBuf, sizeof( s_textBuf ) )
			&& BG_RtcwParseQ3AnimText( s_textBuf, &cc->animTable ) ) {
			static const char *const q3Deaths[3] = {
				"both_death1", "both_death2", "both_death3"
			};
			cc->animLegsIdle = G_RtcwFindNonEmptyAnim( &cc->animTable, "legs_idle" );
			cc->animLegsWalk = G_RtcwFindNonEmptyAnim( &cc->animTable, "legs_walk" );
			cc->animLegsRun = G_RtcwFindNonEmptyAnim( &cc->animTable, "legs_run" );
			cc->animLegsBack = G_RtcwFindNonEmptyAnim( &cc->animTable, "legs_back" );
			cc->animLegsJump = G_RtcwFindNonEmptyAnim( &cc->animTable, "legs_jump" );
			cc->animLegsLand = G_RtcwFindNonEmptyAnim( &cc->animTable, "legs_land" );
			cc->animTorsoStand = G_RtcwFindNonEmptyAnim( &cc->animTable, "torso_stand" );
			cc->animTorsoMove = cc->animTorsoStand;
			cc->animTorsoAttack[0] = G_RtcwFindNonEmptyAnim( &cc->animTable, "torso_attack" );
			cc->animTorsoAttack[1] = G_RtcwFindNonEmptyAnim( &cc->animTable, "torso_attack2" );
			for ( i = 0; i < 3; i++ ) {
				int dIdx = G_RtcwFindNonEmptyAnim( &cc->animTable, q3Deaths[i] );
				if ( dIdx >= 0 ) {
					cc->animDeaths[cc->numDeaths++] = dIdx;
				}
			}
		}
	}

	if ( !def->isSkeletal ) {
		G_RtcwAddCachedSfx( cc->sfxSight, &cc->numSfxSight, 4, va( "sound/player/%s/taunt.wav", def->modelDir ) );
		G_RtcwAddCachedSfx( cc->sfxAttack, &cc->numSfxAttack, 4, va( "sound/player/%s/taunt.wav", def->modelDir ) );
		G_RtcwAddCachedSfx( cc->sfxPain, &cc->numSfxPain, 4, va( "sound/player/%s/pain25_1.wav", def->modelDir ) );
		G_RtcwAddCachedSfx( cc->sfxPain, &cc->numSfxPain, 4, va( "sound/player/%s/pain50_1.wav", def->modelDir ) );
		G_RtcwAddCachedSfx( cc->sfxPain, &cc->numSfxPain, 4, va( "sound/player/%s/pain75_1.wav", def->modelDir ) );
		G_RtcwAddCachedSfx( cc->sfxPain, &cc->numSfxPain, 4, va( "sound/player/%s/pain100_1.wav", def->modelDir ) );
		for ( i = 1; i <= 3; i++ ) {
			G_RtcwAddCachedSfx( cc->sfxDeath, &cc->numSfxDeath, 4, va( "sound/player/%s/death%d.wav", def->modelDir, i ) );
		}
	} else if ( charId == RTCW_AICHAR_LOPER ) {
		G_RtcwAddCachedSfx( cc->sfxSight, &cc->numSfxSight, 4, "sound/player/loper/growl1.wav" );
		G_RtcwAddCachedSfx( cc->sfxAttack, &cc->numSfxAttack, 4, "sound/player/loper/attack/attack1.wav" );
		G_RtcwAddCachedSfx( cc->sfxAttack, &cc->numSfxAttack, 4, "sound/player/loper/attack/attack2.wav" );
		G_RtcwAddCachedSfx( cc->sfxAttack, &cc->numSfxAttack, 4, "sound/player/loper/attack/attack3.wav" );
		G_RtcwAddCachedSfx( cc->sfxAttack, &cc->numSfxAttack, 4, "sound/player/loper/attack/attack4.wav" );
		G_RtcwAddCachedSfx( cc->sfxDeath, &cc->numSfxDeath, 4, "sound/player/loper/death/lop_death1.wav" );
		G_RtcwAddCachedSfx( cc->sfxDeath, &cc->numSfxDeath, 4, "sound/player/loper/death/lop_death2.wav" );
		G_RtcwAddCachedSfx( cc->sfxDeath, &cc->numSfxDeath, 4, "sound/player/loper/death/lop_death3.wav" );
		cc->sfxZap[0] = G_SoundIndexIfExists( "sound/world/electzap1.wav" );
		cc->sfxZap[1] = G_SoundIndexIfExists( "sound/world/electzap2.wav" );
		cc->sfxZap[2] = G_SoundIndexIfExists( "sound/world/electzap3.wav" );
		cc->sfxElectrocute = G_SoundIndexIfExists( "sound/world/electrocute.wav" );
	} else if ( charId == RTCW_AICHAR_ZOMBIE || charId == RTCW_AICHAR_WARZOMBIE
		|| charId == RTCW_AICHAR_DARKKNIGHT || charId == RTCW_AICHAR_FEMZOMBIE ) {
		for ( i = 1; i <= 4; i++ ) {
			G_RtcwAddCachedSfx( cc->sfxSight, &cc->numSfxSight, 4, va( "sound/Zombie/firstsight/firstsight%d.wav", i ) );
			G_RtcwAddCachedSfx( cc->sfxAttack, &cc->numSfxAttack, 4, va( "sound/Zombie/attack/attack%d.wav", i ) );
		}
		G_RtcwAddCachedSfx( cc->sfxPain, &cc->numSfxPain, 4, "sound/Zombie/pain/pain25.wav" );
		G_RtcwAddCachedSfx( cc->sfxPain, &cc->numSfxPain, 4, "sound/Zombie/pain/pain50.wav" );
		G_RtcwAddCachedSfx( cc->sfxPain, &cc->numSfxPain, 4, "sound/Zombie/pain/pain75.wav" );
		if ( charId == RTCW_AICHAR_WARZOMBIE || charId == RTCW_AICHAR_DARKKNIGHT ) {
			G_RtcwAddCachedSfx( cc->sfxDeath, &cc->numSfxDeath, 4, "sound/player/warrior/death/wz_death1.wav" );
			G_RtcwAddCachedSfx( cc->sfxDeath, &cc->numSfxDeath, 4, "sound/player/warrior/death/wz_death2.wav" );
			G_RtcwAddCachedSfx( cc->sfxDeath, &cc->numSfxDeath, 4, "sound/player/warrior/death/wz_death3.wav" );
		} else {
			for ( i = 1; i <= 4; i++ ) {
				G_RtcwAddCachedSfx( cc->sfxDeath, &cc->numSfxDeath, 4, va( "sound/Zombie/death/death%d.wav", i ) );
			}
			cc->sfxSpiritStart = G_SoundIndexIfExists( "sound/Zombie/attack/spirit_start.wav" );
			cc->sfxSpiritLoop = G_SoundIndexIfExists( "sound/Zombie/attack/spirit_loop.wav" );
			if ( G_RtcwFileExists( "models/mapobjects/skull/skul2t.mdc" ) ) {
				cc->modelSpiritSkull = G_ModelIndex( "models/mapobjects/skull/skul2t.mdc" );
			}
		}
	} else if ( charId == RTCW_AICHAR_HELGA ) {
		for ( i = 1; i <= 3; i++ ) {
			G_RtcwAddCachedSfx( cc->sfxSight, &cc->numSfxSight, 4, va( "sound/beast/growl%d.wav", i ) );
			G_RtcwAddCachedSfx( cc->sfxAttack, &cc->numSfxAttack, 4, va( "sound/beast/growl%d.wav", i ) );
			G_RtcwAddCachedSfx( cc->sfxPain, &cc->numSfxPain, 4, va( "sound/beast/gasp%d.wav", i ) );
		}
		G_RtcwAddCachedSfx( cc->sfxDeath, &cc->numSfxDeath, 4, "sound/beast/beast_death1.wav" );
		cc->sfxSpiritStart = G_SoundIndexIfExists( "sound/beast/skull_shriek1.wav" );
		cc->sfxSpiritLoop = G_SoundIndexIfExists( "sound/beast/tortured_souls_loop.wav" );
		if ( !cc->sfxSpiritLoop ) {
			cc->sfxSpiritLoop = G_SoundIndexIfExists( "sound/Zombie/attack/spirit_loop.wav" );
		}
		if ( G_RtcwFileExists( "models/players/beast/ghost.mdc" ) ) {
			cc->modelSpiritSkull = G_ModelIndex( "models/players/beast/ghost.mdc" );
		} else if ( G_RtcwFileExists( "models/mapobjects/skull/skul2t.mdc" ) ) {
			cc->modelSpiritSkull = G_ModelIndex( "models/mapobjects/skull/skul2t.mdc" );
		}
	} else if ( charId == RTCW_AICHAR_HEINRICH ) {
		G_RtcwAddCachedSfx( cc->sfxSight, &cc->numSfxSight, 4, "sound/player/heinrich/attack/hein_yell4.wav" );
		G_RtcwAddCachedSfx( cc->sfxSight, &cc->numSfxSight, 4, "sound/player/heinrich/attack/hein_yell7.wav" );
		G_RtcwAddCachedSfx( cc->sfxAttack, &cc->numSfxAttack, 4, "sound/player/heinrich/attack/hein_yell2.wav" );
		G_RtcwAddCachedSfx( cc->sfxAttack, &cc->numSfxAttack, 4, "sound/player/heinrich/attack/hein_yell3.wav" );
		G_RtcwAddCachedSfx( cc->sfxAttack, &cc->numSfxAttack, 4, "sound/player/heinrich/attack/hein_yell8.wav" );
		G_RtcwAddCachedSfx( cc->sfxAttack, &cc->numSfxAttack, 4, "sound/player/heinrich/attack/hein_yell9.wav" );
		for ( i = 1; i <= 3; i++ ) {
			G_RtcwAddCachedSfx( cc->sfxPain, &cc->numSfxPain, 4, va( "sound/player/heinrich/pain/hein_pain%d.wav", i ) );
		}
		G_RtcwAddCachedSfx( cc->sfxDeath, &cc->numSfxDeath, 4, "sound/player/heinrich/death/hein_death1.wav" );
		G_RtcwAddCachedSfx( cc->sfxDeath, &cc->numSfxDeath, 4, "sound/player/heinrich/death/hein_death2.wav" );
		cc->sfxSwordSwing = G_SoundIndexIfExists( "sound/player/heinrich/attack/hein_sword1.wav" );
		cc->sfxSwordImpact = G_SoundIndexIfExists( "sound/player/heinrich/attack/hein_sword_hit.wav" );
		cc->sfxSpiritStart = G_SoundIndexIfExists( "sound/player/heinrich/attack/hein_yell4.wav" );
		cc->sfxSpiritLoop = G_SoundIndexIfExists( "sound/Zombie/attack/spirit_loop.wav" );
		if ( G_RtcwFileExists( "models/mapobjects/skull/skul2t.mdc" ) ) {
			cc->modelSpiritSkull = G_ModelIndex( "models/mapobjects/skull/skul2t.mdc" );
		}
	} else if ( charId == RTCW_AICHAR_ELITEGUARD ) {
		G_RtcwAddCachedSfx( cc->sfxSight, &cc->numSfxSight, 4, "sound/scenaric/general/fem_its_ze_american.wav" );
		G_RtcwAddCachedSfx( cc->sfxSight, &cc->numSfxSight, 4, "sound/scenaric/general/fem_you_are_dead_american.wav" );
		G_RtcwAddCachedSfx( cc->sfxAttack, &cc->numSfxAttack, 4, "sound/scenaric/general/fem_you_are_dead_american.wav" );
		for ( i = 1; i <= 4; i++ ) {
			G_RtcwAddCachedSfx( cc->sfxPain, &cc->numSfxPain, 4, va( "sound/player/eliteguard/pain/hurt%d.wav", i ) );
			G_RtcwAddCachedSfx( cc->sfxDeath, &cc->numSfxDeath, 4, va( "sound/player/eliteguard/death/death%d.wav", i ) );
		}
	} else if ( charId == RTCW_AICHAR_SUPERSOLDIER || charId == RTCW_AICHAR_PROTOSOLDIER
		|| charId == RTCW_AICHAR_STIMSOLDIER_DUAL || charId == RTCW_AICHAR_STIMSOLDIER_ROCKET
		|| charId == RTCW_AICHAR_STIMSOLDIER_TESLA ) {
		G_RtcwAddCachedSfx( cc->sfxDeath, &cc->numSfxDeath, 4, "sound/player/supersoldier/death/sup_death1.wav" );
	} else {
		G_RtcwAddCachedSfx( cc->sfxSight, &cc->numSfxSight, 4, "sound/player/infantryss/orders/angreif.wav" );
		G_RtcwAddCachedSfx( cc->sfxSight, &cc->numSfxSight, 4, "sound/player/infantryss/orders/shnell.wav" );
		G_RtcwAddCachedSfx( cc->sfxSight, &cc->numSfxSight, 4, "sound/player/infantryss/orders/swine.wav" );
		G_RtcwAddCachedSfx( cc->sfxSight, &cc->numSfxSight, 4, "sound/player/infantryss/orders/kook.wav" );
		G_RtcwAddCachedSfx( cc->sfxAttack, &cc->numSfxAttack, 4, "sound/player/infantryss/attack/attack2.wav" );
		G_RtcwAddCachedSfx( cc->sfxAttack, &cc->numSfxAttack, 4, "sound/player/infantryss/attack/attack3.wav" );
		G_RtcwAddCachedSfx( cc->sfxPain, &cc->numSfxPain, 4, "sound/player/infantryss/pain/hurt25.wav" );
		G_RtcwAddCachedSfx( cc->sfxPain, &cc->numSfxPain, 4, "sound/player/infantryss/pain/hurt50.wav" );
		G_RtcwAddCachedSfx( cc->sfxPain, &cc->numSfxPain, 4, "sound/player/infantryss/pain/hurt75.wav" );
		for ( i = 1; i <= 4; i++ ) {
			G_RtcwAddCachedSfx( cc->sfxDeath, &cc->numSfxDeath, 4, va( "sound/player/infantryss/death/death%d.wav", i ) );
		}
	}

	return cc;
}

static void G_RtcwAiSyncAnimFields( gentity_t *ent, const svRtcwAiState_t *st ) {
	ent->s.time = ( st->legsAnimIdx >= 0 ? st->legsAnimIdx : RTCW_AI_ANIM_MASK ) | st->legsToggle;
	ent->s.time2 = ( st->torsoAnimIdx >= 0 ? st->torsoAnimIdx : RTCW_AI_ANIM_MASK ) | st->torsoToggle;
}

static void G_RtcwAiSetLegsAnim( gentity_t *ent, svRtcwAiState_t *st,
	const svRtcwCharCache_t *cc, int animIdx, qboolean forceRestart, int lockMs )
{
	if ( animIdx < 0 ) {
		return;
	}
	if ( st->legsAnimIdx == animIdx && !forceRestart ) {
		return;
	}
	if ( st->legsAnimIdx == animIdx && forceRestart ) {
		st->legsToggle ^= RTCW_AI_ANIM_TOGGLEBIT;
	}
	st->legsAnimIdx = animIdx;
	if ( lockMs > 0 ) {
		st->legsLockEndTime = level.time + lockMs;
	} else if ( forceRestart && cc && animIdx < cc->animTable.numAnims ) {
		st->legsLockEndTime = level.time + BG_RtcwWolfAnimDurationMs( &cc->animTable.anims[animIdx] );
	}
	G_RtcwAiSyncAnimFields( ent, st );
}

static void G_RtcwAiSetTorsoAnim( gentity_t *ent, svRtcwAiState_t *st,
	const svRtcwCharCache_t *cc, int animIdx, qboolean forceRestart, int lockMs )
{
	if ( animIdx < 0 ) {
		return;
	}
	if ( st->torsoAnimIdx == animIdx && !forceRestart ) {
		return;
	}
	if ( st->torsoAnimIdx == animIdx && forceRestart ) {
		st->torsoToggle ^= RTCW_AI_ANIM_TOGGLEBIT;
	}
	st->torsoAnimIdx = animIdx;
	if ( lockMs > 0 ) {
		st->torsoLockEndTime = level.time + lockMs;
	} else if ( forceRestart && cc && animIdx < cc->animTable.numAnims ) {
		st->torsoLockEndTime = level.time + BG_RtcwWolfAnimDurationMs( &cc->animTable.anims[animIdx] );
	}
	G_RtcwAiSyncAnimFields( ent, st );
}

static void G_RtcwAiSetBothAnim( gentity_t *ent, svRtcwAiState_t *st,
	const svRtcwCharCache_t *cc, int animIdx, qboolean forceRestart )
{
	G_RtcwAiSetLegsAnim( ent, st, cc, animIdx, forceRestart, 0 );
	G_RtcwAiSetTorsoAnim( ent, st, cc, animIdx, forceRestart, 0 );
}

static void G_RtcwAiPlaySound( gentity_t *ent, int soundIndex ) {
	if ( soundIndex > 0 ) {
		G_AddEvent( ent, EV_GENERAL_SOUND, soundIndex );
	}
}

static void G_RtcwAiPlayRandomSfx( gentity_t *ent, const int *arr, int count ) {
	if ( count > 0 ) {
		G_RtcwAiPlaySound( ent, arr[rand() % count] );
	}
}

static qboolean G_RtcwAiPlaySoundAlias( gentity_t *ent, const char *alias ) {
	int sfx;

	if ( !alias || !alias[0] ) {
		return qfalse;
	}
	sfx = G_SoundIndexIfExists( alias );
	if ( sfx > 0 ) {
		G_RtcwAiPlaySound( ent, sfx );
		return qtrue;
	}
	return qfalse;
}

static void G_RtcwAiBuildAnimQuery( const gentity_t *ent, const svRtcwAiState_t *st,
	rtcwAnimState_t state, rtcwAnimMoveType_t moveType, int extraFlags,
	rtcwAnimQuery_t *outQuery )
{
	const rtcwAiCharDef_t *def = BG_RtcwGetAiCharDef( (int)st->charId );

	Com_Memset( outQuery, 0, sizeof( *outQuery ) );
	outQuery->state = state;
	outQuery->moveType = moveType;
	outQuery->weapon = ent->s.weapon;
	if ( ( st->charId == RTCW_AICHAR_ZOMBIE || st->charId == RTCW_AICHAR_WARZOMBIE ) && outQuery->weapon == WP_NONE ) {
		outQuery->weapon = RTCW_MONSTER_WEAP_3;
	}
	outQuery->enemyWeaponMod = st->lastHitMod;
	outQuery->impactPoint = st->lastImpactPoint;
	outQuery->condFlags = extraFlags;
	outQuery->specialCondition = st->scriptSpecialCondition;
	if ( ent->s.eFlags & EF_MG42_ACTIVE ) {
		outQuery->condFlags |= RTCW_ACOND_MOUNTED;
	}
	if ( def && def->defaultHealth > 0 ) {
		int curHp = ( ent->health > 0 ) ? ent->health : 0;
		if ( curHp <= ( def->defaultHealth * 25 ) / 100 ) {
			outQuery->condFlags |= RTCW_ACOND_HEALTH_LVL3;
		} else if ( curHp <= ( def->defaultHealth * 50 ) / 100 ) {
			outQuery->condFlags |= RTCW_ACOND_HEALTH_LVL2;
		} else {
			outQuery->condFlags |= RTCW_ACOND_HEALTH_LVL1;
		}
		if ( ent->health > 0 && ent->health < ( def->defaultHealth * 45 ) / 100 ) {
			outQuery->condFlags |= RTCW_ACOND_SECONDLIFE;
		}
	}
}

static void G_RtcwAiApplyLocomotionAnim( gentity_t *ent, svRtcwAiState_t *st,
	const svRtcwCharCache_t *cc, rtcwAnimState_t state, rtcwAnimMoveType_t moveType,
	int extraFlags )
{
	rtcwAnimQuery_t q;
	int legsIdx = -1;
	int torsoIdx = -1;

	st->animState = state;
	st->animMoveType = moveType;

	if ( cc && cc->animScript ) {
		G_RtcwAiBuildAnimQuery( ent, st, state, moveType, extraFlags, &q );
		if ( G_RtcwSelectMoveAnim( cc->animScript, &cc->animTable, &q, &legsIdx, &torsoIdx ) ) {
			if ( legsIdx >= 0 && level.time >= st->legsLockEndTime ) {
				G_RtcwAiSetLegsAnim( ent, st, cc, legsIdx, qfalse, 0 );
			}
			if ( torsoIdx >= 0 && level.time >= st->torsoLockEndTime ) {
				G_RtcwAiSetTorsoAnim( ent, st, cc, torsoIdx, qfalse, 0 );
			}
			return;
		}
	}

	if ( cc ) {
		int fallbackLegs = cc->animLegsIdle;

		if ( moveType == RTCW_AMOVE_WALK || moveType == RTCW_AMOVE_WALKCR ) {
			fallbackLegs = ( cc->animLegsWalk >= 0 ) ? cc->animLegsWalk : cc->animLegsRun;
		} else if ( moveType == RTCW_AMOVE_WALKBK ) {
			fallbackLegs = ( cc->animLegsBack >= 0 ) ? cc->animLegsBack : cc->animLegsWalk;
		} else if ( moveType != RTCW_AMOVE_IDLE && moveType != RTCW_AMOVE_IDLECR ) {
			fallbackLegs = ( cc->animLegsRun >= 0 ) ? cc->animLegsRun : cc->animLegsWalk;
		}
		if ( fallbackLegs >= 0 && level.time >= st->legsLockEndTime ) {
			G_RtcwAiSetLegsAnim( ent, st, cc, fallbackLegs, qfalse, 0 );
		}
		if ( cc->animTorsoStand >= 0 && level.time >= st->torsoLockEndTime ) {
			G_RtcwAiSetTorsoAnim( ent, st, cc, cc->animTorsoStand, qfalse, 0 );
		}
	}
}

void G_RtcwAiRecordHitInfo( gentity_t *targ, const vec3_t point, int mod ) {
	svRtcwAiState_t *st;
	float relZ, height, fracZ;

	if ( !targ || targ->s.number < 0 || targ->s.number >= MAX_GENTITIES ) {
		return;
	}
	st = &s_svAiStates[targ->s.number];
	if ( !st->active ) {
		return;
	}

	st->lastHitMod = mod;
	st->lastImpactPoint = RTCW_IMPACT_CHEST;

	if ( !point ) {
		return;
	}

	height = targ->r.maxs[2] - targ->r.mins[2];
	if ( height < 16.0f ) {
		height = 72.0f;
	}
	relZ = point[2] - ( targ->r.currentOrigin[2] + targ->r.mins[2] );
	fracZ = relZ / height;

	if ( fracZ >= 0.80f ) {
		st->lastImpactPoint = RTCW_IMPACT_HEAD;
	} else if ( fracZ < 0.30f ) {
		vec3_t right, rel;
		AngleVectors( targ->r.currentAngles, NULL, right, NULL );
		VectorSubtract( point, targ->r.currentOrigin, rel );
		st->lastImpactPoint = ( DotProduct( rel, right ) >= 0.0f ) ? RTCW_IMPACT_KNEE_RIGHT : RTCW_IMPACT_KNEE_LEFT;
	} else if ( fracZ < 0.46f ) {
		st->lastImpactPoint = RTCW_IMPACT_GROIN;
	} else if ( fracZ < 0.62f ) {
		st->lastImpactPoint = RTCW_IMPACT_GUT;
	} else {
		vec3_t right, rel;
		float side;
		AngleVectors( targ->r.currentAngles, NULL, right, NULL );
		VectorSubtract( point, targ->r.currentOrigin, rel );
		side = DotProduct( rel, right );
		if ( side > 7.0f ) {
			st->lastImpactPoint = RTCW_IMPACT_SHOULDER_RIGHT;
		} else if ( side < -7.0f ) {
			st->lastImpactPoint = RTCW_IMPACT_SHOULDER_LEFT;
		} else {
			st->lastImpactPoint = RTCW_IMPACT_CHEST;
		}
	}
}

void G_RtcwAiDeathCheckPush( gentity_t *ent, const vec3_t velocity ) {
	if ( ent && ent->s.eType == ET_AI_CHARACTER && s_svAiStates[ent->s.number].active ) {
		VectorCopy( velocity, s_svAiStates[ent->s.number].velocity );
	}
}

void G_RtcwAiApplyKnockback( gentity_t *targ, const vec3_t dir, int knockback ) {
	svRtcwAiState_t *st;
	const rtcwAiCharDef_t *def;
	float mass;
	vec3_t kvel;

	if ( !targ || targ->s.number < 0 || targ->s.number >= MAX_GENTITIES ) {
		return;
	}
	st = &s_svAiStates[targ->s.number];
	if ( !st->active ) {
		return;
	}

	def = BG_RtcwGetAiCharDef( (int)st->charId );
	mass = ( def && def->defaultHealth >= 400 ) ? 550.0f : 220.0f;
	VectorScale( dir, g_knockback.value * (float)knockback / mass, kvel );
	if ( kvel[2] > 180.0f ) {
		kvel[2] = 180.0f;
	}
	VectorAdd( st->velocity, kvel, st->velocity );
	st->knockbackEndTime = level.time + (int)Com_Clamp( 50, 200, knockback * 2 );
}

void G_RtcwLaunchAiCharacter( gentity_t *aiEnt, const vec3_t velocity ) {
	svRtcwAiState_t *st;

	if ( !aiEnt || aiEnt->s.eType != ET_AI_CHARACTER || aiEnt->s.number < 0 || aiEnt->s.number >= MAX_GENTITIES ) {
		return;
	}
	st = &s_svAiStates[aiEnt->s.number];
	if ( !st->active || st->brainState == AI_BRAIN_DEAD ) {
		return;
	}
	VectorCopy( velocity, st->velocity );
	if ( st->velocity[2] > 0.0f && st->velocity[2] < 145.0f ) {
		st->velocity[2] = 145.0f;
	}
	aiEnt->s.groundEntityNum = ENTITYNUM_NONE;
}

qboolean G_RtcwAiIsFlameVulnerable( const gentity_t *targ ) {
	if ( !targ || targ->s.number < 0 || targ->s.number >= MAX_GENTITIES ) {
		return qfalse;
	}
	return s_svAiStates[targ->s.number].flameVulnerable;
}

static int G_RtcwPickArmorSlotForImpact( rtcwImpactPoint_t impact, int numParts, unsigned int curMask ) {
	int prefs[4];
	int nPrefs = 0;
	int i, start;

	switch ( impact ) {
	case RTCW_IMPACT_CHEST:
		prefs[0] = 0; prefs[1] = 13; prefs[2] = 3; prefs[3] = 7; nPrefs = 4;
		break;
	case RTCW_IMPACT_GUT:
	case RTCW_IMPACT_GROIN:
		prefs[0] = 13; prefs[1] = 0; prefs[2] = 4; prefs[3] = 8; nPrefs = 4;
		break;
	case RTCW_IMPACT_SHOULDER_LEFT:
		prefs[0] = 3; prefs[1] = 11; prefs[2] = 2; nPrefs = 3;
		break;
	case RTCW_IMPACT_SHOULDER_RIGHT:
		prefs[0] = 7; prefs[1] = 12; prefs[2] = 6; nPrefs = 3;
		break;
	case RTCW_IMPACT_KNEE_LEFT:
		prefs[0] = 1; prefs[1] = 4; prefs[2] = 9; prefs[3] = 14; nPrefs = 4;
		break;
	case RTCW_IMPACT_KNEE_RIGHT:
		prefs[0] = 5; prefs[1] = 8; prefs[2] = 10; prefs[3] = 15; nPrefs = 4;
		break;
	default:
		break;
	}

	for ( i = 0; i < nPrefs; i++ ) {
		int s = prefs[i];
		if ( s >= 0 && s < numParts && !( curMask & ( 1u << s ) ) ) {
			return s;
		}
	}

	start = rand() % numParts;
	for ( i = 0; i < numParts; i++ ) {
		int s = ( start + i ) % numParts;
		if ( !( curMask & ( 1u << s ) ) ) {
			return s;
		}
	}
	return -1;
}

void G_RtcwAiUpdateArmorDamage( gentity_t *targ ) {
	svRtcwAiState_t *st;
	int numParts = 0;
	int maxHp, clampedHp, brokeParts, curBroke, i;
	unsigned int mask, fullDynamicMask;

	if ( !targ || targ->s.eType != ET_AI_CHARACTER || targ->s.number < 0 || targ->s.number >= MAX_GENTITIES ) {
		return;
	}
	st = &s_svAiStates[targ->s.number];
	if ( !st->active ) {
		return;
	}

	if ( st->charId == RTCW_AICHAR_PROTOSOLDIER ) {
		numParts = 9;
	} else if ( st->charId == RTCW_AICHAR_SUPERSOLDIER ) {
		numParts = 14;
	} else if ( st->charId == RTCW_AICHAR_HEINRICH ) {
		numParts = 16;
	} else {
		return;
	}

	maxHp = ( st->maxHealth > 0 ) ? st->maxHealth : 450;
	if ( targ->health > maxHp ) {
		st->maxHealth = targ->health;
		maxHp = targ->health;
	}
	clampedHp = ( targ->health > 0 ) ? targ->health : 0;
	brokeParts = (int)( ( 1.0f - ( (float)clampedHp / (float)maxHp ) ) * (float)numParts );
	if ( brokeParts > numParts ) {
		brokeParts = numParts;
	}

	if ( (float)brokeParts / (float)numParts >= ( 5.0f / 6.0f ) ) {
		st->flameVulnerable = qtrue;
	}

	mask = (unsigned int)targ->s.constantLight;
	if ( st->charId == RTCW_AICHAR_SUPERSOLDIER
		&& ( st->lastImpactPoint == RTCW_IMPACT_HEAD || brokeParts >= 10 ) ) {
		mask |= ( 1u << 15 );
	}

	fullDynamicMask = ( 1u << numParts ) - 1u;
	curBroke = 0;
	for ( i = 0; i < numParts; i++ ) {
		if ( mask & ( 1u << i ) ) {
			curBroke++;
		}
	}

	while ( curBroke < brokeParts && ( ( mask & fullDynamicMask ) != fullDynamicMask ) ) {
		int slot = G_RtcwPickArmorSlotForImpact(
			( curBroke == 0 || curBroke == brokeParts - 1 ) ? st->lastImpactPoint : RTCW_IMPACT_NONE,
			numParts, mask );
		if ( slot < 0 ) {
			break;
		}
		mask |= ( 1u << slot );
		if ( rand() & 1 ) {
			mask |= ( 1u << ( 16 + slot ) );
		}
		curBroke++;
	}

	targ->s.constantLight = (int)mask;
}

static gentity_t *G_RtcwFindLeaderPlayer( const gentity_t *aiEnt, const svRtcwAiState_t *st );

static qboolean G_RtcwAiIsEnemy( const gentity_t *aiEnt, const svRtcwAiState_t *st, const gentity_t *cand ) {
	if ( !cand || !cand->inuse || cand == aiEnt || !cand->takedamage || cand->health <= 0 ) {
		return qfalse;
	}
	if ( cand->flags & FL_NOTARGET ) {
		return qfalse;
	}
	if ( cand->client ) {
		if ( cand->client->noclip || cand->client->sess.sessionTeam == TEAM_SPECTATOR ) {
			return qfalse;
		}
		if ( st->friendly ) {
			gentity_t *leader;
			if ( !( cand->r.svFlags & SVF_BOT ) ) {
				return qfalse;
			}
			leader = G_RtcwFindLeaderPlayer( aiEnt, st );
			if ( leader && OnSameTeam( leader, (gentity_t *)cand ) ) {
				return qfalse;
			}
		}
		return qtrue;
	}
	if ( cand->s.eType == ET_AI_CHARACTER ) {
		qboolean candFriendly = G_IsRtcwFriendlyAi( cand );
		if ( st->friendly != candFriendly ) {
			return qtrue;
		}
	}
	return qfalse;
}

static void G_RtcwAiTargetPoint( const gentity_t *targ, vec3_t point ) {
	if ( targ->r.bmodel ) {
		VectorAdd( targ->r.absmin, targ->r.absmax, point );
		VectorScale( point, 0.5f, point );
	} else {
		VectorCopy( targ->r.currentOrigin, point );
		if ( targ->client || targ->s.eType == ET_AI_CHARACTER ) {
			point[2] += ( targ->s.eFlags & EF_DEAD ) ? -12.0f
				: ( targ->r.maxs[2] > 12.0f ? targ->r.maxs[2] * 0.55f : 16.0f );
		}
	}
}

static qboolean G_RtcwAiHasLineOfSight( const gentity_t *aiEnt, const gentity_t *targ ) {
	vec3_t eye, targChest;
	trace_t tr;

	VectorCopy( aiEnt->r.currentOrigin, eye );
	eye[2] += aiEnt->r.maxs[2] - 8.0f;
	if ( aiEnt->s.eFlags & EF_MG42_ACTIVE ) {
		gentity_t *gun = G_Mg42FindMountedBy( aiEnt );
		if ( gun ) {
			vec3_t angles, forward;
			BG_EvaluateTrajectory( &gun->s.apos, level.time, angles );
			AngleVectors( angles, forward, NULL, NULL );
			VectorMA( gun->r.currentOrigin, MG42_MUZZLE_FORWARD, forward, eye );
		}
	}

	G_RtcwAiTargetPoint( targ, targChest );

	trap_Trace( &tr, eye, NULL, NULL, targChest, aiEnt->s.number, MASK_SOLID );
	if ( tr.fraction >= 1.0f || tr.entityNum == targ->s.number ) {
		return qtrue;
	}
	return qfalse;
}

static qboolean G_RtcwAiHasClearLineOfFire( const gentity_t *aiEnt, const svRtcwAiState_t *st,
	const vec3_t muzzleOrg, const gentity_t *enemy, const vec3_t targChest )
{
	trace_t tr;

	trap_Trace( &tr, muzzleOrg, NULL, NULL, targChest, aiEnt->s.number, MASK_SHOT );
	if ( tr.entityNum >= 0 && tr.entityNum < ENTITYNUM_MAX_NORMAL && tr.entityNum != enemy->s.number ) {
		const gentity_t *hitEnt = &g_entities[tr.entityNum];
		if ( hitEnt->inuse && hitEnt->takedamage && hitEnt->health > 0
			&& ( hitEnt->s.eType == ET_AI_CHARACTER || hitEnt->client )
			&& !G_RtcwAiIsEnemy( aiEnt, st, hitEnt ) ) {
			return qfalse;
		}
	}
	return qtrue;
}

static qboolean G_RtcwCanDropAiWeapon( rtcwAiChar_t charId, int weapon ) {
	if ( weapon <= WP_NONE || weapon == WP_RTCW_KNIFE || weapon == WP_GAUNTLET ) {
		return qfalse;
	}
	if ( charId == RTCW_AICHAR_LOPER || charId == RTCW_AICHAR_ZOMBIE
		|| charId == RTCW_AICHAR_WARZOMBIE || charId == RTCW_AICHAR_SUPERSOLDIER
		|| charId == RTCW_AICHAR_PROTOSOLDIER || charId == RTCW_AICHAR_STIMSOLDIER_DUAL
		|| charId == RTCW_AICHAR_STIMSOLDIER_ROCKET || charId == RTCW_AICHAR_STIMSOLDIER_TESLA
		|| charId == RTCW_AICHAR_HELGA || charId == RTCW_AICHAR_HEINRICH ) {
		return qfalse;
	}
	return qtrue;
}

static void G_RtcwAiWakeToCombat( gentity_t *ent, svRtcwAiState_t *st,
	const svRtcwCharCache_t *cc, int enemyNum, qboolean playSightCallout )
{
	rtcwAnimState_t prevState = st->aiState;
	int prevEventTime = ent->eventTime;

	st->passive = qfalse;
	st->inspectBodyEntPlusOne = 0;
	st->inspectOwnsScript = qfalse;
	st->enemyNum = enemyNum;
	if ( enemyNum >= 0 && enemyNum < MAX_GENTITIES ) {
		VectorCopy( g_entities[enemyNum].r.currentOrigin, st->lastEnemyPos );
		st->lastEnemySeenTime = level.time;
	}

	if ( st->brainState == AI_BRAIN_COMBAT ) {
		return;
	}

	st->brainState = AI_BRAIN_COMBAT;
	st->aiState = RTCW_ASTATE_COMBAT;
	st->animState = RTCW_ASTATE_COMBAT;
	st->enemyNotVisibleTime = level.time;
	st->nextBurstTime = level.time + 360;
	st->scriptWaitForever = qfalse;
	st->scriptWaitEndTime = 0;
	st->scriptAnimForever = qfalse;
	st->scriptAnimEndTime = 0;
	if ( st->scriptGoalWalk && st->scriptGoalEnt >= 0 ) {
		st->scriptGoalEnt = -1;
	}

	if ( ent->numScriptEvents > 0 ) {
		if ( prevState == RTCW_ASTATE_RELAXED ) {
			G_Script_ScriptEvent( ent, "statechange", "relaxed alert" );
			G_Script_ScriptEvent( ent, "statechange", "relaxed combat" );
		} else if ( prevState == RTCW_ASTATE_QUERY ) {
			G_Script_ScriptEvent( ent, "statechange", "query alert" );
			G_Script_ScriptEvent( ent, "statechange", "query combat" );
		} else if ( prevState == RTCW_ASTATE_ALERT ) {
			G_Script_ScriptEvent( ent, "statechange", "alert combat" );
		}
		G_Script_ScriptEvent( ent, "enemysight", ( enemyNum == 0 ) ? "player" : "" );
	}

	if ( playSightCallout && cc && ent->eventTime == prevEventTime ) {
		G_RtcwAiPlayRandomSfx( ent, cc->sfxSight, cc->numSfxSight );
	}
	st->nextVoiceTime = level.time + 5500 + ( rand() % 3000 );

	if ( cc && cc->animScript && st->scriptGoalEnt < 0 ) {
		rtcwAnimQuery_t sq;
		int sLegs = -1, sTorso = -1, sDur = 0;
		char sAlias[48];

		G_RtcwAiBuildAnimQuery( ent, st, RTCW_ASTATE_COMBAT, RTCW_AMOVE_IDLE, 0, &sq );
		if ( G_RtcwSelectStateChangeAnim( cc->animScript, RTCW_ASTATE_ALERT, RTCW_ASTATE_COMBAT,
			&sq, &sLegs, &sTorso, &sDur, sAlias, sizeof( sAlias ) ) ) {
			int clampDur = ( sDur > 500 ) ? 500 : sDur;
			if ( sLegs >= 0 ) {
				G_RtcwAiSetLegsAnim( ent, st, cc, sLegs, qtrue, clampDur );
			}
			if ( sTorso >= 0 ) {
				G_RtcwAiSetTorsoAnim( ent, st, cc, sTorso, qtrue, clampDur );
			}
		}
	}
}

void G_RtcwNotifyPlayerGunshot( gentity_t *player ) {
	int i, weap;

	if ( !player || !player->client || ( player->flags & FL_NOTARGET ) ) {
		return;
	}
	weap = player->s.weapon;
	if ( weap <= WP_NONE || weap == WP_RTCW_KNIFE || weap == WP_GAUNTLET
		|| weap == WP_SILENCER || weap == WP_STEN ) {
		return;
	}

	for ( i = MAX_CLIENTS; i < level.num_entities; i++ ) {
		gentity_t *ai = &g_entities[i];
		svRtcwAiState_t *st;
		float maxHear, dist;

		if ( !ai->inuse || ai->s.eType != ET_AI_CHARACTER || ( ai->s.eFlags & EF_DEAD ) ) {
			continue;
		}
		st = &s_svAiStates[i];
		if ( !st->active || st->friendly || st->passive || st->brainState != AI_BRAIN_RELAXED ) {
			continue;
		}
		if ( level.time < st->nosightEndTime ) {
			continue;
		}
		maxHear = 700.0f * ( st->hearingScale > 0.0f ? st->hearingScale : 1.0f );
		dist = Distance( ai->r.currentOrigin, player->r.currentOrigin );
		if ( dist > maxHear ) {
			continue;
		}
		if ( !trap_InPVS( ai->r.currentOrigin, player->r.currentOrigin ) && dist > maxHear * 0.55f ) {
			continue;
		}

		st->scriptDenyEvent = qfalse;
		if ( ai->numScriptEvents > 0 ) {
			G_Script_ScriptEvent( ai, "attacksound", "" );
			if ( st->scriptDenyEvent ) {
				continue;
			}
			st->scriptDenyEvent = qfalse;
			G_Script_ScriptEvent( ai, "inspectsoundstart", "" );
			if ( st->scriptDenyEvent ) {
				continue;
			}
		}

		/* Turn toward the gunshot and widen FOV to alert state */
		{
			vec3_t toShot;
			VectorSubtract( player->r.currentOrigin, ai->r.currentOrigin, toShot );
			toShot[2] = 0.0f;
			if ( VectorNormalize( toShot ) > 1.0f ) {
				st->idealYaw = vectoyaw( toShot );
			}
		}
		if ( st->fovDeg < 220.0f ) {
			st->fovDeg = 220.0f;
		}
		if ( G_RtcwAiHasLineOfSight( ai, player ) ) {
			G_RtcwAiWakeToCombat( ai, st, G_RtcwEnsureCharCache( st->charId ), player->s.number, qtrue );
		}
	}
}

static int G_RtcwAiFindBestEnemy( gentity_t *ent, svRtcwAiState_t *st, float maxDist ) {
	int i;
	int bestEnt = -1;
	float bestDist = maxDist;
	qboolean useSightCone;

	if ( st->passive || level.time < st->nosightEndTime
		|| ( st->scriptFollowEnt >= 0 && st->scriptFollowNoAttack ) ) {
		return -1;
	}

	if ( st->enemyNum >= 0 && st->enemyNum < MAX_GENTITIES ) {
		gentity_t *cur = &g_entities[st->enemyNum];
		if ( G_RtcwAiIsEnemy( ent, st, cur ) ) {
			float d = Distance( ent->r.currentOrigin, cur->r.currentOrigin );
			if ( d < maxDist * 1.35f && ( G_RtcwAiHasLineOfSight( ent, cur ) || level.time - st->lastEnemySeenTime < 6000 ) ) {
				if ( G_RtcwAiHasLineOfSight( ent, cur ) ) {
					VectorCopy( cur->r.currentOrigin, st->lastEnemyPos );
					st->lastEnemySeenTime = level.time;
				}
				return st->enemyNum;
			}
		}
		st->enemyNum = -1;
	}

	useSightCone = ( st->mapScripted && st->brainState == AI_BRAIN_RELAXED && st->fovDeg < 350.0f ) ? qtrue : qfalse;

	for ( i = 0; i < level.num_entities; i++ ) {
		gentity_t *cand = &g_entities[i];
		float d;

		if ( !G_RtcwAiIsEnemy( ent, st, cand ) ) {
			continue;
		}
		d = Distance( ent->r.currentOrigin, cand->r.currentOrigin );
		if ( d >= bestDist ) {
			continue;
		}
		if ( !G_RtcwAiHasLineOfSight( ent, cand ) ) {
			continue;
		}
		if ( useSightCone ) {
			vec3_t toCand;
			float candYaw, yawDiff;
			qboolean heardClose = qfalse;

			VectorSubtract( cand->r.currentOrigin, ent->r.currentOrigin, toCand );
			toCand[2] = 0.0f;
			candYaw = ( VectorLengthSquared( toCand ) > 1.0f ) ? vectoyaw( toCand ) : ent->r.currentAngles[YAW];
			yawDiff = (float)fabs( AngleNormalize180( candYaw - ent->r.currentAngles[YAW] ) );

			if ( d <= 48.0f ) {
				heardClose = qtrue;
			} else if ( d <= st->innerDetectRadius && cand->client ) {
				float pSpeed = VectorLength( cand->client->ps.velocity );
				if ( pSpeed > 155.0f && !( cand->client->ps.pm_flags & PMF_DUCKED ) ) {
					heardClose = qtrue;
				}
			}
			if ( yawDiff > st->fovDeg * 0.5f && !heardClose ) {
				continue;
			}
		}
		bestDist = d;
		bestEnt = i;
	}

	if ( bestEnt >= 0 ) {
		VectorCopy( g_entities[bestEnt].r.currentOrigin, st->lastEnemyPos );
		st->lastEnemySeenTime = level.time;
	}

	return bestEnt;
}

static void G_RtcwAiPain( gentity_t *self, gentity_t *attacker, int damage ) {
	svRtcwAiState_t *st;
	const svRtcwCharCache_t *cc;

	if ( !self || self->s.number < 0 || self->s.number >= MAX_GENTITIES ) {
		return;
	}
	st = &s_svAiStates[self->s.number];
	if ( !st->active || st->brainState == AI_BRAIN_DEAD ) {
		return;
	}

	cc = G_RtcwEnsureCharCache( st->charId );
	st->lastPainTime = level.time;

	if ( self->numScriptEvents > 0 ) {
		st->scriptDenyEvent = qfalse;
		G_Script_ScriptEvent( self, "bulletimpact", "" );
		G_Script_ScriptEvent( self, "pain", va( "%d %d", self->health, self->health + damage ) );
	}

	/* Wake up immediately onto attacker */
	if ( attacker && attacker != self && ( attacker->client || attacker->s.eType == ET_AI_CHARACTER ) ) {
		if ( !( attacker->flags & FL_NOTARGET ) && !( st->friendly && attacker->client && !( attacker->r.svFlags & SVF_BOT ) ) ) {
			G_RtcwAiWakeToCombat( self, st, cc, attacker->s.number, qfalse );
		}
	}

	/* Loper intentionally has no pain flinch in RTCW */
	if ( st->charId == RTCW_AICHAR_LOPER || level.time < st->nextPainTime || !cc ) {
		return;
	}

	if ( st->action == AI_ACT_NONE && cc->animScript ) {
		rtcwAnimQuery_t q;
		int legsIdx = -1, torsoIdx = -1, durMs = 0;
		char sndAlias[48];

		G_RtcwAiBuildAnimQuery( self, st, st->animState, st->animMoveType, 0, &q );
		if ( G_RtcwSelectEventAnim( cc->animScript, &cc->animTable, RTCW_AEVENT_PAIN, &q,
			&legsIdx, &torsoIdx, &durMs, sndAlias, sizeof( sndAlias ) ) ) {
			int clampDur = ( durMs > 650 ) ? 650 : durMs;
			if ( legsIdx >= 0 ) {
				G_RtcwAiSetLegsAnim( self, st, cc, legsIdx, qtrue, clampDur );
			}
			if ( torsoIdx >= 0 ) {
				G_RtcwAiSetTorsoAnim( self, st, cc, torsoIdx, qtrue, clampDur );
			}
			if ( !G_RtcwAiPlaySoundAlias( self, sndAlias ) ) {
				G_RtcwAiPlayRandomSfx( self, cc->sfxPain, cc->numSfxPain );
			}
			st->nextPainTime = level.time + 1150;
			return;
		}
	}

	if ( st->action == AI_ACT_NONE && cc->numPains > 0 ) {
		int pAnim = cc->animPains[rand() % cc->numPains];
		G_RtcwAiSetBothAnim( self, st, cc, pAnim, qtrue );
		G_RtcwAiPlayRandomSfx( self, cc->sfxPain, cc->numSfxPain );
		st->nextPainTime = level.time + 1150;
	} else if ( cc->numSfxPain > 0 ) {
		G_RtcwAiPlayRandomSfx( self, cc->sfxPain, cc->numSfxPain );
		st->nextPainTime = level.time + 1150;
	}
}

static void G_RtcwAiDie( gentity_t *self, gentity_t *inflictor, gentity_t *attacker, int damage, int mod ) {
	svRtcwAiState_t *st;
	const rtcwAiCharDef_t *def;
	const svRtcwCharCache_t *cc;
	const char *killerName = "World";
	int droppedWeap;

	(void)inflictor;
	(void)damage;

	if ( !self || self->s.number < 0 || self->s.number >= MAX_GENTITIES ) {
		return;
	}
	st = &s_svAiStates[self->s.number];
	def = BG_RtcwGetAiCharDef( self->s.modelindex );

	if ( self->s.eFlags & EF_DEAD ) {
		if ( self->health <= GIB_HEALTH ) {
			G_AddEvent( self, EV_GIB_PLAYER, 0 );
			self->takedamage = qfalse;
			self->s.eFlags |= EF_NODRAW;
			self->r.contents = 0;
			trap_LinkEntity( self );
		}
		return;
	}

	droppedWeap = self->s.weapon;

	self->s.eFlags |= EF_DEAD;
	self->s.eFlags &= ~EF_FIRING;
	self->s.loopSound = 0;
	self->s.generic1 &= ~( RTCW_AIFLAG_ELECTRIC_ZAP | RTCW_AIFLAG_GROUND_ZAP );
	self->s.otherEntityNum = ENTITYNUM_NONE;
	self->r.contents = CONTENTS_CORPSE;
	self->clipmask = MASK_SOLID;
	if ( self->r.maxs[2] > -8.0f ) {
		self->r.maxs[2] = -8.0f;
	}
	self->takedamage = qtrue;

	if ( st->active ) {
		qboolean playedDeathAnim = qfalse;
		qboolean playedDeathSound = qfalse;

		st->lastHitMod = mod;
		st->brainState = AI_BRAIN_DEAD;
		st->action = AI_ACT_NONE;
		st->electricZapEndTime = 0;
		st->groundZapEndTime = 0;
		st->scriptGoalEnt = -1;
		st->scriptWaitForever = qfalse;
		st->scriptAnimForever = qfalse;
		st->aimPitch = 0.0f;
		st->inspectBodyEntPlusOne = 0;
		st->inspectOwnsScript = qfalse;
		st->scriptForceFire = qfalse;
		VectorClear( self->s.angles2 );

		if ( self->numScriptEvents > 0 ) {
			const char *killer = "";
			if ( attacker ) {
				if ( attacker->client && !( attacker->r.svFlags & SVF_BOT ) ) killer = "player";
				else if ( attacker->aiName ) killer = attacker->aiName;
			}
			self->scriptStatus.scriptEventIndex = -1;
			self->scriptStatus.scriptFlags &= ~( SCFL_GOING_TO_MARKER | SCFL_ANIMATING );
			G_Script_ScriptEvent( self, "death", killer );
		}

		/* Drop carried firearm as a collectible pickup (Luger, MP40, Mauser, FG42, etc.) */
		if ( !st->friendly && G_RtcwCanDropAiWeapon( st->charId, droppedWeap ) ) {
			gitem_t *dropItem = BG_FindItemForWeapon( (weapon_t)droppedWeap );
			if ( dropItem ) {
				gentity_t *dropped;
				G_EnsureItemRegistered( dropItem );
				dropped = Drop_Item( self, dropItem, 0.0f );
				if ( dropped ) {
					if ( droppedWeap == WP_MP40 || droppedWeap == WP_THOMPSON || droppedWeap == WP_STEN ) {
						dropped->count = 16;
					} else if ( droppedWeap == WP_LUGER || droppedWeap == WP_COLT || droppedWeap == WP_SILENCER ) {
						dropped->count = 8;
					}
					if ( st->mapScripted ) {
						dropped->nextthink = 0;
					}
				}
				self->s.weapon = WP_NONE;
			}
		}

		/* Corpse discovery is perception-driven, including observers who only
		 * encounter the body later; it must not notify through nosight here. */

		cc = G_RtcwEnsureCharCache( st->charId );
		if ( cc && cc->animScript ) {
			rtcwAnimQuery_t q;
			int legsIdx = -1, torsoIdx = -1, durMs = 0;
			char sndAlias[48];

			G_RtcwAiBuildAnimQuery( self, st, RTCW_ASTATE_COMBAT, RTCW_AMOVE_IDLE, 0, &q );
			q.enemyWeaponMod = mod;
			if ( G_RtcwSelectEventAnim( cc->animScript, &cc->animTable, RTCW_AEVENT_DEATH, &q,
				&legsIdx, &torsoIdx, &durMs, sndAlias, sizeof( sndAlias ) ) ) {
				if ( legsIdx >= 0 ) {
					G_RtcwAiSetLegsAnim( self, st, cc, legsIdx, qtrue, durMs );
					playedDeathAnim = qtrue;
				}
				if ( torsoIdx >= 0 ) {
					G_RtcwAiSetTorsoAnim( self, st, cc, torsoIdx, qtrue, durMs );
					playedDeathAnim = qtrue;
				}
				if ( G_RtcwAiPlaySoundAlias( self, sndAlias ) ) {
					playedDeathSound = qtrue;
				}
			}
		}

		if ( cc ) {
			if ( !playedDeathAnim && cc->numDeaths > 0 ) {
				int dAnim = cc->animDeaths[rand() % cc->numDeaths];
				G_RtcwAiSetBothAnim( self, st, cc, dAnim, qtrue );
			}
			if ( !playedDeathSound ) {
				G_RtcwAiPlayRandomSfx( self, cc->sfxDeath, cc->numSfxDeath );
			}
		}
	}

	if ( attacker && attacker->client ) {
		killerName = attacker->client->pers.netname;
	} else if ( attacker && attacker->s.eType == ET_AI_CHARACTER ) {
		const rtcwAiCharDef_t *atkDef = BG_RtcwGetAiCharDef( attacker->s.modelindex );
		if ( atkDef ) {
			killerName = atkDef->displayName;
		}
	}

	trap_SendServerCommand( -1, va( "print \"%s killed %s\n\"",
		killerName, def ? def->displayName : self->classname ) );

	trap_LinkEntity( self );
}

/*
==================
G_RtcwZombieSpiritThink & G_RtcwFireZombieSpirit

Ghostly homing skull projectile launched by RTCW Zombies at medium range.
==================
*/
static void G_RtcwZombieSpiritThink( gentity_t *bolt ) {
	vec3_t curOrg, nextOrg, curDir;
	trace_t tr;
	float speed = 320.0f;
	float dt = 0.05f;

	if ( level.time >= bolt->timestamp ) {
		G_FreeEntity( bolt );
		return;
	}

	VectorCopy( bolt->r.currentOrigin, curOrg );
	VectorCopy( bolt->movedir, curDir );

	if ( bolt->enemy && bolt->enemy->inuse && bolt->enemy->health > 0 && !( bolt->enemy->flags & FL_NOTARGET ) ) {
		vec3_t targPos, wantDir;
		VectorCopy( bolt->enemy->r.currentOrigin, targPos );
		targPos[2] += 18.0f;
		VectorSubtract( targPos, curOrg, wantDir );
		if ( VectorNormalize( wantDir ) > 1.0f ) {
			VectorMA( curDir, 0.16f, wantDir, curDir );
			VectorNormalize( curDir );
			VectorCopy( curDir, bolt->movedir );
		}
	}

	VectorMA( curOrg, speed * dt, curDir, nextOrg );
	trap_Trace( &tr, curOrg, bolt->r.mins, bolt->r.maxs, nextOrg, bolt->r.ownerNum, MASK_SHOT );

	if ( tr.fraction < 1.0f ) {
		gentity_t *hit = &g_entities[tr.entityNum];
		gentity_t *owner = ( bolt->r.ownerNum >= 0 && bolt->r.ownerNum < MAX_GENTITIES )
			? &g_entities[bolt->r.ownerNum] : bolt;
		if ( hit->takedamage && hit != owner ) {
			G_Damage( hit, bolt, owner, curDir, tr.endpos, 18, 0, MOD_ZOMBIE_SPIRIT );
		}
		G_FreeEntity( bolt );
		return;
	}

	VectorCopy( nextOrg, bolt->r.currentOrigin );
	VectorCopy( nextOrg, bolt->s.origin );
	bolt->s.pos.trType = TR_LINEAR;
	bolt->s.pos.trTime = level.time;
	VectorCopy( nextOrg, bolt->s.pos.trBase );
	VectorScale( curDir, speed, bolt->s.pos.trDelta );
	vectoangles( curDir, bolt->s.angles );
	VectorCopy( bolt->s.angles, bolt->s.apos.trBase );
	trap_LinkEntity( bolt );

	bolt->nextthink = level.time + 50;
}

static void G_RtcwFireZombieSpirit( gentity_t *zombie, gentity_t *target, const svRtcwCharCache_t *cc ) {
	gentity_t *bolt;
	vec3_t start, targPos, dir;

	if ( !cc || !cc->modelSpiritSkull || !target ) {
		return;
	}

	VectorCopy( zombie->r.currentOrigin, start );
	start[2] += 30.0f;
	VectorCopy( target->r.currentOrigin, targPos );
	targPos[2] += 18.0f;
	VectorSubtract( targPos, start, dir );
	if ( VectorNormalize( dir ) < 0.1f ) {
		AngleVectors( zombie->r.currentAngles, dir, NULL, NULL );
	}
	VectorMA( start, 24.0f, dir, start );

	bolt = G_Spawn();
	bolt->classname = "zombie_spirit_skull";
	bolt->s.eType = ET_GENERAL;
	bolt->s.generic1 = RTCW_ZOMBIE_SPIRIT_MARKER;
	bolt->s.modelindex = cc->modelSpiritSkull;
	bolt->s.loopSound = cc->sfxSpiritLoop;
	bolt->r.ownerNum = zombie->s.number;
	bolt->parent = zombie;
	bolt->enemy = target;
	VectorSet( bolt->r.mins, -6.0f, -6.0f, -6.0f );
	VectorSet( bolt->r.maxs, 6.0f, 6.0f, 6.0f );
	VectorCopy( dir, bolt->movedir );
	VectorCopy( start, bolt->r.currentOrigin );
	VectorCopy( start, bolt->s.origin );
	bolt->s.pos.trType = TR_LINEAR;
	bolt->s.pos.trTime = level.time;
	VectorCopy( start, bolt->s.pos.trBase );
	VectorScale( dir, 320.0f, bolt->s.pos.trDelta );
	vectoangles( dir, bolt->s.angles );
	VectorCopy( bolt->s.angles, bolt->s.apos.trBase );
	bolt->timestamp = level.time + 4200;
	bolt->think = G_RtcwZombieSpiritThink;
	bolt->nextthink = level.time + 50;
	trap_LinkEntity( bolt );
}

/*
==================
G_RtcwAiCheckGround, G_RtcwAiRawSlideMove, G_RtcwAiStepSlideMove
==================
*/
static qboolean G_RtcwAiCheckGround( gentity_t *ent, svRtcwAiState_t *st ) {
	vec3_t down;
	trace_t tr;

	if ( st->velocity[2] > 140.0f ) {
		ent->s.groundEntityNum = ENTITYNUM_NONE;
		return qfalse;
	}

	VectorCopy( ent->r.currentOrigin, down );
	down[2] -= 0.75f;
	trap_Trace( &tr, ent->r.currentOrigin, ent->r.mins, ent->r.maxs, down, ent->s.number, ent->clipmask );

	if ( tr.fraction == 1.0f || ( !tr.allsolid && tr.plane.normal[2] < RTCW_AI_MIN_WALK_NORMAL ) ) {
		ent->s.groundEntityNum = ENTITYNUM_NONE;
		return qfalse;
	}

	ent->s.groundEntityNum = tr.entityNum;
	if ( st->velocity[2] < 0.0f ) {
		st->velocity[2] = 0.0f;
	}
	return qtrue;
}

static qboolean G_RtcwAiRawSlideMove( gentity_t *ent, vec3_t origin, vec3_t velocity, float dt ) {
	vec3_t planes[RTCW_AI_MAX_CLIP_PLANES];
	int numplanes = 0;
	float timeLeft = dt;
	int bumpcount;
	qboolean hitHorizontalWall = qfalse;

	for ( bumpcount = 0; bumpcount < 4; bumpcount++ ) {
		vec3_t end;
		trace_t tr;
		int i, j;

		if ( VectorLengthSquared( velocity ) < 0.01f ) {
			break;
		}

		VectorMA( origin, timeLeft, velocity, end );
		trap_Trace( &tr, origin, ent->r.mins, ent->r.maxs, end, ent->s.number, ent->clipmask );

		if ( tr.allsolid ) {
			velocity[2] = 0.0f;
			return qfalse;
		}

		if ( tr.fraction > 0.0f ) {
			VectorCopy( tr.endpos, origin );
		}
		if ( tr.fraction == 1.0f ) {
			break;
		}

		if ( tr.plane.normal[2] < RTCW_AI_MIN_WALK_NORMAL ) {
			hitHorizontalWall = qtrue;
		}

		timeLeft -= timeLeft * tr.fraction;
		if ( numplanes >= RTCW_AI_MAX_CLIP_PLANES ) {
			VectorClear( velocity );
			return qfalse;
		}

		for ( i = 0; i < numplanes; i++ ) {
			if ( DotProduct( tr.plane.normal, planes[i] ) > 0.99f ) {
				VectorAdd( tr.plane.normal, velocity, velocity );
				break;
			}
		}
		if ( i < numplanes ) {
			continue;
		}
		VectorCopy( tr.plane.normal, planes[numplanes] );
		numplanes++;

		for ( i = 0; i < numplanes; i++ ) {
			float into = DotProduct( velocity, planes[i] );
			vec3_t clipVel;

			if ( into >= 0.1f ) {
				continue;
			}
			VectorMA( velocity, -into * 1.001f, planes[i], clipVel );

			for ( j = 0; j < numplanes; j++ ) {
				if ( j == i ) {
					continue;
				}
				if ( DotProduct( clipVel, planes[j] ) < 0.0f ) {
					vec3_t dir;
					float d;
					CrossProduct( planes[i], planes[j], dir );
					VectorNormalize( dir );
					d = DotProduct( dir, velocity );
					VectorScale( dir, d, clipVel );
				}
			}
			VectorCopy( clipVel, velocity );
			break;
		}
	}

	return !hitHorizontalWall;
}

static qboolean G_RtcwAiStepSlideMove( gentity_t *ent, svRtcwAiState_t *st, float dt ) {
	qboolean onGround;
	vec3_t startOrg, startVel;
	vec3_t flatOrg, flatVel;
	qboolean cleanMove;

	onGround = G_RtcwAiCheckGround( ent, st );

	if ( !onGround && !( st->navFlags & RTCW_NAV_NO_GRAVITY ) ) {
		st->velocity[2] -= g_gravity.value * dt;
	} else if ( st->brainState == AI_BRAIN_DEAD || level.time < st->knockbackEndTime ) {
		float drop = 6.0f * dt;
		float scale = ( drop < 1.0f ) ? ( 1.0f - drop ) : 0.0f;
		st->velocity[0] *= scale;
		st->velocity[1] *= scale;
	}

	VectorCopy( ent->r.currentOrigin, startOrg );
	VectorCopy( st->velocity, startVel );

	VectorCopy( startOrg, flatOrg );
	VectorCopy( startVel, flatVel );
	cleanMove = G_RtcwAiRawSlideMove( ent, flatOrg, flatVel, dt );

	if ( !cleanMove && !( st->navFlags & RTCW_NAV_NO_STEP )
		&& ( onGround || st->velocity[2] < 120.0f ) ) {
		vec3_t upEnd, stepOrg, stepVel, downEnd;
		trace_t tr;

		VectorCopy( startOrg, upEnd );
		upEnd[2] += RTCW_AI_STEPSIZE;
		trap_Trace( &tr, startOrg, ent->r.mins, ent->r.maxs, upEnd, ent->s.number, ent->clipmask );
		if ( !tr.allsolid ) {
			float stepUpDist = tr.endpos[2] - startOrg[2];
			if ( stepUpDist > 1.0f ) {
				VectorCopy( tr.endpos, stepOrg );
				VectorCopy( startVel, stepVel );
				G_RtcwAiRawSlideMove( ent, stepOrg, stepVel, dt );

				VectorCopy( stepOrg, downEnd );
				downEnd[2] -= stepUpDist + 2.0f;
				trap_Trace( &tr, stepOrg, ent->r.mins, ent->r.maxs, downEnd, ent->s.number, ent->clipmask );
				if ( !tr.allsolid ) {
					VectorCopy( tr.endpos, stepOrg );
				}

				if ( DistanceSquared( startOrg, stepOrg ) > DistanceSquared( startOrg, flatOrg ) + 1.0f ) {
					VectorCopy( stepOrg, flatOrg );
					VectorCopy( stepVel, flatVel );
					cleanMove = qtrue;
				}
			}
		}
	}

	if ( onGround && st->velocity[2] <= 0.0f && !( st->navFlags & RTCW_NAV_NO_STEP ) ) {
		vec3_t downEnd;
		trace_t tr;

		VectorCopy( flatOrg, downEnd );
		downEnd[2] -= RTCW_AI_STEPSIZE;
		trap_Trace( &tr, flatOrg, ent->r.mins, ent->r.maxs, downEnd, ent->s.number, ent->clipmask );
		if ( tr.fraction > 0.0f && tr.fraction < 1.0f && !tr.allsolid && tr.plane.normal[2] >= RTCW_AI_MIN_WALK_NORMAL ) {
			VectorCopy( tr.endpos, flatOrg );
			ent->s.groundEntityNum = tr.entityNum;
		}
	}

	VectorCopy( flatOrg, ent->r.currentOrigin );
	VectorCopy( flatVel, st->velocity );
	G_RtcwAiCheckGround( ent, st );

	VectorCopy( ent->r.currentOrigin, ent->s.origin );
	VectorCopy( ent->r.currentOrigin, ent->s.pos.trBase );
	ent->s.pos.trType = TR_INTERPOLATE;
	ent->s.pos.trTime = level.time;
	VectorClear( ent->s.pos.trDelta );

	VectorCopy( ent->r.currentAngles, ent->s.angles );
	VectorCopy( ent->r.currentAngles, ent->s.apos.trBase );
	ent->s.apos.trType = TR_INTERPOLATE;
	ent->s.apos.trTime = level.time;
	VectorClear( ent->s.apos.trDelta );

	trap_LinkEntity( ent );
	return cleanMove;
}

static void G_RtcwAiTurnTowardYaw( gentity_t *ent, float idealYaw, float yawSpeed, float dt ) {
	float curYaw = ent->r.currentAngles[YAW];
	float delta = AngleNormalize180( idealYaw - curYaw );
	float maxStep = yawSpeed * dt;

	if ( delta > maxStep ) {
		delta = maxStep;
	} else if ( delta < -maxStep ) {
		delta = -maxStep;
	}
	ent->r.currentAngles[YAW] = AngleNormalize360( curYaw + delta );
}

static gentity_t *G_RtcwFindLeaderPlayer( const gentity_t *aiEnt, const svRtcwAiState_t *st ) {
	int i;
	gentity_t *best = NULL;
	float bestDist = 1e9f;

	/* Prefer the exact player who invoked /spawn_friend */
	if ( st && st->leaderEntNum >= 0 && st->leaderEntNum < level.maxclients ) {
		gentity_t *owner = &g_entities[st->leaderEntNum];
		if ( owner->inuse && owner->client && owner->health > 0
			&& owner->client->sess.sessionTeam != TEAM_SPECTATOR ) {
			return owner;
		}
	}

	for ( i = 0; i < level.maxclients; i++ ) {
		gentity_t *cl = &g_entities[i];
		float d;

		if ( !cl->inuse || !cl->client || cl == aiEnt ) {
			continue;
		}
		if ( cl->r.svFlags & SVF_BOT ) {
			continue;
		}
		if ( cl->health <= 0 || cl->client->sess.sessionTeam == TEAM_SPECTATOR ) {
			continue;
		}
		d = Distance( aiEnt->r.currentOrigin, cl->r.currentOrigin );
		if ( d < bestDist ) {
			bestDist = d;
			best = cl;
		}
	}
	return best;
}

static qboolean G_RtcwAiSetCrouchHull( gentity_t *ent, const rtcwAiCharDef_t *def, qboolean crouch );
static float G_RtcwAiGetActiveWalkSpeed( const svRtcwAiState_t *st, const rtcwAiCharDef_t *def,
	const svRtcwCharCache_t *cc );

/* Explicit marker routing is a successful direct steering result, separate
 * from a cached AAS reachability. Cast goals and combat still use AAS. */
#define RTCW_ROUTE_EXPLICIT 2
#define RTCW_ROUTE_LOCAL 3

/* RTCW's AIFunc_ChaseGoal predicts a direct move before asking AAS. Authored
 * doors can have a deliberate gap in the compiled graph. Validate short,
 * supported ground paths with the actual hull, retaining AAS for detours and
 * special traversal. BODY is transient; the real mover still collides with it. */
#define RTCW_AI_LOCAL_DISTANCE 512.0f
#define RTCW_AI_LOCAL_SEGMENT 16.0f
#define RTCW_AI_LOCAL_DROP 48.0f

static qboolean G_RtcwAiLocalHazard( gentity_t *ent, const vec3_t start, const vec3_t end ) {
	vec3_t mins, maxs;
	int touch[64], count, i;
	trace_t tr;

	/* Contents traces include liquid brushes even when their volume is thinner
	 * than a probe segment. Trigger hazards are not in the solid clip mask. */
	trap_Trace( &tr, start, ent->r.mins, ent->r.maxs, end, ent->s.number, MASK_WATER );
	if ( tr.startsolid || tr.allsolid || tr.fraction < 1.0f ) return qtrue;
	for ( i = 0; i < 3; i++ ) {
		mins[i] = ( start[i] < end[i] ? start[i] : end[i] ) + ent->r.mins[i];
		maxs[i] = ( start[i] > end[i] ? start[i] : end[i] ) + ent->r.maxs[i];
	}
	count = trap_EntitiesInBox( mins, maxs, touch, ARRAY_LEN( touch ) );
	if ( count == ARRAY_LEN( touch ) ) return qtrue;
	for ( i = 0; i < count; i++ ) {
		gentity_t *hit = &g_entities[touch[i]];
		if ( !hit->inuse || !hit->touch || !hit->classname ) continue;
		if ( ( ( !Q_stricmp( hit->classname, "trigger_hurt" ) && hit->damage > 0 )
			|| !Q_stricmp( hit->classname, "trigger_push" ) )
			&& trap_EntityContact( mins, maxs, hit ) ) return qtrue;
	}
	return qfalse;
}

static qboolean G_RtcwAiLocalFloor( gentity_t *ent, const vec3_t origin,
	float drop, vec3_t floor ) {
	vec3_t down;
	trace_t tr;

	VectorCopy( origin, down );
	down[2] -= drop;
	trap_Trace( &tr, origin, ent->r.mins, ent->r.maxs, down,
		ent->s.number, ent->clipmask & ~CONTENTS_BODY );
	if ( tr.startsolid || tr.allsolid || tr.fraction == 1.0f
		|| tr.plane.normal[2] < RTCW_AI_MIN_WALK_NORMAL ) return qfalse;
	VectorCopy( tr.endpos, floor );
	return !G_RtcwAiLocalHazard( ent, origin, floor );
}

/* A closed door is only a local approach goal when an authored AI trigger can
 * open its team. Never activate it during prediction or trace through it. */
static qboolean G_RtcwAiLocalDoor( gentity_t *ent, int entityNum, const vec3_t approach ) {
	gentity_t *door, *master, *part, *trigger = NULL;
	vec3_t mins, maxs;
	int i;

	if ( entityNum < 0 || entityNum >= ENTITYNUM_WORLD ) return qfalse;
	door = &g_entities[entityNum];
	if ( !door->inuse || door->s.eType != ET_MOVER || !door->classname
		|| ( Q_stricmp( door->classname, "func_door" )
			&& Q_stricmp( door->classname, "func_door_rotating" ) ) ) return qfalse;
	master = door->teammaster ? door->teammaster : door;
	if ( door->key > KEY_NONE || master->key > KEY_NONE ) return qfalse;
	/* Match the live AI trigger touch radius. A trigger only on the far side
	 * must not replace a usable AAS detour with an impossible door approach. */
	for ( i = 0; i < 3; i++ ) {
		mins[i] = approach[i] + ent->r.mins[i] - ( i < 2 ? 8.0f : 0.0f );
		maxs[i] = approach[i] + ent->r.maxs[i] + ( i < 2 ? 8.0f : 0.0f );
	}
	while ( ( trigger = G_Find( trigger, FOFS( classname ), "trigger_aidoor" ) ) != NULL ) {
		if ( !trigger->r.linked || !trigger->touch || !trigger->target
			|| !trap_EntityContact( mins, maxs, trigger ) ) continue;
		for ( part = master; part; part = part->teamchain ) {
			if ( part->key <= KEY_NONE && part->targetname
				&& !Q_stricmp( trigger->target, part->targetname ) ) return qtrue;
		}
	}
	return qfalse;
}

/* Authored markers can lie a few units beyond the large hull's clearance.
 * Accept only a supported world-contact point inside the existing precise
 * 8u arrival radius, with an unobstructed point segment to the real marker. */
static qboolean G_RtcwAiLocalArrival( gentity_t *ent, const vec3_t origin,
	const vec3_t contact, const vec3_t goal, vec3_t waypoint ) {
	vec3_t delta, floor, start, end;
	trace_t tr;

	VectorSubtract( goal, contact, delta );
	if ( delta[0] * delta[0] + delta[1] * delta[1] >= 64.0f
		|| fabs( delta[2] ) > RTCW_AI_STEPSIZE
		|| G_RtcwAiLocalHazard( ent, origin, contact )
		|| !G_RtcwAiLocalFloor( ent, contact, 2.0f, floor ) ) return qfalse;
	VectorCopy( floor, start );
	VectorCopy( goal, end );
	start[2] += 12.0f;
	end[2] += 12.0f;
	trap_Trace( &tr, start, NULL, NULL, end, ent->s.number, ent->clipmask & ~CONTENTS_BODY );
	if ( tr.startsolid || tr.allsolid || tr.fraction < 1.0f ) return qfalse;
	VectorCopy( floor, waypoint );
	return qtrue;
}

static qboolean G_RtcwAiLocalMarkerPath( gentity_t *ent, const vec3_t goal, vec3_t waypoint ) {
	vec3_t direction, origin, next, raised, end, floor;
	float distance, travelled;
	int clipmask = ent->clipmask & ~CONTENTS_BODY;
	trace_t tr;

	VectorSubtract( goal, ent->r.currentOrigin, direction );
	if ( fabs( direction[2] ) > 64.0f ) return qfalse;
	direction[2] = 0.0f;
	distance = VectorNormalize( direction );
	if ( distance > RTCW_AI_LOCAL_DISTANCE ) return qfalse;
	/* Start on a real floor; airborne launch/leap control stays with physics. */
	VectorCopy( ent->r.currentOrigin, origin );
	origin[2] += 0.25f;
	if ( !G_RtcwAiLocalFloor( ent, origin, 2.0f, floor ) ) return qfalse;
	VectorCopy( floor, origin );
	for ( travelled = 0.0f; travelled < distance; travelled += RTCW_AI_LOCAL_SEGMENT ) {
		float step = distance - travelled;
		qboolean stepped = qfalse;
		if ( step > RTCW_AI_LOCAL_SEGMENT ) step = RTCW_AI_LOCAL_SEGMENT;
		VectorMA( origin, step, direction, next );
		trap_Trace( &tr, origin, ent->r.mins, ent->r.maxs, next, ent->s.number, clipmask );
		if ( tr.startsolid || tr.allsolid ) return qfalse;
		if ( tr.fraction < 1.0f ) {
			if ( tr.entityNum == ENTITYNUM_WORLD
				&& G_RtcwAiLocalArrival( ent, origin, tr.endpos, goal, waypoint ) ) return qtrue;
			/* Stop at the last validated floor on this side. Normal trigger
			 * touches open the door, and the next query validates crossing. */
			if ( G_RtcwAiLocalDoor( ent, tr.entityNum, origin ) ) {
				VectorCopy( origin, waypoint );
				return qtrue;
			}
			VectorCopy( origin, raised );
			raised[2] += RTCW_AI_STEPSIZE;
			trap_Trace( &tr, origin, ent->r.mins, ent->r.maxs, raised, ent->s.number, clipmask );
			if ( tr.startsolid || tr.allsolid || tr.fraction < 1.0f
				|| G_RtcwAiLocalHazard( ent, origin, raised ) ) return qfalse;
			VectorCopy( next, end );
			end[2] = raised[2];
			trap_Trace( &tr, raised, ent->r.mins, ent->r.maxs, end, ent->s.number, clipmask );
			if ( tr.startsolid || tr.allsolid || tr.fraction < 1.0f
				|| G_RtcwAiLocalHazard( ent, raised, end ) ) return qfalse;
			VectorCopy( end, next );
			stepped = qtrue;
		} else if ( G_RtcwAiLocalHazard( ent, origin, next ) ) {
			return qfalse;
		}
		/* Horizontal first, then down: tracing diagonally to a lower marker
		 * incorrectly hits the bench that supports the actor's starting feet. */
		if ( !G_RtcwAiLocalFloor( ent, next,
			RTCW_AI_LOCAL_DROP + ( stepped ? RTCW_AI_STEPSIZE : 0.0f ), floor )
			|| fabs( floor[2] - ent->r.currentOrigin[2] ) > 64.0f ) return qfalse;
		VectorCopy( floor, origin );
	}
	if ( fabs( origin[2] - goal[2] ) > RTCW_AI_STEPSIZE ) return qfalse;
	VectorCopy( goal, waypoint );
	return qtrue;
}

/* A body detour must reach its whole candidate, not merely a door approach.
 * Unlike long-range route selection, these short moves include other bodies. */
static qboolean G_RtcwAiCrowdStepClear( gentity_t *ent, const vec3_t goal ) {
	vec3_t waypoint;
	trace_t tr;

	trap_Trace( &tr, ent->r.currentOrigin, ent->r.mins, ent->r.maxs, goal,
		ent->s.number, ent->clipmask );
	if ( tr.startsolid || tr.allsolid || tr.fraction < 1.0f ) return qfalse;
	return G_RtcwAiLocalMarkerPath( ent, goal, waypoint ) && DistanceSquared( waypoint, goal ) < 1.0f;
}

/* AICast_ProcessTouch/GetAvoid asks idle cast to clear a passing actor's path.
 * Keep this cooperation temporary and never override a script, attack or mount. */
static qboolean G_RtcwAiCanYield( gentity_t *ent, svRtcwAiState_t *st ) {
	return st->active && !st->noAvoid && !st->inspectBodyEntPlusOne
		&& ent->health > 0 && !( ent->s.eFlags & EF_DEAD )
		&& st->brainState == AI_BRAIN_RELAXED && st->action == AI_ACT_NONE
		&& ent->scriptStatus.scriptEventIndex < 0 && st->scriptGoalEnt < 0
		&& st->scriptFollowEnt < 0 && !st->scriptAnimForever && !st->scriptWaitForever
		&& level.time >= st->scriptAnimEndTime && level.time >= st->scriptWaitEndTime && st->mountedGunEnt < 0
		&& level.time >= st->knockbackEndTime && ent->s.groundEntityNum != ENTITYNUM_NONE;
}

static qboolean G_RtcwAiRequestYield( gentity_t *ent, gentity_t *blocker, const vec3_t direction ) {
	static const float offsets[] = { 16.0f, 32.0f, 48.0f, 64.0f, 96.0f };
	svRtcwAiState_t *other = &s_svAiStates[blocker->s.number];
	vec3_t right, candidate, delta;
	float clearance;
	int i, side;

	if ( blocker->s.eType != ET_AI_CHARACTER || !G_RtcwAiCanYield( blocker, other ) ) return qfalse;
	if ( other->crowdYieldUntil > level.time ) return qtrue;
	if ( level.time < other->crowdNextTime ) return qfalse;
	other->crowdNextTime = level.time + 500;
	VectorSet( right, direction[1], -direction[0], 0.0f );
	clearance = (float)fabs( right[0] ) * ( ent->r.maxs[0] + blocker->r.maxs[0] )
		+ (float)fabs( right[1] ) * ( ent->r.maxs[1] + blocker->r.maxs[1] ) + 4.0f;
	for ( i = 0; i < ARRAY_LEN( offsets ); i++ ) {
		for ( side = -1; side <= 1; side += 2 ) {
			VectorMA( blocker->r.currentOrigin, side * offsets[i], right, candidate );
			VectorSubtract( candidate, ent->r.currentOrigin, delta );
			if ( fabs( DotProduct( delta, right ) ) < clearance
				|| !G_RtcwAiCrowdStepClear( blocker, candidate ) ) continue;
			VectorCopy( candidate, other->crowdYieldGoal );
			other->crowdYieldUntil = level.time + 3000;
			other->crowdNextTime = level.time + 200;
			if ( trap_Cvar_VariableIntegerValue( "g_debugAAS" ) ) {
				G_Printf( "RTCW crowd %s yields for %s to %.0f %.0f %.0f\n",
					blocker->aiName ? blocker->aiName : blocker->classname,
					ent->aiName ? ent->aiName : ent->classname, candidate[0], candidate[1], candidate[2] );
			}
			return qtrue;
		}
	}
	return qfalse;
}

static void G_RtcwAiAvoidMarkerBodies( gentity_t *ent, svRtcwAiState_t *st,
	vec3_t direction, float *distance ) {
	static const float forwards[] = { 0.0f, 0.707107f };
	static const float lengths[] = { 48.0f, 96.0f };
	vec3_t end, right, candidate, dir;
	trace_t tr;
	int i, j, side;

	if ( st->noAvoid || st->nav.phase ) {
		st->crowdAvoidUntil = 0;
		return;
	}

	if ( st->crowdAvoidUntil > level.time ) {
		VectorSubtract( st->crowdAvoidGoal, ent->r.currentOrigin, dir );
		dir[2] = 0.0f;
		if ( VectorLengthSquared( dir ) > 16.0f ) {
			trap_Trace( &tr, ent->r.currentOrigin, ent->r.mins, ent->r.maxs,
				st->crowdAvoidGoal, ent->s.number, ent->clipmask );
			if ( !tr.startsolid && !tr.allsolid && tr.fraction == 1.0f
				&& ( level.time < st->crowdNextTime || G_RtcwAiCrowdStepClear( ent, st->crowdAvoidGoal ) ) ) {
				if ( level.time >= st->crowdNextTime ) st->crowdNextTime = level.time + 200;
				VectorCopy( dir, direction );
				*distance = VectorNormalize( direction );
				return;
			}
		}
		st->crowdAvoidUntil = 0;
	}
	if ( *distance < 1.0f || level.time < st->crowdNextTime ) return;
	st->crowdNextTime = level.time + 200;
	VectorMA( ent->r.currentOrigin, *distance < 96.0f ? *distance : 96.0f, direction, end );
	trap_Trace( &tr, ent->r.currentOrigin, ent->r.mins, ent->r.maxs, end,
		ent->s.number, ent->clipmask );
	if ( tr.fraction == 1.0f || tr.entityNum < 0 || tr.entityNum >= ENTITYNUM_WORLD
		|| !( g_entities[tr.entityNum].r.contents & CONTENTS_BODY ) ) return;
	if ( G_RtcwAiRequestYield( ent, &g_entities[tr.entityNum], direction ) ) return;
	VectorSet( right, direction[1], -direction[0], 0.0f );
	for ( i = 0; i < ARRAY_LEN( lengths ); i++ ) {
		for ( j = 0; j < ARRAY_LEN( forwards ); j++ ) {
			for ( side = -1; side <= 1; side += 2 ) {
				VectorScale( direction, forwards[j], dir );
				VectorMA( dir, side * ( j ? 0.707107f : 1.0f ), right, dir );
				VectorMA( ent->r.currentOrigin, lengths[i], dir, candidate );
				if ( !G_RtcwAiCrowdStepClear( ent, candidate ) ) continue;
				VectorCopy( candidate, st->crowdAvoidGoal );
				st->crowdAvoidUntil = level.time + 1600;
				if ( trap_Cvar_VariableIntegerValue( "g_debugAAS" ) ) {
					G_Printf( "RTCW crowd %s detours to %.0f %.0f %.0f\n",
						ent->aiName ? ent->aiName : ent->classname, candidate[0], candidate[1], candidate[2] );
				}
				VectorCopy( dir, direction );
				*distance = lengths[i];
				return;
			}
		}
	}
}

/* AAS supplies only the next steering point: gravity, steps, doors and entity
 * collisions remain owned by the shared actor physics. An unavailable hull
 * keeps the scriptless fallback; a known but unreachable goal must wait. */
static int G_RtcwAiRouteDirection( gentity_t *ent, svRtcwAiState_t *st,
	vec3_t goal, vec3_t direction, float *distance, const gentity_t *goalEnt ) {
	vec3_t delta;
	qboolean refresh;
	qboolean marker = goalEnt && goalEnt->classname && !Q_stricmp( goalEnt->classname, "ai_marker" );

	st->routeUsedTime = level.time;
	st->routeExplicit = st->explicitRouting && marker;

	/* iortcw's AIFL_EXPLICIT_ROUTING applies only to authored ai_markers.
	 * The shared step-slide mover still enforces all physical collision. */
	if ( st->explicitRouting && goalEnt && goalEnt->classname
		&& !Q_stricmp( goalEnt->classname, "ai_marker" ) ) {
		VectorSubtract( goal, ent->r.currentOrigin, direction );
		direction[2] = 0.0f;
		*distance = VectorNormalize( direction );
		st->routeCrouchTime = 0;
		G_RtcwNavReset( &st->nav );
		return RTCW_ROUTE_EXPLICIT;
	}

	VectorSubtract( goal, st->routeGoal, delta );
	refresh = level.time >= st->routeNextTime || VectorLengthSquared( delta ) > 256.0f
		|| marker != st->routeMarker
		|| !VectorCompare( ent->r.mins, st->routeMins )
		|| !VectorCompare( ent->r.maxs, st->routeMaxs );
	VectorSubtract( ent->r.currentOrigin, st->routeOrigin, delta );
	if ( VectorLengthSquared( delta ) > 4096.0f ) refresh = qtrue;
	if ( st->routeValid && !st->routeLocal ) {
		VectorSubtract( st->route.waypoint, ent->r.currentOrigin, delta );
		if ( VectorLengthSquared( delta ) < 256.0f ) refresh = qtrue;
	}
	if ( refresh ) {
		int debugKey;
		const rtcwAiCharDef_t *def = BG_RtcwGetAiCharDef( st->charId );
		Com_Memset( &st->route, 0, sizeof( st->route ) );
		st->route.world = -1;
		st->routeMarker = marker;
		/* Do not validate a temporary AAS crouch then stand into its ceiling. */
		st->routeLocal = marker && def
			&& ent->r.maxs[2] >= def->maxs[2] - ( st->scriptGoalCrouch || st->scriptMoveMode == 2 ? 16.0f : 0.0f )
			&& G_RtcwAiLocalMarkerPath( ent, goal, st->route.waypoint );
		/* Special reaches are executed by the collision-checked traversal
		 * controller; the ordinary Quake III bot mover remains independent. */
		st->routeValid = st->routeLocal || trap_AAS_ActorRoute( -1, ent->r.currentOrigin, goal,
			ent->r.mins, ent->r.maxs, G_RtcwNavTravelFlags(), &st->route );
		st->routeNextTime = level.time + ( st->routeValid ? 200 : 500 );
		VectorCopy( goal, st->routeGoal );
		VectorCopy( ent->r.currentOrigin, st->routeOrigin );
		VectorCopy( ent->r.mins, st->routeMins );
		VectorCopy( ent->r.maxs, st->routeMaxs );
		debugKey = ( st->route.world + 2 ) ^ ( st->route.startArea * 3 )
			^ ( st->route.goalArea * 7 ) ^ ( st->route.reachability * 11 )
			^ ( st->route.presenceType << 24 ) ^ ( st->routeValid << 28 ) ^ ( st->routeLocal << 29 );
		if ( level.time >= st->routeDebugTime && debugKey != st->routeDebugKey
			&& trap_Cvar_VariableIntegerValue( "g_debugAAS" ) ) {
			G_Printf( "RTCW AAS %s: world %d area %d -> %d reach %d type %d time %d status %d presence %d crouchZ %.0f at %.0f %.0f %.0f local %d\n",
				ent->aiName ? ent->aiName : ent->classname, st->route.world, st->route.startArea,
				st->route.goalArea, st->route.reachability, st->route.travelType, st->route.travelTime,
				st->routeValid, st->route.presenceType, st->route.crouchMaxZ,
				ent->r.currentOrigin[0], ent->r.currentOrigin[1], ent->r.currentOrigin[2], st->routeLocal );
			st->routeDebugKey = debugKey;
			st->routeDebugTime = level.time + 1000;
		}
	}
	if ( st->route.world < 0 && !st->routeLocal ) return -1;
	if ( !st->routeValid ) {
		VectorClear( direction );
		*distance = 0.0f;
		return 0;
	}
	VectorSubtract( st->route.waypoint, ent->r.currentOrigin, direction );
	direction[2] = 0.0f;
	*distance = VectorNormalize( direction );
	if ( st->routeLocal ) {
		st->routeCrouchTime = 0;
	} else if ( st->route.presenceType == PRESENCE_CROUCH ) {
		st->routeCrouchTime = level.time;
	}
	return st->routeLocal ? RTCW_ROUTE_LOCAL : 1;
}

/* Distance alone can report arrival through a wall or on another floor. Keep
 * the original fallback on maps without navigation, and test the final short
 * segment against world/door solids on maps with compatible AAS. */
static qboolean G_RtcwAiNearbyGoalClear( gentity_t *ent, svRtcwAiState_t *st,
	vec3_t goal, const gentity_t *goalEnt ) {
	vec3_t direction, start, end;
	float distance;
	int routeStatus = G_RtcwAiRouteDirection( ent, st, goal, direction, &distance, goalEnt );
	trace_t tr;

	if ( routeStatus < 0 ) return qtrue;
	if ( !routeStatus ) return qfalse;
	VectorCopy( ent->r.currentOrigin, start );
	VectorCopy( goal, end );
	start[2] += 12.0f;
	end[2] += 12.0f;
	trap_Trace( &tr, start, NULL, NULL, end, ent->s.number, ent->clipmask & ~CONTENTS_BODY );
	return !tr.startsolid && !tr.allsolid && tr.fraction == 1.0f;
}

/* Called only for ordinary pursuit, after its existing speed/animation choice.
 * Attack lunges, leaps, tactical strafes and knockback retain their own motion. */
static void G_RtcwAiRouteChase( gentity_t *ent, svRtcwAiState_t *st,
	const rtcwAiCharDef_t *def, const svRtcwCharCache_t *cc, vec3_t goal, float dt ) {
	vec3_t direction;
	float distance, speed;
	int routeStatus = G_RtcwAiRouteDirection( ent, st, goal, direction, &distance, NULL );
	qboolean crouch;

	if ( routeStatus < 0 ) return;
	speed = (float)sqrt( st->velocity[0] * st->velocity[0] + st->velocity[1] * st->velocity[1] );
	crouch = G_RtcwAiSetCrouchHull( ent, def, st->routeCrouchTime == level.time );
	if ( crouch ) {
		G_RtcwAiApplyLocomotionAnim( ent, st, cc, st->animState,
			routeStatus ? RTCW_AMOVE_WALKCR : RTCW_AMOVE_IDLECR, 0 );
		speed = G_RtcwAiGetActiveWalkSpeed( st, def, cc );
	} else if ( !routeStatus ) {
		G_RtcwAiApplyLocomotionAnim( ent, st, cc, st->animState, RTCW_AMOVE_IDLE, 0 );
	}
	if ( dt > 0.001f && speed * dt > distance ) speed = distance / dt;
	st->velocity[0] = direction[0] * speed;
	st->velocity[1] = direction[1] * speed;
	if ( routeStatus && distance > 1.0f ) {
		st->idealYaw = vectoyaw( direction );
		/* Ordinary combat already turned toward the enemy this frame. Spend
		 * that same turn budget on the path instead of cancelling both turns. */
		ent->r.currentAngles[YAW] = st->frameStartYaw;
		G_RtcwAiTurnTowardYaw( ent, st->idealYaw, def->yawSpeed, dt );
	}
}

static qboolean G_RtcwRunFriendlyFollowLeader( gentity_t *ent, svRtcwAiState_t *st,
	const rtcwAiCharDef_t *def, const svRtcwCharCache_t *cc, qboolean onGround, float dt )
{
	gentity_t *leader;
	vec3_t toLeader, flatDir, steer, sepVec, right;
	float dist2d, followDist, routeDistance = 0.0f, sepLen, spacing;
	int i, routeStatus;
	qboolean routeDetour, crouch;

	if ( st->scriptFollowEnt >= 0 ) {
		leader = &g_entities[st->scriptFollowEnt];
		if ( !leader->inuse || leader->health <= 0 || ( leader->s.eFlags & EF_DEAD ) ) {
			st->scriptFollowEnt = -1;
			st->scriptFollowNoAttack = qfalse;
			return qfalse;
		}
	} else {
		if ( !st->friendly || st->passive ) {
			return qfalse;
		}
		leader = G_RtcwFindLeaderPlayer( ent, st );
	}
	if ( !leader ) {
		return qfalse;
	}

	spacing = st->scriptFollowEnt >= 0 ? 64.0f : 110.0f;

	VectorSubtract( leader->r.currentOrigin, ent->r.currentOrigin, toLeader );
	VectorSet( flatDir, toLeader[0], toLeader[1], 0.0f );
	dist2d = VectorNormalize( flatDir );
	routeStatus = G_RtcwAiRouteDirection( ent, st, leader->r.currentOrigin, flatDir, &routeDistance, NULL );
	routeDetour = routeStatus >= 0 && ( !routeStatus || fabs( toLeader[2] ) > 48.0f
		|| ( dist2d < spacing + 135.0f && !G_RtcwAiNearbyGoalClear( ent, st, leader->r.currentOrigin, NULL ) ) );
	followDist = routeDetour && dist2d < spacing + 136.0f ? spacing + 136.0f : dist2d;

	/* Lateral separation from fellow friendly squadmates so multiple friends stand side-by-side */
	VectorClear( sepVec );
	for ( i = MAX_CLIENTS; i < level.num_entities; i++ ) {
		gentity_t *other = &g_entities[i];
		vec3_t away;
		float sepDist;

		if ( !other->inuse || other == ent || other->s.eType != ET_AI_CHARACTER || ( other->s.eFlags & EF_DEAD ) ) {
			continue;
		}
		if ( other == leader || G_IsRtcwFriendlyAi( other ) != st->friendly ) {
			continue;
		}
		VectorSubtract( ent->r.currentOrigin, other->r.currentOrigin, away );
		away[2] = 0.0f;
		sepDist = VectorNormalize( away );
		if ( sepDist < 1.0f ) {
			AngleVectors( ent->r.currentAngles, NULL, away, NULL );
			if ( ent->s.number < other->s.number ) {
				VectorNegate( away, away );
			}
			sepDist = 1.0f;
		}
		if ( sepDist < 84.0f ) {
			VectorMA( sepVec, ( 84.0f - sepDist ) / 84.0f, away, sepVec );
		}
	}
	sepLen = VectorLength( sepVec );

	/* Hysteresis so squadmates never jitter between run, walk, and comfortable idle spacing */
	if ( st->followMoveMode == 2 ) {
		if ( followDist < spacing + 75.0f ) {
			st->followMoveMode = ( followDist > spacing + 5.0f ) ? 1 : 0;
		}
	} else if ( st->followMoveMode == 1 ) {
		if ( followDist > spacing + 135.0f ) {
			st->followMoveMode = 2;
		} else if ( followDist < spacing && sepLen < 0.25f ) {
			st->followMoveMode = 0;
		}
	} else {
		if ( followDist > spacing + 135.0f ) {
			st->followMoveMode = 2;
		} else if ( followDist > spacing + 30.0f || sepLen >= 0.35f ) {
			st->followMoveMode = 1;
		}
	}
	if ( !routeStatus ) st->followMoveMode = 0;

	if ( st->followMoveMode == 0 ) {
		if ( dist2d > 24.0f ) {
			st->idealYaw = vectoyaw( flatDir );
			G_RtcwAiTurnTowardYaw( ent, st->idealYaw, def->yawSpeed * 0.85f, dt );
		}
		if ( onGround ) {
			st->velocity[0] = 0.0f;
			st->velocity[1] = 0.0f;
		}
		crouch = G_RtcwAiSetCrouchHull( ent, def, st->routeCrouchTime == level.time );
		if ( crouch ) {
			G_RtcwAiApplyLocomotionAnim( ent, st, cc, RTCW_ASTATE_ALERT, RTCW_AMOVE_IDLECR, 0 );
		} else if ( st->charId == RTCW_AICHAR_LOPER ) {
			G_RtcwAiSetLegsAnim( ent, st, cc, cc->animLegsIdle, qfalse, 0 );
			G_RtcwAiSetTorsoAnim( ent, st, cc, cc->animTorsoStand, qfalse, 0 );
		} else {
			G_RtcwAiApplyLocomotionAnim( ent, st, cc, RTCW_ASTATE_ALERT, RTCW_AMOVE_IDLE, 0 );
		}
		return qtrue;
	}

	if ( followDist > spacing + 5.0f ) {
		VectorCopy( flatDir, steer );
		VectorMA( steer, routeStatus > 0 ? 0.25f : 0.95f, sepVec, steer );
	} else {
		VectorCopy( sepVec, steer );
	}

	if ( routeStatus < 0 && level.time < st->blockedTime ) {
		AngleVectors( ent->r.currentAngles, NULL, right, NULL );
		VectorMA( steer, 0.70f * st->strafeSign, right, steer );
	}
	if ( VectorNormalize( steer ) > 0.1f ) {
		st->idealYaw = vectoyaw( steer );
	}
	G_RtcwAiTurnTowardYaw( ent, st->idealYaw, def->yawSpeed, dt );

	if ( onGround ) {
		float spd = ( st->followMoveMode == 2 ) ? def->runSpeed : ( def->walkSpeed * 1.2f );
		crouch = G_RtcwAiSetCrouchHull( ent, def, st->routeCrouchTime == level.time );
		if ( crouch ) {
			G_RtcwAiApplyLocomotionAnim( ent, st, cc, RTCW_ASTATE_ALERT, RTCW_AMOVE_WALKCR, 0 );
			spd = G_RtcwAiGetActiveWalkSpeed( st, def, cc );
		}
		if ( !routeDetour && st->scriptFollowEnt >= 0 && dt > 0.001f && spd * dt > dist2d - spacing ) {
			spd = ( dist2d > spacing ) ? ( dist2d - spacing ) / dt : 0.0f;
		}
		if ( routeStatus > 0 && dt > 0.001f && spd * dt > routeDistance ) spd = routeDistance / dt;
		st->velocity[0] = steer[0] * spd;
		st->velocity[1] = steer[1] * spd;
		if ( !crouch && st->charId == RTCW_AICHAR_LOPER ) {
			int lAnim = ( st->followMoveMode == 2 && cc->animLegsRun >= 0 ) ? cc->animLegsRun : cc->animLegsWalk;
			G_RtcwAiSetLegsAnim( ent, st, cc, lAnim >= 0 ? lAnim : cc->animLegsRun, qfalse, 0 );
			G_RtcwAiSetTorsoAnim( ent, st, cc, cc->animTorsoMove, qfalse, 0 );
		} else if ( !crouch ) {
			G_RtcwAiApplyLocomotionAnim( ent, st, cc, RTCW_ASTATE_ALERT,
				( st->followMoveMode == 2 ) ? RTCW_AMOVE_RUN : RTCW_AMOVE_WALK, 0 );
		}
	}
	return qtrue;
}

/*
==================
G_RtcwRunZombieBrain

Combat brain for ai_zombie and ai_warzombie:
- First-sight shriek, wolfanim.script shambling/charging (walk_damaged when < 45% HP)
- Multi-swing melee claw / axe strikes (attack1..7)
- Medium-range ghostly Zombie Spirit skull attack (skul2t.mdc)
==================
*/
static void G_RtcwRunZombieBrain( gentity_t *ent, svRtcwAiState_t *st,
	const rtcwAiCharDef_t *def, const svRtcwCharCache_t *cc, float dt )
{
	int foundEnemy;
	gentity_t *enemy = NULL;
	vec3_t toEnemy, flatDir, fwd, right;
	float dist2d = 99999.0f;
	float dist3d = 99999.0f;
	qboolean hasLos = qfalse;
	qboolean onGround = ( ent->s.groundEntityNum != ENTITYNUM_NONE );

	foundEnemy = G_RtcwAiFindBestEnemy( ent, st, 1200.0f );
	if ( foundEnemy >= 0 ) {
		if ( st->brainState == AI_BRAIN_RELAXED ) {
			G_RtcwAiWakeToCombat( ent, st, cc, foundEnemy, qtrue );
		} else {
			st->enemyNum = foundEnemy;
		}
		enemy = &g_entities[foundEnemy];
		ent->s.otherEntityNum = foundEnemy;

		VectorSubtract( enemy->r.currentOrigin, ent->r.currentOrigin, toEnemy );
		dist3d = VectorLength( toEnemy );
		VectorSet( flatDir, toEnemy[0], toEnemy[1], 0.0f );
		dist2d = VectorNormalize( flatDir );
		if ( dist2d > 1.0f ) {
			st->idealYaw = vectoyaw( flatDir );
		}
		hasLos = G_RtcwAiHasLineOfSight( ent, enemy );
	} else {
		ent->s.otherEntityNum = ENTITYNUM_NONE;
	}

	if ( st->action == AI_ACT_MELEE_STRIKE ) {
		if ( onGround ) {
			st->velocity[0] *= 0.65f;
			st->velocity[1] *= 0.65f;
		}
		if ( enemy ) {
			G_RtcwAiTurnTowardYaw( ent, st->idealYaw, def->yawSpeed * 1.25f, dt );
		}
		if ( !st->actionHitDone && level.time >= st->actionStartTime + st->actionHitDelayMs ) {
			st->actionHitDone = qtrue;
			if ( enemy && dist3d <= 104.0f ) {
				AngleVectors( ent->r.currentAngles, fwd, NULL, NULL );
				if ( DotProduct( fwd, flatDir ) > 0.35f ) {
					G_Damage( enemy, ent, ent, flatDir, ent->r.currentOrigin,
						st->actionDamage, 0, st->actionMod );
				}
			}
		}
		if ( level.time >= st->actionEndTime ) {
			st->action = AI_ACT_NONE;
			st->nextMeleeTime = level.time + 280;
		}
		return;
	}

	if ( st->action == AI_ACT_ZOMBIE_SPIRIT ) {
		if ( onGround ) {
			st->velocity[0] = 0.0f;
			st->velocity[1] = 0.0f;
		}
		if ( enemy ) {
			G_RtcwAiTurnTowardYaw( ent, st->idealYaw, def->yawSpeed, dt );
		}
		if ( !st->actionHitDone && level.time >= st->actionStartTime + 350 ) {
			st->actionHitDone = qtrue;
			if ( enemy && hasLos ) {
				G_RtcwFireZombieSpirit( ent, enemy, cc );
			}
		}
		if ( level.time >= st->actionEndTime ) {
			st->action = AI_ACT_NONE;
			st->nextSpecialTime = level.time + 4200;
		}
		return;
	}

	if ( !enemy ) {
		if ( G_RtcwRunFriendlyFollowLeader( ent, st, def, cc, onGround, dt ) ) {
			return;
		}
		if ( onGround ) {
			st->velocity[0] = 0.0f;
			st->velocity[1] = 0.0f;
		}
		G_RtcwAiTurnTowardYaw( ent, st->idealYaw, def->yawSpeed * 0.8f, dt );
		G_RtcwAiApplyLocomotionAnim( ent, st, cc,
			( st->aiState == RTCW_ASTATE_ALERT ) ? RTCW_ASTATE_ALERT : RTCW_ASTATE_RELAXED,
			RTCW_AMOVE_IDLE, 0 );
		return;
	}

	G_RtcwAiTurnTowardYaw( ent, st->idealYaw, def->yawSpeed, dt );

	if ( onGround && hasLos ) {
		/* Close melee claw / battle-axe swing */
		if ( dist2d <= 86.0f && fabs( toEnemy[2] ) < 68.0f && level.time >= st->nextMeleeTime
			&& cc->numMeleeAttacks > 0 ) {
			int mAnim = cc->animMeleeAttacks[rand() % cc->numMeleeAttacks];
			int dur = BG_RtcwWolfAnimDurationMs( &cc->animTable.anims[mAnim] );
			if ( dur < 500 ) dur = 650;

			st->action = AI_ACT_MELEE_STRIKE;
			st->actionStartTime = level.time;
			st->actionEndTime = level.time + dur;
			st->actionHitDelayMs = dur / 3;
			st->actionDamage = ( st->charId == RTCW_AICHAR_WARZOMBIE ) ? 22 : 18;
			st->actionMod = MOD_ZOMBIE_HIT;
			st->actionHitDone = qfalse;
			G_RtcwAiSetLegsAnim( ent, st, cc, mAnim, qtrue, dur );
			G_RtcwAiSetTorsoAnim( ent, st, cc, mAnim, qtrue, dur );
			G_RtcwAiPlayRandomSfx( ent, cc->sfxAttack, cc->numSfxAttack );
			return;
		}

		/* Medium-range ghostly Spirit Skull launch (ai_zombie / ai_femzombie) */
		if ( ( st->charId == RTCW_AICHAR_ZOMBIE || st->charId == RTCW_AICHAR_FEMZOMBIE )
			&& cc->modelSpiritSkull > 0 && cc->animZombieSpirit >= 0
			&& dist2d >= 165.0f && dist2d <= 470.0f && level.time >= st->nextSpecialTime ) {
			int dur = 950;
			st->action = AI_ACT_ZOMBIE_SPIRIT;
			st->actionStartTime = level.time;
			st->actionEndTime = level.time + dur;
			st->actionHitDone = qfalse;
			G_RtcwAiSetLegsAnim( ent, st, cc, cc->animZombieSpirit, qtrue, dur );
			G_RtcwAiSetTorsoAnim( ent, st, cc, cc->animZombieSpirit, qtrue, dur );
			G_RtcwAiPlaySound( ent, cc->sfxSpiritStart );
			return;
		}
	}

	if ( onGround ) {
		qboolean wounded = ( ent->health < ( def->defaultHealth * 45 ) / 100 ) ? qtrue : qfalse;
		float moveSpeed = wounded ? ( def->walkSpeed * 1.15f ) : def->runSpeed;

		AngleVectors( ent->r.currentAngles, fwd, right, NULL );
		if ( level.time < st->blockedTime ) {
			vec3_t steer;
			VectorMA( fwd, 0.65f * st->strafeSign, right, steer );
			VectorNormalize( steer );
			st->velocity[0] = steer[0] * moveSpeed;
			st->velocity[1] = steer[1] * moveSpeed;
		} else {
			st->velocity[0] = fwd[0] * moveSpeed;
			st->velocity[1] = fwd[1] * moveSpeed;
		}
		G_RtcwAiApplyLocomotionAnim( ent, st, cc, RTCW_ASTATE_COMBAT,
			wounded ? RTCW_AMOVE_WALK : RTCW_AMOVE_RUN,
			wounded ? RTCW_ACOND_SECONDLIFE : RTCW_ACOND_CHARGING );
		G_RtcwAiRouteChase( ent, st, def, cc, enemy->r.currentOrigin, dt );
	}
}

typedef struct {
	int			clipSize;
	int			burstMin;
	int			burstMax;
	int			shotIntervalMs;
	int			burstCooldownMinMs;
	int			burstCooldownJitterMs;
	float		minComfortDist;
	float		maxHoldDist;
	float		maxFireDist;
	float		spreadScale;
	qboolean	continuousStream;
	qboolean	usesClips;
} rtcwAiWeaponProfile_t;

static qboolean G_RtcwGetAiWeaponProfile( int weapon, rtcwAiWeaponProfile_t *p ) {
	Com_Memset( p, 0, sizeof( *p ) );
	if ( weapon <= WP_NONE || weapon == WP_RTCW_KNIFE || weapon == WP_GAUNTLET ) {
		return qfalse;
	}

	switch ( weapon ) {
	case WP_MP40:
	case WP_THOMPSON:
	case WP_STEN:
	case WP_MACHINEGUN:
		p->clipSize = ( weapon == WP_THOMPSON ) ? 30 : 32;
		p->burstMin = 4;
		p->burstMax = 7;
		p->shotIntervalMs = ( weapon == WP_THOMPSON ) ? 120 : 110;
		p->burstCooldownMinMs = 620;
		p->burstCooldownJitterMs = 450;
		p->minComfortDist = 145.0f;
		p->maxHoldDist = 420.0f;
		p->maxFireDist = 1050.0f;
		p->spreadScale = ( weapon == WP_STEN ) ? 0.42f : 0.54f;
		p->usesClips = qtrue;
		return qtrue;

	case WP_FG42:
	case WP_FG42SCOPE:
		p->clipSize = 20;
		p->burstMin = 3;
		p->burstMax = 5;
		p->shotIntervalMs = 105;
		p->burstCooldownMinMs = 600;
		p->burstCooldownJitterMs = 420;
		p->minComfortDist = 175.0f;
		p->maxHoldDist = 520.0f;
		p->maxFireDist = 1200.0f;
		p->spreadScale = 0.38f;
		p->usesClips = qtrue;
		return qtrue;

	case WP_MAUSER:
	case WP_SNIPERRIFLE:
	case WP_GARAND:
	case WP_SNOOPERSCOPE:
	case WP_RAILGUN:
		p->clipSize = ( weapon == WP_GARAND || weapon == WP_SNOOPERSCOPE ) ? 8 : 5;
		p->burstMin = 1;
		p->burstMax = 1;
		p->shotIntervalMs = 1150;
		p->burstCooldownMinMs = 1250;
		p->burstCooldownJitterMs = 450;
		p->minComfortDist = 200.0f;
		p->maxHoldDist = 680.0f;
		p->maxFireDist = 1500.0f;
		p->spreadScale = 0.22f;
		p->usesClips = ( weapon != WP_RAILGUN ) ? qtrue : qfalse;
		return qtrue;

	case WP_LUGER:
	case WP_SILENCER:
	case WP_COLT:
	case WP_AKIMBO:
		p->clipSize = ( weapon == WP_AKIMBO ) ? 16 : 8;
		p->burstMin = 2;
		p->burstMax = 3;
		p->shotIntervalMs = 360;
		p->burstCooldownMinMs = 680;
		p->burstCooldownJitterMs = 420;
		p->minComfortDist = 125.0f;
		p->maxHoldDist = 360.0f;
		p->maxFireDist = 850.0f;
		p->spreadScale = 0.46f;
		p->usesClips = qtrue;
		return qtrue;

	case WP_PANZERFAUST:
	case WP_ROCKET_LAUNCHER:
	case WP_BFG:
		p->clipSize = 1;
		p->burstMin = 1;
		p->burstMax = 1;
		p->shotIntervalMs = 2200;
		p->burstCooldownMinMs = 2400;
		p->burstCooldownJitterMs = 600;
		p->minComfortDist = 210.0f;
		p->maxHoldDist = 620.0f;
		p->maxFireDist = 1350.0f;
		p->spreadScale = 0.25f;
		p->usesClips = qfalse;
		return qtrue;

	case WP_RTCW_GRENADE:
	case WP_RTCW_PINEAPPLE:
	case WP_RTCW_DYNAMITE:
	case WP_GRENADE_LAUNCHER:
		p->clipSize = 1;
		p->burstMin = p->burstMax = 1;
		p->shotIntervalMs = 2500;
		p->burstCooldownMinMs = 2500;
		p->minComfortDist = 200.0f;
		p->maxHoldDist = 450.0f;
		p->maxFireDist = 700.0f;
		p->spreadScale = 0.1f;
		p->usesClips = qtrue;
		return qtrue;

	case WP_SHOTGUN:
		p->clipSize = 8;
		p->burstMin = 1;
		p->burstMax = 1;
		p->shotIntervalMs = 1000;
		p->burstCooldownMinMs = 1000;
		p->burstCooldownJitterMs = 350;
		p->minComfortDist = 120.0f;
		p->maxHoldDist = 320.0f;
		p->maxFireDist = 750.0f;
		p->spreadScale = 0.50f;
		p->usesClips = qfalse;
		return qtrue;

	case WP_PLASMAGUN:
		p->clipSize = 40;
		p->burstMin = 4;
		p->burstMax = 6;
		p->shotIntervalMs = 130;
		p->burstCooldownMinMs = 650;
		p->burstCooldownJitterMs = 400;
		p->minComfortDist = 160.0f;
		p->maxHoldDist = 460.0f;
		p->maxFireDist = 1100.0f;
		p->spreadScale = 0.35f;
		p->usesClips = qfalse;
		return qtrue;

	case WP_VENOM:
		p->clipSize = 500;
		p->burstMin = 8;
		p->burstMax = 14;
		p->shotIntervalMs = 80;
		p->burstCooldownMinMs = 850;
		p->burstCooldownJitterMs = 450;
		p->minComfortDist = 170.0f;
		p->maxHoldDist = 480.0f;
		p->maxFireDist = 1050.0f;
		p->spreadScale = 0.62f;
		p->continuousStream = qtrue;
		p->usesClips = qfalse;
		return qtrue;

	case WP_FLAMETHROWER:
		p->clipSize = 200;
		p->burstMin = 14;
		p->burstMax = 22;
		p->shotIntervalMs = 95;
		p->burstCooldownMinMs = 450;
		p->burstCooldownJitterMs = 300;
		p->minComfortDist = 95.0f;
		p->maxHoldDist = 175.0f;
		p->maxFireDist = 330.0f;
		p->spreadScale = 0.25f;
		p->continuousStream = qtrue;
		p->usesClips = qfalse;
		return qtrue;

	case WP_TESLA:
	case WP_LIGHTNING:
		p->clipSize = 200;
		p->burstMin = 8;
		p->burstMax = 12;
		p->shotIntervalMs = 100;
		p->burstCooldownMinMs = 750;
		p->burstCooldownJitterMs = 400;
		p->minComfortDist = 130.0f;
		p->maxHoldDist = 300.0f;
		p->maxFireDist = ( weapon == WP_LIGHTNING ) ? 680.0f : 380.0f;
		p->spreadScale = 0.25f;
		p->continuousStream = qtrue;
		p->usesClips = qfalse;
		return qtrue;

	default:
		return qfalse;
	}
}

/*
==================
G_RtcwAiCurrentAccuracy

RTCW AICast_GetAccuracy: accuracy starts 0.2 below the aim_accuracy attribute
when the enemy comes into view and climbs to 0.2 above it after a moment of
continuous sight (1667 ms = RTCW's default g_gameskill 2 of GSKILL_MAX 3).
==================
*/
#define RTCW_AI_ACC_VISTIME	1667.0f
#define RTCW_AI_ACC_SCALE	0.4f

static float G_RtcwAiCurrentAccuracy( const svRtcwAiState_t *st ) {
	float seenMs = (float)( level.time - st->enemyNotVisibleTime );
	float acc = st->aimAccuracy;

	if ( seenMs > RTCW_AI_ACC_VISTIME ) {
		acc += 0.5f * RTCW_AI_ACC_SCALE;
	} else {
		acc += RTCW_AI_ACC_SCALE * ( seenMs - 0.5f * RTCW_AI_ACC_VISTIME ) / RTCW_AI_ACC_VISTIME;
	}
	return Com_Clamp( 0.0f, 1.0f, acc );
}

/* Shared by autonomous combat and scripted movement firetargets. */
static void G_RtcwAiStartReload( gentity_t *ent, svRtcwAiState_t *st, const svRtcwCharCache_t *cc ) {
	int rLegs = -1, rTorso = -1, rDur = 1450;
	char rSnd[48];

	ent->s.eFlags &= ~EF_FIRING;
	if ( cc->animScript ) {
		rtcwAnimQuery_t rq;
		G_RtcwAiBuildAnimQuery( ent, st, RTCW_ASTATE_COMBAT, RTCW_AMOVE_IDLE, 0, &rq );
		if ( G_RtcwSelectEventAnim( cc->animScript, &cc->animTable, RTCW_AEVENT_RELOAD, &rq,
			&rLegs, &rTorso, &rDur, rSnd, sizeof( rSnd ) ) ) {
			if ( rDur < 750 ) rDur = 1350;
			if ( rDur > 2100 ) rDur = 2100;
			if ( rTorso >= 0 ) {
				G_RtcwAiSetTorsoAnim( ent, st, cc, rTorso, qtrue, rDur );
			}
			G_RtcwAiPlaySoundAlias( ent, rSnd );
		}
	}
	G_AddEvent( ent, EV_FILL_CLIP, 0 );
	st->action = AI_ACT_RELOAD;
	st->actionStartTime = level.time;
	st->actionEndTime = level.time + rDur;
}

static void G_RtcwAiRunWeaponFire( gentity_t *ent, svRtcwAiState_t *st,
	const svRtcwCharCache_t *cc, gentity_t *enemy, qboolean hasLos, float dist2d, qboolean scripted )
{
	rtcwAiWeaponProfile_t wprof;
	int ammoIndex = BG_FindAmmoForWeapon( ent->s.weapon );

	if ( !cc || !enemy || !G_RtcwGetAiWeaponProfile( ent->s.weapon, &wprof ) ) {
		ent->s.eFlags &= ~EF_FIRING;
		st->burstShotsLeft = 0;
		return;
	}
	if ( ammoIndex >= 0 && ammoIndex < MAX_WEAPONS
		&& ( st->scriptAmmoKnown[ammoIndex / 32] & ( 1u << ( ammoIndex & 31 ) ) )
		&& st->scriptAmmo[ammoIndex] <= 0 ) {
		ent->s.eFlags &= ~EF_FIRING;
		st->burstShotsLeft = 0;
		return;
	}
	if ( scripted ) {
		if ( st->action == AI_ACT_RELOAD ) {
			if ( level.time < st->actionEndTime ) {
				return;
			}
			st->action = AI_ACT_NONE;
			st->clipAmmo = wprof.clipSize;
			st->burstShotsLeft = 0;
		}
		if ( wprof.usesClips && st->clipAmmo <= 0 ) {
			G_RtcwAiStartReload( ent, st, cc );
			return;
		}
	}
	/* Ranged weapon burst & shot execution */
	if ( hasLos && ( st->scriptForceFire || dist2d <= wprof.maxFireDist )
		&& ( st->scriptForceFire || level.time >= st->noattackEndTime ) ) {
		float yawDiff = (float)fabs( AngleNormalize180( st->idealYaw - ent->r.currentAngles[YAW] ) );
		if ( yawDiff <= ( st->scriptForceFire ? 2.0f : 28.0f ) ) {
			if ( st->burstShotsLeft <= 0 && level.time >= st->nextBurstTime ) {
				int span = wprof.burstMax - wprof.burstMin + 1;
				st->burstShotsLeft = st->scriptForceFire ? 1
					: wprof.burstMin + ( span > 1 ? ( rand() % span ) : 0 );
				if ( wprof.usesClips && st->burstShotsLeft > st->clipAmmo ) {
					st->burstShotsLeft = st->clipAmmo;
				}
				st->nextShotTime = level.time;
			}

			if ( st->burstShotsLeft > 0 && level.time >= st->nextShotTime ) {
				vec3_t muzzleOrg, targChest, aimVec, aimAngles, aimFwd, aimRight;
				int fLegs = -1, fTorso = -1, fDur = 0;
				char fSnd[48];

				AngleVectors( ent->r.currentAngles, aimFwd, aimRight, NULL );
				VectorCopy( ent->r.currentOrigin, muzzleOrg );
				{
					const rtcwAiCharDef_t *def = BG_RtcwGetAiCharDef( (int)st->charId );
					muzzleOrg[2] += ( def && ent->r.maxs[2] < def->maxs[2] ) ? 18.0f : 30.0f;
				}
				VectorMA( muzzleOrg, 18.0f, aimFwd, muzzleOrg );
				VectorMA( muzzleOrg, 5.0f, aimRight, muzzleOrg );

				G_RtcwAiTargetPoint( enemy, targChest );
				if ( !G_RtcwAiHasClearLineOfFire( ent, st, muzzleOrg, enemy, targChest ) ) {
					ent->s.eFlags &= ~EF_FIRING;
					st->burstShotsLeft = 0;
					st->nextBurstTime = level.time + 220;
					st->blockedTime = level.time + 450;
					st->tacticMode = 1;
					return;
				}
				VectorSubtract( targChest, muzzleOrg, aimVec );
				vectoangles( aimVec, aimAngles );

				{
					float acc, accScale;
					if ( g_rtcwAiBalance.integer ) {
						/* RTCW: weapon spread scales by ( 1 - accuracy ) * 2 on top of the aim miss */
						acc = G_RtcwAiCurrentAccuracy( st );
						accScale = ( 1.0f - acc ) * 2.0f;
					} else {
						acc = st->aimAccuracy;
						accScale = 1.55f - 1.10f * st->aimAccuracy;
						if ( accScale < 0.45f ) accScale = 0.45f;
						else if ( accScale > 1.65f ) accScale = 1.65f;
					}
					if ( !G_FireAiWeapon( ent, muzzleOrg, aimAngles, targChest, wprof.spreadScale * accScale, acc ) ) {
						ent->s.eFlags &= ~EF_FIRING;
						st->nextShotTime = level.time + 200;
						return;
					}
					st->lastWeaponShotTime = level.time;
					if ( st->scriptForceFire ) {
						st->scriptFireHasShot = qtrue;
						if ( trap_Cvar_VariableIntegerValue( "g_debugAAS" ) ) G_Printf( "RTCW AI %s: scripted shot weapon %d target %s time %d\n",
							ent->aiName ? ent->aiName : "actor", ent->s.weapon,
							enemy->targetname ? enemy->targetname : ( enemy->aiName ? enemy->aiName : "point" ), level.time );
					}
					if ( ammoIndex >= 0 && ammoIndex < MAX_WEAPONS
						&& ( st->scriptAmmoKnown[ammoIndex / 32] & ( 1u << ( ammoIndex & 31 ) ) )
						&& st->scriptAmmo[ammoIndex] > 0 && st->scriptAmmo[ammoIndex] < 999 ) st->scriptAmmo[ammoIndex]--;
				}

				if ( cc->animScript ) {
					rtcwAnimQuery_t fq;
					G_RtcwAiBuildAnimQuery( ent, st, RTCW_ASTATE_COMBAT, st->animMoveType, RTCW_ACOND_FIRING, &fq );
					if ( G_RtcwSelectEventAnim( cc->animScript, &cc->animTable, RTCW_AEVENT_FIREWEAPON, &fq,
						&fLegs, &fTorso, &fDur, fSnd, sizeof( fSnd ) ) ) {
						if ( !scripted && fLegs >= 0 && fLegs < cc->animTable.numAnims ) {
							int lDur = fDur > 0 ? fDur : BG_RtcwWolfAnimDurationMs( &cc->animTable.anims[fLegs] );
							G_RtcwAiSetLegsAnim( ent, st, cc, fLegs, qtrue, lDur );
						}
						if ( fTorso >= 0 && fTorso < cc->animTable.numAnims ) {
							qboolean oneShotClip = ( cc->animTable.anims[fTorso].loopFrames == 0 ) ? qtrue : qfalse;
							int lockMs = fDur > 0 ? fDur : ( wprof.shotIntervalMs + 90 );
							if ( lockMs < wprof.shotIntervalMs + 60 ) {
								lockMs = wprof.shotIntervalMs + 60;
							}
							G_RtcwAiSetTorsoAnim( ent, st, cc, fTorso, oneShotClip, lockMs );
						}
						G_RtcwAiPlaySoundAlias( ent, fSnd );
					}
				} else if ( cc && cc->animTorsoAttack[0] >= 0 ) {
					int lockMs = wprof.shotIntervalMs + 160;
					if ( lockMs < 320 ) {
						lockMs = 320;
					}
					G_RtcwAiSetTorsoAnim( ent, st, cc, cc->animTorsoAttack[0], qtrue, lockMs );
				}

				if ( wprof.continuousStream ) {
					if ( !( ent->s.eFlags & EF_FIRING ) || ent->s.weapon == WP_VENOM ) {
						G_AddEvent( ent, EV_FIRE_WEAPON, 0 );
					}
					ent->s.eFlags |= EF_FIRING;
				} else {
					int ev = ( wprof.usesClips && st->clipAmmo == 1 ) ? EV_FIRE_WEAPON_LASTSHOT : EV_FIRE_WEAPON;
					G_AddEvent( ent, ev, 0 );
				}



				if ( wprof.usesClips && st->clipAmmo > 0 ) {
					st->clipAmmo--;
				}
				st->burstShotsLeft--;
				st->nextShotTime = level.time + wprof.shotIntervalMs;
				if ( st->burstShotsLeft <= 0 ) {
					if ( !st->scriptForceFire ) {
						ent->s.eFlags &= ~EF_FIRING;
						st->nextBurstTime = level.time + wprof.burstCooldownMinMs
							+ ( wprof.burstCooldownJitterMs > 0 ? ( rand() % wprof.burstCooldownJitterMs ) : 0 );
					} else {
						/* Authored fireattarget holds the trigger, without the
						 * autonomous brain's random burst pauses. */
						st->nextBurstTime = st->nextShotTime;
					}
				}
				return;
			}
		} else {
			st->burstShotsLeft = 0;
			ent->s.eFlags &= ~EF_FIRING;
		}
	} else {
		st->burstShotsLeft = 0;
		ent->s.eFlags &= ~EF_FIRING;
	}
}

/*
==================
G_RtcwRunHumanBrain

wolfanim.script-driven alert/combat locomotion, German callouts, 3rd-person ranged
gunfire (bursts, aimed rifle shots, pistols, rockets), reload cycles, and melee boot-kick.
==================
*/
static void G_RtcwRunHumanBrain( gentity_t *ent, svRtcwAiState_t *st,
	const rtcwAiCharDef_t *def, const svRtcwCharCache_t *cc, float dt )
{
	int foundEnemy;
	gentity_t *enemy = NULL;
	vec3_t toEnemy, flatDir, fwd, right;
	float dist2d = 99999.0f;
	float dist3d = 99999.0f;
	qboolean hasLos = qfalse;
	qboolean onGround = ( ent->s.groundEntityNum != ENTITYNUM_NONE );
	rtcwAiWeaponProfile_t wprof;
	qboolean hasGun = G_RtcwGetAiWeaponProfile( ent->s.weapon, &wprof );
	int prevEnemy = st->enemyNum;

	foundEnemy = G_RtcwAiFindBestEnemy( ent, st, 1450.0f );
	if ( foundEnemy >= 0 ) {
		if ( st->brainState == AI_BRAIN_RELAXED ) {
			G_RtcwAiWakeToCombat( ent, st, cc, foundEnemy, qtrue );
			hasGun = G_RtcwGetAiWeaponProfile( ent->s.weapon, &wprof );
		} else {
			st->enemyNum = foundEnemy;
		}
		enemy = &g_entities[foundEnemy];
		ent->s.otherEntityNum = foundEnemy;

		VectorSubtract( enemy->r.currentOrigin, ent->r.currentOrigin, toEnemy );
		dist3d = VectorLength( toEnemy );
		VectorSet( flatDir, toEnemy[0], toEnemy[1], 0.0f );
		dist2d = VectorNormalize( flatDir );
		if ( dist2d > 1.0f ) {
			st->idealYaw = vectoyaw( flatDir );
		}
		hasLos = G_RtcwAiHasLineOfSight( ent, enemy );
	} else {
		ent->s.otherEntityNum = ENTITYNUM_NONE;
	}
	if ( !hasLos || foundEnemy != prevEnemy ) {
		st->enemyNotVisibleTime = level.time;
	}

	if ( st->action == AI_ACT_MELEE_STRIKE ) {
		ent->s.eFlags &= ~EF_FIRING;
		if ( onGround ) {
			st->velocity[0] *= 0.6f;
			st->velocity[1] *= 0.6f;
		}
		if ( enemy ) {
			G_RtcwAiTurnTowardYaw( ent, st->idealYaw, def->yawSpeed * 1.3f, dt );
		}
		if ( !st->actionHitDone && level.time >= st->actionStartTime + st->actionHitDelayMs ) {
			st->actionHitDone = qtrue;
			if ( enemy && dist3d <= 96.0f ) {
				AngleVectors( ent->r.currentAngles, fwd, NULL, NULL );
				if ( DotProduct( fwd, flatDir ) > 0.4f ) {
					G_Damage( enemy, ent, ent, flatDir, ent->r.currentOrigin,
						st->actionDamage, 0, st->actionMod );
				}
			}
		}
		if ( level.time >= st->actionEndTime ) {
			st->action = AI_ACT_NONE;
			st->nextMeleeTime = level.time + 900;
		}
		return;
	}

	if ( st->action == AI_ACT_COMBAT_ROLL ) {
		ent->s.eFlags &= ~EF_FIRING;
		if ( onGround ) {
			st->velocity[0] = st->leapDir[0] * 255.0f;
			st->velocity[1] = st->leapDir[1] * 255.0f;
		}
		if ( enemy ) {
			G_RtcwAiTurnTowardYaw( ent, st->idealYaw, def->yawSpeed * 1.1f, dt );
		}
		if ( level.time >= st->actionEndTime ) {
			st->action = AI_ACT_NONE;
			st->nextSpecialTime = level.time + 3600 + ( rand() % 1800 );
			st->nextBurstTime = level.time + 140;
		}
		return;
	}

	if ( st->action == AI_ACT_RELOAD ) {
		ent->s.eFlags &= ~EF_FIRING;
		if ( onGround ) {
			st->velocity[0] = 0.0f;
			st->velocity[1] = 0.0f;
		}
		if ( enemy ) {
			G_RtcwAiTurnTowardYaw( ent, st->idealYaw, def->yawSpeed * 0.9f, dt );
		}
		if ( level.time >= st->actionEndTime ) {
			st->action = AI_ACT_NONE;
			st->clipAmmo = hasGun ? wprof.clipSize : 0;
			st->burstShotsLeft = 0;
			st->nextBurstTime = level.time + 220;
		}
		return;
	}

	if ( !enemy ) {
		ent->s.eFlags &= ~EF_FIRING;
		VectorClear( ent->s.angles2 );
		if ( G_RtcwRunFriendlyFollowLeader( ent, st, def, cc, onGround, dt ) ) {
			return;
		}
		if ( onGround ) {
			st->velocity[0] = 0.0f;
			st->velocity[1] = 0.0f;
		}
		G_RtcwAiTurnTowardYaw( ent, st->idealYaw, def->yawSpeed * 0.8f, dt );
		G_RtcwAiApplyLocomotionAnim( ent, st, cc,
			( st->aiState == RTCW_ASTATE_ALERT ) ? RTCW_ASTATE_ALERT : RTCW_ASTATE_RELAXED,
			RTCW_AMOVE_IDLE, 0 );
		return;
	}

	if ( level.time >= st->nextVoiceTime ) {
		G_RtcwAiPlayRandomSfx( ent, cc->sfxAttack, cc->numSfxAttack );
		st->nextVoiceTime = level.time + 6000 + ( rand() % 4000 );
	}

	G_RtcwAiTurnTowardYaw( ent, st->idealYaw, def->yawSpeed, dt );

	/* Smooth entity-relative upper-torso pitch & yaw toward target */
	if ( hasGun && hasLos && dist2d > 8.0f ) {
		vec3_t muzzleEst, targChest, aimVec, aimAng;
		float relPitch, relYaw;

		VectorCopy( ent->r.currentOrigin, muzzleEst );
		muzzleEst[2] += 30.0f;
		VectorCopy( enemy->r.currentOrigin, targChest );
		targChest[2] += ( enemy->r.maxs[2] > 12.0f ) ? ( enemy->r.maxs[2] * 0.55f ) : 16.0f;
		VectorSubtract( targChest, muzzleEst, aimVec );
		vectoangles( aimVec, aimAng );

		relPitch = AngleNormalize180( aimAng[PITCH] );
		if ( relPitch < -32.0f ) relPitch = -32.0f;
		else if ( relPitch > 32.0f ) relPitch = 32.0f;

		relYaw = AngleNormalize180( aimAng[YAW] - ent->r.currentAngles[YAW] );
		if ( relYaw < -40.0f ) relYaw = -40.0f;
		else if ( relYaw > 40.0f ) relYaw = 40.0f;

		ent->s.angles2[PITCH] = relPitch;
		ent->s.angles2[YAW] = relYaw;
	} else {
		VectorClear( ent->s.angles2 );
	}

	/* Close-quarters boot kick when adjacent to enemy */
	if ( onGround && hasLos && dist2d <= 68.0f && fabs( toEnemy[2] ) < 56.0f
		&& level.time >= st->nextMeleeTime && cc->animSoldierKick >= 0 ) {
		int dur = BG_RtcwWolfAnimDurationMs( &cc->animTable.anims[cc->animSoldierKick] );
		if ( dur < 500 ) dur = 800;

		ent->s.eFlags &= ~EF_FIRING;
		st->action = AI_ACT_MELEE_STRIKE;
		st->actionStartTime = level.time;
		st->actionEndTime = level.time + dur;
		st->actionHitDelayMs = dur / 3;
		st->actionDamage = 14;
		st->actionMod = MOD_RTCW_KNIFE;
		st->actionHitDone = qfalse;
		G_RtcwAiSetLegsAnim( ent, st, cc, cc->animSoldierKick, qtrue, dur );
		G_RtcwAiSetTorsoAnim( ent, st, cc, cc->animSoldierKick, qtrue, dur );
		G_RtcwAiPlayRandomSfx( ent, cc->sfxAttack, cc->numSfxAttack );
		return;
	}

	/* Acrobatic combat dodge roll for Elite Guard / Black Guard */
	if ( onGround && hasLos && cc->animCombatRoll >= 0
		&& ( st->charId == RTCW_AICHAR_ELITEGUARD || st->charId == RTCW_AICHAR_BLACKGUARD )
		&& dist2d >= 125.0f && dist2d <= 440.0f && level.time >= st->nextSpecialTime ) {
		vec3_t rollRight, rollTest;
		trace_t rtr;

		AngleVectors( ent->r.currentAngles, NULL, rollRight, NULL );
		st->strafeSign = ( rand() & 1 ) ? 1.0f : -1.0f;
		VectorScale( rollRight, st->strafeSign, st->leapDir );
		VectorMA( ent->r.currentOrigin, 120.0f, st->leapDir, rollTest );
		trap_Trace( &rtr, ent->r.currentOrigin, ent->r.mins, ent->r.maxs, rollTest, ent->s.number, MASK_SOLID );
		if ( rtr.fraction > 0.72f ) {
			int rDur = BG_RtcwWolfAnimDurationMs( &cc->animTable.anims[cc->animCombatRoll] );
			if ( rDur < 550 ) rDur = 750;
			if ( rDur > 1100 ) rDur = 1100;
			ent->s.eFlags &= ~EF_FIRING;
			st->action = AI_ACT_COMBAT_ROLL;
			st->actionStartTime = level.time;
			st->actionEndTime = level.time + rDur;
			G_RtcwAiSetLegsAnim( ent, st, cc, cc->animCombatRoll, qtrue, rDur );
			G_RtcwAiSetTorsoAnim( ent, st, cc, cc->animCombatRoll, qtrue, rDur );
			return;
		}
		st->nextSpecialTime = level.time + 1500;
	}

	/* Reload empty magazine */
	if ( hasGun && wprof.usesClips && st->clipAmmo <= 0 ) {
		G_RtcwAiStartReload( ent, st, cc );
		G_RtcwAiApplyLocomotionAnim( ent, st, cc, RTCW_ASTATE_COMBAT, RTCW_AMOVE_IDLE, 0 );
		return;
	}

	/* Tactical movement & stance selection */
	if ( onGround ) {
		AngleVectors( ent->r.currentAngles, fwd, right, NULL );
		if ( level.time >= st->nextTacticTime ) {
			st->tacticMode = rand() % 4;
			st->strafeSign = ( rand() & 1 ) ? 1.0f : -1.0f;
			st->nextTacticTime = level.time + 1100 + ( rand() % 900 );
		}

		if ( !hasGun ) {
			if ( dist2d > 140.0f || !hasLos ) {
				vec3_t steer;
				VectorMA( fwd, ( level.time < st->blockedTime ? 0.7f : 0.25f ) * st->strafeSign, right, steer );
				VectorNormalize( steer );
				st->velocity[0] = steer[0] * def->runSpeed;
				st->velocity[1] = steer[1] * def->runSpeed;
				G_RtcwAiApplyLocomotionAnim( ent, st, cc, RTCW_ASTATE_COMBAT, RTCW_AMOVE_RUN, 0 );
				G_RtcwAiRouteChase( ent, st, def, cc, enemy->r.currentOrigin, dt );
			} else if ( st->tacticMode == 0 ) {
				st->velocity[0] = right[0] * st->strafeSign * ( def->runSpeed * 0.72f );
				st->velocity[1] = right[1] * st->strafeSign * ( def->runSpeed * 0.72f );
				G_RtcwAiApplyLocomotionAnim( ent, st, cc, RTCW_ASTATE_ALERT,
					st->strafeSign > 0.0f ? RTCW_AMOVE_STRAFERIGHT : RTCW_AMOVE_STRAFELEFT, 0 );
			} else {
				st->velocity[0] = fwd[0] * ( def->runSpeed * 0.85f );
				st->velocity[1] = fwd[1] * ( def->runSpeed * 0.85f );
				G_RtcwAiApplyLocomotionAnim( ent, st, cc, RTCW_ASTATE_COMBAT, RTCW_AMOVE_RUN, 0 );
			}
		} else if ( !hasLos || dist2d > wprof.maxHoldDist ) {
			vec3_t steer;
			float chaseSpd = def->runSpeed;
			if ( level.time < st->blockedTime ) {
				VectorMA( fwd, 0.7f * st->strafeSign, right, steer );
			} else {
				VectorMA( fwd, 0.18f * st->strafeSign, right, steer );
			}
			VectorNormalize( steer );
			G_RtcwAiApplyLocomotionAnim( ent, st, cc, RTCW_ASTATE_COMBAT, RTCW_AMOVE_RUN, 0 );
			if ( ( st->charId == RTCW_AICHAR_PROTOSOLDIER || st->charId == RTCW_AICHAR_SUPERSOLDIER )
				&& cc && st->legsAnimIdx >= 0 && st->legsAnimIdx < cc->animTable.numAnims
				&& cc->animTable.anims[st->legsAnimIdx].moveSpeed > 0 ) {
				chaseSpd = (float)cc->animTable.anims[st->legsAnimIdx].moveSpeed;
			}
			st->velocity[0] = steer[0] * chaseSpd;
			st->velocity[1] = steer[1] * chaseSpd;
			G_RtcwAiRouteChase( ent, st, def, cc, enemy->r.currentOrigin, dt );
		} else if ( dist2d < wprof.minComfortDist && wprof.burstMax <= 3 ) {
			st->velocity[0] = -fwd[0] * ( def->walkSpeed * 1.15f );
			st->velocity[1] = -fwd[1] * ( def->walkSpeed * 1.15f );
			G_RtcwAiApplyLocomotionAnim( ent, st, cc, RTCW_ASTATE_COMBAT, RTCW_AMOVE_WALKBK, 0 );
		} else if ( st->tacticMode == 1 && wprof.burstMax >= 2 && !wprof.continuousStream ) {
			st->velocity[0] = right[0] * st->strafeSign * ( def->walkSpeed * 1.35f );
			st->velocity[1] = right[1] * st->strafeSign * ( def->walkSpeed * 1.35f );
			G_RtcwAiApplyLocomotionAnim( ent, st, cc, RTCW_ASTATE_ALERT,
				st->strafeSign > 0.0f ? RTCW_AMOVE_STRAFERIGHT : RTCW_AMOVE_STRAFELEFT, 0 );
		} else {
			/* Braced combat firing stance (stand_machinegun / stand_rifle / stand_pistolB / stand_bazooka) */
			st->velocity[0] = 0.0f;
			st->velocity[1] = 0.0f;
			G_RtcwAiApplyLocomotionAnim( ent, st, cc, RTCW_ASTATE_COMBAT, RTCW_AMOVE_IDLE, 0 );
		}
	}

	G_RtcwAiRunWeaponFire( ent, st, cc, enemy, hasLos, dist2d, qfalse );

}

/*
==================
G_RtcwRunLoperBrain
==================
*/
static void G_RtcwRunLoperBrain( gentity_t *ent, svRtcwAiState_t *st,
	const rtcwAiCharDef_t *def, const svRtcwCharCache_t *cc, float dt )
{
	int foundEnemy;
	gentity_t *enemy = NULL;
	vec3_t toEnemy, flatDir, fwd, right;
	float dist2d = 99999.0f;
	float dist3d = 99999.0f;
	qboolean hasLos = qfalse;
	qboolean onGround = ( ent->s.groundEntityNum != ENTITYNUM_NONE );

	foundEnemy = G_RtcwAiFindBestEnemy( ent, st, 1250.0f );
	if ( foundEnemy >= 0 ) {
		if ( st->brainState == AI_BRAIN_RELAXED ) {
			G_RtcwAiWakeToCombat( ent, st, cc, foundEnemy, qtrue );
		} else {
			st->enemyNum = foundEnemy;
		}
		enemy = &g_entities[foundEnemy];
		ent->s.otherEntityNum = foundEnemy;

		VectorSubtract( enemy->r.currentOrigin, ent->r.currentOrigin, toEnemy );
		dist3d = VectorLength( toEnemy );
		VectorSet( flatDir, toEnemy[0], toEnemy[1], 0.0f );
		dist2d = VectorNormalize( flatDir );
		if ( dist2d > 1.0f ) {
			st->idealYaw = vectoyaw( flatDir );
		}
		hasLos = G_RtcwAiHasLineOfSight( ent, enemy );
	} else {
		ent->s.otherEntityNum = ENTITYNUM_NONE;
	}

	if ( st->action == AI_ACT_LOPER_MELEE ) {
		if ( onGround ) {
			st->velocity[0] *= 0.75f;
			st->velocity[1] *= 0.75f;
		}
		if ( enemy ) {
			G_RtcwAiTurnTowardYaw( ent, st->idealYaw, def->yawSpeed * 1.25f, dt );
		}
		if ( !st->actionHitDone && level.time >= st->actionStartTime + 290 ) {
			st->actionHitDone = qtrue;
			if ( enemy && dist3d <= 118.0f ) {
				AngleVectors( ent->r.currentAngles, fwd, NULL, NULL );
				if ( DotProduct( fwd, flatDir ) > 0.35f ) {
					vec3_t pushDir;
					VectorCopy( flatDir, pushDir );
					pushDir[2] = 0.25f;
					G_Damage( enemy, ent, ent, pushDir, ent->r.currentOrigin, 20, 0, MOD_LOPER_HIT );
					st->electricZapEndTime = level.time + 280;
					G_RtcwAiPlaySound( ent, cc->sfxZap[rand() % 3] );
				}
			}
		}
		if ( level.time >= st->actionEndTime ) {
			st->action = AI_ACT_NONE;
			st->nextMeleeTime = level.time + 350;
		}
		return;
	}

	if ( st->action == AI_ACT_LOPER_LEAP_PREP ) {
		st->velocity[0] = 0.0f;
		st->velocity[1] = 0.0f;
		if ( !enemy || level.time >= st->actionStartTime + 650 ) {
			st->action = AI_ACT_NONE;
			return;
		}
		G_RtcwAiTurnTowardYaw( ent, st->idealYaw, def->yawSpeed * 1.8f, dt );
		AngleVectors( ent->r.currentAngles, fwd, NULL, NULL );
		if ( DotProduct( fwd, flatDir ) >= 0.88f ) {
			float leapSpeed = 700.0f;
			if ( dist2d < 250.0f ) {
				leapSpeed = 580.0f;
			}
			VectorCopy( flatDir, st->leapDir );
			st->velocity[0] = flatDir[0] * leapSpeed;
			st->velocity[1] = flatDir[1] * leapSpeed;
			st->velocity[2] = 290.0f;
			ent->s.groundEntityNum = ENTITYNUM_NONE;

			st->action = AI_ACT_LOPER_LEAP_AIR;
			st->actionStartTime = level.time;
			st->actionHitDone = qfalse;
			if ( cc->animLegsExtra[2] >= 0 ) {
				G_RtcwAiSetLegsAnim( ent, st, cc, cc->animLegsExtra[2], qtrue, 1200 );
			}
			if ( cc->animTorsoAttack[2] >= 0 ) {
				G_RtcwAiSetTorsoAnim( ent, st, cc, cc->animTorsoAttack[2], qtrue, 1200 );
			}
			if ( cc->numSfxAttack > 2 ) {
				G_RtcwAiPlaySound( ent, cc->sfxAttack[2] );
			}
		}
		return;
	}

	if ( st->action == AI_ACT_LOPER_LEAP_AIR ) {
		if ( !st->actionHitDone && enemy && level.time >= st->actionStartTime + 90 ) {
			if ( Distance( ent->r.currentOrigin, enemy->r.currentOrigin ) <= 170.0f ) {
				vec3_t zapPush;
				st->actionHitDone = qtrue;
				st->electricZapEndTime = level.time + 380;
				VectorCopy( st->leapDir, zapPush );
				zapPush[2] = 0.35f;
				G_Damage( enemy, ent, ent, zapPush, ent->r.currentOrigin, 12, 0, MOD_LOPER_LEAP );
				G_RtcwAiPlaySound( ent, cc->sfxElectrocute ? cc->sfxElectrocute : cc->sfxZap[0] );
			}
		}

		if ( level.time >= st->actionStartTime + 140 && ( onGround || level.time >= st->actionStartTime + 1600 ) ) {
			int landDur = 950;
			if ( cc->animLegsExtra[3] >= 0 ) {
				landDur = BG_RtcwWolfAnimDurationMs( &cc->animTable.anims[cc->animLegsExtra[3]] );
				if ( landDur > 950 ) {
					landDur = 950;
				}
				G_RtcwAiSetLegsAnim( ent, st, cc, cc->animLegsExtra[3], qtrue, landDur );
			}
			if ( cc->animTorsoAttack[3] >= 0 ) {
				G_RtcwAiSetTorsoAnim( ent, st, cc, cc->animTorsoAttack[3], qtrue, landDur );
			}
			st->action = AI_ACT_LOPER_LEAP_LAND;
			st->actionStartTime = level.time;
			st->actionEndTime = level.time + landDur;
			st->nextLeapTime = level.time + 3200;
		}
		return;
	}

	if ( st->action == AI_ACT_LOPER_LEAP_LAND ) {
		float remainFrac = 0.0f;
		if ( st->actionEndTime > level.time ) {
			remainFrac = (float)( st->actionEndTime - level.time ) / 950.0f;
		}
		if ( onGround ) {
			st->velocity[0] = st->leapDir[0] * 180.0f * remainFrac;
			st->velocity[1] = st->leapDir[1] * 180.0f * remainFrac;
		}
		if ( enemy ) {
			G_RtcwAiTurnTowardYaw( ent, st->idealYaw, def->yawSpeed * 0.8f, dt );
		}
		if ( level.time >= st->actionEndTime ) {
			st->action = AI_ACT_NONE;
		}
		return;
	}

	if ( st->action == AI_ACT_LOPER_GROUND_SLAM ) {
		int elapsed = level.time - st->actionStartTime;
		if ( onGround ) {
			st->velocity[0] = 0.0f;
			st->velocity[1] = 0.0f;
		}
		if ( enemy && elapsed < 750 ) {
			G_RtcwAiTurnTowardYaw( ent, st->idealYaw, def->yawSpeed, dt );
		}
		if ( elapsed >= 850 && elapsed <= 2250 ) {
			st->groundZapEndTime = level.time + 150;
			if ( level.time >= st->lastGroundPulseTime + 420 ) {
				st->lastGroundPulseTime = level.time;
				G_RadiusDamage( ent->r.currentOrigin, ent, 16.0f, 195.0f, ent, MOD_LOPER_GROUND );
				G_RtcwAiPlaySound( ent, cc->sfxZap[rand() % 3] );
			}
		}
		if ( level.time >= st->actionEndTime ) {
			st->action = AI_ACT_NONE;
			st->nextGroundSlamTime = level.time + 4800;
		}
		return;
	}

	if ( !enemy ) {
		if ( G_RtcwRunFriendlyFollowLeader( ent, st, def, cc, onGround, dt ) ) {
			return;
		}
		if ( onGround ) {
			st->velocity[0] = 0.0f;
			st->velocity[1] = 0.0f;
		}
		G_RtcwAiSetLegsAnim( ent, st, cc, cc->animLegsIdle, qfalse, 0 );
		G_RtcwAiSetTorsoAnim( ent, st, cc, cc->animTorsoStand, qfalse, 0 );
		return;
	}

	G_RtcwAiTurnTowardYaw( ent, st->idealYaw, def->yawSpeed, dt );

	if ( onGround && hasLos ) {
		if ( dist2d <= 98.0f && fabs( toEnemy[2] ) < 72.0f && level.time >= st->nextMeleeTime ) {
			int pick = rand() & 1;
			int lAnim = ( cc->animLegsExtra[pick] >= 0 ) ? cc->animLegsExtra[pick] : cc->animLegsExtra[0];
			int tAnim = ( cc->animTorsoAttack[pick] >= 0 ) ? cc->animTorsoAttack[pick] : cc->animTorsoAttack[0];
			int dur = ( lAnim >= 0 ) ? BG_RtcwWolfAnimDurationMs( &cc->animTable.anims[lAnim] ) : 700;

			st->action = AI_ACT_LOPER_MELEE;
			st->actionStartTime = level.time;
			st->actionEndTime = level.time + dur;
			st->actionHitDone = qfalse;
			G_RtcwAiSetLegsAnim( ent, st, cc, lAnim, qtrue, dur );
			G_RtcwAiSetTorsoAnim( ent, st, cc, tAnim, qtrue, dur );
			if ( pick < cc->numSfxAttack ) {
				G_RtcwAiPlaySound( ent, cc->sfxAttack[pick] );
			}
			return;
		}

		if ( dist2d > 96.0f && dist2d <= 205.0f && fabs( toEnemy[2] ) < 64.0f
			&& level.time >= st->nextGroundSlamTime && cc->animLegsExtra[4] >= 0 ) {
			int dur = 2500;
			st->action = AI_ACT_LOPER_GROUND_SLAM;
			st->actionStartTime = level.time;
			st->actionEndTime = level.time + dur;
			st->lastGroundPulseTime = 0;
			G_RtcwAiSetLegsAnim( ent, st, cc, cc->animLegsExtra[4], qtrue, dur );
			if ( cc->animTorsoAttack[4] >= 0 ) {
				G_RtcwAiSetTorsoAnim( ent, st, cc, cc->animTorsoAttack[4], qtrue, dur );
			}
			if ( cc->numSfxAttack > 3 ) {
				G_RtcwAiPlaySound( ent, cc->sfxAttack[3] );
			}
			return;
		}

		if ( dist2d >= 185.0f && dist2d <= 430.0f && toEnemy[2] > -96.0f && toEnemy[2] < 96.0f
			&& level.time >= st->nextLeapTime && cc->animLegsExtra[2] >= 0 ) {
			vec3_t highStart, highEnd;
			trace_t jumpTr;

			VectorCopy( ent->r.currentOrigin, highStart );
			highStart[2] += 28.0f;
			VectorMA( highStart, dist2d * 0.75f, flatDir, highEnd );
			highEnd[2] += 24.0f;
			trap_Trace( &jumpTr, highStart, ent->r.mins, ent->r.maxs, highEnd, ent->s.number, MASK_SOLID );
			if ( jumpTr.fraction > 0.75f || jumpTr.entityNum == enemy->s.number ) {
				st->action = AI_ACT_LOPER_LEAP_PREP;
				st->actionStartTime = level.time;
				return;
			}
		}
	}

	if ( onGround ) {
		AngleVectors( ent->r.currentAngles, fwd, right, NULL );
		if ( level.time < st->blockedTime ) {
			vec3_t steer;
			VectorMA( fwd, 0.65f * st->strafeSign, right, steer );
			VectorNormalize( steer );
			st->velocity[0] = steer[0] * def->runSpeed;
			st->velocity[1] = steer[1] * def->runSpeed;
		} else {
			st->velocity[0] = fwd[0] * def->runSpeed;
			st->velocity[1] = fwd[1] * def->runSpeed;
		}
		G_RtcwAiSetLegsAnim( ent, st, cc,
			cc->animLegsRun >= 0 ? cc->animLegsRun : cc->animLegsWalk, qfalse, 0 );
		G_RtcwAiSetTorsoAnim( ent, st, cc, cc->animTorsoMove, qfalse, 0 );
		G_RtcwAiRouteChase( ent, st, def, cc, enemy->r.currentOrigin, dt );
	}
}

/*
==================
G_RtcwRunBossBrain

Authentic RTCW boss combat brain for:
- Helga / Olaric Beast (RTCW_AICHAR_HELGA on boss1): multi-claw melee swipes (attack3..5),
  wounded limp below 50% HP, and homing ghostly skull volleys (attack1 / ghost.mdc).
- Heinrich I (RTCW_AICHAR_HEINRICH on end): broadsword lunge (attack9), knockback cleave
  (attack2/attack3), side-slash (attack8), ground-slam earthquake (attack7), and ghostly
  spirit / warrior summons (attack4).
==================
*/
static void G_RtcwRunBossBrain( gentity_t *ent, svRtcwAiState_t *st,
	const rtcwAiCharDef_t *def, const svRtcwCharCache_t *cc, float dt )
{
	int foundEnemy;
	gentity_t *enemy = NULL;
	vec3_t toEnemy, flatDir, fwd, right;
	float dist2d = 99999.0f;
	float dist3d = 99999.0f;
	qboolean hasLos = qfalse;
	qboolean onGround = ( ent->s.groundEntityNum != ENTITYNUM_NONE );
	qboolean isHeinrich = ( st->charId == RTCW_AICHAR_HEINRICH ) ? qtrue : qfalse;

	foundEnemy = G_RtcwAiFindBestEnemy( ent, st, 1500.0f );
	if ( foundEnemy >= 0 ) {
		if ( st->brainState == AI_BRAIN_RELAXED ) {
			G_RtcwAiWakeToCombat( ent, st, cc, foundEnemy, qtrue );
		} else {
			st->enemyNum = foundEnemy;
		}
		enemy = &g_entities[foundEnemy];
		ent->s.otherEntityNum = foundEnemy;

		VectorSubtract( enemy->r.currentOrigin, ent->r.currentOrigin, toEnemy );
		dist3d = VectorLength( toEnemy );
		VectorSet( flatDir, toEnemy[0], toEnemy[1], 0.0f );
		dist2d = VectorNormalize( flatDir );
		if ( dist2d > 1.0f ) {
			st->idealYaw = vectoyaw( flatDir );
		}
		hasLos = G_RtcwAiHasLineOfSight( ent, enemy );
	} else {
		ent->s.otherEntityNum = ENTITYNUM_NONE;
	}

	/* Active melee cleave / claw swipe */
	if ( st->action == AI_ACT_MELEE_STRIKE ) {
		if ( onGround ) {
			st->velocity[0] *= 0.72f;
			st->velocity[1] *= 0.72f;
		}
		if ( enemy ) {
			G_RtcwAiTurnTowardYaw( ent, st->idealYaw, def->yawSpeed * 1.3f, dt );
		}
		if ( !st->actionHitDone && level.time >= st->actionStartTime + st->actionHitDelayMs ) {
			float reach = isHeinrich ? 172.0f : 132.0f;
			st->actionHitDone = qtrue;
			if ( enemy && dist3d <= reach ) {
				AngleVectors( ent->r.currentAngles, fwd, right, NULL );
				if ( DotProduct( fwd, flatDir ) > 0.25f ) {
					G_Damage( enemy, ent, ent, flatDir, ent->r.currentOrigin,
						st->actionDamage, 0, st->actionMod );
					if ( isHeinrich ) {
						G_RtcwAiPlaySound( ent, cc->sfxSwordImpact );
						if ( enemy->client ) {
							vec3_t fling;
							VectorScale( right, ( rand() & 1 ) ? 360.0f : -360.0f, fling );
							fling[2] = 190.0f;
							VectorAdd( enemy->client->ps.velocity, fling, enemy->client->ps.velocity );
						}
					}
				}
			}
		}
		if ( level.time >= st->actionEndTime ) {
			st->action = AI_ACT_NONE;
			st->nextMeleeTime = level.time + ( isHeinrich ? 380 : 320 );
		}
		return;
	}

	/* Active Heinrich earthquake ground stomp (attack7) */
	if ( st->action == AI_ACT_BOSS_EARTHQUAKE ) {
		if ( onGround ) {
			st->velocity[0] = 0.0f;
			st->velocity[1] = 0.0f;
		}
		if ( enemy && level.time < st->actionStartTime + 850 ) {
			G_RtcwAiTurnTowardYaw( ent, st->idealYaw, def->yawSpeed, dt );
		}
		if ( !st->actionHitDone && level.time >= st->actionStartTime + 900 ) {
			st->actionHitDone = qtrue;
			G_RtcwAiPlaySound( ent, cc->sfxSwordImpact );
			if ( ent->numScriptEvents > 0 ) {
				G_Script_ScriptEvent( ent, "trigger", "quake" );
			}
			if ( enemy && dist3d < 920.0f ) {
				float falloff = 1.0f - 0.5f * ( dist3d / 920.0f );
				if ( dist3d < 160.0f ) {
					G_Damage( enemy, ent, ent, vec3_origin, ent->r.currentOrigin, 35, 0, MOD_CRUSH );
				}
				if ( enemy->client && enemy->s.groundEntityNum != ENTITYNUM_NONE ) {
					vec3_t pull;
					VectorSubtract( ent->r.currentOrigin, enemy->r.currentOrigin, pull );
					pull[2] = 0.0f;
					VectorNormalize( pull );
					VectorScale( pull, 220.0f * falloff, pull );
					pull[2] = 340.0f * falloff;
					VectorAdd( enemy->client->ps.velocity, pull, enemy->client->ps.velocity );
					enemy->s.groundEntityNum = ENTITYNUM_NONE;
				}
			}
		}
		if ( level.time >= st->actionEndTime ) {
			st->action = AI_ACT_NONE;
			st->nextGroundSlamTime = level.time + 9500;
		}
		return;
	}

	/* Active spirit skull volley (Helga attack1 / Heinrich attack4) */
	if ( st->action == AI_ACT_BOSS_SPIRITS ) {
		int elapsed = level.time - st->actionStartTime;
		if ( onGround ) {
			st->velocity[0] = 0.0f;
			st->velocity[1] = 0.0f;
		}
		if ( enemy ) {
			G_RtcwAiTurnTowardYaw( ent, st->idealYaw, def->yawSpeed, dt );
		}
		if ( enemy && hasLos && elapsed >= 450 && elapsed <= 1850
			&& level.time >= st->lastGroundPulseTime + 480 ) {
			st->lastGroundPulseTime = level.time;
			G_RtcwFireZombieSpirit( ent, enemy, cc );
		}
		if ( level.time >= st->actionEndTime ) {
			st->action = AI_ACT_NONE;
			st->nextSpecialTime = level.time + ( isHeinrich ? 7500 : 6500 );
		}
		return;
	}

	if ( !enemy ) {
		if ( G_RtcwRunFriendlyFollowLeader( ent, st, def, cc, onGround, dt ) ) {
			return;
		}
		if ( onGround ) {
			st->velocity[0] = 0.0f;
			st->velocity[1] = 0.0f;
		}
		G_RtcwAiSetLegsAnim( ent, st, cc, cc->animLegsIdle, qfalse, 0 );
		G_RtcwAiSetTorsoAnim( ent, st, cc, cc->animTorsoStand, qfalse, 0 );
		return;
	}

	G_RtcwAiTurnTowardYaw( ent, st->idealYaw, def->yawSpeed, dt );

	if ( onGround && hasLos ) {
		float meleeReach = isHeinrich ? 148.0f : 112.0f;
		if ( dist2d <= meleeReach && fabs( toEnemy[2] ) < 96.0f && level.time >= st->nextMeleeTime ) {
			int mAnim = -1;
			int dmg = 24;
			if ( isHeinrich ) {
				static const int heinPicks[4] = { 1, 2, 7, 8 }; /* attack2, attack3, attack8, attack9 */
				int pick = heinPicks[rand() & 3];
				mAnim = cc->animBossAttacks[pick];
				dmg = ( pick == 7 ) ? 38 : ( pick == 8 ? 55 : 62 );
				G_RtcwAiPlaySound( ent, cc->sfxSwordSwing );
			} else {
				int pick = 2 + ( rand() % 3 ); /* attack3, attack4, attack5 */
				mAnim = cc->animBossAttacks[pick];
				dmg = 22;
			}
			if ( mAnim < 0 && cc->numMeleeAttacks > 0 ) {
				mAnim = cc->animMeleeAttacks[0];
			}
			if ( mAnim >= 0 ) {
				int dur = BG_RtcwWolfAnimDurationMs( &cc->animTable.anims[mAnim] );
				if ( dur < 650 ) dur = 850;
				if ( dur > 2200 ) dur = 2200;
				st->action = AI_ACT_MELEE_STRIKE;
				st->actionStartTime = level.time;
				st->actionEndTime = level.time + dur;
				st->actionHitDelayMs = ( dur * 2 ) / 5;
				st->actionDamage = dmg;
				st->actionMod = MOD_ZOMBIE_HIT;
				st->actionHitDone = qfalse;
				G_RtcwAiSetLegsAnim( ent, st, cc, mAnim, qtrue, dur );
				G_RtcwAiSetTorsoAnim( ent, st, cc, mAnim, qtrue, dur );
				G_RtcwAiPlayRandomSfx( ent, cc->sfxAttack, cc->numSfxAttack );
				return;
			}
		}

		/* Heinrich Earthquake Stomp (attack7) */
		if ( isHeinrich && cc->animBossAttacks[6] >= 0
			&& dist2d > 145.0f && dist2d <= 780.0f && level.time >= st->nextGroundSlamTime ) {
			int sAnim = cc->animBossAttacks[6];
			int dur = BG_RtcwWolfAnimDurationMs( &cc->animTable.anims[sAnim] );
			if ( dur < 1400 ) dur = 1800;
			st->action = AI_ACT_BOSS_EARTHQUAKE;
			st->actionStartTime = level.time;
			st->actionEndTime = level.time + dur;
			st->actionHitDone = qfalse;
			G_RtcwAiSetLegsAnim( ent, st, cc, sAnim, qtrue, dur );
			G_RtcwAiSetTorsoAnim( ent, st, cc, sAnim, qtrue, dur );
			G_RtcwAiPlayRandomSfx( ent, cc->sfxSight, cc->numSfxSight );
			return;
		}

		/* Spirit Skull Volley (Helga attack1 / Heinrich attack4) */
		{
			int spAnim = isHeinrich ? cc->animBossAttacks[3] : cc->animBossAttacks[0];
			if ( spAnim >= 0 && cc->modelSpiritSkull > 0
				&& dist2d >= 155.0f && dist2d <= 1250.0f && level.time >= st->nextSpecialTime ) {
				int dur = 2100;
				st->action = AI_ACT_BOSS_SPIRITS;
				st->actionStartTime = level.time;
				st->actionEndTime = level.time + dur;
				st->lastGroundPulseTime = 0;
				G_RtcwAiSetLegsAnim( ent, st, cc, spAnim, qtrue, dur );
				G_RtcwAiSetTorsoAnim( ent, st, cc, spAnim, qtrue, dur );
				G_RtcwAiPlaySound( ent, cc->sfxSpiritStart );
				return;
			}
		}
	}

	if ( onGround ) {
		qboolean wounded = ( !isHeinrich && ent->health < st->maxHealth / 2 ) ? qtrue : qfalse;
		int moveAnim = wounded ? G_RtcwFindNonEmptyAnim( &cc->animTable, "walk_damaged" ) : cc->animLegsRun;
		float spd = wounded ? def->walkSpeed : def->runSpeed;

		if ( moveAnim < 0 ) {
			moveAnim = ( cc->animLegsRun >= 0 ) ? cc->animLegsRun : cc->animLegsWalk;
		}
		if ( moveAnim >= 0 && cc->animTable.anims[moveAnim].moveSpeed > 0 ) {
			spd = (float)cc->animTable.anims[moveAnim].moveSpeed;
		}

		AngleVectors( ent->r.currentAngles, fwd, right, NULL );
		if ( level.time < st->blockedTime ) {
			vec3_t steer;
			VectorMA( fwd, 0.65f * st->strafeSign, right, steer );
			VectorNormalize( steer );
			st->velocity[0] = steer[0] * spd;
			st->velocity[1] = steer[1] * spd;
		} else {
			st->velocity[0] = fwd[0] * spd;
			st->velocity[1] = fwd[1] * spd;
		}
		G_RtcwAiSetLegsAnim( ent, st, cc, moveAnim, qfalse, 0 );
		G_RtcwAiSetTorsoAnim( ent, st, cc, moveAnim, qfalse, 0 );
		G_RtcwAiRouteChase( ent, st, def, cc, enemy->r.currentOrigin, dt );
	}
}

static int G_RtcwScriptStepKey( const gentity_t *ent ) {
	return ( ent->scriptStatus.scriptId * 131 )
		^ ( ( ent->scriptStatus.scriptEventIndex + 1 ) << 16 )
		^ ( ( ent->scriptStatus.scriptStackHead + 1 ) << 8 )
		^ ent->scriptStatus.scriptStackChangeTime;
}

static gentity_t *G_RtcwFindScriptTargetEntity( const char *name ) {
	gentity_t *found;

	if ( !name || !name[0] ) {
		return NULL;
	}
	if ( !Q_stricmp( name, "player" ) ) {
		return &g_entities[0];
	}
	found = G_RtcwFindSpawnedAiByName( name );
	if ( found ) {
		return found;
	}
	found = G_Find( NULL, FOFS( targetname ), name );
	if ( found ) {
		return found;
	}
	found = G_Find( NULL, FOFS( scriptName ), name );
	return found;
}

static void G_RtcwAiTouchDoorTriggers( gentity_t *aiEnt ) {
	int touchNums[16];
	vec3_t mins, maxs;
	int count, i;

	VectorAdd( aiEnt->r.currentOrigin, aiEnt->r.mins, mins );
	VectorAdd( aiEnt->r.currentOrigin, aiEnt->r.maxs, maxs );
	mins[0] -= 8.0f;
	mins[1] -= 8.0f;
	maxs[0] += 8.0f;
	maxs[1] += 8.0f;

	count = trap_EntitiesInBox( mins, maxs, touchNums, 16 );
	for ( i = 0; i < count; i++ ) {
		gentity_t *hit = &g_entities[touchNums[i]];
		if ( !hit->inuse || !hit->touch || !hit->classname ) {
			continue;
		}
		if ( !Q_stricmp( hit->classname, "trigger_aidoor" ) || !Q_stricmp( hit->classname, "trigger_push" ) ) {
			hit->touch( hit, aiEnt, NULL );
		} else if ( !Q_stricmp( hit->classname, "plat_trigger" )
			&& trap_EntityContact( aiEnt->r.absmin, aiEnt->r.absmax, hit ) ) {
			hit->touch( hit, aiEnt, NULL );
		}
	}
	if ( aiEnt->s.groundEntityNum >= 0 && aiEnt->s.groundEntityNum < ENTITYNUM_WORLD ) {
		gentity_t *floor = &g_entities[aiEnt->s.groundEntityNum];
		if ( floor->inuse && floor->touch && floor->classname
			&& !Q_stricmp( floor->classname, "func_plat" ) ) floor->touch( floor, aiEnt, NULL );
	}
}

static float G_RtcwAiGetActiveWalkSpeed( const svRtcwAiState_t *st,
	const rtcwAiCharDef_t *def, const svRtcwCharCache_t *cc )
{
	if ( cc && st->legsAnimIdx >= 0 && st->legsAnimIdx < cc->animTable.numAnims ) {
		int animSpd = cc->animTable.anims[st->legsAnimIdx].moveSpeed;
		if ( animSpd > 0 ) {
			return (float)animSpd;
		}
	}
	return def->walkSpeed * 0.52f;
}

void Cmd_RtcwMoveSpeeds_f( gentity_t *ent ) {
	char arg[64];
	int charId, argc, i;
	svRtcwCharCache_t *cc;

	if ( !ent || ( ent - g_entities ) != 0 ) {
		return;
	}
	argc = trap_Argc();
	if ( argc < 3 ) {
		return;
	}
	trap_Argv( 1, arg, sizeof( arg ) );
	charId = atoi( arg );
	if ( charId <= RTCW_AICHAR_NONE || charId >= RTCW_AICHAR_COUNT ) {
		return;
	}
	G_RtcwEnsureCharCache( (rtcwAiChar_t)charId );
	cc = &s_svCharCache[charId];
	if ( !cc->animTable.valid ) {
		return;
	}
	for ( i = 2; i < argc; i++ ) {
		char *colon;
		int animIdx, spd;

		trap_Argv( i, arg, sizeof( arg ) );
		colon = strchr( arg, ':' );
		if ( !colon ) {
			continue;
		}
		*colon = '\0';
		animIdx = atoi( arg );
		spd = atoi( colon + 1 );
		if ( animIdx >= 0 && animIdx < cc->animTable.numAnims && spd > 0 && spd <= 1000 ) {
			cc->animTable.anims[animIdx].moveSpeed = spd;
		}
	}
}

/*
==================
G_RtcwRunMountedGunBrain

AI manning a misc_mg42 (iortcw AIFunc_BattleMG42): track the nearest visible
enemy inside the gun's fire arc and hold the trigger in ~3 s bursts with
0.7-1.4 s pauses. An enemy that stays outside the arc fires the
"forced_mg42_unmount" script event; unless the script answers "deny" the
gunner lets go and returns to normal combat. Returns qfalse once the AI is no
longer on the gun.
==================
*/
#define RTCW_MG42_AI_SPREAD		200.0f	/* iortcw MG42_SPREAD, divided by the gun's accuracy */
#define RTCW_MG42_AI_DAMAGE		9		/* iortcw MG42_DAMAGE_AI */

static qboolean G_RtcwRunMountedGunBrain( gentity_t *ent, svRtcwAiState_t *st,
	const rtcwAiCharDef_t *def, const svRtcwCharCache_t *cc, float dt )
{
	gentity_t *gun;
	vec3_t gunAngles, aimAngles;
	int enemyNum = -1;
	qboolean haveEnemy = qfalse, inArc = qfalse;

	if ( st->mountedGunEnt < 0 || st->mountedGunEnt >= MAX_GENTITIES ) {
		st->mountedGunEnt = -1;
		return qfalse;
	}
	gun = &g_entities[st->mountedGunEnt];
	if ( !gun->inuse || gun->s.eType != ET_MG42 || gun->mg42Gunner != ent ) {
		st->mountedGunEnt = -1;
		ent->s.eFlags &= ~( EF_FIRING | EF_MG42_ACTIVE );
		return qfalse;
	}

	st->velocity[0] = 0.0f;
	st->velocity[1] = 0.0f;
	ent->s.eFlags &= ~EF_FIRING;
	gun->s.eFlags &= ~EF_FIRING;
	VectorClear( ent->s.angles2 );

	BG_EvaluateTrajectory( &gun->s.apos, level.time, gunAngles );
	st->idealYaw = gunAngles[YAW];
	G_RtcwAiTurnTowardYaw( ent, st->idealYaw, def->yawSpeed * 4.0f, dt );

	if ( level.time >= st->nosightEndTime ) {
		enemyNum = G_RtcwAiFindBestEnemy( ent, st, 4000.0f );
		if ( enemyNum >= 0 ) {
			if ( st->brainState == AI_BRAIN_RELAXED ) {
				G_RtcwAiWakeToCombat( ent, st, cc, enemyNum, qtrue );
			} else {
				st->enemyNum = enemyNum;
			}
		}
	}
	// An enemysight/statechange script can unmount the AI synchronously.
	if ( gun->mg42Gunner != ent ) {
		st->mountedGunEnt = -1;
		return qfalse;
	}

	if ( enemyNum >= 0 ) {
		gentity_t *enemy = &g_entities[enemyNum];
		vec3_t targChest, aimVec;

		VectorCopy( enemy->r.currentOrigin, targChest );
		targChest[2] += ( enemy->r.maxs[2] > 12.0f ) ? ( enemy->r.maxs[2] * 0.55f ) : 16.0f;
		VectorSubtract( targChest, gun->r.currentOrigin, aimVec );
		vectoangles( aimVec, aimAngles );
		haveEnemy = qtrue;
		inArc = G_Mg42AnglesInArc( gun, aimAngles, qtrue );
	}
	if ( haveEnemy && inArc ) {
		st->mg42OutOfArcSince = 0;
		G_Mg42AimAt( gun, aimAngles );

		if ( level.time >= st->noattackEndTime && !G_Mg42IsDestroyed( gun )
			&& G_RtcwAiHasLineOfSight( ent, &g_entities[enemyNum] ) ) {
			if ( st->mg42TriggerReleaseTime < level.time ) {
				float yawErr = (float)fabs( AngleNormalize180( gun->mg42TargetAngles[YAW] - gunAngles[YAW] ) );
				float pitchErr = (float)fabs( AngleNormalize180( gun->mg42TargetAngles[PITCH] - gunAngles[PITCH] ) );
				vec3_t forward, muzzleOrg, targChest;
				gentity_t *enemy = &g_entities[enemyNum];

				AngleVectors( gunAngles, forward, NULL, NULL );
				VectorMA( gun->r.currentOrigin, MG42_MUZZLE_FORWARD, forward, muzzleOrg );
				VectorCopy( enemy->r.currentOrigin, targChest );
				targChest[2] += ( enemy->r.maxs[2] > 12.0f ) ? ( enemy->r.maxs[2] * 0.55f ) : 16.0f;
				if ( yawErr < 12.0f && pitchErr < 12.0f
					&& G_RtcwAiHasClearLineOfFire( ent, st, muzzleOrg, enemy, targChest ) ) {
					if ( level.time >= gun->mg42NextFireTime ) {
						G_Mg42FireRound( gun, ent, RTCW_MG42_AI_SPREAD / gun->mg42Accuracy,
							gun->damage > 0 ? gun->damage : RTCW_MG42_AI_DAMAGE );
						gun->mg42NextFireTime = level.time + MG42_FIRE_INTERVAL;
					}
					gun->s.eFlags |= EF_FIRING;
				}
				if ( st->mg42TriggerReleaseTime < level.time - 3000 ) {
					st->mg42TriggerReleaseTime = level.time + 700 + ( rand() % 700 );
				}
			} else {
				gun->s.eFlags &= ~EF_FIRING;
			}
		}
	} else {
		vec3_t rest;

		gun->s.eFlags &= ~EF_FIRING;
		VectorCopy( gun->s.angles2, rest );
		G_Mg42AimAt( gun, rest );

		if ( haveEnemy ) {
			if ( !st->mg42OutOfArcSince ) {
				st->mg42OutOfArcSince = level.time;
			} else if ( level.time - st->mg42OutOfArcSince > 750 && level.time >= st->mg42NextUnmountEventTime ) {
				st->scriptDenyEvent = qfalse;
				if ( ent->numScriptEvents > 0 ) {
					G_Script_ScriptEvent( ent, "forced_mg42_unmount", "" );
				}
				if ( !st->scriptDenyEvent ) {
					G_Mg42Dismount( gun );
					st->mountedGunEnt = -1;
					return qfalse;
				}
				st->mg42NextUnmountEventTime = level.time + 1500;
			}
		} else {
			st->mg42OutOfArcSince = 0;
		}
	}

	if ( cc ) {
		G_RtcwAiApplyLocomotionAnim( ent, st, cc,
			haveEnemy ? RTCW_ASTATE_COMBAT : RTCW_ASTATE_ALERT, RTCW_AMOVE_IDLE,
			( gun->s.eFlags & EF_FIRING ) ? RTCW_ACOND_FIRING : 0 );
	}
	return qtrue;
}

/* RTCW cast clients use crouchMaxZ; non-client AI needs the same collision
 * change explicitly, including a headroom check before standing again. */
static qboolean G_RtcwAiSetCrouchHull( gentity_t *ent, const rtcwAiCharDef_t *def, qboolean crouch ) {
	trace_t tr;
	vec3_t desiredMaxs;
	svRtcwAiState_t *st = &s_svAiStates[ent->s.number];
	float desiredZ = crouch ? def->maxs[2] - 16.0f : def->maxs[2];

	if ( crouch && st->routeCrouchTime == level.time && st->routeValid
		&& st->route.presenceType == PRESENCE_CROUCH && st->route.crouchMaxZ < desiredZ ) {
		desiredZ = st->route.crouchMaxZ;
	}
	/* This also guards expansion from navigation crouch to a taller scripted
	 * crouch while the actor still partly overlaps the low ceiling. */
	if ( ent->r.maxs[2] < desiredZ ) {
		VectorCopy( def->maxs, desiredMaxs );
		desiredMaxs[2] = desiredZ;
		trap_Trace( &tr, ent->r.currentOrigin, ent->r.mins, desiredMaxs,
			ent->r.currentOrigin, ent->s.number, ent->clipmask );
		if ( tr.startsolid || tr.allsolid ) {
			return qtrue;
		}
	}
	ent->r.maxs[2] = desiredZ;
	return crouch;
}

static gentity_t *G_RtcwAiMovementFireTarget( gentity_t *ent, svRtcwAiState_t *st, const vec3_t moveDir ) {
	gentity_t *target;
	vec3_t toEnemy;

	if ( st->scriptFireTargetEnt >= 0 && st->scriptFireTargetEnt < MAX_GENTITIES ) {
		target = &g_entities[st->scriptFireTargetEnt];
		if ( target->inuse ) {
			return target;
		}
	}
	if ( st->scriptGoalNoAttack || st->enemyNum < 0 || st->enemyNum >= MAX_GENTITIES ) {
		return NULL;
	}
	target = &g_entities[st->enemyNum];
	if ( !G_RtcwAiIsEnemy( ent, st, target ) ) {
		return NULL;
	}
	VectorSubtract( target->r.currentOrigin, ent->r.currentOrigin, toEnemy );
	if ( st->lastPainTime >= ent->scriptStatus.scriptStackChangeTime
		|| DotProduct( moveDir, toEnemy ) > 0.0f ) {
		return target;
	}
	return NULL;
}

static qboolean G_RtcwAiPauseScriptForInspection( gentity_t *ent, svRtcwAiState_t *st ) {
	gentity_t *body;
	if ( !st->inspectBodyEntPlusOne ) return qfalse;
	body = &g_entities[st->inspectBodyEntPlusOne - 1];
	if ( !body->inuse || !( body->s.eFlags & EF_DEAD ) || ( body->s.eFlags & EF_NODRAW )
		|| st->brainState != AI_BRAIN_RELAXED || st->scriptDenyEvent ) {
		if ( st->inspectOwnsScript && st->brainState != AI_BRAIN_DEAD
			&& !( ent->s.eFlags & EF_DEAD ) && ent->scriptStatus.scriptId == st->inspectEventScriptId )
			ent->scriptStatus = st->inspectScriptBackup;
		st->inspectBodyEntPlusOne = 0;
		st->inspectOwnsScript = qfalse;
		G_RtcwAiCancelNavigation( st );
		return qfalse;
	}
	if ( !st->inspectOwnsScript && ent->scriptStatus.scriptEventIndex < 0 ) {
		/* A delayed inspectbodystart handler has finished. Resume the saved
		 * patrol after investigation, not while approaching the corpse. */
		ent->scriptStatus = st->inspectScriptBackup;
		st->inspectOwnsScript = qtrue;
		st->inspectEventScriptId = ent->scriptStatus.scriptId;
	}
	if ( ent->scriptStatus.scriptId != st->inspectEventScriptId ) {
		/* A newly triggered mission sequence takes precedence. */
		st->inspectBodyEntPlusOne = 0;
		st->inspectOwnsScript = qfalse;
		return qfalse;
	}
	return st->inspectOwnsScript;
}

static void G_RtcwAiFindBody( gentity_t *ent, svRtcwAiState_t *st ) {
	int i;
	vec3_t forward;

	if ( st->inspectBodyEntPlusOne || st->scriptForceFire || st->mountedGunEnt >= 0
		|| level.time < st->inspectNextScanTime || st->aiState >= RTCW_ASTATE_COMBAT ) return;
	st->inspectNextScanTime = level.time + 500;
	AngleVectors( ent->r.currentAngles, forward, NULL, NULL );
	for ( i = MAX_CLIENTS; i < level.num_entities; i++ ) {
		gentity_t *body = &g_entities[i];
		vec3_t direction;
		float distance;
		if ( !body->inuse || body == ent || body->s.eType != ET_AI_CHARACTER
			|| !( body->s.eFlags & EF_DEAD ) || ( body->s.eFlags & EF_NODRAW )
			|| !body->aiName || !body->aiName[0] || G_IsRtcwFriendlyAi( body ) != st->friendly
			|| ( s_svInspectedBodies[ent->s.number][i / 32] & ( 1u << ( i & 31 ) ) ) ) continue;
		VectorSubtract( body->r.currentOrigin, ent->r.currentOrigin, direction );
		distance = VectorNormalize( direction );
		if ( distance > 650.0f || ( distance > st->innerDetectRadius && st->fovDeg < 360.0f
			&& DotProduct( direction, forward ) < cos( DEG2RAD( st->fovDeg * 0.5f ) ) )
			|| !G_RtcwAiHasLineOfSight( ent, body ) ) continue;
		s_svInspectedBodies[ent->s.number][i / 32] |= 1u << ( i & 31 );
		st->inspectScriptBackup = ent->scriptStatus;
		st->scriptDenyEvent = qfalse;
		G_Script_ScriptEvent( ent, "inspectbodystart", body->aiName );
		if ( !ent->inuse || st->scriptDenyEvent || st->brainState != AI_BRAIN_RELAXED ) return;
		st->inspectBodyEntPlusOne = i + 1;
		st->inspectOwnsScript = ent->scriptStatus.scriptId == st->inspectScriptBackup.scriptId;
		st->inspectEventScriptId = ent->scriptStatus.scriptId;
		G_RtcwAiCancelNavigation( st );
		st->crowdYieldUntil = st->crowdAvoidUntil = 0;
		if ( st->fovDeg < 220.0f ) st->fovDeg = 220.0f;
		if ( trap_Cvar_VariableIntegerValue( "g_debugAAS" ) ) G_Printf( "RTCW AI %s: investigating body %s\n", ent->aiName, body->aiName );
		return;
	}
}

static qboolean G_RtcwAiRunBodyInspection( gentity_t *ent, svRtcwAiState_t *st,
	const rtcwAiCharDef_t *def, const svRtcwCharCache_t *cc, float dt ) {
	gentity_t *body;
	vec3_t direction;
	float distance, routeDistance, speed;
	int routeStatus;
	if ( !G_RtcwAiPauseScriptForInspection( ent, st ) ) return qfalse;
	body = &g_entities[st->inspectBodyEntPlusOne - 1];
	VectorSubtract( body->r.currentOrigin, ent->r.currentOrigin, direction );
	direction[2] = 0.0f;
	distance = VectorNormalize( direction );
	ent->s.eFlags &= ~EF_FIRING;
	st->velocity[0] = st->velocity[1] = 0.0f;
	if ( distance <= 64.0f && fabs( body->r.currentOrigin[2] - ent->r.currentOrigin[2] ) <= 64.0f
		&& G_RtcwAiHasLineOfSight( ent, body ) ) {
		/* Completion is physical arrival, never a timer or a death broadcast.
		 * This event starts authored alarm/sniper sequences in assault.ai. */
		ent->scriptStatus = st->inspectScriptBackup;
		st->inspectBodyEntPlusOne = 0;
		st->inspectOwnsScript = qfalse;
		st->scriptDenyEvent = qfalse;
		G_RtcwAiCancelNavigation( st );
		if ( trap_Cvar_VariableIntegerValue( "g_debugAAS" ) ) G_Printf( "RTCW AI %s: reached body %s at %.0f %.0f %.0f\n",
			ent->aiName, body->aiName, ent->r.currentOrigin[0], ent->r.currentOrigin[1], ent->r.currentOrigin[2] );
		G_Script_ScriptEvent( ent, "inspectbodyend", body->aiName );
		return qtrue;
	}
	routeStatus = G_RtcwAiRouteDirection( ent, st, body->r.currentOrigin, direction, &routeDistance, body );
	if ( routeStatus != 0 ) {
		speed = G_RtcwAiGetActiveWalkSpeed( st, def, cc );
		if ( routeStatus > 0 && dt > 0.001f && speed * dt > routeDistance ) speed = routeDistance / dt;
		if ( ent->s.groundEntityNum != ENTITYNUM_NONE ) {
			st->velocity[0] = direction[0] * speed;
			st->velocity[1] = direction[1] * speed;
		}
		st->idealYaw = vectoyaw( direction );
		G_RtcwAiTurnTowardYaw( ent, st->idealYaw, def->yawSpeed, dt );
	}
	if ( cc ) G_RtcwAiApplyLocomotionAnim( ent, st, cc, RTCW_ASTATE_ALERT,
		routeStatus != 0 ? RTCW_AMOVE_WALK : RTCW_AMOVE_IDLE, 0 );
	return qtrue;
}

static void G_RtcwAiCheckRelaxedSight( gentity_t *ent, svRtcwAiState_t *st, const svRtcwCharCache_t *cc ) {
	int foundEnemy;

	/* Perception precedes both temporary yielding and scripted movement, so a
	 * newly seen enemy or its script can immediately cancel either activity. */
	if ( st->brainState == AI_BRAIN_RELAXED && level.time >= st->nosightEndTime ) {
		foundEnemy = G_RtcwAiFindBestEnemy( ent, st, 1350.0f );
		if ( foundEnemy >= 0 ) G_RtcwAiWakeToCombat( ent, st, cc, foundEnemy, qtrue );
		else G_RtcwAiFindBody( ent, st );
	}
}

static qboolean G_RtcwAiRunYield( gentity_t *ent, svRtcwAiState_t *st,
	const rtcwAiCharDef_t *def, const svRtcwCharCache_t *cc, float dt ) {
	vec3_t direction;
	float distance, speed;

	if ( st->crowdYieldUntil <= level.time || !G_RtcwAiCanYield( ent, st ) ) {
		st->crowdYieldUntil = 0;
		return qfalse;
	}
	VectorSubtract( st->crowdYieldGoal, ent->r.currentOrigin, direction );
	direction[2] = 0.0f;
	distance = VectorNormalize( direction );
	if ( distance < 4.0f || ( level.time >= st->crowdNextTime
		&& !G_RtcwAiCrowdStepClear( ent, st->crowdYieldGoal ) ) ) {
		st->crowdYieldUntil = 0;
		return qfalse;
	}
	if ( level.time >= st->crowdNextTime ) st->crowdNextTime = level.time + 200;
	if ( cc ) G_RtcwAiApplyLocomotionAnim( ent, st, cc, st->aiState, RTCW_AMOVE_WALK, 0 );
	speed = G_RtcwAiGetActiveWalkSpeed( st, def, cc );
	if ( dt > 0.001f && speed * dt > distance ) speed = distance / dt;
	st->velocity[0] = direction[0] * speed;
	st->velocity[1] = direction[1] * speed;
	st->idealYaw = vectoyaw( direction );
	G_RtcwAiTurnTowardYaw( ent, st->idealYaw, def->yawSpeed, dt );
	return qtrue;
}

static qboolean G_RtcwRunScriptedOverride( gentity_t *ent, svRtcwAiState_t *st,
	const rtcwAiCharDef_t *def, const svRtcwCharCache_t *cc, float dt )
{
	qboolean onGround = ( ent->s.groundEntityNum != ENTITYNUM_NONE );

	if ( G_RtcwAiRunBodyInspection( ent, st, def, cc, dt ) ) return qtrue;

	if ( st->scriptForceFire ) {
		if ( ent->scriptStatus.scriptEventIndex < 0 || st->scriptFireStepKey != G_RtcwScriptStepKey( ent ) ) {
			st->scriptForceFire = qfalse;
			st->scriptFireTargetEnt = -1;
			ent->s.eFlags &= ~EF_FIRING;
		} else {
			gentity_t *target = &g_entities[st->scriptFireTargetEnt];
			st->velocity[0] = st->velocity[1] = 0.0f;
			if ( target->inuse ) {
				vec3_t targetPoint, direction, angles;
				G_RtcwAiTargetPoint( target, targetPoint );
				VectorSubtract( targetPoint, ent->r.currentOrigin, direction );
				direction[2] -= 30.0f;
				vectoangles( direction, angles );
				st->idealYaw = angles[YAW];
				G_RtcwAiTurnTowardYaw( ent, st->idealYaw, def->yawSpeed, dt );
				ent->s.angles2[PITCH] = Com_Clamp( -45, 45, AngleNormalize180( angles[PITCH] ) );
				if ( cc ) G_RtcwAiApplyLocomotionAnim( ent, st, cc, RTCW_ASTATE_ALERT, RTCW_AMOVE_IDLE, 0 );
				/* Authored fire can target non-solid aim points beyond cover.
				 * The projectile/world trace and friendly-fire check still apply. */
				G_RtcwAiRunWeaponFire( ent, st, cc, target, qtrue, VectorLength( direction ), qtrue );
			}
			return qtrue;
		}
	}

	/* 1. Active scripted marker locomotion (walktomarker / runtomarker / gotomarker) */
	if ( ent->scriptStatus.scriptEventIndex >= 0
		&& st->scriptGoalEnt >= 0 && st->scriptGoalEnt < MAX_GENTITIES
		&& st->scriptGoalStepKey == G_RtcwScriptStepKey( ent ) ) {
		gentity_t *goal = &g_entities[st->scriptGoalEnt];
		if ( goal->inuse ) {
			vec3_t goalOrigin, toGoal, flatDir, right, steer;
			float dist2d, moveSpd, routeDistance = 0.0f, stopDistance;
			int routeStatus;
			gentity_t *fireTarget;

			ent->s.eFlags &= ~EF_FIRING;
			VectorClear( ent->s.angles2 );
			if ( goal->s.eType == ET_MG42 ) {
				G_Mg42GunnerPosition( goal, goalOrigin );
			} else {
				VectorCopy( goal->r.currentOrigin, goalOrigin );
			}
			VectorSubtract( goalOrigin, ent->r.currentOrigin, toGoal );
			VectorSet( flatDir, toGoal[0], toGoal[1], 0.0f );
			dist2d = VectorNormalize( flatDir );
			fireTarget = G_RtcwAiMovementFireTarget( ent, st, flatDir );
			routeStatus = G_RtcwAiRouteDirection( ent, st, goalOrigin, flatDir, &routeDistance, goal );
			stopDistance = st->scriptGoalCast ? 64.0f : 0.0f;
			if ( routeStatus > 0 && ( dist2d > 128.0f
				|| !G_RtcwAiNearbyGoalClear( ent, st, goalOrigin, goal ) ) ) stopDistance = 0.0f;
			if ( routeStatus > 0 && routeStatus != RTCW_ROUTE_EXPLICIT
				&& onGround && !st->scriptGoalCast && goal->classname
				&& !Q_stricmp( goal->classname, "ai_marker" ) ) {
				G_RtcwAiAvoidMarkerBodies( ent, st, flatDir, &routeDistance );
			}

			if ( ( routeStatus < 0 && dist2d > 2.0f ) || ( routeStatus > 0 && routeDistance > 0.1f ) ) {
				VectorCopy( flatDir, steer );
				if ( routeStatus < 0 && level.time < st->blockedTime ) {
					AngleVectors( ent->r.currentAngles, NULL, right, NULL );
					VectorMA( steer, 0.72f * st->strafeSign, right, steer );
					VectorNormalize( steer );
				}
				st->idealYaw = vectoyaw( steer );
				if ( fireTarget ) {
					vec3_t lookDir, lookAngles;
					VectorSubtract( fireTarget->r.currentOrigin, ent->r.currentOrigin, lookDir );
					vectoangles( lookDir, lookAngles );
					st->idealYaw = lookAngles[YAW];
					ent->s.angles2[PITCH] = Com_Clamp( -32, 32, AngleNormalize180( lookAngles[PITCH] ) );
				}
				G_RtcwAiTurnTowardYaw( ent, st->idealYaw, def->yawSpeed * 1.15f, dt );
				{
					qboolean doCrouch = G_RtcwAiSetCrouchHull( ent, def,
						st->scriptGoalCrouch || st->scriptMoveMode == 2 || st->routeCrouchTime == level.time );
					qboolean doWalk = ( st->scriptGoalWalk || st->scriptMoveMode == 1 ) ? qtrue : qfalse;

					if ( cc ) {
						G_RtcwAiApplyLocomotionAnim( ent, st, cc,
							( doWalk || doCrouch ) ? st->aiState : RTCW_ASTATE_ALERT,
							doCrouch ? RTCW_AMOVE_WALKCR : ( doWalk ? RTCW_AMOVE_WALK : RTCW_AMOVE_RUN ), 0 );
					}
					if ( onGround ) {
						if ( doWalk || doCrouch ) {
							moveSpd = G_RtcwAiGetActiveWalkSpeed( st, def, cc );
						} else if ( ( st->charId == RTCW_AICHAR_PROTOSOLDIER || st->charId == RTCW_AICHAR_SUPERSOLDIER )
							&& cc && st->legsAnimIdx >= 0 && st->legsAnimIdx < cc->animTable.numAnims
							&& cc->animTable.anims[st->legsAnimIdx].moveSpeed > 0 ) {
							moveSpd = (float)cc->animTable.anims[st->legsAnimIdx].moveSpeed;
						} else {
							moveSpd = def->runSpeed;
						}
						if ( !st->scriptGoalNoStop && dt > 0.001f
							&& ( routeStatus < 0 || routeStatus == RTCW_ROUTE_EXPLICIT
								|| !st->route.reachability || stopDistance > 0.0f )
							&& moveSpd * dt > dist2d - stopDistance ) {
							moveSpd = ( dist2d - stopDistance ) / dt;
							if ( moveSpd < 0.0f ) moveSpd = 0.0f;
						}
						if ( routeStatus > 0 && dt > 0.001f && moveSpd * dt > routeDistance ) moveSpd = routeDistance / dt;
						st->velocity[0] = steer[0] * moveSpd;
						st->velocity[1] = steer[1] * moveSpd;
					}
				}
			} else if ( onGround ) {
				qboolean doCrouch = G_RtcwAiSetCrouchHull( ent, def,
					st->scriptGoalCrouch || st->scriptMoveMode == 2 || st->routeCrouchTime == level.time );
				st->velocity[0] = 0.0f;
				st->velocity[1] = 0.0f;
				if ( cc ) G_RtcwAiApplyLocomotionAnim( ent, st, cc, st->aiState,
					doCrouch ? RTCW_AMOVE_IDLECR : RTCW_AMOVE_IDLE, 0 );
			}
			if ( fireTarget && !st->scriptGoalNoAttack && level.time >= st->noattackEndTime ) {
				G_RtcwAiRunWeaponFire( ent, st, cc, fireTarget,
					G_RtcwAiHasLineOfSight( ent, fireTarget ),
					Distance( ent->r.currentOrigin, fireTarget->r.currentOrigin ), qtrue );
			}
			return qtrue;
		}
		st->scriptGoalEnt = -1;
	}

	/* 2. Active scripted animation playback (playanim ... [forever]) */
	if ( ent->scriptStatus.scriptEventIndex >= 0
		&& ( st->scriptAnimForever || level.time < st->scriptAnimEndTime ) ) {
		ent->s.eFlags &= ~EF_FIRING;
		VectorClear( ent->s.angles2 );
		if ( onGround ) {
			st->velocity[0] = 0.0f;
			st->velocity[1] = 0.0f;
		}
		if ( st->scriptLookEnt >= 0 && st->scriptLookEnt < MAX_GENTITIES && g_entities[st->scriptLookEnt].inuse ) {
			vec3_t toLook;
			VectorSubtract( g_entities[st->scriptLookEnt].r.currentOrigin, ent->r.currentOrigin, toLook );
			toLook[2] = 0.0f;
			if ( VectorNormalize( toLook ) > 1.0f ) {
				st->idealYaw = vectoyaw( toLook );
			}
		}
		G_RtcwAiTurnTowardYaw( ent, st->idealYaw, def->yawSpeed, dt );
		if ( cc && st->scriptAnimIndex >= 0 ) {
			if ( st->scriptAnimBodyPart == 0 || st->scriptAnimBodyPart == 2 ) {
				st->legsLockEndTime = level.time + 200;
				G_RtcwAiSetLegsAnim( ent, st, cc, st->scriptAnimIndex, qfalse, 200 );
			}
			if ( st->scriptAnimBodyPart == 1 || st->scriptAnimBodyPart == 2 ) {
				st->torsoLockEndTime = level.time + 200;
				G_RtcwAiSetTorsoAnim( ent, st, cc, st->scriptAnimIndex, qfalse, 200 );
			}
		}
		return qtrue;
	}

	/* 3. Active scripted wait while relaxed (or while looking at a dialogue/inspection target) */
	if ( ent->scriptStatus.scriptEventIndex >= 0
		&& ( st->scriptWaitForever || level.time < st->scriptWaitEndTime )
		&& ( st->scriptFollowEnt < 0 || st->scriptWaitNoMove )
		&& ( st->brainState == AI_BRAIN_RELAXED || level.time < st->noattackEndTime ) ) {
		ent->s.eFlags &= ~EF_FIRING;
		VectorClear( ent->s.angles2 );
		if ( onGround ) {
			st->velocity[0] = 0.0f;
			st->velocity[1] = 0.0f;
		}
		if ( st->scriptLookEnt >= 0 && st->scriptLookEnt < MAX_GENTITIES && g_entities[st->scriptLookEnt].inuse ) {
			vec3_t toLook;
			VectorSubtract( g_entities[st->scriptLookEnt].r.currentOrigin, ent->r.currentOrigin, toLook );
			toLook[2] = 0.0f;
			if ( VectorNormalize( toLook ) > 1.0f ) {
				st->idealYaw = vectoyaw( toLook );
			}
		}
		G_RtcwAiTurnTowardYaw( ent, st->idealYaw, def->yawSpeed, dt );
		if ( cc ) {
			G_RtcwAiApplyLocomotionAnim( ent, st, cc,
				( st->aiState == RTCW_ASTATE_ALERT ) ? RTCW_ASTATE_ALERT : RTCW_ASTATE_RELAXED,
				RTCW_AMOVE_IDLE, 0 );
		}
		return qtrue;
	}

	return qfalse;
}

/* AAS controls intent, while the ordinary full-hull slide mover applies every
 * displacement. Keep special traversal alive across intermediate route changes. */
static void G_RtcwAiRunNavigation( gentity_t *ent, svRtcwAiState_t *st,
	const rtcwAiCharDef_t *def, const svRtcwCharCache_t *cc, float dt ) {
	const aas_actorroute_t *route = NULL;
	float speed = (float)sqrt( st->velocity[0] * st->velocity[0] + st->velocity[1] * st->velocity[1] );
	int anim = -1;

	if ( st->brainState != AI_BRAIN_DEAD && !( ent->s.eFlags & EF_DEAD )
		&& st->mountedGunEnt < 0 && level.time >= st->knockbackEndTime
		&& ( st->action == AI_ACT_NONE || st->action == AI_ACT_RELOAD )
		&& !st->routeExplicit
		&& ( st->nav.phase || ( st->routeUsedTime == level.time && st->routeValid && !st->routeLocal ) ) ) route = &st->route;
	if ( speed < 1 ) speed = st->scriptGoalWalk ? G_RtcwAiGetActiveWalkSpeed( st, def, cc ) : def->runSpeed;
	st->navFlags = G_RtcwNavUpdate( ent, &st->nav, route, st->velocity, speed, dt );
	if ( st->navFlags & RTCW_NAV_COMPLETE ) st->routeNextTime = 0;
	if ( !( st->navFlags & RTCW_NAV_CONTROLLED ) ) return;
	st->crowdAvoidUntil = st->crowdYieldUntil = 0;
	if ( st->velocity[0] * st->velocity[0] + st->velocity[1] * st->velocity[1] > 4 ) {
		st->idealYaw = vectoyaw( st->velocity );
		G_RtcwAiTurnTowardYaw( ent, st->idealYaw, def->yawSpeed, dt );
	}
	if ( !cc || st->scriptAnimForever || level.time < st->scriptAnimEndTime ) return;
	if ( st->nav.travelType == TRAVEL_LADDER && st->nav.phase == 2 ) {
		anim = G_RtcwFindNonEmptyAnim( &cc->animTable, st->velocity[2] >= 0 ? "climb_up" : "climb_down" );
		if ( anim >= 0 ) G_RtcwAiSetTorsoAnim( ent, st, cc, anim, qfalse, 100 );
	} else if ( st->nav.travelType == TRAVEL_SWIM ) {
		anim = G_RtcwFindNonEmptyAnim( &cc->animTable, "legs_swim" );
	} else if ( st->nav.phase == 2 && ( st->nav.travelType == TRAVEL_JUMP
		|| st->nav.travelType == TRAVEL_BARRIERJUMP || st->nav.travelType == TRAVEL_WATERJUMP ) ) {
		anim = cc->animLegsJump;
	}
	if ( anim >= 0 ) G_RtcwAiSetLegsAnim( ent, st, cc, anim, qfalse, 100 );
}

void G_RunRtcwAiCharacter( gentity_t *ent ) {
	svRtcwAiState_t *st;
	const rtcwAiCharDef_t *def;
	const svRtcwCharCache_t *cc;
	int msec;
	float dt;
	qboolean cleanMove;

	if ( !ent || !ent->inuse || ent->s.number < 0 || ent->s.number >= MAX_GENTITIES ) {
		return;
	}

	msec = level.time - level.previousTime;
	if ( msec <= 0 ) {
		msec = 50;
	} else if ( msec > 200 ) {
		msec = 200;
	}
	dt = (float)msec * 0.001f;

	st = &s_svAiStates[ent->s.number];
	def = BG_RtcwGetAiCharDef( ent->s.modelindex );
	if ( !def ) {
		return;
	}
	cc = G_RtcwEnsureCharCache( def->charId );

	if ( !st->active ) {
		rtcwAiWeaponProfile_t initProf;
		Com_Memset( st, 0, sizeof( *st ) );
		st->active = qtrue;
		st->charId = def->charId;
		st->maxHealth = ( ent->health > 0 ) ? ent->health : def->defaultHealth;
		st->friendly = G_IsRtcwFriendlyAi( ent );
		st->idealYaw = ent->r.currentAngles[YAW];
		st->enemyNum = -1;
		st->leaderEntNum = -1;
		st->scriptFollowEnt = -1;
		st->scriptGoalEnt = -1;
		st->scriptFireTargetEnt = -1;
		st->scriptLookEnt = -1;
		st->scriptAnimIndex = -1;
		st->mountedGunEnt = -1;
		st->fovDeg = 360.0f;
		st->innerDetectRadius = 160.0f;
		st->aimAccuracy = 0.5f;
		st->hearingScale = 1.0f;
		st->tactical = G_RtcwAiDefaultTactical( st->charId );
		st->strafeSign = 1.0f;
		st->legsAnimIdx = cc ? cc->animLegsIdle : -1;
		st->torsoAnimIdx = cc ? cc->animTorsoStand : -1;
		if ( G_RtcwGetAiWeaponProfile( ent->s.weapon, &initProf ) ) {
			st->clipAmmo = initProf.clipSize;
		}
	}

	// Death events can wait before alerting corpse brushes or failing a mission.
	if ( ent->scriptEvents && !G_RtcwAiPauseScriptForInspection( ent, st ) ) {
		G_Script_ScriptRun( ent );
		if ( !ent->inuse ) return;
	}

	st->frameStartYaw = ent->r.currentAngles[YAW];
	if ( st->brainState != AI_BRAIN_DEAD && !( ent->s.eFlags & EF_DEAD ) ) {

		if ( level.time < st->knockbackEndTime ) {
			ent->s.eFlags &= ~EF_FIRING;
		}
		if ( st->mountedGunEnt >= 0 || level.time < st->knockbackEndTime ) {
			st->crowdYieldUntil = 0;
			st->crowdAvoidUntil = 0;
		}
		if ( !( st->mountedGunEnt >= 0 && G_RtcwRunMountedGunBrain( ent, st, def, cc, dt ) )
			&& level.time >= st->knockbackEndTime ) {
			G_RtcwAiCheckRelaxedSight( ent, st, cc );
			if ( !G_RtcwAiRunYield( ent, st, def, cc, dt )
				&& !G_RtcwRunScriptedOverride( ent, st, def, cc, dt ) ) {
				if ( st->charId == RTCW_AICHAR_LOPER && cc ) {
					G_RtcwRunLoperBrain( ent, st, def, cc, dt );
				} else if ( ( st->charId == RTCW_AICHAR_HELGA || st->charId == RTCW_AICHAR_HEINRICH ) && cc ) {
					G_RtcwRunBossBrain( ent, st, def, cc, dt );
				} else if ( ( st->charId == RTCW_AICHAR_ZOMBIE || st->charId == RTCW_AICHAR_WARZOMBIE
					|| st->charId == RTCW_AICHAR_DARKKNIGHT || st->charId == RTCW_AICHAR_FEMZOMBIE ) && cc ) {
					G_RtcwRunZombieBrain( ent, st, def, cc, dt );
				} else if ( cc ) {
					G_RtcwRunHumanBrain( ent, st, def, cc, dt );
				}
			}
		}

		if ( level.time < st->electricZapEndTime ) {
			ent->s.generic1 |= RTCW_AIFLAG_ELECTRIC_ZAP;
		} else {
			ent->s.generic1 &= ~RTCW_AIFLAG_ELECTRIC_ZAP;
		}
		if ( level.time < st->groundZapEndTime ) {
			ent->s.generic1 |= RTCW_AIFLAG_GROUND_ZAP;
		} else {
			ent->s.generic1 &= ~RTCW_AIFLAG_GROUND_ZAP;
		}
	}

	if ( st->brainState != AI_BRAIN_DEAD && !( ent->s.eFlags & EF_DEAD )
		&& st->routeCrouchTime != level.time
		&& !( st->scriptGoalEnt >= 0
			&& st->scriptGoalStepKey == G_RtcwScriptStepKey( ent )
			&& ( st->scriptGoalCrouch || st->scriptMoveMode == 2 ) ) ) {
		if ( G_RtcwAiSetCrouchHull( ent, def, qfalse ) && cc ) {
			G_RtcwAiApplyLocomotionAnim( ent, st, cc, st->animState,
				VectorLengthSquared( st->velocity ) > 100.0f ? RTCW_AMOVE_WALKCR : RTCW_AMOVE_IDLECR, 0 );
		}
	}
	G_RtcwAiRunNavigation( ent, st, def, cc, dt );
	cleanMove = G_RtcwAiStepSlideMove( ent, st, dt );
	if ( st->brainState != AI_BRAIN_DEAD && !( ent->s.eFlags & EF_DEAD ) ) {
		G_RtcwAiTouchDoorTriggers( ent );
	}
	if ( !cleanMove && st->brainState != AI_BRAIN_DEAD && st->action == AI_ACT_NONE ) {
		if ( level.time >= st->blockedTime ) {
			st->strafeSign = ( rand() & 1 ) ? 1.0f : -1.0f;
		}
		st->blockedTime = level.time + 450;
	}
	G_RtcwAiUpdateHeadLook( ent, st );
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
			outOrigin[2] = tr.endpos[2] + ( floorOffsetZ + mins[2] );
		} else {
			outOrigin[2] = tr.endpos[2] + floorOffsetZ;
		}
	}

	VectorClear( outAngles );
	outAngles[YAW] = AngleNormalize360( viewYawAngles[YAW] + 180.0f );
}

static gentity_t *G_RtcwMaterializeCharacterOnEntity( gentity_t *ai,
	const vec3_t origin, const vec3_t angles, rtcwAiChar_t charId,
	int weaponOverride, int skinOverrideIdx, qboolean friendly, qboolean mapScripted )
{
	const rtcwAiCharDef_t *def;
	const svRtcwCharCache_t *cc;
	svRtcwAiState_t *st;
	int chosenWeapon;
	int baseFrame = 0;
	int legsAnimIdx = -1;
	int torsoAnimIdx = -1;
	vec3_t placeOrigin;

	def = BG_RtcwGetAiCharDef( (int)charId );
	if ( !def || !ai ) {
		return NULL;
	}

	chosenWeapon = ( weaponOverride >= 0 ) ? weaponOverride : def->defaultWeapon;
	if ( !def->isSkeletal && chosenWeapon == WP_MACHINEGUN
		&& !G_RtcwFileExists( "models/weapons2/machinegun/machinegun.md3" )
		&& G_RtcwFileExists( "models/weapons2/mp40/mp40.md3" ) ) {
		chosenWeapon = WP_MP40;
	}
	if ( chosenWeapon > WP_NONE ) {
		gitem_t *wItem = BG_FindItemForWeapon( (weapon_t)chosenWeapon );
		if ( wItem ) {
			G_EnsureItemRegistered( wItem );
		}
	}
	cc = G_RtcwEnsureCharCache( charId );
	if ( cc && cc->animTable.valid ) {
		baseFrame = cc->animTable.baseFrame;
		legsAnimIdx = cc->animLegsIdle;
		torsoAnimIdx = cc->animTorsoStand;
		if ( cc->animScript ) {
			rtcwAnimQuery_t initQ;
			int sLegs = -1, sTorso = -1;
			Com_Memset( &initQ, 0, sizeof( initQ ) );
			initQ.state = RTCW_ASTATE_RELAXED;
			initQ.moveType = RTCW_AMOVE_IDLE;
			initQ.weapon = chosenWeapon;
			if ( ( charId == RTCW_AICHAR_ZOMBIE || charId == RTCW_AICHAR_WARZOMBIE ) && initQ.weapon == WP_NONE ) {
				initQ.weapon = RTCW_MONSTER_WEAP_3;
			}
			if ( G_RtcwSelectMoveAnim( cc->animScript, &cc->animTable, &initQ, &sLegs, &sTorso ) ) {
				if ( sLegs >= 0 ) legsAnimIdx = sLegs;
				if ( sTorso >= 0 ) torsoAnimIdx = sTorso;
			}
		}
	}

	ai->r.svFlags &= ~SVF_NOCLIENT;
	ai->s.eType = ET_AI_CHARACTER;
	ai->s.eFlags = 0;
	ai->s.modelindex = (int)charId;
	ai->s.modelindex2 = skinOverrideIdx;
	ai->s.weapon = chosenWeapon;
	ai->s.generic1 = friendly ? RTCW_AIFLAG_FRIENDLY : 0;
	ai->s.otherEntityNum = ENTITYNUM_NONE;
	ai->s.groundEntityNum = ENTITYNUM_WORLD;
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
	ai->takedamage = qtrue;
	ai->pain = G_RtcwAiPain;
	ai->die = G_RtcwAiDie;
	ai->use = NULL;

	VectorCopy( origin, placeOrigin );
	if ( mapScripted ) {
		vec3_t downDest;
		trace_t tr;
		placeOrigin[2] += 1.0f;
		VectorSet( downDest, placeOrigin[0], placeOrigin[1], placeOrigin[2] - 96.0f );
		trap_Trace( &tr, placeOrigin, ai->r.mins, ai->r.maxs, downDest, ai->s.number, MASK_PLAYERSOLID );
		if ( !tr.startsolid && !tr.allsolid && tr.fraction < 1.0f ) {
			VectorCopy( tr.endpos, placeOrigin );
		}
	}

	G_SetOrigin( ai, placeOrigin );
	G_SetAngle( ai, (float *)angles );
	VectorCopy( angles, ai->r.currentAngles );
	VectorCopy( angles, ai->s.angles );
	ai->s.pos.trType = TR_INTERPOLATE;
	ai->s.apos.trType = TR_INTERPOLATE;
	trap_LinkEntity( ai );

	if ( ai->s.number >= 0 && ai->s.number < MAX_GENTITIES ) {
		G_RtcwClearAiState( ai );
		st = &s_svAiStates[ai->s.number];
		Com_Memset( st, 0, sizeof( *st ) );
		st->active = qtrue;
		st->charId = charId;
		st->maxHealth = ( ai->health > 0 ) ? ai->health : def->defaultHealth;
		st->friendly = friendly;
		st->mapScripted = mapScripted;
		st->brainState = AI_BRAIN_RELAXED;
		st->aiState = RTCW_ASTATE_RELAXED;
		st->animState = RTCW_ASTATE_RELAXED;
		st->animMoveType = RTCW_AMOVE_IDLE;
		st->idealYaw = angles[YAW];
		st->enemyNum = -1;
		st->leaderEntNum = -1;
		st->scriptFollowEnt = -1;
		st->scriptGoalEnt = -1;
		st->scriptFireTargetEnt = -1;
		st->scriptLookEnt = -1;
		st->scriptAnimIndex = -1;
		st->mountedGunEnt = -1;
		st->fovDeg = mapScripted ? 110.0f : 360.0f;
		st->innerDetectRadius = mapScripted ? 192.0f : 256.0f;
		st->aimAccuracy = 0.5f;
		st->hearingScale = 1.0f;
		st->tactical = G_RtcwAiDefaultTactical( st->charId );
		st->strafeSign = ( rand() & 1 ) ? 1.0f : -1.0f;
		st->legsAnimIdx = legsAnimIdx;
		st->torsoAnimIdx = torsoAnimIdx;
		{
			rtcwAiWeaponProfile_t initProf;
			if ( G_RtcwGetAiWeaponProfile( chosenWeapon, &initProf ) ) {
				st->clipAmmo = initProf.clipSize;
			}
		}
	}

	return ai;
}

gentity_t *G_SpawnRtcwCharacterEntity( const vec3_t origin, const vec3_t angles,
	rtcwAiChar_t charId, int weaponOverride, qboolean friendly )
{
	const rtcwAiCharDef_t *def = BG_RtcwGetAiCharDef( (int)charId );
	gentity_t *ai;

	if ( !def ) {
		return NULL;
	}
	ai = G_Spawn();
	ai->classname = (char *)def->classname;
	return G_RtcwMaterializeCharacterOnEntity( ai, origin, angles, charId, weaponOverride, 0, friendly, qfalse );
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
	char prefixed[MAX_QPATH];

	if ( !arg || !arg[0] ) {
		return -1;
	}
	if ( !Q_stricmp( arg, "none" ) || !Q_stricmp( arg, "unarmed" ) ) {
		return WP_NONE;
	}

	item = BG_FindItemForWeaponAlias( arg, G_DetectActiveVfsGame(), qfalse );
	if ( item && item->giType == IT_WEAPON ) {
		return item->giTag;
	}

	Com_sprintf( prefixed, sizeof( prefixed ), "wp_%s", arg );
	item = BG_FindItemForWeaponAlias( prefixed, G_DetectActiveVfsGame(), qfalse );
	if ( item && item->giType == IT_WEAPON ) {
		return item->giTag;
	}

	if ( !Q_stricmp( arg, "mp40" ) ) return WP_MP40;
	if ( !Q_stricmp( arg, "thompson" ) ) return WP_THOMPSON;
	if ( !Q_stricmp( arg, "sten" ) ) return WP_STEN;
	if ( !Q_stricmp( arg, "mauser" ) || !Q_stricmp( arg, "rifle" ) ) return WP_MAUSER;
	if ( !Q_stricmp( arg, "sniper" ) || !Q_stricmp( arg, "sniperrifle" ) ) return WP_SNIPERRIFLE;
	if ( !Q_stricmp( arg, "garand" ) || !Q_stricmp( arg, "snooper" ) ) return WP_GARAND;
	if ( !Q_stricmp( arg, "fg42" ) ) return WP_FG42;
	if ( !Q_stricmp( arg, "luger" ) || !Q_stricmp( arg, "pistol" ) ) return WP_LUGER;
	if ( !Q_stricmp( arg, "silencer" ) || !Q_stricmp( arg, "sp5" ) ) return WP_SILENCER;
	if ( !Q_stricmp( arg, "colt" ) ) return WP_COLT;
	if ( !Q_stricmp( arg, "akimbo" ) ) return WP_AKIMBO;
	if ( !Q_stricmp( arg, "panzer" ) || !Q_stricmp( arg, "panzerfaust" ) ) return WP_PANZERFAUST;
	if ( !Q_stricmp( arg, "venom" ) ) return WP_VENOM;
	if ( !Q_stricmp( arg, "flamer" ) || !Q_stricmp( arg, "flamethrower" ) ) return WP_FLAMETHROWER;
	if ( !Q_stricmp( arg, "tesla" ) ) return WP_TESLA;
	if ( !Q_stricmp( arg, "knife" ) ) return WP_RTCW_KNIFE;

	return -1;
}

static void G_CmdSpawnInternal( gentity_t *ent, qboolean forceFriendly ) {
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
		if ( forceFriendly ) {
			trap_SendServerCommand( ent - g_entities,
				"print \"Usage: /spawn_friend <ai_character | sarge> [weapon] [passive]\n\"" );
		} else {
			trap_SendServerCommand( ent - g_entities,
				"print \"Usage: /spawn <model_path | ai_character | item_or_weapon | prop_classname> [frame|weapon|passive]\n\"" );
		}
		return;
	}

	trap_Argv( 1, arg1, sizeof( arg1 ) );
	arg2[0] = '\0';
	if ( trap_Argc() >= 3 ) {
		trap_Argv( 2, arg2, sizeof( arg2 ) );
	}

	if ( !forceFriendly && G_RtcwLooksLikeModelPath( arg1 ) ) {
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

	charId = BG_RtcwFindAiCharByName( arg1 );
	if ( charId != RTCW_AICHAR_NONE ) {
		const rtcwAiCharDef_t *def = BG_RtcwGetAiCharDef( (int)charId );
		char arg3[MAX_QPATH];
		char checkModel[MAX_QPATH];
		qboolean passive = qfalse;
		qboolean friendly = forceFriendly;
		int weapOverride = -1;
		float spawnDist = ( def->maxs[0] > 24.0f ) ? 156.0f : 132.0f;
		gentity_t *ai;
		int argIdx;

		if ( def->isSkeletal ) {
			Com_sprintf( checkModel, sizeof( checkModel ), "models/players/%s/body.mds", def->modelDir );
		} else {
			Com_sprintf( checkModel, sizeof( checkModel ), "models/players/%s/lower.md3", def->modelDir );
		}
		if ( !G_RtcwFileExists( checkModel ) ) {
			trap_SendServerCommand( ent - g_entities,
				va( "print \"/%s: '%s' (%s) not found in VFS (mount both games with --game rtcw,q3)\n\"",
					forceFriendly ? "spawn_friend" : "spawn", arg1, checkModel ) );
			return;
		}

		for ( argIdx = 2; argIdx < trap_Argc(); argIdx++ ) {
			trap_Argv( argIdx, arg3, sizeof( arg3 ) );
			if ( !arg3[0] ) {
				continue;
			}
			if ( !Q_stricmp( arg3, "passive" ) || !Q_stricmp( arg3, "idle" ) ) {
				passive = qtrue;
			} else if ( !Q_stricmp( arg3, "friend" ) || !Q_stricmp( arg3, "friendly" ) ) {
				friendly = qtrue;
			} else {
				int resolvedW = G_RtcwResolveWeaponArg( arg3 );
				if ( resolvedW >= 0 ) {
					weapOverride = resolvedW;
				}
			}
		}

		G_RtcwFindSpawnPointInFront( ent, spawnDist, def->mins, def->maxs, -def->mins[2], spawnOrigin, spawnAngles );
		ai = G_SpawnRtcwCharacterEntity( spawnOrigin, spawnAngles, charId, weapOverride, friendly );
		if ( ai ) {
			const char *weapLabel = "";
			char weapTag[64];
			weapTag[0] = '\0';
			if ( ai->s.weapon > WP_NONE ) {
				gitem_t *wi = BG_FindItemForWeapon( (weapon_t)ai->s.weapon );
				if ( wi && wi->pickup_name ) {
					Com_sprintf( weapTag, sizeof( weapTag ), " [%s]", wi->pickup_name );
					weapLabel = weapTag;
				}
			}
			if ( ai->s.number >= 0 && ai->s.number < MAX_GENTITIES ) {
				if ( friendly ) {
					s_svAiStates[ai->s.number].leaderEntNum = (int)( ent - g_entities );
				}
				if ( passive ) {
					s_svAiStates[ai->s.number].passive = qtrue;
				}
			}
			trap_SendServerCommand( ent - g_entities,
				va( "print \"Spawned %s%s (%s)%s%s%s at (%.0f %.0f %.0f)\n\"",
					friendly ? "Friendly " : "",
					def->displayName, def->classname, weapLabel,
					( friendly && !passive ) ? " [following player]" : "",
					passive ? " [passive]" : "",
					spawnOrigin[0], spawnOrigin[1], spawnOrigin[2] ) );
		}
		return;
	}

	if ( forceFriendly ) {
		trap_SendServerCommand( ent - g_entities,
			va( "print \"/spawn_friend: unknown character '%s'\n\"", arg1 ) );
		return;
	}

	item = G_RtcwFindSpawnableItem( arg1 );
	if ( item ) {
		vec3_t iMins = { -15.0f, -15.0f, -15.0f };
		vec3_t iMaxs = { 15.0f, 15.0f, 15.0f };
		gentity_t *dropped;

		G_EnsureItemRegistered( item );

		G_RtcwFindSpawnPointInFront( ent, 96.0f, iMins, iMaxs, 16.0f, spawnOrigin, spawnAngles );
		dropped = LaunchItem( item, spawnOrigin, vec3_origin );
		if ( dropped ) {
			dropped->nextthink = 0;
			trap_SendServerCommand( ent - g_entities,
				va( "print \"Spawned pickup '%s' (%s) at (%.0f %.0f %.0f)\n\"",
					item->pickup_name ? item->pickup_name : item->classname,
					item->classname, spawnOrigin[0], spawnOrigin[1], spawnOrigin[2] ) );
		}
		return;
	}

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

void Cmd_Spawn_f( gentity_t *ent ) {
	char name[MAX_QPATH];

	trap_Argv( 1, name, sizeof( name ) );
	if ( G_CodActorSpawnCommand( ent, name ) ) {
		return;
	}
	G_CmdSpawnInternal( ent, qfalse );
}

void Cmd_SpawnFriend_f( gentity_t *ent ) {
	G_CmdSpawnInternal( ent, qtrue );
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
		if ( ( check->s.eType == ET_AI_CHARACTER && !s_svAiStates[check->s.number].mapScripted )
			|| ( check->classname && ( !Q_stricmp( check->classname, "spawned_model_preview" )
				|| !Q_stricmp( check->classname, "spawned_cod_actor" )
				|| !Q_stricmp( check->classname, "zombie_spirit_skull" ) ) )
			|| ( check->s.eType == ET_ITEM && ( check->flags & FL_DROPPED_ITEM ) ) ) {
			if ( check->s.number >= 0 && check->s.number < MAX_GENTITIES ) {
				s_svAiStates[check->s.number].active = qfalse;
			}
			G_FreeEntity( check );
			removed++;
		}
	}

	trap_SendServerCommand( ent - g_entities,
		va( "print \"Cleared %d spawned entities.\n\"", removed ) );
}

/*
===============================================================================

RTCW .AI MISSION SCRIPTING ACTIONS & MAP ENTITIES
(SP_rtcw_ai_character, SP_ai_marker, SP_ai_trigger, SP_trigger_aidoor)

===============================================================================
*/

extern void InitTrigger( gentity_t *self );

gentity_t *G_RtcwFindSpawnedAiByName( const char *aiName ) {
	int i;

	if ( !aiName || !aiName[0] ) {
		return NULL;
	}
	for ( i = MAX_CLIENTS; i < level.num_entities; i++ ) {
		gentity_t *ent = &g_entities[i];
		if ( !ent->inuse || ent->s.eType != ET_AI_CHARACTER || ( ent->s.eFlags & EF_DEAD ) ) {
			continue;
		}
		if ( ent->aiName && !Q_stricmp( ent->aiName, aiName ) ) {
			return ent;
		}
	}
	return NULL;
}

void G_RtcwAiScriptEventByName( const char *name, const char *eventStr, const char *params ) {
	gentity_t *trent;

	if ( !name || !name[0] || !eventStr || !eventStr[0] ) {
		return;
	}
	if ( !Q_stricmp( name, "player" ) ) {
		G_PlayerScript_Event( eventStr, params ? params : "" );
		return;
	}
	trent = G_RtcwFindSpawnedAiByName( name );
	if ( trent ) {
		G_Script_ScriptEvent( trent, eventStr, params ? params : "" );
		return;
	}
	trent = G_Find( &g_entities[MAX_CLIENTS], FOFS( scriptName ), name );
	if ( trent ) {
		G_Script_ScriptEvent( trent, eventStr, params ? params : "" );
	}
}

void G_RtcwAiApplyScriptAttribute( gentity_t *ent, const char *key, const char *val ) {
	svRtcwAiState_t *st;
	float fval;

	if ( !ent || ent->s.number < 0 || ent->s.number >= MAX_GENTITIES || !key || !val ) {
		return;
	}
	st = &s_svAiStates[ent->s.number];
	if ( !st->active ) {
		return;
	}
	fval = (float)atof( val );

	if ( !Q_stricmp( key, "starting_health" ) ) {
		int hp = atoi( val );
		if ( hp > 0 ) {
			ent->health = hp;
			st->maxHealth = hp;
		}
	} else if ( !Q_stricmp( key, "fov" ) ) {
		if ( fval > 0.0f && fval <= 360.0f ) {
			st->fovDeg = fval;
		}
	} else if ( !Q_stricmp( key, "inner_detection_radius" ) ) {
		if ( fval >= 0.0f ) {
			st->innerDetectRadius = fval;
		}
	} else if ( !Q_stricmp( key, "aim_accuracy" ) || !Q_stricmp( key, "aim_skill" ) ) {
		if ( fval >= 0.0f && fval <= 1.0f ) {
			st->aimAccuracy = fval;
		}
	} else if ( !Q_stricmp( key, "hearing_scale" ) ) {
		if ( fval >= 0.0f ) {
			st->hearingScale = fval;
		}
	} else if ( !Q_stricmp( key, "tactical" ) ) {
		if ( fval >= 0.0f && fval <= 1.0f ) st->tactical = fval;
	}
}

qboolean G_RtcwAiScriptAction_Attrib( gentity_t *ent, char *params ) {
	char *pString, *tokKey, *tokVal;
	char keyBuf[MAX_QPATH];

	if ( !params || !params[0] ) {
		return qtrue;
	}
	pString = params;
	tokKey = COM_ParseExt( &pString, qfalse );
	if ( !tokKey[0] ) {
		return qtrue;
	}
	Q_strncpyz( keyBuf, tokKey, sizeof( keyBuf ) );
	tokVal = COM_ParseExt( &pString, qfalse );
	if ( tokVal[0] ) {
		G_RtcwAiApplyScriptAttribute( ent, keyBuf, tokVal );
	}
	return qtrue;
}

qboolean G_RtcwAiScriptAction_Deny( gentity_t *ent, char *params ) {
	(void)params;
	if ( ent && ent->s.number >= 0 && ent->s.number < MAX_GENTITIES ) {
		s_svAiStates[ent->s.number].scriptDenyEvent = qtrue;
	}
	return qtrue;
}

qboolean G_RtcwAiScriptAction_ResetScript( gentity_t *ent ) {
	svRtcwAiState_t *st;

	if ( !ent || ent->s.number < 0 || ent->s.number >= MAX_GENTITIES ) {
		return qtrue;
	}
	st = &s_svAiStates[ent->s.number];
	if ( st->active ) {
		G_RtcwAiCancelNavigation( st );
		st->inspectBodyEntPlusOne = 0;
		st->inspectOwnsScript = qfalse;
		st->scriptGoalEnt = -1;
		st->scriptGoalCrouch = qfalse;
		st->scriptFollowEnt = -1;
		st->scriptFollowNoAttack = qfalse;
		st->scriptFireTargetEnt = -1;
		st->scriptForceFire = qfalse;
		st->scriptLookEnt = -1;
		st->scriptWaitEndTime = 0;
		st->scriptWaitForever = qfalse;
		st->scriptAnimEndTime = 0;
		st->scriptAnimForever = qfalse;
		st->scriptAnimIndex = -1;
		st->legsLockEndTime = 0;
		st->torsoLockEndTime = 0;
	}
	return qtrue;
}

qboolean G_RtcwAiScriptAction_ClearAnim( gentity_t *ent, char *params ) {
	svRtcwAiState_t *st;
	(void)params;

	if ( !ent || ent->s.number < 0 || ent->s.number >= MAX_GENTITIES ) {
		return qtrue;
	}
	st = &s_svAiStates[ent->s.number];
	if ( st->active ) {
		st->scriptAnimEndTime = 0;
		st->scriptAnimForever = qfalse;
		st->scriptAnimIndex = -1;
		st->legsLockEndTime = 0;
		st->torsoLockEndTime = 0;
	}
	return qtrue;
}

/* Shared marker/cast movement: cast goals stay live and stop 64 units away,
 * while markers retain the precise 8-unit arrival used by cutscenes. */
static qboolean G_RtcwAiScriptMoveTo( gentity_t *ent, char *params, int moveMode, qboolean isCast ) {
	svRtcwAiState_t *st;
	char *pString, *token;
	char goalName[MAX_QPATH], fireName[MAX_QPATH];
	qboolean noStop = qfalse, noAttack = qfalse;
	gentity_t *goal, *fireTarget;
	int stepKey, routeStatus;
	float dx, dy, dz, dist2d, reachDist, routeDistance;
	vec3_t routeDirection, progress;

	if ( !ent || ent->s.eType != ET_AI_CHARACTER || !params || !params[0] ) {
		return qtrue;
	}
	st = &s_svAiStates[ent->s.number];
	if ( !st->active || st->brainState == AI_BRAIN_DEAD ) {
		return qtrue;
	}
	pString = params;
	token = COM_ParseExt( &pString, qfalse );
	Q_strncpyz( goalName, token, sizeof( goalName ) );
	fireName[0] = '\0';
	while ( ( token = COM_ParseExt( &pString, qfalse ) )[0] ) {
		if ( !Q_stricmp( token, "nostop" ) ) {
			noStop = qtrue;
		} else if ( !Q_stricmp( token, "noattack" ) ) {
			noAttack = qtrue;
		} else if ( !fireName[0] ) {
			Q_strncpyz( fireName, token, sizeof( fireName ) );
		}
	}

	stepKey = G_RtcwScriptStepKey( ent );
	if ( st->scriptGoalStepKey != stepKey || st->scriptGoalEnt < 0 ) {
		goal = isCast ? G_RtcwFindScriptTargetEntity( goalName )
			: G_Find( NULL, FOFS( targetname ), goalName );
		if ( !goal || !goal->inuse || goal == ent
			|| ( isCast && goal->s.eType != ET_AI_CHARACTER && !goal->client ) ) {
			G_Printf( "RTCW AI %s: missing %s goal '%s'\n", ent->aiName ? ent->aiName : "<unnamed>",
				isCast ? "cast" : "marker", goalName );
			st->scriptGoalEnt = -1;
			return qtrue;
		}
		st->scriptGoalStepKey = stepKey;
		st->scriptGoalEnt = goal->s.number;
		G_RtcwAiCancelNavigation( st );
		st->scriptGoalVertical = qfalse;
		st->routeNextTime = 0;
		st->crowdAvoidUntil = 0;
		st->scriptGoalProgressTime = level.time;
		st->scriptGoalWarningTime = level.time;
		VectorCopy( ent->r.currentOrigin, st->scriptGoalProgressOrigin );
		st->scriptGoalWalk = ( moveMode == 1 );
		st->scriptGoalCrouch = ( moveMode == 2 );
		st->scriptGoalCast = isCast;
		st->scriptGoalNoStop = noStop && !isCast;
		st->scriptGoalNoAttack = noAttack;
		st->scriptFireTargetEnt = -1;
		st->scriptFollowEnt = -1;
		st->scriptFollowNoAttack = qfalse;
		if ( fireName[0] ) {
			fireTarget = G_RtcwFindScriptTargetEntity( fireName );
			if ( fireTarget && fireTarget != ent ) {
				st->scriptFireTargetEnt = fireTarget->s.number;
			} else {
				G_Printf( "RTCW AI: missing firetarget '%s'\n", fireName );
			}
		}
	}

	goal = &g_entities[st->scriptGoalEnt];
	if ( !goal->inuse || ( isCast && ( goal->health <= 0 || ( goal->s.eFlags & EF_DEAD ) ) ) ) {
		st->scriptGoalEnt = -1;
		st->scriptFireTargetEnt = -1;
		return qtrue;
	}
	dx = goal->r.currentOrigin[0] - ent->r.currentOrigin[0];
	dy = goal->r.currentOrigin[1] - ent->r.currentOrigin[1];
	dz = (float)fabs( goal->r.currentOrigin[2] - ent->r.currentOrigin[2] );
	dist2d = (float)sqrt( dx * dx + dy * dy );
	reachDist = isCast ? 64.0f : ( noStop ? 32.0f : 8.0f );
	/* Two 16u hulls stop 32.125u apart. A through-marker occupied by another
	 * cast can be reached within that collision epsilon; wall/floor checks below
	 * still apply, and precise stop markers keep their original 8u threshold. */
	if ( !isCast && noStop && dist2d > reachDist && dist2d <= reachDist + 0.25f ) {
		trace_t occupied;
		trap_Trace( &occupied, goal->r.currentOrigin, ent->r.mins, ent->r.maxs,
			goal->r.currentOrigin, ent->s.number, CONTENTS_BODY );
		if ( occupied.entityNum >= 0 && occupied.entityNum < ENTITYNUM_WORLD
			&& g_entities[occupied.entityNum].s.eType == ET_AI_CHARACTER
			&& g_entities[occupied.entityNum].health > 0 ) reachDist += 0.25f;
	}
	routeStatus = G_RtcwAiRouteDirection( ent, st, goal->r.currentOrigin, routeDirection, &routeDistance, goal );
	if ( st->routeValid && !st->routeLocal && ( st->route.travelType == TRAVEL_LADDER ||
		st->route.travelType == TRAVEL_SWIM || st->route.travelType == TRAVEL_WATERJUMP ||
		st->route.travelType == TRAVEL_JUMP || st->route.travelType == TRAVEL_BARRIERJUMP ||
		st->route.travelType == TRAVEL_WALKOFFLEDGE || st->route.travelType == TRAVEL_ELEVATOR ||
		st->route.travelType == TRAVEL_FUNCBOB ||
		( ( st->route.startContents | st->route.endContents ) & AREACONTENTS_WATER ) ) ) st->scriptGoalVertical = qtrue;
	VectorSubtract( ent->r.currentOrigin, st->scriptGoalProgressOrigin, progress );
	if ( VectorLengthSquared( progress ) >= 1024.0f ) {
		st->scriptGoalProgressTime = level.time;
		VectorCopy( ent->r.currentOrigin, st->scriptGoalProgressOrigin );
	}

	/* Detours can legitimately take much longer than 18 seconds. A stalled AAS
	 * or validated local goal stays pending (doors or blockers can change).
	 * Only the old no-AAS marker fallback may abandon a goal without movement. */
	if ( !isCast && level.time - st->scriptGoalProgressTime > 18000
		&& level.time - st->scriptGoalWarningTime > 18000 ) {
		G_Printf( "RTCW AI %s: stalled reaching marker '%s' at %.0f %.0f %.0f, goal %.0f %.0f %.0f (%s)\n",
			ent->aiName ? ent->aiName : "<unnamed>", goalName,
			ent->r.currentOrigin[0], ent->r.currentOrigin[1], ent->r.currentOrigin[2],
			goal->r.currentOrigin[0], goal->r.currentOrigin[1], goal->r.currentOrigin[2],
			routeStatus < 0 ? "no AAS fallback" :
			( routeStatus == RTCW_ROUTE_EXPLICIT ? "explicit marker remains pending" :
			( routeStatus == RTCW_ROUTE_LOCAL ? "local path remains pending" : "AAS goal remains pending" ) ) );
		st->scriptGoalWarningTime = level.time;
		if ( routeStatus < 0 ) {
			st->scriptGoalEnt = -1;
			st->scriptFireTargetEnt = -1;
			return qtrue;
		}
	}
	/* Vertical travel cannot use the broad Z tolerance of ground markers.
	 * Check the route before its controller starts, including in-area water. */
	if ( !st->nav.phase && dist2d <= reachDist && dz <= ( isCast ? 48.0f :
		( st->scriptGoalVertical ? 8.0f : 72.0f ) )
		&& G_RtcwAiNearbyGoalClear( ent, st, goal->r.currentOrigin, goal ) ) {
		if ( !st->scriptGoalNoStop ) {
			st->velocity[0] = 0.0f;
			st->velocity[1] = 0.0f;
		}
		st->scriptGoalEnt = -1;
		st->scriptFireTargetEnt = -1;
		return qtrue;
	}
	return qfalse;
}

qboolean G_RtcwAiScriptAction_GotoMarker( gentity_t *ent, char *params, qboolean isWalk ) {
	return G_RtcwAiScriptMoveTo( ent, params, isWalk ? 1 : 0, qfalse );
}

qboolean G_RtcwAiScriptAction_CrouchToMarker( gentity_t *ent, char *params ) {
	return G_RtcwAiScriptMoveTo( ent, params, 2, qfalse );
}

qboolean G_RtcwAiScriptAction_GotoCast( gentity_t *ent, char *params ) {
	return G_RtcwAiScriptMoveTo( ent, params, 0, qtrue );
}

qboolean G_RtcwAiScriptAction_WalkToCast( gentity_t *ent, char *params ) {
	return G_RtcwAiScriptMoveTo( ent, params, 1, qtrue );
}

qboolean G_RtcwAiScriptAction_CrouchToCast( gentity_t *ent, char *params ) {
	return G_RtcwAiScriptMoveTo( ent, params, 2, qtrue );
}

qboolean G_RtcwAiScriptAction_FollowCast( gentity_t *ent, char *params ) {
	char *pString, *token;
	gentity_t *leader;
	svRtcwAiState_t *st;

	if ( !ent || ent->s.eType != ET_AI_CHARACTER || !params || !params[0] ) {
		return qtrue;
	}
	st = &s_svAiStates[ent->s.number];
	if ( !st->active ) {
		return qtrue;
	}
	pString = params;
	token = COM_ParseExt( &pString, qfalse );
	leader = G_RtcwFindScriptTargetEntity( token );
	if ( !leader || !leader->inuse || leader == ent
		|| ( !leader->client && leader->s.eType != ET_AI_CHARACTER ) ) {
		G_Printf( "RTCW AI: missing followcast '%s'\n", token );
		return qtrue;
	}
	G_RtcwAiCancelNavigation( st );
	st->scriptGoalEnt = -1;
	st->scriptFireTargetEnt = -1;
	st->scriptFollowEnt = leader->s.number;
	st->followMoveMode = 0;
	token = COM_ParseExt( &pString, qfalse );
	st->scriptFollowNoAttack = !Q_stricmp( token, "noattack" );
	return qtrue;	/* background chase: subsequent dialogue/waits can run */
}

/* The player .ai script runs on an invisible controller in aiq3, unlike
 * iortcw's player cast state. Resolve its flag actions to the real player. */
static gentity_t *G_RtcwAiScriptActor( gentity_t *ent ) {
	if ( ent && ent == level.playerScriptEnt ) {
		return g_entities[0].inuse && g_entities[0].client ? &g_entities[0] : NULL;
	}
	return ent && ent->s.eType == ET_AI_CHARACTER ? ent : NULL;
}

static qboolean G_RtcwAiScriptFlag( gentity_t *ent, char *params, int flag, qboolean inverted, const char *name ) {
	char *pString, *token;
	qboolean enable;

	ent = G_RtcwAiScriptActor( ent );
	if ( !ent ) {
		return qtrue;
	}
	pString = params;
	token = params ? COM_ParseExt( &pString, qfalse ) : "";
	if ( !Q_stricmp( token, "on" ) ) {
		enable = qtrue;
	} else if ( !Q_stricmp( token, "off" ) ) {
		enable = qfalse;
	} else {
		G_Printf( "RTCW AI: %s requires on/off\n", name );
		return qtrue;
	}
	if ( enable != inverted ) {
		ent->flags |= flag;
	} else {
		ent->flags &= ~flag;
	}
	return qtrue;
}

qboolean G_RtcwAiScriptAction_GodMode( gentity_t *ent, char *params ) {
	return G_RtcwAiScriptFlag( ent, params, FL_GODMODE, qfalse, "godmode" );
}

qboolean G_RtcwAiScriptAction_NoAIDamage( gentity_t *ent, char *params ) {
	return G_RtcwAiScriptFlag( ent, params, FL_NO_AI_DAMAGE, qfalse, "noaidamage" );
}

qboolean G_RtcwAiScriptAction_KnockBack( gentity_t *ent, char *params ) {
	return G_RtcwAiScriptFlag( ent, params, FL_NO_KNOCKBACK, qtrue, "knockback" );
}

qboolean G_RtcwAiScriptAction_FaceTargetAngles( gentity_t *ent, char *params ) {
	svRtcwAiState_t *st;
	char *pString, *token;
	gentity_t *targ;

	if ( !ent || ent->s.eType != ET_AI_CHARACTER || !params || !params[0] ) {
		return qtrue;
	}
	st = &s_svAiStates[ent->s.number];
	if ( !st->active ) {
		return qtrue;
	}
	pString = params;
	token = COM_ParseExt( &pString, qfalse );
	if ( !token[0] ) {
		return qtrue;
	}
	targ = G_RtcwFindScriptTargetEntity( token );
	if ( targ ) {
		st->idealYaw = targ->s.angles[YAW];
	}
	return qtrue;
}

qboolean G_RtcwAiScriptAction_Wait( gentity_t *ent, char *params ) {
	svRtcwAiState_t *st;
	char *pString, *token;
	int stepKey, durMs = 0;
	qboolean forever = qfalse, noMove = qfalse;
	const char *faceName = NULL;
	char faceBuf[MAX_QPATH];

	if ( !ent || ent->s.eType != ET_AI_CHARACTER || !params || !params[0] ) {
		return qtrue;
	}
	st = &s_svAiStates[ent->s.number];
	if ( !st->active ) {
		return qtrue;
	}

	pString = params;
	token = COM_ParseExt( &pString, qfalse );
	if ( !token[0] ) {
		return qtrue;
	}
	if ( !Q_stricmp( token, "forever" ) ) {
		forever = qtrue;
	} else {
		durMs = atoi( token );
	}

	faceBuf[0] = '\0';
	token = COM_ParseExt( &pString, qfalse );
	if ( token[0] ) {
		if ( ( token[0] >= 'A' && token[0] <= 'Z' ) || ( token[0] >= 'a' && token[0] <= 'z' ) ) {
			Q_strncpyz( faceBuf, token, sizeof( faceBuf ) );
			faceName = faceBuf;
		} else {
			noMove = ( atof( token ) == 0.0 );
			token = COM_ParseExt( &pString, qfalse );
			if ( token[0] ) {
				Q_strncpyz( faceBuf, token, sizeof( faceBuf ) );
				faceName = faceBuf;
			}
		}
	}

	stepKey = G_RtcwScriptStepKey( ent );
	if ( st->scriptWaitStepKey != stepKey ) {
		if ( noMove || st->scriptFollowEnt < 0 ) G_RtcwAiCancelNavigation( st );
		st->scriptWaitStepKey = stepKey;
		st->scriptWaitForever = forever;
		st->scriptWaitNoMove = noMove;
		st->scriptWaitEndTime = forever ? ( level.time + 600000 ) : ( level.time + ( durMs > 0 ? durMs : 50 ) );
		st->scriptLookEnt = -1;
		if ( faceName && faceName[0] ) {
			gentity_t *lookTarg = G_RtcwFindScriptTargetEntity( faceName );
			if ( lookTarg ) {
				st->scriptLookEnt = lookTarg->s.number;
			}
		}
		return qfalse;
	}

	if ( st->brainState == AI_BRAIN_COMBAT && forever ) {
		st->scriptWaitForever = qfalse;
		st->scriptWaitEndTime = 0;
		st->scriptLookEnt = -1;
		return qtrue;
	}

	if ( !st->scriptWaitForever && level.time >= st->scriptWaitEndTime ) {
		st->scriptLookEnt = -1;
		return qtrue;
	}
	return qfalse;
}

qboolean G_RtcwAiScriptAction_PlayAnim( gentity_t *ent, char *params ) {
	svRtcwAiState_t *st;
	const svRtcwCharCache_t *cc;
	char *pString, *token;
	char animName[MAX_QPATH];
	char partName[MAX_QPATH];
	char lookTargetName[MAX_QPATH];
	qboolean forever = qfalse;
	int numLoops = 1;
	int bodyPart = 2; /* 0=legs, 1=torso, 2=both */
	int stepKey;

	if ( !ent || ent->s.eType != ET_AI_CHARACTER || !params || !params[0] ) {
		return qtrue;
	}
	st = &s_svAiStates[ent->s.number];
	if ( !st->active ) {
		return qtrue;
	}
	cc = G_RtcwEnsureCharCache( st->charId );

	pString = params;
	token = COM_ParseExt( &pString, qfalse );
	if ( !token[0] ) {
		return qtrue;
	}
	Q_strncpyz( animName, token, sizeof( animName ) );

	partName[0] = '\0';
	token = COM_ParseExt( &pString, qfalse );
	if ( token[0] ) {
		Q_strncpyz( partName, token, sizeof( partName ) );
		if ( !Q_stricmp( partName, "legs" ) ) {
			bodyPart = 0;
		} else if ( !Q_stricmp( partName, "torso" ) ) {
			bodyPart = 1;
		} else {
			bodyPart = 2;
		}
	}

	lookTargetName[0] = '\0';
	token = COM_ParseExt( &pString, qfalse );
	if ( token[0] && !Q_stricmp( token, "holdframe" ) ) {
		token = COM_ParseExt( &pString, qfalse );
	}
	if ( token[0] ) {
		if ( !Q_stricmp( token, "forever" ) ) {
			forever = qtrue;
			token = COM_ParseExt( &pString, qfalse );
		} else if ( atoi( token ) > 0 ) {
			numLoops = atoi( token );
			token = COM_ParseExt( &pString, qfalse );
		}
		if ( token[0] ) {
			Q_strncpyz( lookTargetName, token, sizeof( lookTargetName ) );
		}
	}

	stepKey = G_RtcwScriptStepKey( ent );
	if ( st->scriptAnimStepKey != stepKey ) {
		int animIdx = -1;
		int durMs = 650;

		/* Legs/both animation owns locomotion; a torso gesture can accompany
		 * an existing follow or traversal. Keep launched jumps landing safely. */
		if ( bodyPart != 1 ) G_RtcwAiCancelNavigation( st );

		if ( cc && cc->animTable.valid ) {
			animIdx = G_RtcwFindNonEmptyAnim( &cc->animTable, animName );
			if ( animIdx >= 0 ) {
				durMs = BG_RtcwWolfAnimDurationMs( &cc->animTable.anims[animIdx] );
				if ( durMs < 150 ) {
					durMs = 500;
				}
			}
		}
		durMs *= numLoops;
		if ( durMs < 100 ) {
			durMs = 100;
		}

		st->scriptAnimStepKey = stepKey;
		st->scriptAnimIndex = animIdx;
		st->scriptAnimBodyPart = bodyPart;
		st->scriptAnimForever = forever;
		st->scriptAnimEndTime = forever ? ( level.time + 600000 ) : ( level.time + durMs );
		st->scriptLookEnt = -1;
		if ( lookTargetName[0] ) {
			gentity_t *lookTarg = G_RtcwFindScriptTargetEntity( lookTargetName );
			if ( lookTarg ) {
				vec3_t toLook;
				st->scriptLookEnt = lookTarg->s.number;
				VectorSubtract( lookTarg->r.currentOrigin, ent->r.currentOrigin, toLook );
				toLook[2] = 0.0f;
				if ( VectorNormalize( toLook ) > 1.0f ) {
					st->idealYaw = vectoyaw( toLook );
				}
			}
		}

		if ( cc && animIdx >= 0 ) {
			int lockMs = forever ? 2000 : durMs;
			if ( bodyPart == 0 || bodyPart == 2 ) {
				G_RtcwAiSetLegsAnim( ent, st, cc, animIdx, qtrue, lockMs );
			}
			if ( bodyPart == 1 || bodyPart == 2 ) {
				G_RtcwAiSetTorsoAnim( ent, st, cc, animIdx, qtrue, lockMs );
			}
		}
		return qfalse;
	}

	if ( st->brainState == AI_BRAIN_COMBAT && st->scriptAnimForever ) {
		st->scriptAnimForever = qfalse;
		st->scriptAnimEndTime = 0;
		st->scriptAnimIndex = -1;
		st->scriptLookEnt = -1;
		return qtrue;
	}

	if ( !st->scriptAnimForever && level.time >= st->scriptAnimEndTime ) {
		st->scriptAnimIndex = -1;
		st->scriptLookEnt = -1;
		return qtrue;
	}
	return qfalse;
}

qboolean G_RtcwAiScriptAction_StateType( gentity_t *ent, char *params ) {
	svRtcwAiState_t *st;
	char *pString, *token;

	if ( !ent || ent->s.eType != ET_AI_CHARACTER || !params || !params[0] ) {
		return qtrue;
	}
	st = &s_svAiStates[ent->s.number];
	if ( !st->active ) {
		return qtrue;
	}
	pString = params;
	token = COM_ParseExt( &pString, qfalse );
	if ( !Q_stricmp( token, "alert" ) ) {
		st->aiState = RTCW_ASTATE_ALERT;
		if ( st->fovDeg < 160.0f ) {
			st->fovDeg = 160.0f;
		}
	} else if ( !Q_stricmp( token, "relaxed" ) ) {
		st->aiState = RTCW_ASTATE_RELAXED;
	} else if ( !Q_stricmp( token, "query" ) ) {
		st->aiState = RTCW_ASTATE_QUERY;
	} else if ( !Q_stricmp( token, "combat" ) ) {
		st->aiState = RTCW_ASTATE_COMBAT;
	}
	return qtrue;
}

qboolean G_RtcwAiScriptAction_MoveType( gentity_t *ent, char *params ) {
	svRtcwAiState_t *st;
	char *pString, *token;

	if ( !ent || ent->s.eType != ET_AI_CHARACTER || !params || !params[0] ) {
		return qtrue;
	}
	st = &s_svAiStates[ent->s.number];
	if ( !st->active ) {
		return qtrue;
	}
	pString = params;
	token = COM_ParseExt( &pString, qfalse );
	if ( !Q_stricmp( token, "walk" ) ) {
		st->scriptMoveMode = 1;
	} else if ( !Q_stricmp( token, "crouch" ) ) {
		st->scriptMoveMode = 2;
	} else if ( !Q_stricmp( token, "run" ) || !Q_stricmp( token, "default" ) ) {
		st->scriptMoveMode = 0;
	}
	return qtrue;
}

qboolean G_RtcwAiScriptAction_ExplicitRouting( gentity_t *ent, char *params ) {
	svRtcwAiState_t *st;
	char *pString, *token;
	qboolean enabled;

	if ( !ent || ent->s.eType != ET_AI_CHARACTER || !params || !params[0] ) {
		return qtrue;
	}
	st = &s_svAiStates[ent->s.number];
	if ( !st->active ) {
		return qtrue;
	}
	pString = params;
	token = COM_ParseExt( &pString, qfalse );
	if ( !Q_stricmp( token, "on" ) ) {
		enabled = qtrue;
	} else if ( !Q_stricmp( token, "off" ) ) {
		enabled = qfalse;
	} else {
		G_Printf( "RTCW AI explicit_routing: expected on or off, got '%s'\n", token );
		return qtrue;
	}
	if ( st->explicitRouting != enabled ) {
		st->explicitRouting = enabled;
		st->routeValid = qfalse;
		st->routeNextTime = 0;
		st->routeCrouchTime = 0;
	}
	return qtrue;
}

static int G_RtcwFindWeaponByScriptToken( const char *token ) {
	int i;

	if ( !token || !token[0] ) {
		return WP_NONE;
	}
	if ( !Q_stricmp( token, "weapon_knife" ) ) {
		return WP_RTCW_KNIFE;
	}
	for ( i = 1; bg_itemlist[i].classname; i++ ) {
		if ( bg_itemlist[i].giType != IT_WEAPON ) {
			continue;
		}
		if ( !Q_stricmp( token, bg_itemlist[i].classname )
			|| ( bg_itemlist[i].pickup_name && !Q_stricmp( token, bg_itemlist[i].pickup_name ) ) ) {
			return bg_itemlist[i].giTag;
		}
	}
	i = G_RtcwResolveWeaponArg( token );
	return ( i > WP_NONE ) ? i : WP_NONE;
}

qboolean G_RtcwAiScriptAction_GiveWeapon( gentity_t *ent, char *params ) {
	char *pString, *token;
	int weapon;
	gitem_t *wItem;

	if ( !ent || !params || !params[0] ) {
		return qtrue;
	}
	pString = params;
	token = COM_ParseExt( &pString, qfalse );
	weapon = G_RtcwFindWeaponByScriptToken( token );
	if ( weapon <= WP_NONE ) {
		return qtrue;
	}

	wItem = BG_FindItemForWeapon( (weapon_t)weapon );
	if ( wItem ) {
		G_EnsureItemRegistered( wItem );
	}

	if ( ent == level.playerScriptEnt && g_entities[0].inuse && g_entities[0].client ) {
		playerState_t *ps = &g_entities[0].client->ps;
		if ( weapon == WP_COLT && BG_PlayerHasWeapon( ps, WP_COLT ) ) {
			weapon = WP_AKIMBO;
		}
		BG_GiveRtcwWeaponWithModes( ps, weapon );
		if ( weapon == WP_RTCW_KNIFE ) {
			ps->ammoclip[WP_RTCW_KNIFE] = 1;
			ps->ammo[WP_RTCW_KNIFE] = 999;
		} else if ( BG_IsRtcwWeapon( weapon ) && ammoTable[weapon].maxclip > 0
			&& ps->ammoclip[BG_FindClipForWeapon( weapon )] <= 0 ) {
			ps->ammoclip[BG_FindClipForWeapon( weapon )] = ammoTable[weapon].maxclip;
		}
		if ( ps->weapon <= WP_NONE ) {
			ps->weapon = weapon;
		}
	} else if ( ent->s.eType == ET_AI_CHARACTER ) {
		svRtcwAiState_t *st = &s_svAiStates[ent->s.number];
		rtcwAiWeaponProfile_t wprof;
		ent->s.weapon = weapon;
		if ( st->active && G_RtcwGetAiWeaponProfile( weapon, &wprof ) ) {
			st->clipAmmo = wprof.clipSize;
		}
	}
	return qtrue;
}

qboolean G_RtcwAiScriptAction_TakeWeapon( gentity_t *ent, char *params ) {
	char *pString, *token;
	int weapon, i;

	if ( !ent || !params || !params[0] ) {
		return qtrue;
	}
	pString = params;
	token = COM_ParseExt( &pString, qfalse );
	if ( !token[0] ) {
		return qtrue;
	}

	if ( ent == level.playerScriptEnt && g_entities[0].inuse && g_entities[0].client ) {
		playerState_t *ps = &g_entities[0].client->ps;
		if ( !Q_stricmp( token, "all" ) ) {
			for ( i = 0; i < MAX_WEAPONS; i++ ) {
				BG_RemovePlayerWeapon( ps, i );
			}
			Com_Memset( ps->ammo, 0, sizeof( ps->ammo ) );
			Com_Memset( ps->ammoclip, 0, sizeof( ps->ammoclip ) );
			ps->weapon = WP_NONE;
		} else {
			weapon = G_RtcwFindWeaponByScriptToken( token );
			if ( weapon > WP_NONE ) {
				BG_RemovePlayerWeapon( ps, weapon );
				if ( ps->weapon == weapon ) {
					ps->weapon = WP_NONE;
					for ( i = WP_NUM_WEAPONS - 1; i > 0; i-- ) {
						if ( BG_PlayerHasWeapon( ps, i ) ) {
							ps->weapon = i;
							break;
						}
					}
				}
			}
		}
	} else if ( ent->s.eType == ET_AI_CHARACTER ) {
		svRtcwAiState_t *st = &s_svAiStates[ent->s.number];
		if ( !Q_stricmp( token, "all" ) ) {
			ent->s.weapon = WP_NONE;
			if ( st->active ) {
				st->clipAmmo = 0;
				st->burstShotsLeft = 0;
			}
		} else {
			weapon = G_RtcwFindWeaponByScriptToken( token );
			if ( weapon > WP_NONE && ent->s.weapon == weapon ) {
				ent->s.weapon = WP_NONE;
				if ( st->active ) {
					st->clipAmmo = 0;
					st->burstShotsLeft = 0;
				}
			}
		}
	}
	return qtrue;
}

qboolean G_RtcwAiScriptAction_SelectWeapon( gentity_t *ent, char *params ) {
	char *pString, *token;
	int weapon;

	if ( !ent || !params || !params[0] ) {
		return qtrue;
	}
	pString = params;
	token = COM_ParseExt( &pString, qfalse );
	weapon = G_RtcwFindWeaponByScriptToken( token );
	if ( weapon <= WP_NONE ) {
		return qtrue;
	}

	if ( ent == level.playerScriptEnt && g_entities[0].inuse && g_entities[0].client ) {
		playerState_t *ps = &g_entities[0].client->ps;
		if ( BG_PlayerHasWeapon( ps, weapon ) ) {
			ps->weapon = weapon;
			ps->weaponstate = WEAPON_READY;
		}
	} else if ( ent->s.eType == ET_AI_CHARACTER ) {
		svRtcwAiState_t *st = &s_svAiStates[ent->s.number];
		rtcwAiWeaponProfile_t wprof;
		ent->s.weapon = weapon;
		if ( st->active && G_RtcwGetAiWeaponProfile( weapon, &wprof ) && st->clipAmmo <= 0 ) {
			st->clipAmmo = wprof.clipSize;
		}
	}
	return qtrue;
}

qboolean G_RtcwAiScriptAction_SuggestWeapon( gentity_t *ent, char *params ) {
	char *pString, *token;
	int weapon;

	if ( !ent || !params || !params[0] ) {
		return qtrue;
	}
	pString = params;
	token = COM_ParseExt( &pString, qfalse );
	weapon = G_RtcwFindWeaponByScriptToken( token );
	if ( weapon <= WP_NONE ) {
		return qtrue;
	}

	if ( ent == level.playerScriptEnt && g_entities[0].inuse && g_entities[0].client ) {
		playerState_t *ps = &g_entities[0].client->ps;
		if ( BG_PlayerHasWeapon( ps, weapon ) && ( ps->weapon <= WP_NONE || ps->weapon == WP_RTCW_KNIFE ) ) {
			ps->weapon = weapon;
			ps->weaponstate = WEAPON_READY;
		}
	}
	return qtrue;
}

qboolean G_RtcwAiScriptAction_SetAmmo( gentity_t *ent, char *params ) {
	char *pString, *tokName, *tokAmt;
	int i, amt, weapon = WP_NONE;

	if ( !ent || !params || !params[0] ) {
		return qtrue;
	}
	pString = params;
	tokName = COM_ParseExt( &pString, qfalse );
	if ( !tokName[0] ) {
		return qtrue;
	}
	for ( i = 1; bg_itemlist[i].classname; i++ ) {
		if ( !Q_stricmp( tokName, bg_itemlist[i].classname )
			|| ( bg_itemlist[i].pickup_name && !Q_stricmp( tokName, bg_itemlist[i].pickup_name ) ) ) {
			weapon = bg_itemlist[i].giTag;
			break;
		}
	}
	tokAmt = COM_ParseExt( &pString, qfalse );
	if ( !tokAmt[0] || weapon <= WP_NONE ) {
		return qtrue;
	}
	amt = atoi( tokAmt );

	if ( ent == level.playerScriptEnt && g_entities[0].inuse && g_entities[0].client ) {
		playerState_t *ps = &g_entities[0].client->ps;
		if ( amt > 0 ) {
			Add_Ammo( &g_entities[0], weapon, amt > 500 ? 999 : amt );
		} else {
			ps->ammo[BG_FindAmmoForWeapon( weapon )] = 0;
		}
	} else if ( ent->s.eType == ET_AI_CHARACTER ) {
		svRtcwAiState_t *st = &s_svAiStates[ent->s.number];
		int ammoIndex = BG_FindAmmoForWeapon( weapon );
		rtcwAiWeaponProfile_t profile;
		if ( ammoIndex >= 0 && ammoIndex < MAX_WEAPONS ) {
			st->scriptAmmoKnown[ammoIndex / 32] |= 1u << ( ammoIndex & 31 );
			if ( amt <= 0 ) st->scriptAmmo[ammoIndex] = 0;
			else if ( amt >= 999 ) st->scriptAmmo[ammoIndex] = 999;
			else {
				st->scriptAmmo[ammoIndex] += amt;
				if ( st->scriptAmmo[ammoIndex] > 999 ) st->scriptAmmo[ammoIndex] = 999;
			}
			if ( BG_FindAmmoForWeapon( ent->s.weapon ) == ammoIndex
				&& G_RtcwGetAiWeaponProfile( ent->s.weapon, &profile ) ) {
				st->clipAmmo = st->scriptAmmo[ammoIndex] < profile.clipSize ? st->scriptAmmo[ammoIndex] : profile.clipSize;
			}
		}
	}
	return qtrue;
}

qboolean G_RtcwAiScriptAction_SetClip( gentity_t *ent, char *params ) {
	char *pString, *tokName, *tokAmt;
	int weapon, amt;

	if ( !ent || !params || !params[0] ) {
		return qtrue;
	}
	pString = params;
	tokName = COM_ParseExt( &pString, qfalse );
	weapon = G_RtcwFindWeaponByScriptToken( tokName );
	tokAmt = COM_ParseExt( &pString, qfalse );
	if ( weapon <= WP_NONE || !tokAmt[0] ) {
		return qtrue;
	}
	amt = atoi( tokAmt );
	if ( ent == level.playerScriptEnt && g_entities[0].inuse && g_entities[0].client ) {
		g_entities[0].client->ps.ammoclip[BG_FindClipForWeapon( weapon )] = amt;
	} else if ( ent->s.eType == ET_AI_CHARACTER && s_svAiStates[ent->s.number].active ) {
		svRtcwAiState_t *st = &s_svAiStates[ent->s.number];
		int ammoIndex = BG_FindAmmoForWeapon( weapon );
		if ( ammoIndex >= 0 && ammoIndex < MAX_WEAPONS
			&& ( st->scriptAmmoKnown[ammoIndex / 32] & ( 1u << ( ammoIndex & 31 ) ) )
			&& st->scriptAmmo[ammoIndex] < 999 ) {
			/* scriptAmmo is total remaining ammunition, including this clip.
			 * Replace loaded rounds without consuming or duplicating reserve.
			 * crypt1 deliberately clears 9mm ammo then loads exactly 25 rounds. */
			int loaded = BG_FindAmmoForWeapon( ent->s.weapon ) == ammoIndex ? st->clipAmmo : 0;
			if ( loaded < 0 ) loaded = 0;
			if ( loaded > st->scriptAmmo[ammoIndex] ) loaded = st->scriptAmmo[ammoIndex];
			st->scriptAmmo[ammoIndex] += ( amt > 0 ? amt : 0 ) - loaded;
			if ( st->scriptAmmo[ammoIndex] > 999 ) st->scriptAmmo[ammoIndex] = 999;
		}
		st->clipAmmo = amt;
	}
	return qtrue;
}

qboolean G_RtcwAiScriptAction_SetArmor( gentity_t *ent, char *params ) {
	if ( !ent || !params || !params[0] ) {
		return qtrue;
	}
	if ( ent == level.playerScriptEnt && g_entities[0].inuse && g_entities[0].client ) {
		g_entities[0].client->ps.stats[STAT_ARMOR] += atoi( params );
		if ( g_entities[0].client->ps.stats[STAT_ARMOR] > 200 ) {
			g_entities[0].client->ps.stats[STAT_ARMOR] = 200;
		}
	}
	return qtrue;
}

qboolean G_RtcwAiScriptAction_NoSight( gentity_t *ent, char *params ) {
	if ( ent && ent->s.eType == ET_AI_CHARACTER && params && params[0] ) {
		s_svAiStates[ent->s.number].nosightEndTime = level.time + atoi( params );
	}
	return qtrue;
}

qboolean G_RtcwAiScriptAction_Sight( gentity_t *ent, char *params ) {
	(void)params;
	if ( ent && ent->s.eType == ET_AI_CHARACTER ) {
		s_svAiStates[ent->s.number].nosightEndTime = 0;
	}
	return qtrue;
}

qboolean G_RtcwAiScriptAction_NoAttack( gentity_t *ent, char *params ) {
	if ( ent && ent->s.eType == ET_AI_CHARACTER && params && params[0] ) {
		s_svAiStates[ent->s.number].noattackEndTime = level.time + atoi( params );
	}
	return qtrue;
}

qboolean G_RtcwAiScriptAction_Attack( gentity_t *ent, char *params ) {
	svRtcwAiState_t *st;
	char *pString, *token;

	if ( !ent || ent->s.eType != ET_AI_CHARACTER ) {
		return qtrue;
	}
	st = &s_svAiStates[ent->s.number];
	if ( !st->active ) {
		return qtrue;
	}
	st->noattackEndTime = 0;
	st->scriptFollowNoAttack = qfalse;
	if ( params && params[0] ) {
		pString = params;
		token = COM_ParseExt( &pString, qfalse );
		if ( token[0] ) {
			gentity_t *targ = G_RtcwFindScriptTargetEntity( token );
			if ( targ && ( targ->client || targ->s.eType == ET_AI_CHARACTER ) ) {
				G_RtcwAiWakeToCombat( ent, st, G_RtcwEnsureCharCache( st->charId ), targ->s.number, qfalse );
			}
		}
	}
	return qtrue;
}

qboolean G_RtcwAiScriptAction_FireAtTarget( gentity_t *ent, char *params ) {
	svRtcwAiState_t *st;
	gentity_t *target;
	char *text, *token;
	int stepKey;

	if ( !ent || ent->s.eType != ET_AI_CHARACTER ) return qtrue;
	st = &s_svAiStates[ent->s.number];
	if ( !st->active ) return qtrue;
	stepKey = G_RtcwScriptStepKey( ent );
	if ( !st->scriptForceFire || st->scriptFireStepKey != stepKey ) {
		text = params;
		token = COM_ParseExt( &text, qfalse );
		target = G_RtcwFindScriptTargetEntity( token );
		if ( !target ) {
			G_Printf( "RTCW AI %s: fireattarget cannot find '%s'\n", ent->aiName ? ent->aiName : "actor", token );
			return qtrue;
		}
		st->scriptFireTargetEnt = target->s.number;
		st->scriptFireStepKey = stepKey;
		st->scriptFireStartTime = level.time;
		token = COM_ParseExt( &text, qfalse );
		st->scriptFireDuration = token[0] ? atoi( token ) : 0;
		if ( st->scriptFireDuration < 0 ) st->scriptFireDuration = 0;
		st->scriptFireHasShot = qfalse;
		st->scriptForceFire = qtrue;
		G_RtcwAiCancelNavigation( st );
		st->crowdYieldUntil = st->crowdAvoidUntil = 0;
		st->burstShotsLeft = 0;
		/* Keep the actual weapon's cooldown. A new script action must not
		 * bypass reload, spin-up, or the preceding projectile's fire rate. */
		st->nextBurstTime = st->nextShotTime;
	}
	/* iortcw's duration is milliseconds from entering the action, with an
	 * additional real-shot requirement. Turning or an empty gun cannot
	 * acknowledge a one-shot command before anything has been fired. */
	if ( !st->scriptFireHasShot || level.time - st->scriptFireStartTime < st->scriptFireDuration ) {
		return qfalse;
	}
	if ( trap_Cvar_VariableIntegerValue( "g_debugAAS" ) ) G_Printf( "RTCW AI %s: fireattarget complete after %d ms, last shot %d\n",
		ent->aiName ? ent->aiName : "actor", level.time - st->scriptFireStartTime, st->lastWeaponShotTime );
	st->scriptForceFire = qfalse;
	st->scriptFireTargetEnt = -1;
	st->burstShotsLeft = 0;
	ent->s.eFlags &= ~EF_FIRING;
	return qtrue;
}

qboolean G_RtcwAiScriptAction_NoAvoid( gentity_t *ent, char *params ) {
	(void)params; /* Original RTCW ignores optional on/off tokens here. */
	if ( ent && ent->s.eType == ET_AI_CHARACTER ) {
		svRtcwAiState_t *st = &s_svAiStates[ent->s.number];
		st->noAvoid = qtrue;
		st->crowdYieldUntil = st->crowdAvoidUntil = 0;
	}
	return qtrue;
}

qboolean G_RtcwAiScriptAction_Avoid( gentity_t *ent, char *params ) {
	(void)params;
	if ( ent && ent->s.eType == ET_AI_CHARACTER ) s_svAiStates[ent->s.number].noAvoid = qfalse;
	return qtrue;
}

qboolean G_RtcwAiScriptAction_HeadLook( gentity_t *ent, char *params ) {
	svRtcwAiState_t *st;
	char *text = params, *token;
	if ( !ent || ent->s.eType != ET_AI_CHARACTER || ent->s.number < 0
		|| ent->s.number >= MAX_GENTITIES ) return qtrue;
	st = &s_svAiStates[ent->s.number];
	token = params ? COM_ParseExt( &text, qfalse ) : "";
	if ( !Q_stricmp( token, "on" ) ) st->noHeadLook = qfalse;
	else if ( !Q_stricmp( token, "off" ) ) st->noHeadLook = qtrue;
	else {
		G_Printf( "RTCW AI: headlook requires on/off\n" );
		return qtrue;
	}
	G_RtcwAiUpdateHeadLook( ent, st );
	return qtrue;
}

qboolean G_RtcwAiScriptAction_AnimCondition( gentity_t *ent, char *params ) {
	char *text = params, *token;
	if ( !ent || ent->s.eType != ET_AI_CHARACTER ) return qtrue;
	token = COM_ParseExt( &text, qfalse );
	if ( !Q_stricmp( token, "special_condition" ) ) {
		token = COM_ParseExt( &text, qfalse );
		Q_strncpyz( s_svAiStates[ent->s.number].scriptSpecialCondition,
			!Q_stricmp( token, "none" ) ? "" : token,
			sizeof( s_svAiStates[ent->s.number].scriptSpecialCondition ) );
	} else {
		G_Printf( "RTCW AI: unsupported anim_condition '%s'\n", token );
	}
	return qtrue;
}

qboolean G_RtcwAiScriptAction_Teleport( gentity_t *ent, char *params ) {
	char *pString, *token;
	gentity_t *dest;

	if ( !ent || !params || !params[0] ) {
		return qtrue;
	}
	pString = params;
	token = COM_ParseExt( &pString, qfalse );
	if ( !token[0] ) {
		return qtrue;
	}
	dest = G_Find( NULL, FOFS( targetname ), token );
	if ( !dest ) {
		return qtrue;
	}

	if ( ent == level.playerScriptEnt && g_entities[0].inuse && g_entities[0].client ) {
		TeleportPlayer( &g_entities[0], dest->s.origin, dest->s.angles );
	} else if ( ent->s.eType == ET_AI_CHARACTER ) {
		svRtcwAiState_t *st = &s_svAiStates[ent->s.number];
		G_SetOrigin( ent, dest->r.currentOrigin );
		G_SetAngle( ent, dest->s.angles );
		VectorCopy( dest->s.angles, ent->r.currentAngles );
		VectorCopy( dest->s.angles, ent->s.angles );
		ent->s.eFlags ^= EF_TELEPORT_BIT;
		if ( st->active ) {
			/* A teleported actor cannot retain a landing/ladder/platform from
			 * its old position, including an already launched ballistic reach. */
			G_RtcwNavReset( &st->nav );
			G_RtcwAiCancelNavigation( st );
			VectorClear( st->velocity );
			st->idealYaw = dest->s.angles[YAW];
		}
		ent->s.groundEntityNum = ENTITYNUM_NONE;
		trap_LinkEntity( ent );
	}
	return qtrue;
}

/*
==================
G_RtcwAiScriptAction_Mount

	syntax: mount <mg42 targetname>

iortcw AICast_ScriptAction_Mount: walk up behind the gun, then take it over.
Blocks the script until the AI is on the gun (or the gun is gone / wrecked).
==================
*/
qboolean G_RtcwAiScriptAction_Mount( gentity_t *ent, char *params ) {
	char *pString, *token;
	gentity_t *gun;
	svRtcwAiState_t *st;
	vec3_t gunnerPos, toGunner;

	if ( !ent || ent->s.eType != ET_AI_CHARACTER || !params || !params[0] ) {
		return qtrue;
	}
	st = &s_svAiStates[ent->s.number];
	if ( !st->active ) {
		return qfalse;		// "spawn" scripts run while the map is still spawning; wait for the first think
	}
	pString = params;
	token = COM_ParseExt( &pString, qfalse );
	gun = G_Mg42FindByName( token );
	if ( !gun ) {
		if ( level.time - level.startTime < 2000 ) {
			return qfalse;	// "spawn" scripts can run before later map entities have spawned
		}
		G_Printf( S_COLOR_YELLOW "WARNING: mount cannot find misc_mg42 \"%s\"\n", token );
		return qtrue;
	}

	if ( gun->mg42Gunner == ent ) {
		st->mountedGunEnt = gun->s.number;
		st->scriptGoalEnt = -1;
		return qtrue;
	}
	if ( gun->mg42Gunner || G_Mg42IsDestroyed( gun ) ) {
		st->scriptGoalEnt = -1;
		return qtrue;		// taken or wrecked: skip like iortcw
	}

	/* Repeated frames of one mount approach must keep their active reach. */
	if ( st->scriptGoalEnt != gun->s.number ||
		st->scriptGoalStepKey != G_RtcwScriptStepKey( ent ) ) G_RtcwAiCancelNavigation( st );
	G_Mg42GunnerPosition( gun, gunnerPos );
	VectorSubtract( gunnerPos, ent->r.currentOrigin, toGunner );
	toGunner[2] = 0.0f;
	if ( VectorLength( toGunner ) > 48.0f
		|| !G_RtcwAiNearbyGoalClear( ent, st, gunnerPos, NULL ) ) {
		// still walking up to the gun
		st->scriptGoalEnt = gun->s.number;
		st->scriptFollowEnt = -1;
		st->scriptFollowNoAttack = qfalse;
		st->scriptGoalStepKey = G_RtcwScriptStepKey( ent );
		st->scriptGoalCast = qfalse;
		st->scriptGoalCrouch = qfalse;
		st->scriptGoalNoAttack = qtrue;
		st->scriptFireTargetEnt = -1;
		st->scriptGoalWalk = qtrue;
		st->scriptGoalNoStop = qfalse;
		return qfalse;
	}

	st->scriptGoalEnt = -1;
	if ( G_Mg42Mount( gun, ent ) ) {
		st->mountedGunEnt = gun->s.number;
		st->mg42TriggerReleaseTime = level.time;
		st->mg42OutOfArcSince = 0;
		st->mg42NextUnmountEventTime = 0;
	}
	return qtrue;
}

/*
==================
G_RtcwAiScriptAction_Unmount

	syntax: unmount
==================
*/
qboolean G_RtcwAiScriptAction_Unmount( gentity_t *ent, char *params ) {
	svRtcwAiState_t *st;
	gentity_t *gun;

	(void)params;
	if ( !ent || ent->s.eType != ET_AI_CHARACTER ) {
		return qtrue;
	}
	st = &s_svAiStates[ent->s.number];
	gun = G_Mg42FindMountedBy( ent );
	if ( gun ) {
		G_Mg42Dismount( gun );
	}
	st->mountedGunEnt = -1;
	ent->s.eFlags &= ~( EF_FIRING | EF_MG42_ACTIVE );
	return qtrue;
}

static void G_RtcwResolveEntitySkinAndChar( gentity_t *ent, rtcwAiChar_t *outCharId,
	int *outWeaponOverride, int *outSkinIdx )
{
	rtcwAiChar_t charId = BG_RtcwFindAiCharByName( ent->classname );
	const rtcwAiCharDef_t *def;
	char skinDir[MAX_QPATH];
	char bodySkin[MAX_QPATH];
	char headSkin[MAX_QPATH];
	int weapOverride = -1;

	if ( charId == RTCW_AICHAR_NONE ) {
		charId = RTCW_AICHAR_SOLDIER;
	}
	if ( ent->classname && !Q_stricmp( ent->classname, "ai_soldier" ) ) {
		/* RTCW ai_soldier always starts with WP_MP40 before its .ai spawn block runs */
		weapOverride = WP_MP40;
	}

	skinDir[0] = '\0';
	bodySkin[0] = '\0';
	headSkin[0] = '\0';

	if ( ent->aiSkin && ent->aiSkin[0] ) {
		const char *slash = strchr( ent->aiSkin, '/' );
		if ( !slash ) {
			slash = strchr( ent->aiSkin, '\\' );
		}
		if ( slash ) {
			int dlen = (int)( slash - ent->aiSkin );
			if ( dlen > 0 && dlen < (int)sizeof( skinDir ) ) {
				Com_Memcpy( skinDir, ent->aiSkin, dlen );
				skinDir[dlen] = '\0';
			}
			Q_strncpyz( bodySkin, slash + 1, sizeof( bodySkin ) );
		} else {
			char candMds[MAX_QPATH];
			Com_sprintf( candMds, sizeof( candMds ), "models/players/%s/body.mds", ent->aiSkin );
			if ( G_RtcwFileExists( candMds ) ) {
				Q_strncpyz( skinDir, ent->aiSkin, sizeof( skinDir ) );
				Q_strncpyz( bodySkin, "default", sizeof( bodySkin ) );
			} else {
				Q_strncpyz( bodySkin, ent->aiSkin, sizeof( bodySkin ) );
			}
		}
	}
	if ( ent->aiHead && ent->aiHead[0] ) {
		Q_strncpyz( headSkin, ent->aiHead, sizeof( headSkin ) );
	}

	if ( skinDir[0] ) {
		if ( !Q_stricmp( skinDir, "american" ) || !Q_stricmp( skinDir, "bj" ) || !Q_stricmp( skinDir, "bj2" ) ) {
			charId = RTCW_AICHAR_AMERICAN;
		} else {
			int i;
			for ( i = 1; i < RTCW_AICHAR_COUNT; i++ ) {
				const rtcwAiCharDef_t *candDef = BG_RtcwGetAiCharDef( i );
				if ( candDef && candDef->isSkeletal && candDef->modelDir
					&& !Q_stricmp( skinDir, candDef->modelDir ) ) {
					charId = (rtcwAiChar_t)i;
					break;
				}
			}
		}
	}

	def = BG_RtcwGetAiCharDef( (int)charId );
	*outCharId = charId;
	*outWeaponOverride = weapOverride;
	*outSkinIdx = 0;

	if ( def && ( skinDir[0] || bodySkin[0] || headSkin[0] ) ) {
		const char *useDir = skinDir[0] ? skinDir : def->modelDir;
		const char *useBody = bodySkin[0] ? bodySkin : def->defaultSkin;
		const char *useHead = headSkin[0] ? headSkin : "default";
		char checkMds[MAX_QPATH];

		Com_sprintf( checkMds, sizeof( checkMds ), "models/players/%s/body.mds", useDir );
		if ( !G_RtcwFileExists( checkMds ) ) {
			useDir = def->modelDir;
		}
		*outSkinIdx = G_RtcwRegisterSkinOverride( useDir, useBody, useHead );
	}
}

static void G_RtcwActivateMapAiEntity( gentity_t *ent ) {
	rtcwAiChar_t charId = (rtcwAiChar_t)ent->count;
	int skinIdx = ent->count2;
	int weapOverride = ent->watertype;
	qboolean friendly = ( charId == RTCW_AICHAR_AMERICAN
		|| charId == RTCW_AICHAR_PARTISAN
		|| charId == RTCW_AICHAR_CIVILIAN ) ? qtrue : qfalse;
	vec3_t spawnOrg, spawnAng;

	VectorCopy( ent->s.origin, spawnOrg );
	VectorCopy( ent->s.angles, spawnAng );

	if ( !G_RtcwMaterializeCharacterOnEntity( ent, spawnOrg, spawnAng,
		charId, weapOverride, skinIdx, friendly, qtrue ) ) {
		return;
	}

	G_Script_ScriptParse( ent );
	if ( ent->numScriptEvents > 0 ) {
		G_Script_ScriptEvent( ent, "spawn", "" );
	}
}

static void G_RtcwAiTriggerSpawnUse( gentity_t *self, gentity_t *other, gentity_t *activator ) {
	(void)other;
	(void)activator;
	if ( self->s.eType == ET_AI_CHARACTER ) {
		return;
	}
	G_RtcwActivateMapAiEntity( self );
}

void SP_rtcw_ai_character( gentity_t *ent ) {
	rtcwAiChar_t charId;
	const rtcwAiCharDef_t *def;
	char checkPath[MAX_QPATH];
	int weapOverride = -1;
	int skinIdx = 0;

	if ( !ent ) {
		return;
	}

	G_RtcwResolveEntitySkinAndChar( ent, &charId, &weapOverride, &skinIdx );
	def = BG_RtcwGetAiCharDef( (int)charId );
	if ( !def ) {
		G_FreeEntity( ent );
		return;
	}

	Com_sprintf( checkPath, sizeof( checkPath ), "models/players/%s/body.mds", def->modelDir );
	if ( !G_RtcwFileExists( checkPath ) ) {
		G_FreeEntity( ent );
		return;
	}

	/* Precache character animations & sounds up front so trigger_spawn has zero hitch */
	G_RtcwEnsureCharCache( charId );

	ent->count = (int)charId;
	ent->count2 = skinIdx;
	ent->watertype = weapOverride;

	if ( ent->spawnflags & 1 ) { /* TRIGGER_SPAWN */
		ent->s.eType = ET_INVISIBLE;
		ent->r.svFlags |= SVF_NOCLIENT;
		ent->r.contents = 0;
		ent->takedamage = qfalse;
		ent->use = G_RtcwAiTriggerSpawnUse;
		trap_UnlinkEntity( ent );
		return;
	}

	G_RtcwActivateMapAiEntity( ent );
}

void SP_ai_marker( gentity_t *ent ) {
	vec3_t dest, checkMins, checkMaxs;
	trace_t tr;

	if ( !ent ) {
		return;
	}

	ent->s.eType = ET_INVISIBLE;
	ent->r.svFlags |= SVF_NOCLIENT;
	G_SetOrigin( ent, ent->s.origin );

	if ( !( ent->spawnflags & 1 ) ) {
		VectorSet( checkMins, -14.0f, -14.0f, -24.0f );
		VectorSet( checkMaxs, 14.0f, 14.0f, 32.0f );

		ent->r.currentOrigin[2] += 1.0f;
		VectorSet( dest, ent->r.currentOrigin[0], ent->r.currentOrigin[1], ent->r.currentOrigin[2] - 4096.0f );
		trap_Trace( &tr, ent->r.currentOrigin, checkMins, checkMaxs, dest, ent->s.number, MASK_PLAYERSOLID | CONTENTS_MONSTERCLIP );
		if ( !tr.startsolid ) {
			G_SetOrigin( ent, tr.endpos );
		}
	}
}

static void G_RtcwAiTriggerWaitThink( gentity_t *ent ) {
	ent->nextthink = 0;
}

static void G_RtcwTouchAiTrigger( gentity_t *self, gentity_t *other, trace_t *trace ) {
	(void)trace;
	if ( !other || !other->client || ( other->r.svFlags & SVF_BOT ) ) {
		return;
	}
	if ( self->nextthink > level.time ) {
		return;
	}

	if ( self->aiName && self->target ) {
		G_RtcwAiScriptEventByName( self->aiName, "trigger", self->target );
	}

	if ( self->wait > 0.0f ) {
		self->think = G_RtcwAiTriggerWaitThink;
		self->nextthink = level.time + (int)( ( self->wait + self->random * crandom() ) * 1000.0f );
	} else {
		self->touch = NULL;
		self->think = G_FreeEntity;
		self->nextthink = level.time + FRAMETIME;
	}
}

static void G_RtcwUseAiTrigger( gentity_t *self, gentity_t *other, gentity_t *activator ) {
	(void)other;
	(void)activator;
	if ( self->r.linked ) {
		return;
	}
	self->use = NULL;
	self->touch = G_RtcwTouchAiTrigger;
	InitTrigger( self );
	trap_LinkEntity( self );
}

void SP_ai_trigger( gentity_t *ent ) {
	if ( !ent || !ent->aiName || !ent->target ) {
		if ( ent ) {
			G_FreeEntity( ent );
		}
		return;
	}
	G_SpawnFloat( "wait", "-1", &ent->wait );

	if ( ent->spawnflags & 1 ) {
		ent->use = G_RtcwUseAiTrigger;
		trap_UnlinkEntity( ent );
	} else {
		G_RtcwUseAiTrigger( ent, NULL, NULL );
	}
}

static void G_RtcwTouchAidoor( gentity_t *ent, gentity_t *other, trace_t *trace ) {
	gentity_t *door = NULL;

	(void)trace;
	if ( !other || other->s.eType != ET_AI_CHARACTER || ( other->s.eFlags & EF_DEAD ) || !ent->target ) {
		return;
	}

	while ( ( door = G_Find( door, FOFS( targetname ), ent->target ) ) != NULL ) {
		if ( door->s.eType != ET_MOVER ) {
			continue;
		}
		if ( door->moverState == MOVER_POS2 || door->moverState == MOVER_POS2ROTATE ) {
			if ( !( door->flags & FL_TOGGLE ) && door->wait != -1000 ) {
				door->nextthink = level.time + (int)door->wait + 3000;
			}
			continue;
		}
		if ( door->key > KEY_NONE ) {
			continue;
		}
		if ( door->moverState == MOVER_POS1 || door->moverState == MOVER_POS1ROTATE ) {
			Use_BinaryMover( door, ent, other );
		}
	}
}

void SP_trigger_aidoor( gentity_t *ent ) {
	if ( !ent || !ent->target ) {
		if ( ent ) {
			G_FreeEntity( ent );
		}
		return;
	}
	ent->touch = G_RtcwTouchAidoor;
	InitTrigger( ent );
	trap_LinkEntity( ent );
}
