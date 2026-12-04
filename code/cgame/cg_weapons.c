/*
===========================================================================
Copyright (C) 1999-2005 Id Software, Inc.

This file is part of Quake III Arena source code.

Quake III Arena source code is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the License,
or (at your option) any later version.

Quake III Arena source code is distributed in the hope that it will be
useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Quake III Arena source code; if not, write to the Free Software
Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA
===========================================================================
*/
//
// cg_weapons.c -- events and effects dealing with weapons
#include "cg_local.h"

/*
==========================
CG_MachineGunEjectBrass
==========================
*/
static void CG_MachineGunEjectBrass( centity_t *cent ) {
	localEntity_t	*le;
	refEntity_t		*re;
	vec3_t			velocity, xvelocity;
	vec3_t			offset, xoffset;
	float			waterScale = 1.0f;
	vec3_t			v[3];

	if ( cg_brassTime.integer <= 0 ) {
		return;
	}

	le = CG_AllocLocalEntity();
	re = &le->refEntity;

	velocity[0] = cent->pe.hasEjectBrassOrigin ? 20.0f : 0.0f;
	if ( cent->pe.hasEjectBrassOrigin && cent->pe.ejectBrassLeft ) {
		velocity[1] = 50 + 40 * crandom();
	} else {
		velocity[1] = -50 + 40 * crandom();
	}
	velocity[2] = 100 + 50 * crandom();

	le->leType = LE_FRAGMENT;
	le->startTime = cg.time;
	le->endTime = le->startTime + cg_brassTime.integer + ( cg_brassTime.integer / 4 ) * random();

	le->pos.trType = TR_GRAVITY;
	le->pos.trTime = cg.time - (rand()&15);

	AnglesToAxis( cent->lerpAngles, v );

	if ( cent->pe.hasEjectBrassOrigin ) {
		VectorCopy( cent->pe.ejectBrassOrigin, re->origin );
	} else {
		offset[0] = 8;
		offset[1] = -4;
		offset[2] = 24;

		xoffset[0] = offset[0] * v[0][0] + offset[1] * v[1][0] + offset[2] * v[2][0];
		xoffset[1] = offset[0] * v[0][1] + offset[1] * v[1][1] + offset[2] * v[2][1];
		xoffset[2] = offset[0] * v[0][2] + offset[1] * v[1][2] + offset[2] * v[2][2];
		VectorAdd( cent->lerpOrigin, xoffset, re->origin );
	}

	VectorCopy( re->origin, le->pos.trBase );

	if ( CG_PointContents( re->origin, -1 ) & CONTENTS_WATER ) {
		waterScale = 0.10f;
	}

	xvelocity[0] = velocity[0] * v[0][0] + velocity[1] * v[1][0] + velocity[2] * v[2][0];
	xvelocity[1] = velocity[0] * v[0][1] + velocity[1] * v[1][1] + velocity[2] * v[2][1];
	xvelocity[2] = velocity[0] * v[0][2] + velocity[1] * v[1][2] + velocity[2] * v[2][2];
	VectorScale( xvelocity, waterScale, le->pos.trDelta );

	AxisCopy( axisDefault, re->axis );
	if ( cgs.media.smallgunBrassModel &&
		( cent->currentState.weapon == WP_LUGER ||
		  cent->currentState.weapon == WP_SILENCER ||
		  cent->currentState.weapon == WP_COLT ||
		  cent->currentState.weapon == WP_AKIMBO ||
		  cent->currentState.weapon == WP_MP40 ||
		  cent->currentState.weapon == WP_THOMPSON ||
		  cent->currentState.weapon == WP_STEN ) ) {
		re->hModel = cgs.media.smallgunBrassModel;
	} else {
		re->hModel = cgs.media.machinegunBrassModel;
	}

	le->bounceFactor = 0.4 * waterScale;

	le->angles.trType = TR_LINEAR;
	le->angles.trTime = cg.time;
	le->angles.trBase[0] = rand()&31;
	le->angles.trBase[1] = rand()&31;
	le->angles.trBase[2] = rand()&31;
	le->angles.trDelta[0] = 2;
	le->angles.trDelta[1] = 1;
	le->angles.trDelta[2] = 0;

	le->leFlags = LEF_TUMBLE;
	le->leBounceSoundType = LEBS_BRASS;
	le->leMarkType = LEMT_NONE;
}

/*
==========================
CG_PanzerFaustEjectBrass

Tosses the spent smoking Panzerfaust disposable tube after warhead launch
==========================
*/
static void CG_PanzerFaustEjectBrass( centity_t *cent ) {
	localEntity_t	*le;
	refEntity_t		*re;
	vec3_t			velocity, xvelocity;
	vec3_t			offset, xoffset;
	vec3_t			v[3];
	float			waterScale = 1.0f;

	if ( cg_brassTime.integer <= 0 || !cgs.media.panzerfaustBrassModel ) {
		return;
	}

	le = CG_AllocLocalEntity();
	re = &le->refEntity;

	velocity[0] = 85.0f + 25.0f * crandom();
	velocity[1] = -95.0f + 25.0f * crandom();
	velocity[2] = 90.0f + 30.0f * crandom();

	le->leType = LE_FRAGMENT;
	le->startTime = cg.time;
	le->endTime = le->startTime + ( cg_brassTime.integer * 3 ) + (int)( cg_brassTime.integer * random() );

	le->pos.trType = TR_GRAVITY;
	le->pos.trTime = cg.time;

	AnglesToAxis( cent->lerpAngles, v );

	offset[0] = 18.0f;
	offset[1] = -10.0f;
	offset[2] = 18.0f;

	xoffset[0] = offset[0] * v[0][0] + offset[1] * v[1][0] + offset[2] * v[2][0];
	xoffset[1] = offset[0] * v[0][1] + offset[1] * v[1][1] + offset[2] * v[2][1];
	xoffset[2] = offset[0] * v[0][2] + offset[1] * v[1][2] + offset[2] * v[2][2];
	VectorAdd( cent->lerpOrigin, xoffset, re->origin );
	VectorCopy( re->origin, le->pos.trBase );

	if ( CG_PointContents( re->origin, -1 ) & CONTENTS_WATER ) {
		waterScale = 0.10f;
	}

	xvelocity[0] = velocity[0] * v[0][0] + velocity[1] * v[1][0] + velocity[2] * v[2][0];
	xvelocity[1] = velocity[0] * v[0][1] + velocity[1] * v[1][1] + velocity[2] * v[2][1];
	xvelocity[2] = velocity[0] * v[0][2] + velocity[1] * v[1][2] + velocity[2] * v[2][2];
	VectorScale( xvelocity, waterScale, le->pos.trDelta );

	AxisCopy( axisDefault, re->axis );
	re->hModel = cgs.media.panzerfaustBrassModel;
	le->sizeScale = 2.4f;
	le->bounceFactor = 0.35f * waterScale;

	le->angles.trType = TR_LINEAR;
	le->angles.trTime = cg.time;
	VectorCopy( cent->lerpAngles, le->angles.trBase );
	le->angles.trDelta[0] = ( crandom() * 140.0f ) / 1000.0f;
	le->angles.trDelta[1] = ( 160.0f + crandom() * 80.0f ) / 1000.0f;
	le->angles.trDelta[2] = ( crandom() * 180.0f ) / 1000.0f;

	le->leFlags = LEF_TUMBLE | LEF_SMOKING;
	le->leBounceSoundType = LEBS_BRASS;
	le->leMarkType = LEMT_NONE;
}

/*
==========================
CG_ShotgunEjectBrass
==========================
*/
static void CG_ShotgunEjectBrass( centity_t *cent ) {
	localEntity_t	*le;
	refEntity_t		*re;
	vec3_t			velocity, xvelocity;
	vec3_t			offset, xoffset;
	vec3_t			v[3];
	int				i;

	if ( cg_brassTime.integer <= 0 ) {
		return;
	}

	for ( i = 0; i < 2; i++ ) {
		float	waterScale = 1.0f;

		le = CG_AllocLocalEntity();
		re = &le->refEntity;

		velocity[0] = 60 + 60 * crandom();
		if ( i == 0 ) {
			velocity[1] = 40 + 10 * crandom();
		} else {
			velocity[1] = -40 + 10 * crandom();
		}
		velocity[2] = 100 + 50 * crandom();

		le->leType = LE_FRAGMENT;
		le->startTime = cg.time;
		le->endTime = le->startTime + cg_brassTime.integer*3 + cg_brassTime.integer * random();

		le->pos.trType = TR_GRAVITY;
		le->pos.trTime = cg.time;

		AnglesToAxis( cent->lerpAngles, v );

		offset[0] = 8;
		offset[1] = 0;
		offset[2] = 24;

		xoffset[0] = offset[0] * v[0][0] + offset[1] * v[1][0] + offset[2] * v[2][0];
		xoffset[1] = offset[0] * v[0][1] + offset[1] * v[1][1] + offset[2] * v[2][1];
		xoffset[2] = offset[0] * v[0][2] + offset[1] * v[1][2] + offset[2] * v[2][2];
		VectorAdd( cent->lerpOrigin, xoffset, re->origin );
		VectorCopy( re->origin, le->pos.trBase );
		if ( CG_PointContents( re->origin, -1 ) & CONTENTS_WATER ) {
			waterScale = 0.10f;
		}

		xvelocity[0] = velocity[0] * v[0][0] + velocity[1] * v[1][0] + velocity[2] * v[2][0];
		xvelocity[1] = velocity[0] * v[0][1] + velocity[1] * v[1][1] + velocity[2] * v[2][1];
		xvelocity[2] = velocity[0] * v[0][2] + velocity[1] * v[1][2] + velocity[2] * v[2][2];
		VectorScale( xvelocity, waterScale, le->pos.trDelta );

		AxisCopy( axisDefault, re->axis );
		re->hModel = cgs.media.shotgunBrassModel;
		le->bounceFactor = 0.3f;

		le->angles.trType = TR_LINEAR;
		le->angles.trTime = cg.time;
		le->angles.trBase[0] = rand()&31;
		le->angles.trBase[1] = rand()&31;
		le->angles.trBase[2] = rand()&31;
		le->angles.trDelta[0] = 1;
		le->angles.trDelta[1] = 0.5;
		le->angles.trDelta[2] = 0;

		le->leFlags = LEF_TUMBLE;
		le->leBounceSoundType = LEBS_BRASS;
		le->leMarkType = LEMT_NONE;
	}
}


#ifdef MISSIONPACK
/*
==========================
CG_NailgunEjectBrass
==========================
*/
static void CG_NailgunEjectBrass( centity_t *cent ) {
	localEntity_t	*smoke;
	vec3_t			origin;
	vec3_t			v[3];
	vec3_t			offset;
	vec3_t			xoffset;
	vec3_t			up;

	AnglesToAxis( cent->lerpAngles, v );

	offset[0] = 0;
	offset[1] = -12;
	offset[2] = 24;

	xoffset[0] = offset[0] * v[0][0] + offset[1] * v[1][0] + offset[2] * v[2][0];
	xoffset[1] = offset[0] * v[0][1] + offset[1] * v[1][1] + offset[2] * v[2][1];
	xoffset[2] = offset[0] * v[0][2] + offset[1] * v[1][2] + offset[2] * v[2][2];
	VectorAdd( cent->lerpOrigin, xoffset, origin );

	VectorSet( up, 0, 0, 64 );

	smoke = CG_SmokePuff( origin, up, 32, 1, 1, 1, 0.33f, 700, cg.time, 0, 0, cgs.media.smokePuffShader );
	// use the optimized local entity add
	smoke->leType = LE_SCALE_FADE;
}
#endif


/*
==========================
CG_RailTrail
==========================
*/
void CG_RailTrail (clientInfo_t *ci, vec3_t start, vec3_t end) {
	vec3_t axis[36], move, move2, vec, temp;
	float  len;
	int    i, j, skip;
 
	localEntity_t *le;
	refEntity_t   *re;
 
#define RADIUS   4
#define ROTATION 1
#define SPACING  5
 
	start[2] -= 4;
 
	le = CG_AllocLocalEntity();
	re = &le->refEntity;
 
	le->leType = LE_FADE_RGB;
	le->startTime = cg.time;
	le->endTime = cg.time + cg_railTrailTime.value;
	le->lifeRate = 1.0 / (le->endTime - le->startTime);
 
	re->shaderTime = cg.time / 1000.0f;
	re->reType = RT_RAIL_CORE;
	re->customShader = cgs.media.railCoreShader;
 
	VectorCopy(start, re->origin);
	VectorCopy(end, re->oldorigin);
 
	re->shaderRGBA[0] = ci->color1[0] * 255;
	re->shaderRGBA[1] = ci->color1[1] * 255;
	re->shaderRGBA[2] = ci->color1[2] * 255;
	re->shaderRGBA[3] = 255;

	le->color[0] = ci->color1[0] * 0.75;
	le->color[1] = ci->color1[1] * 0.75;
	le->color[2] = ci->color1[2] * 0.75;
	le->color[3] = 1.0f;

	AxisClear( re->axis );
 
	if (cg_oldRail.integer)
	{
		// nudge down a bit so it isn't exactly in center
		re->origin[2] -= 8;
		re->oldorigin[2] -= 8;
		return;
	}

	VectorCopy (start, move);
	VectorSubtract (end, start, vec);
	len = VectorNormalize (vec);
	PerpendicularVector(temp, vec);
	for (i = 0 ; i < 36; i++)
	{
		RotatePointAroundVector(axis[i], vec, temp, i * 10);//banshee 2.4 was 10
	}

	VectorMA(move, 20, vec, move);
	VectorScale (vec, SPACING, vec);

	skip = -1;
 
	j = 18;
	for (i = 0; i < len; i += SPACING)
	{
		if (i != skip)
		{
			skip = i + SPACING;
			le = CG_AllocLocalEntity();
			re = &le->refEntity;
			le->leFlags = LEF_PUFF_DONT_SCALE;
			le->leType = LE_MOVE_SCALE_FADE;
			le->startTime = cg.time;
			le->endTime = cg.time + (i>>1) + 600;
			le->lifeRate = 1.0 / (le->endTime - le->startTime);

			re->shaderTime = cg.time / 1000.0f;
			re->reType = RT_SPRITE;
			re->radius = 1.1f;
			re->customShader = cgs.media.railRingsShader;

			re->shaderRGBA[0] = ci->color2[0] * 255;
			re->shaderRGBA[1] = ci->color2[1] * 255;
			re->shaderRGBA[2] = ci->color2[2] * 255;
			re->shaderRGBA[3] = 255;

			le->color[0] = ci->color2[0] * 0.75;
			le->color[1] = ci->color2[1] * 0.75;
			le->color[2] = ci->color2[2] * 0.75;
			le->color[3] = 1.0f;

			le->pos.trType = TR_LINEAR;
			le->pos.trTime = cg.time;

			VectorCopy( move, move2);
			VectorMA(move2, RADIUS , axis[j], move2);
			VectorCopy(move2, le->pos.trBase);

			le->pos.trDelta[0] = axis[j][0]*6;
			le->pos.trDelta[1] = axis[j][1]*6;
			le->pos.trDelta[2] = axis[j][2]*6;
		}

		VectorAdd (move, vec, move);

		j = (j + ROTATION) % 36;
	}
}

/*
==========================
CG_RocketTrail
==========================
*/
static void CG_RocketTrail( centity_t *ent, const weaponInfo_t *wi ) {
	int		step;
	vec3_t	origin, lastPos;
	int		t;
	int		startTime, contents;
	int		lastContents;
	entityState_t	*es;
	vec3_t	up;
	localEntity_t	*smoke;

	if ( cg_noProjectileTrail.integer ) {
		return;
	}

	up[0] = 0;
	up[1] = 0;
	up[2] = 0;

	es = &ent->currentState;
	step = ( es->weapon == WP_PANZERFAUST ) ? 15 : 50;

	startTime = ent->trailTime;
	t = step * ( (startTime + step) / step );

	BG_EvaluateTrajectory( &es->pos, cg.time, origin );
	contents = CG_PointContents( origin, -1 );

	// if object (e.g. grenade) is stationary, don't toss up smoke
	if ( es->pos.trType == TR_STATIONARY ) {
		ent->trailTime = cg.time;
		return;
	}

	BG_EvaluateTrajectory( &es->pos, ent->trailTime, lastPos );
	lastContents = CG_PointContents( lastPos, -1 );

	ent->trailTime = cg.time;

	if ( contents & ( CONTENTS_WATER | CONTENTS_SLIME | CONTENTS_LAVA ) ) {
		if ( contents & lastContents & CONTENTS_WATER ) {
			CG_BubbleTrail( lastPos, origin, 8 );
		}
		return;
	}

	if ( es->weapon == WP_PANZERFAUST ) {
		for ( ; t <= ent->trailTime ; t += step ) {
			float rnd = random();
			vec3_t drift;
			BG_EvaluateTrajectory( &es->pos, t, lastPos );
			VectorSet( drift, crandom() * 12.0f, crandom() * 12.0f, 10.0f + random() * 18.0f );
			CG_ParticleExplosion( "blacksmokeanim", lastPos, drift, 750 + (int)( rnd * 1050.0f ), 6, 18 + (int)( rnd * 26.0f ) );
			if ( ( t / step ) & 1 ) {
				CG_ParticleExplosion( "twiltb2", lastPos, vec3_origin, 110, 5, 11 );
			}
		}
		return;
	}

	for ( ; t <= ent->trailTime ; t += step ) {
		BG_EvaluateTrajectory( &es->pos, t, lastPos );

		smoke = CG_SmokePuff( lastPos, up, 
					  wi->trailRadius, 
					  1, 1, 1, 0.33f,
					  wi->wiTrailTime, 
					  t,
					  0,
					  0, 
					  cgs.media.smokePuffShader );
		// use the optimized local entity add
		smoke->leType = LE_SCALE_FADE;
	}

}

#ifdef MISSIONPACK
/*
==========================
CG_NailTrail
==========================
*/
static void CG_NailTrail( centity_t *ent, const weaponInfo_t *wi ) {
	int		step;
	vec3_t	origin, lastPos;
	int		t;
	int		startTime, contents;
	int		lastContents;
	entityState_t	*es;
	vec3_t	up;
	localEntity_t	*smoke;

	if ( cg_noProjectileTrail.integer ) {
		return;
	}

	up[0] = 0;
	up[1] = 0;
	up[2] = 0;

	step = 50;

	es = &ent->currentState;
	startTime = ent->trailTime;
	t = step * ( (startTime + step) / step );

	BG_EvaluateTrajectory( &es->pos, cg.time, origin );
	contents = CG_PointContents( origin, -1 );

	// if object (e.g. grenade) is stationary, don't toss up smoke
	if ( es->pos.trType == TR_STATIONARY ) {
		ent->trailTime = cg.time;
		return;
	}

	BG_EvaluateTrajectory( &es->pos, ent->trailTime, lastPos );
	lastContents = CG_PointContents( lastPos, -1 );

	ent->trailTime = cg.time;

	if ( contents & ( CONTENTS_WATER | CONTENTS_SLIME | CONTENTS_LAVA ) ) {
		if ( contents & lastContents & CONTENTS_WATER ) {
			CG_BubbleTrail( lastPos, origin, 8 );
		}
		return;
	}

	for ( ; t <= ent->trailTime ; t += step ) {
		BG_EvaluateTrajectory( &es->pos, t, lastPos );

		smoke = CG_SmokePuff( lastPos, up, 
					  wi->trailRadius, 
					  1, 1, 1, 0.33f,
					  wi->wiTrailTime, 
					  t,
					  0,
					  0, 
					  cgs.media.nailPuffShader );
		// use the optimized local entity add
		smoke->leType = LE_SCALE_FADE;
	}

}
#endif

/*
==========================
CG_PlasmaTrail
==========================
*/
static void CG_PlasmaTrail( centity_t *cent, const weaponInfo_t *wi ) {
	localEntity_t	*le;
	refEntity_t		*re;
	entityState_t	*es;
	vec3_t			velocity, xvelocity, origin;
	vec3_t			offset, xoffset;
	vec3_t			v[3];

	float	waterScale = 1.0f;

	if ( cg_noProjectileTrail.integer || cg_oldPlasma.integer ) {
		return;
	}

	es = &cent->currentState;

	BG_EvaluateTrajectory( &es->pos, cg.time, origin );

	le = CG_AllocLocalEntity();
	re = &le->refEntity;

	velocity[0] = 60 - 120 * crandom();
	velocity[1] = 40 - 80 * crandom();
	velocity[2] = 100 - 200 * crandom();

	le->leType = LE_MOVE_SCALE_FADE;
	le->leFlags = LEF_TUMBLE;
	le->leBounceSoundType = LEBS_NONE;
	le->leMarkType = LEMT_NONE;

	le->startTime = cg.time;
	le->endTime = le->startTime + 600;

	le->pos.trType = TR_GRAVITY;
	le->pos.trTime = cg.time;

	AnglesToAxis( cent->lerpAngles, v );

	offset[0] = 2;
	offset[1] = 2;
	offset[2] = 2;

	xoffset[0] = offset[0] * v[0][0] + offset[1] * v[1][0] + offset[2] * v[2][0];
	xoffset[1] = offset[0] * v[0][1] + offset[1] * v[1][1] + offset[2] * v[2][1];
	xoffset[2] = offset[0] * v[0][2] + offset[1] * v[1][2] + offset[2] * v[2][2];

	VectorAdd( origin, xoffset, re->origin );
	VectorCopy( re->origin, le->pos.trBase );

	if ( CG_PointContents( re->origin, -1 ) & CONTENTS_WATER ) {
		waterScale = 0.10f;
	}

	xvelocity[0] = velocity[0] * v[0][0] + velocity[1] * v[1][0] + velocity[2] * v[2][0];
	xvelocity[1] = velocity[0] * v[0][1] + velocity[1] * v[1][1] + velocity[2] * v[2][1];
	xvelocity[2] = velocity[0] * v[0][2] + velocity[1] * v[1][2] + velocity[2] * v[2][2];
	VectorScale( xvelocity, waterScale, le->pos.trDelta );

	AxisCopy( axisDefault, re->axis );
	re->shaderTime = cg.time / 1000.0f;
	re->reType = RT_SPRITE;
	re->radius = 0.25f;
	re->customShader = cgs.media.railRingsShader;
	le->bounceFactor = 0.3f;

	re->shaderRGBA[0] = wi->flashDlightColor[0] * 63;
	re->shaderRGBA[1] = wi->flashDlightColor[1] * 63;
	re->shaderRGBA[2] = wi->flashDlightColor[2] * 63;
	re->shaderRGBA[3] = 63;

	le->color[0] = wi->flashDlightColor[0] * 0.2;
	le->color[1] = wi->flashDlightColor[1] * 0.2;
	le->color[2] = wi->flashDlightColor[2] * 0.2;
	le->color[3] = 0.25f;

	le->angles.trType = TR_LINEAR;
	le->angles.trTime = cg.time;
	le->angles.trBase[0] = rand()&31;
	le->angles.trBase[1] = rand()&31;
	le->angles.trBase[2] = rand()&31;
	le->angles.trDelta[0] = 1;
	le->angles.trDelta[1] = 0.5;
	le->angles.trDelta[2] = 0;

}
/*
==========================
CG_GrappleTrail
==========================
*/
void CG_GrappleTrail( centity_t *ent, const weaponInfo_t *wi ) {
	vec3_t	origin;
	entityState_t	*es;
	vec3_t			forward, up;
	refEntity_t		beam;

	es = &ent->currentState;

	BG_EvaluateTrajectory( &es->pos, cg.time, origin );
	ent->trailTime = cg.time;

	memset( &beam, 0, sizeof( beam ) );
	//FIXME adjust for muzzle position
	VectorCopy ( cg_entities[ ent->currentState.otherEntityNum ].lerpOrigin, beam.origin );
	beam.origin[2] += 26;
	AngleVectors( cg_entities[ ent->currentState.otherEntityNum ].lerpAngles, forward, NULL, up );
	VectorMA( beam.origin, -6, up, beam.origin );
	VectorCopy( origin, beam.oldorigin );

	if (Distance( beam.origin, beam.oldorigin ) < 64 )
		return; // Don't draw if close

	beam.reType = RT_LIGHTNING;
	beam.customShader = cgs.media.lightningShader;

	AxisClear( beam.axis );
	beam.shaderRGBA[0] = 0xff;
	beam.shaderRGBA[1] = 0xff;
	beam.shaderRGBA[2] = 0xff;
	beam.shaderRGBA[3] = 0xff;
	trap_R_AddRefEntityToScene( &beam );
}

