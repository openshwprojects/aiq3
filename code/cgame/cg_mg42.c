/*
===========================================================================
Copyright (C) 1999-2010 id Software LLC, a ZeniMax Media company.

cg_mg42.c -- RTCW mounted misc_mg42 client side: swivelling gun model with
muzzle flash, firelight and wreck smoke, the gunner's locked first-person
view behind the gun with firing jitter, and the 37mm fire sound.
Follows iortcw cg_ents.c ET_MG42, cg_view.c viewlocked handling and
cg_weapons.c CG_MG42EFX.
===========================================================================
*/

#include "cg_local.h"
#include "../game/bg_mg42.h"

#define MG42_FLASH_MS		50
#define MG42_JITTER_MS		120

static void CG_Mg42RegisterMedia( void ) {
	if ( !cgs.media.mg42FlashModel ) {
		cgs.media.mg42FlashModel = trap_R_RegisterModel( "models/weapons2/machinegun/mg42_flash.md3" );
	}
	if ( !cgs.media.mg42FireSound ) {
		cgs.media.mg42FireSound = trap_S_RegisterSound( "sound/weapons/mg42/37mm.wav", qfalse );
	}
}

/*
===============
CG_Mg42
===============
*/
void CG_Mg42( centity_t *cent ) {
	refEntity_t gun;
	const entityState_t *s1 = &cent->currentState;
	vec3_t fwd;

	memset( &gun, 0, sizeof( gun ) );
	gun.hModel = cgs.gameModels[s1->modelindex];
	if ( !gun.hModel ) {
		return;
	}
	VectorCopy( cent->lerpOrigin, gun.origin );
	VectorCopy( cent->lerpOrigin, gun.oldorigin );
	VectorCopy( cent->lerpOrigin, gun.lightingOrigin );
	gun.renderfx = RF_LIGHTING_ORIGIN;
	AnglesToAxis( cent->lerpAngles, gun.axis );
	gun.frame = s1->frame;
	gun.oldframe = s1->frame;
	trap_R_AddRefEntityToScene( &gun );

	AngleVectors( cent->lerpAngles, fwd, NULL, NULL );

	// wrecked gun keeps smoking
	if ( s1->frame == MG42_FRAME_DESTROYED && !cg_paused.integer && !( rand() % 7 ) ) {
		vec3_t up = { 0.0f, 0.0f, 24.0f };
		qhandle_t smoke = cgs.media.smokeParticleShader ? cgs.media.smokeParticleShader : cgs.media.smokePuffShader;
		CG_SmokePuff( cent->lerpOrigin, up, 18.0f, 0.6f, 0.6f, 0.6f, 0.35f, 2000, cg.time, 0, 0, smoke );
	}

	// muzzle flash + firelight
	if ( cent->muzzleFlashTime > 0 && cg.time - cent->muzzleFlashTime < MG42_FLASH_MS ) {
		refEntity_t flash;
		vec3_t flashAngles;

		CG_Mg42RegisterMedia();
		memset( &flash, 0, sizeof( flash ) );
		VectorMA( cent->lerpOrigin, MG42_MUZZLE_FORWARD, fwd, flash.origin );
		VectorCopy( flash.origin, flash.lightingOrigin );
		VectorCopy( cent->lerpAngles, flashAngles );
		flashAngles[ROLL] = crandom() * 10.0f;
		AnglesToAxis( flashAngles, flash.axis );
		flash.renderfx = RF_LIGHTING_ORIGIN;
		flash.hModel = cgs.media.mg42FlashModel;
		if ( flash.hModel ) {
			trap_R_AddRefEntityToScene( &flash );
		}
		trap_R_AddLightToScene( flash.origin, 200 + ( rand() & 31 ), 1.0f, 0.6f, 0.23f );
	}
}

/*
===============
CG_Mg42FireEvent

EV_FIRE_WEAPON_MG42 on the gun entity
===============
*/
void CG_Mg42FireEvent( centity_t *cent ) {
	CG_Mg42RegisterMedia();
	cent->muzzleFlashTime = cg.time;
	if ( cgs.media.mg42FireSound ) {
		trap_S_StartSound( NULL, cent->currentState.number, CHAN_WEAPON, cgs.media.mg42FireSound );
	}
}

/*
===============
CG_Mg42FindMountedGun
===============
*/
static centity_t *CG_Mg42FindMountedGun( int clientNum ) {
	int i;

	if ( !cg.snap ) {
		return NULL;
	}
	for ( i = 0; i < cg.snap->numEntities; i++ ) {
		centity_t *cent = &cg_entities[cg.snap->entities[i].number];
		if ( cent->currentState.eType == ET_MG42
			&& ( cent->currentState.eFlags & EF_MG42_ACTIVE )
			&& cent->currentState.otherEntityNum == clientNum ) {
			return cent;
		}
	}
	return NULL;
}

/*
===============
CG_Mg42OffsetView

While manning a gun the eye is locked behind it and looks along the barrel
(iortcw ps->viewlocked), with a little jitter while it fires.
===============
*/
qboolean CG_Mg42OffsetView( void ) {
	const playerState_t *ps = &cg.predictedPlayerState;
	centity_t *gun;
	vec3_t fwd;
	float eyeZ;

	if ( !( ps->eFlags & EF_MG42_ACTIVE ) || cg.renderingThirdPerson ) {
		return qfalse;
	}
	gun = CG_Mg42FindMountedGun( ps->clientNum );
	if ( !gun ) {
		return qfalse;
	}

	// evaluate the gun's angle trajectory now: lerpAngles is only refreshed later this frame
	BG_EvaluateTrajectory( &gun->currentState.apos, cg.time, cg.refdefViewAngles );
	if ( gun->muzzleFlashTime > 0 && cg.time - gun->muzzleFlashTime < MG42_JITTER_MS ) {
		cg.refdefViewAngles[PITCH] += crandom() * 0.8f;
		cg.refdefViewAngles[YAW] += crandom() * 0.8f;
	}

	eyeZ = cg.refdef.vieworg[2];
	AngleVectors( cg.refdefViewAngles, fwd, NULL, NULL );
	VectorMA( gun->lerpOrigin, -MG42_VIEW_BACK, fwd, cg.refdef.vieworg );
	cg.refdef.vieworg[2] = eyeZ;
	return qtrue;
}
