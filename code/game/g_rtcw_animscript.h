/*
===========================================================================
Copyright (C) 1999-2010 id Software LLC, a ZeniMax Media company.

RTCW character animation script (models/players/<dir>/wolfanim.script)
parser and condition-driven animation/sound selector for qagame.
===========================================================================
*/
#ifndef G_RTCW_ANIMSCRIPT_H
#define G_RTCW_ANIMSCRIPT_H

#include "../qcommon/q_shared.h"
#include "bg_rtcw_ai.h"

typedef enum {
	RTCW_ASTATE_RELAXED = 0,
	RTCW_ASTATE_QUERY,
	RTCW_ASTATE_ALERT,
	RTCW_ASTATE_COMBAT,
	RTCW_ASTATE_COUNT
} rtcwAnimState_t;

typedef enum {
	RTCW_AMOVE_IDLE = 0,
	RTCW_AMOVE_IDLECR,
	RTCW_AMOVE_WALK,
	RTCW_AMOVE_WALKCR,
	RTCW_AMOVE_WALKCRBK,
	RTCW_AMOVE_WALKBK,
	RTCW_AMOVE_RUN,
	RTCW_AMOVE_RUNBK,
	RTCW_AMOVE_STRAFERIGHT,
	RTCW_AMOVE_STRAFELEFT,
	RTCW_AMOVE_TURNRIGHT,
	RTCW_AMOVE_TURNLEFT,
	RTCW_AMOVE_COUNT
} rtcwAnimMoveType_t;

typedef enum {
	RTCW_AEVENT_FIREWEAPON = 0,
	RTCW_AEVENT_RAISEWEAPON,
	RTCW_AEVENT_RELOAD,
	RTCW_AEVENT_DEATH,
	RTCW_AEVENT_PAIN,
	RTCW_AEVENT_JUMP,
	RTCW_AEVENT_JUMPBK,
	RTCW_AEVENT_LAND,
	RTCW_AEVENT_REVIVE,
	RTCW_AEVENT_COUNT
} rtcwAnimEventType_t;

typedef enum {
	RTCW_IMPACT_NONE = 0,
	RTCW_IMPACT_HEAD,
	RTCW_IMPACT_CHEST,
	RTCW_IMPACT_GUT,
	RTCW_IMPACT_GROIN,
	RTCW_IMPACT_SHOULDER_RIGHT,
	RTCW_IMPACT_SHOULDER_LEFT,
	RTCW_IMPACT_KNEE_RIGHT,
	RTCW_IMPACT_KNEE_LEFT,
	RTCW_IMPACT_COUNT
} rtcwImpactPoint_t;

/* Condition flag bits on rtcwAnimQuery_t.condFlags */
#define RTCW_ACOND_FIRING		0x0001
#define RTCW_ACOND_CHARGING		0x0002
#define RTCW_ACOND_SECONDLIFE	0x0004
#define RTCW_ACOND_MOUNTED		0x0008
#define RTCW_ACOND_UNDERHAND	0x0010
#define RTCW_ACOND_STUNNED		0x0020
#define RTCW_ACOND_HEALTH_LVL1	0x0040
#define RTCW_ACOND_HEALTH_LVL2	0x0080
#define RTCW_ACOND_HEALTH_LVL3	0x0100
#define RTCW_ACOND_UNMATCHABLE	0x4000

/* Monster pseudo-weapon tokens used in wolfanim.script (monster1..monster3) */
#define RTCW_MONSTER_WEAP_1		1001
#define RTCW_MONSTER_WEAP_2		1002
#define RTCW_MONSTER_WEAP_3		1003

#define RTCW_MAX_SCRIPT_RULES		192
#define RTCW_MAX_SCRIPT_CHOICES		256
#define RTCW_MAX_SCRIPT_SOUNDS		64
#define RTCW_MAX_STATECHANGES		8

typedef struct {
	short	legsAnimIdx;
	short	torsoAnimIdx;
	short	durationMs;
	short	soundSlot;
} rtcwAnimScriptChoice_t;

typedef struct {
	unsigned int	weapMask;
	unsigned int	enemyWeapMask;
	unsigned int	moveMask;
	int				impactMask;
	int				reqFlags;
	char			specialCondition[48];
	int				firstChoice;
	int				numChoices;
} rtcwAnimScriptRule_t;

typedef struct {
	int				firstRule;
	int				numRules;
} rtcwAnimScriptBlock_t;

typedef struct {
	byte					fromState;
	byte					toState;
	rtcwAnimScriptBlock_t	block;
} rtcwAnimStateChange_t;

typedef struct {
	qboolean				valid;
	int						numRules;
	rtcwAnimScriptRule_t	rules[RTCW_MAX_SCRIPT_RULES];
	int						numChoices;
	rtcwAnimScriptChoice_t	choices[RTCW_MAX_SCRIPT_CHOICES];
	int						numSounds;
	char					soundAliases[RTCW_MAX_SCRIPT_SOUNDS][48];
	rtcwAnimScriptBlock_t	moveBlocks[RTCW_ASTATE_COUNT][RTCW_AMOVE_COUNT];
	rtcwAnimScriptBlock_t	eventBlocks[RTCW_AEVENT_COUNT];
	int						numStateChanges;
	rtcwAnimStateChange_t	stateChanges[RTCW_MAX_STATECHANGES];
} rtcwAnimScript_t;

typedef struct {
	rtcwAnimState_t		state;
	rtcwAnimMoveType_t	moveType;
	int					weapon;
	int					enemyWeaponMod;
	rtcwImpactPoint_t	impactPoint;
	int					condFlags;
	const char			*specialCondition;
} rtcwAnimQuery_t;

unsigned int G_RtcwWeaponToScriptMask( int weapon );
unsigned int G_RtcwModToEnemyScriptMask( int mod );

qboolean G_RtcwParseWolfAnimScript( const char *text, const rtcwWolfAnimTable_t *animTable,
	rtcwAnimScript_t *outScript );

qboolean G_RtcwSelectMoveAnim( const rtcwAnimScript_t *script, const rtcwWolfAnimTable_t *animTable,
	const rtcwAnimQuery_t *query, int *outLegsIdx, int *outTorsoIdx );

qboolean G_RtcwSelectEventAnim( const rtcwAnimScript_t *script, const rtcwWolfAnimTable_t *animTable,
	rtcwAnimEventType_t eventType, const rtcwAnimQuery_t *query,
	int *outLegsIdx, int *outTorsoIdx, int *outDurationMs,
	char *outSoundAlias, int soundAliasSize );

qboolean G_RtcwSelectStateChangeAnim( const rtcwAnimScript_t *script,
	rtcwAnimState_t fromState, rtcwAnimState_t toState, const rtcwAnimQuery_t *query,
	int *outLegsIdx, int *outTorsoIdx, int *outDurationMs,
	char *outSoundAlias, int soundAliasSize );

#endif
