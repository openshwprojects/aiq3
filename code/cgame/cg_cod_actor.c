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
		state->frame < COD_ACTOR_BARE || state->frame > COD_ACTOR_EQUIPPED ||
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
	trap_R_AddRefEntityToScene( body );
	cent->refEnt = *body;
	for ( i = 1; i < count; i++ ) {
		if ( CG_CodAttachModel( &parts[i], body, roots[i - 1] ) ) {
			trap_R_AddRefEntityToScene( &parts[i] );
		}
	}
}
