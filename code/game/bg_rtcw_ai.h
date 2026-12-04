/*
===========================================================================
Copyright (C) 1999-2010 id Software LLC, a ZeniMax Media company.

Shared RTCW AI character definitions, wolfanim.cfg frame table helpers,
and multi-part character metadata used by both qagame and cgame.
===========================================================================
*/
#ifndef BG_RTCW_AI_H
#define BG_RTCW_AI_H

#include "../qcommon/q_shared.h"

/* entityState_t->generic1 marker for raw /spawn <modelpath> preview entities */
#define RTCW_SPAWNMODEL_PREVIEW		0x41
#define RTCW_ZOMBIE_SPIRIT_MARKER	0x42

/* entityState_t->generic1 bitflags for ET_AI_CHARACTER */
#define RTCW_AIFLAG_FRIENDLY		0x01
#define RTCW_AIFLAG_ELECTRIC_ZAP	0x02
#define RTCW_AIFLAG_GROUND_ZAP		0x04

typedef enum {
	RTCW_AICHAR_NONE = 0,
	RTCW_AICHAR_LOPER,
	RTCW_AICHAR_SOLDIER,
	RTCW_AICHAR_AMERICAN,
	RTCW_AICHAR_ZOMBIE,
	RTCW_AICHAR_WARZOMBIE,
	RTCW_AICHAR_VENOM,
	RTCW_AICHAR_ELITEGUARD,
	RTCW_AICHAR_BLACKGUARD,
	RTCW_AICHAR_PARTISAN,
	RTCW_AICHAR_CIVILIAN,
	RTCW_AICHAR_DRZ,
	RTCW_AICHAR_DOC,
	RTCW_AICHAR_OFFICER,
	RTCW_AICHAR_SUPERSOLDIER,
	RTCW_AICHAR_STIMSOLDIER_DUAL,
	RTCW_AICHAR_STIMSOLDIER_ROCKET,
	RTCW_AICHAR_STIMSOLDIER_TESLA,
	RTCW_AICHAR_PROTOSOLDIER,
	RTCW_AICHAR_HELGA,
	RTCW_AICHAR_HEINRICH,
	RTCW_AICHAR_DEATHSHEAD,
	RTCW_AICHAR_HIMMLER,
	RTCW_AICHAR_ZEMPH,
	RTCW_AICHAR_DIRECTOR,
	RTCW_AICHAR_HELGA_HUMAN,
	RTCW_AICHAR_INGE,
	RTCW_AICHAR_EVA,
	RTCW_AICHAR_PRIESTESS,
	RTCW_AICHAR_HANS,
	RTCW_AICHAR_HIGGS,
	RTCW_AICHAR_JACK,
	RTCW_AICHAR_MURPHY,
	RTCW_AICHAR_TRENCH,
	RTCW_AICHAR_DARKKNIGHT,
	RTCW_AICHAR_FEMZOMBIE,
	RTCW_AICHAR_Q3_SARGE,
	RTCW_AICHAR_Q3_RANGER,
	RTCW_AICHAR_Q3_GRUNT,
	RTCW_AICHAR_Q3_VISOR,
	RTCW_AICHAR_Q3_MAJOR,
	RTCW_AICHAR_COUNT
} rtcwAiChar_t;

typedef enum {
	RTCW_AITEAM_NAZI = 0,
	RTCW_AITEAM_ALLIES,
	RTCW_AITEAM_MONSTER,
	RTCW_AITEAM_NEUTRAL
} rtcwAiTeam_t;

typedef struct {
	rtcwAiChar_t	charId;
	const char		*classname;
	const char		*shortAlias;
	const char		*displayName;
	const char		*modelDir;
	const char		*defaultSkin;
	vec3_t			mins;
	vec3_t			maxs;
	int				defaultHealth;
	int				defaultWeapon;
	rtcwAiTeam_t	defaultTeam;
	float			runSpeed;
	float			walkSpeed;
	float			yawSpeed;
	qboolean		isSkeletal;
	qboolean		hasSpinner;
	const char		*ambientLoopSound;
} rtcwAiCharDef_t;

typedef struct {
	char			name[48];
	int				firstFrame;
	int				numFrames;
	int				loopFrames;
	int				frameLerp;
	int				moveSpeed;
} rtcwAnimSpan_t;

#define RTCW_MAX_WOLFANIMS		256
#define RTCW_AI_ANIM_MASK		0xFFFF
#define RTCW_AI_ANIM_TOGGLEBIT	0x10000

typedef struct {
	qboolean		valid;
	qboolean		isSkeletal;
	int				version;
	int				numAnims;
	int				baseFrame;
	int				legsIdleIndex;
	int				torsoStandIndex;
	rtcwAnimSpan_t	anims[RTCW_MAX_WOLFANIMS];
} rtcwWolfAnimTable_t;

const rtcwAiCharDef_t *BG_RtcwGetAiCharDef( int charId );
rtcwAiChar_t BG_RtcwFindAiCharByName( const char *name );

qboolean BG_RtcwParseWolfAnimText( const char *text, rtcwWolfAnimTable_t *outTable );
qboolean BG_RtcwParseQ3AnimText( const char *text, rtcwWolfAnimTable_t *outTable );
int BG_RtcwFindWolfAnimIndex( const rtcwWolfAnimTable_t *table, const char *animName );
int BG_RtcwWolfAnimDurationMs( const rtcwAnimSpan_t *span );

#endif
