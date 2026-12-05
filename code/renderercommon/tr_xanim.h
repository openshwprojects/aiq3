#ifndef TR_XANIM_H
#define TR_XANIM_H

#include "../qcommon/q_shared.h"
#include "tr_types.h"

#define XANIM_MAX_BONES 256

/* Tracks retain validated native key indices/values in the file block. */
typedef struct {
	int numKeys, indexOffset, valueOffset, indexBytes;
	qboolean simple, flip;
} xanimTrack_t;

typedef struct {
	char name[MAX_QPATH];
	xanimTrack_t rotation, translation;
} xanimBone_t;

typedef struct {
	char name[MAX_QPATH];
	int frame;
} xanimNotify_t;

typedef struct xanim_s {
	refAnimationInfo_t info;
	int numBones, numNotifies, flags, dataSize, fileSize;
	xanimBone_t *bones;
	xanimNotify_t *notifies;
	xanimTrack_t deltaRotation, deltaTranslation;
	byte *fileData;
} xanim_t;

/* Canonical extensionless xanim/name; bare clip names are also accepted. */
qboolean R_XAnimNormalizeName( const char *name, char out[MAX_QPATH] );

/* Load returns one temporary ri.Malloc allocation, after complete validation.
 * Retain copies it to permanent hunk memory only after model binding succeeds.
 * Free is for the temporary allocation, never the retained hunk copy. */
xanim_t *R_LoadXAnim( const char *canonicalName );
void R_FreeXAnim( xanim_t *animation );
xanim_t *R_XAnimRetain( const xanim_t *animation );
int R_XAnimFindBone( const xanim_t *animation, const char *name );

/* Sample named parent-local channels: rotations are absolute; translations are
 * offsets added to the supplied bind-local origin. Supply the original bind
 * transform on each call; absent components retain it. Frames are sample
 * indices, backlerp weights oldframe (0..1).
 * Root-motion delta tracks and notetracks are retained, but not applied/fired.
 * Invalid input leaves inOutLocal unchanged. */
qboolean R_XAnimSampleLocal( const xanim_t *animation, int channel,
	int frame, int oldframe, float backlerp, orientation_t *inOutLocal );

#endif
