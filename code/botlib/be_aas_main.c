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

/*****************************************************************************
 * name:		be_aas_main.c
 *
 * desc:		AAS
 *
 * $Archive: /MissionPack/code/botlib/be_aas_main.c $
 *
 *****************************************************************************/

#include "../qcommon/q_shared.h"
#include "l_memory.h"
#include "l_libvar.h"
#include "l_utils.h"
#include "l_script.h"
#include "l_precomp.h"
#include "l_struct.h"
#include "l_log.h"
#include "aasfile.h"
#include "botlib.h"
#include "be_aas.h"
#include "be_aas_funcs.h"
#include "be_interface.h"
#include "be_aas_def.h"

aas_t aasworlds[MAX_AAS_WORLDS];
aas_t *aasworldptr = &aasworlds[0];
int aasworldindex;

void AAS_SetCurrentWorld(int world)
{
	if (world < 0 || world >= MAX_AAS_WORLDS) return;
	aasworldindex = world;
	aasworldptr = &aasworlds[world];
}

libvar_t *saveroutingcache;

//===========================================================================
//
// Parameter:				-
// Returns:					-
// Changes Globals:		-
//===========================================================================
void QDECL AAS_Error(char *fmt, ...)
{
	char str[1024];
	va_list arglist;

	va_start(arglist, fmt);
	Q_vsnprintf(str, sizeof(str), fmt, arglist);
	va_end(arglist);
	botimport.Print(PRT_FATAL, "%s", str);
} //end of the function AAS_Error
//===========================================================================
//
// Parameter:				-
// Returns:					-
// Changes Globals:		-
//===========================================================================
int AAS_Loaded(void)
{
	return aasworld.loaded;
} //end of the function AAS_Loaded
//===========================================================================
//
// Parameter:				-
// Returns:					-
// Changes Globals:		-
//===========================================================================
int AAS_Initialized(void)
{
	return aasworld.initialized;
} //end of the function AAS_Initialized
//===========================================================================
//
// Parameter:				-
// Returns:					-
// Changes Globals:		-
//===========================================================================
void AAS_SetInitialized(void)
{
	aasworld.initialized = qtrue;
	botimport.Print(PRT_MESSAGE, "AAS initialized.\n");
#ifdef DEBUG
	//create all the routing cache
	//AAS_CreateAllRoutingCache();
	//
	//AAS_RoutingInfo();
#endif
} //end of the function AAS_SetInitialized
//===========================================================================
//
// Parameter:				-
// Returns:					-
// Changes Globals:		-
//===========================================================================
void AAS_ContinueInit(float time)
{
	//if no AAS file loaded
	if (!aasworld.loaded) return;
	//if AAS is already initialized
	if (aasworld.initialized) return;
	// RTCW ships compiled reachability/clusters for both actor hulls. Do not
	// regenerate or write them with Q3's different movement/content semantics.
	if (aasworld.fileversion == AASVERSION_RTCW) {
		AAS_InitRouting();
		AAS_SetInitialized();
		return;
	}
	//calculate reachability, if not finished return
	if (AAS_ContinueInitReachability(time)) return;
	//initialize clustering for the new map
	AAS_InitClustering();
	//if reachability has been calculated and an AAS file should be written
	//or there is a forced data optimization
	if (aasworld.savefile || ((int)LibVarGetValue("forcewrite")))
	{
		//optimize the AAS data
		if ((int)LibVarValue("aasoptimize", "0")) AAS_Optimize();
		//save the AAS file
		if (AAS_WriteAASFile(aasworld.filename))
		{
			botimport.Print(PRT_MESSAGE, "%s written successfully\n", aasworld.filename);
		} //end if
		else
		{
			botimport.Print(PRT_ERROR, "couldn't write %s\n", aasworld.filename);
		} //end else
	} //end if
	//initialize the routing
	AAS_InitRouting();
	//at this point AAS is initialized
	AAS_SetInitialized();
} //end of the function AAS_ContinueInit
//===========================================================================
// called at the start of every frame
//
// Parameter:				-
// Returns:					-
// Changes Globals:		-
//===========================================================================
static int AAS_StartWorldFrame(float time)
{
	aasworld.time = time;
	//unlink all entities that were not updated last frame
	AAS_UnlinkInvalidEntities();
	//invalidate the entities
	AAS_InvalidateEntities();
	//initialize AAS
	AAS_ContinueInit(time);
	//
	aasworld.frameroutingupdates = 0;
	//
	if (botDeveloper)
	{
		if (LibVarGetValue("showcacheupdates"))
		{
			AAS_RoutingInfo();
			LibVarSet("showcacheupdates", "0");
		} //end if
		if (LibVarGetValue("showmemoryusage"))
		{
			PrintUsedMemorySize();
			LibVarSet("showmemoryusage", "0");
		} //end if
		if (LibVarGetValue("memorydump"))
		{
			PrintMemoryLabels();
			LibVarSet("memorydump", "0");
		} //end if
	} //end if
	//
	if (saveroutingcache->value)
	{
		AAS_WriteRouteCache();
		LibVarSet("saveroutingcache", "0");
	} //end if
	//
	aasworld.numframes++;
	return BLERR_NOERROR;
} //end of the function AAS_StartFrame

