/*
===========================================================================
Copyright (C) 2026 aiq3 contributors

This file is part of Quake III Arena source code and is distributed under
the GNU General Public License, version 2 or (at your option) any later version.
===========================================================================
*/
/* CoD1's baked static props have entity records, but are not server entities.
 * Keep their immutable placement outside snapshots and submit a bounded visible
 * subset after normal scene entities. No GSC, animation or collision is implied. */
#include "cg_local.h"
#include "cg_cod_models.h"

#define MAX_COD_STATIC_MODELS 8192
#define MAX_COD_MODEL_ASSETS 256
#define COD_STATIC_SCENE_BUDGET 768
#define COD_STATIC_SCENE_RESERVE 32

typedef struct {
	char name[MAX_QPATH];
	qhandle_t handle;
	vec3_t mins, maxs;
} codModelAsset_t;

typedef struct {
	int asset;
	vec3_t origin, axis[3];
	vec3_t center, mins, maxs;
	float radius;
} codStaticModel_t;

typedef struct {
	int index;
	float distanceSquared;
} codModelCandidate_t;

typedef struct {
	int entities, miscModels, placements, assets, registered;
	int unsupported, invalid, overflow;
	int distance, frustum, pvs, candidates, budget, submitted;
} codModelStats_t;

static codModelAsset_t codAssets[MAX_COD_MODEL_ASSETS];
static codStaticModel_t codModels[MAX_COD_STATIC_MODELS];
static codModelCandidate_t codCandidates[MAX_COD_STATIC_MODELS];
static codModelStats_t codStats;
static qboolean codMap;
static int codLastPrintTime;
static vmCvar_t codEnabled, codDistance, codBudget, codDebug;
static int cgFrameRefEntityCount;
static stereoFrame_t codStereoView;
static int codLeftSubmitted;

/* The raw bindings retain their existing syscall numbers. These wrappers live
 * in shared C so native modules and QVMs count every scene submission equally. */
void trap_R_ClearSceneRaw( void );
void trap_R_AddRefEntityToSceneRaw( const refEntity_t *entity );

void trap_R_ClearScene( void ) {
	trap_R_ClearSceneRaw();
}

void trap_R_AddRefEntityToScene( const refEntity_t *entity ) {
	trap_R_AddRefEntityToSceneRaw( entity );
	if ( cgFrameRefEntityCount < MAX_REFENTITIES ) cgFrameRefEntityCount++;
}

int CG_FrameRefEntityCount( void ) {
	return cgFrameRefEntityCount;
}

void CG_CoDModelsBeginFrame( stereoFrame_t stereoView ) {
	/* Renderer capacity survives ClearScene and both stereo eyes, until
	 * EndFrame. HUD subscenes count too; the separate UI VM is covered only
	 * by the conservative reserve below, not by these cgame wrappers. */
	codStereoView = stereoView;
	if ( stereoView != STEREO_RIGHT ) {
		cgFrameRefEntityCount = 0;
		codLeftSubmitted = 0;
	}
}

void CG_CoDModelsReset( void ) {
	memset( &codStats, 0, sizeof( codStats ) );
	codMap = qfalse;
	codLastPrintTime = -1000;
	cgFrameRefEntityCount = 0;
	codStereoView = STEREO_CENTER;
	codLeftSubmitted = 0;
}

void CG_CoDModelsMapRestart( void ) {
	/* Renderer handles and immutable BSP placements survive a fast restart.
	 * Do not consume the entity token stream or register everything a second time. */
	codStats.distance = codStats.frustum = codStats.pvs = 0;
	codStats.candidates = codStats.budget = codStats.submitted = 0;
	codLastPrintTime = -1000;
}

static qboolean CG_CoDModelsIsMap( void ) {
	fileHandle_t file;
	byte header[8];
	int length;

	/* Use the actual loaded BSP, including loose test maps. A mounted CoD
	 * default.cfg must never enable this path on a Quake III or RTCW world. */
	if ( !cgs.mapname[0] ) return qfalse;
	length = trap_FS_FOpenFile( cgs.mapname, &file, FS_READ );
	if ( !file ) return qfalse;
	if ( length < (int)sizeof( header ) ) {
		trap_FS_FCloseFile( file );
		return qfalse;
	}
	trap_FS_Read( header, sizeof( header ), file );
	trap_FS_FCloseFile( file );
	return header[0] == 'I' && header[1] == 'B' && header[2] == 'S' && header[3] == 'P' &&
		header[4] == 59 && !header[5] && !header[6] && !header[7];
}

