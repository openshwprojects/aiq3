/*
===========================================================================
Copyright (C) 1999-2010 id Software LLC, a ZeniMax Media company.

Shared RTCW .mds (MDSW v4) skeletal model loader, compressed bone hierarchy
interpolation, LOD collapse, vertex skinning, and tag lookup used by both
renderergl1 and renderergl2.
===========================================================================
*/
#ifndef TR_MDS_H
#define TR_MDS_H

#include "../qcommon/q_shared.h"
#include "../qcommon/qfiles.h"
#include "tr_types.h"

typedef int (*mdsShaderLookupFn_t)( const char *shaderName );

int R_MdsFrameStride( int numBones );
const mdsFrame_t *R_MdsGetFrame( const mdsHeader_t *header, int frameIndex );

mdsHeader_t *R_MdsLoadHeader( const void *buffer, int filesize, const char *modName,
	int surfaceIdent, mdsShaderLookupFn_t findShaderIndex );

float R_MdsCalcLod( const refEntity_t *refent, const vec3_t origin, float radius,
	float modelBias, float modelScale,
	const vec3_t viewOrigin, const vec3_t viewForward, const float projMatrix[16],
	float lodScaleCvar, float lodBiasCvar );

void R_MdsCalcBones( const mdsHeader_t *header, const refEntity_t *refent,
	const int *boneList, int numBones );

int R_MdsTessellateSurface( const mdsSurface_t *surface, const refEntity_t *refent,
	float lodScale, int maxTessVerts, int maxTessIndexes,
	int baseVertex, int baseIndex,
	unsigned int *tessIndexes, int *ioNumIndexes,
	float *outXyzStride4, float *outNormalsStride4,
	float *outTexCoords, int texCoordStrideFloats );

int R_MdsGetBoneTag( orientation_t *outTag, const mdsHeader_t *mds,
	int startTagIndex, const refEntity_t *refent, const char *tagName );

int R_MdsLerpTagSimple( orientation_t *outTag, const mdsHeader_t *mds,
	int startFrame, int endFrame, float frac, const char *tagName );

#endif