int AAS_StartFrame(float time)
{
	int world, previous = aasworldindex;
	for (world = 0; world < MAX_AAS_WORLDS; world++) {
		AAS_SetCurrentWorld(world);
		if (aasworld.loaded) AAS_StartWorldFrame(time);
	}
	AAS_SetCurrentWorld(previous);
	return BLERR_NOERROR;
}
//===========================================================================
//
// Parameter:				-
// Returns:					-
// Changes Globals:		-
//===========================================================================
float AAS_Time(void)
{
	return aasworld.time;
} //end of the function AAS_Time

// Select only a compiled hull which contains the actor's collision bounds.
// Keeping the worlds separate preserves each hull's portals and route caches.
static float AAS_ActorHullVolume(vec3_t mins, vec3_t maxs)
{
	int box, axis;
	float volume, best = 0;
	for (box = 0; box < aasworld.numbboxes; box++) {
		aas_bbox_t *bbox = &aasworld.bboxes[box];
		if (!(bbox->presencetype & PRESENCE_NORMAL)) continue;
		for (axis = 0; axis < 3; axis++) {
			if (mins[axis] < bbox->mins[axis] - 0.1f || maxs[axis] > bbox->maxs[axis] + 0.1f) break;
		}
		if (axis != 3) continue;
		volume = (bbox->maxs[0] - bbox->mins[0]) *
			(bbox->maxs[1] - bbox->mins[1]) * (bbox->maxs[2] - bbox->mins[2]);
		if (!best || volume < best) best = volume;
	}
	return best;
}

/* RTCW's BotPointAreaNum also searches around destinations outside AAS, for
 * example an authored marker exactly on the expanded wall boundary. Keep the
 * endpoint itself: this only finds the adjacent area used to approach it. */
static int AAS_ActorNearbyPointArea(vec3_t origin, vec3_t mins, vec3_t maxs,
	int travelFlags)
{
	static const int offsets[] = { 0, 1, 8, 16, 32 };
	static const int directions[8][2] = {
		{ 0, 1 }, { 0, -1 }, { 1, 0 }, { -1, 0 },
		{ 1, 1 }, { 1, -1 }, { -1, 1 }, { -1, -1 }
	};
	int elevation, offset, direction, area, presence, box, axis, fits;
	vec3_t start, end;
	bsp_trace_t trace;
	aas_areasettings_t *settings;
	aas_bbox_t *bbox;

	VectorCopy(origin, start);
	// Match the normal point lookup's floor clearance. Script marker origins
	// often touch the floor exactly, within the collision trace epsilon.
	start[2] += 1;
	for (elevation = 0; elevation < 2; elevation++) {
		for (offset = 0; offset < ARRAY_LEN(offsets); offset++) {
			if (!elevation && !offset) continue; // already tested the exact column
			for (direction = 0; direction < (offset ? 8 : 1); direction++) {
				VectorCopy(start, end);
				end[0] += offsets[offset] * directions[direction][0];
				end[1] += offsets[offset] * directions[direction][1];
				end[2] += elevation * 9; // at most 10 units above the real endpoint
				area = AAS_PointAreaNum(end);
				if (area <= 0 || area >= aasworld.numareas) continue;
				settings = &aasworld.areasettings[area];
				if (!settings->numreachableareas || !settings->cluster ||
					(settings->areaflags & AREA_DISABLED) ||
					(AAS_AreaContentsTravelFlags(area) & ~travelFlags)) continue;
				presence = PRESENCE_NORMAL;
				if (travelFlags & TFL_CROUCH) presence |= PRESENCE_CROUCH;
				presence &= settings->presencetype;
				fits = 0;
				for (box = 0; box < aasworld.numbboxes; box++) {
					bbox = &aasworld.bboxes[box];
					if (!(bbox->presencetype & presence)) continue;
					for (axis = 0; axis < 3; axis++) {
						if (mins[axis] < bbox->mins[axis] - 0.1f ||
							maxs[axis] > bbox->maxs[axis] + 0.1f) break;
					}
					if (axis == 3) {
						fits = 1;
						break;
					}
				}
				if (!fits) continue;
				// AAS_TraceAreas alone skips solid leaves. A physical hull sweep
				// also sees live doors/props and prevents selecting through a wall.
				// Exclude BODY so this works for the querying actor's own origin.
				botimport.Trace(&trace, start, mins, maxs, end, -1,
					CONTENTS_SOLID | CONTENTS_PLAYERCLIP);
				if (!trace.startsolid && !trace.allsolid && trace.fraction == 1.0f) return area;
			}
		}
	}
	return 0;
}

