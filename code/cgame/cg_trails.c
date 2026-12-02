/*
===========================================================================
Copyright (C) 1999-2005 Id Software, Inc.
Copyright (C) 1999-2010 id Software LLC, a ZeniMax Media company.

This file is part of Quake III Arena / Return to Castle Wolfenstein GPL source.
===========================================================================
*/
// cg_trails.c -- multi-junction ribbon trail renderer (used by RTCW Tesla lightning bolts)

#include "cg_local.h"

typedef struct trailJunc_s {
	struct trailJunc_s	*nextGlobal, *prevGlobal;
	struct trailJunc_s	*nextJunc;
	struct trailJunc_s	*nextHead, *prevHead;

	qboolean	inuse, freed;
	int			ownerIndex;
	qhandle_t	shader;

	int			sType;
	int			flags;
	float		sTex;
	vec3_t		pos;
	int			spawnTime, endTime;
	float		alphaStart, alphaEnd;
	vec3_t		colorStart, colorEnd;
	float		widthStart, widthEnd;

	float		alpha;
	float		width;
	vec3_t		color;
} trailJunc_t;

#define MAX_TRAILJUNCS	4096

static trailJunc_t	trailJuncs[MAX_TRAILJUNCS];
static trailJunc_t	*freeTrails, *activeTrails;
static trailJunc_t	*headTrails;
static qboolean		initTrails = qfalse;
static int			numTrailsInuse;

void CG_ClearTrails( void ) {
	int i;

	memset( trailJuncs, 0, sizeof( trailJunc_t ) * MAX_TRAILJUNCS );

	freeTrails = trailJuncs;
	activeTrails = NULL;
	headTrails = NULL;

	for ( i = 0; i < MAX_TRAILJUNCS; i++ ) {
		trailJuncs[i].nextGlobal = &trailJuncs[i + 1];
		trailJuncs[i].prevGlobal = ( i > 0 ) ? &trailJuncs[i - 1] : NULL;
		trailJuncs[i].inuse = qfalse;
	}
	trailJuncs[MAX_TRAILJUNCS - 1].nextGlobal = NULL;

	initTrails = qtrue;
	numTrailsInuse = 0;
}

static trailJunc_t *CG_SpawnTrailJunc( trailJunc_t *headJunc ) {
	trailJunc_t *j;

	if ( !freeTrails || cg_paused.integer ) {
		return NULL;
	}

	j = freeTrails;
	freeTrails = j->nextGlobal;
	if ( freeTrails ) {
		freeTrails->prevGlobal = NULL;
	}

	j->nextGlobal = activeTrails;
	if ( activeTrails ) {
		activeTrails->prevGlobal = j;
	}
	activeTrails = j;
	j->prevGlobal = NULL;
	j->inuse = qtrue;
	j->freed = qfalse;

	if ( headJunc ) {
		if ( headJunc == headTrails ) {
			headTrails = headJunc->nextHead;
			if ( headTrails ) {
				headTrails->prevHead = NULL;
			}
		} else {
			if ( headJunc->nextHead ) {
				headJunc->nextHead->prevHead = headJunc->prevHead;
			}
			if ( headJunc->prevHead ) {
				headJunc->prevHead->nextHead = headJunc->nextHead;
			}
		}
		headJunc->prevHead = NULL;
		headJunc->nextHead = NULL;
	}

	if ( headTrails ) {
		headTrails->prevHead = j;
	}
	j->nextHead = headTrails;
	j->prevHead = NULL;
	headTrails = j;

	j->nextJunc = headJunc;
	numTrailsInuse++;

	return j;
}

