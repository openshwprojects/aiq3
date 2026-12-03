/*
===========================================================================
Copyright (C) 1999-2010 id Software LLC, a ZeniMax Media company.

Server-side smart /spawn command, DRY RTCW monster step-slide physics,
wolfanim.cfg state/animation controller, damage/death/corpse handling,
and live combat AI (ai_loper melee, leaping pounce, and ground shock slam).
===========================================================================
*/
#include "g_local.h"
#include "bg_rtcw_ai.h"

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
	AI_ACT_LOPER_MELEE,
	AI_ACT_LOPER_LEAP_PREP,
	AI_ACT_LOPER_LEAP_AIR,
	AI_ACT_LOPER_LEAP_LAND,
	AI_ACT_LOPER_GROUND_SLAM
} rtcwAiAction_t;

typedef struct {
	qboolean			loaded;
	rtcwWolfAnimTable_t	animTable;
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
	int					animDeaths[3];
	int					numDeaths;
	int					animPains[4];
	int					numPains;
	int					sfxSight;
	int					sfxAttack[4];
	int					sfxDeath[3];
	int					sfxZap[3];
	int					sfxElectrocute;
} svRtcwCharCache_t;

typedef struct {
	qboolean			active;
	rtcwAiChar_t		charId;
	qboolean			friendly;
	qboolean			passive;
	rtcwAiBrainState_t	brainState;
	rtcwAiAction_t		action;
	int					actionStartTime;
	int					actionEndTime;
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
	int					nextLeapTime;
	int					nextGroundSlamTime;
	int					nextPainTime;
	int					electricZapEndTime;
	int					groundZapEndTime;
	int					blockedTime;
	float				strafeSign;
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

static const svRtcwCharCache_t *G_RtcwEnsureCharCache( rtcwAiChar_t charId ) {
	const rtcwAiCharDef_t *def;
	svRtcwCharCache_t *cc;
	static char s_animBuf[24576];
	char cfgPath[MAX_QPATH];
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
	for ( i = 0; i < 5; i++ ) {
		cc->animLegsExtra[i] = -1;
		cc->animTorsoAttack[i] = -1;
	}

	if ( def->isSkeletal ) {
		Com_sprintf( cfgPath, sizeof( cfgPath ), "models/players/%s/wolfanim.cfg", def->modelDir );
		if ( G_RtcwReadTextFile( cfgPath, s_animBuf, sizeof( s_animBuf ) )
			&& BG_RtcwParseWolfAnimText( s_animBuf, &cc->animTable ) ) {
			static const char *const legExtras[5] = {
				"legs_extra", "legs_extra2", "legs_extra3", "legs_extra4", "legs_extra5"
			};
			static const char *const torsoAttacks[5] = {
				"torso_attack", "torso_attack2", "torso_attack3", "torso_attack4", "torso_attack5"
			};
			static const char *const deaths[3] = {
				"both_death1", "both_death2", "both_death3"
			};
			static const char *const pains[4] = {
				"both_pain1", "both_pain2", "both_pain3", "both_pain4"
			};

			cc->animLegsIdle = G_RtcwFindNonEmptyAnim( &cc->animTable, "legs_idle" );
			cc->animLegsWalk = G_RtcwFindNonEmptyAnim( &cc->animTable, "legs_walk" );
			cc->animLegsRun = G_RtcwFindNonEmptyAnim( &cc->animTable, "legs_run" );
			cc->animLegsBack = G_RtcwFindNonEmptyAnim( &cc->animTable, "legs_back" );
			cc->animLegsJump = G_RtcwFindNonEmptyAnim( &cc->animTable, "legs_jump" );
			cc->animLegsLand = G_RtcwFindNonEmptyAnim( &cc->animTable, "legs_land" );
			cc->animTorsoStand = G_RtcwFindNonEmptyAnim( &cc->animTable, "torso_stand" );
			cc->animTorsoMove = G_RtcwFindNonEmptyAnim( &cc->animTable, "torso_move" );
			if ( cc->animTorsoMove < 0 ) {
				cc->animTorsoMove = cc->animTorsoStand;
			}

			for ( i = 0; i < 5; i++ ) {
				cc->animLegsExtra[i] = G_RtcwFindNonEmptyAnim( &cc->animTable, legExtras[i] );
				cc->animTorsoAttack[i] = G_RtcwFindNonEmptyAnim( &cc->animTable, torsoAttacks[i] );
			}
			for ( i = 0; i < 3; i++ ) {
				int dIdx = G_RtcwFindNonEmptyAnim( &cc->animTable, deaths[i] );
				if ( dIdx >= 0 ) {
					cc->animDeaths[cc->numDeaths++] = dIdx;
				}
			}
			for ( i = 0; i < 4; i++ ) {
				int pIdx = G_RtcwFindNonEmptyAnim( &cc->animTable, pains[i] );
				if ( pIdx >= 0 ) {
					cc->animPains[cc->numPains++] = pIdx;
				}
			}
		}
	}

	if ( charId == RTCW_AICHAR_LOPER ) {
		cc->sfxSight = G_SoundIndexIfExists( "sound/player/loper/growl1.wav" );
		cc->sfxAttack[0] = G_SoundIndexIfExists( "sound/player/loper/attack/attack1.wav" );
		cc->sfxAttack[1] = G_SoundIndexIfExists( "sound/player/loper/attack/attack2.wav" );
		cc->sfxAttack[2] = G_SoundIndexIfExists( "sound/player/loper/attack/attack3.wav" );
		cc->sfxAttack[3] = G_SoundIndexIfExists( "sound/player/loper/attack/attack4.wav" );
		cc->sfxDeath[0] = G_SoundIndexIfExists( "sound/player/loper/death/lop_death1.wav" );
		cc->sfxDeath[1] = G_SoundIndexIfExists( "sound/player/loper/death/lop_death2.wav" );
		cc->sfxDeath[2] = G_SoundIndexIfExists( "sound/player/loper/death/lop_death3.wav" );
		cc->sfxZap[0] = G_SoundIndexIfExists( "sound/world/electzap1.wav" );
		cc->sfxZap[1] = G_SoundIndexIfExists( "sound/world/electzap2.wav" );
		cc->sfxZap[2] = G_SoundIndexIfExists( "sound/world/electzap3.wav" );
		cc->sfxElectrocute = G_SoundIndexIfExists( "sound/world/electrocute.wav" );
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
			/* Friendly AI never attacks the local human player */
			if ( !( cand->r.svFlags & SVF_BOT ) ) {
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

	/* Wake up even if spawned passive when directly attacked */
	if ( attacker && attacker != self && ( attacker->client || attacker->s.eType == ET_AI_CHARACTER ) ) {
		if ( !( attacker->flags & FL_NOTARGET ) && !( st->friendly && attacker->client && !( attacker->r.svFlags & SVF_BOT ) ) ) {
			st->passive = qfalse;
			st->enemyNum = attacker->s.number;
			VectorCopy( attacker->r.currentOrigin, st->lastEnemyPos );
			st->lastEnemySeenTime = level.time;
			st->brainState = AI_BRAIN_COMBAT;
		}
	}

	cc = G_RtcwEnsureCharCache( st->charId );
	if ( cc && cc->numPains > 0 && st->action == AI_ACT_NONE && level.time >= st->nextPainTime ) {
		int pAnim = cc->animPains[rand() % cc->numPains];
		G_RtcwAiSetBothAnim( self, st, cc, pAnim, qtrue );
		st->nextPainTime = level.time + 1200;
	}
}

static void G_RtcwAiDie( gentity_t *self, gentity_t *inflictor, gentity_t *attacker, int damage, int mod ) {
	svRtcwAiState_t *st;
	const rtcwAiCharDef_t *def;
	const svRtcwCharCache_t *cc;
	const char *killerName = "World";

	(void)inflictor;
	(void)damage;
	(void)mod;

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
		st->brainState = AI_BRAIN_DEAD;
		st->action = AI_ACT_NONE;
		st->electricZapEndTime = 0;
		st->groundZapEndTime = 0;
		st->aimPitch = 0.0f;
		VectorClear( self->s.angles2 );

		cc = G_RtcwEnsureCharCache( st->charId );
		if ( cc ) {
			int r = rand() % 3;
			if ( cc->numDeaths > 0 ) {
				int dAnim = cc->animDeaths[r % cc->numDeaths];
				G_RtcwAiSetBothAnim( self, st, cc, dAnim, qtrue );
			}
			if ( cc->sfxDeath[r] > 0 ) {
				G_RtcwAiPlaySound( self, cc->sfxDeath[r] );
			} else if ( cc->sfxDeath[0] > 0 ) {
				G_RtcwAiPlaySound( self, cc->sfxDeath[0] );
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
G_RtcwAiCheckGround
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

/*
==================
G_RtcwAiRawSlideMove

Slide origin by velocity * dt along up to 4 clip planes. Returns qtrue if unblocked horizontally.
==================
*/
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
			/* Clip velocity against plane */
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

/*
==================
G_RtcwAiStepSlideMove

Full gravity, ground friction, stair step-up (18 units), and stair step-down monster physics.
==================
*/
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

	/* If blocked by a vertical riser while grounded (or low-jumping), try stepping up 18 units */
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

	/* Clamp smoothly down stairs/slopes when walking along ground */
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

/*
==================
G_RtcwRunLoperBrain

RTCW Loper combat controller:
- Attack 1: Close-range claw + electric shock (legs_extra / legs_extra2)
- Attack 2: Long-range leaping lightning pounce + crouch land (legs_extra3 -> legs_extra4)
- Attack 3: Radial ground electrical coil slam (legs_extra5)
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
			G_RtcwAiPlaySound( ent, cc->sfxSight );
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

	/* Handle active special attack state machine */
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
			G_RtcwAiPlaySound( ent, cc->sfxAttack[2] );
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

	/* No enemy: stand idle in breathing coil stance */
	if ( !enemy ) {
		if ( onGround ) {
			st->velocity[0] = 0.0f;
			st->velocity[1] = 0.0f;
		}
		G_RtcwAiSetLegsAnim( ent, st, cc, cc->animLegsIdle, qfalse, 0 );
		G_RtcwAiSetTorsoAnim( ent, st, cc, cc->animTorsoStand, qfalse, 0 );
		return;
	}

	G_RtcwAiTurnTowardYaw( ent, st->idealYaw, def->yawSpeed, dt );

	/* Choose between Loper's 3 signature attacks when in range & grounded */
	if ( onGround && hasLos ) {
		/* 1. Close-range melee swipe + shock */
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
			G_RtcwAiPlaySound( ent, cc->sfxAttack[pick] );
			return;
		}

		/* 2. Ground electrical coil slam at medium-close range */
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
			G_RtcwAiPlaySound( ent, cc->sfxAttack[3] );
			return;
		}

		/* 3. Leaping lightning pounce at mid-to-long range */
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

	/* Chase toward enemy on foot */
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

/*
==================
G_RunRtcwAiCharacter

Called every server frame from G_RunFrame for active ET_AI_CHARACTER entities.
==================
*/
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
		Com_Memset( st, 0, sizeof( *st ) );
		st->active = qtrue;
		st->charId = def->charId;
		st->friendly = G_IsRtcwFriendlyAi( ent );
		st->idealYaw = ent->r.currentAngles[YAW];
		st->enemyNum = -1;
		st->strafeSign = 1.0f;
		st->legsAnimIdx = cc ? cc->animLegsIdle : -1;
		st->torsoAnimIdx = cc ? cc->animTorsoStand : -1;
	}

	if ( st->brainState != AI_BRAIN_DEAD && !( ent->s.eFlags & EF_DEAD ) ) {
		if ( st->charId == RTCW_AICHAR_LOPER && cc ) {
			G_RtcwRunLoperBrain( ent, st, def, cc, dt );
		} else if ( cc ) {
			/* Baseline idle stance for characters whose specialized combat brains land in part029+ */
			if ( ent->s.groundEntityNum != ENTITYNUM_NONE ) {
				st->velocity[0] *= 0.7f;
				st->velocity[1] *= 0.7f;
			}
			if ( level.time >= st->legsLockEndTime ) {
				G_RtcwAiSetLegsAnim( ent, st, cc, cc->animLegsIdle, qfalse, 0 );
			}
			if ( level.time >= st->torsoLockEndTime ) {
				G_RtcwAiSetTorsoAnim( ent, st, cc, cc->animTorsoStand, qfalse, 0 );
			}
		}

		/* Sync electric discharge flags into entityState_t->generic1 */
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
	const svRtcwCharCache_t *cc;
	gentity_t *ai;
	svRtcwAiState_t *st;
	int baseFrame = 0;
	int legsAnimIdx = -1;
	int torsoAnimIdx = -1;

	def = BG_RtcwGetAiCharDef( (int)charId );
	if ( !def ) {
		return NULL;
	}

	cc = G_RtcwEnsureCharCache( charId );
	if ( cc && cc->animTable.valid ) {
		baseFrame = cc->animTable.baseFrame;
		legsAnimIdx = cc->animLegsIdle;
		torsoAnimIdx = cc->animTorsoStand;
	}

	ai = G_Spawn();
	ai->classname = (char *)def->classname;
	ai->s.eType = ET_AI_CHARACTER;
	ai->s.modelindex = (int)charId;
	ai->s.modelindex2 = 0;
	ai->s.weapon = ( weaponOverride > WP_NONE ) ? weaponOverride : def->defaultWeapon;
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
		st->idealYaw = angles[YAW];
		st->enemyNum = -1;
		st->strafeSign = ( rand() & 1 ) ? 1.0f : -1.0f;
		st->legsAnimIdx = legsAnimIdx;
		st->torsoAnimIdx = torsoAnimIdx;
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
			"print \"Usage: /spawn <model_path | ai_character | item_or_weapon | prop_classname> [frame|weapon|passive]\n\"" );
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

	/* 2. Multi-part AI character (e.g. /spawn ai_loper [passive], /spawn ai_soldier [wp_mp40]) */
	charId = BG_RtcwFindAiCharByName( arg1 );
	if ( charId != RTCW_AICHAR_NONE ) {
		const rtcwAiCharDef_t *def = BG_RtcwGetAiCharDef( (int)charId );
		qboolean passive = ( !Q_stricmp( arg2, "passive" ) || !Q_stricmp( arg2, "idle" ) ) ? qtrue : qfalse;
		int weapOverride = passive ? WP_NONE : G_RtcwResolveWeaponArg( arg2 );
		float spawnDist = ( def->maxs[0] > 24.0f ) ? 156.0f : 124.0f;
		gentity_t *ai;

		G_RtcwFindSpawnPointInFront( ent, spawnDist, def->mins, def->maxs, -def->mins[2], spawnOrigin, spawnAngles );
		ai = G_SpawnRtcwCharacterEntity( spawnOrigin, spawnAngles, charId, weapOverride, qfalse );
		if ( ai ) {
			if ( passive && ai->s.number >= 0 && ai->s.number < MAX_GENTITIES ) {
				s_svAiStates[ai->s.number].passive = qtrue;
			}
			trap_SendServerCommand( ent - g_entities,
				va( "print \"Spawned %s (%s)%s at (%.0f %.0f %.0f)\n\"",
					def->displayName, def->classname,
					passive ? " [passive]" : "",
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
