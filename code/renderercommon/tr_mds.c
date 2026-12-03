/*
===========================================================================
Copyright (C) 1999-2010 id Software LLC, a ZeniMax Media company.

Shared RTCW .mds (MDSW v4) skeletal model loader, compressed bone hierarchy
interpolation, LOD collapse, vertex skinning, and tag lookup used by both
renderergl1 and renderergl2.
===========================================================================
*/
#include "tr_common.h"
#include "tr_mds.h"

#define MDS_LL( x ) ( x ) = LittleLong( x )

typedef struct {
	const mdsHeader_t				*header;
	refEntity_t						lastEntity;
	qboolean						hasLastEntity;
	mdsBoneFrame_t					bones[MDS_MAX_BONES];
	mdsBoneFrame_t					rawBones[MDS_MAX_BONES];
	mdsBoneFrame_t					oldBones[MDS_MAX_BONES];
	byte							validBones[MDS_MAX_BONES];
	byte							newBones[MDS_MAX_BONES];
	int								collapse[MDS_MAX_VERTS];

	float							frontlerp, backlerp;
	float							torsoFrontlerp, torsoBacklerp;
	const mdsFrame_t				*frame;
	const mdsFrame_t				*oldFrame;
	const mdsFrame_t				*torsoFrame;
	const mdsFrame_t				*oldTorsoFrame;
	const mdsBoneInfo_t				*boneInfo;
	const mdsBoneFrameCompressed_t	*cBoneList;
	const mdsBoneFrameCompressed_t	*cOldBoneList;
	const mdsBoneFrameCompressed_t	*cBoneListTorso;
	const mdsBoneFrameCompressed_t	*cOldBoneListTorso;
	vec3_t							torsoParentOffset;
} mdsEvalState_t;

static mdsEvalState_t s_mdsState;

int R_MdsFrameStride( int numBones ) {
	return (int)( sizeof( mdsFrame_t ) - sizeof( mdsBoneFrameCompressed_t )
		+ numBones * sizeof( mdsBoneFrameCompressed_t ) );
}

const mdsFrame_t *R_MdsGetFrame( const mdsHeader_t *header, int frameIndex ) {
	int clamped;
	int stride;

	if ( !header || header->numFrames < 1 ) {
		return NULL;
	}
	clamped = frameIndex;
	if ( clamped < 0 ) {
		clamped = 0;
	} else if ( clamped >= header->numFrames ) {
		clamped = header->numFrames - 1;
	}
	stride = R_MdsFrameStride( header->numBones );
	return (const mdsFrame_t *)( (const byte *)header + header->ofsFrames + clamped * stride );
}

