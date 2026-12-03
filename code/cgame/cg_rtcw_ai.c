/*
===========================================================================
Copyright (C) 1999-2010 id Software LLC, a ZeniMax Media company.

Client-side multi-part RTCW character (.mds skeletal body + .mdc head,
spinner, and skin-driven accessories) registration and rendering, plus
automatic default .skin resolution for /spawn raw model previews.
===========================================================================
*/
#include "cg_local.h"
#include "../game/bg_rtcw_ai.h"

#define RTCW_LOPER_SPINNER_SPEED	0.3f
#define RTCW_MAX_CHAR_ACCS			6

typedef struct {
	qhandle_t		model;
	qhandle_t		skin;
	char			tagName[32];
} cgRtcwAccAttachment_t;

typedef struct {
	qboolean				attempted;
	qboolean				valid;
	qhandle_t				bodyModel;
	qhandle_t				bodySkin;
	qhandle_t				headModel;
	qhandle_t				headSkin;
	qhandle_t				spinnerModel;
	int						numAccs;
	cgRtcwAccAttachment_t	accs[RTCW_MAX_CHAR_ACCS];
	rtcwWolfAnimTable_t		animTable;
} cgRtcwCharMedia_t;

static cgRtcwCharMedia_t s_cgRtcwCharMedia[RTCW_AICHAR_COUNT];
static byte s_cgPreviewSkinChecked[MAX_MODELS];
static qhandle_t s_cgPreviewSkins[MAX_MODELS];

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

static void CG_RtcwParseSkinAccessories( const char *modelDir, const char *skinPath,
	cgRtcwCharMedia_t *media )
{
	static char s_skinBuf[4096];
	char *text_p;

	if ( !CG_RtcwReadTextFile( skinPath, s_skinBuf, sizeof( s_skinBuf ) ) ) {
		return;
	}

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
		/* strip trailing comma when written as "md3_hat, ..." without space */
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

		if ( !Q_stricmp( key, "md3_hat" ) || !Q_stricmp( key, "md3_hat2" ) || !Q_stricmp( key, "md3_hat3" ) ) {
			attachTag = "tag_mouth";
		} else if ( !Q_stricmp( key, "md3_back" ) ) {
			attachTag = "tag_back";
		} else if ( !Q_stricmp( key, "md3_beltl" ) ) {
			attachTag = "tag_bleft";
		} else if ( !Q_stricmp( key, "md3_beltr" ) ) {
			attachTag = "tag_bright";
		}

		if ( attachTag && val[0] && media->numAccs < RTCW_MAX_CHAR_ACCS ) {
			char fullModelPath[MAX_QPATH];
			char stemPath[MAX_QPATH];
			char accSkinPath[MAX_QPATH];
			qhandle_t hAccModel;

			Com_sprintf( fullModelPath, sizeof( fullModelPath ), "models/players/%s/%s", modelDir, val );
			hAccModel = trap_R_RegisterModel( fullModelPath );
			if ( !hAccModel ) {
				Com_sprintf( fullModelPath, sizeof( fullModelPath ), "models/players/%s/%s.md3", modelDir, val );
				hAccModel = trap_R_RegisterModel( fullModelPath );
			}
			if ( hAccModel ) {
				cgRtcwAccAttachment_t *acc = &media->accs[media->numAccs++];
				acc->model = hAccModel;
				acc->skin = 0;
				Q_strncpyz( acc->tagName, attachTag, sizeof( acc->tagName ) );

				COM_StripExtension( fullModelPath, stemPath, sizeof( stemPath ) );
				Com_sprintf( accSkinPath, sizeof( accSkinPath ), "%s_default.skin", stemPath );
				if ( trap_FS_FOpenFile( accSkinPath, NULL, FS_READ ) >= 0 ) {
					acc->skin = trap_R_RegisterSkin( accSkinPath );
				}
			}
		}

		SkipRestOfLine( &text_p );
	}
}