static qboolean CG_CoDModelsNumber( const char *text, float *value ) {
	const char *p = text;
	float number = 0;
	int digits = 0, significant = 0, power = 0, exponent = 0;
	qboolean negative = qfalse, fraction = qfalse, exponentNegative = qfalse;
	/* QVM atof ignores exponents. Parse the same bounded decimal grammar
	 * ourselves using float operations in both builds. Keep nine significant
	 * digits and their decimal position so a large mantissa with a negative
	 * exponent cannot overflow before it is scaled into engine range. */
	if ( strlen( text ) >= MAX_TOKEN_CHARS ) return qfalse;
	if ( *p == '-' || *p == '+' ) { negative = *p == '-'; p++; }
	while ( ( *p >= '0' && *p <= '9' ) || ( *p == '.' && !fraction ) ) {
		if ( *p == '.' ) { fraction = qtrue; p++; continue; }
		digits++;
		if ( significant < 9 ) {
			if ( *p != '0' || significant ) {
				number = number * 10.0f + ( *p - '0' );
				significant++;
			}
			if ( fraction ) power--;
		} else if ( !fraction ) {
			power++;
		}
		p++;
	}
	if ( !digits ) return qfalse;
	if ( *p == 'e' || *p == 'E' ) {
		p++;
		if ( *p == '-' || *p == '+' ) { exponentNegative = *p == '-'; p++; }
		digits = 0;
		while ( *p >= '0' && *p <= '9' ) {
			/* Saturate hostile exponents without overflowing an integer. */
			if ( exponent < 4096 ) exponent = MIN( 4096, exponent * 10 + ( *p - '0' ) );
			p++; digits++;
		}
		if ( !digits ) return qfalse;
	}
	if ( *p ) return qfalse;
	power += exponentNegative ? -exponent : exponent;
	if ( number != 0 ) {
		if ( power > 5 ) return qfalse;
		if ( power < -64 ) number = 0;
		else {
			while ( power > 0 ) { number *= 10.0f; power--; }
			while ( power < 0 ) { number /= 10.0f; power++; }
		}
	}
	*value = negative ? -number : number;
	return number <= 131072.0f;
}

static qboolean CG_CoDModelsVector( const char *text, vec3_t value, int count ) {
	char *p = (char *)text;
	char *token;
	int i;
	for ( i = 0; i < count; i++ ) {
		token = COM_Parse( &p );
		if ( !CG_CoDModelsNumber( token, &value[i] ) ) return qfalse;
	}
	return !COM_Parse( &p )[0];
}

static int CG_CoDModelsAsset( const char *name ) {
	codModelAsset_t *asset;
	int i;
	for ( i = 0; i < codStats.assets; i++ ) {
		if ( !Q_stricmp( codAssets[i].name, name ) ) return i;
	}
	if ( codStats.assets == MAX_COD_MODEL_ASSETS ) return -1;
	i = codStats.assets++;
	asset = &codAssets[i];
	memset( asset, 0, sizeof( *asset ) );
	Q_strncpyz( asset->name, name, sizeof( asset->name ) );
	asset->handle = trap_R_RegisterModel( name );
	if ( asset->handle ) {
		trap_R_ModelBounds( asset->handle, asset->mins, asset->maxs );
		codStats.registered++;
	}
	return i;
}