mdsHeader_t *R_MdsLoadHeader( const void *buffer, int filesize, const char *modName,
	int surfaceIdent, mdsShaderLookupFn_t findShaderIndex )
{
	const mdsHeader_t	*pinmodel;
	mdsHeader_t			*mds;
	mdsFrame_t			*frame;
	mdsSurface_t		*surf;
	mdsTriangle_t		*tri;
	mdsVertex_t			*v;
	mdsBoneInfo_t		*bi;
	mdsTag_t			*tag;
	int					*collapseMap;
	int					*boneref;
	int					ident, version, size, frameSize;
	int					i, j, k;
	int					surfOfs;

	if ( !buffer || filesize < (int)sizeof( mdsHeader_t ) ) {
		return NULL;
	}

	pinmodel = (const mdsHeader_t *)buffer;
	ident = LittleLong( pinmodel->ident );
	version = LittleLong( pinmodel->version );
	if ( ident != MDS_IDENT || version != MDS_VERSION ) {
		ri.Printf( PRINT_WARNING, "R_LoadMDS: %s has wrong ident/version (%i should be %i)\n",
			modName ? modName : "<mds>", version, MDS_VERSION );
		return NULL;
	}

	size = LittleLong( pinmodel->ofsEnd );
	if ( size < (int)sizeof( mdsHeader_t ) || size > filesize ) {
		ri.Printf( PRINT_WARNING, "R_LoadMDS: %s has invalid file size (%i vs %i)\n",
			modName ? modName : "<mds>", size, filesize );
		return NULL;
	}

	mds = (mdsHeader_t *)ri.Hunk_Alloc( size, h_low );
	Com_Memcpy( mds, buffer, size );

	MDS_LL( mds->ident );
	MDS_LL( mds->version );
	MDS_LL( mds->numFrames );
	MDS_LL( mds->numBones );
	MDS_LL( mds->numTags );
	MDS_LL( mds->numSurfaces );
	MDS_LL( mds->ofsFrames );
	MDS_LL( mds->ofsBones );
	MDS_LL( mds->ofsTags );
	MDS_LL( mds->ofsEnd );
	MDS_LL( mds->ofsSurfaces );
	mds->lodBias = LittleFloat( mds->lodBias );
	mds->lodScale = LittleFloat( mds->lodScale );
	MDS_LL( mds->torsoParent );

	if ( mds->numFrames < 1 || mds->numBones < 1 || mds->numBones > MDS_MAX_BONES ) {
		ri.Printf( PRINT_WARNING, "R_LoadMDS: %s has invalid frame/bone counts (%i frames, %i bones)\n",
			modName ? modName : "<mds>", mds->numFrames, mds->numBones );
		return NULL;
	}

	if ( LittleLong( 1 ) != 1 ) {
		frameSize = R_MdsFrameStride( mds->numBones );
		for ( i = 0; i < mds->numFrames; i++ ) {
			int numShorts = (int)( mds->numBones * sizeof( mdsBoneFrameCompressed_t ) / sizeof( short ) );
			frame = (mdsFrame_t *)( (byte *)mds + mds->ofsFrames + i * frameSize );
			frame->radius = LittleFloat( frame->radius );
			for ( j = 0; j < 3; j++ ) {
				frame->bounds[0][j] = LittleFloat( frame->bounds[0][j] );
				frame->bounds[1][j] = LittleFloat( frame->bounds[1][j] );
				frame->localOrigin[j] = LittleFloat( frame->localOrigin[j] );
				frame->parentOffset[j] = LittleFloat( frame->parentOffset[j] );
			}
			for ( j = 0; j < numShorts; j++ ) {
				( (short *)frame->bones )[j] = LittleShort( ( (short *)frame->bones )[j] );
			}
		}

		tag = (mdsTag_t *)( (byte *)mds + mds->ofsTags );
		for ( i = 0; i < mds->numTags; i++, tag++ ) {
			MDS_LL( tag->boneIndex );
			tag->torsoWeight = LittleFloat( tag->torsoWeight );
		}

		for ( i = 0; i < mds->numBones; i++ ) {
			bi = (mdsBoneInfo_t *)( (byte *)mds + mds->ofsBones + i * sizeof( mdsBoneInfo_t ) );
			MDS_LL( bi->parent );
			bi->torsoWeight = LittleFloat( bi->torsoWeight );
			bi->parentDist = LittleFloat( bi->parentDist );
			MDS_LL( bi->flags );
		}
	}

	surfOfs = mds->ofsSurfaces;
	for ( i = 0; i < mds->numSurfaces; i++ ) {
		if ( surfOfs < 0 || surfOfs + (int)sizeof( mdsSurface_t ) > size ) {
			ri.Printf( PRINT_WARNING, "R_LoadMDS: %s surface %i out of bounds\n",
				modName ? modName : "<mds>", i );
			return NULL;
		}
		surf = (mdsSurface_t *)( (byte *)mds + surfOfs );
		if ( LittleLong( 1 ) != 1 ) {
			MDS_LL( surf->ident );
			MDS_LL( surf->shaderIndex );
			MDS_LL( surf->minLod );
			MDS_LL( surf->ofsHeader );
			MDS_LL( surf->ofsCollapseMap );
			MDS_LL( surf->numTriangles );
			MDS_LL( surf->ofsTriangles );
			MDS_LL( surf->numVerts );
			MDS_LL( surf->ofsVerts );
			MDS_LL( surf->numBoneReferences );
			MDS_LL( surf->ofsBoneReferences );
			MDS_LL( surf->ofsEnd );
		}

		surf->ident = surfaceIdent;
		Q_strlwr( surf->name );

		if ( surf->numVerts >= MDS_MAX_VERTS ) {
			ri.Printf( PRINT_WARNING, "R_LoadMDS: %s surface %s exceeds MDS_MAX_VERTS (%i)\n",
				modName ? modName : "<mds>", surf->name, surf->numVerts );
			return NULL;
		}

		if ( surf->shader[0] && findShaderIndex ) {
			surf->shaderIndex = findShaderIndex( surf->shader );
		} else {
			surf->shaderIndex = 0;
		}

		if ( LittleLong( 1 ) != 1 ) {
			tri = (mdsTriangle_t *)( (byte *)surf + surf->ofsTriangles );
			for ( j = 0; j < surf->numTriangles; j++, tri++ ) {
				MDS_LL( tri->indexes[0] );
				MDS_LL( tri->indexes[1] );
				MDS_LL( tri->indexes[2] );
			}

			v = (mdsVertex_t *)( (byte *)surf + surf->ofsVerts );
			for ( j = 0; j < surf->numVerts; j++ ) {
				v->normal[0] = LittleFloat( v->normal[0] );
				v->normal[1] = LittleFloat( v->normal[1] );
				v->normal[2] = LittleFloat( v->normal[2] );
				v->texCoords[0] = LittleFloat( v->texCoords[0] );
				v->texCoords[1] = LittleFloat( v->texCoords[1] );
				v->numWeights = LittleLong( v->numWeights );
				v->fixedParent = LittleLong( v->fixedParent );
				v->fixedDist = LittleFloat( v->fixedDist );
				for ( k = 0; k < v->numWeights; k++ ) {
					v->weights[k].boneIndex = LittleLong( v->weights[k].boneIndex );
					v->weights[k].boneWeight = LittleFloat( v->weights[k].boneWeight );
					v->weights[k].offset[0] = LittleFloat( v->weights[k].offset[0] );
					v->weights[k].offset[1] = LittleFloat( v->weights[k].offset[1] );
					v->weights[k].offset[2] = LittleFloat( v->weights[k].offset[2] );
				}
				v = (mdsVertex_t *)&v->weights[v->numWeights];
			}

			collapseMap = (int *)( (byte *)surf + surf->ofsCollapseMap );
			for ( j = 0; j < surf->numVerts; j++, collapseMap++ ) {
				*collapseMap = LittleLong( *collapseMap );
			}

			boneref = (int *)( (byte *)surf + surf->ofsBoneReferences );
			for ( j = 0; j < surf->numBoneReferences; j++, boneref++ ) {
				*boneref = LittleLong( *boneref );
			}
		}

		if ( surf->ofsEnd <= 0 ) {
			break;
		}
		surfOfs += surf->ofsEnd;
	}

	return mds;
}

