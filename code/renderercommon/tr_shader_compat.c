/*
===========================================================================
Copyright (C) 1999-2005 Id Software, Inc.

This file is part of Quake III Arena source code.

Quake III Arena source code is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the License,
or (at your option) any later version.
===========================================================================
*/
#include "tr_shader_compat.h"

typedef struct {
	const char *name;
	int surfaceFlags;
	int contentFlags;
} rtcwSurfaceParm_t;

static const rtcwSurfaceParm_t s_rtcwSurfaceParms[] = {
	{ "clipmissile",        0,               0 },
	{ "ai_nosight",         0,               0 },
	{ "ai_nopass",          0,               0 },
	{ "ai_nopasslarge",     0,               0 },
	{ "clipshot",           0,               0 },
	{ "slag",               0,               CONTENTS_SLIME },
	{ "donotenterlarge",    0,               CONTENTS_DONOTENTER },
	{ "monsterslick",       0,               0 },
	{ "glass",              0,               0 },
	{ "ceramic",            0,               0 },
	{ "metal",              SURF_METALSTEPS, 0 },
	{ "woodsteps",          0,               0 },
	{ "grasssteps",         0,               0 },
	{ "gravelsteps",        0,               0 },
	{ "carpetsteps",        0,               0 },
	{ "snowsteps",          0,               0 },
	{ "roofsteps",          0,               0 },
	{ "rubble",             0,               0 },
	{ "monsterslicknorth",  0,               0 },
	{ "monsterslickeast",   0,               0 },
	{ "monsterslicksouth",  0,               0 },
	{ "monsterslickwest",   0,               0 },
	{ "markparticles",      0,               0 },
	{ "lightgrid",          0,               0 }
};

static qboolean R_ParseParenVec3( const char *shaderName, char **text, vec3_t out )
{
	char *token;
	int i;

	token = COM_ParseExt( text, qfalse );
	if ( strcmp( token, "(" ) != 0 ) {
		ri.Printf( PRINT_WARNING, "WARNING: missing '(' in shader '%s'\n", shaderName );
		return qfalse;
	}
	for ( i = 0; i < 3; i++ ) {
		token = COM_ParseExt( text, qfalse );
		if ( !token[0] ) {
			ri.Printf( PRINT_WARNING, "WARNING: missing vector element in shader '%s'\n", shaderName );
			return qfalse;
		}
		out[i] = (float)atof( token );
	}
	token = COM_ParseExt( text, qfalse );
	if ( strcmp( token, ")" ) != 0 ) {
		ri.Printf( PRINT_WARNING, "WARNING: missing ')' in shader '%s'\n", shaderName );
		return qfalse;
	}
	return qtrue;
}

/*
 * Sanitize a single .shader source buffer while copying to dst:
 *   1. Valid Q3/RTCW shaders never nest braces deeper than 2 (shader { stage { } }).
 *      If '{' appears at depth 2 (e.g., RTCW pak0 scripts/common.shader:838 where
 *      "// tcMod rotate 360azz }" commented out a stage closing brace), insert "\n}\n"
 *      before '{' so both that shader and subsequent shaders in the file parse intact.
 *   2. If a stray '}' appears at top-level depth 0 (e.g., RTCW pak0
 *      scripts/ui_wolf.shader:1849-1850), replace it with whitespace.
 *   3. If EOF is reached with depth > 0, append missing closing braces.
 */
