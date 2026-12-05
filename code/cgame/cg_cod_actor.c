/*
===========================================================================
Copyright (C) 2026 aiq3 contributors

This file is part of Quake III Arena source code and is distributed under
the GNU General Public License, version 2 or (at your option) any later version.
===========================================================================
*/
#include "cg_local.h"
#include "../game/bg_cod_actor.h"

/* A real snapshot entity, separate from the camera-relative model viewer and
 * the client-only baked misc_model list. Part079 deliberately shows the native
 * body bind pose, including its missing head and equipment. */
void CG_CodActor( centity_t *cent ) {
	const entityState_t *state = &cent->currentState;
	refEntity_t body;
	if ( state->clientNum != COD_ACTOR_MOODY || state->frame != COD_ACTOR_BARE ||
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
}