/*
==========================
CG_GrenadeTrail
==========================
*/
static void CG_GrenadeTrail( centity_t *ent, const weaponInfo_t *wi ) {
	CG_RocketTrail( ent, wi );
}


/*
=================
CG_ParseRtcwWeaponConfig

Parse Return to Castle Wolfenstein models/weapons2/<weap>/weapon.cfg
=================
*/
static qboolean CG_ParseRtcwWeaponConfig( const char *filename, weaponInfo_t *wi ) {
	char		*text_p, *prev;
	int			len, i;
	float		fps;
	char		*token;
	qboolean	newfmt = qfalse;
	char		text[8192];
	fileHandle_t f;

	len = trap_FS_FOpenFile( filename, &f, FS_READ );
	if ( len <= 0 || len >= (int)sizeof( text ) ) {
		if ( len >= (int)sizeof( text ) ) {
			trap_FS_FCloseFile( f );
		}
		return qfalse;
	}
	trap_FS_Read( text, len, f );
	text[len] = '\0';
	trap_FS_FCloseFile( f );

	text_p = text;
	while ( 1 ) {
		prev = text_p;
		token = COM_Parse( &text_p );
		if ( !token[0] ) {
			break;
		}
		if ( !Q_stricmp( token, "newfmt" ) ) {
			newfmt = qtrue;
			continue;
		}
		if ( ( token[0] >= '0' && token[0] <= '9' ) || token[0] == '-' ) {
			text_p = prev;
			break;
		}
	}

	for ( i = 0; i < MAX_RTCW_WP_ANIMS; i++ ) {
		token = COM_Parse( &text_p );
		if ( !token[0] ) {
			if ( i > RTCW_WEAP_IDLE1 ) {
				for ( ; i < MAX_RTCW_WP_ANIMS; i++ ) {
					wi->weapAnimations[i] = wi->weapAnimations[RTCW_WEAP_IDLE1];
					wi->weapAnimBits[i] = wi->weapAnimBits[RTCW_WEAP_IDLE1];
				}
			}
			break;
		}
		wi->weapAnimations[i].firstFrame = atoi( token );

		token = COM_Parse( &text_p );
		if ( !token[0] ) {
			break;
		}
		wi->weapAnimations[i].numFrames = atoi( token );

		token = COM_Parse( &text_p );
		if ( !token[0] ) {
			break;
		}
		fps = atof( token );
		if ( fps <= 0.0f ) {
			fps = 20.0f;
		}
		wi->weapAnimations[i].frameLerp = (int)( 1000.0f / fps );
		wi->weapAnimations[i].initialLerp = (int)( 1000.0f / fps );

		token = COM_Parse( &text_p );
		if ( !token[0] ) {
			break;
		}
		wi->weapAnimations[i].loopFrames = atoi( token );
		if ( wi->weapAnimations[i].loopFrames > wi->weapAnimations[i].numFrames ) {
			wi->weapAnimations[i].loopFrames = wi->weapAnimations[i].numFrames;
		} else if ( wi->weapAnimations[i].loopFrames < 0 ) {
			wi->weapAnimations[i].loopFrames = 0;
		}

		wi->weapAnimBits[i] = 0;
		if ( newfmt ) {
			token = COM_Parse( &text_p ); // barrel anim bits
			if ( !token[0] ) {
				break;
			}
			wi->weapAnimBits[i] = atoi( token );

			token = COM_Parse( &text_p ); // animated weapon bit
			if ( !token[0] ) {
				break;
			}
			if ( atoi( token ) ) {
				wi->weapAnimBits[i] |= ( 1 << MAX_RTCW_WEAP_PARTS );
			}

			token = COM_Parse( &text_p ); // barrel hide bits
			if ( !token[0] ) {
				break;
			}
			wi->weapAnimBits[i] |= ( atoi( token ) << 8 );
		}
	}

	return ( i > 0 ) ? qtrue : qfalse;
}

static void CG_EnsureRtcwSharedWeaponMedia( int weaponNum ) {
	if ( !cgs.isRtcw && !cgs.media.smallgunBrassModel ) {
		cgs.media.smallgunBrassModel = trap_R_RegisterModel( "models/weapons2/shells/sm_shell.md3" );
		cgs.media.smokeParticleShader = trap_R_RegisterShader( "smokeParticle" );
		cgs.media.sparkParticleShader = trap_R_RegisterShader( "sparkParticle" );
		cgs.media.sparkFlareShader = trap_R_RegisterShader( "sparkFlareParticle" );
		cgs.media.smokePuffShaderdirty = trap_R_RegisterShader( "smokePuffdirty" );
		cgs.media.smokePuffShaderb1 = trap_R_RegisterShader( "smokePuffblack1" );
		cgs.media.smokePuffShaderb2 = trap_R_RegisterShader( "smokePuffblack2" );
		cgs.media.smokePuffShaderb3 = trap_R_RegisterShader( "smokePuffblack3" );
		cgs.media.smokePuffShaderb4 = trap_R_RegisterShader( "smokePuffblack4" );
		cgs.media.smokePuffShaderb5 = trap_R_RegisterShader( "smokePuffblack5" );
		cgs.media.bulletMarkShaderWood = trap_R_RegisterShader( "gfx/damage/wood_mrk" );
		cgs.media.bulletMarkShaderMetal = trap_R_RegisterShader( "gfx/damage/metal_mrk" );
		cgs.media.sfx_knifehitwall = trap_S_RegisterSound( "sound/weapons/knife/knife_hitwall1.wav", qfalse );
		cgs.media.sfx_bullet_woodhit[0] = trap_S_RegisterSound( "sound/weapons/bullethit_wood1.wav", qfalse );
		cgs.media.sfx_bullet_woodhit[1] = trap_S_RegisterSound( "sound/weapons/bullethit_wood2.wav", qfalse );
		cgs.media.sfx_bullet_woodhit[2] = trap_S_RegisterSound( "sound/weapons/bullethit_wood3.wav", qfalse );
		cgs.media.sfx_bullet_metalhit[0] = trap_S_RegisterSound( "sound/weapons/bullethit_metal1.wav", qfalse );
		cgs.media.sfx_bullet_metalhit[1] = trap_S_RegisterSound( "sound/weapons/bullethit_metal2.wav", qfalse );
		cgs.media.sfx_bullet_metalhit[2] = trap_S_RegisterSound( "sound/weapons/bullethit_metal3.wav", qfalse );
		cgs.media.panzerfaustBrassModel = trap_R_RegisterModel( "models/weapons2/shells/pf_shell.md3" );
		cgs.media.rocketExplosionShader = trap_R_RegisterShader( "rocketExplosion" );
		cgs.media.debBlock[0] = trap_R_RegisterModel( "models/mapobjects/debris/brick1.md3" );
		cgs.media.debBlock[1] = trap_R_RegisterModel( "models/mapobjects/debris/brick2.md3" );
		cgs.media.debBlock[2] = trap_R_RegisterModel( "models/mapobjects/debris/brick3.md3" );
		cgs.media.debRock[0] = trap_R_RegisterModel( "models/mapobjects/debris/rubble1.md3" );
		cgs.media.debRock[1] = trap_R_RegisterModel( "models/mapobjects/debris/rubble2.md3" );
		cgs.media.debRock[2] = trap_R_RegisterModel( "models/mapobjects/debris/rubble3.md3" );
		cgs.media.debBounce1Sound = trap_S_RegisterSound( "sound/world/brickfall.wav", qfalse );
		cgs.media.debBounce2Sound = trap_S_RegisterSound( "sound/world/stonefall.wav", qfalse );
		cgs.media.sfx_dynamiteexp = trap_S_RegisterSound( "sound/weapons/dynamite/dynamite_exp.wav", qfalse );
		cgs.media.dynamiteBounceSound = trap_S_RegisterSound( "sound/weapons/dynamite/dynamite_bounce.wav", qfalse );
		cgs.media.grenadePulseSound[0] = trap_S_RegisterSound( "sound/weapons/grenade/grenpulse1.wav", qfalse );
		cgs.media.grenadePulseSound[1] = trap_S_RegisterSound( "sound/weapons/grenade/grenpulse2.wav", qfalse );
		cgs.media.grenadePulseSound[2] = trap_S_RegisterSound( "sound/weapons/grenade/grenpulse3.wav", qfalse );
		cgs.media.grenadePulseSound[3] = trap_S_RegisterSound( "sound/weapons/grenade/grenpulse4.wav", qfalse );
		cgs.media.grenadeBounceMetal[0] = trap_S_RegisterSound( "sound/weapons/grenade/hg_metal1a.wav", qfalse );
		cgs.media.grenadeBounceMetal[1] = trap_S_RegisterSound( "sound/weapons/grenade/hg_metal2a.wav", qfalse );
		cgs.media.grenadeBounceWood[0] = trap_S_RegisterSound( "sound/weapons/grenade/hg_wood1a.wav", qfalse );
		cgs.media.grenadeBounceWood[1] = trap_S_RegisterSound( "sound/weapons/grenade/hg_wood2a.wav", qfalse );
	}

	if ( ( weaponNum == WP_SNIPERRIFLE || weaponNum == WP_FG42SCOPE ) && !cgs.media.reticleShaderSimpleQ ) {
		cgs.media.reticleShaderSimpleQ = trap_R_RegisterShader( "gfx/misc/reticlesimple_quarter" );
	}
	if ( weaponNum == WP_SNOOPERSCOPE && !cgs.media.snooperShaderSimple ) {
		cgs.media.snooperShaderSimple = trap_R_RegisterShader( "gfx/misc/snoopersimple" );
	}

	if ( weaponNum == WP_FLAMETHROWER && !cgs.isRtcw && !cgs.media.flamethrowerFireStream ) {
		cgs.media.flamethrowerFireStream = trap_R_RegisterShader( "flamethrowerFireStream" );
		cgs.media.flameSound = trap_S_RegisterSound( "sound/weapons/flamethrower/fl_fire.wav", qfalse );
		cgs.media.flameBlowSound = trap_S_RegisterSound( "sound/weapons/flamethrower/fl_blow.wav", qfalse );
		cgs.media.flameStartSound = trap_S_RegisterSound( "sound/weapons/flamethrower/fl_start.wav", qfalse );
		cgs.media.flameStreamSound = trap_S_RegisterSound( "sound/weapons/flamethrower/fl_stream.wav", qfalse );
		CG_InitFlameChunks();
	}

	if ( weaponNum == WP_TESLA && !cgs.isRtcw && !cgs.media.teslaZapSounds[0] ) {
		cgs.media.lightningBoltShader = trap_R_RegisterShader( "lightningBolt" );
		cgs.media.lightningHitWallShader = trap_R_RegisterShader( "lightningHitWall" );
		cgs.media.teslaZapSounds[0] = trap_S_RegisterSound( "sound/weapons/tesla/zap2.wav", qfalse );
		cgs.media.teslaZapSounds[1] = trap_S_RegisterSound( "sound/weapons/tesla/zap3.wav", qfalse );
		cgs.media.teslaZapSounds[2] = trap_S_RegisterSound( "sound/world/electzap1.wav", qfalse );
		cgs.media.teslaZapSounds[3] = trap_S_RegisterSound( "sound/world/electzap2.wav", qfalse );
		cgs.media.teslaZapSounds[4] = trap_S_RegisterSound( "sound/world/electzap3.wav", qfalse );
		if ( trap_FS_FOpenFile( "sound/scenaric/xlabs/tesla_field_loop.wav", NULL, FS_READ ) > 0 ) {
			cgs.media.teslaLoopSound = trap_S_RegisterSound( "sound/scenaric/xlabs/tesla_field_loop.wav", qfalse );
		} else {
			cgs.media.teslaLoopSound = trap_S_RegisterSound( "sound/world/electloop.wav", qfalse );
		}
	}
}

static void CG_RegisterRtcwWeapon( int weaponNum, weaponInfo_t *weaponInfo ) {
	gitem_t		*item = NULL;
	gitem_t		*it, *ammo;
	const char	*tpModel = NULL;
	const char	*fpModel = NULL;
	const char	*iconPath = NULL;
	char		path[MAX_QPATH];
	char		dir[MAX_QPATH];
	vec3_t		mins, maxs;
	int			i, p;
	int			ammoWeap;

	CG_EnsureRtcwSharedWeaponMedia( weaponNum );

	// Prefer an RTCW weapon item registered in CS_ITEMS, then any RTCW weapon item for this slot
	for ( it = bg_itemlist + 1; it->classname; it++ ) {
		int idx = (int)( it - bg_itemlist );
		if ( it->giType == IT_WEAPON && it->giTag == weaponNum && BG_IsRtcwItem( idx ) ) {
			if ( cg_items[idx].registered ) {
				item = it;
				break;
			}
			if ( !item ) {
				item = it;
			}
		}
	}

	if ( !item ) {
		item = BG_FindItemForWeapon( weaponNum );
	}
	if ( !item ) {
		return;
	}

	weaponInfo->item = item;
	CG_RegisterItemVisuals( (int)( item - bg_itemlist ) );

	tpModel = item->world_model[0];
	fpModel = item->world_model[1] ? item->world_model[1] : tpModel;
	iconPath = item->icon;

	weaponInfo->isRtcwViewWeapon = qtrue;
	weaponInfo->weaponModel = trap_R_RegisterModel( tpModel );
	weaponInfo->viewWeaponModel = trap_R_RegisterModel( fpModel );
	if ( !weaponInfo->viewWeaponModel ) {
		weaponInfo->viewWeaponModel = weaponInfo->weaponModel;
	}

	if ( weaponInfo->weaponModel ) {
		trap_R_ModelBounds( weaponInfo->weaponModel, mins, maxs );
		for ( i = 0; i < 3; i++ ) {
			weaponInfo->weaponMidpoint[i] = mins[i] + 0.5f * ( maxs[i] - mins[i] );
		}
	}

	if ( iconPath && iconPath[0] ) {
		weaponInfo->weaponIcon = trap_R_RegisterShader( iconPath );
		weaponInfo->weaponIconSelect = trap_R_RegisterShader( va( "%s_select", iconPath ) );
		weaponInfo->ammoIcon = weaponInfo->weaponIcon;
	}

	ammoWeap = BG_FindAmmoForWeapon( weaponNum );
	for ( ammo = bg_itemlist + 1; ammo->classname; ammo++ ) {
		if ( ammo->giType == IT_AMMO && ammo->giTag == ammoWeap && BG_IsRtcwItem( (int)( ammo - bg_itemlist ) ) ) {
			break;
		}
	}
	if ( ammo && ammo->classname && ammo->world_model[0] ) {
		weaponInfo->ammoModel = trap_R_RegisterModel( ammo->world_model[0] );
	}

	if ( fpModel ) {
		int k;
		Q_strncpyz( dir, fpModel, sizeof( dir ) );
		for ( k = (int)strlen( dir ) - 1; k >= 0; k-- ) {
			if ( dir[k] == '/' || dir[k] == '\\' ) {
				dir[k + 1] = '\0';
				break;
			}
		}
		if ( k >= 0 ) {
			Com_sprintf( path, sizeof( path ), "%sweapon.cfg", dir );
			weaponInfo->hasWeapAnims = CG_ParseRtcwWeaponConfig( path, weaponInfo );
		}

		COM_StripExtension( fpModel, path, sizeof( path ) );
		Q_strcat( path, sizeof( path ), "_hand.md3" );
		weaponInfo->handsModel = trap_R_RegisterModel( path );

		COM_StripExtension( fpModel, path, sizeof( path ) );
		Q_strcat( path, sizeof( path ), "_flash.md3" );
		weaponInfo->viewFlashModel = trap_R_RegisterModel( path );

		for ( p = 0; p < MAX_RTCW_WEAP_PARTS; p++ ) {
			COM_StripExtension( fpModel, path, sizeof( path ) );
			if ( p == 0 ) {
				Q_strcat( path, sizeof( path ), "_barrel.md3" );
			} else if ( p == 6 ) {
				Q_strcat( path, sizeof( path ), "_barrel6b.md3" );
			} else {
				Q_strcat( path, sizeof( path ), va( "_barrel%d.md3", p + 1 ) );
			}
			weaponInfo->viewPartModels[p] = trap_R_RegisterModel( path );
		}
	}

	if ( tpModel ) {
		COM_StripExtension( tpModel, path, sizeof( path ) );
		Q_strcat( path, sizeof( path ), "_flash.md3" );
		weaponInfo->flashModel = trap_R_RegisterModel( path );
		if ( !weaponInfo->flashModel ) {
			weaponInfo->flashModel = weaponInfo->viewFlashModel;
		}
		if ( weaponNum == WP_VENOM ) {
			COM_StripExtension( tpModel, path, sizeof( path ) );
			Q_strcat( path, sizeof( path ), "_barrel.md3" );
			weaponInfo->barrelModel = trap_R_RegisterModel( path );
		}
	}

	switch ( weaponNum ) {
	case WP_RTCW_KNIFE:
		weaponInfo->flashSound[0] = trap_S_RegisterSound( "sound/weapons/knife/knife_slash1.wav", qfalse );
		weaponInfo->flashSound[1] = trap_S_RegisterSound( "sound/weapons/knife/knife_slash2.wav", qfalse );
		break;

	case WP_LUGER:
		MAKERGB( weaponInfo->flashDlightColor, 1.0f, 0.6f, 0.23f );
		weaponInfo->flashSound[0] = trap_S_RegisterSound( "sound/weapons/luger/lugerf1.wav", qfalse );
		weaponInfo->reloadSound = trap_S_RegisterSound( "sound/weapons/luger/luger_reload.wav", qfalse );
		weaponInfo->switchSound = trap_S_RegisterSound( "sound/weapons/luger/silencerremove.wav", qfalse );
		weaponInfo->ejectBrassFunc = CG_MachineGunEjectBrass;
		break;

	case WP_SILENCER:
		weaponInfo->viewFlashModel = 0;
		weaponInfo->flashModel = 0;
		weaponInfo->flashSound[0] = trap_S_RegisterSound( "sound/weapons/luger/silencerf1.wav", qfalse );
		weaponInfo->reloadSound = trap_S_RegisterSound( "sound/weapons/luger/luger_reload.wav", qfalse );
		weaponInfo->switchSound = trap_S_RegisterSound( "sound/weapons/luger/silencerattatch.wav", qfalse );
		weaponInfo->ejectBrassFunc = CG_MachineGunEjectBrass;
		break;

	case WP_COLT:
		MAKERGB( weaponInfo->flashDlightColor, 1.0f, 0.6f, 0.23f );
		weaponInfo->flashSound[0] = trap_S_RegisterSound( "sound/weapons/colt/coltf1.wav", qfalse );
		weaponInfo->reloadSound = trap_S_RegisterSound( "sound/weapons/colt/colt_reload.wav", qfalse );
		weaponInfo->ejectBrassFunc = CG_MachineGunEjectBrass;
		break;

	case WP_AKIMBO:
		MAKERGB( weaponInfo->flashDlightColor, 1.0f, 0.6f, 0.23f );
		weaponInfo->flashSound[0] = trap_S_RegisterSound( "sound/weapons/colt/coltf1.wav", qfalse );
		weaponInfo->reloadSound = trap_S_RegisterSound( "sound/weapons/colt/colt_reload2.wav", qfalse );
		weaponInfo->ejectBrassFunc = CG_MachineGunEjectBrass;
		break;

	case WP_MP40:
		MAKERGB( weaponInfo->flashDlightColor, 1.0f, 0.6f, 0.23f );
		weaponInfo->flashSound[0] = trap_S_RegisterSound( "sound/weapons/mp40/mp40f1.wav", qfalse );
		weaponInfo->reloadSound = trap_S_RegisterSound( "sound/weapons/mp40/mp40_reload.wav", qfalse );
		weaponInfo->ejectBrassFunc = CG_MachineGunEjectBrass;
		break;

	case WP_THOMPSON:
		MAKERGB( weaponInfo->flashDlightColor, 1.0f, 0.6f, 0.23f );
		weaponInfo->flashSound[0] = trap_S_RegisterSound( "sound/weapons/thompson/thompson.wav", qfalse );
		weaponInfo->reloadSound = trap_S_RegisterSound( "sound/weapons/thompson/thompson_reload.wav", qfalse );
		weaponInfo->ejectBrassFunc = CG_MachineGunEjectBrass;
		break;

	case WP_STEN:
		weaponInfo->viewFlashModel = 0; // Sten is suppressed (no muzzle flash)
		weaponInfo->flashModel = 0;
		weaponInfo->flashSound[0] = trap_S_RegisterSound( "sound/weapons/sten/stenf1.wav", qfalse );
		weaponInfo->reloadSound = trap_S_RegisterSound( "sound/weapons/sten/sten_reload.wav", qfalse );
		weaponInfo->overheatSound = trap_S_RegisterSound( "sound/weapons/sten/sten_overheat.wav", qfalse );
		weaponInfo->ejectBrassFunc = CG_MachineGunEjectBrass;
		break;

	case WP_MAUSER:
		MAKERGB( weaponInfo->flashDlightColor, 1.0f, 0.6f, 0.23f );
		weaponInfo->flashSound[0] = trap_S_RegisterSound( "sound/weapons/mauser/mauserf1.wav", qfalse );
		weaponInfo->flashEchoSound = trap_S_RegisterSound( "sound/weapons/mauser/mausere1.wav", qfalse );
		weaponInfo->lastShotSound = trap_S_RegisterSound( "sound/weapons/mauser/mauserf1_last.wav", qfalse );
		weaponInfo->reloadSound = trap_S_RegisterSound( "sound/weapons/mauser/mauser_reload.wav", qfalse );
		weaponInfo->modModel = trap_R_RegisterModel( "models/weapons2/mauser/v_mauser_scope.md3" );
		weaponInfo->ejectBrassFunc = CG_MachineGunEjectBrass;
		break;

	case WP_SNIPERRIFLE:
		MAKERGB( weaponInfo->flashDlightColor, 1.0f, 0.6f, 0.23f );
		weaponInfo->flashSound[0] = trap_S_RegisterSound( "sound/weapons/mauser/sniperf1.wav", qfalse );
		weaponInfo->flashEchoSound = trap_S_RegisterSound( "sound/weapons/mauser/mausere1.wav", qfalse );
		weaponInfo->reloadSound = trap_S_RegisterSound( "sound/weapons/mauser/sniper_reload.wav", qfalse );
		weaponInfo->ejectBrassFunc = CG_MachineGunEjectBrass;
		break;

	case WP_GARAND:
		MAKERGB( weaponInfo->flashDlightColor, 1.0f, 0.6f, 0.23f );
		weaponInfo->viewFlashModel = 0;
		weaponInfo->flashModel = 0;
		weaponInfo->flashSound[0] = trap_S_RegisterSound( "sound/weapons/garand/garandf1.wav", qfalse );
		weaponInfo->reloadSound = trap_S_RegisterSound( "sound/weapons/garand/garand_reload.wav", qfalse );
		weaponInfo->ejectBrassFunc = CG_MachineGunEjectBrass;
		break;

	case WP_SNOOPERSCOPE:
		weaponInfo->viewFlashModel = 0;
		weaponInfo->flashModel = 0;
		weaponInfo->flashSound[0] = trap_S_RegisterSound( "sound/weapons/garand/snooperf1.wav", qfalse );
		weaponInfo->reloadSound = trap_S_RegisterSound( "sound/weapons/garand/snooper_reload.wav", qfalse );
		weaponInfo->ejectBrassFunc = CG_MachineGunEjectBrass;
		break;

	case WP_FG42:
	case WP_FG42SCOPE:
		MAKERGB( weaponInfo->flashDlightColor, 1.0f, 0.6f, 0.23f );
		weaponInfo->flashSound[0] = trap_S_RegisterSound( "sound/weapons/fg42/fg42f1.wav", qfalse );
		weaponInfo->flashEchoSound = trap_S_RegisterSound( "sound/weapons/fg42/fg42e1.wav", qfalse );
		weaponInfo->reloadSound = trap_S_RegisterSound( "sound/weapons/fg42/fg42_reload.wav", qfalse );
		weaponInfo->ejectBrassFunc = CG_MachineGunEjectBrass;
		break;

	case WP_PANZERFAUST:
		weaponInfo->missileModel = trap_R_RegisterModel( "models/ammo/rocket/rocket.md3" );
		weaponInfo->missileSound = trap_S_RegisterSound( "sound/weapons/rocket/rockfly.wav", qfalse );
		weaponInfo->missileTrailFunc = CG_RocketTrail;
		weaponInfo->missileDlight = 220;
		weaponInfo->wiTrailTime = 2000;
		weaponInfo->trailRadius = 64;
		MAKERGB( weaponInfo->missileDlightColor, 1.0f, 0.75f, 0.2f );
		MAKERGB( weaponInfo->flashDlightColor, 1.0f, 0.75f, 0.2f );
		weaponInfo->flashSound[0] = trap_S_RegisterSound( "sound/weapons/rocket/rocklf1a.wav", qfalse );
		weaponInfo->ejectBrassFunc = CG_PanzerFaustEjectBrass;
		break;

	case WP_RTCW_GRENADE:
	case WP_RTCW_PINEAPPLE:
	case WP_RTCW_DYNAMITE:
		if ( weaponNum == WP_RTCW_GRENADE ) {
			weaponInfo->missileModel = trap_R_RegisterModel( "models/ammo/grenade1.md3" );
		} else if ( weaponNum == WP_RTCW_PINEAPPLE ) {
			weaponInfo->missileModel = trap_R_RegisterModel( "models/weapons2/grenade/pineapple.md3" );
		} else {
			weaponInfo->missileModel = trap_R_RegisterModel( "models/ammo/dynamite.md3" );
		}
		if ( !weaponInfo->missileModel ) {
			weaponInfo->missileModel = weaponInfo->weaponModel;
		}
		weaponInfo->flashSound[0] = trap_S_RegisterSound( "sound/weapons/grenade/grenlf1a.wav", qfalse );
		weaponInfo->missileTrailFunc = CG_GrenadeTrail;
		weaponInfo->wiTrailTime = ( weaponNum == WP_RTCW_DYNAMITE ) ? 700 : 1000;
		weaponInfo->trailRadius = 32;
		break;

	case WP_FLAMETHROWER:
		MAKERGB( weaponInfo->flashDlightColor, 1.0f, 0.7f, 0.3f );
		if ( !cgs.media.flamethrowerFireStream ) {
			cgs.media.flamethrowerFireStream = trap_R_RegisterShader( "flamethrowerFireStream" );
		}
		if ( !cgs.media.flameSound ) {
			cgs.media.flameSound = trap_S_RegisterSound( "sound/weapons/flamethrower/fl_fire.wav", qfalse );
			cgs.media.flameBlowSound = trap_S_RegisterSound( "sound/weapons/flamethrower/fl_blow.wav", qfalse );
			cgs.media.flameStartSound = trap_S_RegisterSound( "sound/weapons/flamethrower/fl_start.wav", qfalse );
			cgs.media.flameStreamSound = trap_S_RegisterSound( "sound/weapons/flamethrower/fl_stream.wav", qfalse );
		}
		CG_EnsureFlameChunksInitialized();
		break;

	case WP_TESLA:
		MAKERGB( weaponInfo->flashDlightColor, 0.2f, 0.6f, 1.0f );
		weaponInfo->flashSound[0] = trap_S_RegisterSound( "sound/weapons/tesla/zap2.wav", qfalse );
		if ( !cgs.media.lightningBoltShader ) {
			cgs.media.lightningBoltShader = trap_R_RegisterShader( "lightningBoltRtcw" );
		}
		if ( !cgs.media.lightningHitWallShader && trap_FS_FOpenFile( "sprites/lightningGlow.tga", NULL, FS_READ ) > 0 ) {
			cgs.media.lightningHitWallShader = trap_R_RegisterShader( "lightningHitWall" );
		}
		break;

	case WP_VENOM:
		MAKERGB( weaponInfo->flashDlightColor, 1.0f, 0.6f, 0.23f );
		weaponInfo->flashSound[0] = trap_S_RegisterSound( "sound/weapons/venom/venomf1.wav", qfalse );
		weaponInfo->reloadSound = trap_S_RegisterSound( "sound/weapons/venom/venom_reload.wav", qfalse );
		weaponInfo->overheatSound = trap_S_RegisterSound( "sound/weapons/venom/venom_overheat.wav", qfalse );
		weaponInfo->spinupSound = trap_S_RegisterSound( "sound/weapons/venom/venomsu1.wav", qfalse );
		weaponInfo->spindownSound = trap_S_RegisterSound( "sound/weapons/venom/venomsd1.wav", qfalse );
		weaponInfo->ejectBrassFunc = CG_MachineGunEjectBrass;
		break;

	default:
		break;
	}
}