int R_SanitizeShaderText( const char *filename, const char *src, char *dst, int dstSize )
{
	int depth = 0;
	int line = 1;
	int outLen = 0;
	const char *p = src;

	if ( dstSize <= 1 ) {
		if ( dstSize == 1 ) {
			dst[0] = '\0';
		}
		return 0;
	}

	while ( *p && outLen < dstSize - 8 ) {
		// Handle '//' single-line comments verbatim
		if ( p[0] == '/' && p[1] == '/' ) {
			while ( *p && *p != '\n' && outLen < dstSize - 8 ) {
				dst[outLen++] = *p++;
			}
			continue;
		}

		// Handle '/* ... */' block comments verbatim
		if ( p[0] == '/' && p[1] == '*' ) {
			dst[outLen++] = *p++;
			dst[outLen++] = *p++;
			while ( *p && !( p[0] == '*' && p[1] == '/' ) && outLen < dstSize - 8 ) {
				if ( *p == '\n' ) {
					line++;
				}
				dst[outLen++] = *p++;
			}
			if ( p[0] == '*' && p[1] == '/' && outLen < dstSize - 8 ) {
				dst[outLen++] = *p++;
				dst[outLen++] = *p++;
			}
			continue;
		}

		// Handle quoted strings verbatim
		if ( *p == '"' ) {
			dst[outLen++] = *p++;
			while ( *p && *p != '"' && *p != '\n' && outLen < dstSize - 8 ) {
				dst[outLen++] = *p++;
			}
			if ( *p == '"' && outLen < dstSize - 8 ) {
				dst[outLen++] = *p++;
			}
			continue;
		}

		if ( *p == '\n' ) {
			line++;
			dst[outLen++] = *p++;
			continue;
		}

		if ( *p == '{' ) {
			if ( depth >= 2 ) {
				ri.Printf( PRINT_DEVELOPER,
					"Shader compat: %s line %d: auto-inserting missing stage '}' before '{'\n",
					filename, line );
				dst[outLen++] = '\n';
				dst[outLen++] = '}';
				dst[outLen++] = '\n';
				depth = 1;
			}
			depth++;
			dst[outLen++] = *p++;
			continue;
		}

		if ( *p == '}' ) {
			if ( depth <= 0 ) {
				ri.Printf( PRINT_DEVELOPER,
					"Shader compat: %s line %d: ignoring stray top-level '}'\n",
					filename, line );
				dst[outLen++] = ' ';
				p++;
				continue;
			}
			depth--;
			dst[outLen++] = *p++;
			continue;
		}

		dst[outLen++] = *p++;
	}

	while ( depth > 0 && outLen < dstSize - 4 ) {
		ri.Printf( PRINT_DEVELOPER,
			"Shader compat: %s: auto-appending missing closing '}' at EOF\n",
			filename );
		dst[outLen++] = '\n';
		dst[outLen++] = '}';
		dst[outLen++] = '\n';
		depth--;
	}

	dst[outLen] = '\0';
	return outLen;
}

qboolean R_ParseRtcwSurfaceParm( const char *token, int *surfaceFlags, int *contentFlags )
{
	size_t i;

	for ( i = 0; i < ARRAY_LEN( s_rtcwSurfaceParms ); i++ ) {
		if ( !Q_stricmp( token, s_rtcwSurfaceParms[i].name ) ) {
			*surfaceFlags |= s_rtcwSurfaceParms[i].surfaceFlags;
			*contentFlags |= s_rtcwSurfaceParms[i].contentFlags;
			return qtrue;
		}
	}
	return qfalse;
}