static int AAS_ActorPointArea(vec3_t origin, vec3_t mins, vec3_t maxs,
	int travelFlags)
{
	int area, candidate;
	vec3_t start, end;
	aas_trace_t trace;
	VectorCopy(origin, start);
	start[2] += 1;
	area = AAS_PointAreaNum(start);
	if (!area) area = AAS_PointAreaNum(origin);
	if (area && aasworld.areasettings[area].numreachableareas) return area;
	// An airborne origin may lie in an area without outgoing connections.
	// Drop within the same open column; do not snap sideways through walls.
	if (area) {
		VectorCopy(start, end);
		end[2] -= 50;
		trace = AAS_TraceClientBBox(start, end, PRESENCE_CROUCH, -1);
		if (!trace.startsolid) {
			candidate = AAS_PointAreaNum(trace.endpos);
			if (candidate && aasworld.areasettings[candidate].numreachableareas) return candidate;
		}
	}
	if (area) return area;
	return AAS_ActorNearbyPointArea(origin, mins, maxs, travelFlags);
}

// Most compiled crouch passages use WALK reaches into crouch-only areas, not
// TRAVEL_CROUCH. Return the required presence and the compiled clearance rather
// than assuming the actor's authored crouch height matches this navigation hull.
static int AAS_ActorRoutePresence(aas_actorroute_t *route, int nextArea,
	vec3_t mins, vec3_t maxs, int travelFlags)
{
	int box, axis, found = 0;
	route->presenceType = PRESENCE_NORMAL;
	if ((aasworld.areasettings[route->startArea].presencetype & PRESENCE_NORMAL) &&
		(aasworld.areasettings[nextArea].presencetype & PRESENCE_NORMAL) &&
		route->travelType != TRAVEL_CROUCH) return 1;
	route->presenceType = PRESENCE_CROUCH;
	if (!(travelFlags & TFL_CROUCH)) return 0;
	for (box = 0; box < aasworld.numbboxes; box++) {
		aas_bbox_t *bbox = &aasworld.bboxes[box];
		if (!(bbox->presencetype & PRESENCE_CROUCH)) continue;
		for (axis = 0; axis < 2; axis++) {
			if (mins[axis] < bbox->mins[axis] - 0.1f || maxs[axis] > bbox->maxs[axis] + 0.1f) break;
		}
		if (axis != 2 || mins[2] < bbox->mins[2] - 0.1f || bbox->maxs[2] <= mins[2]) continue;
		if (!found || bbox->maxs[2] < route->crouchMaxZ) route->crouchMaxZ = bbox->maxs[2];
		found = 1;
	}
	return found;
}

/* RTCW swim reaches store their face center in start; the two-unit end inset
 * can point into the source area. Its bot mover keeps swimming across start.
 * A controlled actor stops at its target, so select a real destination-side
 * point instead. Keep this adjustment exclusive to the extended actor API. */