static float R_MdsProjectRadius( float r, const vec3_t location,
	const vec3_t viewOrigin, const vec3_t viewForward, const float projMatrix[16] )
{
	float c, dist, pr;
	vec3_t p;
	float projected[4];

	c = DotProduct( viewForward, viewOrigin );
	dist = DotProduct( viewForward, location ) - c;
	if ( dist <= 0.0f ) {
		return 0.0f;
	}

	p[0] = 0.0f;
	p[1] = (float)fabs( r );
	p[2] = -dist;

	projected[1] = p[0] * projMatrix[1] + p[1] * projMatrix[5] + p[2] * projMatrix[9] + projMatrix[13];
	projected[3] = p[0] * projMatrix[3] + p[1] * projMatrix[7] + p[2] * projMatrix[11] + projMatrix[15];
	if ( projected[3] == 0.0f ) {
		return 1.0f;
	}

	pr = projected[1] / projected[3];
	if ( pr > 1.0f ) {
		pr = 1.0f;
	}
	return pr;
}

float R_MdsCalcLod( const refEntity_t *refent, const vec3_t origin, float radius,
	float modelBias, float modelScale,
	const vec3_t viewOrigin, const vec3_t viewForward, const float projMatrix[16],
	float lodScaleCvar, float lodBiasCvar )
{
	float flod;
	float projectedRadius;

	(void)refent;
	projectedRadius = R_MdsProjectRadius( radius, origin, viewOrigin, viewForward, projMatrix );
	if ( projectedRadius != 0.0f ) {
		flod = projectedRadius * lodScaleCvar * modelScale;
	} else {
		flod = 1.0f;
	}

	flod -= 0.25f * lodBiasCvar + modelBias;
	if ( flod < 0.0f ) {
		flod = 0.0f;
	} else if ( flod > 1.0f ) {
		flod = 1.0f;
	}
	return flod;
}

static ID_INLINE void MdsMatrixTransformVector( const vec3_t in, const float mat[3][3], vec3_t out ) {
	out[0] = in[0] * mat[0][0] + in[1] * mat[0][1] + in[2] * mat[0][2];
	out[1] = in[0] * mat[1][0] + in[1] * mat[1][1] + in[2] * mat[1][2];
	out[2] = in[0] * mat[2][0] + in[1] * mat[2][1] + in[2] * mat[2][2];
}

static ID_INLINE void MdsScaledMatrixTransformVector( const vec3_t in, float s, const vec3_t mat[3], vec3_t out ) {
	out[0] = ( 1.0f - s ) * in[0] + s * ( in[0] * mat[0][0] + in[1] * mat[0][1] + in[2] * mat[0][2] );
	out[1] = ( 1.0f - s ) * in[1] + s * ( in[0] * mat[1][0] + in[1] * mat[1][1] + in[2] * mat[1][2] );
	out[2] = ( 1.0f - s ) * in[2] + s * ( in[0] * mat[2][0] + in[1] * mat[2][1] + in[2] * mat[2][2] );
}

static ID_INLINE void MdsAddScaledMatrixTransformVectorTranslate( const vec3_t in, float s,
	const float mat[3][3], const vec3_t trVec, vec3_t out )
{
	out[0] += s * ( in[0] * mat[0][0] + in[1] * mat[0][1] + in[2] * mat[0][2] + trVec[0] );
	out[1] += s * ( in[0] * mat[1][0] + in[1] * mat[1][1] + in[2] * mat[1][2] + trVec[1] );
	out[2] += s * ( in[0] * mat[2][0] + in[1] * mat[2][1] + in[2] * mat[2][2] + trVec[2] );
}

static ID_INLINE void MdsAngleVector( const vec3_t angles, vec3_t forward ) {
	float yawRad = angles[YAW] * ( (float)M_PI * 2.0f / 360.0f );
	float pitchRad = angles[PITCH] * ( (float)M_PI * 2.0f / 360.0f );
	float sy = (float)sin( yawRad );
	float cy = (float)cos( yawRad );
	float sp = (float)sin( pitchRad );
	float cp = (float)cos( pitchRad );

	forward[0] = cp * cy;
	forward[1] = cp * sy;
	forward[2] = -sp;
}

static ID_INLINE void MdsSlerpNormal( const vec3_t from, const vec3_t to, float tt, vec3_t out ) {
	float ft = 1.0f - tt;
	out[0] = from[0] * ft + to[0] * tt;
	out[1] = from[1] * ft + to[1] * tt;
	out[2] = from[2] * ft + to[2] * tt;
	VectorNormalize( out );
}

static ID_INLINE void MdsMatrix3Transpose( const vec3_t matrix[3], vec3_t transpose[3] ) {
	int i, j;
	for ( i = 0; i < 3; i++ ) {
		for ( j = 0; j < 3; j++ ) {
			transpose[i][j] = matrix[j][i];
		}
	}
}