/*
=================
CG_RegisterWeapon

The server says this item is used on this level
=================
*/
void CG_RegisterWeapon( int weaponNum ) {
	weaponInfo_t	*weaponInfo;
	gitem_t			*item, *ammo;
	char			path[MAX_QPATH];
	vec3_t			mins, maxs;
	int				i;

	if ( weaponNum <= 0 || weaponNum >= MAX_WEAPONS ) {
		return;
	}

	weaponInfo = &cg_weapons[weaponNum];

	if ( weaponInfo->registered ) {
		return;
	}

	memset( weaponInfo, 0, sizeof( *weaponInfo ) );
	weaponInfo->registered = qtrue;

	if ( BG_IsRtcwWeapon( weaponNum ) ) {
		CG_RegisterRtcwWeapon( weaponNum, weaponInfo );
		return;
	}

	if ( cgs.isRtcw ) {
		if ( !cgs.media.bulletFlashModel ) {
			cgs.media.bulletFlashModel = trap_R_RegisterModel( "models/weaphits/bullet.md3" );
		}
		if ( !cgs.media.ringFlashModel ) {
			cgs.media.ringFlashModel = trap_R_RegisterModel( "models/weaphits/ring02.md3" );
		}
		if ( !cgs.media.dishFlashModel ) {
			cgs.media.dishFlashModel = trap_R_RegisterModel( "models/weaphits/boom01.md3" );
		}
		if ( !cgs.media.plasmaBallShader ) {
			cgs.media.plasmaBallShader = trap_R_RegisterShader( "sprites/plasma1" );
		}
		if ( !cgs.media.energyMarkShader ) {
			cgs.media.energyMarkShader = trap_R_RegisterShader( "gfx/damage/plasma_mrk" );
		}
		if ( !cgs.media.sfx_plasmaexp ) {
			cgs.media.sfx_plasmaexp = trap_S_RegisterSound( "sound/weapons/plasma/plasmx1a.wav", qfalse );
		}
		if ( !cgs.media.sfx_rockexp ) {
			cgs.media.sfx_rockexp = trap_S_RegisterSound( "sound/weapons/rocket/rocklx1a.wav", qfalse );
		}
	}

	for ( item = bg_itemlist + 1 ; item->classname ; item++ ) {
		if ( item->giType == IT_WEAPON && item->giTag == weaponNum ) {
			weaponInfo->item = item;
			break;
		}
	}
	if ( !item->classname ) {
		CG_Error( "Couldn't find weapon %i", weaponNum );
	}
	CG_RegisterItemVisuals( item - bg_itemlist );

	// load cmodel before model so filecache works
	weaponInfo->weaponModel = trap_R_RegisterModel( item->world_model[0] );

	// calc midpoint for rotation
	trap_R_ModelBounds( weaponInfo->weaponModel, mins, maxs );
	for ( i = 0 ; i < 3 ; i++ ) {
		weaponInfo->weaponMidpoint[i] = mins[i] + 0.5 * ( maxs[i] - mins[i] );
	}

	weaponInfo->weaponIcon = trap_R_RegisterShader( item->icon );
	weaponInfo->ammoIcon = trap_R_RegisterShader( item->icon );

	for ( ammo = bg_itemlist + 1 ; ammo->classname ; ammo++ ) {
		if ( ammo->giType == IT_AMMO && ammo->giTag == weaponNum ) {
			break;
		}
	}
	if ( ammo->classname && ammo->world_model[0] ) {
		weaponInfo->ammoModel = trap_R_RegisterModel( ammo->world_model[0] );
	}

	COM_StripExtension( item->world_model[0], path, sizeof(path) );
	Q_strcat( path, sizeof(path), "_flash.md3" );
	weaponInfo->flashModel = trap_R_RegisterModel( path );

	COM_StripExtension( item->world_model[0], path, sizeof(path) );
	Q_strcat( path, sizeof(path), "_barrel.md3" );
	weaponInfo->barrelModel = trap_R_RegisterModel( path );

	COM_StripExtension( item->world_model[0], path, sizeof(path) );
	Q_strcat( path, sizeof(path), "_hand.md3" );
	weaponInfo->handsModel = trap_R_RegisterModel( path );

	if ( !weaponInfo->handsModel ) {
		weaponInfo->handsModel = trap_R_RegisterModel( "models/weapons2/shotgun/shotgun_hand.md3" );
	}

	switch ( weaponNum ) {
	case WP_GAUNTLET:
		MAKERGB( weaponInfo->flashDlightColor, 0.6f, 0.6f, 1.0f );
		weaponInfo->firingSound = trap_S_RegisterSound( "sound/weapons/melee/fstrun.wav", qfalse );
		weaponInfo->flashSound[0] = trap_S_RegisterSound( "sound/weapons/melee/fstatck.wav", qfalse );
		break;

	case WP_LIGHTNING:
		MAKERGB( weaponInfo->flashDlightColor, 0.6f, 0.6f, 1.0f );
		weaponInfo->readySound = trap_S_RegisterSound( "sound/weapons/melee/fsthum.wav", qfalse );
		weaponInfo->firingSound = trap_S_RegisterSound( "sound/weapons/lightning/lg_hum.wav", qfalse );

		weaponInfo->flashSound[0] = trap_S_RegisterSound( "sound/weapons/lightning/lg_fire.wav", qfalse );
		cgs.media.lightningShader = trap_R_RegisterShader( "lightningBoltNew");
		cgs.media.lightningExplosionModel = trap_R_RegisterModel( "models/weaphits/crackle.md3" );
		cgs.media.sfx_lghit1 = trap_S_RegisterSound( "sound/weapons/lightning/lg_hit.wav", qfalse );
		cgs.media.sfx_lghit2 = trap_S_RegisterSound( "sound/weapons/lightning/lg_hit2.wav", qfalse );
		cgs.media.sfx_lghit3 = trap_S_RegisterSound( "sound/weapons/lightning/lg_hit3.wav", qfalse );

		break;

	case WP_GRAPPLING_HOOK:
		MAKERGB( weaponInfo->flashDlightColor, 0.6f, 0.6f, 1.0f );
		weaponInfo->missileModel = trap_R_RegisterModel( "models/ammo/rocket/rocket.md3" );
		weaponInfo->missileTrailFunc = CG_GrappleTrail;
		weaponInfo->missileDlight = 200;
		MAKERGB( weaponInfo->missileDlightColor, 1, 0.75f, 0 );
		weaponInfo->readySound = trap_S_RegisterSound( "sound/weapons/melee/fsthum.wav", qfalse );
		weaponInfo->firingSound = trap_S_RegisterSound( "sound/weapons/melee/fstrun.wav", qfalse );
		cgs.media.lightningShader = trap_R_RegisterShader( "lightningBoltNew");
		break;

#ifdef MISSIONPACK
	case WP_CHAINGUN:
		weaponInfo->firingSound = trap_S_RegisterSound( "sound/weapons/vulcan/wvulfire.wav", qfalse );
		MAKERGB( weaponInfo->flashDlightColor, 1, 1, 0 );
		weaponInfo->flashSound[0] = trap_S_RegisterSound( "sound/weapons/vulcan/vulcanf1b.wav", qfalse );
		weaponInfo->flashSound[1] = trap_S_RegisterSound( "sound/weapons/vulcan/vulcanf2b.wav", qfalse );
		weaponInfo->flashSound[2] = trap_S_RegisterSound( "sound/weapons/vulcan/vulcanf3b.wav", qfalse );
		weaponInfo->flashSound[3] = trap_S_RegisterSound( "sound/weapons/vulcan/vulcanf4b.wav", qfalse );
		weaponInfo->ejectBrassFunc = CG_MachineGunEjectBrass;
		cgs.media.bulletExplosionShader = trap_R_RegisterShader( "bulletExplosion" );
		break;
#endif

	case WP_MACHINEGUN:
		MAKERGB( weaponInfo->flashDlightColor, 1, 1, 0 );
		weaponInfo->flashSound[0] = trap_S_RegisterSound( "sound/weapons/machinegun/machgf1b.wav", qfalse );
		weaponInfo->flashSound[1] = trap_S_RegisterSound( "sound/weapons/machinegun/machgf2b.wav", qfalse );
		weaponInfo->flashSound[2] = trap_S_RegisterSound( "sound/weapons/machinegun/machgf3b.wav", qfalse );
		weaponInfo->flashSound[3] = trap_S_RegisterSound( "sound/weapons/machinegun/machgf4b.wav", qfalse );
		weaponInfo->ejectBrassFunc = CG_MachineGunEjectBrass;
		cgs.media.bulletExplosionShader = trap_R_RegisterShader( "bulletExplosion" );
		break;

	case WP_SHOTGUN:
		MAKERGB( weaponInfo->flashDlightColor, 1, 1, 0 );
		weaponInfo->flashSound[0] = trap_S_RegisterSound( "sound/weapons/shotgun/sshotf1b.wav", qfalse );
		weaponInfo->ejectBrassFunc = CG_ShotgunEjectBrass;
		break;

	case WP_ROCKET_LAUNCHER:
		weaponInfo->missileModel = trap_R_RegisterModel( "models/ammo/rocket/rocket.md3" );
		weaponInfo->missileSound = trap_S_RegisterSound( "sound/weapons/rocket/rockfly.wav", qfalse );
		weaponInfo->missileTrailFunc = CG_RocketTrail;
		weaponInfo->missileDlight = 200;
		weaponInfo->wiTrailTime = 2000;
		weaponInfo->trailRadius = 64;
		
		MAKERGB( weaponInfo->missileDlightColor, 1, 0.75f, 0 );
		MAKERGB( weaponInfo->flashDlightColor, 1, 0.75f, 0 );

		weaponInfo->flashSound[0] = trap_S_RegisterSound( "sound/weapons/rocket/rocklf1a.wav", qfalse );
		cgs.media.rocketExplosionShader = trap_R_RegisterShader( "rocketExplosion" );
		break;

#ifdef MISSIONPACK
	case WP_PROX_LAUNCHER:
		weaponInfo->missileModel = trap_R_RegisterModel( "models/weaphits/proxmine.md3" );
		weaponInfo->missileTrailFunc = CG_GrenadeTrail;
		weaponInfo->wiTrailTime = 700;
		weaponInfo->trailRadius = 32;
		MAKERGB( weaponInfo->flashDlightColor, 1, 0.70f, 0 );
		weaponInfo->flashSound[0] = trap_S_RegisterSound( "sound/weapons/proxmine/wstbfire.wav", qfalse );
		cgs.media.grenadeExplosionShader = trap_R_RegisterShader( "grenadeExplosion" );
		break;
#endif

	case WP_GRENADE_LAUNCHER:
		weaponInfo->missileModel = trap_R_RegisterModel( "models/ammo/grenade1.md3" );
		weaponInfo->missileTrailFunc = CG_GrenadeTrail;
		weaponInfo->wiTrailTime = 700;
		weaponInfo->trailRadius = 32;
		MAKERGB( weaponInfo->flashDlightColor, 1, 0.70f, 0 );
		weaponInfo->flashSound[0] = trap_S_RegisterSound( "sound/weapons/grenade/grenlf1a.wav", qfalse );
		cgs.media.grenadeExplosionShader = trap_R_RegisterShader( "grenadeExplosion" );
		break;

#ifdef MISSIONPACK
	case WP_NAILGUN:
		weaponInfo->ejectBrassFunc = CG_NailgunEjectBrass;
		weaponInfo->missileTrailFunc = CG_NailTrail;
//		weaponInfo->missileSound = trap_S_RegisterSound( "sound/weapons/nailgun/wnalflit.wav", qfalse );
		weaponInfo->trailRadius = 16;
		weaponInfo->wiTrailTime = 250;
		weaponInfo->missileModel = trap_R_RegisterModel( "models/weaphits/nail.md3" );
		MAKERGB( weaponInfo->flashDlightColor, 1, 0.75f, 0 );
		weaponInfo->flashSound[0] = trap_S_RegisterSound( "sound/weapons/nailgun/wnalfire.wav", qfalse );
		break;
#endif

	case WP_PLASMAGUN:
//		weaponInfo->missileModel = cgs.media.invulnerabilityPowerupModel;
		weaponInfo->missileTrailFunc = CG_PlasmaTrail;
		weaponInfo->missileSound = trap_S_RegisterSound( "sound/weapons/plasma/lasfly.wav", qfalse );
		MAKERGB( weaponInfo->flashDlightColor, 0.6f, 0.6f, 1.0f );
		weaponInfo->flashSound[0] = trap_S_RegisterSound( "sound/weapons/plasma/hyprbf1a.wav", qfalse );
		cgs.media.plasmaExplosionShader = trap_R_RegisterShader( "plasmaExplosion" );
		cgs.media.railRingsShader = trap_R_RegisterShader( "railDisc" );
		break;

	case WP_RAILGUN:
		weaponInfo->readySound = trap_S_RegisterSound( "sound/weapons/railgun/rg_hum.wav", qfalse );
		MAKERGB( weaponInfo->flashDlightColor, 1, 0.5f, 0 );
		weaponInfo->flashSound[0] = trap_S_RegisterSound( "sound/weapons/railgun/railgf1a.wav", qfalse );
		cgs.media.railExplosionShader = trap_R_RegisterShader( "railExplosion" );
		cgs.media.railRingsShader = trap_R_RegisterShader( "railDisc" );
		cgs.media.railCoreShader = trap_R_RegisterShader( "railCore" );
		break;

	case WP_BFG:
		weaponInfo->readySound = trap_S_RegisterSound( "sound/weapons/bfg/bfg_hum.wav", qfalse );
		MAKERGB( weaponInfo->flashDlightColor, 1, 0.7f, 1 );
		weaponInfo->flashSound[0] = trap_S_RegisterSound( "sound/weapons/bfg/bfg_fire.wav", qfalse );
		cgs.media.bfgExplosionShader = trap_R_RegisterShader( "bfgExplosion" );
		weaponInfo->missileModel = trap_R_RegisterModel( "models/weaphits/bfg.md3" );
		weaponInfo->missileSound = trap_S_RegisterSound( "sound/weapons/rocket/rockfly.wav", qfalse );
		break;

	 default:
		MAKERGB( weaponInfo->flashDlightColor, 1, 1, 1 );
		weaponInfo->flashSound[0] = trap_S_RegisterSound( "sound/weapons/rocket/rocklf1a.wav", qfalse );
		break;
	}
}

