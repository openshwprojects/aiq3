/*
 * CoD1 v14 native XModel reader shared by GL1 and GL2.
 * Format fields verified against installed retail assets and documented in
 * media/part069, part072 and part074. Hierarchy and vertex influences are
 * retained for bind-pose rendering and native XAnim instance skinning.
 * Model collision remains separate and is not imported here.
 */
#include "tr_common.h"
#include "../qcommon/qfiles.h"
#include "tr_xmodel.h"
#include "tr_xanim.h"
#include <float.h>

typedef struct {
	const byte *data;
	int size, pos;
	qboolean failed;
} xmodelReader_t;

typedef struct {
	int numVerts, numTriangles, strips, numWeights;
} xmodelSurface_t;

static const byte *XModel_Take( xmodelReader_t *r, int n ) {
	const byte *p;
	if ( r->failed || n < 0 || n > r->size - r->pos ) {
		r->failed = qtrue;
		return NULL;
	}
	p = r->data + r->pos;
	r->pos += n;
	return p;
}

static unsigned XModel_U8( xmodelReader_t *r ) {
	const byte *p = XModel_Take( r, 1 );
	return p ? p[0] : 0;
}

static unsigned XModel_U16( xmodelReader_t *r ) {
	const byte *p = XModel_Take( r, 2 );
	return p ? p[0] | ( p[1] << 8 ) : 0;
}

static unsigned XModel_U32( xmodelReader_t *r ) {
	const byte *p = XModel_Take( r, 4 );
	return p ? (unsigned)p[0] | ( (unsigned)p[1] << 8 ) |
		( (unsigned)p[2] << 16 ) | ( (unsigned)p[3] << 24 ) : 0;
}

static float XModel_Float( xmodelReader_t *r ) {
	floatint_t f;
	f.ui = XModel_U32( r );
	if ( ( f.ui & 0x7f800000 ) == 0x7f800000 ) r->failed = qtrue;
	return f.f;
}

static qboolean XModel_Name( xmodelReader_t *r, char *out, int size ) {
	int start = r->pos, n;
	while ( r->pos < r->size && r->data[r->pos] ) r->pos++;
	n = r->pos - start;
	if ( r->failed || r->pos == r->size || n >= size ) {
		r->failed = qtrue;
		return qfalse;
	}
	memcpy( out, r->data + start, n );
	out[n] = '\0';
	r->pos++;
	if ( strstr( out, ".." ) || strchr( out, '\\' ) || strchr( out, ':' ) ) {
		r->failed = qtrue;
		return qfalse;
	}
	return qtrue;
}

/* CoD model files carry three distance/name pairs, collision metadata, then
 * one material-name array per nonempty LOD. Retain the first LOD only. */
static qboolean XModel_Header( const byte *data, int size, char *lod,
	char materials[XMODEL_MAX_SURFACES][MAX_QPATH], int *numMaterials ) {
	xmodelReader_t r = { data, size, 0, qfalse };
	char name[MAX_QPATH];
	unsigned groups, triangles, count;
	int i, j, lods = 0;
	if ( XModel_U16( &r ) != 14 ) return qfalse;
	XModel_Take( &r, 24 );
	for ( i = 0; i < 3; i++ ) {
		XModel_Float( &r );
		if ( !XModel_Name( &r, name, sizeof( name ) ) ) return qfalse;
		if ( name[0] ) {
			if ( !lods ) Q_strncpyz( lod, name, MAX_QPATH );
			lods++;
		}
	}
	if ( !lods ) return qfalse;
	XModel_Take( &r, 4 );
	groups = XModel_U32( &r );
	if ( groups > 256 ) return qfalse;
	for ( i = 0; i < (int)groups; i++ ) {
		triangles = XModel_U32( &r );
		if ( r.failed || r.size - r.pos < 36 || triangles > (unsigned)( r.size - r.pos - 36 ) / 48 ) return qfalse;
		XModel_Take( &r, (int)triangles * 48 + 36 );
	}
	for ( i = 0; i < lods; i++ ) {
		count = XModel_U16( &r );
		if ( !count || count > XMODEL_MAX_SURFACES ) return qfalse;
		if ( !i ) *numMaterials = count;
		for ( j = 0; j < (int)count; j++ ) {
			if ( !XModel_Name( &r, name, sizeof( name ) ) || !name[0] ) return qfalse;
			if ( !i ) {
				if ( strlen( name ) + 6 >= MAX_QPATH ) return qfalse;
				Com_sprintf( materials[j], MAX_QPATH, "skins/%s", name );
			}
		}
	}
	return !r.failed && r.pos == r.size;
}