static ID_INLINE void MdsMatrix4FromAxisPlusTranslation( const float axis[3][3], const vec3_t t, vec4_t dst[4] ) {
	int i, j;
	for ( i = 0; i < 3; i++ ) {
		for ( j = 0; j < 3; j++ ) {
			dst[i][j] = axis[i][j];
		}
		dst[3][i] = 0.0f;
		dst[i][3] = t[i];
	}
	dst[3][3] = 1.0f;
}

static ID_INLINE void MdsMatrix4FromScaledAxisPlusTranslation( const vec3_t axis[3], float scale, const vec3_t t, vec4_t dst[4] ) {
	int i, j;
	for ( i = 0; i < 3; i++ ) {
		for ( j = 0; j < 3; j++ ) {
			dst[i][j] = scale * axis[i][j];
			if ( i == j ) {
				dst[i][j] += 1.0f - scale;
			}
		}
		dst[3][i] = 0.0f;
		dst[i][3] = t[i];
	}
	dst[3][3] = 1.0f;
}

static ID_INLINE void MdsMatrix4MultiplyInto3x3AndTranslation( const vec4_t a[4], const vec4_t b[4],
	float dst[3][3], vec3_t t )
{
	dst[0][0] = a[0][0] * b[0][0] + a[0][1] * b[1][0] + a[0][2] * b[2][0] + a[0][3] * b[3][0];
	dst[0][1] = a[0][0] * b[0][1] + a[0][1] * b[1][1] + a[0][2] * b[2][1] + a[0][3] * b[3][1];
	dst[0][2] = a[0][0] * b[0][2] + a[0][1] * b[1][2] + a[0][2] * b[2][2] + a[0][3] * b[3][2];
	t[0]      = a[0][0] * b[0][3] + a[0][1] * b[1][3] + a[0][2] * b[2][3] + a[0][3] * b[3][3];

	dst[1][0] = a[1][0] * b[0][0] + a[1][1] * b[1][0] + a[1][2] * b[2][0] + a[1][3] * b[3][0];
	dst[1][1] = a[1][0] * b[0][1] + a[1][1] * b[1][1] + a[1][2] * b[2][1] + a[1][3] * b[3][1];
	dst[1][2] = a[1][0] * b[0][2] + a[1][1] * b[1][2] + a[1][2] * b[2][2] + a[1][3] * b[3][2];
	t[1]      = a[1][0] * b[0][3] + a[1][1] * b[1][3] + a[1][2] * b[2][3] + a[1][3] * b[3][3];

	dst[2][0] = a[2][0] * b[0][0] + a[2][1] * b[1][0] + a[2][2] * b[2][0] + a[2][3] * b[3][0];
	dst[2][1] = a[2][0] * b[0][1] + a[2][1] * b[1][1] + a[2][2] * b[2][1] + a[2][3] * b[3][1];
	dst[2][2] = a[2][0] * b[0][2] + a[2][1] * b[1][2] + a[2][2] * b[2][2] + a[2][3] * b[3][2];
	t[2]      = a[2][0] * b[0][3] + a[2][1] * b[1][3] + a[2][2] * b[2][3] + a[2][3] * b[3][3];
}

static void R_MdsCalcBoneSingle( const mdsHeader_t *header, int boneNum ) {
	const mdsBoneInfo_t				*thisBoneInfo;
	const mdsBoneFrameCompressed_t	*cBonePtr;
	const mdsBoneFrameCompressed_t	*cTBonePtr = NULL;
	mdsBoneFrame_t					*bonePtr;
	const mdsBoneFrame_t			*parentBone;
	qboolean						isTorso = qfalse;
	qboolean						fullTorso = qfalse;
	vec3_t							angles, tangles, vec, v2;
	int								j;

	thisBoneInfo = &s_mdsState.boneInfo[boneNum];
	if ( thisBoneInfo->torsoWeight ) {
		cTBonePtr = &s_mdsState.cBoneListTorso[boneNum];
		isTorso = qtrue;
		if ( thisBoneInfo->torsoWeight == 1.0f ) {
			fullTorso = qtrue;
		}
	}
	cBonePtr = &s_mdsState.cBoneList[boneNum];
	bonePtr = &s_mdsState.bones[boneNum];
	parentBone = ( thisBoneInfo->parent >= 0 ) ? &s_mdsState.bones[thisBoneInfo->parent] : NULL;

	if ( fullTorso ) {
		angles[0] = SHORT2ANGLE( cTBonePtr->angles[0] );
		angles[1] = SHORT2ANGLE( cTBonePtr->angles[1] );
		angles[2] = SHORT2ANGLE( cTBonePtr->angles[2] );
	} else {
		angles[0] = SHORT2ANGLE( cBonePtr->angles[0] );
		angles[1] = SHORT2ANGLE( cBonePtr->angles[1] );
		angles[2] = SHORT2ANGLE( cBonePtr->angles[2] );
		if ( isTorso ) {
			tangles[0] = SHORT2ANGLE( cTBonePtr->angles[0] );
			tangles[1] = SHORT2ANGLE( cTBonePtr->angles[1] );
			tangles[2] = SHORT2ANGLE( cTBonePtr->angles[2] );
			for ( j = 0; j < 3; j++ ) {
				float diff = tangles[j] - angles[j];
				if ( fabs( diff ) > 180.0f ) {
					diff = AngleNormalize180( diff );
				}
				angles[j] = angles[j] + thisBoneInfo->torsoWeight * diff;
			}
		}
	}
	AnglesToAxis( angles, bonePtr->matrix );

	if ( parentBone ) {
		if ( fullTorso ) {
			angles[0] = SHORT2ANGLE( cTBonePtr->ofsAngles[0] );
			angles[1] = SHORT2ANGLE( cTBonePtr->ofsAngles[1] );
			angles[2] = 0.0f;
			MdsAngleVector( angles, vec );
			VectorMA( parentBone->translation, thisBoneInfo->parentDist, vec, bonePtr->translation );
		} else {
			angles[0] = SHORT2ANGLE( cBonePtr->ofsAngles[0] );
			angles[1] = SHORT2ANGLE( cBonePtr->ofsAngles[1] );
			angles[2] = 0.0f;
			MdsAngleVector( angles, vec );
			if ( isTorso ) {
				tangles[0] = SHORT2ANGLE( cTBonePtr->ofsAngles[0] );
				tangles[1] = SHORT2ANGLE( cTBonePtr->ofsAngles[1] );
				tangles[2] = 0.0f;
				MdsAngleVector( tangles, v2 );
				MdsSlerpNormal( vec, v2, thisBoneInfo->torsoWeight, vec );
			}
			VectorMA( parentBone->translation, thisBoneInfo->parentDist, vec, bonePtr->translation );
		}
	} else {
		VectorCopy( s_mdsState.frame->parentOffset, bonePtr->translation );
	}

	if ( boneNum == header->torsoParent ) {
		VectorCopy( bonePtr->translation, s_mdsState.torsoParentOffset );
	}

	s_mdsState.validBones[boneNum] = 1;
	s_mdsState.rawBones[boneNum] = *bonePtr;
	s_mdsState.newBones[boneNum] = 1;
}

