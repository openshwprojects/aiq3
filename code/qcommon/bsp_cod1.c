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
// bsp_cod1.c -- in-memory translation of Call of Duty IBSP v59 maps into the
// Quake III lump layout, shared by the collision model and both renderers

#include "bsp_cod1.h"
#include "surfaceflags.h"

typedef struct {
	const byte					*base;
	int							length;

	const dshader_t				*shaders;		int numShaders;
	const byte					*lightmaps;		int lightmapBytes;
	const dplane_t				*planes;		int numPlanes;
	const cod1BrushSide_t		*sides;			int numSides;
	const cod1Brush_t			*brushes;		int numBrushes;
	const cod1TriangleSoup_t	*soups;			int numSoups;
	const drawVert_t			*verts;			int numVerts;
	const unsigned short		*indexes;		int numIndexes;
	const dnode_t				*nodes;			int numNodes;
	const cod1Leaf_t			*leafs;			int numLeafs;
	const int					*leafBrushes;	int numLeafBrushes;
	const int					*leafCollisions;	int numLeafCollisions;
	const cod1CollisionPatch_t	*collisions;	int numCollisions;
	const float					*collisionVerts;	int numCollisionVerts;
	const unsigned short		*collisionIndexes;	int numCollisionIndexes;
	const cod1Model_t			*models;		int numModels;
	const byte					*visibility;	int visibilityBytes;
	const char					*entities;		int entityBytes;

	char						*error;
	int							errorSize;
} cod1BspSource_t;

// CoD stores many counts and indexes as unsigned 16 bit values
#define COD1_U16( x )	( (int)(unsigned short)LittleShort( (short)( x ) ) )

/*
=================
CoD1Bsp_IsHeader
=================
*/
qboolean CoD1Bsp_IsHeader( const void *data, int length ) {
	const int *header = (const int *)data;

	if ( !data || length < (int)sizeof( cod1Header_t ) ) {
		return qfalse;
	}
	return ( LittleLong( header[0] ) == BSP_IDENT && LittleLong( header[1] ) == BSP_VERSION_COD1 ) ? qtrue : qfalse;
}

/*
=================
CoD1Bsp_Lump

Validates a lump and returns its data and element count.
=================
*/
static qboolean CoD1Bsp_Lump( cod1BspSource_t *src, int lumpNum, int elementSize, const void **data, int *count ) {
	const cod1Header_t *header = (const cod1Header_t *)src->base;
	int ofs = LittleLong( header->lumps[lumpNum].fileofs );
	int len = LittleLong( header->lumps[lumpNum].filelen );

	if ( ofs < 0 || len < 0 || ofs > src->length || len > src->length - ofs ) {
		Com_sprintf( src->error, src->errorSize, "lump %i is outside the file", lumpNum );
		return qfalse;
	}
	if ( elementSize > 1 && ( len % elementSize ) ) {
		Com_sprintf( src->error, src->errorSize, "lump %i has funny size %i (element size %i)", lumpNum, len, elementSize );
		return qfalse;
	}
	*data = src->base + ofs;
	*count = len / elementSize;
	return qtrue;
}

/*
=================
CoD1Bsp_ContentsToQ3

Keeps only the content bits whose meaning matches between the games
(CoD reuses several Q3 bits, e.g. 0x10 is glass rather than slime).
=================
*/
static int CoD1Bsp_ContentsToQ3( int contents ) {
	return contents & ( CONTENTS_SOLID | CONTENTS_WATER | CONTENTS_CLIPSHOT | CONTENTS_PLAYERCLIP |
		CONTENTS_MONSTERCLIP | CONTENTS_DETAIL | CONTENTS_STRUCTURAL | CONTENTS_TRANSLUCENT |
		CONTENTS_TRIGGER | CONTENTS_NODROP );
}

/*
=================
CoD1Bsp_SurfaceFlagsToQ3

CoD stores the material type (wood, brick, ...) in the high bits.
=================
*/
static int CoD1Bsp_SurfaceFlagsToQ3( int surfaceFlags ) {
	return surfaceFlags & ( SURF_NODAMAGE | SURF_SLICK | SURF_SKY | SURF_LADDER | SURF_NOIMPACT |
		SURF_NOMARKS | SURF_NODRAW | SURF_NONSOLID );
}