static qboolean XModel_Finite( float value ) {
	floatint_t f;
	f.f = value;
	return ( f.ui & 0x7f800000 ) != 0x7f800000;
}

static void XModel_Rotate( const orientation_t *pose, const vec3_t in, vec3_t out ) {
	int j;
	for ( j = 0; j < 3; j++ ) out[j] = in[0] * pose->axis[0][j] +
		in[1] * pose->axis[1][j] + in[2] * pose->axis[2][j];
}

static void XModel_Transform( const orientation_t *pose, const vec3_t in, vec3_t out ) {
	XModel_Rotate( pose, in, out );
	VectorAdd( out, pose->origin, out );
}

static qboolean XModel_PositionValid( const vec3_t p ) {
	int j;
	for ( j = 0; j < 3; j++ ) {
		if ( !XModel_Finite( p[j] ) || p[j] < -MAX_WORLD_COORD || p[j] > MAX_WORLD_COORD ) return qfalse;
	}
	return qtrue;
}

static qboolean XModel_Parts( const byte *data, int size,
	xmodelBone_t bones[XMODEL_MAX_BONES], int *numBones ) {
	xmodelReader_t r = { data, size, 0, qfalse };
	int roots, children, count, i, j;
	if ( XModel_U16( &r ) != 14 ) return qfalse;
	children = XModel_U16( &r ); roots = XModel_U16( &r ); count = roots + children;
	if ( !roots || count > XMODEL_MAX_BONES ) return qfalse;
	memset( bones, 0, count * sizeof( *bones ) );
	for ( i = 0; i < count; i++ ) {
		xmodelBone_t *b = &bones[i];
		if ( i < roots ) {
			b->parent = -1;
			AxisClear( b->localPose.axis );
			b->bindPose = b->localPose;
		} else {
			float q[4], length, x, y, z, w;
			const xmodelBone_t *parent;
			b->parent = XModel_U8( &r );
			if ( b->parent >= i ) return qfalse;
			for ( j = 0; j < 3; j++ ) b->localPose.origin[j] = XModel_Float( &r );
			if ( !XModel_PositionValid( b->localPose.origin ) ) return qfalse;
			length = 0;
			for ( j = 0; j < 3; j++ ) {
				int raw = XModel_U16( &r );
				if ( raw >= 32768 ) raw -= 65536;
				q[j] = raw / 32768.0f;
				length += q[j] * q[j];
			}
			/* Quantized XYZ determines the positive quaternion W. */
			if ( length > 1.001f ) return qfalse;
			q[3] = length < 1 ? sqrtf( 1 - length ) : 0;
			length = sqrtf( length + q[3] * q[3] );
			x = q[0] / length; y = q[1] / length; z = q[2] / length; w = q[3] / length;
			VectorSet( b->localPose.axis[0], 1 - 2*(y*y+z*z), 2*(x*y+w*z), 2*(x*z-w*y) );
			VectorSet( b->localPose.axis[1], 2*(x*y-w*z), 1 - 2*(x*x+z*z), 2*(y*z+w*x) );
			VectorSet( b->localPose.axis[2], 2*(x*z+w*y), 2*(y*z-w*x), 1 - 2*(x*x+y*y) );
			parent = &bones[b->parent];
			XModel_Transform( &parent->bindPose, b->localPose.origin, b->bindPose.origin );
			for ( j = 0; j < 3; j++ ) XModel_Rotate( &parent->bindPose, b->localPose.axis[j], b->bindPose.axis[j] );
			if ( !XModel_PositionValid( b->bindPose.origin ) ) return qfalse;
		}
	}
	for ( i = 0; i < count; i++ ) {
		if ( !XModel_Name( &r, bones[i].name, sizeof( bones[i].name ) ) ) return qfalse;
		for ( j = 0; j < 6; j++ ) bones[i].bounds[j / 3][j % 3] = XModel_Float( &r );
	}
	/* v14 stores exactly one metadata byte for every bone after the names. */
	for ( i = 0; i < count; i++ ) bones[i].flags = XModel_U8( &r );
	*numBones = count;
	return !r.failed && r.pos == r.size;
}