/*
=================
CG_RegisterItemVisuals

The server says this item is used on this level
=================
*/
void CG_RegisterItemVisuals( int itemNum ) {
	itemInfo_t		*itemInfo;
	gitem_t			*item;

	if ( itemNum < 0 || itemNum >= bg_numItems ) {
		CG_Error( "CG_RegisterItemVisuals: itemNum %d out of range [0-%d]", itemNum, bg_numItems-1 );
	}

	itemInfo = &cg_items[ itemNum ];
	if ( itemInfo->registered ) {
		return;
	}

	item = &bg_itemlist[ itemNum ];

	memset( itemInfo, 0, sizeof( *itemInfo ) );
	itemInfo->registered = qtrue;

	itemInfo->models[0] = trap_R_RegisterModel( item->world_model[0] );
	if ( item->world_model[2] ) {
		itemInfo->models[2] = trap_R_RegisterModel( item->world_model[2] );
	}

	// Shared Q3/RTCW pickup classnames: when Q3's world_model[0] is absent (RTCW mode),
	// automatically fall back to RTCW's .mdc pickup models, HUD icons, and sounds
	if ( !itemInfo->models[0] && item->classname ) {
		const char *rtcwModel = NULL;
		const char *rtcwIcon = NULL;
		const char *rtcwSound = NULL;

		if ( !Q_stricmp( item->classname, "item_health_small" ) ) {
			rtcwModel = "models/powerups/health/health_s.md3";
			rtcwIcon = "icons/iconh_small";
			rtcwSound = "sound/pickup/health/health_pickup.wav";
		} else if ( !Q_stricmp( item->classname, "item_health" ) ) {
			rtcwModel = "models/powerups/health/health_m.md3";
			rtcwIcon = "icons/iconh_med";
			rtcwSound = "sound/pickup/health/health_pickup.wav";
		} else if ( !Q_stricmp( item->classname, "item_health_large" ) ) {
			rtcwModel = "models/powerups/health/health_l.md3";
			rtcwIcon = "icons/iconh_med";
			rtcwSound = "sound/pickup/health/health_pickup.wav";
		} else if ( !Q_stricmp( item->classname, "item_armor_body" ) ||
					!Q_stricmp( item->classname, "item_armor_combat" ) ) {
			rtcwModel = "models/powerups/armor/armor_body1.md3";
			rtcwIcon = "icons/iconh_med";
			rtcwSound = "sound/pickup/armor/body_pickup.wav";
		} else if ( !Q_stricmp( item->classname, "ammo_grenades" ) ) {
			rtcwModel = "models/powerups/ammo/amgren_bag.md3";
			rtcwIcon = "icons/icona_grenade";
			rtcwSound = "sound/misc/am_pkup.wav";
		}

		if ( rtcwModel ) {
			itemInfo->models[0] = trap_R_RegisterModel( rtcwModel );
			itemInfo->icon = trap_R_RegisterShader( rtcwIcon );
			if ( rtcwSound && trap_FS_FOpenFile( rtcwSound, NULL, FS_READ ) > 0 ) {
				itemInfo->pickupSound = trap_S_RegisterSound( rtcwSound, qfalse );
			}
			return;
		}
	}

	itemInfo->icon = trap_R_RegisterShader( item->icon );
	if ( item->pickup_sound && trap_FS_FOpenFile( item->pickup_sound, NULL, FS_READ ) > 0 ) {
		itemInfo->pickupSound = trap_S_RegisterSound( item->pickup_sound, qfalse );
	}

	if ( item->giType == IT_WEAPON ) {
		if ( BG_IsRtcwItem( itemNum ) && item->world_model[0] ) {
			char path[MAX_QPATH];

			COM_StripExtension( item->world_model[0], path, sizeof( path ) );
			Q_strcat( path, sizeof( path ), "_stand.md3" );
			itemInfo->standModel = trap_R_RegisterModel( path );

			COM_StripExtension( item->world_model[0], path, sizeof( path ) );
			Q_strcat( path, sizeof( path ), "_barrel.md3" );
			itemInfo->barrelModel = trap_R_RegisterModel( path );
		} else if ( cgs.isRtcw && !Q_stricmp( item->classname, "weapon_grenadelauncher" ) ) {
			itemInfo->models[0] = trap_R_RegisterModel( "models/weapons2/grenade/grenade.md3" );
			itemInfo->icon = trap_R_RegisterShader( "icons/iconw_grenade_1" );
		}
		CG_RegisterWeapon( item->giTag );
	}

	//
	// powerups have an accompanying ring or sphere
	//
	if ( item->giType == IT_POWERUP || item->giType == IT_HEALTH || 
		item->giType == IT_ARMOR || item->giType == IT_HOLDABLE ) {
		if ( item->world_model[1] ) {
			itemInfo->models[1] = trap_R_RegisterModel( item->world_model[1] );
		}
	}
}


/*
========================================================================================

VIEW WEAPON

========================================================================================
*/

/*
=================
CG_MapTorsoToWeaponFrame

=================
*/
static int CG_MapTorsoToWeaponFrame( clientInfo_t *ci, int frame ) {

	if ( !ci || ci->animations[TORSO_DROP].numFrames <= 0 ) {
		return 0;
	}

	// change weapon
	if ( frame >= ci->animations[TORSO_DROP].firstFrame 
		&& frame < ci->animations[TORSO_DROP].firstFrame + 9 ) {
		return frame - ci->animations[TORSO_DROP].firstFrame + 6;
	}

	// stand attack
	if ( frame >= ci->animations[TORSO_ATTACK].firstFrame 
		&& frame < ci->animations[TORSO_ATTACK].firstFrame + 6 ) {
		return 1 + frame - ci->animations[TORSO_ATTACK].firstFrame;
	}

	// stand attack 2
	if ( frame >= ci->animations[TORSO_ATTACK2].firstFrame 
		&& frame < ci->animations[TORSO_ATTACK2].firstFrame + 6 ) {
		return 1 + frame - ci->animations[TORSO_ATTACK2].firstFrame;
	}
	
	return 0;
}


/*
==============
CG_CalculateWeaponPosition
==============
*/
static void CG_CalculateWeaponPosition( vec3_t origin, vec3_t angles ) {
	float	scale;
	int		delta;
	float	fracsin;

	VectorCopy( cg.refdef.vieworg, origin );
	VectorCopy( cg.refdefViewAngles, angles );

	// on odd legs, invert some angles
	if ( cg.bobcycle & 1 ) {
		scale = -cg.xyspeed;
	} else {
		scale = cg.xyspeed;
	}

	// gun angles from bobbing
	angles[ROLL] += scale * cg.bobfracsin * 0.005;
	angles[YAW] += scale * cg.bobfracsin * 0.01;
	angles[PITCH] += cg.xyspeed * cg.bobfracsin * 0.005;

	// drop the weapon when landing
	delta = cg.time - cg.landTime;
	if ( delta < LAND_DEFLECT_TIME ) {
		origin[2] += cg.landChange*0.25 * delta / LAND_DEFLECT_TIME;
	} else if ( delta < LAND_DEFLECT_TIME + LAND_RETURN_TIME ) {
		origin[2] += cg.landChange*0.25 * 
			(LAND_DEFLECT_TIME + LAND_RETURN_TIME - delta) / LAND_RETURN_TIME;
	}

#if 0
	// drop the weapon when stair climbing
	delta = cg.time - cg.stepTime;
	if ( delta < STEP_TIME/2 ) {
		origin[2] -= cg.stepChange*0.25 * delta / (STEP_TIME/2);
	} else if ( delta < STEP_TIME ) {
		origin[2] -= cg.stepChange*0.25 * (STEP_TIME - delta) / (STEP_TIME/2);
	}
#endif

	// idle drift
	scale = cg.xyspeed + 40;
	fracsin = sin( cg.time * 0.001 );
	angles[ROLL] += scale * fracsin * 0.01;
	angles[YAW] += scale * fracsin * 0.01;
	angles[PITCH] += scale * fracsin * 0.01;
}


/*
===============
CG_LightningBolt

Origin will be the exact tag point, which is slightly
different than the muzzle point used for determining hits.
The cent should be the non-predicted cent if it is from the player,
so the endpoint will reflect the simulated strike (lagging the predicted
angle)
===============
*/
static void CG_LightningBolt( centity_t *cent, vec3_t origin ) {
	trace_t  trace;
	refEntity_t  beam;
	vec3_t   forward;
	vec3_t   muzzlePoint, endPoint;
	int      anim;

	if (cent->currentState.weapon != WP_LIGHTNING) {
		return;
	}

	memset( &beam, 0, sizeof( beam ) );

	// CPMA  "true" lightning
	if ((cent->currentState.number == cg.predictedPlayerState.clientNum) && (cg_trueLightning.value != 0)) {
		vec3_t angle;
		int i;

		for (i = 0; i < 3; i++) {
			float a = cent->lerpAngles[i] - cg.refdefViewAngles[i];
			if (a > 180) {
				a -= 360;
			}
			if (a < -180) {
				a += 360;
			}

			angle[i] = cg.refdefViewAngles[i] + a * (1.0 - cg_trueLightning.value);
			if (angle[i] < 0) {
				angle[i] += 360;
			}
			if (angle[i] > 360) {
				angle[i] -= 360;
			}
		}

		AngleVectors(angle, forward, NULL, NULL );
		VectorCopy(cent->lerpOrigin, muzzlePoint );
//		VectorCopy(cg.refdef.vieworg, muzzlePoint );
	} else {
		// !CPMA
		AngleVectors( cent->lerpAngles, forward, NULL, NULL );
		VectorCopy(cent->lerpOrigin, muzzlePoint );
	}

	anim = cent->currentState.legsAnim & ~ANIM_TOGGLEBIT;
	if ( anim == LEGS_WALKCR || anim == LEGS_IDLECR ) {
		muzzlePoint[2] += CROUCH_VIEWHEIGHT;
	} else {
		muzzlePoint[2] += DEFAULT_VIEWHEIGHT;
	}

	VectorMA( muzzlePoint, 14, forward, muzzlePoint );

	// project forward by the lightning range
	VectorMA( muzzlePoint, LIGHTNING_RANGE, forward, endPoint );

	// see if it hit a wall
	CG_Trace( &trace, muzzlePoint, vec3_origin, vec3_origin, endPoint, 
		cent->currentState.number, MASK_SHOT );

	// this is the endpoint
	VectorCopy( trace.endpos, beam.oldorigin );

	// use the provided origin, even though it may be slightly
	// different than the muzzle origin
	VectorCopy( origin, beam.origin );

	beam.reType = RT_LIGHTNING;
	beam.customShader = cgs.media.lightningShader;
	trap_R_AddRefEntityToScene( &beam );

	// add the impact flare if it hit something
	if ( trace.fraction < 1.0 ) {
		vec3_t	angles;
		vec3_t	dir;

		VectorSubtract( beam.oldorigin, beam.origin, dir );
		VectorNormalize( dir );

		memset( &beam, 0, sizeof( beam ) );
		beam.hModel = cgs.media.lightningExplosionModel;

		VectorMA( trace.endpos, -16, dir, beam.origin );

		// make a random orientation
		angles[0] = rand() % 360;
		angles[1] = rand() % 360;
		angles[2] = rand() % 360;
		AnglesToAxis( angles, beam.axis );
		trap_R_AddRefEntityToScene( &beam );
	}
}
/*

static void CG_LightningBolt( centity_t *cent, vec3_t origin ) {
	trace_t		trace;
	refEntity_t		beam;
	vec3_t			forward;
	vec3_t			muzzlePoint, endPoint;

	if ( cent->currentState.weapon != WP_LIGHTNING ) {
		return;
	}

	memset( &beam, 0, sizeof( beam ) );

	// find muzzle point for this frame
	VectorCopy( cent->lerpOrigin, muzzlePoint );
	AngleVectors( cent->lerpAngles, forward, NULL, NULL );

	// FIXME: crouch
	muzzlePoint[2] += DEFAULT_VIEWHEIGHT;

	VectorMA( muzzlePoint, 14, forward, muzzlePoint );

	// project forward by the lightning range
	VectorMA( muzzlePoint, LIGHTNING_RANGE, forward, endPoint );

	// see if it hit a wall
	CG_Trace( &trace, muzzlePoint, vec3_origin, vec3_origin, endPoint, 
		cent->currentState.number, MASK_SHOT );

	// this is the endpoint
	VectorCopy( trace.endpos, beam.oldorigin );

	// use the provided origin, even though it may be slightly
	// different than the muzzle origin
	VectorCopy( origin, beam.origin );

	beam.reType = RT_LIGHTNING;
	beam.customShader = cgs.media.lightningShader;
	trap_R_AddRefEntityToScene( &beam );

	// add the impact flare if it hit something
	if ( trace.fraction < 1.0 ) {
		vec3_t	angles;
		vec3_t	dir;

		VectorSubtract( beam.oldorigin, beam.origin, dir );
		VectorNormalize( dir );

		memset( &beam, 0, sizeof( beam ) );
		beam.hModel = cgs.media.lightningExplosionModel;

		VectorMA( trace.endpos, -16, dir, beam.origin );

		// make a random orientation
		angles[0] = rand() % 360;
		angles[1] = rand() % 360;
		angles[2] = rand() % 360;
		AnglesToAxis( angles, beam.axis );
		trap_R_AddRefEntityToScene( &beam );
	}
}
*/


/*
======================
CG_MachinegunSpinAngle
======================
*/
#define		SPIN_SPEED	0.9
#define		COAST_TIME	1000
static float	CG_MachinegunSpinAngle( centity_t *cent ) {
	int		delta;
	float	angle;
	float	speed;

	delta = cg.time - cent->pe.barrelTime;
	if ( cent->pe.barrelSpinning ) {
		angle = cent->pe.barrelAngle + delta * SPIN_SPEED;
	} else {
		if ( delta > COAST_TIME ) {
			delta = COAST_TIME;
		}

		speed = 0.5 * ( SPIN_SPEED + (float)( COAST_TIME - delta ) / COAST_TIME );
		angle = cent->pe.barrelAngle + delta * speed;
	}

	if ( cent->pe.barrelSpinning == !(cent->currentState.eFlags & EF_FIRING) ) {
		cent->pe.barrelTime = cg.time;
		cent->pe.barrelAngle = AngleMod( angle );
		cent->pe.barrelSpinning = !!(cent->currentState.eFlags & EF_FIRING);
#ifdef MISSIONPACK
		if ( cent->currentState.weapon == WP_CHAINGUN && !cent->pe.barrelSpinning ) {
			trap_S_StartSound( NULL, cent->currentState.number, CHAN_WEAPON, trap_S_RegisterSound( "sound/weapons/vulcan/wvulwind.wav", qfalse ) );
		}
#endif
	}

	return angle;
}

/*
======================
CG_VenomSpinAngle

RTCW 8-barrel Venom rotary chaingun wind-up, full-speed spin, and coast-down
======================
*/
#define VENOM_SPINUP_TIME	750
#define VENOM_SPIN_SPEED	1.0f
#define VENOM_COAST_TIME	2000

static float CG_VenomSpinAngle( centity_t *cent ) {
	int			delta;
	float		angle;
	qboolean	firing;

	if ( cent->pe.barrelTime == 0 ) {
		cent->pe.barrelTime = cg.time - VENOM_COAST_TIME;
		cent->pe.barrelAngle = 0.0f;
	}

	firing = ( cent->currentState.eFlags & EF_FIRING ) ? qtrue : qfalse;
	if ( cent == &cg.predictedPlayerEntity || ( cg.snap && cent->currentState.number == cg.snap->ps.clientNum ) ) {
		if ( !( cg.predictedPlayerState.eFlags & EF_FIRING ) || cg.predictedPlayerState.weaponstate != WEAPON_FIRING ) {
			firing = qfalse;
		}
	}
	if ( cent->overheatTime > 0 && cg.time - cent->overheatTime < 2000 ) {
		firing = qfalse;
	}

	delta = cg.time - cent->pe.barrelTime;
	if ( delta < 0 ) {
		delta = 0;
	}

	if ( cent->pe.barrelSpinning ) {
		if ( delta < VENOM_SPINUP_TIME ) {
			angle = cent->pe.barrelAngle + 0.5f * VENOM_SPIN_SPEED * (float)delta * (float)delta / (float)VENOM_SPINUP_TIME;
		} else {
			angle = cent->pe.barrelAngle + 0.5f * VENOM_SPIN_SPEED * (float)VENOM_SPINUP_TIME +
				VENOM_SPIN_SPEED * (float)( delta - VENOM_SPINUP_TIME );
		}
	} else {
		int coastDelta = ( delta > VENOM_COAST_TIME ) ? VENOM_COAST_TIME : delta;
		angle = cent->pe.barrelAngle + VENOM_SPIN_SPEED * ( (float)coastDelta -
			0.5f * (float)coastDelta * (float)coastDelta / (float)VENOM_COAST_TIME );
	}

	if ( cent->pe.barrelSpinning == !firing ) {
		int entNum = ( cent == &cg.predictedPlayerEntity && cg.snap ) ? cg.snap->ps.clientNum : cent->currentState.number;
		cent->pe.barrelTime = cg.time;
		cent->pe.barrelAngle = AngleMod( angle );
		cent->pe.barrelSpinning = firing ? qtrue : qfalse;

		if ( cent->pe.barrelSpinning ) {
			if ( cg_weapons[WP_VENOM].spinupSound ) {
				trap_S_StartSound( NULL, entNum, CHAN_WEAPON, cg_weapons[WP_VENOM].spinupSound );
			}
		} else {
			if ( cg_weapons[WP_VENOM].spindownSound ) {
				trap_S_StartSound( NULL, entNum, CHAN_WEAPON, cg_weapons[WP_VENOM].spindownSound );
			}
		}
	}

	return angle;
}

/*
======================
CG_TeslaSpinAngle

RTCW Tesla coil continuous copper-coil & plasma-wrap rotation
======================
*/
#define TESLA_SPINSPEED		0.05f
#define TESLA_IDLESPEED		0.15f

static float CG_TeslaSpinAngle( centity_t *cent ) {
	int			delta;
	float		angle;
	qboolean	firing;

	if ( cent->pe.barrelTime <= 0 || cg.time - cent->pe.barrelTime > 500 ) {
		cent->pe.barrelTime = cg.time;
	}

	delta = cg.time - cent->pe.barrelTime;
	if ( delta < 0 ) {
		delta = 0;
	}

	firing = ( cent->currentState.eFlags & EF_FIRING ) ? qtrue : qfalse;
	if ( cent == &cg.predictedPlayerEntity || ( cg.snap && cent->currentState.number == cg.snap->ps.clientNum ) ) {
		firing = ( ( cg.predictedPlayerState.eFlags & EF_FIRING ) && cg.predictedPlayerState.weaponstate == WEAPON_FIRING ) ? qtrue : qfalse;
	}

	angle = cent->pe.barrelAngle + (float)delta * ( firing ? TESLA_SPINSPEED : TESLA_IDLESPEED );
	cent->pe.barrelAngle = AngleMod( angle );
	cent->pe.barrelTime = cg.time;

	return cent->pe.barrelAngle;
}

/*
======================
CG_TeslaTargetOrigin

Computes world-space aim center for players, RTCW props, and breakable func_explosive brushes
======================
*/
static qboolean CG_TeslaTargetOrigin( const centity_t *ctrav, int excludeEntNum, vec3_t outPos ) {
	const entityState_t *es = &ctrav->currentState;

	if ( !ctrav->currentValid || es->number == excludeEntNum ) {
		return qfalse;
	}
	if ( es->eFlags & ( EF_DEAD | EF_NODRAW ) ) {
		return qfalse;
	}

	if ( es->eType == ET_PLAYER ) {
		if ( cgs.gametype >= GT_TEAM && cg.snap &&
			 cgs.clientinfo[es->number].infoValid &&
			 cgs.clientinfo[es->number].team == cg.snap->ps.persistant[PERS_TEAM] ) {
			return qfalse;
		}
		VectorCopy( ctrav->lerpOrigin, outPos );
		outPos[2] += 16.0f;
		return qtrue;
	}

	if ( es->eType == ET_AI_CHARACTER ) {
		if ( es->generic1 & 1 ) {
			return qfalse;
		}
		VectorCopy( ctrav->lerpOrigin, outPos );
		outPos[2] += 18.0f;
		return qtrue;
	}

	if ( es->eType == ET_PROP ) {
		VectorCopy( ctrav->lerpOrigin, outPos );
		outPos[2] += 14.0f;
		return qtrue;
	}

	if ( es->eType == ET_MOVER && es->legsAnim == 1 && es->solid == SOLID_BMODEL &&
		 es->modelindex > 0 && es->modelindex < MAX_MODELS && cgs.inlineDrawModel[es->modelindex] ) {
		vec3_t bmins, bmaxs;
		trap_R_ModelBounds( cgs.inlineDrawModel[es->modelindex], bmins, bmaxs );
		VectorAdd( bmins, bmaxs, outPos );
		VectorScale( outPos, 0.5f, outPos );
		VectorAdd( outPos, ctrav->lerpOrigin, outPos );
		return qtrue;
	}

	return qfalse;
}

