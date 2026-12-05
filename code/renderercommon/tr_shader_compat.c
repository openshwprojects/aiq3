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
#include <float.h>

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

/* The requested image name may resolve to another extension or fallback.
 * Call this only after a loader succeeds, with that exact file's VFS path. */
assetGame_t R_ImageSourceGame( const char *imagePath )
{
	char origin[MAX_OSPATH * 2];

	if ( ri.FS_GetReadFileOriginPath &&
		ri.FS_GetReadFileOriginPath( imagePath, origin, sizeof( origin ) ) ) {
		return COM_DetectAssetGameFromPath( origin );
	}
	return ASSET_GAME_UNKNOWN;
}

/* CoD's implicit decal@ materials have no entries in decals.shader.  The
 * same naming convention is handled by Qio's mtrIMPL_c::createFromImage.
 * Restrict it to a CoD image, so cross-game mounts keep Q3/RTCW materials. */
qboolean R_IsCoDImplicitDecal( const char *shaderName, const image_t *image )
{
	const char *base;
	static const char *prefixes[] = { "decal@", "decal_clamp@", "decal_clampx@",
		"decal_clampy@", "decal_solid_clampy@", "decalclamp@" };
	int i, length;

	if ( !image || image->sourceGame != ASSET_GAME_COD || !shaderName ) {
		return qfalse;
	}
	base = strrchr( shaderName, '/' );
	base = base ? base + 1 : shaderName;
	for ( i = 0; i < ARRAY_LEN( prefixes ); i++ ) {
		length = strlen( prefixes[i] );
		if ( !Q_stricmpn( base, prefixes[i], length ) && base[length] ) return qtrue;
	}
	return qfalse;
}

/* CoD masked images omit shader definitions and rely on a material-name
 * convention for alpha testing.  Their background alpha can be nonzero
 * (barbed4pointd uses 51), so ordinary alpha blending leaves dark panels.
 * Match explicit families and the image actually read from CoD. Clamped
 * treelines use the same cutout with separate image addressing; blended
 * and autosprite materials require different handling. */
qboolean R_IsCoDImplicitMasked( const char *shaderName, const image_t *image )
{
	const char *base;
	static const char *prefixes[] = {
		"metal_fence@", "metal_fence_nonsolid@",
		"metal_masked@", "metal_masked_solid@", "wood_masked@",
		"cloth_masked@", "foliage_masked@", "glass_masked@",
		"foliage_clamp@", "foliage_clampy@"
	};
	int i, length;

	if ( !image || image->sourceGame != ASSET_GAME_COD || !shaderName ) {
		return qfalse;
	}
	base = strrchr( shaderName, '/' );
	base = base ? base + 1 : shaderName;
	for ( i = 0; i < ARRAY_LEN( prefixes ); i++ ) {
		length = strlen( prefixes[i] );
		if ( !Q_stricmpn( base, prefixes[i], length ) && base[length] ) {
			return qtrue;
		}
	}
	return qfalse;
}

/* CoD foliage model skins encode the empty card background in high alpha,
 * opposite to the world cutout images above. Keep this inverse mask limited
 * to the two observed skins/ families; explicit shaders still take precedence.
 * Leaf cards already contain oppositely wound faces, so do not change culling. */
qboolean R_IsCoDImplicitFoliageSkin( const char *shaderName, const image_t *image )
{
	static const char *prefixes[] = { "foliage_masked@", "foliage_detail@" };
	const char *base;
	int i, length;

	if ( !image || image->sourceGame != ASSET_GAME_COD || !shaderName ||
		Q_stricmpn( shaderName, "skins/", 6 ) ) return qfalse;
	base = shaderName + 6;
	for ( i = 0; i < ARRAY_LEN( prefixes ); i++ ) {
		length = strlen( prefixes[i] );
		if ( !Q_stricmpn( base, prefixes[i], length ) && base[length] &&
			!strchr( base + length, '/' ) ) return qtrue;
	}
	return qfalse;
}

/* Broken vehicle windows have separately wound inner/outer mesh surfaces.
 * Preserve their one-sided culling and use the image alpha on both families;
 * making both shells two-sided would blend near-coincident panes twice. */