static void R_MdsCalcBoneLerp( const mdsHeader_t *header, int boneNum ) {
	const mdsBoneInfo_t				*thisBoneInfo;
	const mdsBoneFrameCompressed_t	*cBonePtr, *cOldBonePtr;
	const mdsBoneFrameCompressed_t	*cTBonePtr = NULL, *cOldTBonePtr = NULL;
	mdsBoneFrame_t					*bonePtr;
	const mdsBoneFrame_t			*parentBone;
	qboolean						isTorso = qfalse;
	qboolean						fullTorso = qfalse;
	vec3_t							angles, tangles, vec, v2, dir;
	int								j;

	thisBoneInfo = &s_mdsState.boneInfo[boneNum];
	parentBone = ( thisBoneInfo->parent >= 0 ) ? &s_mdsState.bones[thisBoneInfo->parent] : NULL;

	if ( thisBoneInfo->torsoWeight ) {
		cTBonePtr = &s_mdsState.cBoneListTorso[boneNum];
		cOldTBonePtr = &s_mdsState.cOldBoneListTorso[boneNum];
		isTorso = qtrue;
		if ( thisBoneInfo->torsoWeight == 1.0f ) {
			fullTorso = qtrue;
		}
	}
	cBonePtr = &s_mdsState.cBoneList[boneNum];
	cOldBonePtr = &s_mdsState.cOldBoneList[boneNum];
	bonePtr = &s_mdsState.bones[boneNum];
	s_mdsState.newBones[boneNum] = 1;

	if ( fullTorso ) {
		for ( j = 0; j < 3; j++ ) {
			float a1 = SHORT2ANGLE( cTBonePtr->angles[j] );
			float a2 = SHORT2ANGLE( cOldTBonePtr->angles[j] );
			angles[j] = a1 - s_mdsState.torsoBacklerp * AngleNormalize180( a1 - a2 );
		}
	} else {
		for ( j = 0; j < 3; j++ ) {
			float a1 = SHORT2ANGLE( cBonePtr->angles[j] );
			float a2 = SHORT2ANGLE( cOldBonePtr->angles[j] );
			angles[j] = a1 - s_mdsState.backlerp * AngleNormalize180( a1 - a2 );
		}
		if ( isTorso ) {
			for ( j = 0; j < 3; j++ ) {
				float a1 = SHORT2ANGLE( cTBonePtr->angles[j] );
				float a2 = SHORT2ANGLE( cOldTBonePtr->angles[j] );
				float diff;
				tangles[j] = a1 - s_mdsState.torsoBacklerp * AngleNormalize180( a1 - a2 );
				diff = tangles[j] - angles[j];
				if ( fabs( diff ) > 180.0f ) {
					diff = AngleNormalize180( diff );
				}
				angles[j] = angles[j] + thisBoneInfo->torsoWeight * diff;
			}
		}
	}
	AnglesToAxis( angles, bonePtr->matrix );

	if ( parentBone ) {
		const short *sh = fullTorso ? cTBonePtr->ofsAngles : cBonePtr->ofsAngles;
		const short *sh2 = fullTorso ? cOldTBonePtr->ofsAngles : cOldBonePtr->ofsAngles;

		angles[0] = SHORT2ANGLE( sh[0] );
		angles[1] = SHORT2ANGLE( sh[1] );
		angles[2] = 0.0f;
		MdsAngleVector( angles, v2 );

		angles[0] = SHORT2ANGLE( sh2[0] );
		angles[1] = SHORT2ANGLE( sh2[1] );
		angles[2] = 0.0f;
		MdsAngleVector( angles, vec );

		MdsSlerpNormal( vec, v2, fullTorso ? s_mdsState.torsoFrontlerp : s_mdsState.frontlerp, dir );

		if ( !fullTorso && isTorso ) {
			angles[0] = SHORT2ANGLE( cTBonePtr->ofsAngles[0] );
			angles[1] = SHORT2ANGLE( cTBonePtr->ofsAngles[1] );
			angles[2] = 0.0f;
			MdsAngleVector( angles, v2 );

			angles[0] = SHORT2ANGLE( cOldTBonePtr->ofsAngles[0] );
			angles[1] = SHORT2ANGLE( cOldTBonePtr->ofsAngles[1] );
			angles[2] = 0.0f;
			MdsAngleVector( angles, vec );

			MdsSlerpNormal( vec, v2, s_mdsState.torsoFrontlerp, v2 );
			MdsSlerpNormal( dir, v2, thisBoneInfo->torsoWeight, dir );
		}

		VectorMA( parentBone->translation, thisBoneInfo->parentDist, dir, bonePtr->translation );
	} else {
		bonePtr->translation[0] = s_mdsState.frontlerp * s_mdsState.frame->parentOffset[0]
			+ s_mdsState.backlerp * s_mdsState.oldFrame->parentOffset[0];
		bonePtr->translation[1] = s_mdsState.frontlerp * s_mdsState.frame->parentOffset[1]
			+ s_mdsState.backlerp * s_mdsState.oldFrame->parentOffset[1];
		bonePtr->translation[2] = s_mdsState.frontlerp * s_mdsState.frame->parentOffset[2]
			+ s_mdsState.backlerp * s_mdsState.oldFrame->parentOffset[2];
	}

	if ( boneNum == header->torsoParent ) {
		VectorCopy( bonePtr->translation, s_mdsState.torsoParentOffset );
	}

	s_mdsState.validBones[boneNum] = 1;
	s_mdsState.rawBones[boneNum] = *bonePtr;
	s_mdsState.newBones[boneNum] = 1;
}