/*
======================
CG_PlayerTeslaCoilFire

RTCW multi-branch Tesla coil lightning discharge, target locking, sparks, and cyan dynamic light
======================
*/
static void CG_PlayerTeslaCoilFire( centity_t *cent, vec3_t flashorigin, const vec3_t fireAngles ) {
	int		i, j, pointTests = 0;
	int		entNum;
	float	maxDist;
	vec3_t	tagPos, traceOrg, viewAngles, viewDir, testPos, vec;
	trace_t	tr;
	int		visEnemies[16];
	float	visDists[16];
	int		visEnemiesSorted[MAX_TESLA_BOLTS];
	int		numEnemies, numSorted = 0;

	entNum = ( cent == &cg.predictedPlayerEntity && cg.snap ) ? cg.snap->ps.clientNum : cent->currentState.number;
	VectorCopy( fireAngles, viewAngles );
	AngleVectors( viewAngles, viewDir, NULL, NULL );

	if ( cg.snap && entNum == cg.snap->ps.clientNum && !cg.renderingThirdPerson ) {
		VectorCopy( cg.refdef.vieworg, traceOrg );
	} else {
		VectorCopy( cent->lerpOrigin, traceOrg );
		traceOrg[2] += DEFAULT_VIEWHEIGHT;
	}

	maxDist = (float)TESLA_RANGE;
	VectorCopy( flashorigin, tagPos );

	// Periodically refresh visible lock-on targets in the player's view cone
	if ( !cent->pe.teslaDamageApplyTime || cent->pe.teslaDamageApplyTime < cg.time - 150 ) {
		numEnemies = 0;
		for ( i = 0; i < MAX_GENTITIES && numEnemies < 16; i++ ) {
			vec3_t targPos;
			float dist;

			if ( !CG_TeslaTargetOrigin( &cg_entities[i], entNum, targPos ) ) {
				continue;
			}
			dist = Distance( tagPos, targPos );
			if ( dist <= 1.0f || dist > maxDist ) {
				continue;
			}
			VectorSubtract( targPos, traceOrg, vec );
			VectorNormalize( vec );
			if ( DotProduct( viewDir, vec ) < 0.72f ) {
				continue;
			}
			CG_Trace( &tr, traceOrg, NULL, NULL, targPos, entNum, MASK_SHOT );
			if ( tr.fraction == 1.0f || tr.entityNum == i ) {
				visDists[numEnemies] = dist;
				visEnemies[numEnemies++] = i;
			}
		}

		for ( j = 0; j < MAX_TESLA_BOLTS; j++ ) {
			int best = -1;
			float bestDist = 99999.0f;

			visEnemiesSorted[j] = -1;
			for ( i = 0; i < numEnemies; i++ ) {
				if ( visEnemies[i] >= 0 && visDists[i] < bestDist ) {
					bestDist = visDists[i];
					visEnemiesSorted[j] = visEnemies[i];
					best = i;
				}
			}
			if ( best >= 0 ) {
				visEnemies[best] = -1;
				numSorted = j + 1;
			}
		}

		for ( i = 0; i < MAX_TESLA_BOLTS; i++ ) {
			if ( i < numSorted ) {
				cent->pe.teslaEnemy[i] = visEnemiesSorted[i];
			} else {
				if ( cent->pe.teslaEnemy[i] >= 0 ) {
					cent->pe.teslaEndPointTimes[i] = 0;
				}
				cent->pe.teslaEnemy[i] = -1;
			}
		}
		cent->pe.teslaDamageApplyTime = cg.time;
	}

	for ( i = 0; i < MAX_TESLA_BOLTS; i++ ) {
		qboolean validLocked = qfalse;

		if ( cent->pe.teslaEnemy[i] >= 0 && cent->pe.teslaEnemy[i] < MAX_GENTITIES ) {
			vec3_t targPos;
			if ( CG_TeslaTargetOrigin( &cg_entities[cent->pe.teslaEnemy[i]], entNum, targPos ) ) {
				VectorSet( testPos, 5.0f * crandom(), 5.0f * crandom(), 8.0f * crandom() );
				VectorAdd( targPos, testPos, cent->pe.teslaEndPoints[i] );
				cent->pe.teslaEndPointTimes[i] = cg.time;
				validLocked = qtrue;
			} else {
				cent->pe.teslaEnemy[i] = -1;
				cent->pe.teslaEndPointTimes[i] = 0;
			}
		}

		if ( !validLocked ) {
			VectorSubtract( cent->pe.teslaEndPoints[i], tagPos, vec );
			VectorNormalize( vec );

			if ( !cent->pe.teslaEndPointTimes[i] ||
				 cent->pe.teslaEndPointTimes[i] > cg.time ||
				 cent->pe.teslaEndPointTimes[i] < cg.time - 900 ||
				 Distance( tagPos, cent->pe.teslaEndPoints[i] ) > maxDist ||
				 DotProduct( viewDir, vec ) < 0.68f ) {
				float fovY = cg.refdef.fov_y > 10.0f ? cg.refdef.fov_y : 65.0f;
				float fovX = cg.refdef.fov_x > 10.0f ? cg.refdef.fov_x : 90.0f;

				for ( j = 0; j < 10; j++ ) {
					VectorSet( testPos, fovY * crandom() * 0.45f, fovX * crandom() * 0.45f, 0.0f );
					VectorAdd( viewAngles, testPos, testPos );
					AngleVectors( testPos, vec, NULL, NULL );
					VectorMA( tagPos, maxDist * 0.65f, vec, testPos );
					CG_Trace( &tr, tagPos, NULL, NULL, testPos, entNum, MASK_SHOT & ~CONTENTS_BODY );
					if ( tr.fraction < 1.0f && !( tr.surfaceFlags & ( SURF_NOIMPACT | SURF_SKY ) ) ) {
						qhandle_t hitShader = cgs.media.lightningHitWallShader ? cgs.media.lightningHitWallShader : cgs.media.energyMarkShader;
						cent->pe.teslaEndPointTimes[i] = cg.time - ( rand() % 450 );
						VectorCopy( tr.endpos, cent->pe.teslaEndPoints[i] );

						if ( hitShader && !cg_paused.integer ) {
							vec3_t glowOrg;
							VectorMA( tr.endpos, 1.5f, tr.plane.normal, glowOrg );
							CG_ParticleMisc( hitShader, glowOrg, 9, 220, 0.85f );
						}
						if ( cgs.media.burnMarkShader && !( rand() % 2 ) ) {
							CG_ImpactMark( cgs.media.burnMarkShader, tr.endpos, tr.plane.normal, random() * 360.0f,
								1.0f, 1.0f, 1.0f, 1.0f, qfalse, 3.5f, qfalse );
						}
						if ( !cg_paused.integer ) {
							vec3_t sparkVel;
							VectorScale( tr.plane.normal, 28.0f, sparkVel );
							CG_ParticleSparks( tr.endpos, sparkVel, 350, 6.0f, 6.0f, 45.0f );
						}
						break;
					}
					if ( pointTests++ > 20 ) {
						j = 10;
						break;
					}
				}
				if ( j == 10 ) {
					continue;
				}
			}
		}

		if ( Distance( tagPos, cent->pe.teslaEndPoints[i] ) <= maxDist ) {
			qhandle_t boltSh = cgs.media.lightningBoltShader ? cgs.media.lightningBoltShader : cgs.media.lightningShader;
			int numBolts = 1 + ( ( ( cg.time / 50 ) + i ) % 2 );
			float boltWidth = 18.0f + (float)( i % 3 ) * 5.0f + 5.0f * random();

			CG_DynamicLightningBolt( boltSh, tagPos, cent->pe.teslaEndPoints[i],
				numBolts, boltWidth, ( cent->pe.teslaEnemy[i] < 0 ) ? qtrue : qfalse, 1.0f, 0, i * i * 3 );

			if ( !cg_paused.integer && !( rand() % 7 ) ) {
				vec3_t sparkVel;
				VectorSet( sparkVel, crandom() * 18.0f, crandom() * 18.0f, 20.0f + random() * 20.0f );
				CG_ParticleSparks( cent->pe.teslaEndPoints[i], sparkVel, 280, 5.0f, 5.0f, 38.0f );
			}

			if ( cent->pe.lightningSoundTime < cg.time ) {
				sfxHandle_t zapSfx = cgs.media.teslaZapSounds[rand() % 5];
				if ( zapSfx ) {
					trap_S_StartSound( cent->pe.teslaEndPoints[i], ENTITYNUM_WORLD, CHAN_AUTO, zapSfx );
					trap_S_StartSound( NULL, entNum, CHAN_AUTO, zapSfx );
				}
				cent->pe.lightningSoundTime = cg.time + 180 + ( rand() % 160 );
			}
		}
	}

	if ( cgs.media.teslaLoopSound && ( cg.time % 3 ) ) {
		trap_S_AddLoopingSound( entNum, traceOrg, vec3_origin, cgs.media.teslaLoopSound );
	}

	// Flickering cyan-blue high-voltage coil & forward scene illumination
	trap_R_AddLightToScene( tagPos, 180 + ( rand() & 31 ), 0.25f, 0.65f, 1.0f );

	VectorMA( tagPos, 300.0f, viewDir, testPos );
	CG_Trace( &tr, tagPos, NULL, NULL, testPos, entNum, MASK_SOLID );
	if ( ( cg.time / 50 ) % 5 != 1 ) {
		trap_R_AddLightToScene( tr.endpos, 260.0f + 520.0f * tr.fraction, 0.2f, 0.6f, 1.0f );
	}

	if ( cg.snap && entNum == cg.snap->ps.clientNum ) {
		CG_StartShakeCamera( 0.035f, 180, traceOrg, 140.0f );
	}
}


/*
========================
CG_AddWeaponWithPowerups
========================
*/
static void CG_AddWeaponWithPowerups( refEntity_t *gun, int powerups ) {
	// add powerup effects
	if ( powerups & ( 1 << PW_INVIS ) ) {
		gun->customShader = cgs.media.invisShader;
		trap_R_AddRefEntityToScene( gun );
	} else {
		trap_R_AddRefEntityToScene( gun );

		if ( powerups & ( 1 << PW_BATTLESUIT ) ) {
			gun->customShader = cgs.media.battleWeaponShader;
			trap_R_AddRefEntityToScene( gun );
		}
		if ( powerups & ( 1 << PW_QUAD ) ) {
			gun->customShader = cgs.media.quadWeaponShader;
			trap_R_AddRefEntityToScene( gun );
		}
	}
}


/*
==============
CG_GetRtcwPartFrames

Compute per-part frame offset and visibility from RTCW weapon.cfg bitmasks
==============
*/
static qboolean CG_GetRtcwPartFrames( centity_t *cent, refEntity_t *part, const refEntity_t *parent, int partid, const weaponInfo_t *wi ) {
	int i;
	int frameoffset = 0;
	int animIndex;
	int animBits;
	const animation_t *anim;

	if ( !wi->hasWeapAnims || !cent->pe.weap.animation ) {
		return qtrue;
	}

	anim = cent->pe.weap.animation;
	animIndex = cent->pe.weap.animationNumber & ~ANIM_TOGGLEBIT;
	if ( animIndex < 0 || animIndex >= MAX_RTCW_WP_ANIMS ) {
		animIndex = RTCW_WEAP_IDLE1;
	}
	animBits = wi->weapAnimBits[animIndex];

	if ( partid == MAX_RTCW_WEAP_PARTS ) {
		if ( animBits & ( 1 << MAX_RTCW_WEAP_PARTS ) ) {
			part->backlerp = parent->backlerp;
			part->oldframe = parent->oldframe - anim->firstFrame;
			part->frame    = parent->frame - anim->firstFrame;
		}
		return qtrue;
	}

	// check hide bit in high byte
	if ( animBits & ( 1 << ( partid + 8 ) ) ) {
		return qfalse;
	}

	for ( i = 0; i < animIndex; i++ ) {
		if ( wi->weapAnimBits[i] & ( 1 << partid ) ) {
			frameoffset += wi->weapAnimations[i].numFrames;
		}
	}

	if ( animBits & ( 1 << partid ) ) {
		part->backlerp = parent->backlerp;
		part->oldframe = frameoffset + ( parent->oldframe - anim->firstFrame );
		part->frame    = frameoffset + ( parent->frame - anim->firstFrame );
	}

	return qtrue;
}

static void CG_SetRtcwWeapLerpFrameAnimation( weaponInfo_t *wi, lerpFrame_t *lf, int newAnimation ) {
	animation_t *anim;
	int animIndex = newAnimation & ~ANIM_TOGGLEBIT;

	lf->animationNumber = newAnimation;
	if ( animIndex < 0 || animIndex >= MAX_RTCW_WP_ANIMS ) {
		animIndex = RTCW_WEAP_IDLE1;
	}

	anim = &wi->weapAnimations[animIndex];
	lf->animation = anim;
	lf->animationTime = lf->frameTime + anim->initialLerp;
}

static void CG_ClearRtcwWeapLerpFrame( weaponInfo_t *wi, lerpFrame_t *lf, int animationNumber ) {
	lf->frameTime = lf->oldFrameTime = cg.time;
	CG_SetRtcwWeapLerpFrameAnimation( wi, lf, animationNumber );
	lf->oldFrame = lf->frame = lf->animation->firstFrame;
}

static void CG_RunRtcwWeapLerpFrame( weaponInfo_t *wi, lerpFrame_t *lf, int newAnimation ) {
	int f;
	animation_t *anim;

	if ( !wi->hasWeapAnims ) {
		lf->oldFrame = lf->frame = 0;
		lf->backlerp = 0.0f;
		return;
	}

	if ( !lf->animation ) {
		CG_ClearRtcwWeapLerpFrame( wi, lf, newAnimation );
	} else if ( newAnimation != lf->animationNumber ) {
		int animIdx = newAnimation & ~ANIM_TOGGLEBIT;
		if ( animIdx == RTCW_WEAP_RAISE || animIdx == RTCW_WEAP_ALTSWITCHFROM || animIdx == RTCW_WEAP_ALTSWITCHTO ) {
			CG_ClearRtcwWeapLerpFrame( wi, lf, newAnimation );
		} else {
			CG_SetRtcwWeapLerpFrameAnimation( wi, lf, newAnimation );
		}
	}

	if ( cg.time >= lf->frameTime ) {
		lf->oldFrame = lf->frame;
		lf->oldFrameTime = lf->frameTime;

		anim = lf->animation;
		if ( !anim || !anim->frameLerp || anim->numFrames <= 0 ) {
			return;
		}
		if ( cg.time < lf->animationTime ) {
			lf->frameTime = lf->animationTime;
		} else {
			lf->frameTime = lf->oldFrameTime + anim->frameLerp;
		}
		f = ( lf->frameTime - lf->animationTime ) / anim->frameLerp;
		if ( f >= anim->numFrames ) {
			f -= anim->numFrames;
			if ( anim->loopFrames ) {
				f %= anim->loopFrames;
				f += anim->numFrames - anim->loopFrames;
			} else {
				f = anim->numFrames - 1;
				lf->frameTime = cg.time;
			}
		}
		lf->frame = anim->firstFrame + f;
		if ( cg.time > lf->frameTime ) {
			lf->frameTime = cg.time;
		}
	}

	if ( lf->frameTime > cg.time + 200 ) {
		lf->frameTime = cg.time;
	}
	if ( lf->oldFrameTime > cg.time ) {
		lf->oldFrameTime = cg.time;
	}
	if ( lf->frameTime == lf->oldFrameTime ) {
		lf->backlerp = 0.0f;
	} else {
		lf->backlerp = 1.0f - (float)( cg.time - lf->oldFrameTime ) / ( lf->frameTime - lf->oldFrameTime );
	}
}


