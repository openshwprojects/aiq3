/*
===========================================================================
Copyright (C) 1999-2010 id Software LLC, a ZeniMax Media company.

Client-side multi-part RTCW character (.mds skeletal body + .mdc head,
spinner, and skin-driven accessories) registration, wolfanim.cfg lerpFrame
interpolation, footsteps, eye blinks, and Loper dynamic lightning effects.
===========================================================================
*/
#include "cg_local.h"
#include "../game/bg_rtcw_ai.h"
#include "../qcommon/qfiles.h"
#include "../qcommon/mdc_format.h"

#define RTCW_LOPER_SPINNER_SPEED	0.3f
#define RTCW_MAX_CHAR_ACCS			6
#define RTCW_MAX_ARMOR_SLOTS		22
#define RTCW_SUPER_HELMET_LOST_BIT	( 1u << 15 )
#define RTCW_LOPER_MAX_BOLTS		12

typedef struct {
	qhandle_t		model;
	qhandle_t		skin;
	char			tagName[32];
} cgRtcwAccAttachment_t;

typedef struct {
	const char		*tagName;
	qhandle_t		hIntact;
	qhandle_t		hDam1;
	qhandle_t		hDam2;
} cgRtcwArmorSlot_t;

typedef struct {
	qboolean				attempted;
	qboolean				valid;
	qhandle_t				bodyModel;
	qhandle_t				bodySkin;
	qhandle_t				torsoModel;
	qhandle_t				torsoSkin;
	qhandle_t				headModel;
	qhandle_t				headSkin;
	int						headNumFrames;
	qhandle_t				spinnerModel;
	float					modelScale;
	int						numAccs;
	cgRtcwAccAttachment_t	accs[RTCW_MAX_CHAR_ACCS];
	int						numArmorSlots;
	int						numDynamicArmorSlots;
	cgRtcwArmorSlot_t		armorSlots[RTCW_MAX_ARMOR_SLOTS];
	sfxHandle_t				sfxArmorBreak[4];
	rtcwWolfAnimTable_t		animTable;
	int						idxLegsWalk;
	int						idxLegsRun;
	int						idxLegsBack;
	sfxHandle_t				sfxLoperClank[4];
	sfxHandle_t				sfxLoperStep[4];
	sfxHandle_t				sfxZap[3];
	sfxHandle_t				sfxElectrocute;
} cgRtcwCharMedia_t;

typedef struct {
	qboolean	initialized;
	int			animCode;
	int			frame;
	int			frameTime;
	int			oldFrame;
	int			oldFrameTime;
	float		backlerp;
} cgRtcwAnimTrack_t;

typedef struct {
	qboolean		initialized;
	qboolean		enabled;
	unsigned int	seed;
	int				lastTime;
	int				teleportBit;
	int				pauseUntil;
	int				nextDebugTime;
	float			speed;
	vec3_t			offset;
	vec3_t			ideal;
} cgRtcwHeadLook_t;

typedef struct {
	qboolean		initialized;
	unsigned int	seed;
	qhandle_t		model;
	int				teleportBit;
	int				lastTime;
	int				frame;
	int				oldFrame;
	int				frameTime;
	int				oldFrameTime;
	int				sampleTotal;
	int				sampleTime;
	int				nextDebugTime;
	float			backlerp;
} cgRtcwHeadTalk_t;

typedef struct {
	int					trailMarker;
	int					charId;
	cgRtcwAnimTrack_t	legs;
	cgRtcwAnimTrack_t	torso;
	cgRtcwHeadLook_t	headLook;
	cgRtcwHeadTalk_t	headTalk;
	qboolean			dead;
	qboolean			holdDeathPose;
	int					lastStepFrame;
	float				spinnerAngle;
	int					lastRenderTime;
	int					nextBlinkTime;
	int					blinkEndTime;
	qboolean			prevArmorInit;
	unsigned int		prevArmorMask;
	vec3_t				boltPoints[RTCW_LOPER_MAX_BOLTS];
	int					boltTimes[RTCW_LOPER_MAX_BOLTS];
	int					nextBoltSoundTime;
	int					lastGroundChargeTime;
	int					groundValidTime;
	int					groundToggle;
} cgRtcwAiEntState_t;

typedef struct {
	qboolean				checked;
	qboolean				valid;
	char					spec[MAX_QPATH];
	qhandle_t				bodySkin;
	qhandle_t				headModel;
	qhandle_t				headSkin;
	int						headNumFrames;
	float					modelScale;
	int						numAccs;
	cgRtcwAccAttachment_t	accs[RTCW_MAX_CHAR_ACCS];
} cgRtcwSkinVariant_t;

static cgRtcwCharMedia_t	s_cgRtcwCharMedia[RTCW_AICHAR_COUNT];
static cgRtcwSkinVariant_t	s_cgRtcwSkinVariants[MAX_LOCATIONS];
static cgRtcwAiEntState_t	s_cgRtcwAiEnts[MAX_GENTITIES];
static byte					s_cgPreviewSkinChecked[MAX_MODELS];
static qhandle_t			s_cgPreviewSkins[MAX_MODELS];
static qboolean				s_spiritMediaChecked;
static qhandle_t			s_spiritSkullShader;
static qhandle_t			s_spiritTrailShader;

static sfxHandle_t CG_RtcwRegisterSoundIfExists( const char *qpath ) {
	if ( !qpath || !qpath[0] ) {
		return 0;
	}
	if ( trap_FS_FOpenFile( qpath, NULL, FS_READ ) <= 0 ) {
		return 0;
	}
	return trap_S_RegisterSound( qpath, qfalse );
}