/* Preserve the authored clockwise strip winding. */
static qboolean XModel_Strips( xmodelReader_t *r, const xmodelSurface_t *s, int *out ) {
	int strip, n, j, a, b, c, t = 0;
	for ( strip = 0; strip < s->strips; strip++ ) {
		n = XModel_U8( r );
		if ( n < 3 ) return qfalse;
		a = XModel_U16( r ); b = XModel_U16( r );
		if ( a >= s->numVerts || b >= s->numVerts ) return qfalse;
		for ( j = 2; j < n; j++ ) {
			c = XModel_U16( r );
			if ( r->failed || c >= s->numVerts ) return qfalse;
			if ( a != b && b != c && a != c ) {
				if ( t == s->numTriangles ) return qfalse;
				if ( out ) {
					out[t*3] = j & 1 ? b : a;
					out[t*3+1] = j & 1 ? a : b;
					out[t*3+2] = c;
				}
				t++;
			}
			a = b; b = c;
		}
	}
	return t == s->numTriangles;
}

/* Runs once for complete validation and once to fill the permanent arrays.
 * Scratch ranges/positions are bounded by the existing renderer tess limits. */
static qboolean XModel_ReadSurface( xmodelReader_t *r, xmodelSurface_t *s,
	const xmodelBone_t *bones, int numBones, xmodelRenderSurface_t *out ) {
	xmodelVertexWeights_t ranges[SHADER_MAX_VERTEXES];
	float sums[SHADER_MAX_VERTEXES];
	vec3_t positions[SHADER_MAX_VERTEXES];
	int i, j, k, bone, additional, totalAdditional = 0, singleVertices = 0;
	int defaultBone, expectedAdditional = 0, expectedSingle = 0;
	vec3_t local, world, normal;
	float weight, length;
	if ( XModel_U8( r ) > 2 ) return qfalse;
	s->numVerts = XModel_U16( r ); s->numTriangles = XModel_U16( r );
	s->strips = XModel_U16( r ); defaultBone = XModel_U16( r );
	if ( !s->numVerts || s->numVerts >= SHADER_MAX_VERTEXES || !s->numTriangles ||
		s->numTriangles * 3 >= SHADER_MAX_INDEXES || !s->strips ) return qfalse;
	if ( defaultBone == 65535 ) {
		expectedAdditional = XModel_U16( r ); expectedSingle = XModel_U16( r );
	} else if ( defaultBone >= numBones ) return qfalse;
	if ( !XModel_Strips( r, s, out ? out->indexes : NULL ) ) return qfalse;
	s->numWeights = 0;
	for ( i = 0; i < s->numVerts; i++ ) {
		for ( j = 0; j < 3; j++ ) {
			normal[j] = XModel_Float( r );
			if ( normal[j] < -2 || normal[j] > 2 ) return qfalse;
		}
		length = DotProduct( normal, normal );
		if ( length < 0.000001f ) return qfalse;
		for ( j = 0; j < 2; j++ ) {
			float st = XModel_Float( r );
			if ( out ) out->verts[i].st[j] = st;
		}
		additional = 0; bone = defaultBone;
		if ( defaultBone == 65535 ) { additional = XModel_U16( r ); bone = XModel_U16( r ); }
		if ( additional >= XMODEL_MAX_INFLUENCES || bone >= numBones ) return qfalse;
		for ( j = 0; j < 3; j++ ) local[j] = XModel_Float( r );
		if ( !XModel_PositionValid( local ) ) return qfalse;
		weight = additional ? XModel_Float( r ) : 1;
		if ( weight < 0 || weight > 1 || r->failed ) return qfalse;
		ranges[i].firstWeight = s->numWeights;
		ranges[i].numWeights = additional + 1;
		s->numWeights += additional + 1;
		sums[i] = weight;
		totalAdditional += additional;
		if ( !additional ) singleVertices++;
		if ( bones[bone].parent < 0 ) VectorCopy( local, world );
		else XModel_Transform( &bones[bone].bindPose, local, world );
		VectorScale( world, weight, positions[i] );
		if ( out ) {
			xmodelInfluence_t *influence = &out->influences[ranges[i].firstWeight];
			out->vertexWeights[i] = ranges[i];
			influence->boneIndex = bone; influence->weight = weight;
			VectorCopy( local, influence->offset );
			if ( bones[bone].parent < 0 ) VectorCopy( normal, out->verts[i].normal );
			else XModel_Rotate( &bones[bone].bindPose, normal, out->verts[i].normal );
			VectorNormalize( out->verts[i].normal );
		}
	}
	if ( defaultBone == 65535 && ( totalAdditional != expectedAdditional || singleVertices != expectedSingle ) ) return qfalse;
	for ( i = 0; i < s->numVerts; i++ ) {
		for ( j = 1; j < ranges[i].numWeights; j++ ) {
			bone = XModel_U16( r );
			for ( k = 0; k < 3; k++ ) local[k] = XModel_Float( r );
			weight = XModel_Float( r );
			if ( bone >= numBones || !XModel_PositionValid( local ) || weight < 0 || weight > 1 || r->failed ) return qfalse;
			sums[i] += weight;
			XModel_Transform( &bones[bone].bindPose, local, world );
			VectorMA( positions[i], weight, world, positions[i] );
			if ( out ) {
				xmodelInfluence_t *influence = &out->influences[ranges[i].firstWeight + j];
				influence->boneIndex = bone; influence->weight = weight;
				VectorCopy( local, influence->offset );
			}
		}
		/* These are already normalized f32 weights, not 16-bit integers.
		 * Accommodate source rounding while rejecting corrupt weight totals. */
		if ( !XModel_Finite( sums[i] ) || fabsf( sums[i] - 1 ) > 0.0001f ) return qfalse;
		VectorScale( positions[i], 1.0f / sums[i], positions[i] );
		if ( !XModel_PositionValid( positions[i] ) ) return qfalse;
		if ( out ) {
			VectorCopy( positions[i], out->verts[i].xyz );
			for ( j = 0; j < ranges[i].numWeights; j++ ) out->influences[ranges[i].firstWeight + j].weight /= sums[i];
		}
	}
	return !r->failed;
}