/*
=============
CG_AddPlayerWeapon

Used for both the view weapon (ps is valid) and the world modelother character models (ps is NULL)
The main player will have this called for BOTH cases, so effects like light and
sound should only be done on the world model case.
=============
*/
void CG_AddPlayerWeapon( refEntity_t *parent, playerState_t *ps, centity_t *cent, int team ) {
	refEntity_t	gun;
	refEntity_t	barrel;
	refEntity_t	flash;
	vec3_t		angles;
	weapon_t	weaponNum;
	weaponInfo_t	*weapon;
	centity_t	*nonPredictedCent;
	orientation_t	lerped;

	weaponNum = cent->currentState.weapon;

	CG_RegisterWeapon( weaponNum );
	weapon = &cg_weapons[weaponNum];

	if ( ps && weapon->isRtcwViewWeapon ) {
		int p;
		refEntity_t brassTag;
		qboolean akimboSeq;

		// Hide 3D first-person viewmodel while looking through an optical rifle scope
		if ( weaponNum == WP_SNIPERRIFLE || weaponNum == WP_SNOOPERSCOPE || weaponNum == WP_FG42SCOPE ) {
			return;
		}

		memset( &gun, 0, sizeof( gun ) );
		VectorCopy( parent->lightingOrigin, gun.lightingOrigin );
		gun.shadowPlane = parent->shadowPlane;
		gun.renderfx = parent->renderfx;
		gun.shaderRGBA[0] = 255;
		gun.shaderRGBA[1] = 255;
		gun.shaderRGBA[2] = 255;
		gun.shaderRGBA[3] = 255;
		gun.hModel = weapon->viewWeaponModel ? weapon->viewWeaponModel : weapon->weaponModel;
		if ( !gun.hModel ) {
			return;
		}

		if ( parent->hModel ) {
			CG_PositionEntityOnTag( &gun, parent, parent->hModel, "tag_weapon" );
		} else {
			VectorCopy( parent->origin, gun.origin );
			AxisCopy( parent->axis, gun.axis );
		}

		if ( CG_GetRtcwPartFrames( cent, &gun, parent, MAX_RTCW_WEAP_PARTS, weapon ) ) {
			CG_AddWeaponWithPowerups( &gun, cent->currentState.powerups );
		}

		akimboSeq = BG_AkimboFireSequence( weaponNum, ps->ammoclip[WP_AKIMBO], ps->ammoclip[WP_COLT] );
		memset( &brassTag, 0, sizeof( brassTag ) );
		if ( weaponNum == WP_AKIMBO && akimboSeq ) {
			CG_PositionEntityOnTag( &brassTag, &gun, gun.hModel, "tag_brass2" );
			cent->pe.ejectBrassLeft = qtrue;
		} else {
			orientation_t checkBrass;
			if ( trap_R_LerpTag( &checkBrass, gun.hModel, gun.oldframe, gun.frame, 1.0f - gun.backlerp, "tag_brass" ) ) {
				CG_PositionEntityOnTag( &brassTag, &gun, gun.hModel, "tag_brass" );
			} else {
				VectorCopy( gun.origin, brassTag.origin );
				VectorMA( brassTag.origin, 10.0f, gun.axis[0], brassTag.origin );
				VectorMA( brassTag.origin, -5.0f, gun.axis[1], brassTag.origin );
				VectorMA( brassTag.origin, -3.0f, gun.axis[2], brassTag.origin );
			}
			cent->pe.ejectBrassLeft = qfalse;
		}
		VectorCopy( brassTag.origin, cent->pe.ejectBrassOrigin );
		cent->pe.hasEjectBrassOrigin = qtrue;

		{
			float venomSpin = ( weaponNum == WP_VENOM ) ? CG_VenomSpinAngle( cent ) : 0.0f;
			float teslaSpin = ( weaponNum == WP_TESLA ) ? CG_TeslaSpinAngle( cent ) : 0.0f;

			for ( p = 0; p < MAX_RTCW_WEAP_PARTS; p++ ) {
				char *partTagName;
				qboolean spunPart = qfalse;
				vec3_t partAngles;

				if ( !weapon->viewPartModels[p] ) {
					continue;
				}
				partTagName = ( p == 0 ) ? "tag_barrel" : va( "tag_barrel%d", p + 1 );
				if ( parent->hModel ) {
					orientation_t checkTag;
					if ( !trap_R_LerpTag( &checkTag, parent->hModel, parent->oldframe, parent->frame, 1.0f - parent->backlerp, partTagName ) ) {
						continue;
					}
				}

				memset( &barrel, 0, sizeof( barrel ) );
				VectorCopy( parent->lightingOrigin, barrel.lightingOrigin );
				barrel.shadowPlane = parent->shadowPlane;
				barrel.renderfx = parent->renderfx;
				barrel.hModel = weapon->viewPartModels[p];

				if ( weaponNum == WP_VENOM ) {
					VectorClear( partAngles );
					if ( p == 0 ) {
						partAngles[ROLL] = venomSpin;
						spunPart = qtrue;
					} else if ( p == 1 ) {
						partAngles[ROLL] = -venomSpin;
						spunPart = qtrue;
					} else if ( p == 2 ) {
						int curAnim = cent->pe.weap.animationNumber & ~ANIM_TOGGLEBIT;
						if ( curAnim == RTCW_WEAP_ATTACK1 || curAnim == RTCW_WEAP_ATTACK3 ) {
							partAngles[ROLL] = venomSpin / 8.0f;
						} else {
							partAngles[ROLL] = 0.0f;
						}
						spunPart = qtrue;
					}
					if ( spunPart ) {
						AnglesToAxis( partAngles, barrel.axis );
					}
				} else if ( weaponNum == WP_TESLA && ( p == 0 || p == 1 ) ) {
					VectorClear( partAngles );
					partAngles[ROLL] = teslaSpin;
					AnglesToAxis( partAngles, barrel.axis );
					spunPart = qtrue;
				}

				if ( parent->hModel ) {
					if ( spunPart ) {
						CG_PositionRotatedEntityOnTag( &barrel, parent, parent->hModel, partTagName );
					} else {
						CG_PositionEntityOnTag( &barrel, parent, parent->hModel, partTagName );
					}
				} else {
					VectorCopy( gun.origin, barrel.origin );
					if ( !spunPart ) {
						AxisCopy( gun.axis, barrel.axis );
					}
				}

				if ( CG_GetRtcwPartFrames( cent, &barrel, parent, p, weapon ) ) {
					CG_AddWeaponWithPowerups( &barrel, cent->currentState.powerups );
				}
			}
		}

		// Attach ZF-41 optical scope onto unscoped Mauser receiver when Sniper Scope is owned
		if ( weaponNum == WP_MAUSER && BG_PlayerHasWeapon( ps, WP_SNIPERRIFLE ) && weapon->modModel ) {
			memset( &barrel, 0, sizeof( barrel ) );
			VectorCopy( parent->lightingOrigin, barrel.lightingOrigin );
			barrel.shadowPlane = parent->shadowPlane;
			barrel.renderfx = parent->renderfx;
			barrel.hModel = weapon->modModel;
			CG_PositionEntityOnTag( &barrel, &gun, gun.hModel, "tag_scope" );
			CG_AddWeaponWithPowerups( &barrel, cent->currentState.powerups );
		}

		if ( weaponNum == WP_RTCW_KNIFE || weaponNum == WP_RTCW_GRENADE ||
			 weaponNum == WP_RTCW_PINEAPPLE || weaponNum == WP_RTCW_DYNAMITE ) {
			return;
		}

		memset( &flash, 0, sizeof( flash ) );
		VectorCopy( parent->lightingOrigin, flash.lightingOrigin );
		flash.shadowPlane = parent->shadowPlane;
		flash.renderfx = parent->renderfx;
		flash.hModel = weapon->viewFlashModel;
		angles[YAW] = 0;
		angles[PITCH] = 0;
		angles[ROLL] = crandom() * 10;
		AnglesToAxis( angles, flash.axis );
		if ( weaponNum == WP_AKIMBO && !cent->akimboFire ) {
			CG_PositionRotatedEntityOnTag( &flash, &gun, gun.hModel, "tag_flash2" );
		} else {
			CG_PositionRotatedEntityOnTag( &flash, &gun, gun.hModel, "tag_flash" );
		}

		if ( !cg_paused.integer && ( weaponNum == WP_STEN || weaponNum == WP_VENOM ) ) {
			qhandle_t smokeSh = cgs.media.smokeParticleShader ? cgs.media.smokeParticleShader : cgs.media.smokePuffShader;
			if ( cent->overheatTime > 0 && cg.time - cent->overheatTime < 3000 ) {
				if ( !( rand() % ( weaponNum == WP_VENOM ? 2 : 3 ) ) ) {
					vec3_t smokeVel;
					float alpha = ( weaponNum == WP_VENOM ? 0.34f : 0.28f ) * ( 1.0f - (float)( cg.time - cent->overheatTime ) / 3000.0f );
					if ( weaponNum == WP_VENOM ) {
						VectorSet( smokeVel, crandom() * 18.0f, crandom() * 18.0f, 32.0f + random() * 28.0f );
						CG_SmokePuff( flash.origin, smokeVel, 16.0f, 0.85f, 0.85f, 0.85f, alpha, 1000, cg.time, 0, 0, smokeSh );
					} else {
						VectorSet( smokeVel, crandom() * 6.0f, crandom() * 6.0f, 18.0f + random() * 12.0f );
						CG_SmokePuff( flash.origin, smokeVel, 12.0f, 0.85f, 0.85f, 0.85f, alpha, 900, cg.time, 0, 0, smokeSh );
					}
				}
			} else if ( weaponNum == WP_VENOM && ps->curWeapHeat > 160 && !( rand() % 5 ) ) {
				vec3_t smokeVel;
				float heatFrac = (float)( ps->curWeapHeat - 160 ) / 95.0f;
				VectorSet( smokeVel, crandom() * 10.0f, crandom() * 10.0f, 20.0f + random() * 14.0f );
				CG_SmokePuff( flash.origin, smokeVel, 11.0f, 0.85f, 0.85f, 0.85f, 0.18f * heatFrac, 650, cg.time, 0, 0, smokeSh );
			}
			if ( cent->muzzleFlashTime > 0 && cg.time - cent->muzzleFlashTime < 100 ) {
				vec3_t smokeVel;
				VectorSet( smokeVel, crandom() * 6.0f, crandom() * 6.0f, 16.0f + random() * 10.0f );
				CG_SmokePuff( flash.origin, smokeVel, 11.0f, 0.85f, 0.85f, 0.85f, 0.22f, 500, cg.time, 0, 0, smokeSh );
			}
		}

		if ( !cg_paused.integer && weaponNum == WP_PANZERFAUST &&
			 cent->muzzleFlashTime > 0 && cg.time - cent->muzzleFlashTime < 1000 && !( rand() % 3 ) ) {
			vec3_t smokeVel;
			float fade = 1.0f - (float)( cg.time - cent->muzzleFlashTime ) / 1000.0f;
			qhandle_t smokeSh = cgs.media.smokeParticleShader ? cgs.media.smokeParticleShader : cgs.media.smokePuffShader;
			VectorSet( smokeVel, crandom() * 10.0f, crandom() * 10.0f, 20.0f + random() * 16.0f );
			CG_SmokePuff( flash.origin, smokeVel, 12.0f, 0.85f, 0.85f, 0.85f, 0.28f * fade, 750, cg.time, 0, 0, smokeSh );
		}

		if ( weaponNum == WP_FLAMETHROWER ) {
			qboolean flameFiring = ( ( ps->eFlags & EF_FIRING ) && ps->weaponstate == WEAPON_FIRING && ps->pm_type != PM_NOCLIP ) ? qtrue : qfalse;
			if ( flameFiring && ( trap_CM_PointContents( cg.refdef.vieworg, 0 ) & MASK_WATER ) ) {
				flameFiring = qfalse;
			}
			cg_entities[ps->clientNum].pe.lightningFiring = flameFiring;
			if ( flameFiring ) {
				CG_FlamethrowerFlame( cent, flash.origin, cg.refdefViewAngles );
			} else if ( ps->weaponstate == WEAPON_READY ) {
				vec3_t nozzleAngles;
				vectoangles( flash.axis[0], nozzleAngles );
				CG_FireFlameChunks( cent, flash.origin, nozzleAngles, 1.0f, qfalse, 0 );
			}
			return;
		}

		if ( weaponNum == WP_TESLA ) {
			qboolean teslaFiring = ( ( ps->eFlags & EF_FIRING ) && ps->weaponstate == WEAPON_FIRING && ps->pm_type != PM_NOCLIP ) ? qtrue : qfalse;
			if ( teslaFiring && ( trap_CM_PointContents( cg.refdef.vieworg, 0 ) & MASK_WATER ) ) {
				teslaFiring = qfalse;
			}
			cg_entities[ps->clientNum].pe.lightningFiring = teslaFiring;
			if ( teslaFiring ) {
				CG_PlayerTeslaCoilFire( cent, flash.origin, cg.refdefViewAngles );
			}
			return;
		}

		if ( cg.time - cent->muzzleFlashTime > MUZZLE_FLASH_TIME ) {
			return;
		}

		if ( flash.hModel ) {
			trap_R_AddRefEntityToScene( &flash );

			if ( weapon->flashDlightColor[0] || weapon->flashDlightColor[1] || weapon->flashDlightColor[2] ) {
				trap_R_AddLightToScene( flash.origin, 200 + ( rand() & 31 ),
					weapon->flashDlightColor[0], weapon->flashDlightColor[1], weapon->flashDlightColor[2] );
			}
		}
		return;
	}

	// add the weapon
	memset( &gun, 0, sizeof( gun ) );
	VectorCopy( parent->lightingOrigin, gun.lightingOrigin );
	gun.shadowPlane = parent->shadowPlane;
	gun.renderfx = parent->renderfx;

	// set custom shading for railgun refire rate
	if( weaponNum == WP_RAILGUN ) {
		int railClient = ( cent->currentState.clientNum >= 0 && cent->currentState.clientNum < MAX_CLIENTS )
			? cent->currentState.clientNum : 0;
		clientInfo_t *ci = &cgs.clientinfo[railClient];
		if( cent->pe.railFireTime + 1500 > cg.time ) {
			int scale = 255 * ( cg.time - cent->pe.railFireTime ) / 1500;
			gun.shaderRGBA[0] = ( ci->c1RGBA[0] * scale ) >> 8;
			gun.shaderRGBA[1] = ( ci->c1RGBA[1] * scale ) >> 8;
			gun.shaderRGBA[2] = ( ci->c1RGBA[2] * scale ) >> 8;
			gun.shaderRGBA[3] = 255;
		}
		else {
			Byte4Copy( ci->c1RGBA, gun.shaderRGBA );
		}
	}

	gun.hModel = weapon->weaponModel;
	if (!gun.hModel) {
		return;
	}

	if ( !ps ) {
		// add weapon ready sound
		cent->pe.lightningFiring = qfalse;
		if ( ( cent->currentState.eFlags & EF_FIRING ) && weapon->firingSound ) {
			// lightning gun and guantlet make a different sound when fire is held down
			trap_S_AddLoopingSound( cent->currentState.number, cent->lerpOrigin, vec3_origin, weapon->firingSound );
			cent->pe.lightningFiring = qtrue;
		} else if ( weapon->readySound ) {
			trap_S_AddLoopingSound( cent->currentState.number, cent->lerpOrigin, vec3_origin, weapon->readySound );
		}
	}

	trap_R_LerpTagEntity( &lerped, parent, "tag_weapon", 0 );
	VectorCopy(parent->origin, gun.origin);

	VectorMA(gun.origin, lerped.origin[0], parent->axis[0], gun.origin);

	// Make weapon appear left-handed for 2 and centered for 3
	if(ps && cg_drawGun.integer == 2)
		VectorMA(gun.origin, -lerped.origin[1], parent->axis[1], gun.origin);
	else if(!ps || cg_drawGun.integer != 3)
	       	VectorMA(gun.origin, lerped.origin[1], parent->axis[1], gun.origin);

	VectorMA(gun.origin, lerped.origin[2], parent->axis[2], gun.origin);

	MatrixMultiply(lerped.axis, ((refEntity_t *)parent)->axis, gun.axis);
	gun.backlerp = parent->backlerp;

	if ( !ps ) {
		orientation_t checkBrass;
		refEntity_t brassTag;

		memset( &brassTag, 0, sizeof( brassTag ) );
		if ( trap_R_LerpTag( &checkBrass, gun.hModel, gun.oldframe, gun.frame, 1.0f - gun.backlerp, "tag_brass" ) ) {
			CG_PositionEntityOnTag( &brassTag, &gun, gun.hModel, "tag_brass" );
		} else {
			VectorCopy( gun.origin, brassTag.origin );
			VectorMA( brassTag.origin, 6.0f, gun.axis[0], brassTag.origin );
			VectorMA( brassTag.origin, -4.0f, gun.axis[1], brassTag.origin );
			VectorMA( brassTag.origin, 2.0f, gun.axis[2], brassTag.origin );
		}
		VectorCopy( brassTag.origin, cent->pe.ejectBrassOrigin );
		cent->pe.ejectBrassLeft = qfalse;
		cent->pe.hasEjectBrassOrigin = qtrue;
	}

	CG_AddWeaponWithPowerups( &gun, cent->currentState.powerups );

	// add the spinning barrel
	if ( weapon->barrelModel ) {
		memset( &barrel, 0, sizeof( barrel ) );
		VectorCopy( parent->lightingOrigin, barrel.lightingOrigin );
		barrel.shadowPlane = parent->shadowPlane;
		barrel.renderfx = parent->renderfx;

		barrel.hModel = weapon->barrelModel;
		angles[YAW] = 0;
		angles[PITCH] = 0;
		if ( weaponNum == WP_VENOM ) {
			angles[ROLL] = CG_VenomSpinAngle( cent );
		} else if ( weaponNum == WP_TESLA ) {
			angles[ROLL] = CG_TeslaSpinAngle( cent );
		} else {
			angles[ROLL] = CG_MachinegunSpinAngle( cent );
		}
		AnglesToAxis( angles, barrel.axis );

		CG_PositionRotatedEntityOnTag( &barrel, &gun, weapon->weaponModel, "tag_barrel" );

		CG_AddWeaponWithPowerups( &barrel, cent->currentState.powerups );
	}

	// make sure we aren't looking at cg.predictedPlayerEntity for LG
	nonPredictedCent = &cg_entities[cent->currentState.number];

	// if the index of the nonPredictedCent is not the same as the clientNum
	// then this is a fake player (like on the single player podiums), so
	// go ahead and use the cent
	if( ( nonPredictedCent - cg_entities ) != cent->currentState.clientNum ) {
		nonPredictedCent = cent;
	}

	// add the flash
	if ( ( weaponNum == WP_LIGHTNING || weaponNum == WP_GAUNTLET || weaponNum == WP_GRAPPLING_HOOK || weaponNum == WP_FLAMETHROWER || weaponNum == WP_TESLA )
		&& ( nonPredictedCent->currentState.eFlags & EF_FIRING ) ) 
	{
		// continuous flash
	} else {
		// impulse flash
		if ( cg.time - cent->muzzleFlashTime > MUZZLE_FLASH_TIME && weaponNum != WP_FLAMETHROWER ) {
			return;
		}
	}

	memset( &flash, 0, sizeof( flash ) );
	VectorCopy( parent->lightingOrigin, flash.lightingOrigin );
	flash.shadowPlane = parent->shadowPlane;
	flash.renderfx = parent->renderfx;

	flash.hModel = weapon->flashModel;
	angles[YAW] = 0;
	angles[PITCH] = 0;
	angles[ROLL] = crandom() * 10;
	AnglesToAxis( angles, flash.axis );

	if ( weaponNum == WP_FLAMETHROWER ) {
		CG_PositionRotatedEntityOnTag( &flash, &gun, weapon->weaponModel, "tag_flash" );
		if ( cg.renderingThirdPerson || cent->currentState.number != cg.predictedPlayerState.clientNum ) {
			vec3_t nozzleAngles;
			vectoangles( flash.axis[0], nozzleAngles );
			if ( nonPredictedCent->currentState.eFlags & EF_FIRING ) {
				CG_FlamethrowerFlame( nonPredictedCent, flash.origin, nozzleAngles );
			} else {
				CG_FireFlameChunks( nonPredictedCent, flash.origin, nozzleAngles, 1.0f, qfalse, 0 );
			}
		}
		return;
	}

	if ( weaponNum == WP_TESLA ) {
		CG_PositionRotatedEntityOnTag( &flash, &gun, weapon->weaponModel, "tag_flash" );
		if ( ( cg.renderingThirdPerson || cent->currentState.number != cg.predictedPlayerState.clientNum ) &&
			 ( nonPredictedCent->currentState.eFlags & EF_FIRING ) ) {
			CG_PlayerTeslaCoilFire( nonPredictedCent, flash.origin, nonPredictedCent->lerpAngles );
		}
		return;
	}

	if (!flash.hModel) {
		return;
	}

	// colorize the railgun blast
	if ( weaponNum == WP_RAILGUN ) {
		int railClient = ( cent->currentState.clientNum >= 0 && cent->currentState.clientNum < MAX_CLIENTS )
			? cent->currentState.clientNum : 0;
		clientInfo_t	*ci;

		ci = &cgs.clientinfo[ railClient ];
		flash.shaderRGBA[0] = 255 * ci->color1[0];
		flash.shaderRGBA[1] = 255 * ci->color1[1];
		flash.shaderRGBA[2] = 255 * ci->color1[2];
	}

	CG_PositionRotatedEntityOnTag( &flash, &gun, weapon->weaponModel, "tag_flash");
	trap_R_AddRefEntityToScene( &flash );

	if ( ps || cg.renderingThirdPerson ||
		cent->currentState.number != cg.predictedPlayerState.clientNum ) {
		// add lightning bolt
		CG_LightningBolt( nonPredictedCent, flash.origin );

		if ( weapon->flashDlightColor[0] || weapon->flashDlightColor[1] || weapon->flashDlightColor[2] ) {
			trap_R_AddLightToScene( flash.origin, 300 + (rand()&31), weapon->flashDlightColor[0],
				weapon->flashDlightColor[1], weapon->flashDlightColor[2] );
		}
	}
}

/*
==============
CG_AddViewWeapon

Add the weapon, and flash for the player's view
==============
*/
void CG_AddViewWeapon( playerState_t *ps ) {
	refEntity_t	hand;
	centity_t	*cent;
	clientInfo_t	*ci;
	float		fovOffset;
	vec3_t		angles;
	weaponInfo_t	*weapon;

	if ( ps->persistant[PERS_TEAM] == TEAM_SPECTATOR ) {
		return;
	}

	if ( ps->pm_type == PM_INTERMISSION ) {
		return;
	}

	// no gun if in third person view or a camera is active
	//if ( cg.renderingThirdPerson || cg.cameraMode) {
	if ( cg.renderingThirdPerson ) {
		return;
	}

	if ( ps->eFlags & ( EF_MELEE_ACTIVE | EF_MG42_ACTIVE ) ) {
		return;
	}


	if ( ps->stats[STAT_BINOCULARS] & BINOCULARS_ACTIVE ) {
		return;
	}

	// allow the gun to be completely removed
	if ( !cg_drawGun.integer ) {
		vec3_t		origin;

		if ( cg.predictedPlayerState.eFlags & EF_FIRING ) {
			// special hack for lightning gun...
			VectorCopy( cg.refdef.vieworg, origin );
			VectorMA( origin, -8, cg.refdef.viewaxis[2], origin );
			CG_LightningBolt( &cg_entities[ps->clientNum], origin );
		}
		return;
	}

	// don't draw if testing a gun model
	if ( cg.testGun ) {
		return;
	}

	// drop gun lower at higher fov
	if ( cg_fov.integer > 90 ) {
		fovOffset = -0.2 * ( cg_fov.integer - 90 );
	} else {
		fovOffset = 0;
	}
	if ( ps->weapon == WP_RTCW_PINEAPPLE && cgs.glconfig.vidWidth * 3 > cgs.glconfig.vidHeight * 4 ) {
		fovOffset += 4.2f;
	}

	cent = &cg.predictedPlayerEntity;	// &cg_entities[cg.snap->ps.clientNum];
	CG_RegisterWeapon( ps->weapon );
	weapon = &cg_weapons[ ps->weapon ];

	memset (&hand, 0, sizeof(hand));

	// set up gun position
	CG_CalculateWeaponPosition( hand.origin, angles );

	VectorMA( hand.origin, cg_gun_x.value, cg.refdef.viewaxis[0], hand.origin );
	VectorMA( hand.origin, cg_gun_y.value, cg.refdef.viewaxis[1], hand.origin );
	VectorMA( hand.origin, (cg_gun_z.value+fovOffset), cg.refdef.viewaxis[2], hand.origin );

	AnglesToAxis( angles, hand.axis );

	// map torso animations to weapon animations
	if ( cg_gun_frame.integer ) {
		// development tool
		hand.frame = hand.oldframe = cg_gun_frame.integer;
		hand.backlerp = 0;
	} else if ( weapon->isRtcwViewWeapon ) {
		if ( cent->pe.weapAnimWeapon != ps->weapon ) {
			int b;
			cent->pe.weap.animation = NULL;
			cent->pe.weapAnimWeapon = ps->weapon;
			cent->pe.lastWeapFlashTime = 0;
			cent->pe.barrelSpinning = qfalse;
			cent->pe.barrelTime = cg.time - VENOM_COAST_TIME;
			cent->pe.teslaDamageApplyTime = 0;
			for ( b = 0; b < MAX_TESLA_BOLTS; b++ ) {
				cent->pe.teslaEnemy[b] = -1;
				cent->pe.teslaEndPointTimes[b] = 0;
			}
		}

		CG_RunRtcwWeapLerpFrame( weapon, &cent->pe.weap, ps->weapAnim );
		hand.oldframe = cent->pe.weap.oldFrame;
		hand.frame = cent->pe.weap.frame;
		hand.backlerp = cent->pe.weap.backlerp;
		VectorCopy( hand.origin, hand.lightingOrigin );
	} else {
		// get clientinfo for animation map
		ci = &cgs.clientinfo[ cent->currentState.clientNum ];
		hand.frame = CG_MapTorsoToWeaponFrame( ci, cent->pe.torso.frame );
		hand.oldframe = CG_MapTorsoToWeaponFrame( ci, cent->pe.torso.oldFrame );
		hand.backlerp = cent->pe.torso.backlerp;
	}

	hand.hModel = weapon->handsModel;
	hand.renderfx = RF_DEPTHHACK | RF_FIRST_PERSON | RF_MINLIGHT;

	// add everything onto the hand
	CG_AddPlayerWeapon( &hand, ps, &cg.predictedPlayerEntity, ps->persistant[PERS_TEAM] );

	// RTCW first-person combat boot kick overlay (v_wolfoot_10f.mdc)
	if ( cg.snap && cg.snap->ps.persistant[PERS_WOLFKICK] > 0 ) {
		if ( !cgs.media.wolfkickModel ) {
			cgs.media.wolfkickModel = trap_R_RegisterModel( "models/weapons2/foot/v_wolfoot_10f.mdc" );
		}
		if ( cgs.media.wolfkickModel ) {
			refEntity_t wolfkick;
			vec3_t kickangle;
			float exactFrame;
			int frame;

			if ( !cg.wolfKickActive ) {
				cg.wolfKickActive = qtrue;
				cg.wolfKickStartTime = cg.time;
			}

			exactFrame = ( (float)( cg.time - cg.wolfKickStartTime ) / 420.0f ) * 9.0f;
			if ( exactFrame < 0.0f ) {
				exactFrame = 0.0f;
			} else if ( exactFrame > 8.99f ) {
				exactFrame = 8.99f;
			}
			frame = (int)exactFrame + 1;

			memset( &wolfkick, 0, sizeof( wolfkick ) );
			VectorCopy( hand.lightingOrigin, wolfkick.lightingOrigin );
			wolfkick.shadowPlane = hand.shadowPlane;
			wolfkick.renderfx = RF_DEPTHHACK | RF_FIRST_PERSON | RF_MINLIGHT;
			wolfkick.hModel = cgs.media.wolfkickModel;

			VectorCopy( cg.refdef.vieworg, wolfkick.origin );
			if ( cg_gun_x.value ) {
				VectorMA( wolfkick.origin, cg_gun_x.value, cg.refdef.viewaxis[0], wolfkick.origin );
			}
			if ( cg_gun_y.value ) {
				VectorMA( wolfkick.origin, cg_gun_y.value, cg.refdef.viewaxis[1], wolfkick.origin );
			}
			{
				float kickZ = cg_gun_z.value;
				if ( cgs.glconfig.vidWidth * 3 > cgs.glconfig.vidHeight * 4 ) {
					kickZ += 5.0f;
				}
				if ( kickZ != 0.0f ) {
					VectorMA( wolfkick.origin, kickZ, cg.refdef.viewaxis[2], wolfkick.origin );
				}
			}

			VectorCopy( cg.refdefViewAngles, kickangle );
			if ( kickangle[0] < 0.0f ) {
				kickangle[0] = 0.0f; // prevent upward "Rockette" high-kick when looking at ceiling
			}
			AnglesToAxis( kickangle, wolfkick.axis );

			wolfkick.frame = frame;
			wolfkick.oldframe = frame - 1;
			wolfkick.backlerp = 1.0f - ( exactFrame - (float)( frame - 1 ) );
			trap_R_AddRefEntityToScene( &wolfkick );
		}
	} else {
		cg.wolfKickActive = qfalse;
	}
}

/*
==============================================================================

WEAPON SELECTION

==============================================================================
*/

static qboolean CG_WeaponHasAnyAmmo( const playerState_t *ps, int weapon ) {
	if ( weapon == WP_GAUNTLET || weapon == WP_RTCW_KNIFE ) {
		return qtrue;
	}
	if ( BG_IsRtcwWeapon( weapon ) ) {
		int ammoIdx = BG_FindAmmoForWeapon( weapon );
		int clipIdx = BG_FindClipForWeapon( weapon );
		if ( weapon == WP_AKIMBO ) {
			return ( ps->ammoclip[WP_AKIMBO] > 0 || ps->ammoclip[WP_COLT] > 0 || ps->ammo[ammoIdx] > 0 ) ? qtrue : qfalse;
		}
		return ( ps->ammoclip[clipIdx] > 0 || ps->ammo[ammoIdx] > 0 ) ? qtrue : qfalse;
	}
	return ps->ammo[weapon] ? qtrue : qfalse;
}

/*
==============================================================================

RTCW ALTERNATE WEAPON MODES

In RTCW the optical scopes (Sniper Scope, Snooper Scope, FG42 Scope), the
Silencer and the Akimbo Colts are not standalone weapons: they are alternate
modes of a base weapon (Mauser, Garand, FG42, Luger, Colt) toggled with
weapalt. They share the base weapon's ammo and slot, so weapnext/weapprev,
weaponbank, the selection bar and out-of-ammo switching only ever see one
entry per base weapon. Attachments (Silencer / second Colt) stay mounted
when cycling away and back, like RTCW's weapBanks[2] slot memory.

==============================================================================
*/

static int s_slotModeLuger = WP_LUGER;	// WP_LUGER or WP_SILENCER, last used pistol mode
static int s_slotModeColt = WP_COLT;	// WP_COLT or WP_AKIMBO, last used pistol mode

static qboolean CG_IsScopeWeapon( int weapon ) {
	return ( weapon == WP_SNIPERRIFLE || weapon == WP_SNOOPERSCOPE || weapon == WP_FG42SCOPE ) ? qtrue : qfalse;
}

static void CG_RememberAttachmentModes( void ) {
	if ( cg.weaponSelect == WP_LUGER || cg.weaponSelect == WP_SILENCER ) {
		s_slotModeLuger = cg.weaponSelect;
	} else if ( cg.weaponSelect == WP_COLT || cg.weaponSelect == WP_AKIMBO ) {
		s_slotModeColt = cg.weaponSelect;
	}
}

