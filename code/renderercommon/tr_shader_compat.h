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
#ifndef TR_SHADER_COMPAT_H
#define TR_SHADER_COMPAT_H

#include "tr_common.h"

typedef enum {
	RTCW_SHDPARM_UNHANDLED = 0,
	RTCW_SHDPARM_HANDLED,
	RTCW_SHDPARM_SKY_ALIAS,
	RTCW_SHDPARM_INVALID
} rtcwShaderParmResult_t;

typedef enum {
	RTCW_STGMAP_UNCHANGED = 0,
	RTCW_STGMAP_USE_MAP,
	RTCW_STGMAP_USE_ANIMMAP,
	RTCW_STGMAP_SKIP_STAGE_LINE
} rtcwStageMapResult_t;

int R_SanitizeShaderText( const char *filename, const char *src, char *dst, int dstSize );

qboolean R_ParseRtcwSurfaceParm( const char *token, int *surfaceFlags, int *contentFlags );

rtcwShaderParmResult_t R_ParseRtcwGeneralShaderParm(
	const char *shaderName,
	const char *token,
	char **text,
	qboolean *noMipMaps,
	qboolean *noPicMip,
	qboolean *noFog );

rtcwStageMapResult_t R_ClassifyRtcwStageMapToken(
	const char *token,
	char **text,
	qboolean textureCompressionActive );

qboolean R_ParseRtcwAlphaGenNormalZFade(
	char **text,
	byte *outAlphaByte,
	float outZFadeBounds[2] );

#endif