rtcwShaderParmResult_t R_ParseRtcwGeneralShaderParm(
	const char *shaderName,
	const char *token,
	char **text,
	qboolean *noMipMaps,
	qboolean *noPicMip,
	qboolean *noFog )
{
	vec3_t dummyColor;
	char *arg;

	if ( !Q_stricmp( token, "nomipmap" ) ) {
		*noMipMaps = qtrue;
		*noPicMip = qtrue;
		return RTCW_SHDPARM_HANDLED;
	}
	if ( !Q_stricmp( token, "picmip2" ) ) {
		return RTCW_SHDPARM_HANDLED;
	}
	if ( !Q_stricmp( token, "nofog" ) ) {
		*noFog = qtrue;
		return RTCW_SHDPARM_HANDLED;
	}
	if ( !Q_stricmp( token, "allowcompress" ) ) {
		return RTCW_SHDPARM_HANDLED;
	}
	if ( !Q_stricmp( token, "nocompress" ) ) {
		return RTCW_SHDPARM_HANDLED;
	}
	if ( !Q_stricmp( token, "fogvars" ) ||
		 !Q_stricmp( token, "skyfogvars" ) ||
		 !Q_stricmp( token, "waterfogvars" ) ) {
		if ( !R_ParseParenVec3( shaderName, text, dummyColor ) ) {
			return RTCW_SHDPARM_INVALID;
		}
		COM_ParseExt( text, qfalse );
		SkipRestOfLine( text );
		return RTCW_SHDPARM_HANDLED;
	}
	if ( !Q_stricmp( token, "sunshader" ) ||
		 !Q_stricmp( token, "lightgridmulamb" ) ||
		 !Q_stricmp( token, "lightgridmuldir" ) ||
		 !Q_stricmp( token, "cloudparms" ) ) {
		SkipRestOfLine( text );
		return RTCW_SHDPARM_HANDLED;
	}
	if ( !Q_stricmp( token, "lightning" ) ||
		 !Q_stricmp( token, "fogonly" ) ) {
		return RTCW_SHDPARM_HANDLED;
	}
	if ( !Q_stricmp( token, "sky" ) ) {
		arg = COM_ParseExt( text, qfalse );
		if ( arg[0] ) {
			SkipRestOfLine( text );
		}
		return RTCW_SHDPARM_SKY_ALIAS;
	}

	return RTCW_SHDPARM_UNHANDLED;
}

rtcwStageMapResult_t R_ClassifyRtcwStageMapToken(
	const char *token,
	char **text,
	qboolean textureCompressionActive )
{
	char *skipped;

	if ( !Q_stricmp( token, "mapcomp" ) ) {
		if ( textureCompressionActive ) {
			return RTCW_STGMAP_USE_MAP;
		}
		COM_ParseExt( text, qfalse );
		return RTCW_STGMAP_SKIP_STAGE_LINE;
	}
	if ( !Q_stricmp( token, "mapnocomp" ) ) {
		if ( !textureCompressionActive ) {
			return RTCW_STGMAP_USE_MAP;
		}
		COM_ParseExt( text, qfalse );
		return RTCW_STGMAP_SKIP_STAGE_LINE;
	}
	if ( !Q_stricmp( token, "animmapcomp" ) ) {
		if ( textureCompressionActive ) {
			return RTCW_STGMAP_USE_ANIMMAP;
		}
		do {
			skipped = COM_ParseExt( text, qfalse );
		} while ( skipped[0] );
		return RTCW_STGMAP_SKIP_STAGE_LINE;
	}
	if ( !Q_stricmp( token, "animmapnocomp" ) ) {
		if ( !textureCompressionActive ) {
			return RTCW_STGMAP_USE_ANIMMAP;
		}
		do {
			skipped = COM_ParseExt( text, qfalse );
		} while ( skipped[0] );
		return RTCW_STGMAP_SKIP_STAGE_LINE;
	}

	return RTCW_STGMAP_UNCHANGED;
}

qboolean R_ParseRtcwAlphaGenNormalZFade(
	char **text,
	byte *outAlphaByte,
	float outZFadeBounds[2] )
{
	char *token = COM_ParseExt( text, qfalse );

	if ( token[0] ) {
		float a = (float)atof( token );
		*outAlphaByte = (byte)Com_Clamp( 0.0f, 255.0f, 255.0f * a );
	} else {
		*outAlphaByte = 255;
	}

	token = COM_ParseExt( text, qfalse );
	if ( token[0] ) {
		outZFadeBounds[0] = (float)atof( token );
		token = COM_ParseExt( text, qfalse );
		outZFadeBounds[1] = token[0] ? (float)atof( token ) : 1.0f;
	} else {
		outZFadeBounds[0] = -1.0f;
		outZFadeBounds[1] = 1.0f;
	}
	return qtrue;
}
