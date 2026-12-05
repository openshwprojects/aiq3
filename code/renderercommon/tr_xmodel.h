#ifndef TR_XMODEL_H
#define TR_XMODEL_H

#include "../qcommon/q_shared.h"

#define XMODEL_MAX_SURFACES 32
#define XMODEL_MAX_BONES 256
#define XMODEL_MAX_INFLUENCES 4

typedef struct {
	char name[MAX_QPATH];
	int parent;
	byte flags; /* Retained per-bone trailer metadata; interpretation is unused. */
	orientation_t localPose, bindPose;
	vec3_t bounds[2];
} xmodelBone_t;

typedef struct {
	int boneIndex;
	float weight;
	vec3_t offset; /* Authored position in this influence bone's local space. */
} xmodelInfluence_t;

typedef struct {
	int firstWeight, numWeights;
} xmodelVertexWeights_t;

typedef struct {
	vec3_t xyz;
	vec3_t normal;
	vec2_t st;
	vec4_t tangent;		/* GL2 derives this from the native UV topology at load. */
} xmodelVertex_t;

typedef struct {
	int surfaceType;
	int numVerts, numIndexes;
	int shaderIndex;
	char material[MAX_QPATH];
	xmodelVertex_t *verts;
	int *indexes;
	int numWeights;
	xmodelVertexWeights_t *vertexWeights;
	xmodelInfluence_t *influences;
} xmodelRenderSurface_t;

typedef struct {
	int numSurfaces, dataSize;
	vec3_t bounds[2];
	float radius;
	xmodelRenderSurface_t *surfaces;
	int numBones;
	xmodelBone_t *bones;
} xmodel_t;

/* CoD1 v14 LOD0, retained hierarchy and authored bone-local influences.
 * verts contains cached bind-pose geometry for current renderer submission.
 * Nothing is translated to another disk model format; XAnim is separate. */
xmodel_t *R_LoadXModel( const char *name, int surfaceType,
	int ( *findShader )( const char *name ) );

/* Poses are model-space rigid transforms, one per bone. NULL copies the bind
 * cache. Output must be separate from the shared model's cached vertices.
 * On failure the output contents are unspecified. */
qboolean R_XModelSkinSurface( const xmodel_t *model,
	const xmodelRenderSurface_t *surface, const orientation_t *modelSpacePose,
	int numPoses, xmodelVertex_t *out, int outCount );

/* Bind-pose bone attachment; returns the matching bone index, or -1. */
int R_XModelGetBoneTag( orientation_t *outTag, const xmodel_t *model,
	int startIndex, const char *name );

/* Model-space bind-pose parent/child line endpoints for renderer debugging.
 * Returns an even vertex count, or zero for no links/invalid input/short output.
 * Invalid input and insufficient capacity leave the output untouched. */
int R_XModelBuildBoneLines( const xmodel_t *model, vec3_t *points, int capacity );

#endif