static int AAS_ActorSwimTarget(aas_reachability_t *reach, vec3_t mins,
	vec3_t maxs, vec3_t target)
{
	vec3_t normal, point;
	aas_face_t *face;
	bsp_trace_t trace;
	int offset, contents;
	if (reach->facenum <= 0 || reach->facenum >= aasworld.numfaces) return 0;
	face = &aasworld.faces[reach->facenum];
	if (face->planenum < 0 || face->planenum >= aasworld.numplanes) return 0;
	if (face->frontarea != reach->areanum && face->backarea != reach->areanum) return 0;
	VectorCopy(aasworld.planes[face->planenum].normal, normal);
	if (face->backarea == reach->areanum) VectorInverse(normal);
	for (offset = 0; offset <= 16; offset += 2) {
		if (!offset) VectorCopy(reach->end, point);
		else VectorMA(reach->start, offset, normal, point);
		if (AAS_PointAreaNum(point) != reach->areanum) continue;
		contents = botimport.PointContents(point);
		if (!(contents & CONTENTS_WATER) || (contents & (CONTENTS_LAVA | CONTENTS_SLIME))) continue;
		botimport.Trace(&trace, reach->start, mins, maxs, point, -1,
			CONTENTS_SOLID | CONTENTS_PLAYERCLIP);
		if (trace.startsolid || trace.allsolid || trace.fraction < 1) continue;
		VectorCopy(point, target);
		return 1;
	}
	return 0;
}

