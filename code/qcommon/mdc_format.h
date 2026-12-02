/*
===========================================================================
Copyright (C) 1999-2010 id Software LLC, a ZeniMax Media company.

This file is part of Quake III Arena / Return to Castle Wolfenstein GPL Source Code.

Return to Castle Wolfenstein compressed mesh (.mdc / IDPC v2) on-disk format.
===========================================================================
*/
#ifndef MDC_FORMAT_H
#define MDC_FORMAT_H

#include "q_shared.h"

#define MDC_IDENT           ( ( 'C' << 24 ) + ( 'P' << 16 ) + ( 'D' << 8 ) + 'I' )
#define MDC_VERSION         2

#define MDC_TAG_ANGLE_SCALE ( 360.0f / 32700.0f )
#define MDC_DIST_SCALE      0.05f
#define MDC_BITS_PER_AXIS   8
#define MDC_MAX_OFS         127.0f
#define NUMMDCVERTEXNORMALS 256

typedef struct {
	unsigned int ofsVec;    // bits 0..23: XYZ delta from base frame; bits 24..31: anorms256 index
} mdcXyzCompressed_t;

typedef struct {
	char name[MAX_QPATH];
} mdcTagName_t;

typedef struct {
	short xyz[3];
	short angles[3];
} mdcTag_t;

typedef struct {
	int ident;

	char name[MAX_QPATH];

	int flags;
	int numCompFrames;
	int numBaseFrames;

	int numShaders;
	int numVerts;

	int numTriangles;
	int ofsTriangles;

	int ofsShaders;
	int ofsSt;
	int ofsXyzNormals;          // numVerts * numBaseFrames (md3XyzNormal_t)
	int ofsXyzCompressed;       // numVerts * numCompFrames (mdcXyzCompressed_t)

	int ofsFrameBaseFrames;     // numFrames (short)
	int ofsFrameCompFrames;     // numFrames (short, -1 if baseFrame)

	int ofsEnd;
} mdcSurface_t;

typedef struct {
	int ident;
	int version;

	char name[MAX_QPATH];

	int flags;

	int numFrames;
	int numTags;
	int numSurfaces;

	int numSkins;

	int ofsFrames;              // numFrames (md3Frame_t)
	int ofsTagNames;            // numTags (mdcTagName_t)
	int ofsTags;                // numFrames * numTags (mdcTag_t)
	int ofsSurfaces;            // numSurfaces (mdcSurface_t)

	int ofsEnd;
} mdcHeader_t;

#endif /* MDC_FORMAT_H */
