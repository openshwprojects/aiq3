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
/*
===========================================================================
Call of Duty (2003) IBSP v59 map format.

The CoD1 layout was cross-checked against the Qio engine's
bspFileFormat.h / rf_bsp.cpp / bspPhysicsDataLoader.cpp and verified
on every map shipped in the retail Main/pak*.pk3 files.

Instead of teaching every consumer about the new format, the map is
translated in memory into an equivalent Quake III v46 lump layout
(the header keeps version BSP_VERSION_COD1 so loaders can apply the
few remaining differences, such as 512x512 lightmap pages).
===========================================================================
*/

#ifndef __BSP_COD1_H__
#define __BSP_COD1_H__

#include "q_shared.h"
#include "qfiles.h"

#define COD1_LUMP_SHADERS			0	// dshader_t (72 bytes)
#define COD1_LUMP_LIGHTMAPS			1	// 512x512 RGB pages
#define COD1_LUMP_PLANES			2	// dplane_t
#define COD1_LUMP_BRUSHSIDES		3	// cod1BrushSide_t, 6 axial + extra per brush
#define COD1_LUMP_BRUSHES			4	// cod1Brush_t
#define COD1_LUMP_TRIANGLESOUPS		6	// cod1TriangleSoup_t (draw surfaces)
#define COD1_LUMP_DRAWVERTS			7	// drawVert_t (identical to Q3)
#define COD1_LUMP_DRAWINDEXES		8	// unsigned short, relative to firstVert
#define COD1_LUMP_NODES				20	// dnode_t (identical to Q3)
#define COD1_LUMP_LEAFS				21	// cod1Leaf_t
#define COD1_LUMP_LEAFBRUSHES		22	// int
#define COD1_LUMP_LEAFCOLLISIONS	23	// int, indexes COD1_LUMP_COLLISIONPATCHES
#define COD1_LUMP_COLLISIONPATCHES	24	// cod1CollisionPatch_t
#define COD1_LUMP_COLLISIONVERTS	25	// vec3_t
#define COD1_LUMP_COLLISIONINDEXES	26	// unsigned short, relative to firstVert
#define COD1_LUMP_MODELS			27	// cod1Model_t
#define COD1_LUMP_VISIBILITY		28	// Q3 cluster PVS (numClusters, clusterBytes, data)
#define COD1_LUMP_ENTITIES			29	// text
#define COD1_HEADER_LUMPS			33

#define COD1_LIGHTMAP_SIZE			512

typedef struct {
	int			filelen;	// CoD1 swaps the Q3 lump_t field order
	int			fileofs;
} cod1Lump_t;

typedef struct {
	int			ident;
	int			version;
	cod1Lump_t	lumps[COD1_HEADER_LUMPS];
} cod1Header_t;

typedef struct {
	short		numSides;
	short		shaderNum;
} cod1Brush_t;

// the first six sides of every brush are axial and store a raw
// coordinate (-x, +x, -y, +y, -z, +z order), the rest store a plane index
typedef struct {
	union {
		float	axialDist;
		int		planeNum;
	} u;
	int			shaderNum;
} cod1BrushSide_t;

typedef struct {
	unsigned short	shaderNum;
	short			lightmapNum;	// -1 = no lightmap
	int				firstVert;
	unsigned short	numVerts;
	unsigned short	numIndexes;
	int				firstIndex;
} cod1TriangleSoup_t;

typedef struct {
	int			cluster;
	int			area;
	int			firstLeafCollision;
	int			numLeafCollisions;
	int			firstLeafBrush;
	int			numLeafBrushes;
	int			cellNum;
	int			unused[2];
} cod1Leaf_t;

#define COD1_COLLISION_GRID			0	// bezier control grid
#define COD1_COLLISION_TRIANGLES	1	// indexed triangle soup

typedef struct {
	unsigned short	shaderNum;
	unsigned short	type;
	union {
		struct {
			unsigned short	width;
			unsigned short	height;
			int				flags;
			int				firstVert;
		} grid;
		struct {
			unsigned short	numVerts;
			unsigned short	numIndexes;
			int				firstVert;
			int				firstIndex;
		} triangles;
	} u;
} cod1CollisionPatch_t;

typedef struct {
	float		mins[3], maxs[3];
	int			firstSurface, numSurfaces;
	int			firstLeafCollision, numLeafCollisions;
	int			firstBrush, numBrushes;
} cod1Model_t;

typedef enum {
	COD1BSP_FOR_COLLISION,	// surfaces = collision grids/triangles, leafsurfaces = CoD collision refs
	COD1BSP_FOR_RENDERING	// surfaces = draw triangle soups, leafsurfaces derived from the BSP tree
} cod1BspPurpose_t;

typedef void *( *cod1BspAlloc_t )( int size );

qboolean	CoD1Bsp_IsHeader( const void *data, int length );

// returns a newly allocated Quake III style IBSP buffer (version stays BSP_VERSION_COD1)
// or NULL with an explanation in error
void		*CoD1Bsp_ConvertToQ3( const void *data, int length, cod1BspPurpose_t purpose,
				cod1BspAlloc_t allocFn, int *outLength, char *error, int errorSize );

#endif