/*
===============
CG_SlotWeapon

Resolves any weapon to the single mode that represents its slot right now:
scopes collapse onto their base rifle, the Luger/Colt slots resolve to the
remembered attachment mode. A scope owned without its base rifle stands alone.
===============
*/
static int CG_SlotWeapon( int weapon ) {
	const playerState_t *ps = &cg.predictedPlayerState;

	if ( weapon <= WP_NONE || weapon >= WP_NUM_WEAPONS ) {
		return weapon;
	}
	CG_RememberAttachmentModes();

	if ( weapon == WP_LUGER || weapon == WP_SILENCER ) {
		if ( s_slotModeLuger == WP_SILENCER && BG_PlayerHasWeapon( ps, WP_SILENCER ) ) {
			return WP_SILENCER;
		}
		return BG_PlayerHasWeapon( ps, WP_LUGER ) ? WP_LUGER : WP_SILENCER;
	}
	if ( weapon == WP_COLT || weapon == WP_AKIMBO ) {
		if ( s_slotModeColt == WP_AKIMBO && BG_PlayerHasWeapon( ps, WP_AKIMBO ) ) {
			return WP_AKIMBO;
		}
		return BG_PlayerHasWeapon( ps, WP_COLT ) ? WP_COLT : WP_AKIMBO;
	}
	if ( CG_IsScopeWeapon( weapon ) ) {
		return BG_PlayerHasWeapon( ps, weapAlts[weapon] ) ? weapAlts[weapon] : weapon;
	}
	if ( CG_IsScopeWeapon( weapAlts[weapon] ) && !BG_PlayerHasWeapon( ps, weapon )
		&& BG_PlayerHasWeapon( ps, weapAlts[weapon] ) ) {
		return weapAlts[weapon];
	}
	return weapon;
}

/*
===============
CG_WeaponIsCycleSlot

qtrue when the weapon is listed on its own in cycling, banks and the selection bar
===============
*/
static qboolean CG_WeaponIsCycleSlot( int weapon ) {
	return ( CG_SlotWeapon( weapon ) == weapon ) ? qtrue : qfalse;
}

/*
===================
CG_DrawWeaponSelect
===================
*/
void CG_DrawWeaponSelect( void ) {
	int		i;
	int		count;
	int		x, y, w;
	int		iconW, iconH, stepX;
	int		selSlot;
	char	*name;
	float	*color;
	const playerState_t *ps;

	// don't display if dead
	if ( cg.predictedPlayerState.stats[STAT_HEALTH] <= 0 ) {
		return;
	}

	color = CG_FadeColor( cg.weaponSelectTime, WEAPON_SELECT_TIME );
	if ( !color ) {
		return;
	}
	trap_R_SetColor( color );

	// showing weapon select clears pickup item display, but not the blend blob
	cg.itemPickupTime = 0;

	ps = &cg.predictedPlayerState;
	selSlot = CG_SlotWeapon( cg.weaponSelect );	// a scoped rifle highlights its base rifle

	// count the number of weapon slots owned
	count = 0;
	for ( i = 1 ; i < WP_NUM_WEAPONS ; i++ ) {
		if ( BG_PlayerHasWeapon( ps, i ) && CG_WeaponIsCycleSlot( i ) ) {
			count++;
		}
	}

	if ( count > 14 ) {
		int topCount = ( count + 1 ) / 2;
		int botCount = count - topCount;
		int idx = 0;

		stepX = 38;
		y = 350;

		for ( i = 1 ; i < WP_NUM_WEAPONS ; i++ ) {
			int row = ( idx < topCount ) ? 0 : 1;
			int col = ( row == 0 ) ? idx : ( idx - topCount );
			int rowCount = ( row == 0 ) ? topCount : botCount;
			int drawX, drawY, wIcon, hIcon;
			qhandle_t icon;

			if ( !BG_PlayerHasWeapon( ps, i ) || !CG_WeaponIsCycleSlot( i ) ) {
				continue;
			}

			CG_RegisterWeapon( i );
			icon = ( i == selSlot && cg_weapons[i].weaponIconSelect )
				? cg_weapons[i].weaponIconSelect
				: cg_weapons[i].weaponIcon;

			wIcon = BG_IsRtcwWeapon( i ) ? 32 : 24;
			hIcon = BG_IsRtcwWeapon( i ) ? 16 : 24;
			drawX = 320 - ( rowCount * stepX ) / 2 + col * stepX;
			drawY = y + row * 32;

			CG_DrawPic( drawX + ( 34 - wIcon ) / 2, drawY + ( 26 - hIcon ) / 2, wIcon, hIcon, icon );
			if ( i == selSlot ) {
				CG_DrawPic( drawX - 2, drawY - 3, 38, 32, cgs.media.selectShader );
			}
			if ( !CG_WeaponHasAnyAmmo( ps, i ) ) {
				CG_DrawPic( drawX + 7, drawY + 3, 20, 20, cgs.media.noammoShader );
			}
			idx++;
		}

		if ( cg_weapons[ cg.weaponSelect ].item ) {
			name = cg_weapons[ cg.weaponSelect ].item->pickup_name;
			if ( name ) {
				w = CG_DrawStrlen( name ) * BIGCHAR_WIDTH;
				x = ( SCREEN_WIDTH - w ) / 2;
				CG_DrawBigStringColor( x, y - 22, name, color );
			}
		}

		trap_R_SetColor( NULL );
		return;
	}

	if ( cgs.isRtcw ) {
		iconW = ( count > 10 ) ? 34 : 48;
		iconH = ( count > 10 ) ? 17 : 24;
		stepX = iconW + ( ( count > 10 ) ? 4 : 8 );
		x = 320 - ( count * stepX ) / 2;
	} else {
		iconW = 32;
		iconH = 32;
		stepX = 40;
		x = 320 - count * 20;
	}
	y = 380;

	for ( i = 1 ; i < WP_NUM_WEAPONS ; i++ ) {
		qhandle_t icon;

		if ( !BG_PlayerHasWeapon( ps, i ) || !CG_WeaponIsCycleSlot( i ) ) {
			continue;
		}

		CG_RegisterWeapon( i );

		icon = ( i == selSlot && cg_weapons[i].weaponIconSelect )
			? cg_weapons[i].weaponIconSelect
			: cg_weapons[i].weaponIcon;

		// draw weapon icon
		CG_DrawPic( x, y + ( 32 - iconH ) / 2, iconW, iconH, icon );

		// draw selection marker
		if ( i == selSlot ) {
			CG_DrawPic( x - 4, y - 4, iconW + 8, 40, cgs.media.selectShader );
		}

		// no ammo cross on top
		if ( !CG_WeaponHasAnyAmmo( ps, i ) ) {
			CG_DrawPic( x + ( iconW - 24 ) / 2, y + 4, 24, 24, cgs.media.noammoShader );
		}

		x += stepX;
	}

	// draw the selected name (the active mode, e.g. "Sniper Scope" or "Silencer")
	if ( cg_weapons[ cg.weaponSelect ].item ) {
		name = cg_weapons[ cg.weaponSelect ].item->pickup_name;
		if ( name ) {
			w = CG_DrawStrlen( name ) * BIGCHAR_WIDTH;
			x = ( SCREEN_WIDTH - w ) / 2;
			CG_DrawBigStringColor(x, y - 22, name, color);
		}
	}

	trap_R_SetColor( NULL );
}


/*
===============
CG_WeaponSelectable
===============
*/
static qboolean CG_WeaponSelectable( int i ) {
	if ( i <= WP_NONE || i >= WP_NUM_WEAPONS ) {
		return qfalse;
	}
	if ( !BG_PlayerHasWeapon( &cg.predictedPlayerState, i ) ) {
		return qfalse;
	}
	// RTCW: always allow stepping out of a scope back to its base rifle,
	// e.g. after watching the result of the last scoped shot
	if ( CG_IsScopeWeapon( cg.weaponSelect ) && i == weapAlts[cg.weaponSelect] ) {
		return qtrue;
	}
	if ( !CG_WeaponHasAnyAmmo( &cg.predictedPlayerState, i ) ) {
		return qfalse;
	}

	return qtrue;
}

/*
===============
CG_ScopeWheelZoom

RTCW cg_useWeapsForZoom: while looking through a scope the weapon cycle keys
(usually the mouse wheel) adjust the magnification instead of switching weapons.
1 = weapnext zooms in, 2 = weapnext zooms out, 0 = always switch weapons.
===============
*/
static qboolean CG_ScopeWheelZoom( qboolean next ) {
	if ( !cg.zoomedBinoc && ( cg.zoomval <= 0.0f || !CG_IsScopeWeapon( cg.predictedPlayerState.weapon ) ) ) {
		return qfalse;
	}
	if ( cg_useWeapsForZoom.integer == 1 ) {
		if ( next ) {
			CG_ZoomIn_f();
		} else {
			CG_ZoomOut_f();
		}
		return qtrue;
	}
	if ( cg_useWeapsForZoom.integer == 2 ) {
		if ( next ) {
			CG_ZoomOut_f();
		} else {
			CG_ZoomIn_f();
		}
		return qtrue;
	}
	return qfalse;
}

/*
===============
CG_CycleWeapon

Linear weapnext/weapprev over weapon slots, skipping alternate modes
===============
*/
static void CG_CycleWeapon( int dir ) {
	int i, cand;

	cg.weaponSelectTime = cg.time;

	// RTCW: cycling while scoped first drops back to the base rifle
	if ( CG_IsScopeWeapon( cg.weaponSelect ) && CG_WeaponSelectable( weapAlts[cg.weaponSelect] ) ) {
		cg.weaponSelect = weapAlts[cg.weaponSelect];
		return;
	}

	cand = CG_SlotWeapon( cg.weaponSelect );
	for ( i = 0 ; i < WP_NUM_WEAPONS ; i++ ) {
		cand += dir;
		if ( cand >= WP_NUM_WEAPONS ) {
			cand = 0;
		} else if ( cand < 0 ) {
			cand = WP_NUM_WEAPONS - 1;
		}
		if ( cand == WP_GAUNTLET ) {
			continue;		// never cycle to Q3 gauntlet
		}
		if ( CG_WeaponIsCycleSlot( cand ) && CG_WeaponSelectable( cand ) ) {
			cg.weaponSelect = cand;
			return;
		}
	}
}

/*
===============
CG_NextWeapon_f
===============
*/
void CG_NextWeapon_f( void ) {
	if ( !cg.snap ) {
		return;
	}
	if ( cg.snap->ps.pm_flags & PMF_FOLLOW ) {
		return;
	}
	if ( cg.predictedPlayerState.eFlags & ( EF_MELEE_ACTIVE | EF_MG42_ACTIVE ) ) {
		return;
	}
	if ( CG_ScopeWheelZoom( qtrue ) ) {
		return;
	}
	CG_CycleWeapon( 1 );
}

/*
===============
CG_PrevWeapon_f
===============
*/
void CG_PrevWeapon_f( void ) {
	if ( !cg.snap ) {
		return;
	}
	if ( cg.snap->ps.pm_flags & PMF_FOLLOW ) {
		return;
	}
	if ( cg.predictedPlayerState.eFlags & ( EF_MELEE_ACTIVE | EF_MG42_ACTIVE ) ) {
		return;
	}
	if ( CG_ScopeWheelZoom( qfalse ) ) {
		return;
	}
	CG_CycleWeapon( -1 );
}

/*
===============
CG_Weapon_f
===============
*/
void CG_Weapon_f( void ) {
	const char	*arg;
	int			num;

	if ( !cg.snap ) {
		return;
	}
	if ( cg.snap->ps.pm_flags & PMF_FOLLOW ) {
		return;
	}
	if ( cg.predictedPlayerState.eFlags & ( EF_MELEE_ACTIVE | EF_MG42_ACTIVE ) ) {
		return;
	}

	arg = CG_Argv( 1 );
	if ( !arg || !arg[0] ) {
		return;
	}

	if ( arg[0] >= '0' && arg[0] <= '9' ) {
		num = atoi( arg );
	} else {
		num = (int)BG_ResolveWeaponAlias( arg, cgs.isRtcw ? ASSET_GAME_RTCW : ASSET_GAME_Q3, qfalse );
	}

	if ( num < 1 || num >= WP_NUM_WEAPONS ) {
		return;
	}

	cg.weaponSelectTime = cg.time;

	if ( !BG_PlayerHasWeapon( &cg.predictedPlayerState, num ) ) {
		return;		// don't have the weapon
	}

	cg.weaponSelect = num;
}

/*
===============
CG_WeaponBank_f

RTCW weapon bank selector (weaponbank 1..10), including cross-mounted Q3 slots.
Banks only list base weapons; scopes are reached with weapalt and the Luger /
Colt entries resolve to the remembered Silencer / Akimbo mode.
===============
*/
void CG_WeaponBank_f( void ) {
	static const int rtcwBanks[10][6] = {
		{ WP_RTCW_KNIFE, WP_GAUNTLET, 0, 0, 0, 0 },
		{ WP_LUGER, WP_COLT, 0, 0, 0, 0 },
		{ WP_MP40, WP_THOMPSON, WP_STEN, WP_MACHINEGUN, WP_SHOTGUN, 0 },
		{ WP_MAUSER, WP_GARAND, WP_RAILGUN, 0, 0, 0 },
		{ WP_FG42, 0, 0, 0, 0, 0 },
		{ WP_RTCW_GRENADE, WP_RTCW_PINEAPPLE, WP_RTCW_DYNAMITE, WP_GRENADE_LAUNCHER, 0, 0 },
		{ WP_PANZERFAUST, WP_ROCKET_LAUNCHER, 0, 0, 0, 0 },
		{ WP_VENOM, WP_PLASMAGUN, 0, 0, 0, 0 },
		{ WP_FLAMETHROWER, WP_BFG, 0, 0, 0, 0 },
		{ WP_TESLA, WP_LIGHTNING, 0, 0, 0, 0 }
	};
	int bank, i, startIdx;

	if ( !cg.snap || ( cg.snap->ps.pm_flags & PMF_FOLLOW ) ) {
		return;
	}
	if ( cg.predictedPlayerState.eFlags & ( EF_MELEE_ACTIVE | EF_MG42_ACTIVE ) ) {
		return;
	}

	bank = atoi( CG_Argv( 1 ) ) - 1;
	if ( bank < 0 || bank >= 10 ) {
		return;
	}

	// continue after the current slot; a scoped rifle is not a bank entry,
	// so pressing its bank drops back to the base rifle like RTCW
	startIdx = 0;
	for ( i = 0; i < 6; i++ ) {
		if ( rtcwBanks[bank][i] && CG_SlotWeapon( rtcwBanks[bank][i] ) == cg.weaponSelect ) {
			startIdx = ( i + 1 ) % 6;
			break;
		}
	}

	for ( i = 0; i < 6; i++ ) {
		int cand = rtcwBanks[bank][( startIdx + i ) % 6];
		if ( !cand ) {
			continue;
		}
		cand = CG_SlotWeapon( cand );
		if ( CG_WeaponSelectable( cand ) ) {
			cg.weaponSelectTime = cg.time;
			cg.weaponSelect = cand;
			return;
		}
	}
}

/*
===============
CG_AltWeapon_f

Toggle between primary and alternate RTCW weapon modes (Luger <-> Silencer, Colt <-> Akimbo, Rifles <-> Scopes)
===============
*/
void CG_AltWeapon_f( void ) {
	int alt;

	if ( !cg.snap || ( cg.snap->ps.pm_flags & PMF_FOLLOW ) ) {
		return;
	}
	if ( cg.predictedPlayerState.eFlags & ( EF_MELEE_ACTIVE | EF_MG42_ACTIVE ) ) {
		return;
	}
	if ( cg.snap->ps.weaponstate == WEAPON_RELOADING ) {
		return;		// don't cancel a reload by switching modes
	}
	if ( cg.weaponSelect <= WP_NONE || cg.weaponSelect >= WP_NUM_WEAPONS ) {
		return;
	}

	alt = weapAlts[cg.weaponSelect];
	if ( !alt || !CG_WeaponSelectable( alt ) ) {
		return;
	}

	cg.weaponSelectTime = cg.time;
	cg.weaponSelect = alt;
	CG_RememberAttachmentModes();
}

/*
===============
CG_CheckScopeMovementExit

RTCW: running (horizontal speed above 180 ups) lowers the scope back to the base rifle
===============
*/
void CG_CheckScopeMovementExit( void ) {
	const playerState_t *ps;
	vec3_t flatVel;

	if ( !cg.snap || ( cg.snap->ps.pm_flags & PMF_FOLLOW ) ) {
		return;
	}
	if ( !CG_IsScopeWeapon( cg.weaponSelect ) ) {
		return;
	}
	ps = &cg.predictedPlayerState;
	VectorSet( flatVel, ps->velocity[0], ps->velocity[1], 0.0f );
	if ( VectorLength( flatVel ) > 180.0f && BG_PlayerHasWeapon( ps, weapAlts[cg.weaponSelect] ) ) {
		cg.weaponSelectTime = cg.time;
		cg.weaponSelect = weapAlts[cg.weaponSelect];
	}
}

/*
===================
CG_OutOfAmmoChange

The current weapon has just run out of ammo
===================
*/
void CG_OutOfAmmoChange( void ) {
	int		i;

	cg.weaponSelectTime = cg.time;

	for ( i = WP_NUM_WEAPONS - 1 ; i > 0 ; i-- ) {
		if ( i == WP_GAUNTLET ) {
			continue;
		}
		if ( CG_WeaponIsCycleSlot( i ) && CG_WeaponSelectable( i ) ) {
			cg.weaponSelect = i;
			break;
		}
	}
}



/*
===================================================================================================

WEAPON EVENTS

===================================================================================================
*/

/*
================
CG_FireWeapon

Caused by an EV_FIRE_WEAPON event
================
*/
void CG_FireWeapon( centity_t *cent ) {
	entityState_t *ent;
	int				c;
	weaponInfo_t	*weap;

	ent = &cent->currentState;
	if ( ent->weapon == WP_NONE ) {
		return;
	}
	if ( ent->weapon >= WP_NUM_WEAPONS ) {
		CG_Error( "CG_FireWeapon: ent->weapon >= WP_NUM_WEAPONS" );
		return;
	}
	if ( !cg_weapons[ ent->weapon ].registered ) {
		CG_RegisterWeapon( ent->weapon );
	}
	weap = &cg_weapons[ ent->weapon ];

	// mark the entity as muzzle flashing, so when it is added it will
	// append the flash to the weapon model
	cent->muzzleFlashTime = cg.time;

	if ( ent->number == cg.snap->ps.clientNum ) {
		CG_WeaponFireRecoil( ent->weapon );
	}

	// lightning gun, flamethrower, and tesla coil only play initial trigger-pull sound once per burst
	if ( ent->weapon == WP_LIGHTNING || ent->weapon == WP_FLAMETHROWER || ent->weapon == WP_TESLA ) {
		if ( cent->pe.lightningFiring ) {
			return;
		}
	}

	if( ent->weapon == WP_RAILGUN ) {
		cent->pe.railFireTime = cg.time;
	}

	// play quad sound if needed
	if ( cent->currentState.powerups & ( 1 << PW_QUAD ) ) {
		trap_S_StartSound (NULL, cent->currentState.number, CHAN_ITEM, cgs.media.quadSound );
	}

	// play a sound
	if ( ( cent->currentState.event & ~EV_EVENT_BITS ) == EV_FIRE_WEAPON_LASTSHOT && weap->lastShotSound ) {
		trap_S_StartSound( NULL, ent->number, CHAN_WEAPON, weap->lastShotSound );
	} else {
		for ( c = 0 ; c < 4 ; c++ ) {
			if ( !weap->flashSound[c] ) {
				break;
			}
		}
		if ( c > 0 ) {
			c = rand() % c;
			if ( weap->flashSound[c] )
			{
				trap_S_StartSound( NULL, ent->number, CHAN_WEAPON, weap->flashSound[c] );
			}
		}
	}
	if ( weap->flashEchoSound ) {
		vec3_t	gorg, norm;
		float	gdist;

		VectorCopy( cent->lerpOrigin, gorg );
		VectorSubtract( gorg, cg.refdef.vieworg, norm );
		gdist = VectorNormalize( norm );
		if ( gdist > 512.0f && gdist < 4096.0f ) {
			VectorMA( cg.refdef.vieworg, 64.0f, norm, gorg );
			trap_S_StartSound( gorg, ent->number, CHAN_WEAPON, weap->flashEchoSound );
		}
	}

	// do brass ejection
	if ( weap->ejectBrassFunc && cg_brassTime.integer > 0 ) {
		weap->ejectBrassFunc( cent );
	}
}


/*
=================
CG_MissileHitWall

Caused by an EV_MISSILE_MISS event, or directly by local bullet tracing
=================
*/
static void CG_AddExplosionDebris( vec3_t origin, vec3_t dir ) {
	int i, count;

	count = 7 + ( rand() & 3 );
	for ( i = 0; i < count; i++ ) {
		localEntity_t *le;
		refEntity_t *re;
		qhandle_t hMod = 0;

		if ( ( i & 1 ) && cgs.media.debRock[i % 3] ) {
			hMod = cgs.media.debRock[i % 3];
		} else if ( cgs.media.debBlock[i % 3] ) {
			hMod = cgs.media.debBlock[i % 3];
		}
		if ( !hMod ) {
			continue;
		}

		le = CG_AllocLocalEntity();
		re = &le->refEntity;
		le->leType = LE_FRAGMENT;
		le->startTime = cg.time;
		le->endTime = le->startTime + 2200 + ( rand() & 1023 );
		le->sizeScale = 0.85f + random() * 0.65f;

		VectorMA( origin, 10.0f, dir, le->pos.trBase );
		le->pos.trBase[0] += crandom() * 12.0f;
		le->pos.trBase[1] += crandom() * 12.0f;
		le->pos.trBase[2] += random() * 12.0f;
		VectorCopy( le->pos.trBase, re->origin );

		le->pos.trType = TR_GRAVITY;
		le->pos.trTime = cg.time;
		le->pos.trDelta[0] = dir[0] * ( 140.0f + random() * 120.0f ) + crandom() * 190.0f;
		le->pos.trDelta[1] = dir[1] * ( 140.0f + random() * 120.0f ) + crandom() * 190.0f;
		le->pos.trDelta[2] = dir[2] * 120.0f + 180.0f + random() * 200.0f;

		le->angles.trType = TR_LINEAR;
		le->angles.trTime = cg.time;
		le->angles.trBase[0] = random() * 360.0f;
		le->angles.trBase[1] = random() * 360.0f;
		le->angles.trBase[2] = random() * 360.0f;
		le->angles.trDelta[0] = crandom() * 320.0f;
		le->angles.trDelta[1] = crandom() * 320.0f;
		le->angles.trDelta[2] = crandom() * 320.0f;

		AxisCopy( axisDefault, re->axis );
		re->hModel = hMod;
		le->bounceFactor = 0.38f;
		le->leFlags = LEF_TUMBLE;
		le->leBounceSoundType = LEBS_ROCK;
		le->leMarkType = LEMT_NONE;
	}
}

