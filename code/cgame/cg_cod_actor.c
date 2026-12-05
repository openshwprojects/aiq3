/*
===========================================================================
Copyright (C) 2026 aiq3 contributors

This file is part of Quake III Arena source code and is distributed under
the GNU General Public License, version 2 or (at your option) any later version.
===========================================================================
*/
#include "cg_local.h"
#include "../game/bg_cod_actor.h"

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

/* A real snapshot entity, separate from the camera-relative model viewer and
 * the client-only baked misc_model list. The native bind pose remains
 * available at every assembly stage. */
void CG_CodActor( centity_t *cent ) {
	const entityState_t *state = &cent->currentState;
	refEntity_t body, head;
	if ( state->clientNum != COD_ACTOR_MOODY ||
		state->frame < COD_ACTOR_BARE || state->frame > COD_ACTOR_HEAD ||
		state->modelindex <= 0 || state->modelindex >= MAX_MODELS ||
		( state->eFlags & EF_NODRAW ) ) return;
	memset( &body, 0, sizeof( body ) );
	body.hModel = cgs.gameModels[state->modelindex];
	if ( !body.hModel ) return;
	VectorCopy( cent->lerpOrigin, body.origin );
	VectorCopy( body.origin, body.oldorigin );
	VectorCopy( body.origin, body.lightingOrigin );
	body.lightingOrigin[2] += 32;
	body.renderfx = RF_LIGHTING_ORIGIN;
	memset( body.shaderRGBA, 255, sizeof( body.shaderRGBA ) );
	AnglesToAxis( cent->lerpAngles, body.axis );
	AxisClear( body.torsoAxis );
	trap_R_AddRefEntityToScene( &body );
	cent->refEnt = body;
	if ( state->frame >= COD_ACTOR_HEAD && state->modelindex2 > 0 &&
		state->modelindex2 < MAX_MODELS ) {
		memset( &head, 0, sizeof( head ) );
		head.hModel = cgs.gameModels[state->modelindex2];
		memset( head.shaderRGBA, 255, sizeof( head.shaderRGBA ) );
		AxisClear( head.torsoAxis );
		if ( CG_CodAttachModel( &head, &body, "bip01 spine2" ) ) {
			trap_R_AddRefEntityToScene( &head );
		}
	}
}