int CG_AddTrailJunc( int headJuncIndex, qhandle_t shader, int spawnTime, int sType, vec3_t pos, int trailLife, float alphaStart, float alphaEnd, float startWidth, float endWidth, int flags, vec3_t colorStart, vec3_t colorEnd, float sRatio, float animSpeed ) {
	trailJunc_t *j, *headJunc;

	if ( headJuncIndex > 0 ) {
		headJunc = &trailJuncs[headJuncIndex - 1];
		if ( !headJunc->inuse ) {
			headJunc = NULL;
		}
	} else {
		headJunc = NULL;
	}

	j = CG_SpawnTrailJunc( headJunc );
	if ( !j ) {
		return 0;
	}

	if ( alphaStart > 1.0f ) {
		alphaStart = 1.0f;
	} else if ( alphaStart < 0.0f ) {
		alphaStart = 0.0f;
	}
	if ( alphaEnd > 1.0f ) {
		alphaEnd = 1.0f;
	} else if ( alphaEnd < 0.0f ) {
		alphaEnd = 0.0f;
	}

	j->shader = shader;
	j->sType = sType;
	VectorCopy( pos, j->pos );
	j->flags = flags;
	j->spawnTime = spawnTime;
	j->endTime = spawnTime + trailLife;
	VectorCopy( colorStart, j->colorStart );
	VectorCopy( colorEnd, j->colorEnd );
	j->alphaStart = alphaStart;
	j->alphaEnd = alphaEnd;
	j->widthStart = startWidth;
	j->widthEnd = endWidth;

	if ( sType == STYPE_REPEAT ) {
		if ( headJunc && sRatio != 0.0f && j->widthEnd != 0.0f ) {
			j->sTex = headJunc->sTex + ( ( Distance( headJunc->pos, pos ) / sRatio ) / j->widthEnd );
		} else if ( sRatio != 0.0f ) {
			j->sTex = ( animSpeed * ( 1.0f - ( (float)( cg.time % 1000 ) / 1000.0f ) ) ) / sRatio;
		} else {
			j->sTex = 0.0f;
		}
	}

	return ( (int)( j - trailJuncs ) + 1 );
}

static void CG_FreeTrailJunc( trailJunc_t *junc );

static void CG_KillTrail( trailJunc_t *t ) {
	trailJunc_t *next = t->nextJunc;
	t->nextJunc = NULL;
	if ( next ) {
		CG_FreeTrailJunc( next );
	}
}

static void CG_FreeTrailJunc( trailJunc_t *junc ) {
	if ( junc->nextJunc ) {
		CG_KillTrail( junc );
	}

	junc->inuse = qfalse;
	junc->freed = qtrue;
	if ( junc->nextGlobal ) {
		junc->nextGlobal->prevGlobal = junc->prevGlobal;
	}
	if ( junc->prevGlobal ) {
		junc->prevGlobal->nextGlobal = junc->nextGlobal;
	}
	if ( junc == activeTrails ) {
		activeTrails = junc->nextGlobal;
	}

	if ( junc == headTrails ) {
		headTrails = junc->nextHead;
	}
	if ( junc->nextHead ) {
		junc->nextHead->prevHead = junc->prevHead;
	}
	if ( junc->prevHead ) {
		junc->prevHead->nextHead = junc->nextHead;
	}
	junc->nextHead = NULL;
	junc->prevHead = NULL;

	junc->prevGlobal = NULL;
	junc->nextGlobal = freeTrails;
	if ( freeTrails ) {
		freeTrails->prevGlobal = junc;
	}
	freeTrails = junc;

	numTrailsInuse--;
}

static struct {
	vec3_t vforward, vright, vup;
} trailOrientation;

#define MAX_TRAIL_VERTS			2048
#define TRAIL_FADE_CLOSE_DIST	64.0f
#define TRAIL_FADE_FAR_SCALE	4.0f

static polyVert_t	trailVerts[MAX_TRAIL_VERTS];
static polyVert_t	trailOutVerts[MAX_TRAIL_VERTS * 3];

static void CG_ProjectPointOntoVector( const vec3_t point, const vec3_t vStart, const vec3_t vEnd, vec3_t vProj ) {
	vec3_t pVec, vec;

	VectorSubtract( point, vStart, pVec );
	VectorSubtract( vEnd, vStart, vec );
	VectorNormalize( vec );
	VectorMA( vStart, DotProduct( pVec, vec ), vec, vProj );
}

static void CG_GetPerpendicularViewVector( const vec3_t point, const vec3_t p1, const vec3_t p2, vec3_t up ) {
	vec3_t v1, v2;

	VectorSubtract( point, p1, v1 );
	VectorNormalize( v1 );
	VectorSubtract( p2, p1, v2 );
	VectorNormalize( v2 );
	CrossProduct( v1, v2, up );
	VectorNormalize( up );
}

