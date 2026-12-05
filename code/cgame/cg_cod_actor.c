/*
===========================================================================
Copyright (C) 2026 aiq3 contributors

This file is part of Quake III Arena source code and is distributed under
the GNU General Public License, version 2 or (at your option) any later version.
===========================================================================
*/
#include "cg_local.h"
#include "../game/bg_cod_actor.h"

#define COD_ACTOR_IDLE_PARTS 3 /* body, head, gear; helmet stays rigid */

typedef struct {
	qboolean attempted;
	qhandle_t base[COD_ACTOR_IDLE_PARTS];
	qhandle_t model[COD_ACTOR_IDLE_PARTS];
	refAnimationInfo_t info;
} cgCodIdle_t;

static qboolean CG_CodIdleInfoValid( const refAnimationInfo_t *info ) {
	/* CoD v14 stores an integer U16 frame rate and U16 loop interval count.
	 * Reject before the float-to-int conversion, including NaN and infinity. */
	return info && info->numFrames > 0 && info->numFrames <= 65536 &&
		info->loopFrames > 0 && info->loopFrames <= 65535 &&
		info->loopFrames <= info->numFrames &&
		info->frameRate > 0 && info->frameRate <= 65535 &&
		info->frameRate == (int)info->frameRate;
}

/* Positive and negative result caching avoids per-frame loads of a missing
 * clip. Publish handles only when the complete deforming assembly is ready;
 * the caller can keep showing the coherent bind-pose assembly on failure. */
static qboolean CG_CodIdlePrepare( cgCodIdle_t *cache,
	const qhandle_t base[COD_ACTOR_IDLE_PARTS] ) {
	qhandle_t models[COD_ACTOR_IDLE_PARTS];
	refAnimationInfo_t first, info;
	int i;
	if ( !cache || !base ) return qfalse;
	for ( i = 0; i < COD_ACTOR_IDLE_PARTS; i++ ) if ( base[i] <= 0 ) return qfalse;
	if ( cache->attempted ) {
		for ( i = 0; i < COD_ACTOR_IDLE_PARTS; i++ ) {
			if ( cache->base[i] != base[i] ) break;
		}
		if ( i == COD_ACTOR_IDLE_PARTS ) return cache->model[0] != 0;
	}
	memset( cache, 0, sizeof( *cache ) );
	cache->attempted = qtrue;
	memcpy( cache->base, base, sizeof( cache->base ) );
	memset( &first, 0, sizeof( first ) );
	for ( i = 0; i < COD_ACTOR_IDLE_PARTS; i++ ) {
		memset( &info, 0, sizeof( info ) );
		models[i] = trap_R_RegisterModelAnimation( base[i], COD_ACTOR_IDLE_CLIP, &info );
		if ( !models[i] || !CG_CodIdleInfoValid( &info ) || ( i &&
			( info.numFrames != first.numFrames || info.loopFrames != first.loopFrames ||
			info.frameRate != first.frameRate ) ) ) {
			CG_Printf( "CoD actor: idle animation unavailable for part %d; retaining bind pose.\n", i );
			return qfalse;
		}
		if ( !i ) first = info;
	}
	memcpy( cache->model, models, sizeof( models ) );
	cache->info = first;
	return qtrue;
}

/* Absolute server-time phase survives PVS gaps and demo seeks without local
 * accumulated state. Integer remainder arithmetic retains millisecond phase
 * even after long uptime; all products fit U32 for validated v14 metadata. */
static qboolean CG_CodIdleFrame( refEntity_t *entity,
	const refAnimationInfo_t *info, int now, int startTime ) {
	unsigned elapsed, rate, ticks, wholeFrames;
	int low, high;
	float fraction;
	if ( !entity || !CG_CodIdleInfoValid( info ) ) return qfalse;
	elapsed = (unsigned)now - (unsigned)startTime;
	/* A future spawn or rewind before spawn is frame zero. Unsigned subtraction
	 * also handles the signed-clock boundary without undefined overflow. */
	if ( elapsed > 0x7fffffffU ) elapsed = 0;
	rate = (unsigned)(int)info->frameRate;
	ticks = ( elapsed % 1000U ) * rate;
	wholeFrames = ( ( elapsed / 1000U ) % (unsigned)info->loopFrames ) * rate + ticks / 1000U;
	low = (int)( wholeFrames % (unsigned)info->loopFrames );
	fraction = ( ticks % 1000U ) * 0.001f;
	high = low + 1;
	if ( high >= info->numFrames ) high = 0;
	entity->oldframe = low;
	entity->frame = fraction > 0 ? high : low;
	entity->backlerp = fraction > 0 ? 1 - fraction : 0;
	return qtrue;
}

/* Call after constructing all three bind-model entities, before attachment or
 * any scene submission. Failure leaves the whole visible assembly untouched.
 * Helmet is intentionally not an argument: it follows its animated body tag
 * as a rigid bind model. No facial/independent timeline is implied here. */
static qboolean CG_CodIdleApply( cgCodIdle_t *cache, refEntity_t *body,
	refEntity_t *head, refEntity_t *gear, int now, int startTime ) {
	qhandle_t base[COD_ACTOR_IDLE_PARTS];
	refEntity_t sample;
	if ( !body || !head || !gear ) return qfalse;
	base[0] = body->hModel; base[1] = head->hModel; base[2] = gear->hModel;
	if ( !CG_CodIdlePrepare( cache, base ) ) return qfalse;
	sample = *body;
	if ( !CG_CodIdleFrame( &sample, &cache->info, now, startTime ) ) return qfalse;
	body->hModel = cache->model[0]; head->hModel = cache->model[1]; gear->hModel = cache->model[2];
	body->frame = head->frame = gear->frame = sample.frame;
	body->oldframe = head->oldframe = gear->oldframe = sample.oldframe;
	body->backlerp = head->backlerp = gear->backlerp = sample.backlerp;
	return qtrue;
}