static const cgRtcwCharMedia_t *CG_RtcwEnsureCharMedia( int charId ) {
	const rtcwAiCharDef_t *def;
	cgRtcwCharMedia_t *media;
	static char s_animBuf[24576];
	char path[MAX_QPATH];

	def = BG_RtcwGetAiCharDef( charId );
	if ( !def ) {
		return NULL;
	}

	media = &s_cgRtcwCharMedia[charId];
	if ( media->attempted ) {
		return media->valid ? media : NULL;
	}
	media->attempted = qtrue;

	if ( def->isSkeletal ) {
		Com_sprintf( path, sizeof( path ), "models/players/%s/body.mds", def->modelDir );
		media->bodyModel = trap_R_RegisterModel( path );

		Com_sprintf( path, sizeof( path ), "models/players/%s/body_%s.skin", def->modelDir, def->defaultSkin );
		if ( trap_FS_FOpenFile( path, NULL, FS_READ ) >= 0 ) {
			media->bodySkin = trap_R_RegisterSkin( path );
			CG_RtcwParseSkinAccessories( def->modelDir, path, media );
		}

		Com_sprintf( path, sizeof( path ), "models/players/%s/head.mdc", def->modelDir );
		media->headModel = trap_R_RegisterModel( path );

		Com_sprintf( path, sizeof( path ), "models/players/%s/head_%s.skin", def->modelDir, def->defaultSkin );
		if ( trap_FS_FOpenFile( path, NULL, FS_READ ) >= 0 ) {
			media->headSkin = trap_R_RegisterSkin( path );
			CG_RtcwParseSkinAccessories( def->modelDir, path, media );
		}

		if ( def->hasSpinner ) {
			Com_sprintf( path, sizeof( path ), "models/players/%s/spinner.mdc", def->modelDir );
			media->spinnerModel = trap_R_RegisterModel( path );
		}

		Com_sprintf( path, sizeof( path ), "models/players/%s/wolfanim.cfg", def->modelDir );
		if ( CG_RtcwReadTextFile( path, s_animBuf, sizeof( s_animBuf ) ) ) {
			BG_RtcwParseWolfAnimText( s_animBuf, &media->animTable );
		}

		media->valid = ( media->bodyModel != 0 ) ? qtrue : qfalse;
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
}

void CG_RtcwAiCharacter( centity_t *cent ) {
	const entityState_t *es;
	const cgRtcwCharMedia_t *media;
	refEntity_t body;
	refEntity_t head;
	refEntity_t acc;
	vec3_t lightOrigin;
	int i;

	es = &cent->currentState;
	if ( es->eFlags & EF_NODRAW ) {
		return;
	}

	media = CG_RtcwEnsureCharMedia( es->modelindex );
	if ( !media || !media->bodyModel ) {
		return;
	}

	VectorCopy( cent->lerpOrigin, lightOrigin );
	lightOrigin[2] += 16.0f;

	Com_Memset( &body, 0, sizeof( body ) );
	body.reType = RT_MODEL;
	body.hModel = media->bodyModel;
	body.customSkin = media->bodySkin;
	body.renderfx = RF_LIGHTING_ORIGIN;
	VectorCopy( lightOrigin, body.lightingOrigin );
	VectorCopy( cent->lerpOrigin, body.origin );
	VectorCopy( cent->lerpOrigin, body.oldorigin );
	AnglesToAxis( cent->lerpAngles, body.axis );
	AxisClear( body.torsoAxis );

	body.frame = es->frame ? es->frame : media->animTable.baseFrame;
	if ( media->animTable.valid ) {
		int legsIdx = es->time & RTCW_AI_ANIM_MASK;
		int torsoIdx = es->time2 & RTCW_AI_ANIM_MASK;
		if ( legsIdx >= 0 && legsIdx < media->animTable.numAnims ) {
			body.frame = media->animTable.anims[legsIdx].firstFrame;
		}
		body.torsoFrame = body.frame;
		if ( torsoIdx >= 0 && torsoIdx < media->animTable.numAnims ) {
			body.torsoFrame = media->animTable.anims[torsoIdx].firstFrame;
		}
	} else {
		body.torsoFrame = body.frame;
	}
	body.oldframe = body.frame;
	body.backlerp = 0.0f;
	body.oldTorsoFrame = body.torsoFrame;
	body.torsoBacklerp = 0.0f;

	trap_R_AddRefEntityToScene( &body );

	if ( media->headModel ) {
		Com_Memset( &head, 0, sizeof( head ) );
		head.reType = RT_MODEL;
		head.hModel = media->headModel;
		head.customSkin = media->headSkin;
		head.renderfx = RF_LIGHTING_ORIGIN;
		VectorCopy( lightOrigin, head.lightingOrigin );
		AxisClear( head.axis );
		CG_PositionRotatedEntityOnTag( &head, &body, body.hModel, "tag_head" );
		trap_R_AddRefEntityToScene( &head );
	} else {
		head = body;
	}

	if ( media->spinnerModel ) {
		vec3_t spinAngles;
		Com_Memset( &acc, 0, sizeof( acc ) );
		acc.reType = RT_MODEL;
		acc.hModel = media->spinnerModel;
		acc.renderfx = RF_LIGHTING_ORIGIN;
		VectorCopy( lightOrigin, acc.lightingOrigin );
		VectorClear( spinAngles );
		spinAngles[YAW] = -( (float)cg.time * RTCW_LOPER_SPINNER_SPEED );
		AnglesToAxis( spinAngles, acc.axis );
		CG_PositionRotatedEntityOnTag( &acc, &body, body.hModel, "tag_spinner" );
		trap_R_AddRefEntityToScene( &acc );
	}

	for ( i = 0; i < media->numAccs; i++ ) {
		const refEntity_t *parentRef = !Q_stricmp( media->accs[i].tagName, "tag_mouth" ) ? &head : &body;
		orientation_t checkTag;

		if ( trap_R_LerpTagEntity( &checkTag, parentRef, media->accs[i].tagName, 0 ) < 0 ) {
			continue;
		}

		Com_Memset( &acc, 0, sizeof( acc ) );
		acc.reType = RT_MODEL;
		acc.hModel = media->accs[i].model;
		acc.customSkin = media->accs[i].skin;
		acc.renderfx = RF_LIGHTING_ORIGIN;
		VectorCopy( lightOrigin, acc.lightingOrigin );
		AxisClear( acc.axis );
		CG_PositionEntityOnTag( &acc, parentRef, parentRef->hModel, (char *)media->accs[i].tagName );
		trap_R_AddRefEntityToScene( &acc );
	}
}