/*
=================
CoD1Bsp_ParseSource
=================
*/
static qboolean CoD1Bsp_ParseSource( cod1BspSource_t *src ) {
	const void *p;

#define COD1_LUMP( num, size, field, countField ) \
	if ( !CoD1Bsp_Lump( src, num, size, &p, &src->countField ) ) { return qfalse; } \
	src->field = p;

	COD1_LUMP( COD1_LUMP_SHADERS, sizeof( dshader_t ), shaders, numShaders );
	COD1_LUMP( COD1_LUMP_LIGHTMAPS, 1, lightmaps, lightmapBytes );
	COD1_LUMP( COD1_LUMP_PLANES, sizeof( dplane_t ), planes, numPlanes );
	COD1_LUMP( COD1_LUMP_BRUSHSIDES, sizeof( cod1BrushSide_t ), sides, numSides );
	COD1_LUMP( COD1_LUMP_BRUSHES, sizeof( cod1Brush_t ), brushes, numBrushes );
	COD1_LUMP( COD1_LUMP_TRIANGLESOUPS, sizeof( cod1TriangleSoup_t ), soups, numSoups );
	COD1_LUMP( COD1_LUMP_DRAWVERTS, sizeof( drawVert_t ), verts, numVerts );
	COD1_LUMP( COD1_LUMP_DRAWINDEXES, sizeof( unsigned short ), indexes, numIndexes );
	COD1_LUMP( COD1_LUMP_NODES, sizeof( dnode_t ), nodes, numNodes );
	COD1_LUMP( COD1_LUMP_LEAFS, sizeof( cod1Leaf_t ), leafs, numLeafs );
	COD1_LUMP( COD1_LUMP_LEAFBRUSHES, sizeof( int ), leafBrushes, numLeafBrushes );
	COD1_LUMP( COD1_LUMP_LEAFCOLLISIONS, sizeof( int ), leafCollisions, numLeafCollisions );
	COD1_LUMP( COD1_LUMP_COLLISIONPATCHES, sizeof( cod1CollisionPatch_t ), collisions, numCollisions );
	COD1_LUMP( COD1_LUMP_COLLISIONVERTS, sizeof( vec3_t ), collisionVerts, numCollisionVerts );
	COD1_LUMP( COD1_LUMP_COLLISIONINDEXES, sizeof( unsigned short ), collisionIndexes, numCollisionIndexes );
	COD1_LUMP( COD1_LUMP_MODELS, sizeof( cod1Model_t ), models, numModels );
	COD1_LUMP( COD1_LUMP_VISIBILITY, 1, visibility, visibilityBytes );
	COD1_LUMP( COD1_LUMP_ENTITIES, 1, entities, entityBytes );

#undef COD1_LUMP

	if ( src->numModels < 1 || src->numNodes < 1 || src->numLeafs < 1 || src->numShaders < 1 ) {
		Com_sprintf( src->error, src->errorSize, "map has no models, nodes, leafs or shaders" );
		return qfalse;
	}
	return qtrue;
}

/*
=================
CoD1Bsp_LeafBounds_r

CoD1 leafs carry no bounds, so inherit the bounds of the parent node
(conservative, only used for renderer frustum culling).
=================
*/
static void CoD1Bsp_LeafBounds_r( const cod1BspSource_t *src, int nodeNum, dleaf_t *outLeafs, int depth ) {
	const dnode_t *node;
	int i, j;

	if ( nodeNum < 0 || nodeNum >= src->numNodes || depth > 1024 ) {
		return;
	}
	node = &src->nodes[nodeNum];
	for ( i = 0; i < 2; i++ ) {
		int child = LittleLong( node->children[i] );
		if ( child >= 0 ) {
			CoD1Bsp_LeafBounds_r( src, child, outLeafs, depth + 1 );
		} else if ( -1 - child < src->numLeafs ) {
			dleaf_t *leaf = &outLeafs[-1 - child];
			for ( j = 0; j < 3; j++ ) {
				int mins = LittleLong( node->mins[j] );
				int maxs = LittleLong( node->maxs[j] );
				if ( leaf->mins[j] > leaf->maxs[j] ) {
					leaf->mins[j] = mins;
					leaf->maxs[j] = maxs;
				} else {
					leaf->mins[j] = MIN( leaf->mins[j], mins );
					leaf->maxs[j] = MAX( leaf->maxs[j], maxs );
				}
			}
		}
	}
}

typedef enum {
	LEAFSURF_COUNT_TOTAL,
	LEAFSURF_COUNT_PER_LEAF,
	LEAFSURF_FILL
} cod1LeafSurfacePass_t;

typedef struct {
	const cod1BspSource_t	*src;
	cod1LeafSurfacePass_t	pass;
	dleaf_t					*leafs;
	int						*leafSurfaces;
	int						total;
	int						surfaceNum;
} cod1LeafSurfaceWork_t;