static xmodel_t *XModel_LoadSurfaces( const byte *data, int size,
	char materials[XMODEL_MAX_SURFACES][MAX_QPATH], int numMaterials,
	const xmodelBone_t *bones, int numBones, int surfaceType,
	int ( *findShader )( const char *name ) ) {
	xmodelReader_t r = { data, size, 0, qfalse };
	xmodelSurface_t surfaces[XMODEL_MAX_SURFACES];
	int starts[XMODEL_MAX_SURFACES], i, j, total;
	float radius;
	xmodel_t *model;
	byte *next;
	if ( XModel_U16( &r ) != 14 || XModel_U16( &r ) != (unsigned)numMaterials ) return NULL;
	total = sizeof( *model ) + numMaterials * sizeof( xmodelRenderSurface_t ) + numBones * sizeof( xmodelBone_t );
	for ( i = 0; i < numMaterials; i++ ) {
		starts[i] = r.pos;
		if ( !XModel_ReadSurface( &r, &surfaces[i], bones, numBones, NULL ) ) return NULL;
		total += surfaces[i].numVerts * sizeof( xmodelVertex_t ) +
			surfaces[i].numTriangles * 3 * sizeof( int ) +
			surfaces[i].numVerts * sizeof( xmodelVertexWeights_t ) +
			surfaces[i].numWeights * sizeof( xmodelInfluence_t );
	}
	if ( r.failed || r.pos != r.size ) return NULL;
	/* All dimensions are bounded (32 * 999 vertices, four influences each,
	 * < 2000 triangles/surface, and 256 bones).
	 * Allocation and every output offset therefore fit a signed 32-bit int.
	 * Do not allocate permanent hunk space until all input is validated. */
	model = ri.Hunk_Alloc( total, h_low );
	memset( model, 0, total );
	model->dataSize = total;
	model->numSurfaces = numMaterials;
	model->surfaces = (xmodelRenderSurface_t *)( model + 1 );
	model->numBones = numBones;
	model->bones = (xmodelBone_t *)( model->surfaces + numMaterials );
	memcpy( model->bones, bones, numBones * sizeof( *bones ) );
	next = (byte *)( model->bones + numBones );
	VectorSet( model->bounds[0], FLT_MAX, FLT_MAX, FLT_MAX );
	VectorSet( model->bounds[1], -FLT_MAX, -FLT_MAX, -FLT_MAX );
	for ( i = 0; i < numMaterials; i++ ) {
		const xmodelSurface_t *in = &surfaces[i];
		xmodelRenderSurface_t *out = &model->surfaces[i];
		out->surfaceType = surfaceType;
		out->numVerts = in->numVerts;
		out->numIndexes = in->numTriangles * 3;
		out->verts = (xmodelVertex_t *)next;
		next += out->numVerts * sizeof( *out->verts );
		out->indexes = (int *)next;
		next += out->numIndexes * sizeof( *out->indexes );
		out->numWeights = in->numWeights;
		out->vertexWeights = (xmodelVertexWeights_t *)next;
		next += out->numVerts * sizeof( *out->vertexWeights );
		out->influences = (xmodelInfluence_t *)next;
		next += out->numWeights * sizeof( *out->influences );
		Q_strncpyz( out->material, materials[i], sizeof( out->material ) );
		r.pos = starts[i];
		XModel_ReadSurface( &r, &surfaces[i], bones, numBones, out );
		for ( j = 0; j < in->numVerts; j++ ) {
			xmodelVertex_t *v = &out->verts[j];
			AddPointToBounds( v->xyz, model->bounds[0], model->bounds[1] );
			radius = VectorLength( v->xyz );
			if ( radius > model->radius ) model->radius = radius;
		}
		out->shaderIndex = findShader( out->material );
	}
	return model;
}

