/*
===========================================================================
Copyright (C) 1999-2010 id Software LLC, a ZeniMax Media company.

bg_mg42.h -- RTCW mounted misc_mg42 geometry and timing shared by the
server gun entity (g_mg42.c), the AI gunner brain (g_rtcw_ai.c) and the
client view / muzzle effects (cg_mg42.c). Values follow iortcw g_misc.c
mg42_spawn / mg42_muzzleflash / clamp_playerbehindgun and cg_view.c.
===========================================================================
*/
#ifndef BG_MG42_H
#define BG_MG42_H

#define MG42_GUN_Z_OFFSET		24.0f	// gun pivot above the misc_mg42 spawn origin
#define MG42_BASE_Z_OFFSET		-24.0f	// tripod base below the spawn origin
#define MG42_MUZZLE_FORWARD		40.0f	// muzzle / bullet origin ahead of the pivot
#define MG42_GUNNER_BACK		36.0f	// gunner stands this far behind the pivot
#define MG42_VIEW_BACK			34.0f	// first-person eye distance behind the pivot
#define MG42_FIRE_INTERVAL		100		// 10 rounds per second
#define MG42_FRAME_DESTROYED	2		// mg42a model frame for a wrecked gun

#endif // BG_MG42_H