/*
=================
CoD1Bsp_SurfaceBoxLeafs_r

CoD1 has no leaf -> draw surface lists (it renders through cells and
portals), so derive them by sinking every world surface's bounds into
the BSP tree; this lets the Q3 renderers keep their PVS culling.
=================
*/
static void CoD1Bsp_SurfaceBoxLeafs_r( cod1LeafSurfaceWork_t *work, int nodeNum, const vec3_t mins, const vec3_t maxs ) {
	const cod1BspSource_t *src = work->src;

	while ( nodeNum >= 0 ) {
		const dnode_t *node;
		const dplane_t *plane;
		float dFront, dBack;
		int planeNum, j;

		if ( nodeNum >= src->numNodes ) {
			return;
		}
		node = &src->nodes[nodeNum];
		planeNum = LittleLong( node->planeNum );
		if ( planeNum < 0 || planeNum >= src->numPlanes ) {
			return;
		}
		plane = &src->planes[planeNum];

		dFront = dBack = -LittleFloat( plane->dist );
		for ( j = 0; j < 3; j++ ) {
			float n = LittleFloat( plane->normal[j] );
			if ( n >= 0 ) {
				dFront += n * maxs[j];
				dBack += n * mins[j];
			} else {
				dFront += n * mins[j];
				dBack += n * maxs[j];
			}
		}

		if ( dBack >= 0 ) {
			nodeNum = LittleLong( node->children[0] );
		} else if ( dFront < 0 ) {
			nodeNum = LittleLong( node->children[1] );
		} else {
			CoD1Bsp_SurfaceBoxLeafs_r( work, LittleLong( node->children[0] ), mins, maxs );
			nodeNum = LittleLong( node->children[1] );
		}
	}

	{
		int leafNum = -1 - nodeNum;
		if ( leafNum < 0 || leafNum >= src->numLeafs || LittleLong( src->leafs[leafNum].cluster ) < 0 ) {
			return;
		}
		switch ( work->pass ) {
		case LEAFSURF_COUNT_TOTAL:
			work->total++;
			break;
		case LEAFSURF_COUNT_PER_LEAF:
			work->leafs[leafNum].numLeafSurfaces++;
			break;
		case LEAFSURF_FILL:
			work->leafSurfaces[work->leafs[leafNum].firstLeafSurface + work->leafs[leafNum].numLeafSurfaces++] = work->surfaceNum;
			break;
		}
	}
}

/*
===============================================================================

RENDER SURFACE SPLITTING

CoD draw surfaces batch up to 64k vertices, while the Q3 tessellators accept
fewer than SHADER_MAX_VERTEXES per surface, so large soups are split into
several surfaces with their own compact vertex ranges.

===============================================================================
*/

#define COD1_CHUNK_MAX_VERTS	( SHADER_MAX_VERTEXES - 100 )
#define COD1_CHUNK_MAX_INDEXES	( SHADER_MAX_INDEXES - 600 )

typedef struct {
	// output arrays, all NULL while only counting
	dsurface_t				*surfaces;
	drawVert_t				*verts;
	int						*indexes;

	// running cursors / totals
	int						numSurfaces;
	int						numVerts;
	int						numIndexes;

	// optional leaf surface pass run on every emitted chunk
	cod1LeafSurfaceWork_t	*work;
} cod1RenderEmit_t;

static int	s_soupVertStamp[65536];
static int	s_soupVertRemap[65536];
static int	s_soupVertGeneration;

static void CoD1Bsp_NextVertGeneration( void ) {
	if ( ++s_soupVertGeneration <= 0 ) {
		Com_Memset( s_soupVertStamp, 0, sizeof( s_soupVertStamp ) );
		s_soupVertGeneration = 1;
	}
}

/*
=================
CoD1Bsp_CloseChunk
=================
*/
static void CoD1Bsp_CloseChunk( const cod1BspSource_t *src, const cod1TriangleSoup_t *soup, cod1RenderEmit_t *emit,
	int firstIndex, int numVerts, int numIndexes, vec3_t mins, vec3_t maxs ) {
	if ( emit->surfaces ) {
		dsurface_t *surf = &emit->surfaces[emit->numSurfaces];
		int shaderNum = COD1_U16( soup->shaderNum );

		surf->shaderNum = LittleLong( ( shaderNum < src->numShaders ) ? shaderNum : 0 );
		surf->fogNum = LittleLong( -1 );
		surf->lightmapNum = LittleLong( (int)LittleShort( soup->lightmapNum ) );
		surf->surfaceType = LittleLong( MST_TRIANGLE_SOUP );
		surf->firstVert = LittleLong( emit->numVerts );
		surf->numVerts = LittleLong( numVerts );
		surf->firstIndex = LittleLong( firstIndex );
		surf->numIndexes = LittleLong( numIndexes );
	}
	if ( emit->work && numIndexes > 0 ) {
		int j;
		for ( j = 0; j < 3; j++ ) {
			mins[j] -= 1.0f;
			maxs[j] += 1.0f;
		}
		emit->work->surfaceNum = emit->numSurfaces;
		CoD1Bsp_SurfaceBoxLeafs_r( emit->work, 0, mins, maxs );
	}
	emit->numSurfaces++;
	emit->numVerts += numVerts;
}