qboolean R_IsCoDImplicitGlassBlend( const char *shaderName, const image_t *image )
{
	static const char *prefixes[] = { "glass_blend_out_broken@", "glass_blend_in_broken@" };
	const char *base;
	int i, length;

	if ( !image || image->sourceGame != ASSET_GAME_COD || !shaderName ) return qfalse;
	base = strrchr( shaderName, '/' );
	base = base ? base + 1 : shaderName;
	for ( i = 0; i < ARRAY_LEN( prefixes ); i++ ) {
		length = strlen( prefixes[i] );
		if ( !Q_stricmpn( base, prefixes[i], length ) && base[length] ) return qtrue;
	}
	return qfalse;
}

/* CoD's requires expressions select renderer implementations, not merely
 * advertised driver extensions.  The shared compatibility path implements
 * two ordinary texture bundles; the vendor programs/cube-map water do not
 * exist in either renderer.  Keep the authored low-capability alternatives. */
typedef struct {
	const char *text;
	char token[128];
	qboolean valid;
	int depth;
} codRequiresParser_t;

static void R_CoDRequiresNext( codRequiresParser_t *p )
{
	int n = 0;
	while ( *p->text && isspace( (unsigned char)*p->text ) ) p->text++;
	if ( strchr( "()!<>=&|", *p->text ) && *p->text ) {
		p->token[n++] = *p->text++;
		if ( *p->text && ( *p->text == '=' ||
			( p->token[0] == '&' && *p->text == '&' ) ||
			( p->token[0] == '|' && *p->text == '|' ) ) ) {
			p->token[n++] = *p->text++;
		}
	} else {
		while ( *p->text && !isspace( (unsigned char)*p->text ) &&
			!strchr( "()!<>=&|", *p->text ) ) {
			if ( n + 1 < sizeof( p->token ) ) p->token[n++] = *p->text;
			else p->valid = qfalse;
			p->text++;
		}
	}
	p->token[n] = '\0';
}

static double R_CoDRequiresOr( codRequiresParser_t *p );

static double R_CoDRequiresValue( codRequiresParser_t *p )
{
	double value = 0;
	char *end;
	if ( ++p->depth > 16 ) {
		p->valid = qfalse;
		p->depth--;
		return 0;
	}
	if ( !strcmp( p->token, "!" ) ) {
		R_CoDRequiresNext( p );
		value = !R_CoDRequiresValue( p );
	} else if ( !strcmp( p->token, "(" ) ) {
		R_CoDRequiresNext( p );
		value = R_CoDRequiresOr( p );
		if ( strcmp( p->token, ")" ) ) p->valid = qfalse;
		else R_CoDRequiresNext( p );
	} else {
		if ( !Q_stricmp( p->token, "GL_MAX_TEXTURE_UNITS_ARB" ) ) value = 2;
		else if ( !Q_stricmp( p->token, "cvar" ) ) {
			R_CoDRequiresNext( p );
			// CPU-gated advanced water is unavailable in this compatibility profile.
			if ( Q_stricmp( p->token, "sys_cpuMHz" ) ) p->valid = qfalse;
		} else if ( !Q_stricmp( p->token, "GL_NV_texture_shader" ) ||
			!Q_stricmp( p->token, "GL_NV_register_combiners" ) ||
			!Q_stricmp( p->token, "GL_ATI_fragment_shader" ) ||
			!Q_stricmp( p->token, "GL_ARB_texture_cube_map" ) ||
			!Q_stricmp( p->token, "GL_ARB_texture_env_combine" ) ||
			!Q_stricmp( p->token, "GL_ARB_texture_env_dot3" ) ||
			!Q_stricmp( p->token, "GL_ARB_texture_env_add" ) ) {
			value = 0;
		} else {
			value = strtod( p->token, &end );
			if ( !p->token[0] || *end ) p->valid = qfalse;
		}
		R_CoDRequiresNext( p );
	}
	p->depth--;
	return value;
}

