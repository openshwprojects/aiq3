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
	AI_ACT_LOPER_GROUND_SLAM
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
	int					animMeleeAttacks[7];
	int					numMeleeAttacks;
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
	int					modelSpiritSkull;
} svRtcwCharCache_t;

typedef struct {
	qboolean			active;
	rtcwAiChar_t		charId;
	qboolean			friendly;
	qboolean			passive;
	rtcwAiBrainState_t	brainState;
	rtcwAnimState_t		scriptState;
	rtcwAnimMoveType_t	scriptMoveType;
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
	float				aimPitch;
	int					enemyNum;
	vec3_t				lastEnemyPos;
	int					lastEnemySeenTime;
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
	int					nextVoiceTime;
	int					nextTacticTime;
	int					tacticMode;
	int					electricZapEndTime;
	int					groundZapEndTime;
	int					blockedTime;
	float				strafeSign;
	int					lastHitMod;
	rtcwImpactPoint_t	lastImpactPoint;
	int					clipAmmo;
	int					burstShotsLeft;
	int					nextShotTime;
	int					nextBurstTime;
	int					leaderEntNum;
	int					followMoveMode;
} svRtcwAiState_t;

static svRtcwCharCache_t	s_svCharCache[RTCW_AICHAR_COUNT];
static svRtcwAiState_t		s_svAiStates[MAX_GENTITIES];