static void CG_CoDModelsStore( const char *name, const vec3_t origin,
	const vec3_t angles, const vec3_t scale ) {
	codStaticModel_t *model;
	codModelAsset_t *asset;
	vec3_t corner, local;
	int assetNum, i, j, k;

	if ( codStats.placements == MAX_COD_STATIC_MODELS ) {
		codStats.overflow++;
		return;
	}
	assetNum = CG_CoDModelsAsset( name );
	if ( assetNum < 0 ) { codStats.overflow++; return; }
	asset = &codAssets[assetNum];
	if ( !asset->handle ) { codStats.unsupported++; return; }
	model = &codModels[codStats.placements];
	memset( model, 0, sizeof( *model ) );
	model->asset = assetNum;
	VectorCopy( origin, model->origin );
	AnglesToAxis( angles, model->axis );
	for ( i = 0; i < 3; i++ ) VectorScale( model->axis[i], scale[i], model->axis[i] );
	ClearBounds( model->mins, model->maxs );
	for ( i = 0; i < 8; i++ ) {
		for ( j = 0; j < 3; j++ ) local[j] = ( i & ( 1 << j ) ) ? asset->maxs[j] : asset->mins[j];
		VectorCopy( origin, corner );
		for ( j = 0; j < 3; j++ ) {
			for ( k = 0; k < 3; k++ ) corner[k] += local[j] * model->axis[j][k];
		}
		AddPointToBounds( corner, model->mins, model->maxs );
	}
	for ( i = 0; i < 3; i++ ) {
		model->center[i] = 0.5f * ( model->mins[i] + model->maxs[i] );
		local[i] = model->maxs[i] - model->center[i];
		if ( Q_isnan( model->center[i] ) || fabs( model->center[i] ) > 262144.0f ||
			Q_isnan( local[i] ) || local[i] < 0.0f || local[i] > 262144.0f ) {
			codStats.invalid++;
			return;
		}
	}
	model->radius = VectorLength( local );
	codStats.placements++;
}

void CG_CoDModelsLoad( void ) {
	char token[MAX_TOKEN_CHARS], key[MAX_TOKEN_CHARS], value[MAX_TOKEN_CHARS];
	char classname[MAX_QPATH], name[MAX_QPATH];
	vec3_t origin, angles, scale, angleValue, scalar;
	qboolean valid, vectorAngles, vectorScale;
	int i;

	CG_CoDModelsReset();
	trap_Cvar_Register( &codEnabled, "cg_codModels", "1", CVAR_ARCHIVE );
	trap_Cvar_Register( &codDistance, "cg_codModelDistance", "8192", CVAR_ARCHIVE );
	trap_Cvar_Register( &codBudget, "cg_codModelBudget", "768", CVAR_ARCHIVE );
	trap_Cvar_Register( &codDebug, "cg_codModelDebug", "0", 0 );
	codMap = CG_CoDModelsIsMap();
	if ( !codMap ) return;

	while ( trap_GetEntityToken( token, sizeof( token ) ) ) {
		if ( strcmp( token, "{" ) ) { codStats.invalid++; break; }
		codStats.entities++;
		classname[0] = name[0] = '\0';
		VectorClear( origin );
		VectorClear( angles );
		VectorClear( angleValue );
		VectorSet( scale, 1, 1, 1 );
		VectorSet( scalar, 1, 1, 1 );
		valid = qtrue;
		vectorAngles = vectorScale = qfalse;
		while ( trap_GetEntityToken( key, sizeof( key ) ) && strcmp( key, "}" ) ) {
			if ( !strcmp( key, "{" ) || !trap_GetEntityToken( value, sizeof( value ) ) ||
				!strcmp( value, "}" ) || !strcmp( value, "{" ) ) {
				codStats.invalid++;
				return;
			}
			if ( !Q_stricmp( key, "classname" ) ) Q_strncpyz( classname, value, sizeof( classname ) );
			else if ( !Q_stricmp( key, "model" ) ) {
				if ( strlen( value ) >= sizeof( name ) ) valid = qfalse;
				Q_strncpyz( name, value, sizeof( name ) );
			} else if ( !Q_stricmp( key, "origin" ) ) {
				if ( !CG_CoDModelsVector( value, origin, 3 ) ) valid = qfalse;
			} else if ( !Q_stricmp( key, "angles" ) ) {
				vectorAngles = qtrue;
				if ( !CG_CoDModelsVector( value, angles, 3 ) ) valid = qfalse;
			} else if ( !Q_stricmp( key, "angle" ) ) {
				if ( !CG_CoDModelsVector( value, angleValue, 1 ) ) valid = qfalse;
			} else if ( !Q_stricmp( key, "modelscale" ) ) {
				/* Installed maps use both uniform and three-axis values here. */
				if ( CG_CoDModelsVector( value, scalar, 1 ) ) {
					VectorSet( scalar, scalar[0], scalar[0], scalar[0] );
				} else if ( !CG_CoDModelsVector( value, scalar, 3 ) ) valid = qfalse;
			} else if ( !Q_stricmp( key, "modelscale_vec" ) ) {
				vectorScale = qtrue;
				if ( !CG_CoDModelsVector( value, scale, 3 ) ) valid = qfalse;
			}
		}
		if ( strcmp( key, "}" ) ) { codStats.invalid++; break; }
		if ( Q_stricmp( classname, "misc_model" ) ) continue;
		codStats.miscModels++;
		if ( !vectorAngles ) {
			/* Match the map compiler's conventional vertical angle sentinels. */
			if ( angleValue[0] == -1 ) angles[PITCH] = -90;
			else if ( angleValue[0] == -2 ) angles[PITCH] = 90;
			else angles[YAW] = angleValue[0];
		}
		if ( !vectorScale ) VectorCopy( scalar, scale );
		for ( i = 0; i < 3; i++ ) if ( scale[i] <= 0.0f || scale[i] > 1024.0f ) valid = qfalse;
		if ( !valid || Q_stricmpn( name, "xmodel/", 7 ) || !name[7] ) {
			codStats.invalid++;
			continue;
		}
		CG_CoDModelsStore( name, origin, angles, scale );
	}
	if ( codDebug.integer ) CG_CoDModelStats_f();
}