/*
=================
CoD1Bsp_SplitSoup

Emits one or more Q3 triangle soups for a CoD draw surface.
Broken surfaces become a single empty soup because the renderers reject MST_BAD.
=================
*/
static void CoD1Bsp_SplitSoup( const cod1BspSource_t *src, int soupNum, cod1RenderEmit_t *emit ) {
	const cod1TriangleSoup_t *soup = &src->soups[soupNum];
	int firstVert = LittleLong( soup->firstVert );
	int numVerts = COD1_U16( soup->numVerts );
	int firstIndex = LittleLong( soup->firstIndex );
	int numIndexes = COD1_U16( soup->numIndexes );
	int chunkFirstIndex, chunkVerts, chunkIndexes;
	int i, k;
	vec3_t mins, maxs;

	numIndexes -= numIndexes % 3;
	ClearBounds( mins, maxs );

	if ( firstVert < 0 || firstIndex < 0 || numIndexes < 3 ||
		firstVert + numVerts > src->numVerts || firstIndex + numIndexes > src->numIndexes ) {
		CoD1Bsp_CloseChunk( src, soup, emit, emit->numIndexes, 0, 0, mins, maxs );
		return;
	}

	CoD1Bsp_NextVertGeneration();
	chunkFirstIndex = emit->numIndexes;
	chunkVerts = chunkIndexes = 0;

	for ( i = 0; i < numIndexes; i += 3 ) {
		int tri[3], newVerts = 0;

		for ( k = 0; k < 3; k++ ) {
			tri[k] = COD1_U16( src->indexes[firstIndex + i + k] );
			if ( tri[k] >= numVerts ) {
				break;
			}
			if ( s_soupVertStamp[tri[k]] != s_soupVertGeneration ) {
				newVerts++;
			}
		}
		if ( k < 3 ) {
			continue;	// bad index, drop the triangle
		}

		if ( chunkVerts + newVerts > COD1_CHUNK_MAX_VERTS || chunkIndexes + 3 > COD1_CHUNK_MAX_INDEXES ) {
			CoD1Bsp_CloseChunk( src, soup, emit, chunkFirstIndex, chunkVerts, chunkIndexes, mins, maxs );
			CoD1Bsp_NextVertGeneration();
			ClearBounds( mins, maxs );
			chunkFirstIndex = emit->numIndexes;
			chunkVerts = chunkIndexes = 0;
		}

		for ( k = 0; k < 3; k++ ) {
			int v = tri[k];
			if ( s_soupVertStamp[v] != s_soupVertGeneration ) {
				const drawVert_t *in = &src->verts[firstVert + v];
				vec3_t xyz;

				s_soupVertStamp[v] = s_soupVertGeneration;
				s_soupVertRemap[v] = chunkVerts;
				if ( emit->verts ) {
					emit->verts[emit->numVerts + chunkVerts] = *in;
				}
				xyz[0] = LittleFloat( in->xyz[0] );
				xyz[1] = LittleFloat( in->xyz[1] );
				xyz[2] = LittleFloat( in->xyz[2] );
				AddPointToBounds( xyz, mins, maxs );
				chunkVerts++;
			}
			if ( emit->indexes ) {
				emit->indexes[emit->numIndexes] = LittleLong( s_soupVertRemap[v] );
			}
			emit->numIndexes++;
			chunkIndexes++;
		}
	}

	CoD1Bsp_CloseChunk( src, soup, emit, chunkFirstIndex, chunkVerts, chunkIndexes, mins, maxs );
}

/*
=================
CoD1Bsp_EmitRenderSurfaces

Splits every draw surface; world model chunks also run the leaf surface pass.
Fills render model surface ranges when outModels is given.
=================
*/
static void CoD1Bsp_EmitRenderSurfaces( const cod1BspSource_t *src, cod1RenderEmit_t *emit,
	cod1LeafSurfaceWork_t *work, dmodel_t *outModels ) {
	int worldFirst = LittleLong( src->models[0].firstSurface );
	int worldEnd = worldFirst + LittleLong( src->models[0].numSurfaces );
	int i, m;

	for ( i = 0; i <= src->numSoups; i++ ) {
		if ( outModels ) {
			for ( m = 0; m < src->numModels; m++ ) {
				int first = LittleLong( src->models[m].firstSurface );
				int count = LittleLong( src->models[m].numSurfaces );
				if ( i == first ) {
					outModels[m].firstSurface = emit->numSurfaces;
				}
				if ( i == first + count ) {
					outModels[m].numSurfaces = emit->numSurfaces - outModels[m].firstSurface;
				}
			}
		}
		if ( i == src->numSoups ) {
			break;
		}
		emit->work = ( work && i >= worldFirst && i < worldEnd ) ? work : NULL;
		CoD1Bsp_SplitSoup( src, i, emit );
	}
	emit->work = NULL;
}