static double R_CoDRequiresCompare( codRequiresParser_t *p )
{
	double left = R_CoDRequiresValue( p ), right;
	char op[3];
	if ( strcmp( p->token, "==" ) && strcmp( p->token, "!=" ) &&
		strcmp( p->token, "<" ) && strcmp( p->token, ">" ) &&
		strcmp( p->token, "<=" ) && strcmp( p->token, ">=" ) ) return left;
	Q_strncpyz( op, p->token, sizeof( op ) );
	R_CoDRequiresNext( p );
	right = R_CoDRequiresValue( p );
	if ( !strcmp( op, "==" ) ) return left == right;
	if ( !strcmp( op, "!=" ) ) return left != right;
	if ( !strcmp( op, "<=" ) ) return left <= right;
	if ( !strcmp( op, ">=" ) ) return left >= right;
	return op[0] == '<' ? left < right : left > right;
}

static double R_CoDRequiresAnd( codRequiresParser_t *p )
{
	double value = R_CoDRequiresCompare( p ), next;
	while ( !strcmp( p->token, "&&" ) ) {
		R_CoDRequiresNext( p );
		next = R_CoDRequiresCompare( p );
		value = value && next;
	}
	return value;
}

static double R_CoDRequiresOr( codRequiresParser_t *p )
{
	double value = R_CoDRequiresAnd( p ), next;
	while ( !strcmp( p->token, "||" ) ) {
		R_CoDRequiresNext( p );
		next = R_CoDRequiresAnd( p );
		value = value || next;
	}
	return value;
}

static qboolean R_CoDRequires( char **text )
{
	codRequiresParser_t p;
	char expression[1024], *token;
	int length = 0, tokenLength;
	double value;
	qboolean overflow = qfalse;
	while ( ( token = COM_ParseExt( text, qfalse ) )[0] ) {
		tokenLength = strlen( token );
		if ( length + tokenLength + 2 >= sizeof( expression ) ) overflow = qtrue;
		else {
			memcpy( expression + length, token, tokenLength );
			length += tokenLength;
			expression[length++] = ' ';
		}
	}
	expression[length] = '\0';
	memset( &p, 0, sizeof( p ) );
	p.text = expression;
	p.valid = !overflow;
	R_CoDRequiresNext( &p );
	value = R_CoDRequiresOr( &p );
	return p.valid && !p.token[0] && value != 0;
}

/* Probe the complete stage before registering images or consuming a stage
 * slot.  perlight belongs to CoD's separate dynamic-light rendering pass and
 * cannot be drawn unconditionally as an ordinary additive world stage. */
qboolean R_SkipUnsupportedCoDStage( char **text )
{
	char *scan = *text, *token;
	int depth = 1;
	qboolean skip = qfalse;
	while ( ( token = COM_ParseExt( &scan, qtrue ) )[0] ) {
		if ( !strcmp( token, "{" ) ) depth++;
		else if ( !strcmp( token, "}" ) ) {
			if ( --depth == 0 ) {
				if ( skip ) *text = scan;
				return skip;
			}
		} else if ( depth == 1 ) {
			if ( !Q_stricmp( token, "perlight" ) ) skip = qtrue;
			else if ( !Q_stricmp( token, "requires" ) ) {
				if ( !R_CoDRequires( &scan ) ) skip = qtrue;
			}
		}
	}
	// Let the normal parser report an unterminated stage.
	return qfalse;
}

/* The installed CoD wet-wall shaders use "constant r g b" without the
 * parentheses required by Q3's "const".  Keep the two grammars separate. */
qboolean R_ParseCoDConstantRgb( const char *shaderName, char **text, byte outColor[4] )
{
	byte color[3];
	char *token, *end;
	double value;
	int i;
	for ( i = 0; i < 3; i++ ) {
		token = COM_ParseExt( text, qfalse );
		value = strtod( token, &end );
		if ( !token[0] || *end || !( value >= -DBL_MAX && value <= DBL_MAX ) ) {
			ri.Printf( PRINT_WARNING, "WARNING: invalid rgbGen constant in shader '%s'\n", shaderName );
			return qfalse;
		}
		color[i] = value <= 0 ? 0 : ( value >= 1 ? 255 : (byte)( value * 255 ) );
	}
	memcpy( outColor, color, sizeof( color ) );
	return qtrue;
}

qboolean R_ParseCoDConstLighting( const char *shaderName, char **text,
	float identityLight, byte outColor[4] )
{
	vec3_t color;
	int i;
	if ( !R_ParseParenVec3( shaderName, text, color ) ) return qfalse;
	for ( i = 0; i < 3; i++ ) {
		float value = color[i] * identityLight * 255.0f;
		outColor[i] = !( value > 0 ) ? 0 : ( value >= 255 ? 255 : (byte)value );
	}
	return qtrue;
}