static void R_MdsEnsureBone( const mdsHeader_t *header, int boneNum, qboolean interpolated ) {
	int parent;

	if ( boneNum < 0 || boneNum >= header->numBones ) {
		return;
	}
	if ( s_mdsState.validBones[boneNum] ) {
		s_mdsState.bones[boneNum] = s_mdsState.rawBones[boneNum];
		return;
	}
	parent = s_mdsState.boneInfo[boneNum].parent;
	if ( parent >= 0 && !s_mdsState.validBones[parent] && !s_mdsState.newBones[parent] ) {
		R_MdsEnsureBone( header, parent, interpolated );
	}
	if ( interpolated ) {
		R_MdsCalcBoneLerp( header, boneNum );
	} else {
		R_MdsCalcBoneSingle( header, boneNum );
	}
}

void R_MdsCalcBones( const mdsHeader_t *header, const refEntity_t *refent,
	const int *boneList, int numBones )
{
	int			i;
	float		torsoWeight = 0.0f;
	vec3_t		inTorsoAxis[3];
	vec3_t		torsoAxis[3];
	vec3_t		tmpAxis[3];
	vec4_t		m1[4], m2[4];
	vec3_t		t;
	qboolean	interpolated;

	if ( !header || !refent || numBones <= 0 ) {
		return;
	}

	if ( !s_mdsState.hasLastEntity || s_mdsState.header != header
		|| memcmp( &s_mdsState.lastEntity, refent, sizeof( refEntity_t ) ) != 0 ) {
		Com_Memset( s_mdsState.validBones, 0, header->numBones );
		s_mdsState.header = header;
		s_mdsState.lastEntity = *refent;
		s_mdsState.hasLastEntity = qtrue;
	}

	Com_Memset( s_mdsState.newBones, 0, header->numBones );

	if ( refent->oldframe == refent->frame ) {
		s_mdsState.backlerp = 0.0f;
		s_mdsState.frontlerp = 1.0f;
	} else {
		s_mdsState.backlerp = refent->backlerp;
		s_mdsState.frontlerp = 1.0f - s_mdsState.backlerp;
	}

	if ( refent->oldTorsoFrame == refent->torsoFrame ) {
		s_mdsState.torsoBacklerp = 0.0f;
		s_mdsState.torsoFrontlerp = 1.0f;
	} else {
		s_mdsState.torsoBacklerp = refent->torsoBacklerp;
		s_mdsState.torsoFrontlerp = 1.0f - s_mdsState.torsoBacklerp;
	}

	s_mdsState.frame = R_MdsGetFrame( header, refent->frame );
	s_mdsState.oldFrame = R_MdsGetFrame( header, refent->oldframe );
	s_mdsState.torsoFrame = R_MdsGetFrame( header, refent->torsoFrame );
	s_mdsState.oldTorsoFrame = R_MdsGetFrame( header, refent->oldTorsoFrame );

	s_mdsState.cBoneList = s_mdsState.frame->bones;
	s_mdsState.cOldBoneList = s_mdsState.oldFrame->bones;
	s_mdsState.cBoneListTorso = s_mdsState.torsoFrame->bones;
	s_mdsState.cOldBoneListTorso = s_mdsState.oldTorsoFrame->bones;
	s_mdsState.boneInfo = (const mdsBoneInfo_t *)( (const byte *)header + header->ofsBones );

	/* Auto-identity fallback when caller zero-initialized refent without setting torsoAxis */
	if ( VectorLengthSquared( refent->torsoAxis[0] ) < 0.001f
		&& VectorLengthSquared( refent->torsoAxis[1] ) < 0.001f
		&& VectorLengthSquared( refent->torsoAxis[2] ) < 0.001f ) {
		AxisClear( inTorsoAxis );
	} else {
		AxisCopy( refent->torsoAxis, inTorsoAxis );
	}
	MdsMatrix3Transpose( (const vec3_t *)inTorsoAxis, torsoAxis );

	interpolated = ( s_mdsState.backlerp != 0.0f || s_mdsState.torsoBacklerp != 0.0f ) ? qtrue : qfalse;

	/* Ensure torsoParent is computed if any torso-weighted bone is referenced */
	if ( header->torsoParent >= 0 && header->torsoParent < header->numBones ) {
		R_MdsEnsureBone( header, header->torsoParent, interpolated );
	}

	for ( i = 0; i < numBones; i++ ) {
		R_MdsEnsureBone( header, boneList[i], interpolated );
	}

	for ( i = 0; i < numBones; i++ ) {
		int bi = boneList[i];
		const mdsBoneInfo_t *thisBoneInfo;
		mdsBoneFrame_t *bonePtr;

		if ( bi < 0 || bi >= header->numBones ) {
			continue;
		}
		thisBoneInfo = &s_mdsState.boneInfo[bi];
		bonePtr = &s_mdsState.bones[bi];

		if ( thisBoneInfo->torsoWeight > 0.0f ) {
			if ( !s_mdsState.newBones[bi] ) {
				s_mdsState.bones[bi] = s_mdsState.oldBones[bi];
				continue;
			}
			if ( !( thisBoneInfo->flags & BONEFLAG_TAG ) ) {
				VectorSubtract( bonePtr->translation, s_mdsState.torsoParentOffset, t );
				MdsMatrix4FromAxisPlusTranslation( (const float (*)[3])bonePtr->matrix, t, m1 );
				if ( torsoWeight != thisBoneInfo->torsoWeight ) {
					MdsMatrix4FromScaledAxisPlusTranslation( (const vec3_t *)torsoAxis,
						thisBoneInfo->torsoWeight, s_mdsState.torsoParentOffset, m2 );
					torsoWeight = thisBoneInfo->torsoWeight;
				}
				MdsMatrix4MultiplyInto3x3AndTranslation( (const vec4_t *)m2, (const vec4_t *)m1,
					bonePtr->matrix, bonePtr->translation );
			} else {
				MdsScaledMatrixTransformVector( bonePtr->matrix[0], thisBoneInfo->torsoWeight, (const vec3_t *)torsoAxis, tmpAxis[0] );
				MdsScaledMatrixTransformVector( bonePtr->matrix[1], thisBoneInfo->torsoWeight, (const vec3_t *)torsoAxis, tmpAxis[1] );
				MdsScaledMatrixTransformVector( bonePtr->matrix[2], thisBoneInfo->torsoWeight, (const vec3_t *)torsoAxis, tmpAxis[2] );
				Com_Memcpy( bonePtr->matrix, tmpAxis, sizeof( tmpAxis ) );

				VectorSubtract( bonePtr->translation, s_mdsState.torsoParentOffset, t );
				MdsScaledMatrixTransformVector( t, thisBoneInfo->torsoWeight, (const vec3_t *)torsoAxis, bonePtr->translation );
				VectorAdd( bonePtr->translation, s_mdsState.torsoParentOffset, bonePtr->translation );
			}
		}
	}

	Com_Memcpy( s_mdsState.oldBones, s_mdsState.bones, sizeof( s_mdsState.bones[0] ) * header->numBones );
}