static qboolean XModel_PoseValid( const orientation_t *pose ) {
	int i, j;
	if ( !XModel_PositionValid( pose->origin ) ) return qfalse;
	for ( i = 0; i < 3; i++ ) {
		for ( j = 0; j < 3; j++ ) if ( !XModel_Finite( pose->axis[i][j] ) ) return qfalse;
		if ( fabsf( DotProduct( pose->axis[i], pose->axis[i] ) - 1 ) > 0.002f ) return qfalse;
		for ( j = 0; j < i; j++ ) if ( fabsf( DotProduct( pose->axis[i], pose->axis[j] ) ) > 0.002f ) return qfalse;
	}
	return qtrue;
}

qboolean R_XModelSkinSurface( const xmodel_t *model,
	const xmodelRenderSurface_t *surface, const orientation_t *modelSpacePose,
	int numPoses, xmodelVertex_t *out, int outCount ) {
	int i, j, k;
	if ( !model || !surface || !out || !surface->verts || out == surface->verts ||
		outCount < surface->numVerts || surface->numVerts < 0 || surface->numVerts >= SHADER_MAX_VERTEXES || !model->bones ||
		model->numBones < 1 || model->numBones > XMODEL_MAX_BONES || !model->surfaces ||
		model->numSurfaces < 1 || model->numSurfaces > XMODEL_MAX_SURFACES ) return qfalse;
	/* Multiple entities share all cached surfaces. Reject even partial overlap
	 * with another surface, including the NULL-pose memcpy shortcut. */
	for ( i = 0; i < model->numSurfaces; i++ ) {
		const xmodelRenderSurface_t *cached = &model->surfaces[i];
		uintptr_t start = (uintptr_t)cached->verts, target = (uintptr_t)out;
		size_t bytes = cached->numVerts * sizeof( *out );
		size_t outBytes = surface->numVerts * sizeof( *out );
		if ( target >= start ? target - start < bytes : start - target < outBytes ) return qfalse;
	}
	if ( !modelSpacePose ) {
		memcpy( out, surface->verts, surface->numVerts * sizeof( *out ) );
		return qtrue;
	}
	if ( numPoses < model->numBones || !surface->vertexWeights || !surface->influences ) return qfalse;
	for ( i = 0; i < model->numBones; i++ ) if ( !XModel_PoseValid( &modelSpacePose[i] ) ) return qfalse;
	for ( i = 0; i < surface->numVerts; i++ ) {
		const xmodelVertex_t *bind = &surface->verts[i];
		const xmodelVertexWeights_t *range = &surface->vertexWeights[i];
		vec3_t xyz = { 0, 0, 0 }, normal = { 0, 0, 0 }, tangent = { 0, 0, 0 };
		vec3_t dominantNormal = { 0, 0, 0 }, dominantTangent = { 0, 0, 0 };
		float dominantWeight = -1, length;
		if ( range->firstWeight < 0 || range->numWeights < 1 || range->numWeights > XMODEL_MAX_INFLUENCES ||
			range->firstWeight > surface->numWeights - range->numWeights ) return qfalse;
		for ( j = 0; j < range->numWeights; j++ ) {
			const xmodelInfluence_t *w = &surface->influences[range->firstWeight + j];
			const orientation_t *pose, *rest;
			vec3_t local, world;
			if ( w->boneIndex < 0 || w->boneIndex >= model->numBones ||
				!XModel_Finite( w->weight ) || w->weight < 0 || w->weight > 1 ) return qfalse;
			pose = &modelSpacePose[w->boneIndex]; rest = &model->bones[w->boneIndex].bindPose;
			XModel_Transform( pose, w->offset, world );
			VectorMA( xyz, w->weight, world, xyz );
			/* Directions use pose * inverseBind, without translation. Only the
			 * primary local normal exists on disk; the bind direction supplies
			 * each secondary bone's local normal and GL2 tangent. */
			for ( k = 0; k < 3; k++ ) local[k] = DotProduct( bind->normal, rest->axis[k] );
			XModel_Rotate( pose, local, world ); VectorMA( normal, w->weight, world, normal );
			if ( w->weight > dominantWeight ) VectorCopy( world, dominantNormal );
			for ( k = 0; k < 3; k++ ) local[k] = DotProduct( bind->tangent, rest->axis[k] );
			XModel_Rotate( pose, local, world ); VectorMA( tangent, w->weight, world, tangent );
			if ( w->weight > dominantWeight ) {
				VectorCopy( world, dominantTangent );
				dominantWeight = w->weight;
			}
		}
		if ( !XModel_PositionValid( xyz ) ) return qfalse;
		length = VectorNormalize( normal );
		if ( !XModel_Finite( length ) ) return qfalse;
		if ( length < 0.000001f ) {
			/* Opposing valid influences can cancel a direction, while their
			 * animated position remains valid. Keep it inside the posed bounds. */
			VectorCopy( dominantNormal, normal );
			length = VectorNormalize( normal );
			if ( dominantWeight <= 0 || !XModel_Finite( length ) || length < 0.000001f ) return qfalse;
		}
		VectorMA( tangent, -DotProduct( tangent, normal ), normal, tangent );
		length = VectorNormalize( tangent );
		if ( !XModel_Finite( length ) ) return qfalse;
		if ( length < 0.000001f ) {
			VectorCopy( dominantTangent, tangent );
			VectorMA( tangent, -DotProduct( tangent, normal ), normal, tangent );
			length = VectorNormalize( tangent );
			if ( !XModel_Finite( length ) ) return qfalse;
			if ( length < 0.000001f ) PerpendicularVector( tangent, normal );
		}
		out[i] = *bind;
		VectorCopy( xyz, out[i].xyz ); VectorCopy( normal, out[i].normal );
		VectorCopy( tangent, out[i].tangent );
	}
	return qtrue;
}