int AAS_ActorRoute(int world, vec3_t start, vec3_t goal, vec3_t mins, vec3_t maxs,
	int travelFlags, aas_actorroute_t *route)
{
	int previous = aasworldindex, selected = -1, index, axis, found = 0;
	int extended = travelFlags & AAS_ACTOR_ROUTE_EXTENDED;
	float volume, bestVolume = 0;
	vec3_t delta;
	aas_reachability_t *reach;
	if (!route) return 0;
	Com_Memset(route, 0, extended ? sizeof(*route) : AAS_ACTOR_ROUTE_LEGACY_SIZE);
	travelFlags &= ~AAS_ACTOR_ROUTE_EXTENDED;
	route->world = -1;
	if (!start || !goal || !mins || !maxs || world < -1 || world >= MAX_AAS_WORLDS) return 0;
	for (axis = 0; axis < 3; axis++) {
		if (Q_isnan(start[axis]) || Q_isnan(goal[axis]) || Q_isnan(mins[axis]) ||
			Q_isnan(maxs[axis]) || mins[axis] > maxs[axis] ||
			fabs(start[axis]) > 1048576 || fabs(goal[axis]) > 1048576) return 0;
	}
	for (index = 0; index < MAX_AAS_WORLDS; index++) {
		if (world >= 0 && world != index) continue;
		AAS_SetCurrentWorld(index);
		if (!aasworld.loaded || !aasworld.initialized) continue;
		volume = AAS_ActorHullVolume(mins, maxs);
		if (volume > 0 && (!bestVolume || volume < bestVolume)) {
			bestVolume = volume;
			selected = index;
		}
	}
	if (selected < 0) goto done;
	AAS_SetCurrentWorld(selected);
	route->world = selected;
	if (!travelFlags) travelFlags = TFL_WALK | TFL_CROUCH | TFL_WALKOFFLEDGE | TFL_AIR | TFL_WATER;
	route->startArea = AAS_ActorPointArea(start, mins, maxs, travelFlags);
	route->goalArea = AAS_ActorPointArea(goal, mins, maxs, travelFlags);
	if (!route->startArea || !route->goalArea) goto done;
	if (extended) {
		route->startContents = aasworld.areasettings[route->startArea].contents;
		route->startFlags = aasworld.areasettings[route->startArea].areaflags;
	}
	if ((aasworld.areasettings[route->startArea].areaflags |
		aasworld.areasettings[route->goalArea].areaflags) & AREA_DISABLED) goto done;
	if (route->startArea == route->goalArea) {
		if (!AAS_ActorRoutePresence(route, route->goalArea, mins, maxs, travelFlags)) goto done;
		VectorCopy(goal, route->waypoint);
		VectorCopy(goal, route->reachEnd);
		if (extended) {
			VectorCopy(start, route->reachStart);
			route->endArea = route->goalArea;
			route->endContents = aasworld.areasettings[route->goalArea].contents;
			route->endFlags = aasworld.areasettings[route->goalArea].areaflags;
		}
		route->travelTime = 1;
		found = 1;
		goto done;
	}
	if (!aasworld.areasettings[route->startArea].cluster ||
		!aasworld.areasettings[route->goalArea].cluster) goto done;
	if (!AAS_AreaRouteToGoalArea(route->startArea, start, route->goalArea, travelFlags,
		&route->travelTime, &route->reachability) || route->travelTime <= 0 ||
		route->reachability <= 0 || route->reachability >= aasworld.reachabilitysize) goto done;
	reach = &aasworld.reachability[route->reachability];
	route->travelType = reach->traveltype & TRAVELTYPE_MASK;
	if (route->travelType <= 0 || route->travelType >= MAX_TRAVELTYPES ||
		(aasworld.travelflagfortype[route->travelType] & ~travelFlags)) goto done;
	if (reach->areanum <= 0 || reach->areanum >= aasworld.numareas ||
		!AAS_ActorRoutePresence(route, reach->areanum, mins, maxs, travelFlags)) goto done;
	VectorCopy(reach->start, route->waypoint);
	VectorCopy(reach->end, route->reachEnd);
	if (extended) {
		VectorCopy(reach->start, route->reachStart);
		route->endArea = reach->areanum;
		route->endContents = aasworld.areasettings[reach->areanum].contents;
		route->endFlags = aasworld.areasettings[reach->areanum].areaflags;
		if (route->travelType == TRAVEL_ELEVATOR || route->travelType == TRAVEL_FUNCBOB)
			route->moverModel = reach->facenum & 0x0000ffff;
		if (route->travelType == TRAVEL_SWIM && !AAS_ActorSwimTarget(reach, mins, maxs, route->reachEnd)) goto done;
	}
	VectorSubtract(start, reach->start, delta);
	if (delta[0] * delta[0] + delta[1] * delta[1] <= 144 && fabs(delta[2]) <= 32) {
		VectorCopy(reach->end, route->waypoint);
	}
	found = 1;
done:
	AAS_SetCurrentWorld(previous);
	return found;
}
//===========================================================================
//
// Parameter:			-
// Returns:				-
// Changes Globals:		-
//===========================================================================
void AAS_ProjectPointOntoVector( vec3_t point, vec3_t vStart, vec3_t vEnd, vec3_t vProj )
{
	vec3_t pVec, vec;

	VectorSubtract( point, vStart, pVec );
	VectorSubtract( vEnd, vStart, vec );
	VectorNormalize( vec );
	// project onto the directional vector for this segment
	VectorMA( vStart, DotProduct( pVec, vec ), vec, vProj );
} //end of the function AAS_ProjectPointOntoVector
//===========================================================================
//
// Parameter:				-
// Returns:					-
// Changes Globals:		-
//===========================================================================
int AAS_LoadFiles(const char *mapname)
{
	int errnum;
	char aasfile[MAX_QPATH];

	Q_strncpyz(aasworld.mapname, mapname, sizeof(aasworld.mapname));
	//NOTE: first reset the entity links into the AAS areas and BSP leaves
	// the AAS link heap and BSP link heap are reset after respectively the
	// AAS file and BSP file are loaded
	AAS_ResetEntityLinks();
	// The BSP entity dictionary is shared by all navigation worlds.

	//load the aas file
	Com_sprintf(aasfile, sizeof(aasfile), "maps/%s.aas", mapname);
	errnum = AAS_LoadAASFile(aasfile);
	if (errnum != BLERR_NOERROR)
		return errnum;

	botimport.Print(PRT_MESSAGE, "loaded %s\n", aasfile);
	Q_strncpyz(aasworld.filename, aasfile, sizeof(aasworld.filename));
	return BLERR_NOERROR;
} //end of the function AAS_LoadFiles
//===========================================================================
// called every time a map changes
//
// Parameter:				-
// Returns:					-
// Changes Globals:		-
//===========================================================================
static void AAS_ClearWorld(void)
{
	AAS_ResetEntityLinks();
	AAS_ShutdownAlternativeRouting();
	AAS_FreeRoutingCaches();
	AAS_FreeAASLinkHeap();
	AAS_FreeAASLinkedEntities();
	AAS_DumpAASData();
	AAS_InvalidateEntities();
	aasworld.numframes = 0;
}