void CG_MissileHitWall( int weapon, int clientNum, vec3_t origin, vec3_t dir, impactSound_t soundType ) {
	qhandle_t		mod;
	qhandle_t		mark;
	qhandle_t		shader;
	sfxHandle_t		sfx;
	float			radius;
	float			light;
	vec3_t			lightColor;
	localEntity_t	*le;
	int				r;
	qboolean		alphaFade;
	qboolean		isSprite;
	int				duration;
	vec3_t			sprOrg;
	vec3_t			sprVel;

	mod = 0;
	shader = 0;
	light = 0;
	lightColor[0] = 1;
	lightColor[1] = 1;
	lightColor[2] = 0;

	// set defaults
	isSprite = qfalse;
	duration = 600;

	if ( BG_IsRtcwWeapon( weapon ) &&
		 weapon != WP_PANZERFAUST && weapon != WP_RTCW_GRENADE &&
		 weapon != WP_RTCW_PINEAPPLE && weapon != WP_RTCW_DYNAMITE &&
		 weapon != WP_FLAMETHROWER && weapon != WP_TESLA ) {
		sfx = 0;
		mark = cgs.media.bulletMarkShader;
		radius = 2.5f + ( rand() & 1 );

		if ( weapon == WP_RTCW_KNIFE ) {
			sfx = cgs.media.sfx_knifehitwall;
			radius = 1.5f;
		} else {
			trace_t tr;
			vec3_t pStart, pEnd, up;
			VectorMA( origin, 4.0f, dir, pStart );
			VectorMA( origin, -8.0f, dir, pEnd );
			CG_Trace( &tr, pStart, NULL, NULL, pEnd, ENTITYNUM_NONE, MASK_SHOT );

			if ( tr.surfaceFlags & SURF_METALSTEPS ) {
				sfx = cgs.media.sfx_bullet_metalhit[rand() % 3];
				if ( cgs.media.bulletMarkShaderMetal ) {
					mark = cgs.media.bulletMarkShaderMetal;
				}
			} else if ( tr.surfaceFlags & 0x40000 ) { // RTCW SURF_WOOD
				sfx = cgs.media.sfx_bullet_woodhit[rand() % 3];
				if ( cgs.media.bulletMarkShaderWood ) {
					mark = cgs.media.bulletMarkShaderWood;
				}
				radius += 1.0f;
			} else {
				r = rand() & 7;
				if ( r == 0 ) {
					sfx = cgs.media.sfx_ric1;
				} else if ( r == 1 ) {
					sfx = cgs.media.sfx_ric2;
				} else if ( r == 2 ) {
					sfx = cgs.media.sfx_ric3;
				}
			}

			VectorMA( origin, 6.0f, dir, sprOrg );
			VectorSet( up, dir[0] * 6.0f, dir[1] * 6.0f, dir[2] * 6.0f + 12.0f );
			CG_SmokePuff( sprOrg, up, 10.0f, 0.85f, 0.85f, 0.85f, 0.28f, 450, cg.time, 0, 0,
				cgs.media.smokeParticleShader ? cgs.media.smokeParticleShader : cgs.media.smokePuffShader );
		}

		if ( sfx ) {
			trap_S_StartSound( origin, ENTITYNUM_WORLD, CHAN_AUTO, sfx );
		}
		if ( mark ) {
			CG_ImpactMark( mark, origin, dir, random() * 360.0f, 1, 1, 1, 1, qtrue, radius, qfalse );
		}
		return;
	}

	switch ( weapon ) {
	default:
#ifdef MISSIONPACK
	case WP_NAILGUN:
		if( soundType == IMPACTSOUND_FLESH ) {
			sfx = cgs.media.sfx_nghitflesh;
		} else if( soundType == IMPACTSOUND_METAL ) {
			sfx = cgs.media.sfx_nghitmetal;
		} else {
			sfx = cgs.media.sfx_nghit;
		}
		mark = cgs.media.holeMarkShader;
		radius = 12;
		break;
#endif
	case WP_LIGHTNING:
		// no explosion at LG impact, it is added with the beam
		r = rand() & 3;
		if ( r < 2 ) {
			sfx = cgs.media.sfx_lghit2;
		} else if ( r == 2 ) {
			sfx = cgs.media.sfx_lghit1;
		} else {
			sfx = cgs.media.sfx_lghit3;
		}
		mark = cgs.media.holeMarkShader;
		radius = 12;
		break;
#ifdef MISSIONPACK
	case WP_PROX_LAUNCHER:
		mod = cgs.media.dishFlashModel;
		shader = cgs.media.grenadeExplosionShader;
		sfx = cgs.media.sfx_proxexp;
		mark = cgs.media.burnMarkShader;
		radius = 64;
		light = 300;
		isSprite = qtrue;
		break;
#endif
	case WP_GRENADE_LAUNCHER:
		mod = cgs.media.dishFlashModel;
		shader = cgs.media.grenadeExplosionShader;
		sfx = cgs.media.sfx_rockexp;
		mark = cgs.media.burnMarkShader;
		radius = 64;
		light = 300;
		isSprite = qtrue;
		break;
	case WP_ROCKET_LAUNCHER:
		mod = cgs.media.dishFlashModel;
		shader = cgs.media.rocketExplosionShader;
		sfx = cgs.media.sfx_rockexp;
		mark = cgs.media.burnMarkShader;
		radius = 64;
		light = 300;
		isSprite = qtrue;
		duration = 1000;
		lightColor[0] = 1;
		lightColor[1] = 0.75;
		lightColor[2] = 0.0;
		if (cg_oldRocket.integer == 0) {
			// explosion sprite animation
			VectorMA( origin, 24, dir, sprOrg );
			VectorScale( dir, 64, sprVel );

			CG_ParticleExplosion( "explode1", sprOrg, sprVel, 1400, 20, 30 );
		}
		break;
	case WP_PANZERFAUST:
	case WP_RTCW_GRENADE:
	case WP_RTCW_PINEAPPLE:
	case WP_RTCW_DYNAMITE:
		mod = 0;
		shader = cgs.media.rocketExplosionShader;
		sfx = ( weapon == WP_RTCW_DYNAMITE && cgs.media.sfx_dynamiteexp ) ? cgs.media.sfx_dynamiteexp : cgs.media.sfx_rockexp;
		mark = cgs.media.burnMarkShader;
		radius = ( weapon == WP_PANZERFAUST || weapon == WP_RTCW_DYNAMITE ) ? 72 : 52;
		light = ( weapon == WP_PANZERFAUST || weapon == WP_RTCW_DYNAMITE ) ? 480 : 320;
		isSprite = qtrue;
		duration = 1000;
		lightColor[0] = 0.95f;
		lightColor[1] = 0.62f;
		lightColor[2] = 0.18f;
		{
			int k;
			VectorMA( origin, 20.0f, dir, sprOrg );
			VectorScale( dir, 52.0f, sprVel );
			CG_ParticleExplosion( "explode1", sprOrg, sprVel, 1250, 34, 88 );

			for ( k = 0; k < 4; k++ ) {
				vec3_t subOrg, subVel;
				VectorMA( origin, 14.0f + random() * 14.0f, dir, subOrg );
				subOrg[0] += crandom() * 18.0f;
				subOrg[1] += crandom() * 18.0f;
				subOrg[2] += random() * 16.0f;
				VectorSet( subVel, dir[0] * 40.0f + crandom() * 55.0f, dir[1] * 40.0f + crandom() * 55.0f, 35.0f + random() * 55.0f );
				CG_ParticleExplosion( "explode1", subOrg, subVel, 900 + ( rand() & 511 ), 22, 62 );
			}
			for ( k = 0; k < 5; k++ ) {
				vec3_t smkOrg, smkVel;
				VectorMA( origin, 18.0f, dir, smkOrg );
				smkOrg[0] += crandom() * 22.0f;
				smkOrg[1] += crandom() * 22.0f;
				smkOrg[2] += 8.0f + random() * 18.0f;
				VectorSet( smkVel, crandom() * 32.0f, crandom() * 32.0f, 42.0f + random() * 48.0f );
				CG_ParticleExplosion( "blacksmokeanimb", smkOrg, smkVel, 1800 + ( rand() & 1023 ), 24, 78 );
			}
			CG_AddExplosionDebris( origin, dir );
			CG_StartShakeCamera( ( weapon == WP_PANZERFAUST || weapon == WP_RTCW_DYNAMITE ) ? 0.20f : 0.14f, 800, origin, 1100.0f );
		}
		break;
	case WP_RAILGUN:
		mod = cgs.media.ringFlashModel;
		shader = cgs.media.railExplosionShader;
		//sfx = cgs.media.sfx_railg;
		sfx = cgs.media.sfx_plasmaexp;
		mark = cgs.media.energyMarkShader;
		radius = 24;
		break;
	case WP_PLASMAGUN:
		mod = cgs.media.ringFlashModel;
		shader = cgs.media.plasmaExplosionShader;
		sfx = cgs.media.sfx_plasmaexp;
		mark = cgs.media.energyMarkShader;
		radius = 16;
		break;
	case WP_BFG:
		mod = cgs.media.dishFlashModel;
		shader = cgs.media.bfgExplosionShader;
		sfx = cgs.media.sfx_rockexp;
		mark = cgs.media.burnMarkShader;
		radius = 32;
		isSprite = qtrue;
		break;
	case WP_SHOTGUN:
		mod = cgs.media.bulletFlashModel;
		shader = cgs.media.bulletExplosionShader;
		mark = cgs.media.bulletMarkShader;
		sfx = 0;
		radius = 4;
		break;

#ifdef MISSIONPACK
	case WP_CHAINGUN:
		mod = cgs.media.bulletFlashModel;
		if( soundType == IMPACTSOUND_FLESH ) {
			sfx = cgs.media.sfx_chghitflesh;
		} else if( soundType == IMPACTSOUND_METAL ) {
			sfx = cgs.media.sfx_chghitmetal;
		} else {
			sfx = cgs.media.sfx_chghit;
		}
		mark = cgs.media.bulletMarkShader;

		radius = 8;
		break;
#endif

	case WP_MACHINEGUN:
		mod = cgs.media.bulletFlashModel;
		shader = cgs.media.bulletExplosionShader;
		mark = cgs.media.bulletMarkShader;

		r = rand() & 3;
		if ( r == 0 ) {
			sfx = cgs.media.sfx_ric1;
		} else if ( r == 1 ) {
			sfx = cgs.media.sfx_ric2;
		} else {
			sfx = cgs.media.sfx_ric3;
		}

		radius = 8;
		break;
	}

	if ( sfx ) {
		trap_S_StartSound( origin, ENTITYNUM_WORLD, CHAN_AUTO, sfx );
	}

	//
	// create the explosion
	//
	if ( mod ) {
		le = CG_MakeExplosion( origin, dir, 
							   mod,	shader,
							   duration, isSprite );
		le->light = light;
		VectorCopy( lightColor, le->lightColor );
		if ( weapon == WP_RAILGUN ) {
			// colorize with client color
			VectorCopy( cgs.clientinfo[clientNum].color1, le->color );
			le->refEntity.shaderRGBA[0] = le->color[0] * 0xff;
			le->refEntity.shaderRGBA[1] = le->color[1] * 0xff;
			le->refEntity.shaderRGBA[2] = le->color[2] * 0xff;
			le->refEntity.shaderRGBA[3] = 0xff;
		}
	}

	//
	// impact mark
	//
	alphaFade = (mark == cgs.media.energyMarkShader);	// plasma fades alpha, all others fade color
	if ( weapon == WP_RAILGUN ) {
		float	*color;

		// colorize with client color
		color = cgs.clientinfo[clientNum].color1;
		CG_ImpactMark( mark, origin, dir, random()*360, color[0],color[1], color[2],1, alphaFade, radius, qfalse );
	} else {
		CG_ImpactMark( mark, origin, dir, random()*360, 1,1,1,1, alphaFade, radius, qfalse );
	}
}


/*
=================
CG_MissileHitPlayer
=================
*/
void CG_MissileHitPlayer( int weapon, vec3_t origin, vec3_t dir, int entityNum ) {
	CG_Bleed( origin, entityNum );

	// some weapons will make an explosion with the blood, while
	// others will just make the blood
	switch ( weapon ) {
	case WP_GRENADE_LAUNCHER:
	case WP_ROCKET_LAUNCHER:
	case WP_PANZERFAUST:
	case WP_RTCW_GRENADE:
	case WP_RTCW_PINEAPPLE:
	case WP_RTCW_DYNAMITE:
#ifdef MISSIONPACK
	case WP_NAILGUN:
	case WP_CHAINGUN:
	case WP_PROX_LAUNCHER:
#endif
		CG_MissileHitWall( weapon, 0, origin, dir, IMPACTSOUND_FLESH );
		break;
	default:
		break;
	}
}



/*
============================================================================

SHOTGUN TRACING

============================================================================
*/

/*
================
CG_ShotgunPellet
================
*/
static void CG_ShotgunPellet( vec3_t start, vec3_t end, int skipNum ) {
	trace_t		tr;
	int sourceContentType, destContentType;

	CG_Trace( &tr, start, NULL, NULL, end, skipNum, MASK_SHOT );

	sourceContentType = CG_PointContents( start, 0 );
	destContentType = CG_PointContents( tr.endpos, 0 );

	// FIXME: should probably move this cruft into CG_BubbleTrail
	if ( sourceContentType == destContentType ) {
		if ( sourceContentType & CONTENTS_WATER ) {
			CG_BubbleTrail( start, tr.endpos, 32 );
		}
	} else if ( sourceContentType & CONTENTS_WATER ) {
		trace_t trace;

		trap_CM_BoxTrace( &trace, end, start, NULL, NULL, 0, CONTENTS_WATER );
		CG_BubbleTrail( start, trace.endpos, 32 );
	} else if ( destContentType & CONTENTS_WATER ) {
		trace_t trace;

		trap_CM_BoxTrace( &trace, start, end, NULL, NULL, 0, CONTENTS_WATER );
		CG_BubbleTrail( tr.endpos, trace.endpos, 32 );
	}

	if (  tr.surfaceFlags & SURF_NOIMPACT ) {
		return;
	}

	if ( cg_entities[tr.entityNum].currentState.eType == ET_PLAYER
		|| cg_entities[tr.entityNum].currentState.eType == ET_AI_CHARACTER ) {
		CG_MissileHitPlayer( WP_SHOTGUN, tr.endpos, tr.plane.normal, tr.entityNum );
	} else {
		if ( tr.surfaceFlags & SURF_NOIMPACT ) {
			// SURF_NOIMPACT will not make a flame puff or a mark
			return;
		}
		if ( tr.surfaceFlags & SURF_METALSTEPS ) {
			CG_MissileHitWall( WP_SHOTGUN, 0, tr.endpos, tr.plane.normal, IMPACTSOUND_METAL );
		} else {
			CG_MissileHitWall( WP_SHOTGUN, 0, tr.endpos, tr.plane.normal, IMPACTSOUND_DEFAULT );
		}
	}
}

/*
================
CG_ShotgunPattern

Perform the same traces the server did to locate the
hit splashes
================
*/
static void CG_ShotgunPattern( vec3_t origin, vec3_t origin2, int seed, int otherEntNum ) {
	int			i;
	float		r, u;
	vec3_t		end;
	vec3_t		forward, right, up;

	// derive the right and up vectors from the forward vector, because
	// the client won't have any other information
	VectorNormalize2( origin2, forward );
	PerpendicularVector( right, forward );
	CrossProduct( forward, right, up );

	// generate the "random" spread pattern
	for ( i = 0 ; i < DEFAULT_SHOTGUN_COUNT ; i++ ) {
		r = Q_crandom( &seed ) * DEFAULT_SHOTGUN_SPREAD * 16;
		u = Q_crandom( &seed ) * DEFAULT_SHOTGUN_SPREAD * 16;
		VectorMA( origin, 8192 * 16, forward, end);
		VectorMA (end, r, right, end);
		VectorMA (end, u, up, end);

		CG_ShotgunPellet( origin, end, otherEntNum );
	}
}

/*
==============
CG_ShotgunFire
==============
*/
void CG_ShotgunFire( entityState_t *es ) {
	vec3_t	v;
	int		contents;

	VectorSubtract( es->origin2, es->pos.trBase, v );
	VectorNormalize( v );
	VectorScale( v, 32, v );
	VectorAdd( es->pos.trBase, v, v );
	if ( cgs.glconfig.hardwareType != GLHW_RAGEPRO ) {
		// ragepro can't alpha fade, so don't even bother with smoke
		vec3_t			up;

		contents = CG_PointContents( es->pos.trBase, 0 );
		if ( !( contents & CONTENTS_WATER ) ) {
			VectorSet( up, 0, 0, 8 );
			CG_SmokePuff( v, up, 32, 1, 1, 1, 0.33f, 900, cg.time, 0, LEF_PUFF_DONT_SCALE, cgs.media.shotgunSmokePuffShader );
		}
	}
	CG_ShotgunPattern( es->pos.trBase, es->origin2, es->eventParm, es->otherEntityNum );
}

/*
============================================================================

BULLETS

============================================================================
*/


/*
===============
CG_Tracer
===============
*/
void CG_Tracer( vec3_t source, vec3_t dest ) {
	vec3_t		forward, right;
	polyVert_t	verts[4];
	vec3_t		line;
	float		len, begin, end;
	vec3_t		start, finish;
	vec3_t		midpoint;

	// tracer
	VectorSubtract( dest, source, forward );
	len = VectorNormalize( forward );

	// start at least a little ways from the muzzle
	if ( len < 100 ) {
		return;
	}
	begin = 50 + random() * (len - 60);
	end = begin + cg_tracerLength.value;
	if ( end > len ) {
		end = len;
	}
	VectorMA( source, begin, forward, start );
	VectorMA( source, end, forward, finish );

	line[0] = DotProduct( forward, cg.refdef.viewaxis[1] );
	line[1] = DotProduct( forward, cg.refdef.viewaxis[2] );

	VectorScale( cg.refdef.viewaxis[1], line[1], right );
	VectorMA( right, -line[0], cg.refdef.viewaxis[2], right );
	VectorNormalize( right );

	VectorMA( finish, cg_tracerWidth.value, right, verts[0].xyz );
	verts[0].st[0] = 0;
	verts[0].st[1] = 1;
	verts[0].modulate[0] = 255;
	verts[0].modulate[1] = 255;
	verts[0].modulate[2] = 255;
	verts[0].modulate[3] = 255;

	VectorMA( finish, -cg_tracerWidth.value, right, verts[1].xyz );
	verts[1].st[0] = 1;
	verts[1].st[1] = 0;
	verts[1].modulate[0] = 255;
	verts[1].modulate[1] = 255;
	verts[1].modulate[2] = 255;
	verts[1].modulate[3] = 255;

	VectorMA( start, -cg_tracerWidth.value, right, verts[2].xyz );
	verts[2].st[0] = 1;
	verts[2].st[1] = 1;
	verts[2].modulate[0] = 255;
	verts[2].modulate[1] = 255;
	verts[2].modulate[2] = 255;
	verts[2].modulate[3] = 255;

	VectorMA( start, cg_tracerWidth.value, right, verts[3].xyz );
	verts[3].st[0] = 0;
	verts[3].st[1] = 0;
	verts[3].modulate[0] = 255;
	verts[3].modulate[1] = 255;
	verts[3].modulate[2] = 255;
	verts[3].modulate[3] = 255;

	trap_R_AddPolyToScene( cgs.media.tracerShader, 4, verts );

	midpoint[0] = ( start[0] + finish[0] ) * 0.5;
	midpoint[1] = ( start[1] + finish[1] ) * 0.5;
	midpoint[2] = ( start[2] + finish[2] ) * 0.5;

	// add the tracer sound
	trap_S_StartSound( midpoint, ENTITYNUM_WORLD, CHAN_AUTO, cgs.media.tracerSound );

}


/*
======================
CG_CalcMuzzlePoint
======================
*/
static qboolean	CG_CalcMuzzlePoint( int entityNum, vec3_t muzzle ) {
	vec3_t		forward;
	centity_t	*cent;
	int			anim;

	if ( entityNum == cg.snap->ps.clientNum ) {
		VectorCopy( cg.snap->ps.origin, muzzle );
		muzzle[2] += cg.snap->ps.viewheight;
		AngleVectors( cg.snap->ps.viewangles, forward, NULL, NULL );
		VectorMA( muzzle, 14, forward, muzzle );
		return qtrue;
	}

	cent = &cg_entities[entityNum];
	if ( !cent->currentValid ) {
		return qfalse;
	}

	VectorCopy( cent->currentState.pos.trBase, muzzle );

	AngleVectors( cent->currentState.apos.trBase, forward, NULL, NULL );
	anim = cent->currentState.legsAnim & ~ANIM_TOGGLEBIT;
	if ( anim == LEGS_WALKCR || anim == LEGS_IDLECR ) {
		muzzle[2] += CROUCH_VIEWHEIGHT;
	} else {
		muzzle[2] += DEFAULT_VIEWHEIGHT;
	}

	VectorMA( muzzle, 14, forward, muzzle );

	return qtrue;

}

/*
======================
CG_Bullet

Renders bullet effects.
======================
*/
void CG_Bullet( vec3_t end, int sourceEntityNum, vec3_t normal, qboolean flesh, int fleshEntityNum ) {
	trace_t trace;
	int sourceContentType, destContentType;
	vec3_t		start;

	// if the shooter is currently valid, calc a source point and possibly
	// do trail effects
	if ( sourceEntityNum >= 0 && cg_tracerChance.value > 0 ) {
		if ( CG_CalcMuzzlePoint( sourceEntityNum, start ) ) {
			sourceContentType = CG_PointContents( start, 0 );
			destContentType = CG_PointContents( end, 0 );

			// do a complete bubble trail if necessary
			if ( ( sourceContentType == destContentType ) && ( sourceContentType & CONTENTS_WATER ) ) {
				CG_BubbleTrail( start, end, 32 );
			}
			// bubble trail from water into air
			else if ( ( sourceContentType & CONTENTS_WATER ) ) {
				trap_CM_BoxTrace( &trace, end, start, NULL, NULL, 0, CONTENTS_WATER );
				CG_BubbleTrail( start, trace.endpos, 32 );
			}
			// bubble trail from air into water
			else if ( ( destContentType & CONTENTS_WATER ) ) {
				trap_CM_BoxTrace( &trace, start, end, NULL, NULL, 0, CONTENTS_WATER );
				CG_BubbleTrail( trace.endpos, end, 32 );
			}

			// draw a tracer
			if ( random() < cg_tracerChance.value ) {
				CG_Tracer( start, end );
			}
		}
	}

	// impact splash and mark
	if ( flesh ) {
		CG_Bleed( end, fleshEntityNum );
	} else {
		int hitWeapon = ( sourceEntityNum >= 0 && sourceEntityNum < MAX_GENTITIES &&
			cg_entities[sourceEntityNum].currentState.weapon )
			? cg_entities[sourceEntityNum].currentState.weapon
			: ( cgs.isRtcw ? WP_LUGER : WP_MACHINEGUN );
		CG_MissileHitWall( hitWeapon, 0, end, normal, IMPACTSOUND_DEFAULT );
	}

}