static qboolean CG_RtcwReadTextFile( const char *qpath, char *outBuf, int outBufSize ) {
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

static qboolean CG_RtcwExtractMd3Part( const char *skinPath, char *outPart, int outPartSize ) {
	static char s_partBuf[2048];
	char *p;

	outPart[0] = '\0';
	if ( !CG_RtcwReadTextFile( skinPath, s_partBuf, sizeof( s_partBuf ) ) ) {
		return qfalse;
	}
	p = s_partBuf;
	while ( p && *p ) {
		char *tok = COM_ParseExt( &p, qtrue );
		char key[MAX_QPATH];
		char val[MAX_QPATH];
		char *comma;

		if ( !tok[0] ) {
			break;
		}
		Q_strncpyz( key, tok, sizeof( key ) );
		val[0] = '\0';
		comma = strchr( key, ',' );
		if ( comma ) {
			*comma = '\0';
			if ( comma[1] ) {
				Q_strncpyz( val, comma + 1, sizeof( val ) );
			} else {
				tok = COM_ParseExt( &p, qfalse );
				Q_strncpyz( val, tok, sizeof( val ) );
			}
		} else {
			tok = COM_ParseExt( &p, qfalse );
			if ( !strcmp( tok, "," ) ) {
				tok = COM_ParseExt( &p, qfalse );
			}
			Q_strncpyz( val, tok, sizeof( val ) );
		}

		if ( !Q_stricmp( key, "md3_part" ) && val[0] ) {
			Q_strncpyz( outPart, val, outPartSize );
			return qtrue;
		}
		SkipRestOfLine( &p );
	}
	return qfalse;
}

/* MD3 and MDC share this header prefix. Read only once at head registration;
 * model frames are a capability, never assume that every RTCW head has 16. */
static int CG_RtcwHeadFrameCount( const char *path ) {
	struct {
		int ident, version;
		char name[MAX_QPATH];
		int flags, numFrames;
	} header;
	fileHandle_t f;
	int length;
	int ident;
	int version;
	char alternate[MAX_QPATH];
	int pathLength;

	length = trap_FS_FOpenFile( path, &f, FS_READ );
	if ( !f ) {
		/* Match R_ReadMD3OrMDCFile: shipped head_gene.skin asks for
		 * head2.md3 while its actual model is head2.mdc. */
		pathLength = strlen( path );
		if ( pathLength >= 5 && pathLength < sizeof( alternate )
			&& ( !Q_stricmp( path + pathLength - 4, ".md3" )
				|| !Q_stricmp( path + pathLength - 4, ".mdc" ) ) ) {
			Q_strncpyz( alternate, path, sizeof( alternate ) );
			alternate[pathLength - 1] = !Q_stricmp( path + pathLength - 4, ".md3" ) ? 'c' : '3';
			length = trap_FS_FOpenFile( alternate, &f, FS_READ );
		}
	}
	if ( !f ) return 0;
	if ( length < (int)sizeof( header ) ) {
		trap_FS_FCloseFile( f );
		return 0;
	}
	trap_FS_Read( &header, sizeof( header ), f );
	trap_FS_FCloseFile( f );
	ident = LittleLong( header.ident );
	version = LittleLong( header.version );
	if ( ( ident == MDC_IDENT && version == MDC_VERSION && length >= (int)sizeof( mdcHeader_t ) )
		|| ( ident == MD3_IDENT && version == MD3_VERSION && length >= (int)sizeof( md3Header_t ) ) ) {
		return LittleLong( header.numFrames );
	}
	return 0;
}

static qhandle_t CG_RtcwRegisterModelFlex( const char *baseDir, const char *relName, int *outFrames ) {
	char stem[MAX_QPATH];
	char path[MAX_QPATH];
	qhandle_t h;

	if ( !relName || !relName[0] ) {
		return 0;
	}
	Com_sprintf( path, sizeof( path ), "%s/%s", baseDir, relName );
	h = trap_R_RegisterModel( path );
	if ( h ) {
		if ( outFrames ) *outFrames = CG_RtcwHeadFrameCount( path );
		return h;
	}
	COM_StripExtension( relName, stem, sizeof( stem ) );
	Com_sprintf( path, sizeof( path ), "%s/%s.mdc", baseDir, stem );
	h = trap_R_RegisterModel( path );
	if ( h ) {
		if ( outFrames ) *outFrames = CG_RtcwHeadFrameCount( path );
		return h;
	}
	Com_sprintf( path, sizeof( path ), "%s/%s.md3", baseDir, stem );
	h = trap_R_RegisterModel( path );
	if ( h && outFrames ) *outFrames = CG_RtcwHeadFrameCount( path );
	return h;
}

static void CG_RtcwParseSkinAccessoriesInto( const char *modelDir, const char *skinPath,
	cgRtcwAccAttachment_t *accs, int *numAccs, qhandle_t *outHeadModel, int *outHeadFrames, float *outModelScale )
{
	static char s_skinBuf[4096];
	char *text_p;
	char basePlayerDir[MAX_QPATH];

	if ( !CG_RtcwReadTextFile( skinPath, s_skinBuf, sizeof( s_skinBuf ) ) ) {
		return;
	}

	Com_sprintf( basePlayerDir, sizeof( basePlayerDir ), "models/players/%s", modelDir );
	text_p = s_skinBuf;
	while ( text_p && *text_p ) {
		char *tok;
		char key[MAX_QPATH];
		char val[MAX_QPATH];
		const char *attachTag = NULL;

		tok = COM_ParseExt( &text_p, qtrue );
		if ( !tok[0] ) {
			break;
		}
		Q_strncpyz( key, tok, sizeof( key ) );
		{
			char *comma = strchr( key, ',' );
			if ( comma ) {
				*comma = '\0';
				if ( comma[1] ) {
					Q_strncpyz( val, comma + 1, sizeof( val ) );
				} else {
					tok = COM_ParseExt( &text_p, qfalse );
					Q_strncpyz( val, tok, sizeof( val ) );
				}
			} else {
				tok = COM_ParseExt( &text_p, qfalse );
				if ( !strcmp( tok, "," ) ) {
					tok = COM_ParseExt( &text_p, qfalse );
				}
				Q_strncpyz( val, tok, sizeof( val ) );
			}
		}

		if ( outModelScale && !Q_stricmp( key, "playerscale" ) && val[0] ) {
			float sc = (float)atof( val );
			if ( sc > 0.1f && sc < 5.0f ) {
				*outModelScale = sc;
			}
		} else if ( outHeadModel && !Q_stricmp( key, "md3_part" ) && val[0] ) {
			qhandle_t hm = CG_RtcwRegisterModelFlex( basePlayerDir, val, outHeadFrames );
			if ( hm ) {
				*outHeadModel = hm;
			}
		} else if ( !Q_stricmp( key, "md3_hat" ) || !Q_stricmp( key, "md3_hat2" ) || !Q_stricmp( key, "md3_hat3" ) ) {
			attachTag = "tag_mouth";
		} else if ( !Q_stricmp( key, "md3_back" ) ) {
			attachTag = "tag_back";
		} else if ( !Q_stricmp( key, "md3_beltl" ) ) {
			attachTag = "tag_bleft";
		} else if ( !Q_stricmp( key, "md3_beltr" ) ) {
			attachTag = "tag_bright";
		} else if ( !Q_stricmp( key, "md3_weapon" ) ) {
			attachTag = "tag_weapon";
		} else if ( !Q_stricmp( key, "md3_weapon2" ) ) {
			attachTag = "tag_weapon2";
		}

		if ( attachTag && val[0] && *numAccs < RTCW_MAX_CHAR_ACCS ) {
			char candSkinPath[MAX_QPATH];
			char partName[MAX_QPATH];
			char stemPath[MAX_QPATH];
			qhandle_t hAccModel = 0;
			qhandle_t hAccSkin = 0;

			/* Check if val names an accessory .skin file first (e.g. "acc/escapecap", "acc/radio", "acc/offcap5") */
			COM_StripExtension( val, stemPath, sizeof( stemPath ) );
			Com_sprintf( candSkinPath, sizeof( candSkinPath ), "models/players/%s/%s.skin", modelDir, stemPath );
			if ( trap_FS_FOpenFile( candSkinPath, NULL, FS_READ ) > 0 ) {
				hAccSkin = trap_R_RegisterSkin( candSkinPath );
				if ( CG_RtcwExtractMd3Part( candSkinPath, partName, sizeof( partName ) ) ) {
					char accDir[MAX_QPATH];
					char *slash;
					Q_strncpyz( accDir, candSkinPath, sizeof( accDir ) );
					slash = strrchr( accDir, '/' );
					if ( slash ) {
						*slash = '\0';
					}
					hAccModel = CG_RtcwRegisterModelFlex( accDir, partName, NULL );
				}
			}

			if ( !hAccModel ) {
				hAccModel = CG_RtcwRegisterModelFlex( basePlayerDir, val, NULL );
				if ( hAccModel && !hAccSkin ) {
					Com_sprintf( candSkinPath, sizeof( candSkinPath ), "models/players/%s/%s_default.skin", modelDir, stemPath );
					if ( trap_FS_FOpenFile( candSkinPath, NULL, FS_READ ) > 0 ) {
						hAccSkin = trap_R_RegisterSkin( candSkinPath );
					}
				}
			}

			if ( hAccModel ) {
				cgRtcwAccAttachment_t *acc = &accs[( *numAccs )++];
				acc->model = hAccModel;
				acc->skin = hAccSkin;
				Q_strncpyz( acc->tagName, attachTag, sizeof( acc->tagName ) );
			}
		}

		SkipRestOfLine( &text_p );
	}
}

static const cgRtcwSkinVariant_t *CG_RtcwEnsureSkinVariant( int skinIndex ) {
	const char *spec;
	cgRtcwSkinVariant_t *var;
	char modelDir[64];
	char bodySkinName[64];
	char headSkinName[64];
	const char *p1, *p2;
	char path[MAX_QPATH];

	if ( skinIndex <= 0 || skinIndex >= MAX_LOCATIONS ) {
		return NULL;
	}
	spec = CG_ConfigString( CS_AI_SKINS + skinIndex );
	if ( !spec || !spec[0] ) {
		return NULL;
	}

	var = &s_cgRtcwSkinVariants[skinIndex];
	if ( var->checked && !strcmp( var->spec, spec ) ) {
		return var->valid ? var : NULL;
	}

	Com_Memset( var, 0, sizeof( *var ) );
	var->checked = qtrue;
	Q_strncpyz( var->spec, spec, sizeof( var->spec ) );

	p1 = strchr( spec, '|' );
	if ( !p1 ) {
		return NULL;
	}
	p2 = strchr( p1 + 1, '|' );
	if ( !p2 ) {
		return NULL;
	}

	{
		int len1 = (int)( p1 - spec );
		int len2 = (int)( p2 - ( p1 + 1 ) );
		if ( len1 <= 0 || len1 >= (int)sizeof( modelDir ) || len2 >= (int)sizeof( bodySkinName ) ) {
			return NULL;
		}
		Com_Memcpy( modelDir, spec, len1 );
		modelDir[len1] = '\0';
		Com_Memcpy( bodySkinName, p1 + 1, len2 );
		bodySkinName[len2] = '\0';
		Q_strncpyz( headSkinName, p2 + 1, sizeof( headSkinName ) );
	}

	if ( !bodySkinName[0] ) {
		Q_strncpyz( bodySkinName, "default", sizeof( bodySkinName ) );
	}
	if ( !headSkinName[0] ) {
		Q_strncpyz( headSkinName, "default", sizeof( headSkinName ) );
	}

	Com_sprintf( path, sizeof( path ), "models/players/%s/body_%s.skin", modelDir, bodySkinName );
	if ( trap_FS_FOpenFile( path, NULL, FS_READ ) <= 0 ) {
		Com_sprintf( path, sizeof( path ), "models/players/%s/body_default.skin", modelDir );
	}
	if ( trap_FS_FOpenFile( path, NULL, FS_READ ) > 0 ) {
		var->bodySkin = trap_R_RegisterSkin( path );
		CG_RtcwParseSkinAccessoriesInto( modelDir, path, var->accs, &var->numAccs, NULL, NULL, &var->modelScale );
	}

	Com_sprintf( path, sizeof( path ), "models/players/%s/head.mdc", modelDir );
	if ( trap_FS_FOpenFile( path, NULL, FS_READ ) > 0 ) {
		var->headModel = trap_R_RegisterModel( path );
		var->headNumFrames = CG_RtcwHeadFrameCount( path );
	} else {
		Com_sprintf( path, sizeof( path ), "models/players/%s/head2.mdc", modelDir );
		if ( trap_FS_FOpenFile( path, NULL, FS_READ ) > 0 ) {
			var->headModel = trap_R_RegisterModel( path );
			var->headNumFrames = CG_RtcwHeadFrameCount( path );
		}
	}

	Com_sprintf( path, sizeof( path ), "models/players/%s/head_%s.skin", modelDir, headSkinName );
	if ( trap_FS_FOpenFile( path, NULL, FS_READ ) <= 0 ) {
		Com_sprintf( path, sizeof( path ), "models/players/%s/head_default.skin", modelDir );
	}
	if ( trap_FS_FOpenFile( path, NULL, FS_READ ) > 0 ) {
		var->headSkin = trap_R_RegisterSkin( path );
		CG_RtcwParseSkinAccessoriesInto( modelDir, path, var->accs, &var->numAccs, &var->headModel, &var->headNumFrames, &var->modelScale );
	}

	var->valid = ( var->bodySkin != 0 || var->headModel != 0 ) ? qtrue : qfalse;
	return var->valid ? var : NULL;
}

typedef struct {
	const char	*tagName;
	const char	*partStem;
	qboolean	hasDamaged;
} cgRtcwArmorSpec_t;

static const cgRtcwArmorSpec_t s_heinrichArmorSpecs[RTCW_MAX_ARMOR_SLOTS] = {
	{ "tag_chest",     "chest",       qtrue  }, /*  0 */
	{ "tag_calfleft",  "lftcalf",     qtrue  }, /*  1 */
	{ "tag_armleft",   "lftforarm",   qtrue  }, /*  2 */
	{ "tag_back",      "lftshoulder", qtrue  }, /*  3 */
	{ "tag_legleft",   "lftthigh",    qtrue  }, /*  4 */
	{ "tag_calfright", "rtcalf",      qtrue  }, /*  5 */
	{ "tag_armright",  "rtforarm",    qtrue  }, /*  6 */
	{ "tag_back",      "rtshoulder",  qtrue  }, /*  7 */
	{ "tag_legright",  "rtthigh",     qtrue  }, /*  8 */
	{ "tag_footleft",  "lftfoot",     qtrue  }, /*  9 (SuperSoldier + Heinrich) */
	{ "tag_footright", "rtfoot",      qtrue  }, /* 10 */
	{ "tag_sholeft",   "lftuparm",    qtrue  }, /* 11 */
	{ "tag_shoright",  "rtuparm",     qtrue  }, /* 12 */
	{ "tag_torso",     "waist",       qtrue  }, /* 13 */
	{ "tag_calfleft",  "lftknee",     qtrue  }, /* 14 (SuperSoldier uses tag_calfleft permanent; Heinrich uses tag_legleft breakable) */
	{ "tag_calfright", "rtknee",      qtrue  }, /* 15 */
	{ "tag_sholeft",   "lftelbow",    qfalse }, /* 16 (Heinrich permanent) */
	{ "tag_shoright",  "rtelbow",     qfalse }, /* 17 */
	{ "tag_legleft",   "lfthip",      qfalse }, /* 18 */
	{ "tag_legright",  "rthip",       qfalse }, /* 19 */
	{ "tag_calfleft",  "lftshin",     qfalse }, /* 20 */
	{ "tag_calfright", "rtshin",      qfalse }  /* 21 */
};

static void CG_RtcwRegisterCharArmor( int charId, const char *modelDir, cgRtcwCharMedia_t *media ) {
	char baseArmorDir[MAX_QPATH];
	char path[MAX_QPATH];
	int totalSlots = 0, dynamicSlots = 0;
	int i;

	if ( charId == RTCW_AICHAR_PROTOSOLDIER ) {
		totalSlots = 9;
		dynamicSlots = 9;
	} else if ( charId == RTCW_AICHAR_SUPERSOLDIER ) {
		totalSlots = 16;
		dynamicSlots = 14;
	} else if ( charId == RTCW_AICHAR_HEINRICH ) {
		totalSlots = 22;
		dynamicSlots = 16;
	} else {
		return;
	}

	media->numArmorSlots = totalSlots;
	media->numDynamicArmorSlots = dynamicSlots;
	Com_sprintf( baseArmorDir, sizeof( baseArmorDir ), "models/players/%s/armor", modelDir );

	for ( i = 0; i < 4; i++ ) {
		Com_sprintf( path, sizeof( path ), "sound/player/heinrich/armor/armour_crash%d.wav", i + 1 );
		media->sfxArmorBreak[i] = CG_RtcwRegisterSoundIfExists( path );
	}

	for ( i = 0; i < totalSlots; i++ ) {
		cgRtcwArmorSlot_t *dst = &media->armorSlots[i];
		const char *stem = s_heinrichArmorSpecs[i].partStem;
		const char *tag = s_heinrichArmorSpecs[i].tagName;

		if ( charId == RTCW_AICHAR_HEINRICH && ( i == 14 || i == 15 ) ) {
			tag = ( i == 14 ) ? "tag_legleft" : "tag_legright";
		}
		dst->tagName = tag;

		Com_sprintf( path, sizeof( path ), "nodam_%s", stem );
		dst->hIntact = CG_RtcwRegisterModelFlex( baseArmorDir, path, NULL );

		if ( i < dynamicSlots && s_heinrichArmorSpecs[i].hasDamaged ) {
			Com_sprintf( path, sizeof( path ), "dam_%s1", stem );
			dst->hDam1 = CG_RtcwRegisterModelFlex( baseArmorDir, path, NULL );
			Com_sprintf( path, sizeof( path ), "dam_%s2", stem );
			dst->hDam2 = CG_RtcwRegisterModelFlex( baseArmorDir, path, NULL );
		}
	}
}

/*
==================
CG_RtcwCalcMoveSpeeds

Port of RTCW CG_CalcMoveSpeeds (cg_players.c): computes exact foot-contact ground speeds
from body.mds tag_footleft / tag_footright for wolfanim.cfg entries with moveSpeed < 0,
and syncs resolved moveSpeeds to the local server game.
==================
*/
static void CG_RtcwCalcMoveSpeeds( int charId, cgRtcwCharMedia_t *media ) {
	static const char *const footTags[2] = { "tag_footleft", "tag_footright" };
	refEntity_t refent;
	orientation_t o[2];
	vec3_t oldPos[2];
	char cmdBuf[900];
	int cmdLen = 0;
	int i, j, k;

	if ( !media || !media->bodyModel || !media->animTable.valid ) {
		return;
	}

	Com_Memset( &refent, 0, sizeof( refent ) );
	refent.hModel = media->bodyModel;
	AxisClear( refent.axis );
	AxisClear( refent.torsoAxis );

	if ( trap_R_LerpTagEntity( &o[0], &refent, footTags[0], 0 ) < 0
		|| trap_R_LerpTagEntity( &o[1], &refent, footTags[1], 0 ) < 0 ) {
		return;
	}

	cmdBuf[0] = '\0';
	for ( i = 0; i < media->animTable.numAnims; i++ ) {
		rtcwAnimSpan_t *anim = &media->animTable.anims[i];
		float totalSpeed = 0.0f;
		qboolean isStrafe;
		qboolean isLadder;

		if ( anim->moveSpeed >= 0 || anim->numFrames <= 0 || anim->frameLerp <= 0 ) {
			continue;
		}

		isStrafe = ( strstr( anim->name, "strafe" ) != NULL ) ? qtrue : qfalse;
		isLadder = ( !Q_strncmp( anim->name, "climb", 5 ) ) ? qtrue : qfalse;

		refent.frame = anim->firstFrame + anim->numFrames - 1;
		refent.oldframe = refent.frame;
		refent.torsoFrame = refent.frame;
		refent.oldTorsoFrame = refent.frame;
		for ( k = 0; k < 2; k++ ) {
			trap_R_LerpTagEntity( &o[k], &refent, footTags[k], 0 );
			VectorCopy( o[k].origin, oldPos[k] );
		}

		for ( j = 0; j < anim->numFrames; j++ ) {
			int low;
			refent.frame = anim->firstFrame + j;
			refent.oldframe = refent.frame;
			refent.torsoFrame = refent.frame;
			refent.oldTorsoFrame = refent.frame;
			for ( k = 0; k < 2; k++ ) {
				trap_R_LerpTagEntity( &o[k], &refent, footTags[k], 0 );
			}
			if ( isLadder ) {
				low = ( o[0].origin[0] > o[1].origin[0] ) ? 0 : 1;
				totalSpeed += (float)fabs( oldPos[low][2] - o[low].origin[2] );
			} else {
				low = ( o[0].origin[2] < o[1].origin[2] ) ? 0 : 1;
				if ( !isStrafe ) {
					totalSpeed += (float)fabs( oldPos[low][0] - o[low].origin[0] );
				} else {
					totalSpeed += (float)fabs( oldPos[low][1] - o[low].origin[1] );
				}
			}
			for ( k = 0; k < 2; k++ ) {
				VectorCopy( o[k].origin, oldPos[k] );
			}
		}

		anim->moveSpeed = (int)( ( totalSpeed / (float)anim->numFrames ) * 1000.0f / (float)anim->frameLerp );
		if ( anim->moveSpeed < 1 ) {
			anim->moveSpeed = 1;
		}

		if ( cgs.localServer ) {
			char pair[32];
			int pairLen;
			Com_sprintf( pair, sizeof( pair ), " %d:%d", i, anim->moveSpeed );
			pairLen = (int)strlen( pair );
			if ( cmdLen == 0 ) {
				Com_sprintf( cmdBuf, sizeof( cmdBuf ), "rtcw_movespeeds %d", charId );
				cmdLen = (int)strlen( cmdBuf );
			}
			if ( cmdLen + pairLen >= (int)sizeof( cmdBuf ) - 4 ) {
				trap_SendClientCommand( cmdBuf );
				Com_sprintf( cmdBuf, sizeof( cmdBuf ), "rtcw_movespeeds %d", charId );
				cmdLen = (int)strlen( cmdBuf );
			}
			Q_strcat( cmdBuf, sizeof( cmdBuf ), pair );
			cmdLen += pairLen;
		}
	}

	if ( cgs.localServer && cmdLen > 0 ) {
		trap_SendClientCommand( cmdBuf );
	}
}

static const cgRtcwCharMedia_t *CG_RtcwEnsureCharMedia( int charId ) {
	const rtcwAiCharDef_t *def;
	cgRtcwCharMedia_t *media;
	static char s_animBuf[24576];
	char path[MAX_QPATH];
	int i;

	def = BG_RtcwGetAiCharDef( charId );
	if ( !def ) {
		return NULL;
	}

	media = &s_cgRtcwCharMedia[charId];
	if ( media->attempted ) {
		return media->valid ? media : NULL;
	}
	media->attempted = qtrue;
	media->modelScale = 1.0f;
	media->idxLegsWalk = -1;
	media->idxLegsRun = -1;
	media->idxLegsBack = -1;

	if ( def->isSkeletal ) {
		Com_sprintf( path, sizeof( path ), "models/players/%s/body.mds", def->modelDir );
		media->bodyModel = trap_R_RegisterModel( path );

		Com_sprintf( path, sizeof( path ), "models/players/%s/body_%s.skin", def->modelDir, def->defaultSkin );
		if ( trap_FS_FOpenFile( path, NULL, FS_READ ) >= 0 ) {
			media->bodySkin = trap_R_RegisterSkin( path );
			CG_RtcwParseSkinAccessoriesInto( def->modelDir, path, media->accs, &media->numAccs, NULL, NULL, &media->modelScale );
		}

		Com_sprintf( path, sizeof( path ), "models/players/%s/head.mdc", def->modelDir );
		if ( trap_FS_FOpenFile( path, NULL, FS_READ ) > 0 ) {
			media->headModel = trap_R_RegisterModel( path );
			media->headNumFrames = CG_RtcwHeadFrameCount( path );
		} else {
			Com_sprintf( path, sizeof( path ), "models/players/%s/head2.mdc", def->modelDir );
			if ( trap_FS_FOpenFile( path, NULL, FS_READ ) > 0 ) {
				media->headModel = trap_R_RegisterModel( path );
				media->headNumFrames = CG_RtcwHeadFrameCount( path );
			}
		}

		Com_sprintf( path, sizeof( path ), "models/players/%s/head_%s.skin", def->modelDir, def->defaultSkin );
		if ( trap_FS_FOpenFile( path, NULL, FS_READ ) >= 0 ) {
			media->headSkin = trap_R_RegisterSkin( path );
			CG_RtcwParseSkinAccessoriesInto( def->modelDir, path, media->accs, &media->numAccs, &media->headModel, &media->headNumFrames, &media->modelScale );
		}

		if ( def->hasSpinner ) {
			Com_sprintf( path, sizeof( path ), "models/players/%s/spinner.mdc", def->modelDir );
			media->spinnerModel = trap_R_RegisterModel( path );
		}

		Com_sprintf( path, sizeof( path ), "models/players/%s/wolfanim.cfg", def->modelDir );
		if ( CG_RtcwReadTextFile( path, s_animBuf, sizeof( s_animBuf ) ) ) {
			if ( BG_RtcwParseWolfAnimText( s_animBuf, &media->animTable ) ) {
				media->idxLegsWalk = BG_RtcwFindWolfAnimIndex( &media->animTable, "legs_walk" );
				media->idxLegsRun = BG_RtcwFindWolfAnimIndex( &media->animTable, "legs_run" );
				media->idxLegsBack = BG_RtcwFindWolfAnimIndex( &media->animTable, "legs_back" );
				CG_RtcwCalcMoveSpeeds( charId, media );
			}
		}

	if ( charId == RTCW_AICHAR_LOPER ) {
			for ( i = 0; i < 4; i++ ) {
				Com_sprintf( path, sizeof( path ), "sound/player/footsteps/loper/clank%d.wav", i + 1 );
				media->sfxLoperClank[i] = CG_RtcwRegisterSoundIfExists( path );
				Com_sprintf( path, sizeof( path ), "sound/player/footsteps/loper/step%d.wav", i + 1 );
				media->sfxLoperStep[i] = CG_RtcwRegisterSoundIfExists( path );
			}
			for ( i = 0; i < 3; i++ ) {
				Com_sprintf( path, sizeof( path ), "sound/world/electzap%d.wav", i + 1 );
				media->sfxZap[i] = CG_RtcwRegisterSoundIfExists( path );
			}
			media->sfxElectrocute = CG_RtcwRegisterSoundIfExists( "sound/world/electrocute.wav" );
		} else if ( charId == RTCW_AICHAR_ELITEGUARD ) {
			for ( i = 0; i < 4; i++ ) {
				Com_sprintf( path, sizeof( path ), "sound/player/footsteps/eliteguard/step%d.wav", i + 1 );
				media->sfxLoperStep[i] = CG_RtcwRegisterSoundIfExists( path );
			}
		} else if ( charId == RTCW_AICHAR_HELGA ) {
			for ( i = 0; i < 4; i++ ) {
				Com_sprintf( path, sizeof( path ), "sound/beast/step%d.wav", i + 1 );
				media->sfxLoperStep[i] = CG_RtcwRegisterSoundIfExists( path );
			}
		} else if ( charId == RTCW_AICHAR_SUPERSOLDIER || charId == RTCW_AICHAR_PROTOSOLDIER
			|| charId == RTCW_AICHAR_STIMSOLDIER_DUAL || charId == RTCW_AICHAR_STIMSOLDIER_ROCKET
			|| charId == RTCW_AICHAR_STIMSOLDIER_TESLA || charId == RTCW_AICHAR_HEINRICH ) {
			for ( i = 0; i < 4; i++ ) {
				Com_sprintf( path, sizeof( path ), "sound/player/footsteps/supersoldier/clank%d.wav", i + 1 );
				media->sfxLoperClank[i] = CG_RtcwRegisterSoundIfExists( path );
				if ( charId == RTCW_AICHAR_HEINRICH ) {
					Com_sprintf( path, sizeof( path ), "sound/player/footsteps/heinrich/step%d.wav", i + 1 );
				} else {
					Com_sprintf( path, sizeof( path ), "sound/player/footsteps/supersoldier/step%d.wav", i + 1 );
				}
				media->sfxLoperStep[i] = CG_RtcwRegisterSoundIfExists( path );
			}
			CG_RtcwRegisterCharArmor( charId, def->modelDir, media );
		}

		media->valid = ( media->bodyModel != 0 ) ? qtrue : qfalse;
	} else {
		/* Quake 3 3-part .md3 character (lower.md3 + upper.md3 + head.md3 + animation.cfg) */
		Com_sprintf( path, sizeof( path ), "models/players/%s/lower.md3", def->modelDir );
		if ( trap_FS_FOpenFile( path, NULL, FS_READ ) > 0 ) {
			media->bodyModel = trap_R_RegisterModel( path );
		}
		Com_sprintf( path, sizeof( path ), "models/players/%s/lower_%s.skin", def->modelDir, def->defaultSkin );
		if ( trap_FS_FOpenFile( path, NULL, FS_READ ) > 0 ) {
			media->bodySkin = trap_R_RegisterSkin( path );
		}

		Com_sprintf( path, sizeof( path ), "models/players/%s/upper.md3", def->modelDir );
		if ( trap_FS_FOpenFile( path, NULL, FS_READ ) > 0 ) {
			media->torsoModel = trap_R_RegisterModel( path );
		}
		Com_sprintf( path, sizeof( path ), "models/players/%s/upper_%s.skin", def->modelDir, def->defaultSkin );
		if ( trap_FS_FOpenFile( path, NULL, FS_READ ) > 0 ) {
			media->torsoSkin = trap_R_RegisterSkin( path );
		}

		Com_sprintf( path, sizeof( path ), "models/players/%s/head.md3", def->modelDir );
		if ( trap_FS_FOpenFile( path, NULL, FS_READ ) > 0 ) {
			media->headModel = trap_R_RegisterModel( path );
			media->headNumFrames = CG_RtcwHeadFrameCount( path );
		}
		Com_sprintf( path, sizeof( path ), "models/players/%s/head_%s.skin", def->modelDir, def->defaultSkin );
		if ( trap_FS_FOpenFile( path, NULL, FS_READ ) > 0 ) {
			media->headSkin = trap_R_RegisterSkin( path );
		}

		Com_sprintf( path, sizeof( path ), "models/players/%s/animation.cfg", def->modelDir );
		if ( CG_RtcwReadTextFile( path, s_animBuf, sizeof( s_animBuf ) ) ) {
			if ( BG_RtcwParseQ3AnimText( s_animBuf, &media->animTable ) ) {
				media->idxLegsWalk = BG_RtcwFindWolfAnimIndex( &media->animTable, "legs_walk" );
				media->idxLegsRun = BG_RtcwFindWolfAnimIndex( &media->animTable, "legs_run" );
				media->idxLegsBack = BG_RtcwFindWolfAnimIndex( &media->animTable, "legs_back" );
			}
		}

		for ( i = 0; i < 4; i++ ) {
			Com_sprintf( path, sizeof( path ), "sound/player/footsteps/boot%d.wav", i + 1 );
			media->sfxLoperStep[i] = CG_RtcwRegisterSoundIfExists( path );
		}

		media->valid = ( media->bodyModel != 0 && media->torsoModel != 0 ) ? qtrue : qfalse;
	}

	return media->valid ? media : NULL;
}

qhandle_t CG_RtcwGetPreviewModelSkin( int modelIndex ) {
	const char *modelPath;
	char stem[MAX_QPATH];
	char skinPath[MAX_QPATH];

	if ( modelIndex <= 0 || modelIndex >= MAX_MODELS ) {
		return 0;
	}
	if ( s_cgPreviewSkinChecked[modelIndex] ) {
		return s_cgPreviewSkins[modelIndex];
	}
	s_cgPreviewSkinChecked[modelIndex] = 1;
	s_cgPreviewSkins[modelIndex] = 0;

	modelPath = CG_ConfigString( CS_MODELS + modelIndex );
	if ( !modelPath || !modelPath[0] ) {
		return 0;
	}

	COM_StripExtension( modelPath, stem, sizeof( stem ) );
	Com_sprintf( skinPath, sizeof( skinPath ), "%s_default.skin", stem );
	if ( trap_FS_FOpenFile( skinPath, NULL, FS_READ ) >= 0 ) {
		s_cgPreviewSkins[modelIndex] = trap_R_RegisterSkin( skinPath );
	}
	return s_cgPreviewSkins[modelIndex];
}

void CG_RtcwResetPreviewSkins( void ) {
	Com_Memset( s_cgPreviewSkinChecked, 0, sizeof( s_cgPreviewSkinChecked ) );
	Com_Memset( s_cgPreviewSkins, 0, sizeof( s_cgPreviewSkins ) );
	Com_Memset( s_cgRtcwCharMedia, 0, sizeof( s_cgRtcwCharMedia ) );
	Com_Memset( s_cgRtcwSkinVariants, 0, sizeof( s_cgRtcwSkinVariants ) );
	Com_Memset( s_cgRtcwAiEnts, 0, sizeof( s_cgRtcwAiEnts ) );
	s_spiritMediaChecked = qfalse;
	s_spiritSkullShader = 0;
	s_spiritTrailShader = 0;
}

/*
==================
CG_RtcwAdvanceAnimTrack

Smoothly advances a wolfanim.cfg frame span with loop wrapping, one-shot end clamping,
and toggle-bit restart blending.
==================
*/
static void CG_RtcwAdvanceAnimTrack( cgRtcwAnimTrack_t *track, const rtcwWolfAnimTable_t *table,
	int animCode, int fallbackFrame )
{
	int animIdx = animCode & RTCW_AI_ANIM_MASK;
	const rtcwAnimSpan_t *span = NULL;
	int stepLerp;

	if ( table && table->valid && animIdx >= 0 && animIdx < table->numAnims ) {
		span = &table->anims[animIdx];
	}

	if ( !span || span->numFrames <= 0 ) {
		int f = ( span && span->firstFrame >= 0 ) ? span->firstFrame : fallbackFrame;
		track->initialized = qtrue;
		track->animCode = animCode;
		track->frame = f;
		track->oldFrame = f;
		track->frameTime = cg.time;
		track->oldFrameTime = cg.time;
		track->backlerp = 0.0f;
		return;
	}

	stepLerp = ( span->frameLerp >= 15 ) ? span->frameLerp : 66;

	if ( !track->initialized ) {
		track->initialized = qtrue;
		track->animCode = animCode;
		track->frame = span->firstFrame;
		track->oldFrame = span->firstFrame;
		track->oldFrameTime = cg.time;
		track->frameTime = cg.time + stepLerp;
		track->backlerp = 0.0f;
		return;
	}

	/* Detect animation change or toggle-bit restart */
	if ( track->animCode != animCode ) {
		track->animCode = animCode;
		track->oldFrame = track->frame;
		track->oldFrameTime = cg.time;
		track->frame = span->firstFrame;
		track->frameTime = cg.time + stepLerp;
	} else if ( cg.time >= track->frameTime ) {
		int nSteps = ( cg.time - track->frameTime ) / stepLerp + 1;
		int relFrame = ( track->frame - span->firstFrame ) + nSteps;

		track->oldFrame = track->frame;
		track->oldFrameTime = track->frameTime;
		track->frameTime += nSteps * stepLerp;
		if ( track->frameTime < cg.time ) {
			track->frameTime = cg.time + stepLerp;
		}

		if ( relFrame >= span->numFrames ) {
			if ( span->loopFrames > 0 ) {
				int loopLen = ( span->loopFrames <= span->numFrames ) ? span->loopFrames : span->numFrames;
				int loopStart = span->numFrames - loopLen;
				relFrame = loopStart + ( ( relFrame - loopStart ) % loopLen );
			} else {
				relFrame = span->numFrames - 1;
			}
		}
		track->frame = span->firstFrame + relFrame;
	}

	if ( track->frame == track->oldFrame || track->frameTime <= track->oldFrameTime ) {
		track->backlerp = 0.0f;
	} else {
		track->backlerp = 1.0f - (float)( cg.time - track->oldFrameTime ) / (float)( track->frameTime - track->oldFrameTime );
		if ( track->backlerp < 0.0f ) {
			track->backlerp = 0.0f;
		} else if ( track->backlerp > 1.0f ) {
			track->backlerp = 1.0f;
		}
	}
}

/* A corpse entering the PVS has no authoritative animation start time. Like
 * iortcw's EF_DEATH_FRAME, initialize it at rest instead of replaying its death.
 * Alive-to-dead transitions observed continuously still use the normal track. */
static void CG_RtcwFinalAnimTrack( cgRtcwAnimTrack_t *track, const rtcwWolfAnimTable_t *table,
	int animCode, int fallbackFrame ) {
	int animIdx = animCode & RTCW_AI_ANIM_MASK;
	int frame = fallbackFrame;

	if ( table && table->valid && animIdx >= 0 && animIdx < table->numAnims
		&& table->anims[animIdx].numFrames > 0 ) {
		frame = table->anims[animIdx].firstFrame + table->anims[animIdx].numFrames - 1;
	}
	track->initialized = qtrue;
	track->animCode = animCode;
	track->frame = track->oldFrame = frame;
	track->frameTime = track->oldFrameTime = cg.time;
	track->backlerp = 0.0f;
}

static void CG_RtcwCheckFootsteps( centity_t *cent, cgRtcwAiEntState_t *st, const cgRtcwCharMedia_t *media ) {
	int animIdx;
	const rtcwAnimSpan_t *span;
	int rel;
	int strike1, strike2;

	if ( !cg_footsteps.integer || cg_paused.integer || !media->animTable.valid ) {
		return;
	}
	if ( cent->currentState.eFlags & EF_DEAD ) {
		return;
	}
	if ( cent->currentState.groundEntityNum == ENTITYNUM_NONE ) {
		return;
	}

	animIdx = st->legs.animCode & RTCW_AI_ANIM_MASK;
	if ( animIdx < 0 || animIdx >= media->animTable.numAnims ) {
		st->lastStepFrame = -1;
		return;
	}
	span = &media->animTable.anims[animIdx];
	if ( span->numFrames < 4 || span->loopFrames <= 0 || span->moveSpeed == 0 ) {
		st->lastStepFrame = -1;
		return;
	}
	if ( st->legs.frame == st->lastStepFrame ) {
		return;
	}
	st->lastStepFrame = st->legs.frame;
	rel = st->legs.frame - span->firstFrame;
	strike1 = span->numFrames / 4;
	strike2 = ( span->numFrames * 3 ) / 4;

	if ( rel == strike1 || rel == strike2 ) {
		sfxHandle_t clank = media->sfxLoperClank[rand() & 3];
		sfxHandle_t step = media->sfxLoperStep[rand() & 3];
		if ( clank ) {
			trap_S_StartSound( NULL, cent->currentState.number, CHAN_BODY, clank );
		}
		if ( step ) {
			trap_S_StartSound( NULL, cent->currentState.number, CHAN_AUTO, step );
		} else if ( !clank ) {
			trap_S_StartSound( NULL, cent->currentState.number, CHAN_BODY,
				cgs.media.footsteps[FOOTSTEP_NORMAL][rand() & 3] );
		}
		if ( cent->currentState.modelindex == RTCW_AICHAR_HELGA || cent->currentState.modelindex == RTCW_AICHAR_HEINRICH ) {
			CG_StartShakeCamera( 0.16f, 220, cent->lerpOrigin, 850 );
		}
	}
}

static qboolean CG_RtcwGetRefTagWorldPos( const refEntity_t *parent, const char *tagName, vec3_t outPos ) {
	orientation_t lerped;
	int i;

	if ( trap_R_LerpTagEntity( &lerped, parent, tagName, 0 ) < 0 ) {
		VectorCopy( parent->origin, outPos );
		return qfalse;
	}

	VectorCopy( parent->origin, outPos );
	for ( i = 0; i < 3; i++ ) {
		VectorMA( outPos, lerped.origin[i], parent->axis[i], outPos );
	}
	return qtrue;
}

/*
==================
CG_RtcwAddLoperEffects

Port of RTCW Loper chest-coil dynamic lightning arcs, player electrocution arcs,
and ground electrical discharge marks/lights/camera shake.
==================
*/
static void CG_RtcwAddLoperEffects( centity_t *cent, cgRtcwAiEntState_t *st,
	const cgRtcwCharMedia_t *media, const refEntity_t *body )
{
	const entityState_t *es = &cent->currentState;
	qhandle_t boltShader;
	vec3_t tagPos, c;
	float colTake, maxDist;
	int numBolts;
	int pointTests = 0;
	int i, j;
	qboolean directZap;
	qboolean groundZap;

	if ( es->eFlags & EF_DEAD ) {
		return;
	}

	if ( !cgs.media.lightningBoltShader
		&& ( trap_FS_FOpenFile( "sprites/lightning.jpg", NULL, FS_READ ) > 0
			|| trap_FS_FOpenFile( "sprites/lightning.tga", NULL, FS_READ ) > 0 ) ) {
		cgs.media.lightningBoltShader = trap_R_RegisterShader( "lightningBoltRtcw" );
	}
	if ( !cgs.media.lightningHitWallShader
		&& trap_FS_FOpenFile( "sprites/lightningGlow.tga", NULL, FS_READ ) > 0 ) {
		cgs.media.lightningHitWallShader = trap_R_RegisterShader( "lightningHitWall" );
	}
	boltShader = cgs.media.lightningBoltShader ? cgs.media.lightningBoltShader : cgs.media.lightningShader;
	if ( !boltShader ) {
		return;
	}

	directZap = ( es->generic1 & RTCW_AIFLAG_ELECTRIC_ZAP ) ? qtrue : qfalse;
	groundZap = ( es->generic1 & RTCW_AIFLAG_GROUND_ZAP ) ? qtrue : qfalse;

	if ( groundZap ) {
		maxDist = 235.0f;
		numBolts = RTCW_LOPER_MAX_BOLTS;
	} else {
		maxDist = 112.0f;
		numBolts = RTCW_LOPER_MAX_BOLTS / 3;
	}

	if ( !CG_RtcwGetRefTagWorldPos( body, "tag_spinner", tagPos ) ) {
		VectorCopy( cent->lerpOrigin, tagPos );
		tagPos[2] += 28.0f;
	}

	colTake = 0.8f - (float)fabs( sin( (double)cg.time * 0.012 ) ) * 0.3f;
	c[0] = 1.0f - colTake;
	c[1] = 1.0f - 0.7f * colTake;
	c[2] = 1.0f;
	trap_R_AddLightToScene( tagPos,
		110.0f * ( 2.2f + ( 1.0f + (float)sin( (double)cg.time * 0.015 ) ) * 0.25f ),
		c[0], c[1], c[2] );

	for ( i = 0; i < numBolts; i++ ) {
		if ( directZap && ( !st->boltTimes[i] || st->boltTimes[i] > cg.time
			|| st->boltTimes[i] < cg.time - 55
			|| Distance( cent->lerpOrigin, st->boltPoints[i] ) > maxDist * 1.8f ) ) {
			vec3_t targOrg;

			if ( es->otherEntityNum >= 0 && es->otherEntityNum < MAX_GENTITIES
				&& cg.snap && es->otherEntityNum != cg.snap->ps.clientNum
				&& cg_entities[es->otherEntityNum].currentValid ) {
				VectorCopy( cg_entities[es->otherEntityNum].lerpOrigin, targOrg );
			} else if ( cg.snap ) {
				VectorCopy( cg.snap->ps.origin, targOrg );
			} else {
				VectorCopy( cent->lerpOrigin, targOrg );
			}

			VectorSet( st->boltPoints[i],
				targOrg[0] + 12.0f * crandom(),
				targOrg[1] + 12.0f * crandom(),
				targOrg[2] + 24.0f * crandom() );
			st->boltTimes[i] = cg.time - ( rand() % 80 );

			if ( st->nextBoltSoundTime < cg.time && media->sfxElectrocute ) {
				trap_S_StartSound( st->boltPoints[i], ENTITYNUM_WORLD, CHAN_AUTO, media->sfxElectrocute );
				st->nextBoltSoundTime = cg.time + 140;
			}
		} else if ( !st->boltTimes[i] || st->boltTimes[i] > cg.time
			|| st->boltTimes[i] < cg.time - 200
			|| Distance( cent->lerpOrigin, st->boltPoints[i] ) > maxDist ) {
			if ( es->groundEntityNum == ENTITYNUM_NONE && !groundZap ) {
				continue;
			}

			for ( j = 0; j < 10; j++ ) {
				vec3_t testPos;
				trace_t tr;

				VectorSet( testPos,
					cent->lerpOrigin[0] + maxDist * crandom(),
					cent->lerpOrigin[1] + maxDist * crandom(),
					cent->lerpOrigin[2] + maxDist * ( crandom() - 0.55f ) );
				CG_Trace( &tr, tagPos, NULL, NULL, testPos, es->number, MASK_SOLID );
				if ( tr.fraction < 1.0f && !( tr.surfaceFlags & SURF_SKY ) ) {
					st->boltTimes[i] = cg.time - ( rand() % 95 );
					VectorCopy( tr.endpos, st->boltPoints[i] );
					if ( st->nextBoltSoundTime < cg.time ) {
						sfxHandle_t zSfx = media->sfxZap[rand() % 3];
						if ( zSfx ) {
							trap_S_StartSound( tr.endpos, ENTITYNUM_WORLD, CHAN_AUTO, zSfx );
						}
						st->nextBoltSoundTime = cg.time + ( groundZap ? 95 : 320 );
					}
					break;
				}
				if ( pointTests++ > 18 ) {
					j = 10;
					break;
				}
			}
			if ( j == 10 ) {
				continue;
			}
		}

		if ( Distance( cent->lerpOrigin, st->boltPoints[i] ) <= maxDist * ( directZap ? 2.0f : 1.05f ) ) {
			CG_DynamicLightningBolt( boltShader, tagPos, st->boltPoints[i],
				groundZap ? 2 : 1,
				( groundZap ? 28.0f : 22.0f ) + 10.0f * random(),
				directZap ? qfalse : qtrue,
				1.0f, 0, i * i * 2 + es->number * 7 );
		}
	}

	/* Ground electrical coil discharge decal, flash, and tremor */
	if ( groundZap ) {
		st->groundValidTime = cg.time;
		if ( !cg_paused.integer ) {
			CG_StartShakeCamera( 0.08f, 180, cent->lerpOrigin, 520.0f );
		}
	}

	if ( st->groundValidTime > 0 ) {
		int remain = 400 - ( cg.time - st->groundValidTime );
		if ( remain <= 0 ) {
			st->groundValidTime = 0;
		} else {
			float alpha = (float)remain / 400.0f;
			qhandle_t groundChargeShader = cgs.media.loperGroundChargeShader
				? cgs.media.loperGroundChargeShader
				: cgs.media.lightningHitWallShader;
			trap_R_AddLightToScene( cent->lerpOrigin, 420.0f * alpha, 0.35f * alpha, 0.65f * alpha, 1.0f * alpha );

			if ( groundZap && groundChargeShader
				&& st->lastGroundChargeTime < cg.time - 45 ) {
				static vec3_t upDir = { 0.0f, 0.0f, 1.0f };
				vec3_t markOrg;
				float rCol = 1.0f, gCol = 1.0f, bCol = 1.0f;

				VectorCopy( cent->lerpOrigin, markOrg );
				markOrg[2] -= 22.0f;
				st->groundToggle ^= 1;
				if ( st->groundToggle ) {
					rCol = 0.35f;
					gCol = 0.65f;
					bCol = 1.0f;
				}
				CG_ImpactMark( groundChargeShader, markOrg, upDir,
					random() * 360.0f, rCol, gCol, bCol, alpha, qtrue,
					( 0.55f + 0.45f * random() ) * 145.0f, qtrue );
				st->lastGroundChargeTime = cg.time;
			}
		}
	}
}

static void CG_RtcwFlingArmorFragment( centity_t *cent, const cgRtcwCharMedia_t *media,
	const vec3_t origin, qhandle_t hPieceModel )
{
	localEntity_t *le;
	refEntity_t *re;
	vec3_t dir, velocity;
	sfxHandle_t sfx;

	if ( !hPieceModel ) {
		return;
	}

	VectorSubtract( origin, cent->lerpOrigin, dir );
	dir[2] = 0.0f;
	if ( VectorNormalize( dir ) < 0.05f ) {
		VectorSet( dir, crandom(), crandom(), 0.0f );
		VectorNormalize( dir );
	}

	sfx = media->sfxArmorBreak[rand() & 3];
	if ( !sfx ) {
		sfx = media->sfxLoperClank[rand() & 3];
	}
	if ( sfx ) {
		vec3_t sndOrigin;
		VectorCopy( origin, sndOrigin );
		trap_S_StartSound( sndOrigin, cent->currentState.number, CHAN_AUTO, sfx );
	}

	velocity[0] = dir[0] * ( 150.0f + 90.0f * random() );
	velocity[1] = dir[1] * ( 150.0f + 90.0f * random() );
	velocity[2] = 220.0f + 110.0f * random();

	le = CG_AllocLocalEntity();
	re = &le->refEntity;
	le->leType = LE_FRAGMENT;
	le->startTime = cg.time;
	le->endTime = le->startTime + 14000 + (int)( crandom() * 3000.0f );

	VectorCopy( origin, re->origin );
	AxisCopy( axisDefault, re->axis );
	re->hModel = hPieceModel;

	le->pos.trType = TR_GRAVITY;
	VectorCopy( origin, le->pos.trBase );
	VectorCopy( velocity, le->pos.trDelta );
	le->pos.trTime = cg.time;

	le->angles.trType = TR_LINEAR;
	VectorClear( le->angles.trBase );
	VectorSet( le->angles.trDelta, crandom() * 220.0f, ( 120.0f + ( rand() & 380 ) ) - 250.0f, 360.0f );
	le->angles.trTime = cg.time;

	le->bounceFactor = 0.4f;
	le->leBounceSoundType = LEBS_BRASS;
	le->leMarkType = LEMT_NONE;
}

static void CG_RtcwRenderAndShedArmor( centity_t *cent, cgRtcwAiEntState_t *st,
	const cgRtcwCharMedia_t *media, const refEntity_t *body, const refEntity_t *head,
	const vec3_t lightOrigin )
{
	const entityState_t *es = &cent->currentState;
	unsigned int newMask = (unsigned int)es->constantLight;
	refEntity_t acc;
	int i;

	if ( media->numArmorSlots <= 0 ) {
		return;
	}

	if ( st->prevArmorInit && !cg_paused.integer ) {
		unsigned int newlyBroken = ( newMask & 0xFFFFu ) & ~( st->prevArmorMask & 0xFFFFu );
		for ( i = 0; i < media->numDynamicArmorSlots; i++ ) {
			if ( newlyBroken & ( 1u << i ) ) {
				const cgRtcwArmorSlot_t *slot = &media->armorSlots[i];
				qhandle_t hFling = ( newMask & ( 1u << ( 16 + i ) ) ) ? slot->hDam2 : slot->hDam1;
				vec3_t pieceOrg;
				if ( !hFling ) {
					hFling = slot->hDam1 ? slot->hDam1 : slot->hIntact;
				}
				if ( !CG_RtcwGetRefTagWorldPos( body, slot->tagName, pieceOrg ) ) {
					VectorCopy( cent->lerpOrigin, pieceOrg );
					pieceOrg[2] += 28.0f;
				}
				CG_RtcwFlingArmorFragment( cent, media, pieceOrg, hFling );
			}
		}

		if ( ( newlyBroken & RTCW_SUPER_HELMET_LOST_BIT ) && es->modelindex == RTCW_AICHAR_SUPERSOLDIER ) {
			for ( i = 0; i < media->numAccs; i++ ) {
				if ( !Q_stricmp( media->accs[i].tagName, "tag_mouth" ) && media->accs[i].model ) {
					vec3_t hatOrg;
					if ( !CG_RtcwGetRefTagWorldPos( head, "tag_mouth", hatOrg )
						&& !CG_RtcwGetRefTagWorldPos( body, "tag_mouth", hatOrg ) ) {
						VectorCopy( head->origin, hatOrg );
					}
					CG_RtcwFlingArmorFragment( cent, media, hatOrg, media->accs[i].model );
					break;
				}
			}
		}
	}
	st->prevArmorInit = qtrue;
	st->prevArmorMask = newMask;

	for ( i = 0; i < media->numArmorSlots; i++ ) {
		const cgRtcwArmorSlot_t *slot = &media->armorSlots[i];
		qhandle_t hDraw;
		orientation_t checkTag;

		if ( i >= media->numDynamicArmorSlots || !( newMask & ( 1u << i ) ) ) {
			hDraw = slot->hIntact;
		} else {
			hDraw = ( newMask & ( 1u << ( 16 + i ) ) ) ? slot->hDam1 : slot->hDam2;
		}
		if ( !hDraw ) {
			continue;
		}
		if ( trap_R_LerpTagEntity( &checkTag, body, slot->tagName, 0 ) < 0 ) {
			continue;
		}

		Com_Memset( &acc, 0, sizeof( acc ) );
		acc.reType = RT_MODEL;
		acc.hModel = hDraw;
		acc.renderfx = RF_LIGHTING_ORIGIN;
		VectorCopy( lightOrigin, acc.lightingOrigin );
		AxisClear( acc.axis );
		CG_PositionEntityOnTag( &acc, body, body->hModel, (char *)slot->tagName );
		trap_R_AddRefEntityToScene( &acc );
	}
}

/* RTCW headlook is an ambient glance, not a change to the actor's aim. Keep a
 * private generator so visibility, blinks and other actors cannot change it. */
static float CG_RtcwHeadLookRandom( cgRtcwHeadLook_t *look ) {
	look->seed = 1664525u * look->seed + 1013904223u;
	return (float)( ( look->seed >> 16 ) & 65535u ) / 65535.0f;
}

static void CG_RtcwUpdateHeadLook( cgRtcwHeadLook_t *look, int entNum, int time,
	int teleportBit, qboolean enabled, qboolean dead, qboolean paused ) {
	int elapsed;
	int stepTime;
	int remaining;
	int i;
	float dt;
	float distance;
	float desiredSpeed;
	float oldSpeed;
	float step;
	float difference;

	elapsed = time - look->lastTime;
	if ( !look->initialized || elapsed < 0 || elapsed > 500
		|| teleportBit != look->teleportBit ) {
		Com_Memset( look, 0, sizeof( *look ) );
		look->initialized = qtrue;
		look->seed = 0x9e3779b9u ^ ( (unsigned int)entNum * 2246822519u );
		look->teleportBit = teleportBit;
		elapsed = 0;
	}
	look->lastTime = time;
	if ( dead ) {
		/* Corpse re-entry into PVS must yield the same settled pose. */
		VectorClear( look->offset );
		VectorClear( look->ideal );
		look->enabled = qfalse;
		look->pauseUntil = 0;
		look->speed = 0.0f;
		return;
	}
	if ( paused ) {
		if ( look->pauseUntil ) {
			look->pauseUntil += elapsed;
		}
		return;
	}
	if ( enabled != look->enabled ) {
		look->enabled = enabled;
		look->pauseUntil = 0;
		look->speed = 0.0f;
		VectorClear( look->ideal );
	}
	if ( !enabled ) {
		/* Original RTCW returns to the authored pose at 100 degrees/second. */
		step = 100.0f * elapsed * 0.001f;
		for ( i = 0; i < 3; i++ ) {
			if ( look->offset[i] > step ) {
				look->offset[i] -= step;
			} else if ( look->offset[i] < -step ) {
				look->offset[i] += step;
			} else {
				look->offset[i] = 0.0f;
			}
		}
		return;
	}

	/* Small integration slices keep low-frame-rate cinematics smooth without
	 * advancing twice when the same entity is submitted at the same time. */
	remaining = elapsed;
	while ( remaining > 0 ) {
		stepTime = time - remaining;
		if ( look->pauseUntil > stepTime ) {
			i = look->pauseUntil - stepTime;
			if ( i > remaining ) {
				i = remaining;
			}
			remaining -= i;
			continue;
		}
		if ( VectorCompare( look->offset, look->ideal ) ) {
			look->ideal[PITCH] = -9.375f + 15.0f * CG_RtcwHeadLookRandom( look );
			look->ideal[YAW] = -30.0f + 60.0f * CG_RtcwHeadLookRandom( look );
			look->ideal[ROLL] = 0.0f;
			look->pauseUntil = 0;
			look->speed = 0.0f;
		}
		i = remaining > 10 ? 10 : remaining;
		dt = (float)i * 0.001f;
		remaining -= i;
		distance = 0.0f;
		for ( i = 0; i < 3; i++ ) {
			difference = (float)fabs( look->ideal[i] - look->offset[i] );
			if ( difference > distance ) {
				distance = difference;
			}
		}
		desiredSpeed = (float)sqrt( 2.0f * 40.0f * distance );
		if ( desiredSpeed > 60.0f ) {
			desiredSpeed = 60.0f;
		}
		oldSpeed = look->speed;
		if ( look->speed < desiredSpeed ) {
			look->speed += 40.0f * dt;
			if ( look->speed > desiredSpeed ) {
				look->speed = desiredSpeed;
			}
		} else {
			look->speed -= 40.0f * dt;
			if ( look->speed < desiredSpeed ) {
				look->speed = desiredSpeed;
			}
		}
		step = 0.5f * ( oldSpeed + look->speed ) * dt;
		for ( i = 0; i < 3; i++ ) {
			difference = look->ideal[i] - look->offset[i];
			if ( difference > step ) {
				look->offset[i] += step;
			} else if ( difference < -step ) {
				look->offset[i] -= step;
			} else {
				look->offset[i] = look->ideal[i];
			}
		}
		if ( VectorCompare( look->offset, look->ideal ) ) {
			look->pauseUntil = time - remaining + 1500
				+ (int)( 1500.0f * CG_RtcwHeadLookRandom( look ) );
			look->speed = 0.0f;
		}
	}
}

static unsigned int CG_RtcwHeadTalkRandom( cgRtcwHeadTalk_t *talk ) {
	talk->seed = 1664525u * talk->seed + 1013904223u;
	return talk->seed >> 16;
}

/* RTCW's shipped heads store two banks of eight mouth shapes directly in
 * frames 0..15. Their HEADFRAMES config entries are usually comments only.
 * This is amplitude-driven animation, not phoneme or text recognition. */
static void CG_RtcwUpdateHeadTalk( cgRtcwHeadTalk_t *talk, int entNum, int charId,
	qhandle_t model, int numFrames, int time, int teleportBit, int amplitude,
	qboolean dead, qboolean paused ) {
	int elapsed;
	int sample;
	int mouth;
	int emotion;

	elapsed = time - talk->lastTime;
	if ( !talk->initialized || talk->model != model || talk->teleportBit != teleportBit
		|| elapsed < 0 || elapsed > 500 ) {
		Com_Memset( talk, 0, sizeof( *talk ) );
		talk->initialized = qtrue;
		talk->seed = 0x85ebca77u ^ ( (unsigned int)entNum * 2246822519u );
		talk->model = model;
		talk->teleportBit = teleportBit;
		talk->frameTime = talk->oldFrameTime = time;
		elapsed = 0;
	}
	talk->lastTime = time;
	if ( dead || numFrames < 16 ) {
		talk->frame = talk->oldFrame = 0;
		talk->frameTime = talk->oldFrameTime = time;
		talk->sampleTotal = talk->sampleTime = 0;
		talk->backlerp = 0.0f;
		return;
	}
	if ( paused ) {
		talk->frameTime += elapsed;
		talk->oldFrameTime += elapsed;
		return;
	}
	if ( amplitude < 0 ) amplitude = 0;
	if ( amplitude > 255 ) amplitude = 255;
	sample = ( 7 * amplitude ) / 256;
	if ( elapsed > 0 ) {
		/* Weight the average by time, so refresh rate does not change it. */
		talk->sampleTotal += sample * elapsed;
		talk->sampleTime += elapsed;
	}
	/* Wake an idle closed mouth within 30 ms of audible speech. */
	if ( sample > 0 && talk->frameTime > time + 30
		&& !( talk->frame % 8 ) && !( talk->oldFrame % 8 ) ) {
		talk->frameTime = time + 30;
	}
	if ( time >= talk->frameTime ) {
		mouth = talk->sampleTime > 0 ? talk->sampleTotal / talk->sampleTime : sample;
		talk->oldFrame = talk->frame;
		talk->oldFrameTime = time;
		if ( mouth > 0 ) {
			emotion = CG_RtcwHeadTalkRandom( talk ) % 2;
			if ( charId == RTCW_AICHAR_ZOMBIE || charId == RTCW_AICHAR_LOPER ) {
				mouth = ( mouth * 6 ) / 5;
			} else if ( !( CG_RtcwHeadTalkRandom( talk ) % 5 ) && mouth < 7 ) {
				mouth -= CG_RtcwHeadTalkRandom( talk ) % 4;
				if ( mouth < 0 ) mouth = 0;
			}
			if ( mouth > 7 ) mouth = 7;
			talk->frame = emotion * 8 + mouth;
			talk->frameTime = time + 80 + CG_RtcwHeadTalkRandom( talk ) % 40;
		} else {
			talk->frame = 0;
			talk->frameTime = time + ( talk->oldFrame ? 150 : 1000 + CG_RtcwHeadTalkRandom( talk ) % 2000 );
		}
		talk->sampleTotal = talk->sampleTime = 0;
	}
	if ( talk->frameTime > talk->oldFrameTime ) {
		talk->backlerp = 1.0f - (float)( time - talk->oldFrameTime )
			/ (float)( talk->frameTime - talk->oldFrameTime );
		if ( talk->backlerp < 0.0f ) talk->backlerp = 0.0f;
		if ( talk->backlerp > 1.0f ) talk->backlerp = 1.0f;
	} else {
		talk->backlerp = 0.0f;
	}
}

void CG_RtcwAiCharacter( centity_t *cent ) {
	const entityState_t *es;
	const cgRtcwCharMedia_t *media;
	const cgRtcwSkinVariant_t *skinVar = NULL;
	const cgRtcwAccAttachment_t *activeAccs;
	int numActiveAccs;
	qhandle_t activeBodySkin;
	qhandle_t activeHeadModel;
	qhandle_t activeHeadSkin;
	int activeHeadFrames;
	cgRtcwAiEntState_t *st;
	refEntity_t body;
	refEntity_t torso;
	refEntity_t head;
	refEntity_t acc;
	refEntity_t *upperRef;
	vec3_t lightOrigin;
	int entNum;
	int dtMs;
	int i;

	es = &cent->currentState;
	if ( es->eFlags & EF_NODRAW ) {
		return;
	}

	entNum = es->number;
	if ( entNum < 0 || entNum >= MAX_GENTITIES ) {
		return;
	}

	media = CG_RtcwEnsureCharMedia( es->modelindex );
	if ( !media || !media->bodyModel ) {
		return;
	}

	if ( es->modelindex2 > 0 ) {
		skinVar = CG_RtcwEnsureSkinVariant( es->modelindex2 );
	}
	activeBodySkin = ( skinVar && skinVar->bodySkin ) ? skinVar->bodySkin : media->bodySkin;
	activeHeadModel = ( skinVar && skinVar->headModel ) ? skinVar->headModel : media->headModel;
	activeHeadFrames = ( skinVar && skinVar->headModel ) ? skinVar->headNumFrames : media->headNumFrames;
	activeHeadSkin = ( skinVar && skinVar->headSkin ) ? skinVar->headSkin : media->headSkin;
	activeAccs = skinVar ? skinVar->accs : media->accs;
	numActiveAccs = skinVar ? skinVar->numAccs : media->numAccs;

	st = &s_cgRtcwAiEnts[entNum];
	if ( !st->legs.initialized || st->trailMarker != cent->trailTime || st->charId != es->modelindex
		|| ( st->dead && !( es->eFlags & EF_DEAD ) ) ) {
		Com_Memset( st, 0, sizeof( *st ) );
		st->trailMarker = cent->trailTime;
		st->charId = es->modelindex;
		st->lastStepFrame = -1;
		st->lastRenderTime = cg.time;
		st->nextBlinkTime = cg.time + 1500 + ( rand() % 2500 );
		if ( es->eFlags & EF_DEAD ) {
			st->holdDeathPose = qtrue;
			CG_RtcwFinalAnimTrack( &st->legs, &media->animTable, es->time,
				es->frame ? es->frame : media->animTable.baseFrame );
			CG_RtcwFinalAnimTrack( &st->torso, &media->animTable, es->time2, st->legs.frame );
			if ( cg_debugAnim.integer >= 2 ) {
				CG_Printf( "RTCW corpse %d: settled after snapshot reset, frames %d/%d at %d\n",
					entNum, st->legs.frame, st->torso.frame, cg.time );
			}
		}
	}
	st->dead = ( es->eFlags & EF_DEAD ) ? qtrue : qfalse;

	dtMs = cg.time - st->lastRenderTime;
	if ( dtMs < 0 || dtMs > 500 ) {
		dtMs = 0;
	}
	st->lastRenderTime = cg.time;
	CG_RtcwUpdateHeadLook( &st->headLook, entNum, cg.time,
		es->eFlags & EF_TELEPORT_BIT, ( es->eFlags & EF_RTCW_HEADLOOK ) != 0,
		st->dead, cg_paused.integer != 0 );
	if ( cg_debugAnim.integer >= 3 && cg.time >= st->headLook.nextDebugTime ) {
		CG_Printf( "RTCW headlook %d: enabled %d dead %d offset %.2f %.2f at %d\n",
			entNum, ( es->eFlags & EF_RTCW_HEADLOOK ) != 0, st->dead,
			st->headLook.offset[PITCH], st->headLook.offset[YAW], cg.time );
		st->headLook.nextDebugTime = cg.time + 1000;
	}

	VectorCopy( cent->lerpOrigin, lightOrigin );
	lightOrigin[2] += 16.0f;

	Com_Memset( &body, 0, sizeof( body ) );
	body.reType = RT_MODEL;
	body.hModel = media->bodyModel;
	body.customSkin = activeBodySkin;
	body.renderfx = RF_LIGHTING_ORIGIN;
	VectorCopy( lightOrigin, body.lightingOrigin );
	VectorCopy( cent->lerpOrigin, body.origin );
	VectorCopy( cent->lerpOrigin, body.oldorigin );
	AnglesToAxis( cent->lerpAngles, body.axis );
	{
		float activeScale = ( skinVar && skinVar->modelScale > 0.0f ) ? skinVar->modelScale : media->modelScale;
		if ( activeScale > 0.0f && (float)fabs( activeScale - 1.0f ) > 0.01f ) {
			VectorScale( body.axis[0], activeScale, body.axis[0] );
			VectorScale( body.axis[1], activeScale, body.axis[1] );
			VectorScale( body.axis[2], activeScale, body.axis[2] );
			body.nonNormalizedAxes = qtrue;
		}
	}

	if ( !media->torsoModel && !( es->eFlags & EF_DEAD )
		&& ( es->angles2[PITCH] != 0.0f || es->angles2[YAW] != 0.0f ) ) {
		vec3_t tAngles;
		VectorSet( tAngles, es->angles2[PITCH], es->angles2[YAW], 0.0f );
		AnglesToAxis( tAngles, body.torsoAxis );
	} else {
		AxisClear( body.torsoAxis );
	}

	/* A later scripted animation change is intentional, including on a corpse.
	 * Only retain the pose for the unchanged death animation seen on entry. */
	if ( st->holdDeathPose && ( st->legs.animCode != es->time || st->torso.animCode != es->time2 ) ) {
		st->holdDeathPose = qfalse;
	}
	if ( !st->holdDeathPose ) {
		CG_RtcwAdvanceAnimTrack( &st->legs, &media->animTable, es->time,
			es->frame ? es->frame : media->animTable.baseFrame );
		CG_RtcwAdvanceAnimTrack( &st->torso, &media->animTable, es->time2, st->legs.frame );
	}

	body.frame = st->legs.frame;
	body.oldframe = st->legs.oldFrame;
	body.backlerp = st->legs.backlerp;
	body.torsoFrame = st->torso.frame;
	body.oldTorsoFrame = st->torso.oldFrame;
	body.torsoBacklerp = st->torso.backlerp;

	CG_RtcwCheckFootsteps( cent, st, media );

	trap_R_AddRefEntityToScene( &body );

	if ( media->torsoModel ) {
		Com_Memset( &torso, 0, sizeof( torso ) );
		torso.reType = RT_MODEL;
		torso.hModel = media->torsoModel;
		torso.customSkin = media->torsoSkin;
		torso.renderfx = RF_LIGHTING_ORIGIN;
		VectorCopy( lightOrigin, torso.lightingOrigin );
		torso.frame = st->torso.frame;
		torso.oldframe = st->torso.oldFrame;
		torso.backlerp = st->torso.backlerp;
		if ( !( es->eFlags & EF_DEAD ) && ( es->angles2[PITCH] != 0.0f || es->angles2[YAW] != 0.0f ) ) {
			vec3_t tAngles;
			VectorSet( tAngles, es->angles2[PITCH] * 0.75f, es->angles2[YAW], 0.0f );
			AnglesToAxis( tAngles, torso.axis );
		} else {
			AxisClear( torso.axis );
		}
		CG_PositionRotatedEntityOnTag( &torso, &body, body.hModel, "tag_torso" );
		trap_R_AddRefEntityToScene( &torso );
		upperRef = &torso;
	} else {
		upperRef = &body;
	}

	if ( activeHeadModel ) {
		int amplitude = ( !st->dead && !media->torsoModel && activeHeadFrames >= 16 )
			? trap_S_GetVoiceAmplitude( entNum ) : 0;
		Com_Memset( &head, 0, sizeof( head ) );
		head.reType = RT_MODEL;
		head.hModel = activeHeadModel;
		head.customSkin = activeHeadSkin;
		head.renderfx = RF_LIGHTING_ORIGIN;
		CG_RtcwUpdateHeadTalk( &st->headTalk, entNum, es->modelindex, activeHeadModel,
			media->torsoModel ? 0 : activeHeadFrames, cg.time, es->eFlags & EF_TELEPORT_BIT,
			amplitude, st->dead, cg_paused.integer != 0 );
		head.frame = st->headTalk.frame;
		head.oldframe = st->headTalk.oldFrame;
		head.backlerp = st->headTalk.backlerp;
		if ( cg_debugAnim.integer >= 4 && cg.time >= st->headTalk.nextDebugTime ) {
			CG_Printf( "RTCW lipsync %d: amplitude %d frames %d/%d backlerp %.3f headframes %d dead %d at %d\n",
				entNum, amplitude, head.oldframe, head.frame, head.backlerp, activeHeadFrames, st->dead, cg.time );
			st->headTalk.nextDebugTime = cg.time + 100;
		}
		if ( !media->torsoModel ) {
			if ( es->eFlags & EF_DEAD ) {
				head.renderfx |= RF_BLINK;
			} else {
				if ( cg.time >= st->nextBlinkTime ) {
					st->blinkEndTime = cg.time + 130;
					st->nextBlinkTime = cg.time + 2600 + ( rand() % 3200 );
				}
				if ( cg.time < st->blinkEndTime ) {
					head.renderfx |= RF_BLINK;
				}
			}
		}
		VectorCopy( lightOrigin, head.lightingOrigin );
		{
			vec3_t hAngles;
			VectorCopy( st->headLook.offset, hAngles );
			if ( media->torsoModel && !( es->eFlags & EF_DEAD ) ) {
				hAngles[PITCH] += es->angles2[PITCH] * 0.25f;
			}
			AnglesToAxis( hAngles, head.axis );
		}
		CG_PositionRotatedEntityOnTag( &head, upperRef, upperRef->hModel, "tag_head" );
		trap_R_AddRefEntityToScene( &head );
	} else {
		head = *upperRef;
	}

	if ( media->spinnerModel ) {
		vec3_t spinAngles;
		if ( !( es->eFlags & EF_DEAD ) && !cg_paused.integer ) {
			st->spinnerAngle = AngleNormalize360( st->spinnerAngle - (float)dtMs * RTCW_LOPER_SPINNER_SPEED );
		}
		Com_Memset( &acc, 0, sizeof( acc ) );
		acc.reType = RT_MODEL;
		acc.hModel = media->spinnerModel;
		acc.renderfx = RF_LIGHTING_ORIGIN;
		VectorCopy( lightOrigin, acc.lightingOrigin );
		VectorClear( spinAngles );
		spinAngles[YAW] = st->spinnerAngle;
		AnglesToAxis( spinAngles, acc.axis );
		CG_PositionRotatedEntityOnTag( &acc, &body, body.hModel, "tag_spinner" );
		trap_R_AddRefEntityToScene( &acc );
	}

	{
		qboolean hasSkinWeapon = qfalse;
		qboolean drawRealWeapon = ( !( es->eFlags & ( EF_DEAD | EF_MG42_ACTIVE ) ) && es->weapon > WP_NONE ) ? qtrue : qfalse;

		for ( i = 0; i < numActiveAccs; i++ ) {
			const refEntity_t *parentRef = !Q_stricmp( activeAccs[i].tagName, "tag_mouth" ) ? &head : upperRef;
			qboolean isSkinWeap = !Q_stricmp( activeAccs[i].tagName, "tag_weapon" ) ? qtrue : qfalse;
			orientation_t checkTag;

			if ( isSkinWeap && ( es->eFlags & EF_MG42_ACTIVE ) ) {
				continue;
			}

			if ( es->modelindex == RTCW_AICHAR_SUPERSOLDIER
				&& !Q_stricmp( activeAccs[i].tagName, "tag_mouth" )
				&& ( (unsigned int)es->constantLight & RTCW_SUPER_HELMET_LOST_BIT ) ) {
				continue;
			}

			if ( isSkinWeap ) {
				hasSkinWeapon = qtrue;
				if ( es->eFlags & EF_DEAD ) {
					continue;
				}
			}

			if ( trap_R_LerpTagEntity( &checkTag, parentRef, activeAccs[i].tagName, 0 ) < 0 ) {
				if ( parentRef != upperRef && trap_R_LerpTagEntity( &checkTag, upperRef, activeAccs[i].tagName, 0 ) >= 0 ) {
					parentRef = upperRef;
				} else {
					continue;
				}
			}

			Com_Memset( &acc, 0, sizeof( acc ) );
			acc.reType = RT_MODEL;
			acc.hModel = activeAccs[i].model;
			acc.customSkin = activeAccs[i].skin;
			acc.renderfx = RF_LIGHTING_ORIGIN;
			VectorCopy( lightOrigin, acc.lightingOrigin );
			AxisClear( acc.axis );
			CG_PositionEntityOnTag( &acc, parentRef, parentRef->hModel, (char *)activeAccs[i].tagName );
			trap_R_AddRefEntityToScene( &acc );

			/* Built-in cybernetic guns (Super Soldier / Proto-Soldier) brass & muzzle flash on acc */
			if ( isSkinWeap && drawRealWeapon ) {
				VectorCopy( acc.origin, cent->pe.ejectBrassOrigin );
				VectorMA( cent->pe.ejectBrassOrigin, 10.0f, acc.axis[0], cent->pe.ejectBrassOrigin );
				VectorMA( cent->pe.ejectBrassOrigin, -5.0f, acc.axis[1], cent->pe.ejectBrassOrigin );
				cent->pe.ejectBrassLeft = qfalse;
				cent->pe.hasEjectBrassOrigin = qtrue;
			}
			if ( isSkinWeap && drawRealWeapon && cg.time - cent->muzzleFlashTime <= MUZZLE_FLASH_TIME ) {
				weaponInfo_t *wi;
				CG_RegisterWeapon( es->weapon );
				wi = &cg_weapons[es->weapon];
				if ( wi->flashModel ) {
					refEntity_t flash;
					vec3_t fAngles;
					Com_Memset( &flash, 0, sizeof( flash ) );
					flash.reType = RT_MODEL;
					flash.hModel = wi->flashModel;
					flash.renderfx = RF_LIGHTING_ORIGIN;
					VectorCopy( lightOrigin, flash.lightingOrigin );
					VectorSet( fAngles, 0.0f, 0.0f, crandom() * 10.0f );
					AnglesToAxis( fAngles, flash.axis );
					CG_PositionRotatedEntityOnTag( &flash, &acc, acc.hModel, "tag_flash" );
					trap_R_AddRefEntityToScene( &flash );
					if ( wi->flashDlightColor[0] || wi->flashDlightColor[1] || wi->flashDlightColor[2] ) {
						trap_R_AddLightToScene( flash.origin, 260 + ( rand() & 31 ),
							wi->flashDlightColor[0], wi->flashDlightColor[1], wi->flashDlightColor[2] );
					}
				}
			}
		}

		if ( drawRealWeapon && !hasSkinWeapon ) {
			CG_AddPlayerWeapon( upperRef, NULL, cent, TEAM_FREE );
		}
	}

	CG_RtcwRenderAndShedArmor( cent, st, media, &body, &head, lightOrigin );

	if ( es->modelindex == RTCW_AICHAR_LOPER ) {
		CG_RtcwAddLoperEffects( cent, st, media, &body );
	}
}

void CG_RtcwZombieSpirit( centity_t *cent ) {
	const entityState_t *s1 = &cent->currentState;
	refEntity_t ent;
	vec3_t angles;

	if ( !s_spiritMediaChecked ) {
		s_spiritMediaChecked = qtrue;
		if ( trap_FS_FOpenFile( "models/mapobjects/skull/skull_spirit.tga", NULL, FS_READ ) > 0 ) {
			s_spiritSkullShader = trap_R_RegisterShader( "zombieSpiritSkull" );
		}
		if ( trap_FS_FOpenFile( "sprites/spirit_trail.tga", NULL, FS_READ ) > 0 ) {
			s_spiritTrailShader = trap_R_RegisterShader( "zombieSpiritTrail" );
		}
	}

	Com_Memset( &ent, 0, sizeof( ent ) );
	ent.reType = RT_MODEL;
	ent.hModel = cgs.gameModels[s1->modelindex];
	if ( !ent.hModel ) {
		return;
	}
	if ( s_spiritSkullShader ) {
		ent.customShader = s_spiritSkullShader;
	}
	ent.shaderRGBA[0] = 220;
	ent.shaderRGBA[1] = 240;
	ent.shaderRGBA[2] = 255;
	ent.shaderRGBA[3] = 215;

	VectorCopy( cent->lerpOrigin, ent.origin );
	VectorCopy( cent->lerpOrigin, ent.oldorigin );
	if ( VectorLengthSquared( s1->pos.trDelta ) > 1.0f ) {
		vectoangles( s1->pos.trDelta, angles );
	} else {
		VectorCopy( cent->lerpAngles, angles );
	}
	AnglesToAxis( angles, ent.axis );
	trap_R_AddRefEntityToScene( &ent );

	trap_R_AddLightToScene( cent->lerpOrigin, 135.0f, 0.55f, 0.72f, 1.0f );

	if ( s_spiritTrailShader && !cg_paused.integer && cent->miscTime < cg.time - 30 ) {
		vec3_t pVel;
		cent->miscTime = cg.time;
		VectorSet( pVel, crandom() * 14.0f, crandom() * 14.0f, 8.0f + crandom() * 10.0f );
		CG_SmokePuff( cent->lerpOrigin, pVel, 14.0f, 0.70f, 0.85f, 1.0f, 0.65f,
			340.0f, cg.time, 0, 0, s_spiritTrailShader );
	}
}