int R_MdsTessellateSurface( const mdsSurface_t *surface, const refEntity_t *refent,
	float lodScale, int maxTessVerts, int maxTessIndexes,
	int baseVertex, int baseIndex,
	unsigned int *tessIndexes, int *ioNumIndexes,
	float *outXyzStride4, float *outNormalsStride4,
	float *outTexCoords, int texCoordStrideFloats )
{
	const mdsHeader_t	*header;
	const int			*boneList;
	const int			*collapseMap;
	const int			*triangles;
	const mdsVertex_t	*v;
	int					renderCount;
	int					indexes;
	int					j, k;
	unsigned int		*pIndexes;

	header = (const mdsHeader_t *)( (const byte *)surface + surface->ofsHeader );
	boneList = (const int *)( (const byte *)surface + surface->ofsBoneReferences );

	R_MdsCalcBones( header, refent, boneList, surface->numBoneReferences );

	renderCount = (int)( (float)surface->numVerts * lodScale );
	if ( renderCount < surface->minLod ) {
		renderCount = surface->minLod;
	}
	if ( renderCount > surface->numVerts ) {
		renderCount = surface->numVerts;
	}
	if ( renderCount <= 0 || baseVertex + renderCount > maxTessVerts
		|| baseIndex + surface->numTriangles * 3 > maxTessIndexes ) {
		return 0;
	}

	collapseMap = (const int *)( (const byte *)surface + surface->ofsCollapseMap );
	triangles = (const int *)( (const byte *)surface + surface->ofsTriangles );
	indexes = surface->numTriangles * 3;
	pIndexes = &tessIndexes[baseIndex];

	if ( renderCount == surface->numVerts ) {
		for ( j = 0; j < indexes; j++ ) {
			pIndexes[j] = (unsigned int)( baseVertex + triangles[j] );
		}
		*ioNumIndexes += indexes;
	} else {
		for ( j = 0; j < renderCount; j++ ) {
			s_mdsState.collapse[j] = j;
		}
		for ( j = renderCount; j < surface->numVerts; j++ ) {
			s_mdsState.collapse[j] = s_mdsState.collapse[collapseMap[j]];
		}
		for ( j = 0; j < indexes; j += 3 ) {
			int p0 = s_mdsState.collapse[triangles[j + 0]];
			int p1 = s_mdsState.collapse[triangles[j + 1]];
			int p2 = s_mdsState.collapse[triangles[j + 2]];
			if ( p0 == p1 || p1 == p2 || p2 == p0 ) {
				continue;
			}
			*pIndexes++ = (unsigned int)( baseVertex + p0 );
			*pIndexes++ = (unsigned int)( baseVertex + p1 );
			*pIndexes++ = (unsigned int)( baseVertex + p2 );
			*ioNumIndexes += 3;
		}
	}

	v = (const mdsVertex_t *)( (const byte *)surface + surface->ofsVerts );
	for ( j = 0; j < renderCount; j++ ) {
		float *dstXyz = outXyzStride4 + j * 4;
		float *dstNrm = outNormalsStride4 + j * 4;
		float *dstSt = outTexCoords + j * texCoordStrideFloats;
		const mdsWeight_t *w = v->weights;

		dstXyz[0] = 0.0f;
		dstXyz[1] = 0.0f;
		dstXyz[2] = 0.0f;
		dstXyz[3] = 1.0f;

		for ( k = 0; k < v->numWeights; k++, w++ ) {
			const mdsBoneFrame_t *bone = &s_mdsState.bones[w->boneIndex];
			MdsAddScaledMatrixTransformVectorTranslate( w->offset, w->boneWeight,
				(const float (*)[3])bone->matrix, bone->translation, dstXyz );
		}

		if ( v->numWeights > 0 ) {
			MdsMatrixTransformVector( v->normal,
				(const float (*)[3])s_mdsState.bones[v->weights[0].boneIndex].matrix, dstNrm );
		} else {
			VectorCopy( v->normal, dstNrm );
		}
		dstNrm[3] = 0.0f;

		dstSt[0] = v->texCoords[0];
		dstSt[1] = v->texCoords[1];

		v = (const mdsVertex_t *)&v->weights[v->numWeights];
	}

	return renderCount;
}