/* CoD terrain commonly declares its lightmap in the same alpha-blended
 * stage.  Recognize only the authored plain modulation bundle here; other
 * multi-texture effects retain the existing first-bundle fallback.  Consume
 * the whole tail even when unsupported, so no bundle tokens leak outward. */
qboolean R_ParseCoDLightmapBundle( char **text )
{
	char *token;
	qboolean lightmap = qfalse, valid = qtrue;
	int depth = 1;
	while ( ( token = COM_ParseExt( text, qtrue ) )[0] ) {
		if ( !strcmp( token, "{" ) ) {
			depth++;
			valid = qfalse;
		} else if ( !strcmp( token, "}" ) ) {
			if ( --depth == 0 ) return valid && lightmap;
		} else if ( depth == 1 && !Q_stricmp( token, "map" ) ) {
			token = COM_ParseExt( text, qfalse );
			if ( lightmap || Q_stricmp( token, "$lightmap" ) ) valid = qfalse;
			lightmap = qtrue;
		} else if ( depth == 1 && !Q_stricmp( token, "blendFunc" ) ) {
			token = COM_ParseExt( text, qfalse );
			if ( Q_stricmp( token, "filter" ) ) valid = qfalse;
		} else {
			valid = qfalse;
		}
	}
	return qfalse;
}

/*
 * Call of Duty stages may carry nested hardware blocks such as
 * "texEnvCombine { rgb = ... }" or "nvRegCombiners { ... }". Returns the
 * length of such a keyword ending at dst[outLen] (ignoring whitespace), or 0.
 */
static int R_CoDNestedStageBlockKeyword( const char *dst, int outLen )
{
	static const char *keywords[] = { "texEnvCombine", "nvRegCombiners", "atiFragmentShader", "nvTexShader" };
	int end = outLen, start;
	size_t i;

	while ( end > 0 && ( dst[end - 1] == ' ' || dst[end - 1] == '\t' || dst[end - 1] == '\r' || dst[end - 1] == '\n' ) ) {
		end--;
	}
	start = end;
	while ( start > 0 && ( isalnum( (unsigned char)dst[start - 1] ) || dst[start - 1] == '_' ) ) {
		start--;
	}
	for ( i = 0; i < ARRAY_LEN( keywords ); i++ ) {
		if ( (int)strlen( keywords[i] ) == end - start && !Q_stricmpn( dst + start, keywords[i], end - start ) ) {
			return outLen - start;
		}
	}
	return 0;
}