int R_XModelGetPoseBoneTag( orientation_t *outTag, const xmodel_t *model,
	const orientation_t *pose, int startIndex, const char *name ) {
	int i;
	if ( !outTag ) return -1;
	VectorClear( outTag->origin ); AxisClear( outTag->axis );
	if ( !model || !model->bones || !name || !name[0] || startIndex < 0 ) return -1;
	for ( i = startIndex; i < model->numBones; i++ ) {
		if ( !Q_stricmp( model->bones[i].name, name ) ) {
			if ( pose && !XModel_PoseValid( &pose[i] ) ) return -1;
			*outTag = pose ? pose[i] : model->bones[i].bindPose;
			return i;
		}
	}
	return -1;
}

int R_XModelGetBoneTag( orientation_t *outTag, const xmodel_t *model,
	int startIndex, const char *name ) {
	return R_XModelGetPoseBoneTag( outTag, model, NULL, startIndex, name );
}

int R_XModelBuildPoseBoneLines( const xmodel_t *model, const orientation_t *pose,
	vec3_t *points, int capacity ) {
	int i, count = 0;
	if ( !model || !model->bones || !points || capacity < 0 ||
		model->numBones < 1 || model->numBones > XMODEL_MAX_BONES ) return 0;
	for ( i = 0; i < model->numBones; i++ ) {
		const xmodelBone_t *bone = &model->bones[i];
		if ( bone->parent < -1 || bone->parent >= i ||
			!XModel_PositionValid( pose ? pose[i].origin : bone->bindPose.origin ) ) return 0;
		if ( bone->parent >= 0 ) count += 2;
	}
	if ( capacity < count ) return 0;
	count = 0;
	for ( i = 0; i < model->numBones; i++ ) {
		const xmodelBone_t *bone = &model->bones[i];
		if ( bone->parent < 0 ) continue;
		VectorCopy( pose ? pose[bone->parent].origin : model->bones[bone->parent].bindPose.origin, points[count] );
		count++;
		VectorCopy( pose ? pose[i].origin : bone->bindPose.origin, points[count] );
		count++;
	}
	return count;
}

int R_XModelBuildBoneLines( const xmodel_t *model, vec3_t *points, int capacity ) {
	return R_XModelBuildPoseBoneLines( model, NULL, points, capacity );
}