static int AAS_LoadWorld(const char *mapname)
{
	int error = AAS_LoadFiles(mapname);
	if (error != BLERR_NOERROR) return error;
	AAS_InitSettings();
	AAS_InitAASLinkHeap();
	AAS_InitAASLinkedEntities();
	if (aasworld.fileversion != AASVERSION_RTCW) AAS_InitReachability();
	AAS_InitAlternativeRouting();
	return BLERR_NOERROR;
}

int AAS_LoadMap(const char *mapname)
{
	int world, error = BLERR_CANNOTOPENAASFILE, firstLoaded = -1;
	char filename[MAX_QPATH], worldname[MAX_QPATH];
	fileHandle_t file;
	if (!mapname) return BLERR_NOERROR;
	for (world = 0; world < MAX_AAS_WORLDS; world++) {
		AAS_SetCurrentWorld(world);
		AAS_ClearWorld();
	}
	AAS_LoadBSPFile();
	AAS_SetCurrentWorld(0);
	// Preserve the Q3 name and format, including maps that do not use RTCW.
	Com_sprintf(filename, sizeof(filename), "maps/%s.aas", mapname);
	file = 0;
	if (botimport.FS_FOpenFile(filename, &file, FS_READ) >= 0 && file) {
		botimport.FS_FCloseFile(file);
		error = AAS_LoadWorld(mapname);
		if (error == BLERR_NOERROR) return error;
		AAS_ClearWorld();
	}
	// RTCW has independently compiled small and large actor navigation hulls.
	for (world = 0; world < MAX_AAS_WORLDS; world++) {
		AAS_SetCurrentWorld(world);
		Com_sprintf(worldname, sizeof(worldname), "%s_b%d", mapname, world);
		Com_sprintf(filename, sizeof(filename), "maps/%s.aas", worldname);
		file = 0;
		if (botimport.FS_FOpenFile(filename, &file, FS_READ) < 0 || !file) continue;
		botimport.FS_FCloseFile(file);
		error = AAS_LoadWorld(worldname);
		if (error == BLERR_NOERROR) {
			if (firstLoaded < 0) firstLoaded = world;
		} else {
			AAS_ClearWorld();
		}
	}
	AAS_SetCurrentWorld(firstLoaded < 0 ? 0 : firstLoaded);
	return firstLoaded < 0 ? error : BLERR_NOERROR;
} //end of the function AAS_LoadMap
//===========================================================================
// called when the library is first loaded
//
// Parameter:				-
// Returns:					-
// Changes Globals:		-
//===========================================================================
int AAS_Setup(void)
{
	int world;
	saveroutingcache = LibVar("saveroutingcache", "0");
	for (world = 0; world < MAX_AAS_WORLDS; world++) {
		AAS_SetCurrentWorld(world);
		aasworld.maxclients = (int)LibVarValue("maxclients", "128");
		aasworld.maxentities = (int)LibVarValue("maxentities", "1024");
		if (aasworld.entities) FreeMemory(aasworld.entities);
		aasworld.entities = (aas_entity_t *)GetClearedHunkMemory(aasworld.maxentities * sizeof(aas_entity_t));
		AAS_InvalidateEntities();
		aasworld.numframes = 0;
	}
	AAS_SetCurrentWorld(0);
	return BLERR_NOERROR;
} //end of the function AAS_Setup
//===========================================================================
//
// Parameter:				-
// Returns:					-
// Changes Globals:		-
//===========================================================================
void AAS_Shutdown(void)
{
	int world;
	for (world = 0; world < MAX_AAS_WORLDS; world++) {
		AAS_SetCurrentWorld(world);
		AAS_ClearWorld();
		if (aasworld.entities) FreeMemory(aasworld.entities);
		Com_Memset(&aasworld, 0, sizeof(aas_t));
	}
	AAS_DumpBSPData();
	AAS_SetCurrentWorld(0);
	botimport.Print(PRT_MESSAGE, "AAS shutdown.\n");
} //end of the function AAS_Shutdown