/*
 * Sanitize a single .shader source buffer while copying to dst:
 *   1. Valid Q3/RTCW shaders never nest braces deeper than 2 (shader { stage { } }).
 *      If '{' appears at depth 2 (e.g., RTCW pak0 scripts/common.shader:838 where
 *      "// tcMod rotate 360azz }" commented out a stage closing brace), insert "\n}\n"
 *      before '{' so both that shader and subsequent shaders in the file parse intact.
 *      Call of Duty nested hardware blocks (texEnvCombine { } etc.) are dropped instead.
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
				int keywordLen = R_CoDNestedStageBlockKeyword( dst, outLen );

				if ( keywordLen ) {
					int nested = 0;

					ri.Printf( PRINT_DEVELOPER,
						"Shader compat: %s line %d: dropping Call of Duty nested stage block\n",
						filename, line );
					outLen -= keywordLen;
					do {
						if ( p[0] == '/' && p[1] == '/' ) {
							while ( *p && *p != '\n' ) {
								p++;
							}
							continue;
						}
						if ( *p == '{' ) {
							nested++;
						} else if ( *p == '}' ) {
							nested--;
						} else if ( *p == '\n' ) {
							line++;
						}
						p++;
					} while ( *p && nested > 0 );
					dst[outLen++] = '\n';
					continue;
				}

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
	qboolean *noFog,
	rtcwFogVars_t *outFogVars,
	char *outSunShaderName,
	int outSunShaderNameSize )
{
	vec3_t parsedColor;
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
	// Call of Duty sky shaders name their sun settings file (scripts/<name>.sun)
	if ( !Q_stricmp( token, "sunfile" ) ) {
		SkipRestOfLine( text );
		return RTCW_SHDPARM_HANDLED;
	}
	if ( !Q_stricmp( token, "fogvars" ) ) {
		float fogVal;

		if ( !R_ParseParenVec3( shaderName, text, parsedColor ) ) {
			return RTCW_SHDPARM_INVALID;
		}
		arg = COM_ParseExt( text, qfalse );
		fogVal = arg[0] ? (float)atof( arg ) : 0.0f;
		if ( outFogVars && fogVal > 0.0f ) {
			VectorCopy( parsedColor, outFogVars->color );
			/*
			 * RTCW fogvars < 1.0 specifies GL_EXP density (1 - exp(-density * dist)),
			 * while >= 1.0 specifies linear far distance. Mapping GL_EXP density via
			 * depthForOpaque = 2.5 / density aligns Q3's sqrt(dist / d) fog table to
			 * 1 - exp(-1) = 0.632 at dist = 1 / density.
			 */
			outFogVars->depthForOpaque = ( fogVal >= 1.0f ) ? fogVal : ( 2.5f / fogVal );
			outFogVars->clearScreen = qtrue;
			outFogVars->active = qtrue;
		}
		SkipRestOfLine( text );
		return RTCW_SHDPARM_HANDLED;
	}
	if ( !Q_stricmp( token, "skyfogvars" ) ||
		 !Q_stricmp( token, "waterfogvars" ) ) {
		if ( !R_ParseParenVec3( shaderName, text, parsedColor ) ) {
			return RTCW_SHDPARM_INVALID;
		}
		COM_ParseExt( text, qfalse );
		SkipRestOfLine( text );
		return RTCW_SHDPARM_HANDLED;
	}
	if ( !Q_stricmp( token, "sunshader" ) ) {
		arg = COM_ParseExt( text, qfalse );
		if ( !arg[0] ) {
			ri.Printf( PRINT_WARNING, "WARNING: missing shader name for 'sunshader' in '%s'\n", shaderName );
			return RTCW_SHDPARM_HANDLED;
		}
		if ( outSunShaderName && outSunShaderNameSize > 0 ) {
			Q_strncpyz( outSunShaderName, arg, outSunShaderNameSize );
		}
		SkipRestOfLine( text );
		return RTCW_SHDPARM_HANDLED;
	}
	if ( !Q_stricmp( token, "lightgridmulamb" ) ||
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

	// Call of Duty: "requires <hardware/cvar condition>" selects alternative stages;
	// R_SkipUnsupportedCoDStage already selected the supported alternative
	if ( !Q_stricmp( token, "requires" ) ) {
		SkipRestOfLine( text );
		return RTCW_STGMAP_SKIP_STAGE_LINE;
	}
	// The renderer consumes this bundle with R_ParseCoDLightmapBundle.
	if ( !Q_stricmp( token, "nextbundle" ) ) {
		return RTCW_STGMAP_NEXT_BUNDLE;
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

const char *R_NormalizeRtcwRgbGenToken( const char *token )
{
	if ( !Q_stricmp( token, "diffuse" ) ) {
		return "lightingDiffuse";
	}
	if ( !Q_stricmp( token, "idenity" ) ) {
		return "identity";
	}
	if ( !Q_stricmp( token, "vertx" ) ) {
		return "vertex";
	}
	return token;
}

qboolean R_IsRtcwAdditiveBlendAlias( const char *token )
{
	return ( Q_stricmp( token, "gl_add" ) == 0 );
}

qboolean R_IsRtcwDepthFuncDisable( const char *token )
{
	return ( Q_stricmp( token, "disable" ) == 0 );
}

/* Keep the existing full-clamp bit while adding independent texture axes. */
int R_ImageClampAxes( imgFlags_t flags )
{
	if ( flags & IMGFLAG_CLAMPTOEDGE ) return 3;
	return ( flags & IMGFLAG_CLAMP_S ? 1 : 0 ) | ( flags & IMGFLAG_CLAMP_T ? 2 : 0 );
}

/* Only implicit shader requests infer addressing from these audited CoD
 * families. Resolve after the actual image origin is known; explicit shader
 * maps and similarly named Q3/RTCW images keep their requested addressing. */
imgFlags_t R_ResolveCoDImplicitImageFlags( const char *imageName, imgFlags_t flags, assetGame_t sourceGame )
{
	static const struct { const char *prefix; int axes; } families[] = {
		{ "decal_clamp@", 3 }, { "decalclamp@", 3 },
		{ "decal_clampx@", 1 }, { "decal_clampy@", 2 },
		{ "decal_solid_clampy@", 2 },
		{ "foliage_clamp@", 3 }, { "foliage_clampy@", 2 }
	};
	const char *base;
	int i, length;

	if ( !( flags & IMGFLAG_COD_IMPLICIT ) ) return flags;
	flags &= ~IMGFLAG_COD_IMPLICIT;
	if ( sourceGame != ASSET_GAME_COD || !imageName ) return flags;
	base = strrchr( imageName, '/' );
	base = base ? base + 1 : imageName;
	for ( i = 0; i < ARRAY_LEN( families ); i++ ) {
		length = strlen( families[i].prefix );
		if ( !Q_stricmpn( base, families[i].prefix, length ) && base[length] ) {
			if ( families[i].axes & 1 ) flags |= IMGFLAG_CLAMP_S;
			if ( families[i].axes & 2 ) flags |= IMGFLAG_CLAMP_T;
			break;
		}
	}
	return flags;
}

/* CoD's map modifier names the clamped axes; the other axis still repeats. */
imgFlags_t R_ParseCoDMapClampModifier( char **token, char **text )
{
	imgFlags_t flags;
	if ( !Q_stricmp( *token, "clamp" ) ) flags = IMGFLAG_CLAMPTOEDGE;
	else if ( !Q_stricmp( *token, "clampx" ) ) flags = IMGFLAG_CLAMP_S;
	else if ( !Q_stricmp( *token, "clampy" ) ) flags = IMGFLAG_CLAMP_T;
	else return IMGFLAG_NONE;
	*token = COM_ParseExt( text, qfalse );
	return flags;
}

void R_NormalizeShaderPath( const char *in, char *out, int outSize )
{
	int i;

	if ( outSize <= 0 ) {
		return;
	}
	if ( !in ) {
		out[0] = '\0';
		return;
	}
	for ( i = 0; in[i] && i < outSize - 1; i++ ) {
		out[i] = ( in[i] == '\\' ) ? '/' : in[i];
	}
	out[i] = '\0';
}

qboolean R_ResolveRtcwFallbackImagePath( const char *normalizedPath, char *outFallback, int outSize )
{
	const char *baseName;

	if ( !normalizedPath || !normalizedPath[0] || !outFallback || outSize <= 1 ) {
		return qfalse;
	}

	/*
	 * RTCW mp_pak0.pk3 overrides 'notebook1' with 'ui_mp/assets/notebook1.tga',
	 * while the shipped image in pak0.pk3 resides at 'ui/assets/notebook1.jpg'.
	 */
	if ( !Q_stricmpn( normalizedPath, "ui_mp/", 6 ) ) {
		Com_sprintf( outFallback, outSize, "ui/%s", normalizedPath + 6 );
		return qtrue;
	}

	/*
	 * RTCW secretdocs model references 'models\multiplayer\secretdocs\wood_m12.tga',
	 * whereas pak0.pk3 ships 'textures/wood/wood_m12.jpg'.
	 */
	if ( !Q_stricmpn( normalizedPath, "models/", 7 ) ) {
		baseName = COM_SkipPath( (char *)normalizedPath );
		if ( !Q_stricmpn( baseName, "wood_m12.", 9 ) || !Q_stricmp( baseName, "wood_m12" ) ) {
			Com_sprintf( outFallback, outSize, "textures/wood/%s", baseName );
			return qtrue;
		}
	}

	return qfalse;
}

static qboolean R_ShaderImageExistsInVfs( const char *rawImg )
{
	static const char *const exts[] = { ".tga", ".jpg", ".png", ".pcx", ".bmp" };
	char norm[MAX_QPATH];
	char candidate[MAX_QPATH];
	char noExt[MAX_QPATH];
	size_t e;

	if ( !rawImg || !rawImg[0] || rawImg[0] == '$' || rawImg[0] == '*' ) {
		return qtrue;
	}

	R_NormalizeShaderPath( rawImg, norm, sizeof( norm ) );
	if ( ri.FS_ReadFile( norm, NULL ) > 0 ) {
		return qtrue;
	}

	COM_StripExtension( norm, noExt, sizeof( noExt ) );
	for ( e = 0; e < ARRAY_LEN( exts ); e++ ) {
		Com_sprintf( candidate, sizeof( candidate ), "%s%s", noExt, exts[e] );
		if ( ri.FS_ReadFile( candidate, NULL ) > 0 ) {
			return qtrue;
		}
	}

	if ( R_ResolveRtcwFallbackImagePath( norm, candidate, sizeof( candidate ) ) ) {
		if ( ri.FS_ReadFile( candidate, NULL ) > 0 ) {
			return qtrue;
		}
		COM_StripExtension( candidate, noExt, sizeof( noExt ) );
		for ( e = 0; e < ARRAY_LEN( exts ); e++ ) {
			char fbExt[MAX_QPATH];
			Com_sprintf( fbExt, sizeof( fbExt ), "%s%s", noExt, exts[e] );
			if ( ri.FS_ReadFile( fbExt, NULL ) > 0 ) {
				return qtrue;
			}
		}
	}

	return qfalse;
}

static qboolean R_ShaderBodyHasMissingStageMap( const char *bodyStart )
{
	char *p = (char *)bodyStart;
	char *tok;
	int depth = 0;

	tok = COM_ParseExt( &p, qtrue );
	if ( strcmp( tok, "{" ) != 0 ) {
		return qtrue;
	}
	depth = 1;

	while ( depth > 0 ) {
		tok = COM_ParseExt( &p, qtrue );
		if ( !tok[0] ) {
			break;
		}
		if ( !strcmp( tok, "{" ) ) {
			depth++;
		} else if ( !strcmp( tok, "}" ) ) {
			depth--;
		} else if ( depth == 2 && ( !Q_stricmp( tok, "map" ) || !Q_stricmp( tok, "clampmap" ) ) ) {
			tok = COM_ParseExt( &p, qfalse );
			if ( tok[0] && !R_ShaderImageExistsInVfs( tok ) ) {
				return qtrue;
			}
		}
	}

	return qfalse;
}

char *R_SelectBestShaderDefinition( char **bucket, const char *shaderName )
{
	char *matches[8];
	int numMatches = 0;
	int i;

	if ( !bucket || !shaderName || !shaderName[0] ) {
		return NULL;
	}

	for ( i = 0; bucket[i] && numMatches < 8; i++ ) {
		char *p = bucket[i];
		char *token = COM_ParseExt( &p, qtrue );
		if ( !Q_stricmp( token, shaderName ) ) {
			matches[numMatches++] = p;
		}
	}

	if ( numMatches == 0 ) {
		return NULL;
	}
	if ( numMatches == 1 ) {
		return matches[0];
	}

	for ( i = 0; i < numMatches; i++ ) {
		if ( !R_ShaderBodyHasMissingStageMap( matches[i] ) ) {
			return matches[i];
		}
	}

	return matches[0];
}

int R_AppendCrossGameShaderAliases( char *dst, int dstSize )
{
	static const char rtcwBoltAlias[] =
		"\nlightningBoltRtcw\n"
		"{\n"
		"\tnopicmip\n"
		"\tcull disable\n"
		"\tnofog\n"
		"\tentityMergable\n"
		"\t{\n"
		"\t\tmap sprites/lightning.tga\n"
		"\t\tblendFunc GL_SRC_ALPHA GL_ONE\n"
		"\t\trgbGen vertex\n"
		"\t\talphaGen vertex\n"
		"\t}\n"
		"}\n";
	int len;

	if ( !dst || dstSize <= 1 ) {
		return 0;
	}
	if ( !R_ShaderImageExistsInVfs( "sprites/lightning.tga" ) ) {
		return 0;
	}

	len = (int)strlen( rtcwBoltAlias );
	if ( len + 1 > dstSize ) {
		return 0;
	}

	Com_Memcpy( dst, rtcwBoltAlias, len + 1 );
	return len;
}