qboolean R_XModelPoseBounds( const xmodel_t *model, const orientation_t *pose,
	int numPoses, vec3_t mins, vec3_t maxs, float *radius ) {
	vec3_t low, high;
	float radiusSquared = 0;
	int s, i, j;
	if ( !model || !mins || !maxs || !radius || !model->surfaces ||
		model->numSurfaces < 1 || model->numSurfaces > XMODEL_MAX_SURFACES ) return qfalse;
	if ( !pose ) {
		VectorCopy( model->bounds[0], mins ); VectorCopy( model->bounds[1], maxs );
		*radius = model->radius;
		return qtrue;
	}
	if ( !model->bones || model->numBones < 1 || model->numBones > XMODEL_MAX_BONES ||
		numPoses < model->numBones ) return qfalse;
	for ( i = 0; i < model->numBones; i++ ) if ( !XModel_PoseValid( &pose[i] ) ) return qfalse;
	ClearBounds( low, high );
	for ( s = 0; s < model->numSurfaces; s++ ) {
		const xmodelRenderSurface_t *surface = &model->surfaces[s];
		if ( surface->numVerts < 1 || surface->numVerts >= SHADER_MAX_VERTEXES ||
			!surface->vertexWeights || !surface->influences ) return qfalse;
		for ( i = 0; i < surface->numVerts; i++ ) {
			const xmodelVertexWeights_t *range = &surface->vertexWeights[i];
			vec3_t position = { 0, 0, 0 };
			float squared;
			if ( range->numWeights < 1 || range->numWeights > XMODEL_MAX_INFLUENCES ||
				range->firstWeight < 0 || range->firstWeight > surface->numWeights - range->numWeights ) return qfalse;
			for ( j = 0; j < range->numWeights; j++ ) {
				const xmodelInfluence_t *weight = &surface->influences[range->firstWeight + j];
				vec3_t point;
				if ( weight->boneIndex < 0 || weight->boneIndex >= model->numBones ||
					!XModel_Finite( weight->weight ) || weight->weight < 0 || weight->weight > 1 ) return qfalse;
				XModel_Transform( &pose[weight->boneIndex], weight->offset, point );
				VectorMA( position, weight->weight, point, position );
			}
			if ( !XModel_PositionValid( position ) ) return qfalse;
			AddPointToBounds( position, low, high );
			squared = DotProduct( position, position );
			if ( squared > radiusSquared ) radiusSquared = squared;
		}
	}
	VectorCopy( low, mins ); VectorCopy( high, maxs );
	*radius = sqrtf( radiusSquared );
	return qtrue;
}

qboolean R_XModelAnimationInfo( const xmodel_t *model, refAnimationInfo_t *info ) {
	if ( !info ) return qfalse;
	memset( info, 0, sizeof( *info ) );
	if ( !model || !model->animation ) return qfalse;
	*info = model->animation->info;
	return qtrue;
}

qboolean R_XModelAnimationMatches( const xmodel_t *model, const xmodel_t *base,
	const char *clip ) {
	char name[MAX_QPATH];
	if ( !model || !model->animation || !base || !R_XAnimNormalizeName( clip, name ) ) return qfalse;
	if ( base->baseModel ) base = base->baseModel;
	return model->baseModel == base && !Q_stricmp( model->animationName, name );
}

xmodel_t *R_XModelBindAnimation( const xmodel_t *base, const char *clip,
	refAnimationInfo_t *info ) {
	char name[MAX_QPATH];
	int mapping[XMODEL_MAX_BONES], i, matched = 0;
	xanim_t *animation;
	xmodel_t *model;
	if ( info ) memset( info, 0, sizeof( *info ) );
	if ( !base || !info || !R_XAnimNormalizeName( clip, name ) ) return NULL;
	if ( base->baseModel ) base = base->baseModel;
	if ( !base->bones || base->numBones < 1 || base->numBones > XMODEL_MAX_BONES ) return NULL;
	animation = R_LoadXAnim( name );
	if ( !animation ) return NULL;
	for ( i = 0; i < base->numBones; i++ ) {
		mapping[i] = R_XAnimFindBone( animation, base->bones[i].name );
		if ( mapping[i] >= 0 ) matched++;
	}
	if ( !matched ) {
		ri.Printf( PRINT_WARNING, "XModel: animation '%s' has no matching model bones\n", name );
		R_FreeXAnim( animation );
		return NULL;
	}
	/* Clip parsing and binding are complete before committing permanent hunk
	 * memory. The variant owns only its binding, never another geometry copy. */
	model = ri.Hunk_Alloc( sizeof( *model ) + base->numBones * sizeof( int ), h_low );
	*model = *base;
	model->baseModel = base;
	model->animation = R_XAnimRetain( animation );
	model->animationBoneMap = (int *)( model + 1 );
	memcpy( model->animationBoneMap, mapping, base->numBones * sizeof( int ) );
	Q_strncpyz( model->animationName, name, sizeof( model->animationName ) );
	model->dataSize = sizeof( *model ) + base->numBones * sizeof( int ) + animation->dataSize;
	*info = animation->info;
	R_FreeXAnim( animation );
	return model;
}