static cgCodIdle_t cg_codIdle;

void CG_CodActorReset( void ) {
	memset( &cg_codIdle, 0, sizeof( cg_codIdle ) );
}

/* CoD attached XModels share a named bone rather than an MD3-style socket.
 * Both tags are model-space rigid poses, already sampled at each entity's own
 * frame/oldframe/backlerp. Cancel the child root before inheriting the parent.
 * Returns false without modifying child when either model/tag is unavailable.
 * The caller submits only on success. Parent axis scale is inherited; this
 * replaces the child's world transform and leaves its animation state intact. */
static qboolean CG_CodAttachModel( refEntity_t *child,
	const refEntity_t *parent, const char *rootName ) {
	orientation_t parentTag, childTag;
	vec3_t parentAxis[3], tagWorldAxis[3], inverseChildAxis[3], tagWorldOrigin;
	refEntity_t result;
	int i, j;

	if ( !child || !parent || !rootName || !rootName[0] ||
		child->hModel <= 0 || parent->hModel <= 0 ) return qfalse;
	if ( trap_R_LerpTagEntity( &parentTag, parent, rootName, 0 ) < 0 ||
		trap_R_LerpTagEntity( &childTag, child, rootName, 0 ) < 0 ) return qfalse;

	result = *child;
	VectorCopy( parent->origin, tagWorldOrigin );
	for ( i = 0; i < 3; i++ ) {
		VectorMA( tagWorldOrigin, parentTag.origin[i], parent->axis[i], tagWorldOrigin );
		VectorCopy( parent->axis[i], parentAxis[i] );
		for ( j = 0; j < 3; j++ ) inverseChildAxis[i][j] = childTag.axis[j][i];
	}
	/* q_shared matrices store basis vectors in rows: composition order is
	 * reversed from the column-vector formula Parent * Tag * inverse(Root). */
	MatrixMultiply( parentTag.axis, parentAxis, tagWorldAxis );
	MatrixMultiply( inverseChildAxis, tagWorldAxis, result.axis );
	VectorCopy( tagWorldOrigin, result.origin );
	for ( i = 0; i < 3; i++ ) {
		VectorMA( result.origin, -childTag.origin[i], result.axis[i], result.origin );
	}
	VectorCopy( result.origin, result.oldorigin );
	result.nonNormalizedAxes = parent->nonNormalizedAxes;
	if ( parent->renderfx & RF_LIGHTING_ORIGIN ) {
		VectorCopy( parent->lightingOrigin, result.lightingOrigin );
	} else {
		VectorCopy( parent->origin, result.lightingOrigin );
	}
	result.renderfx |= RF_LIGHTING_ORIGIN;
	*child = result;
	return qtrue;
}

/* Snapshot indexes refer to map-lifetime media registered by cgame. */
static void CG_CodActorPart( refEntity_t *part, int index ) {
	memset( part, 0, sizeof( *part ) );
	if ( index > 0 && index < MAX_MODELS ) part->hModel = cgs.gameModels[index];
	memset( part->shaderRGBA, 255, sizeof( part->shaderRGBA ) );
	AxisClear( part->axis );
	AxisClear( part->torsoAxis );
}

/* A real snapshot entity, separate from the camera-relative model viewer and
 * the client-only baked misc_model list. Earlier assembly stages stay usable. */
void CG_CodActor( centity_t *cent ) {
	static const char *const roots[3] = { "bip01 spine2", "tag_helmet", "bip01 pelvis" };
	const entityState_t *state = &cent->currentState;
	refEntity_t parts[4]; /* body, head, helmet, gear */
	refEntity_t *body = &parts[0];
	int count, i;
	if ( state->clientNum != COD_ACTOR_MOODY ||
		state->frame < COD_ACTOR_BARE || state->frame > COD_ACTOR_IDLE ||
		( state->eFlags & EF_NODRAW ) ) return;
	count = state->frame == COD_ACTOR_BARE ? 1 : ( state->frame == COD_ACTOR_HEAD ? 2 : 4 );
	CG_CodActorPart( body, state->modelindex );
	if ( !body->hModel ) return;
	if ( count >= 2 ) CG_CodActorPart( &parts[1], state->modelindex2 );
	if ( count == 4 ) {
		CG_CodActorPart( &parts[2], state->torsoAnim );
		CG_CodActorPart( &parts[3], state->legsAnim );
	}
	VectorCopy( cent->lerpOrigin, body->origin );
	VectorCopy( body->origin, body->oldorigin );
	VectorCopy( body->origin, body->lightingOrigin );
	body->lightingOrigin[2] += 32;
	body->renderfx = RF_LIGHTING_ORIGIN;
	AnglesToAxis( cent->lerpAngles, body->axis );
	if ( state->frame == COD_ACTOR_IDLE ) {
		CG_CodIdleApply( &cg_codIdle, body, &parts[1], &parts[3], cg.time, state->time );
	}
	trap_R_AddRefEntityToScene( body );
	cent->refEnt = *body;
	for ( i = 1; i < count; i++ ) {
		if ( CG_CodAttachModel( &parts[i], body, roots[i - 1] ) ) {
			trap_R_AddRefEntityToScene( &parts[i] );
		}
	}
}