void G_InitRtcwAiSystem( void ) {
	Com_Memset( s_svCharCache, 0, sizeof( s_svCharCache ) );
	Com_Memset( s_svAiStates, 0, sizeof( s_svAiStates ) );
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
	for ( i = 0; i < 5; i++ ) {
		cc->animLegsExtra[i] = -1;
		cc->animTorsoAttack[i] = -1;
	}

	if ( def->isSkeletal ) {
		Com_sprintf( path, sizeof( path ), "models/players/%s/wolfanim.cfg", def->modelDir );
		if ( G_RtcwReadTextFile( path, s_textBuf, sizeof( s_textBuf ) )
			&& BG_RtcwParseWolfAnimText( s_textBuf, &cc->animTable ) ) {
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
			cc->animLegsWalk = G_RtcwFindNonEmptyAnim( &cc->animTable, "legs_walk" );
			cc->animLegsRun = G_RtcwFindNonEmptyAnim( &cc->animTable, "legs_run" );
			if ( cc->animLegsRun < 0 ) {
				cc->animLegsRun = G_RtcwFindNonEmptyAnim( &cc->animTable, "run" );
			}
			cc->animLegsBack = G_RtcwFindNonEmptyAnim( &cc->animTable, "legs_back" );
			cc->animLegsJump = G_RtcwFindNonEmptyAnim( &cc->animTable, "legs_jump" );
			cc->animLegsLand = G_RtcwFindNonEmptyAnim( &cc->animTable, "legs_land" );
			cc->animTorsoStand = G_RtcwFindNonEmptyAnim( &cc->animTable, "torso_stand" );
			cc->animTorsoMove = G_RtcwFindNonEmptyAnim( &cc->animTable, "torso_move" );
			if ( cc->animTorsoMove < 0 ) {
				cc->animTorsoMove = cc->animTorsoStand;
			}

			cc->animZombieSpirit = G_RtcwFindNonEmptyAnim( &cc->animTable, "both_attack1" );
			cc->animSoldierKick = G_RtcwFindNonEmptyAnim( &cc->animTable, "kick" );
			cc->animCombatRoll = G_RtcwFindNonEmptyAnim( &cc->animTable, "roll" );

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
	} else if ( charId == RTCW_AICHAR_ZOMBIE || charId == RTCW_AICHAR_WARZOMBIE ) {
		for ( i = 1; i <= 4; i++ ) {
			G_RtcwAddCachedSfx( cc->sfxSight, &cc->numSfxSight, 4, va( "sound/Zombie/firstsight/firstsight%d.wav", i ) );
			G_RtcwAddCachedSfx( cc->sfxAttack, &cc->numSfxAttack, 4, va( "sound/Zombie/attack/attack%d.wav", i ) );
		}
		G_RtcwAddCachedSfx( cc->sfxPain, &cc->numSfxPain, 4, "sound/Zombie/pain/pain25.wav" );
		G_RtcwAddCachedSfx( cc->sfxPain, &cc->numSfxPain, 4, "sound/Zombie/pain/pain50.wav" );
		G_RtcwAddCachedSfx( cc->sfxPain, &cc->numSfxPain, 4, "sound/Zombie/pain/pain75.wav" );
		if ( charId == RTCW_AICHAR_WARZOMBIE ) {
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

	st->scriptState = state;
	st->scriptMoveType = moveType;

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

static qboolean G_RtcwAiHasLineOfSight( const gentity_t *aiEnt, const gentity_t *targ ) {
	vec3_t eye, targChest;
	trace_t tr;

	VectorCopy( aiEnt->r.currentOrigin, eye );
	eye[2] += aiEnt->r.maxs[2] - 8.0f;

	VectorCopy( targ->r.currentOrigin, targChest );
	targChest[2] += ( targ->r.maxs[2] > 12.0f ) ? ( targ->r.maxs[2] * 0.55f ) : 16.0f;

	trap_Trace( &tr, eye, NULL, NULL, targChest, aiEnt->s.number, MASK_SOLID );
	if ( tr.fraction >= 1.0f || tr.entityNum == targ->s.number ) {
		return qtrue;
	}
	return qfalse;
}

static int G_RtcwAiFindBestEnemy( gentity_t *ent, svRtcwAiState_t *st, float maxDist ) {
	int i;
	int bestEnt = -1;
	float bestDist = maxDist;

	if ( st->passive ) {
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

	(void)damage;
	if ( !self || self->s.number < 0 || self->s.number >= MAX_GENTITIES ) {
		return;
	}
	st = &s_svAiStates[self->s.number];
	if ( !st->active || st->brainState == AI_BRAIN_DEAD ) {
		return;
	}

	/* Wake up immediately onto attacker */
	if ( attacker && attacker != self && ( attacker->client || attacker->s.eType == ET_AI_CHARACTER ) ) {
		if ( !( attacker->flags & FL_NOTARGET ) && !( st->friendly && attacker->client && !( attacker->r.svFlags & SVF_BOT ) ) ) {
			st->passive = qfalse;
			st->enemyNum = attacker->s.number;
			VectorCopy( attacker->r.currentOrigin, st->lastEnemyPos );
			st->lastEnemySeenTime = level.time;
			st->brainState = AI_BRAIN_COMBAT;
		}
	}

	/* Loper intentionally has no pain flinch in RTCW */
	if ( st->charId == RTCW_AICHAR_LOPER || level.time < st->nextPainTime ) {
		return;
	}

	cc = G_RtcwEnsureCharCache( st->charId );
	if ( !cc ) {
		return;
	}

	if ( st->action == AI_ACT_NONE && cc->animScript ) {
		rtcwAnimQuery_t q;
		int legsIdx = -1, torsoIdx = -1, durMs = 0;
		char sndAlias[48];

		G_RtcwAiBuildAnimQuery( self, st, st->scriptState, st->scriptMoveType, 0, &q );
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
		st->aimPitch = 0.0f;
		VectorClear( self->s.angles2 );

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

	if ( !onGround ) {
		st->velocity[2] -= g_gravity.value * dt;
	} else if ( st->brainState == AI_BRAIN_DEAD ) {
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

	if ( !cleanMove && ( onGround || st->velocity[2] < 120.0f ) ) {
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

	if ( onGround && st->velocity[2] <= 0.0f ) {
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

static qboolean G_RtcwRunFriendlyFollowLeader( gentity_t *ent, svRtcwAiState_t *st,
	const rtcwAiCharDef_t *def, const svRtcwCharCache_t *cc, qboolean onGround, float dt )
{
	gentity_t *leader;
	vec3_t toLeader, flatDir, steer, sepVec, right;
	float dist2d, sepLen;
	int i;

	if ( !st->friendly || st->passive ) {
		return qfalse;
	}

	leader = G_RtcwFindLeaderPlayer( ent, st );
	if ( !leader ) {
		return qfalse;
	}

	VectorSubtract( leader->r.currentOrigin, ent->r.currentOrigin, toLeader );
	VectorSet( flatDir, toLeader[0], toLeader[1], 0.0f );
	dist2d = VectorNormalize( flatDir );

	/* Lateral separation from fellow friendly squadmates so multiple friends stand side-by-side */
	VectorClear( sepVec );
	for ( i = MAX_CLIENTS; i < level.num_entities; i++ ) {
		gentity_t *other = &g_entities[i];
		vec3_t away;
		float sepDist;

		if ( !other->inuse || other == ent || other->s.eType != ET_AI_CHARACTER || ( other->s.eFlags & EF_DEAD ) ) {
			continue;
		}
		if ( !G_IsRtcwFriendlyAi( other ) ) {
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
		if ( dist2d < 185.0f ) {
			st->followMoveMode = ( dist2d > 115.0f ) ? 1 : 0;
		}
	} else if ( st->followMoveMode == 1 ) {
		if ( dist2d > 245.0f ) {
			st->followMoveMode = 2;
		} else if ( dist2d < 110.0f && sepLen < 0.25f ) {
			st->followMoveMode = 0;
		}
	} else {
		if ( dist2d > 245.0f ) {
			st->followMoveMode = 2;
		} else if ( dist2d > 140.0f || sepLen >= 0.35f ) {
			st->followMoveMode = 1;
		}
	}

	if ( st->followMoveMode == 0 ) {
		if ( dist2d > 24.0f ) {
			st->idealYaw = vectoyaw( flatDir );
			G_RtcwAiTurnTowardYaw( ent, st->idealYaw, def->yawSpeed * 0.85f, dt );
		}
		if ( onGround ) {
			st->velocity[0] = 0.0f;
			st->velocity[1] = 0.0f;
		}
		if ( st->charId == RTCW_AICHAR_LOPER ) {
			G_RtcwAiSetLegsAnim( ent, st, cc, cc->animLegsIdle, qfalse, 0 );
			G_RtcwAiSetTorsoAnim( ent, st, cc, cc->animTorsoStand, qfalse, 0 );
		} else {
			G_RtcwAiApplyLocomotionAnim( ent, st, cc, RTCW_ASTATE_ALERT, RTCW_AMOVE_IDLE, 0 );
		}
		return qtrue;
	}

	if ( dist2d > 115.0f ) {
		VectorCopy( flatDir, steer );
		VectorMA( steer, 0.95f, sepVec, steer );
	} else {
		VectorCopy( sepVec, steer );
	}

	if ( level.time < st->blockedTime ) {
		AngleVectors( ent->r.currentAngles, NULL, right, NULL );
		VectorMA( steer, 0.70f * st->strafeSign, right, steer );
	}
	if ( VectorNormalize( steer ) > 0.1f ) {
		st->idealYaw = vectoyaw( steer );
	}
	G_RtcwAiTurnTowardYaw( ent, st->idealYaw, def->yawSpeed, dt );

	if ( onGround ) {
		float spd = ( st->followMoveMode == 2 ) ? def->runSpeed : ( def->walkSpeed * 1.2f );
		st->velocity[0] = steer[0] * spd;
		st->velocity[1] = steer[1] * spd;
		if ( st->charId == RTCW_AICHAR_LOPER ) {
			int lAnim = ( st->followMoveMode == 2 && cc->animLegsRun >= 0 ) ? cc->animLegsRun : cc->animLegsWalk;
			G_RtcwAiSetLegsAnim( ent, st, cc, lAnim >= 0 ? lAnim : cc->animLegsRun, qfalse, 0 );
			G_RtcwAiSetTorsoAnim( ent, st, cc, cc->animTorsoMove, qfalse, 0 );
		} else {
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
		if ( st->enemyNum != foundEnemy && st->brainState == AI_BRAIN_RELAXED ) {
			G_RtcwAiPlayRandomSfx( ent, cc->sfxSight, cc->numSfxSight );
		}
		st->enemyNum = foundEnemy;
		st->brainState = AI_BRAIN_COMBAT;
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
		G_RtcwAiApplyLocomotionAnim( ent, st, cc, RTCW_ASTATE_RELAXED, RTCW_AMOVE_IDLE, 0 );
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

		/* Medium-range ghostly Spirit Skull launch (ai_zombie) */
		if ( st->charId == RTCW_AICHAR_ZOMBIE && cc->modelSpiritSkull > 0 && cc->animZombieSpirit >= 0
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

	foundEnemy = G_RtcwAiFindBestEnemy( ent, st, 1450.0f );
	if ( foundEnemy >= 0 ) {
		if ( st->brainState == AI_BRAIN_RELAXED ) {
			st->brainState = AI_BRAIN_COMBAT;
			st->nextBurstTime = level.time + 380;
			G_RtcwAiPlayRandomSfx( ent, cc->sfxSight, cc->numSfxSight );
			st->nextVoiceTime = level.time + 5500 + ( rand() % 3000 );
			if ( cc->animScript ) {
				rtcwAnimQuery_t sq;
				int sLegs = -1, sTorso = -1, sDur = 0;
				char sAlias[48];
				G_RtcwAiBuildAnimQuery( ent, st, RTCW_ASTATE_COMBAT, RTCW_AMOVE_IDLE, 0, &sq );
				if ( G_RtcwSelectStateChangeAnim( cc->animScript, RTCW_ASTATE_ALERT, RTCW_ASTATE_COMBAT,
					&sq, &sLegs, &sTorso, &sDur, sAlias, sizeof( sAlias ) ) ) {
					int clampDur = ( sDur > 500 ) ? 500 : sDur;
					if ( sLegs >= 0 ) G_RtcwAiSetLegsAnim( ent, st, cc, sLegs, qtrue, clampDur );
					if ( sTorso >= 0 ) G_RtcwAiSetTorsoAnim( ent, st, cc, sTorso, qtrue, clampDur );
				}
			}
		}
		st->enemyNum = foundEnemy;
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
		G_RtcwAiApplyLocomotionAnim( ent, st, cc, RTCW_ASTATE_RELAXED, RTCW_AMOVE_IDLE, 0 );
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
		G_RtcwAiApplyLocomotionAnim( ent, st, cc, RTCW_ASTATE_COMBAT, RTCW_AMOVE_IDLE, 0 );
		G_AddEvent( ent, EV_FILL_CLIP, 0 );
		st->action = AI_ACT_RELOAD;
		st->actionStartTime = level.time;
		st->actionEndTime = level.time + rDur;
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
			if ( level.time < st->blockedTime ) {
				VectorMA( fwd, 0.7f * st->strafeSign, right, steer );
			} else {
				VectorMA( fwd, 0.18f * st->strafeSign, right, steer );
			}
			VectorNormalize( steer );
			st->velocity[0] = steer[0] * def->runSpeed;
			st->velocity[1] = steer[1] * def->runSpeed;
			G_RtcwAiApplyLocomotionAnim( ent, st, cc, RTCW_ASTATE_COMBAT, RTCW_AMOVE_RUN, 0 );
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

	/* Ranged weapon burst & shot execution */
	if ( hasGun && hasLos && dist2d <= wprof.maxFireDist ) {
		float yawDiff = (float)fabs( AngleNormalize180( st->idealYaw - ent->r.currentAngles[YAW] ) );
		if ( yawDiff <= 28.0f ) {
			if ( st->burstShotsLeft <= 0 && level.time >= st->nextBurstTime ) {
				int span = wprof.burstMax - wprof.burstMin + 1;
				st->burstShotsLeft = wprof.burstMin + ( span > 1 ? ( rand() % span ) : 0 );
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
				muzzleOrg[2] += 30.0f;
				VectorMA( muzzleOrg, 18.0f, aimFwd, muzzleOrg );
				VectorMA( muzzleOrg, 5.0f, aimRight, muzzleOrg );

				VectorCopy( enemy->r.currentOrigin, targChest );
				targChest[2] += ( enemy->r.maxs[2] > 12.0f ) ? ( enemy->r.maxs[2] * 0.55f ) : 16.0f;
				VectorSubtract( targChest, muzzleOrg, aimVec );
				vectoangles( aimVec, aimAngles );

				if ( cc->animScript ) {
					rtcwAnimQuery_t fq;
					G_RtcwAiBuildAnimQuery( ent, st, RTCW_ASTATE_COMBAT, st->scriptMoveType, RTCW_ACOND_FIRING, &fq );
					if ( G_RtcwSelectEventAnim( cc->animScript, &cc->animTable, RTCW_AEVENT_FIREWEAPON, &fq,
						&fLegs, &fTorso, &fDur, fSnd, sizeof( fSnd ) ) ) {
						if ( fLegs >= 0 && fLegs < cc->animTable.numAnims ) {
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

				G_FireAiWeapon( ent, muzzleOrg, aimAngles, wprof.spreadScale );

				if ( wprof.usesClips && st->clipAmmo > 0 ) {
					st->clipAmmo--;
				}
				st->burstShotsLeft--;
				st->nextShotTime = level.time + wprof.shotIntervalMs;
				if ( st->burstShotsLeft <= 0 ) {
					ent->s.eFlags &= ~EF_FIRING;
					st->nextBurstTime = level.time + wprof.burstCooldownMinMs
						+ ( wprof.burstCooldownJitterMs > 0 ? ( rand() % wprof.burstCooldownJitterMs ) : 0 );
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
		if ( st->enemyNum != foundEnemy && st->brainState == AI_BRAIN_RELAXED ) {
			G_RtcwAiPlayRandomSfx( ent, cc->sfxSight, cc->numSfxSight );
		}
		st->enemyNum = foundEnemy;
		st->brainState = AI_BRAIN_COMBAT;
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
	}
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
		st->friendly = G_IsRtcwFriendlyAi( ent );
		st->idealYaw = ent->r.currentAngles[YAW];
		st->enemyNum = -1;
		st->leaderEntNum = -1;
		st->strafeSign = 1.0f;
		st->legsAnimIdx = cc ? cc->animLegsIdle : -1;
		st->torsoAnimIdx = cc ? cc->animTorsoStand : -1;
		if ( G_RtcwGetAiWeaponProfile( ent->s.weapon, &initProf ) ) {
			st->clipAmmo = initProf.clipSize;
		}
	}

	if ( st->brainState != AI_BRAIN_DEAD && !( ent->s.eFlags & EF_DEAD ) ) {
		if ( st->charId == RTCW_AICHAR_LOPER && cc ) {
			G_RtcwRunLoperBrain( ent, st, def, cc, dt );
		} else if ( ( st->charId == RTCW_AICHAR_ZOMBIE || st->charId == RTCW_AICHAR_WARZOMBIE ) && cc ) {
			G_RtcwRunZombieBrain( ent, st, def, cc, dt );
		} else if ( cc ) {
			G_RtcwRunHumanBrain( ent, st, def, cc, dt );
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

	cleanMove = G_RtcwAiStepSlideMove( ent, st, dt );
	if ( !cleanMove && st->brainState == AI_BRAIN_COMBAT && st->action == AI_ACT_NONE ) {
		if ( level.time >= st->blockedTime ) {
			st->strafeSign = ( rand() & 1 ) ? 1.0f : -1.0f;
		}
		st->blockedTime = level.time + 450;
	}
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

gentity_t *G_SpawnRtcwCharacterEntity( const vec3_t origin, const vec3_t angles,
	rtcwAiChar_t charId, int weaponOverride, qboolean friendly )
{
	const rtcwAiCharDef_t *def;
	const svRtcwCharCache_t *cc;
	gentity_t *ai;
	svRtcwAiState_t *st;
	int chosenWeapon;
	int baseFrame = 0;
	int legsAnimIdx = -1;
	int torsoAnimIdx = -1;

	def = BG_RtcwGetAiCharDef( (int)charId );
	if ( !def ) {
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
			RegisterItem( wItem );
			SaveRegisteredItems();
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

	ai = G_Spawn();
	ai->classname = (char *)def->classname;
	ai->s.eType = ET_AI_CHARACTER;
	ai->s.modelindex = (int)charId;
	ai->s.modelindex2 = 0;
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

	G_SetOrigin( ai, (float *)origin );
	G_SetAngle( ai, (float *)angles );
	VectorCopy( angles, ai->r.currentAngles );
	VectorCopy( angles, ai->s.angles );
	ai->s.pos.trType = TR_INTERPOLATE;
	ai->s.apos.trType = TR_INTERPOLATE;
	trap_LinkEntity( ai );

	if ( ai->s.number >= 0 && ai->s.number < MAX_GENTITIES ) {
		st = &s_svAiStates[ai->s.number];
		Com_Memset( st, 0, sizeof( *st ) );
		st->active = qtrue;
		st->charId = charId;
		st->friendly = friendly;
		st->brainState = AI_BRAIN_RELAXED;
		st->scriptState = RTCW_ASTATE_RELAXED;
		st->scriptMoveType = RTCW_AMOVE_IDLE;
		st->idealYaw = angles[YAW];
		st->enemyNum = -1;
		st->leaderEntNum = -1;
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

		RegisterItem( item );
		SaveRegisteredItems();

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
		if ( check->s.eType == ET_AI_CHARACTER
			|| ( check->classname && ( !Q_stricmp( check->classname, "spawned_model_preview" )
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