qboolean R_XModelSamplePose( const xmodel_t *model, int frame, int oldframe,
	float backlerp, orientation_t *out, int capacity ) {
	orientation_t sampled[XMODEL_MAX_BONES];
	int i, j;
	if ( !model || !model->bones || !out || model->numBones < 1 ||
		model->numBones > XMODEL_MAX_BONES || capacity < model->numBones ||
		!XModel_Finite( backlerp ) ) return qfalse;
	if ( model->animation && !model->animationBoneMap ) return qfalse;
	backlerp = Com_Clamp( 0, 1, backlerp );
	for ( i = 0; i < model->numBones; i++ ) {
		const xmodelBone_t *bone = &model->bones[i];
		orientation_t local = bone->localPose;
		if ( bone->parent < -1 || bone->parent >= i ) return qfalse;
		if ( model->animation && model->animationBoneMap[i] >= 0 &&
			!R_XAnimSampleLocal( model->animation, model->animationBoneMap[i],
				frame, oldframe, backlerp, &local ) ) return qfalse;
		if ( bone->parent < 0 ) sampled[i] = local;
		else {
			const orientation_t *parent = &sampled[bone->parent];
			XModel_Transform( parent, local.origin, sampled[i].origin );
			for ( j = 0; j < 3; j++ ) XModel_Rotate( parent, local.axis[j], sampled[i].axis[j] );
		}
		if ( !XModel_PoseValid( &sampled[i] ) ) return qfalse;
	}
	memcpy( out, sampled, model->numBones * sizeof( *out ) );
	return qtrue;
}

xmodel_t *R_LoadXModel( const char *name, int surfaceType,
	int ( *findShader )( const char *name ) ) {
	byte *model = NULL, *parts = NULL, *surfs = NULL;
	int modelSize, partsSize, surfSize, numMaterials = 0, numBones = 0;
	xmodelBone_t bones[XMODEL_MAX_BONES];
	char lod[MAX_QPATH], path[MAX_QPATH], origin[MAX_OSPATH];
	char materials[XMODEL_MAX_SURFACES][MAX_QPATH];
	xmodel_t *result = NULL;
	const char *reason = "invalid model header";
	if ( Q_stricmpn( name, "xmodel/", 7 ) || !name[7] ) return NULL;
	modelSize = ri.FS_ReadFile( name, (void **)&model );
	if ( !model ) return NULL;
	if ( !ri.FS_GetReadFileOriginPath ||
		!ri.FS_GetReadFileOriginPath( name, origin, sizeof( origin ) ) ||
		COM_DetectAssetGameFromPath( origin ) != ASSET_GAME_COD ) {
		ri.FS_FreeFile( model );
		return NULL;
	}
	if ( !XModel_Header( model, modelSize, lod, materials, &numMaterials ) ) goto done;
	if ( strlen( lod ) + 12 >= sizeof( path ) ) goto done;
	Com_sprintf( path, sizeof( path ), "xmodelparts/%s", lod );
	partsSize = ri.FS_ReadFile( path, (void **)&parts );
	reason = "invalid skeleton parts";
	if ( !parts || !XModel_Parts( parts, partsSize, bones, &numBones ) ) goto done;
	Com_sprintf( path, sizeof( path ), "xmodelsurfs/%s", lod );
	surfSize = ri.FS_ReadFile( path, (void **)&surfs );
	reason = "unsupported or invalid surfaces";
	if ( surfs ) result = XModel_LoadSurfaces( surfs, surfSize, materials, numMaterials, bones, numBones, surfaceType, findShader );
done:
	if ( surfs ) ri.FS_FreeFile( surfs );
	if ( parts ) ri.FS_FreeFile( parts );
	ri.FS_FreeFile( model );
	if ( !result ) ri.Printf( PRINT_DEVELOPER, "XModel skipped %s: %s\n", name, reason );
	return result;
}