/*
=================
CoD1Bsp_ConvertToQ3
=================
*/
void *CoD1Bsp_ConvertToQ3( const void *data, int length, cod1BspPurpose_t purpose,
	cod1BspAlloc_t allocFn, int *outLength, char *error, int errorSize ) {
	cod1BspSource_t src;
	cod1LeafSurfaceWork_t work;
	int lumpSizes[HEADER_LUMPS];
	int numOutPlanes, numOutSurfaces, numOutVerts, numOutIndexes, numOutLeafSurfaces;
	int i, j, total, ofs, side;
	byte *out;
	dheader_t *header;
	char dummyError[8];

	if ( !error || errorSize <= 0 ) {
		error = dummyError;
		errorSize = sizeof( dummyError );
	}
	error[0] = '\0';
	*outLength = 0;

	if ( !CoD1Bsp_IsHeader( data, length ) ) {
		Com_sprintf( error, errorSize, "not a Call of Duty IBSP v%i file", BSP_VERSION_COD1 );
		return NULL;
	}

	Com_Memset( &src, 0, sizeof( src ) );
	src.base = (const byte *)data;
	src.length = length;
	src.error = error;
	src.errorSize = errorSize;
	if ( !CoD1Bsp_ParseSource( &src ) ) {
		return NULL;
	}

	// brush sides must cover exactly the brush side counts and reference valid planes
	for ( i = 0, total = 0; i < src.numBrushes; i++ ) {
		int numSides = LittleShort( src.brushes[i].numSides );
		if ( numSides < 6 ) {
			Com_sprintf( error, errorSize, "brush %i has only %i sides", i, numSides );
			return NULL;
		}
		if ( total + numSides > src.numSides ) {
			Com_sprintf( error, errorSize, "brushes reference more than the %i sides in the lump", src.numSides );
			return NULL;
		}
		for ( j = 6; j < numSides; j++ ) {
			int planeNum = LittleLong( src.sides[total + j].u.planeNum );
			if ( planeNum < 0 || planeNum >= src.numPlanes ) {
				Com_sprintf( error, errorSize, "brush %i side %i has bad plane %i", i, j, planeNum );
				return NULL;
			}
		}
		total += numSides;
	}

	// size the translated lumps
	Com_Memset( lumpSizes, 0, sizeof( lumpSizes ) );
	Com_Memset( &work, 0, sizeof( work ) );
	work.src = &src;

	if ( purpose == COD1BSP_FOR_COLLISION ) {
		numOutPlanes = src.numPlanes + src.numBrushes * 6;	// synthesized axial planes
		numOutSurfaces = src.numCollisions;
		// CoD inline models reference an arbitrary list of collision surfaces.
		// Q3 models require a contiguous range, so append surface records for
		// those references while retaining the world's original surface indexes.
		for ( i = 1; i < src.numModels; i++ ) {
			int first = LittleLong( src.models[i].firstLeafCollision );
			int count = LittleLong( src.models[i].numLeafCollisions );
			if ( first < 0 || count < 0 || count > src.numLeafCollisions ||
				first > src.numLeafCollisions - count ||
				count > 0x7fffffff / (int)sizeof( dsurface_t ) - numOutSurfaces ) {
				Com_sprintf( error, errorSize, "model %i has invalid collision references", i );
				return NULL;
			}
			for ( j = 0; j < count; j++ ) {
				int collision = LittleLong( src.leafCollisions[first + j] );
				if ( collision < 0 || collision >= src.numCollisions ) {
					Com_sprintf( error, errorSize, "model %i has bad collision surface %i", i, collision );
					return NULL;
				}
			}
			numOutSurfaces += count;
		}
		numOutVerts = src.numCollisionVerts;
		numOutIndexes = src.numCollisionIndexes;
		numOutLeafSurfaces = src.numLeafCollisions;
		lumpSizes[LUMP_BRUSHES] = src.numBrushes * sizeof( dbrush_t );
		lumpSizes[LUMP_BRUSHSIDES] = total * sizeof( dbrushside_t );
	} else {
		cod1RenderEmit_t counter;

		Com_Memset( &counter, 0, sizeof( counter ) );
		work.pass = LEAFSURF_COUNT_TOTAL;
		CoD1Bsp_EmitRenderSurfaces( &src, &counter, &work, NULL );

		numOutPlanes = src.numPlanes;
		numOutSurfaces = counter.numSurfaces;
		numOutVerts = counter.numVerts;
		numOutIndexes = counter.numIndexes;
		numOutLeafSurfaces = work.total;
		lumpSizes[LUMP_LIGHTMAPS] = src.lightmapBytes - ( src.lightmapBytes % ( COD1_LIGHTMAP_SIZE * COD1_LIGHTMAP_SIZE * 3 ) );
	}

	lumpSizes[LUMP_ENTITIES] = src.entityBytes;
	lumpSizes[LUMP_SHADERS] = src.numShaders * sizeof( dshader_t );
	lumpSizes[LUMP_PLANES] = numOutPlanes * sizeof( dplane_t );
	lumpSizes[LUMP_NODES] = src.numNodes * sizeof( dnode_t );
	lumpSizes[LUMP_LEAFS] = src.numLeafs * sizeof( dleaf_t );
	lumpSizes[LUMP_LEAFSURFACES] = numOutLeafSurfaces * sizeof( int );
	lumpSizes[LUMP_LEAFBRUSHES] = src.numLeafBrushes * sizeof( int );
	lumpSizes[LUMP_MODELS] = src.numModels * sizeof( dmodel_t );
	lumpSizes[LUMP_DRAWVERTS] = numOutVerts * sizeof( drawVert_t );
	lumpSizes[LUMP_DRAWINDEXES] = numOutIndexes * sizeof( int );
	lumpSizes[LUMP_SURFACES] = numOutSurfaces * sizeof( dsurface_t );
	lumpSizes[LUMP_VISIBILITY] = src.visibilityBytes;

	total = sizeof( dheader_t );
	for ( i = 0; i < HEADER_LUMPS; i++ ) {
		int paddedSize;
		// Inline surface copies can expand a small source file substantially.
		// Keep both the allocation and every output offset in the signed-int
		// range used by the allocator and BSP header, including alignment.
		if ( lumpSizes[i] < 0 || lumpSizes[i] > 0x7fffffff - 3 ) {
			Com_sprintf( error, errorSize, "translated lump %i is too large", i );
			return NULL;
		}
		paddedSize = ( lumpSizes[i] + 3 ) & ~3;
		if ( paddedSize > 0x7fffffff - total ) {
			Com_sprintf( error, errorSize, "translated BSP is too large" );
			return NULL;
		}
		total += paddedSize;
	}

	out = allocFn( total );
	if ( !out ) {
		Com_sprintf( error, errorSize, "out of memory (%i bytes)", total );
		return NULL;
	}
	Com_Memset( out, 0, total );

	header = (dheader_t *)out;
	header->ident = LittleLong( BSP_IDENT );
	header->version = LittleLong( BSP_VERSION_COD1 );
	ofs = sizeof( dheader_t );
	for ( i = 0; i < HEADER_LUMPS; i++ ) {
		header->lumps[i].fileofs = LittleLong( ofs );
		header->lumps[i].filelen = LittleLong( lumpSizes[i] );
		ofs += ( lumpSizes[i] + 3 ) & ~3;
	}

#define OUT_LUMP( type, num ) ( (type *)( out + LittleLong( header->lumps[num].fileofs ) ) )

	// entities, visibility and node layouts are identical to Quake III
	Com_Memcpy( OUT_LUMP( byte, LUMP_ENTITIES ), src.entities, src.entityBytes );
	Com_Memcpy( OUT_LUMP( byte, LUMP_VISIBILITY ), src.visibility, src.visibilityBytes );
	Com_Memcpy( OUT_LUMP( dnode_t, LUMP_NODES ), src.nodes, src.numNodes * sizeof( dnode_t ) );
	Com_Memcpy( OUT_LUMP( int, LUMP_LEAFBRUSHES ), src.leafBrushes, src.numLeafBrushes * sizeof( int ) );
	Com_Memcpy( OUT_LUMP( dplane_t, LUMP_PLANES ), src.planes, src.numPlanes * sizeof( dplane_t ) );
	if ( lumpSizes[LUMP_LIGHTMAPS] ) {
		Com_Memcpy( OUT_LUMP( byte, LUMP_LIGHTMAPS ), src.lightmaps, lumpSizes[LUMP_LIGHTMAPS] );
	}

	// shaders: same record, translated flags
	{
		dshader_t *outShaders = OUT_LUMP( dshader_t, LUMP_SHADERS );
		for ( i = 0; i < src.numShaders; i++ ) {
			outShaders[i] = src.shaders[i];
			outShaders[i].shader[MAX_QPATH - 1] = '\0';
			outShaders[i].surfaceFlags = LittleLong( CoD1Bsp_SurfaceFlagsToQ3( LittleLong( src.shaders[i].surfaceFlags ) ) );
			outShaders[i].contentFlags = LittleLong( CoD1Bsp_ContentsToQ3( LittleLong( src.shaders[i].contentFlags ) ) );
		}
	}

	// leafs
	{
		dleaf_t *outLeafs = OUT_LUMP( dleaf_t, LUMP_LEAFS );
		for ( i = 0; i < src.numLeafs; i++ ) {
			outLeafs[i].cluster = src.leafs[i].cluster;
			outLeafs[i].area = src.leafs[i].area;
			outLeafs[i].firstLeafBrush = src.leafs[i].firstLeafBrush;
			outLeafs[i].numLeafBrushes = src.leafs[i].numLeafBrushes;
			for ( j = 0; j < 3; j++ ) {
				outLeafs[i].mins[j] = 1;	// empty until a parent node is found
				outLeafs[i].maxs[j] = -1;
			}
			if ( purpose == COD1BSP_FOR_COLLISION ) {
				outLeafs[i].firstLeafSurface = src.leafs[i].firstLeafCollision;
				outLeafs[i].numLeafSurfaces = src.leafs[i].numLeafCollisions;
			}
		}
		CoD1Bsp_LeafBounds_r( &src, 0, outLeafs, 0 );
		for ( i = 0; i < src.numLeafs; i++ ) {
			for ( j = 0; j < 3; j++ ) {
				if ( outLeafs[i].mins[j] > outLeafs[i].maxs[j] ) {
					outLeafs[i].mins[j] = outLeafs[i].maxs[j] = 0;
				}
				outLeafs[i].mins[j] = LittleLong( outLeafs[i].mins[j] );
				outLeafs[i].maxs[j] = LittleLong( outLeafs[i].maxs[j] );
			}
		}

		if ( purpose == COD1BSP_FOR_COLLISION ) {
			Com_Memcpy( OUT_LUMP( int, LUMP_LEAFSURFACES ), src.leafCollisions, src.numLeafCollisions * sizeof( int ) );
		} else {
			// count per leaf, prefix sum, then fill (counters are rebuilt during the fill);
			// the fill pass also writes the split surfaces, vertexes, indexes and model ranges
			cod1RenderEmit_t emit;

			work.leafs = outLeafs;
			work.leafSurfaces = OUT_LUMP( int, LUMP_LEAFSURFACES );
			work.pass = LEAFSURF_COUNT_PER_LEAF;
			Com_Memset( &emit, 0, sizeof( emit ) );
			CoD1Bsp_EmitRenderSurfaces( &src, &emit, &work, NULL );
			for ( i = 0, total = 0; i < src.numLeafs; i++ ) {
				outLeafs[i].firstLeafSurface = total;
				total += outLeafs[i].numLeafSurfaces;
				outLeafs[i].numLeafSurfaces = 0;
			}

			work.pass = LEAFSURF_FILL;
			Com_Memset( &emit, 0, sizeof( emit ) );
			emit.surfaces = OUT_LUMP( dsurface_t, LUMP_SURFACES );
			emit.verts = OUT_LUMP( drawVert_t, LUMP_DRAWVERTS );
			emit.indexes = OUT_LUMP( int, LUMP_DRAWINDEXES );
			CoD1Bsp_EmitRenderSurfaces( &src, &emit, &work, OUT_LUMP( dmodel_t, LUMP_MODELS ) );

			for ( i = 0; i < src.numLeafs; i++ ) {
				outLeafs[i].firstLeafSurface = LittleLong( outLeafs[i].firstLeafSurface );
				outLeafs[i].numLeafSurfaces = LittleLong( outLeafs[i].numLeafSurfaces );
			}
			for ( i = 0; i < numOutLeafSurfaces; i++ ) {
				work.leafSurfaces[i] = LittleLong( work.leafSurfaces[i] );
			}
		}
	}

	// models
	{
		dmodel_t *outModels = OUT_LUMP( dmodel_t, LUMP_MODELS );
		for ( i = 0; i < src.numModels; i++ ) {
			for ( j = 0; j < 3; j++ ) {
				outModels[i].mins[j] = src.models[i].mins[j];
				outModels[i].maxs[j] = src.models[i].maxs[j];
			}
			outModels[i].firstBrush = src.models[i].firstBrush;
			outModels[i].numBrushes = src.models[i].numBrushes;
			if ( purpose == COD1BSP_FOR_RENDERING ) {
				outModels[i].firstSurface = LittleLong( outModels[i].firstSurface );
				outModels[i].numSurfaces = LittleLong( outModels[i].numSurfaces );
			}
			// Collision surface ranges are assigned after the source surfaces are translated.
		}
	}

	if ( purpose == COD1BSP_FOR_COLLISION ) {
		dplane_t *axialPlanes = OUT_LUMP( dplane_t, LUMP_PLANES ) + src.numPlanes;
		dbrush_t *outBrushes = OUT_LUMP( dbrush_t, LUMP_BRUSHES );
		dbrushside_t *outSides = OUT_LUMP( dbrushside_t, LUMP_BRUSHSIDES );
		dsurface_t *outSurfaces = OUT_LUMP( dsurface_t, LUMP_SURFACES );
		drawVert_t *outVerts = OUT_LUMP( drawVert_t, LUMP_DRAWVERTS );
		int *outIndexes = OUT_LUMP( int, LUMP_DRAWINDEXES );

		// brushes: CoD stores six axial sides as raw coordinates, which become
		// real planes in the -x, +x, -y, +y, -z, +z order CM_BoundBrush expects
		for ( i = 0, side = 0; i < src.numBrushes; i++ ) {
			int numSides = LittleShort( src.brushes[i].numSides );
			int shaderNum = LittleShort( src.brushes[i].shaderNum );

			if ( shaderNum < 0 || shaderNum >= src.numShaders ) {
				shaderNum = 0;
			}
			outBrushes[i].firstSide = LittleLong( side );
			outBrushes[i].numSides = LittleLong( numSides );
			outBrushes[i].shaderNum = LittleLong( shaderNum );

			for ( j = 0; j < numSides; j++, side++ ) {
				const cod1BrushSide_t *in = &src.sides[side];
				int sideShader = LittleLong( in->shaderNum );

				if ( sideShader < 0 || sideShader >= src.numShaders ) {
					sideShader = shaderNum;
				}
				outSides[side].shaderNum = LittleLong( sideShader );

				if ( j < 6 ) {
					dplane_t *plane = &axialPlanes[i * 6 + j];
					float coord = LittleFloat( in->u.axialDist );
					qboolean maxSide = ( j & 1 ) ? qtrue : qfalse;

					VectorClear( plane->normal );
					plane->normal[j >> 1] = LittleFloat( maxSide ? 1.0f : -1.0f );
					plane->dist = LittleFloat( maxSide ? coord : -coord );
					outSides[side].planeNum = LittleLong( src.numPlanes + i * 6 + j );
				} else {
					outSides[side].planeNum = in->u.planeNum;	// validated before allocation
				}
			}
		}

		// collision surfaces: bezier grids become MST_PATCH, triangle lists MST_TRIANGLE_SOUP
		for ( i = 0; i < src.numCollisions; i++ ) {
			const cod1CollisionPatch_t *in = &src.collisions[i];
			dsurface_t *surf = &outSurfaces[i];
			int shaderNum = COD1_U16( in->shaderNum );

			surf->shaderNum = LittleLong( ( shaderNum >= 0 && shaderNum < src.numShaders ) ? shaderNum : 0 );
			surf->fogNum = LittleLong( -1 );
			surf->lightmapNum = LittleLong( -1 );
			surf->surfaceType = LittleLong( MST_BAD );

			if ( COD1_U16( in->type ) == COD1_COLLISION_GRID ) {
				int width = COD1_U16( in->u.grid.width );
				int height = COD1_U16( in->u.grid.height );
				int firstVert = LittleLong( in->u.grid.firstVert );

				if ( width >= 3 && height >= 3 && ( width & 1 ) && ( height & 1 ) &&
					firstVert >= 0 && firstVert + width * height <= src.numCollisionVerts ) {
					surf->surfaceType = LittleLong( MST_PATCH );
					surf->firstVert = LittleLong( firstVert );
					surf->numVerts = LittleLong( width * height );
					surf->patchWidth = LittleLong( width );
					surf->patchHeight = LittleLong( height );
				}
			} else if ( COD1_U16( in->type ) == COD1_COLLISION_TRIANGLES ) {
				int numVerts = COD1_U16( in->u.triangles.numVerts );
				int numIndexes = COD1_U16( in->u.triangles.numIndexes );
				int firstVert = LittleLong( in->u.triangles.firstVert );
				int firstIndex = LittleLong( in->u.triangles.firstIndex );

				if ( numVerts > 0 && numIndexes >= 3 && firstVert >= 0 && firstIndex >= 0 &&
					firstVert + numVerts <= src.numCollisionVerts && firstIndex + numIndexes <= src.numCollisionIndexes ) {
					surf->surfaceType = LittleLong( MST_TRIANGLE_SOUP );
					surf->firstVert = LittleLong( firstVert );
					surf->numVerts = LittleLong( numVerts );
					surf->firstIndex = LittleLong( firstIndex );
					surf->numIndexes = LittleLong( numIndexes );
				}
			}
		}

		for ( i = 0; i < src.numCollisionVerts; i++ ) {
			outVerts[i].xyz[0] = src.collisionVerts[i * 3 + 0];
			outVerts[i].xyz[1] = src.collisionVerts[i * 3 + 1];
			outVerts[i].xyz[2] = src.collisionVerts[i * 3 + 2];
		}
		for ( i = 0; i < src.numCollisionIndexes; i++ ) {
			outIndexes[i] = LittleLong( COD1_U16( src.collisionIndexes[i] ) );
		}
		{
			dmodel_t *outModels = OUT_LUMP( dmodel_t, LUMP_MODELS );
			int nextSurface = src.numCollisions;
			for ( i = 1; i < src.numModels; i++ ) {
				int first = LittleLong( src.models[i].firstLeafCollision );
				int count = LittleLong( src.models[i].numLeafCollisions );
				outModels[i].firstSurface = LittleLong( nextSurface );
				outModels[i].numSurfaces = LittleLong( count );
				for ( j = 0; j < count; j++ ) {
					int collision = LittleLong( src.leafCollisions[first + j] );
					outSurfaces[nextSurface++] = outSurfaces[collision];
				}
			}
		}
	}
	// render surfaces, vertexes and indexes were written by the leaf fill pass

#undef OUT_LUMP

	*outLength = ofs;
	return out;
}