static void CG_AddTrailToScene( trailJunc_t *trail, int iteration, int numJuncs ) {
	int			k, i, n, l, numOutVerts;
	polyVert_t	mid;
	float		mod[4];
	float		sInc = 0.0f, s = 0.0f;
	trailJunc_t	*j, *jNext;
	vec3_t		up, p, v;
	vec3_t		viewProj;
	float		viewDist, fadeAlpha;

	if ( ( trail->flags & TJFL_SPARKHEADFLARE ) && cgs.media.sparkFlareShader ) {
		j = trail;
		VectorCopy( j->pos, p );
		VectorMA( p, -j->width * 2.0f, trailOrientation.vup, p );
		VectorMA( p, -j->width * 2.0f, trailOrientation.vright, p );
		VectorCopy( p, trailVerts[0].xyz );
		trailVerts[0].st[0] = 0.0f;
		trailVerts[0].st[1] = 0.0f;
		trailVerts[0].modulate[0] = 255;
		trailVerts[0].modulate[1] = 255;
		trailVerts[0].modulate[2] = 255;
		trailVerts[0].modulate[3] = (byte)( j->alpha * 255.0f );

		VectorCopy( j->pos, p );
		VectorMA( p, -j->width * 2.0f, trailOrientation.vup, p );
		VectorMA( p, j->width * 2.0f, trailOrientation.vright, p );
		VectorCopy( p, trailVerts[1].xyz );
		trailVerts[1].st[0] = 0.0f;
		trailVerts[1].st[1] = 1.0f;
		trailVerts[1].modulate[0] = 255;
		trailVerts[1].modulate[1] = 255;
		trailVerts[1].modulate[2] = 255;
		trailVerts[1].modulate[3] = (byte)( j->alpha * 255.0f );

		VectorCopy( j->pos, p );
		VectorMA( p, j->width * 2.0f, trailOrientation.vup, p );
		VectorMA( p, j->width * 2.0f, trailOrientation.vright, p );
		VectorCopy( p, trailVerts[2].xyz );
		trailVerts[2].st[0] = 1.0f;
		trailVerts[2].st[1] = 1.0f;
		trailVerts[2].modulate[0] = 255;
		trailVerts[2].modulate[1] = 255;
		trailVerts[2].modulate[2] = 255;
		trailVerts[2].modulate[3] = (byte)( j->alpha * 255.0f );

		VectorCopy( j->pos, p );
		VectorMA( p, j->width * 2.0f, trailOrientation.vup, p );
		VectorMA( p, -j->width * 2.0f, trailOrientation.vright, p );
		VectorCopy( p, trailVerts[3].xyz );
		trailVerts[3].st[0] = 1.0f;
		trailVerts[3].st[1] = 0.0f;
		trailVerts[3].modulate[0] = 255;
		trailVerts[3].modulate[1] = 255;
		trailVerts[3].modulate[2] = 255;
		trailVerts[3].modulate[3] = (byte)( j->alpha * 255.0f );

		trap_R_AddPolyToScene( cgs.media.sparkFlareShader, 4, trailVerts );
	}

	if ( !numJuncs ) {
		j = trail;
		numJuncs = 0;
		sInc = 0.0f;
		while ( j ) {
			numJuncs++;
			if ( !j->inuse && j->nextJunc && !j->nextJunc->inuse ) {
				CG_KillTrail( j );
			} else if ( j->nextJunc && j->nextJunc->freed ) {
				j->nextJunc = NULL;
			}
			if ( j->nextJunc ) {
				sInc += Distance( j->nextJunc->pos, j->pos );
			}
			j = j->nextJunc;
		}
	}

	if ( numJuncs < 2 || !trail->shader ) {
		return;
	}

	if ( trail->sType == STYPE_STRETCH ) {
		s = 0.05f;
	} else if ( trail->sType == STYPE_REPEAT ) {
		s = trail->sTex;
	}

	j = trail;
	jNext = j->nextJunc;
	i = 0;
	while ( jNext ) {
		CG_GetPerpendicularViewVector( cg.refdef.vieworg, j->pos, jNext->pos, up );

		if ( j->flags & TJFL_CROSSOVER ) {
			if ( iteration > 0 ) {
				CG_ProjectPointOntoVector( cg.refdef.vieworg, j->pos, jNext->pos, viewProj );
				VectorSubtract( cg.refdef.vieworg, viewProj, v );
				VectorNormalize( v );
				VectorMA( up, ( iteration == 1 ) ? 0.3f : -0.3f, v, up );
				VectorNormalize( up );
			}
		} else if ( !( j->flags & TJFL_NOCULL ) && ( j->widthEnd > 4.0f || jNext->widthEnd > 4.0f ) ) {
			CG_ProjectPointOntoVector( cg.refdef.vieworg, j->pos, jNext->pos, viewProj );
			viewDist = Distance( viewProj, cg.refdef.vieworg );
			if ( viewDist < ( TRAIL_FADE_CLOSE_DIST * TRAIL_FADE_FAR_SCALE ) ) {
				fadeAlpha = ( viewDist < TRAIL_FADE_CLOSE_DIST ) ? 0.0f :
					( ( viewDist - TRAIL_FADE_CLOSE_DIST ) / ( TRAIL_FADE_CLOSE_DIST * TRAIL_FADE_FAR_SCALE ) );
				if ( fadeAlpha < j->alpha ) {
					j->alpha = fadeAlpha;
				}
				if ( fadeAlpha < jNext->alpha ) {
					jNext->alpha = fadeAlpha;
				}
			}
		}

		// Vertex 1
		VectorMA( j->pos, 0.5f * j->width, up, p );
		VectorCopy( p, trailVerts[i].xyz );
		trailVerts[i].st[0] = s;
		trailVerts[i].st[1] = 1.0f;
		for ( k = 0; k < 3; k++ ) {
			trailVerts[i].modulate[k] = (byte)( j->color[k] * 255.0f );
		}
		trailVerts[i].modulate[3] = (byte)( j->alpha * 255.0f );

		if ( j != trail ) {
			VectorAdd( trailVerts[i].xyz, trailVerts[i - 1].xyz, trailVerts[i].xyz );
			VectorScale( trailVerts[i].xyz, 0.5f, trailVerts[i].xyz );
			VectorCopy( trailVerts[i].xyz, trailVerts[i - 1].xyz );
		} else if ( j->flags & TJFL_FADEIN ) {
			trailVerts[i].modulate[3] = 0;
		}
		i++;

		// Vertex 2
		VectorMA( p, -1.0f * j->width, up, p );
		VectorCopy( p, trailVerts[i].xyz );
		trailVerts[i].st[0] = s;
		trailVerts[i].st[1] = 0.0f;
		for ( k = 0; k < 3; k++ ) {
			trailVerts[i].modulate[k] = (byte)( j->color[k] * 255.0f );
		}
		trailVerts[i].modulate[3] = (byte)( j->alpha * 255.0f );

		if ( j != trail ) {
			VectorAdd( trailVerts[i].xyz, trailVerts[i - 3].xyz, trailVerts[i].xyz );
			VectorScale( trailVerts[i].xyz, 0.5f, trailVerts[i].xyz );
			VectorCopy( trailVerts[i].xyz, trailVerts[i - 3].xyz );
		} else if ( j->flags & TJFL_FADEIN ) {
			trailVerts[i].modulate[3] = 0;
		}
		i++;

		if ( trail->sType == STYPE_REPEAT ) {
			s = jNext->sTex;
		} else {
			if ( sInc > 0.0f ) {
				s += Distance( j->pos, jNext->pos ) / sInc;
			}
			if ( s > 1.0f ) {
				s = 1.0f;
			}
		}

		// Vertex 3
		VectorMA( jNext->pos, -0.5f * jNext->width, up, p );
		VectorCopy( p, trailVerts[i].xyz );
		trailVerts[i].st[0] = s;
		trailVerts[i].st[1] = 0.0f;
		for ( k = 0; k < 3; k++ ) {
			trailVerts[i].modulate[k] = (byte)( jNext->color[k] * 255.0f );
		}
		trailVerts[i].modulate[3] = (byte)( jNext->alpha * 255.0f );
		i++;

		// Vertex 4
		VectorMA( p, jNext->width, up, p );
		VectorCopy( p, trailVerts[i].xyz );
		trailVerts[i].st[0] = s;
		trailVerts[i].st[1] = 1.0f;
		for ( k = 0; k < 3; k++ ) {
			trailVerts[i].modulate[k] = (byte)( jNext->color[k] * 255.0f );
		}
		trailVerts[i].modulate[3] = (byte)( jNext->alpha * 255.0f );
		i++;

		if ( i + 4 > MAX_TRAIL_VERTS ) {
			break;
		}

		j = jNext;
		jNext = j->nextJunc;
	}

	if ( trail->flags & TJFL_FIXDISTORT ) {
		for ( k = 0, numOutVerts = 0; k < i; k += 4 ) {
			VectorCopy( trailVerts[k].xyz, mid.xyz );
			mid.st[0] = trailVerts[k].st[0];
			mid.st[1] = trailVerts[k].st[1];
			for ( l = 0; l < 4; l++ ) {
				mod[l] = (float)trailVerts[k].modulate[l];
			}
			for ( n = 1; n < 4; n++ ) {
				VectorAdd( trailVerts[k + n].xyz, mid.xyz, mid.xyz );
				mid.st[0] += trailVerts[k + n].st[0];
				mid.st[1] += trailVerts[k + n].st[1];
				for ( l = 0; l < 4; l++ ) {
					mod[l] += (float)trailVerts[k + n].modulate[l];
				}
			}
			VectorScale( mid.xyz, 0.25f, mid.xyz );
			mid.st[0] *= 0.25f;
			mid.st[1] *= 0.25f;
			for ( l = 0; l < 4; l++ ) {
				mid.modulate[l] = (byte)( mod[l] / 4.0f );
			}

			for ( n = 0; n < 4; n++ ) {
				trailOutVerts[numOutVerts++] = trailVerts[k + n];
				trailOutVerts[numOutVerts++] = mid;
				trailOutVerts[numOutVerts++] = ( n < 3 ) ? trailVerts[k + n + 1] : trailVerts[k];
			}
		}

		for ( k = 0; k < numOutVerts / 3; k++ ) {
			trap_R_AddPolyToScene( trail->shader, 3, &trailOutVerts[k * 3] );
		}
	} else {
		for ( k = 0; k < i / 4; k++ ) {
			trap_R_AddPolyToScene( trail->shader, 4, &trailVerts[k * 4] );
		}
	}

	if ( ( trail->flags & TJFL_CROSSOVER ) && iteration < 2 ) {
		CG_AddTrailToScene( trail, iteration + 1, numJuncs );
	}
}

