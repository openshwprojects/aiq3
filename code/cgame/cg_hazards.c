/* RTCW environmental effects, GPL v2 or later. */
#include "cg_local.h"

void CG_RtcwLeakEffect( centity_t *cent ) {
	entityState_t *es = &cent->currentState;
	int i, type = es->generic1;
	float pressure = (float)es->time;
	vec3_t velocity, origin;
	qhandle_t shader = cgs.media.smokePuffShader;
	if ( type == 6 ) {
		// ParticleSparks takes a velocity vector; its last argument adds only Z drift.
		VectorScale( es->origin2, pressure, velocity );
		for ( i = 0; i < 3; i++ ) {
			CG_ParticleSparks( es->pos.trBase, velocity, 700, 4, 4, 0.25f );
		}
		return;
	}
	for ( i = 0; i < 4; i++ ) {
		localEntity_t *le;
		qboolean liquid = ( type == 1 || type == 2 || type == 4 );
		float red = 0.85f, green = 0.85f, blue = 0.85f;
		VectorCopy( es->pos.trBase, origin );
		VectorScale( es->origin2, pressure * ( 0.8f + 0.4f * random() ), velocity );
		velocity[0] += crandom() * 8;
		velocity[1] += crandom() * 8;
		velocity[2] += crandom() * 8 + ( liquid ? 0 : 20 );
		if ( type == 1 ) {
			red = 0.12f; green = 0.10f; blue = 0.06f;
		} else if ( type == 2 ) {
			red = 0.55f; green = 0.75f; blue = 0.95f;
		} else if ( type == 4 ) {
			red = 0.42f; green = 0.03f; blue = 0.08f;
		} else if ( type == 5 ) {
			red = green = blue = 0.22f;
		}
		/* Stagger emission through the packet interval for a smooth stream. */
		le = CG_SmokePuff( origin, velocity, liquid ? 2 : 10,
			red, green, blue, liquid ? 0.9f : 0.35f,
			liquid ? 650 : 1000, cg.time - i * 25, 0,
			liquid ? LEF_PUFF_DONT_SCALE : 0, shader );
		if ( liquid ) le->pos.trType = TR_GRAVITY;
	}
}

void CG_RtcwBarrelExplosion( centity_t *cent ) {
	vec3_t direction;
	localEntity_t *le;
	qhandle_t lid;
	ByteToDir( cent->currentState.eventParm, direction );
	CG_RegisterWeapon( WP_PANZERFAUST );
	CG_MissileHitWall( WP_PANZERFAUST, 0, cent->lerpOrigin, direction, IMPACTSOUND_DEFAULT );
	trap_S_StartSound( cent->lerpOrigin, ENTITYNUM_WORLD, CHAN_AUTO,
		trap_S_RegisterSound( "sound/weapons/flamebarrel/fbarrela.wav", qfalse ) );
	if ( !cent->currentState.generic1 ) return;
	lid = trap_R_RegisterModel( "models/furniture/barrel/barrel_a.md3" );
	if ( !lid ) return;
	le = CG_AllocLocalEntity();
	le->leType = LE_FRAGMENT;
	le->leFlags = LEF_TUMBLE | LEF_SMOKING;
	le->startTime = cg.time;
	le->endTime = cg.time + 6000;
	le->sizeScale = 1;
	le->bounceFactor = 0.4f;
	le->leBounceSoundType = LEBS_BRASS;
	le->pos.trType = TR_GRAVITY;
	le->pos.trTime = cg.time;
	VectorCopy( cent->lerpOrigin, le->pos.trBase );
	le->pos.trBase[2] += 16;
	VectorScale( direction, 160, le->pos.trDelta );
	le->pos.trDelta[2] = 300;
	le->angles.trType = TR_LINEAR;
	le->angles.trTime = cg.time;
	VectorSet( le->angles.trDelta, 180, 90, 130 );
	le->refEntity.hModel = lid;
	VectorCopy( le->pos.trBase, le->refEntity.origin );
	AxisClear( le->refEntity.axis );
}