static void R_MdsRecursiveBoneListAdd( int bi, int *boneList, int *numBones, const mdsBoneInfo_t *boneInfoList ) {
	if ( boneInfoList[bi].parent >= 0 ) {
		R_MdsRecursiveBoneListAdd( boneInfoList[bi].parent, boneList, numBones, boneInfoList );
	}
	boneList[( *numBones )++] = bi;
}

int R_MdsGetBoneTag( orientation_t *outTag, const mdsHeader_t *mds,
	int startTagIndex, const refEntity_t *refent, const char *tagName )
{
	int					i;
	const mdsTag_t		*pTag;
	const mdsBoneInfo_t	*boneInfoList;
	int					boneList[MDS_MAX_BONES];
	int					numBones = 0;

	if ( !outTag ) {
		return -1;
	}
	if ( !mds || !refent || !tagName || startTagIndex < 0 || startTagIndex >= mds->numTags ) {
		AxisClear( outTag->axis );
		VectorClear( outTag->origin );
		return -1;
	}

	pTag = (const mdsTag_t *)( (const byte *)mds + mds->ofsTags ) + startTagIndex;
	for ( i = startTagIndex; i < mds->numTags; i++, pTag++ ) {
		if ( !Q_stricmp( pTag->name, tagName ) ) {
			break;
		}
	}
	if ( i >= mds->numTags ) {
		AxisClear( outTag->axis );
		VectorClear( outTag->origin );
		return -1;
	}

	boneInfoList = (const mdsBoneInfo_t *)( (const byte *)mds + mds->ofsBones );
	R_MdsRecursiveBoneListAdd( pTag->boneIndex, boneList, &numBones, boneInfoList );
	R_MdsCalcBones( mds, refent, boneList, numBones );

	Com_Memcpy( outTag->axis, s_mdsState.bones[pTag->boneIndex].matrix, sizeof( outTag->axis ) );
	VectorCopy( s_mdsState.bones[pTag->boneIndex].translation, outTag->origin );
	return i;
}

int R_MdsLerpTagSimple( orientation_t *outTag, const mdsHeader_t *mds,
	int startFrame, int endFrame, float frac, const char *tagName )
{
	refEntity_t tmpEnt;

	Com_Memset( &tmpEnt, 0, sizeof( tmpEnt ) );
	tmpEnt.oldframe = startFrame;
	tmpEnt.frame = endFrame;
	tmpEnt.backlerp = 1.0f - frac;
	tmpEnt.oldTorsoFrame = startFrame;
	tmpEnt.torsoFrame = endFrame;
	tmpEnt.torsoBacklerp = 1.0f - frac;
	AxisClear( tmpEnt.axis );
	AxisClear( tmpEnt.torsoAxis );

	return ( R_MdsGetBoneTag( outTag, mds, 0, &tmpEnt, tagName ) >= 0 ) ? qtrue : qfalse;
}