static qboolean CG_CoDModelsPVS( const codStaticModel_t *model ) {
	vec3_t point;
	int i, j;
	/* Point-PVS is the existing cgame API. Probe the placement, center and
	 * bounds corners so a pivot behind a wall does not alone hide a visible prop. */
	if ( trap_R_inPVS( cg.refdef.vieworg, model->origin ) ||
		trap_R_inPVS( cg.refdef.vieworg, model->center ) ) return qtrue;
	for ( i = 0; i < 8; i++ ) {
		for ( j = 0; j < 3; j++ ) point[j] = ( i & ( 1 << j ) ) ? model->maxs[j] : model->mins[j];
		if ( trap_R_inPVS( cg.refdef.vieworg, point ) ) return qtrue;
	}
	return qfalse;
}

static int QDECL CG_CoDModelsNearFirst( const void *a, const void *b ) {
	const codModelCandidate_t *left = a, *right = b;
	if ( left->distanceSquared < right->distanceSquared ) return -1;
	if ( left->distanceSquared > right->distanceSquared ) return 1;
	return left->index - right->index;
}

void CG_CoDModelsAdd( int frameEntityCount ) {
	vec3_t relative;
	refEntity_t entity;
	float distanceSquared, forward, right, up, sinX, cosX, sinY, cosY, distance;
	float fovX, fovY;
	int i, budget, remaining;
	codStaticModel_t *model;

	codStats.distance = codStats.frustum = codStats.pvs = 0;
	codStats.candidates = codStats.budget = codStats.submitted = 0;
	if ( !codMap ) return;
	trap_Cvar_Update( &codEnabled );
	trap_Cvar_Update( &codDistance );
	trap_Cvar_Update( &codBudget );
	trap_Cvar_Update( &codDebug );
	if ( !codEnabled.integer ) return;
	distance = codDistance.value;
	if ( Q_isnan( distance ) || distance < 0 || distance > 131072 ) distance = 8192;
	budget = codBudget.integer;
	if ( budget < 0 ) budget = 0;
	if ( budget > COD_STATIC_SCENE_BUDGET ) budget = COD_STATIC_SCENE_BUDGET;
	if ( frameEntityCount < 0 ) frameEntityCount = 0;
	remaining = MAX_REFENTITIES - frameEntityCount - COD_STATIC_SCENE_RESERVE;
	/* Both eyes share the renderer's allocation. Leave the second eye the
	 * same dynamic capacity and reserve, and use matching static budgets. */
	if ( codStereoView == STEREO_LEFT ) {
		remaining = MAX_REFENTITIES / 2 - frameEntityCount - COD_STATIC_SCENE_RESERVE;
	} else if ( codStereoView == STEREO_RIGHT && budget > codLeftSubmitted ) {
		budget = codLeftSubmitted;
	}
	if ( remaining < 0 ) remaining = 0;
	if ( budget > remaining ) budget = remaining;
	fovX = cg.refdef.fov_x;
	fovY = cg.refdef.fov_y;
	if ( fovX < 1 || fovX > 179 || Q_isnan( fovX ) ) fovX = 90;
	if ( fovY < 1 || fovY > 179 || Q_isnan( fovY ) ) fovY = 90;
	sinX = sin( fovX * ( M_PI / 360.0 ) );
	cosX = cos( fovX * ( M_PI / 360.0 ) );
	sinY = sin( fovY * ( M_PI / 360.0 ) );
	cosY = cos( fovY * ( M_PI / 360.0 ) );
	for ( i = 0; i < codStats.placements; i++ ) {
		model = &codModels[i];
		VectorSubtract( model->center, cg.refdef.vieworg, relative );
		distanceSquared = DotProduct( relative, relative );
		if ( distance > 0 && distanceSquared > ( distance + model->radius ) * ( distance + model->radius ) ) {
			codStats.distance++;
			continue;
		}
		forward = DotProduct( relative, cg.refdef.viewaxis[0] );
		right = DotProduct( relative, cg.refdef.viewaxis[1] );
		up = DotProduct( relative, cg.refdef.viewaxis[2] );
		if ( forward < -model->radius ||
			sinX * forward - cosX * fabs( right ) < -model->radius ||
			sinY * forward - cosY * fabs( up ) < -model->radius ) {
			codStats.frustum++;
			continue;
		}
		if ( !CG_CoDModelsPVS( model ) ) { codStats.pvs++; continue; }
		codCandidates[codStats.candidates].index = i;
		codCandidates[codStats.candidates].distanceSquared = distanceSquared;
		codStats.candidates++;
	}
	qsort( codCandidates, codStats.candidates, sizeof( codCandidates[0] ), CG_CoDModelsNearFirst );
	codStats.submitted = MIN( budget, codStats.candidates );
	if ( codStereoView == STEREO_LEFT ) codLeftSubmitted = codStats.submitted;
	codStats.budget = codStats.candidates - codStats.submitted;
	for ( i = 0; i < codStats.submitted; i++ ) {
		model = &codModels[codCandidates[i].index];
		memset( &entity, 0, sizeof( entity ) );
		entity.reType = RT_MODEL;
		entity.hModel = codAssets[model->asset].handle;
		VectorCopy( model->origin, entity.origin );
		VectorCopy( model->origin, entity.oldorigin );
		VectorCopy( model->center, entity.lightingOrigin );
		AxisCopy( model->axis, entity.axis );
		entity.nonNormalizedAxes = qtrue;
		entity.renderfx = RF_LIGHTING_ORIGIN | RF_NOSHADOW;
		entity.shaderRGBA[0] = entity.shaderRGBA[1] = entity.shaderRGBA[2] = entity.shaderRGBA[3] = 255;
		trap_R_AddRefEntityToScene( &entity );
	}
	if ( codDebug.integer && ( cg.time < codLastPrintTime || cg.time - codLastPrintTime >= 1000 ) ) {
		CG_CoDModelStats_f();
		codLastPrintTime = cg.time;
	}
}

void CG_CoDModelStats_f( void ) {
	CG_Printf( "CoD static models: active=%i parsed=%i misc=%i unique=%i registered=%i placements=%i unsupported=%i invalid=%i overflow=%i\n",
		codMap, codStats.entities, codStats.miscModels, codStats.assets, codStats.registered,
		codStats.placements, codStats.unsupported, codStats.invalid, codStats.overflow );
	CG_Printf( "CoD static scene: candidates=%i submitted=%i distance=%i frustum=%i pvs=%i budget=%i\n",
		codStats.candidates, codStats.submitted, codStats.distance, codStats.frustum, codStats.pvs, codStats.budget );
}