void CG_AddTrails( void ) {
	float		lifeFrac;
	trailJunc_t	*j, *jNext;

	if ( !initTrails ) {
		CG_ClearTrails();
	}

	VectorCopy( cg.refdef.viewaxis[0], trailOrientation.vforward );
	VectorCopy( cg.refdef.viewaxis[1], trailOrientation.vright );
	VectorCopy( cg.refdef.viewaxis[2], trailOrientation.vup );

	j = activeTrails;
	while ( j ) {
		int denom = j->endTime - j->spawnTime;
		lifeFrac = ( denom > 0 ) ? ( (float)( cg.time - j->spawnTime ) / (float)denom ) : 1.0f;
		if ( lifeFrac >= 1.0f ) {
			j->inuse = qfalse;
			j->width = j->widthEnd;
			j->alpha = j->alphaEnd;
			if ( j->alpha > 1.0f ) {
				j->alpha = 1.0f;
			} else if ( j->alpha < 0.0f ) {
				j->alpha = 0.0f;
			}
			VectorCopy( j->colorEnd, j->color );
		} else {
			j->width = j->widthStart + ( j->widthEnd - j->widthStart ) * lifeFrac;
			j->alpha = j->alphaStart + ( j->alphaEnd - j->alphaStart ) * lifeFrac;
			if ( j->alpha > 1.0f ) {
				j->alpha = 1.0f;
			} else if ( j->alpha < 0.0f ) {
				j->alpha = 0.0f;
			}
			VectorSubtract( j->colorEnd, j->colorStart, j->color );
			VectorMA( j->colorStart, lifeFrac, j->color, j->color );
		}

		j = j->nextGlobal;
	}

	j = headTrails;
	while ( j ) {
		jNext = j->nextHead;
		if ( !j->inuse ) {
			CG_FreeTrailJunc( j );
		} else {
			CG_AddTrailToScene( j, 0, 0 );
		}
		j = jNext;
	}
}
