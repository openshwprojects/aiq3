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
// bg_misc.c -- both games misc functions, all completely stateless

#include "../qcommon/q_shared.h"
#include "bg_public.h"

const ammotable_t ammoTable[MAX_WEAPONS] = {
	// maxammo, uses, maxclip, reloadTime, fireDelayTime, nextShotTime, maxHeat, coolRate, mod
	{   0,   0,   0,    0,   0,    0,    0,   0, 0 },              // 0  WP_NONE
	{ 999,   0,   0,    0,   0,  400,    0,   0, MOD_GAUNTLET },   // 1  WP_GAUNTLET
	{ 200,   1,   0,    0,   0,  100,    0,   0, MOD_MACHINEGUN }, // 2  WP_MACHINEGUN
	{ 200,   1,   0,    0,   0, 1000,    0,   0, MOD_SHOTGUN },    // 3  WP_SHOTGUN
	{ 200,   1,   0,    0,   0,  800,    0,   0, MOD_GRENADE },    // 4  WP_GRENADE_LAUNCHER
	{ 200,   1,   0,    0,   0,  800,    0,   0, MOD_ROCKET },     // 5  WP_ROCKET_LAUNCHER
	{ 200,   1,   0,    0,   0,   50,    0,   0, MOD_LIGHTNING },  // 6  WP_LIGHTNING
	{ 200,   1,   0,    0,   0, 1500,    0,   0, MOD_RAILGUN },    // 7  WP_RAILGUN
	{ 200,   1,   0,    0,   0,  100,    0,   0, MOD_PLASMA },     // 8  WP_PLASMAGUN
	{ 200,   1,   0,    0,   0,  200,    0,   0, MOD_BFG },        // 9  WP_BFG
	{ 999,   0,   0,    0,   0,  400,    0,   0, MOD_GRAPPLE },    // 10 WP_GRAPPLING_HOOK
	{ 200,   1,   0,    0,   0, 1000,    0,   0, 0 },              // 11 (MISSIONPACK WP_NAILGUN)
	{ 200,   1,   0,    0,   0,  800,    0,   0, 0 },              // 12 (MISSIONPACK WP_PROX_LAUNCHER)
	{ 200,   1,   0,    0,   0,   30,    0,   0, 0 },              // 13 (MISSIONPACK WP_CHAINGUN)
	{   0,   0,   0,    0,   0,    0,    0,   0, 0 },              // 14 reserved
	{   0,   0,   0,    0,   0,    0,    0,   0, 0 },              // 15 reserved

	// Return to Castle Wolfenstein weapons (16..36)
	{  999,  0, 999,    0,  50,  200,    0,   0, MOD_GAUNTLET },   // 16 WP_RTCW_KNIFE
	{  300,  1,   8, 1500, 100,  400,    0,   0, MOD_MACHINEGUN }, // 17 WP_LUGER
	{  300,  1,   8, 1500, 100,  400,    0,   0, MOD_MACHINEGUN }, // 18 WP_SILENCER
	{  300,  1,   8, 1500, 100,  400,    0,   0, MOD_MACHINEGUN }, // 19 WP_COLT
	{  300,  1,   8, 2700, 100,  200,    0,   0, MOD_MACHINEGUN }, // 20 WP_AKIMBO
	{  300,  1,  32, 2600, 100,  100,    0,   0, MOD_MACHINEGUN }, // 21 WP_MP40
	{  300,  1,  30, 2400, 100,  120,    0,   0, MOD_MACHINEGUN }, // 22 WP_THOMPSON
	{  300,  1,  32, 3100, 100,  110,  700, 300, MOD_MACHINEGUN }, // 23 WP_STEN
	{  200,  1,  10, 2500, 100, 1200,    0,   0, MOD_RAILGUN },    // 24 WP_MAUSER
	{  200,  1,  10, 3000,   0, 1700,    0,   0, MOD_RAILGUN },    // 25 WP_SNIPERRIFLE
	{   10,  1,   5, 2500, 100, 1200,    0,   0, MOD_RAILGUN },    // 26 WP_GARAND
	{   10,  1,   5, 3000,   0, 1200,    0,   0, MOD_RAILGUN },    // 27 WP_SNOOPERSCOPE
	{  200,  1,  20, 2000, 100,  200,    0,   0, MOD_RAILGUN },    // 28 WP_FG42
	{  200,  1,  20, 2000, 100,  200,    0,   0, MOD_RAILGUN },    // 29 WP_FG42SCOPE
	{    5,  1,   1, 1000,  50, 2000,    0,   0, MOD_ROCKET },     // 30 WP_PANZERFAUST
	{ 1000,  1, 500, 3000, 750,   45, 5000, 200, MOD_VENOM },      // 31 WP_VENOM
	{  150,  1, 150, 1000, 100,   50,    0,   0, MOD_FLAMETHROWER }, // 32 WP_FLAMETHROWER
	{  300,  1, 300, 1000, 100,  150,    0,   0, MOD_TESLA },        // 33 WP_TESLA
	{   15,  1,  15, 1000, 250, 1600,    0,   0, MOD_GRENADE },    // 34 WP_RTCW_GRENADE
	{   15,  1,  15, 1000, 250, 1600,    0,   0, MOD_GRENADE },    // 35 WP_RTCW_PINEAPPLE
	{   10,  1,  10, 1000, 250, 1600,    0,   0, MOD_DYNAMITE }    // 36 WP_RTCW_DYNAMITE
};

const int weapAlts[MAX_WEAPONS] = {
	WP_NONE, WP_NONE, WP_NONE, WP_NONE, WP_NONE, WP_NONE, WP_NONE, WP_NONE,
	WP_NONE, WP_NONE, WP_NONE, WP_NONE, WP_NONE, WP_NONE, WP_NONE, WP_NONE,
	WP_NONE,         // 16 WP_RTCW_KNIFE
	WP_SILENCER,     // 17 WP_LUGER
	WP_LUGER,        // 18 WP_SILENCER
	WP_AKIMBO,       // 19 WP_COLT
	WP_COLT,         // 20 WP_AKIMBO
	WP_NONE,         // 21 WP_MP40
	WP_NONE,         // 22 WP_THOMPSON
	WP_NONE,         // 23 WP_STEN
	WP_SNIPERRIFLE,  // 24 WP_MAUSER
	WP_MAUSER,       // 25 WP_SNIPERRIFLE
	WP_SNOOPERSCOPE, // 26 WP_GARAND
	WP_GARAND,       // 27 WP_SNOOPERSCOPE
	WP_FG42SCOPE,    // 28 WP_FG42
	WP_FG42,         // 29 WP_FG42SCOPE
	WP_NONE,         // 30 WP_PANZERFAUST
	WP_NONE,         // 31 WP_VENOM
	WP_NONE,         // 32 WP_FLAMETHROWER
	WP_NONE,         // 33 WP_TESLA
	WP_NONE,         // 34 WP_RTCW_GRENADE
	WP_NONE,         // 35 WP_RTCW_PINEAPPLE
	WP_NONE          // 36 WP_RTCW_DYNAMITE
};

/*QUAKED item_***** ( 0 0 0 ) (-16 -16 -16) (16 16 16) suspended
DO NOT USE THIS CLASS, IT JUST HOLDS GENERAL INFORMATION.
The suspended flag will allow items to hang in the air, otherwise they are dropped to the next surface.

If an item is the target of another entity, it will not spawn in until fired.

An item fires all of its targets when it is picked up.  If the toucher can't carry it, the targets won't be fired.

"notfree" if set to 1, don't spawn in free for all games
"notteam" if set to 1, don't spawn in team games
"notsingle" if set to 1, don't spawn in single player games
"wait"	override the default wait before respawning.  -1 = never respawn automatically, which can be used with targeted spawning.
"random" random number of plus or minus seconds varied from the respawn time
"count" override quantity or duration on most items.
*/

gitem_t	bg_itemlist[] = 
{
	{
		NULL,
		NULL,
		{ NULL,
		NULL,
		NULL, NULL} ,
/* icon */		NULL,
/* pickup */	NULL,
		0,
		0,
		0,
/* precache */ "",
/* sounds */ ""
	},	// leave index 0 alone

	//
	// ARMOR
	//

/*QUAKED item_armor_shard (.3 .3 1) (-16 -16 -16) (16 16 16) suspended
*/
	{
		"item_armor_shard", 
		"sound/misc/ar1_pkup.wav",
		{ "models/powerups/armor/shard.md3", 
		"models/powerups/armor/shard_sphere.md3",
		NULL, NULL} ,
/* icon */		"icons/iconr_shard",
/* pickup */	"Armor Shard",
		5,
		IT_ARMOR,
		0,
/* precache */ "",
/* sounds */ ""
	},

/*QUAKED item_armor_combat (.3 .3 1) (-16 -16 -16) (16 16 16) suspended
*/
	{
		"item_armor_combat", 
		"sound/misc/ar2_pkup.wav",
        { "models/powerups/armor/armor_yel.md3",
		NULL, NULL, NULL},
/* icon */		"icons/iconr_yellow",
/* pickup */	"Armor",
		50,
		IT_ARMOR,
		0,
/* precache */ "",
/* sounds */ ""
	},

/*QUAKED item_armor_body (.3 .3 1) (-16 -16 -16) (16 16 16) suspended
*/
	{
		"item_armor_body", 
		"sound/misc/ar2_pkup.wav",
        { "models/powerups/armor/armor_red.md3",
		NULL, NULL, NULL},
/* icon */		"icons/iconr_red",
/* pickup */	"Heavy Armor",
		100,
		IT_ARMOR,
		0,
/* precache */ "",
/* sounds */ ""
	},

	//
	// health
	//
/*QUAKED item_health_small (.3 .3 1) (-16 -16 -16) (16 16 16) suspended
*/
	{
		"item_health_small",
		"sound/items/s_health.wav",
        { "models/powerups/health/small_cross.md3", 
		"models/powerups/health/small_sphere.md3", 
		NULL, NULL },
/* icon */		"icons/iconh_green",
/* pickup */	"5 Health",
		5,
		IT_HEALTH,
		0,
/* precache */ "",
/* sounds */ ""
	},

/*QUAKED item_health (.3 .3 1) (-16 -16 -16) (16 16 16) suspended
*/
	{
		"item_health",
		"sound/items/n_health.wav",
        { "models/powerups/health/medium_cross.md3", 
		"models/powerups/health/medium_sphere.md3", 
		NULL, NULL },
/* icon */		"icons/iconh_yellow",
/* pickup */	"25 Health",
		25,
		IT_HEALTH,
		0,
/* precache */ "",
/* sounds */ ""
	},

/*QUAKED item_health_large (.3 .3 1) (-16 -16 -16) (16 16 16) suspended
*/
	{
		"item_health_large",
		"sound/items/l_health.wav",
        { "models/powerups/health/large_cross.md3", 
		"models/powerups/health/large_sphere.md3", 
		NULL, NULL },
/* icon */		"icons/iconh_red",
/* pickup */	"50 Health",
		50,
		IT_HEALTH,
		0,
/* precache */ "",
/* sounds */ ""
	},

/*QUAKED item_health_mega (.3 .3 1) (-16 -16 -16) (16 16 16) suspended
*/
	{
		"item_health_mega",
		"sound/items/m_health.wav",
        { "models/powerups/health/mega_cross.md3", 
		"models/powerups/health/mega_sphere.md3", 
		NULL, NULL },
/* icon */		"icons/iconh_mega",
/* pickup */	"Mega Health",
		100,
		IT_HEALTH,
		0,
/* precache */ "",
/* sounds */ ""
	},


	//
	// WEAPONS 
	//

/*QUAKED weapon_gauntlet (.3 .3 1) (-16 -16 -16) (16 16 16) suspended
*/
	{
		"weapon_gauntlet", 
		"sound/misc/w_pkup.wav",
        { "models/weapons2/gauntlet/gauntlet.md3",
		NULL, NULL, NULL},
/* icon */		"icons/iconw_gauntlet",
/* pickup */	"Gauntlet",
		0,
		IT_WEAPON,
		WP_GAUNTLET,
/* precache */ "",
/* sounds */ ""
	},

/*QUAKED weapon_shotgun (.3 .3 1) (-16 -16 -16) (16 16 16) suspended
*/
	{
		"weapon_shotgun", 
		"sound/misc/w_pkup.wav",
        { "models/weapons2/shotgun/shotgun.md3", 
		NULL, NULL, NULL},
/* icon */		"icons/iconw_shotgun",
/* pickup */	"Shotgun",
		10,
		IT_WEAPON,
		WP_SHOTGUN,
/* precache */ "",
/* sounds */ ""
	},

/*QUAKED weapon_machinegun (.3 .3 1) (-16 -16 -16) (16 16 16) suspended
*/
	{
		"weapon_machinegun", 
		"sound/misc/w_pkup.wav",
        { "models/weapons2/machinegun/machinegun.md3", 
		NULL, NULL, NULL},
/* icon */		"icons/iconw_machinegun",
/* pickup */	"Machinegun",
		40,
		IT_WEAPON,
		WP_MACHINEGUN,
/* precache */ "",
/* sounds */ ""
	},

/*QUAKED weapon_grenadelauncher (.3 .3 1) (-16 -16 -16) (16 16 16) suspended
*/
	{
		"weapon_grenadelauncher",
		"sound/misc/w_pkup.wav",
        { "models/weapons2/grenadel/grenadel.md3", 
		NULL, NULL, NULL},
/* icon */		"icons/iconw_grenade",
/* pickup */	"Grenade Launcher",
		10,
		IT_WEAPON,
		WP_GRENADE_LAUNCHER,
/* precache */ "",
/* sounds */ "sound/weapons/grenade/hgrenb1a.wav sound/weapons/grenade/hgrenb2a.wav"
	},

/*QUAKED weapon_rocketlauncher (.3 .3 1) (-16 -16 -16) (16 16 16) suspended
*/
	{
		"weapon_rocketlauncher",
		"sound/misc/w_pkup.wav",
        { "models/weapons2/rocketl/rocketl.md3", 
		NULL, NULL, NULL},
/* icon */		"icons/iconw_rocket",
/* pickup */	"Rocket Launcher",
		10,
		IT_WEAPON,
		WP_ROCKET_LAUNCHER,
/* precache */ "",
/* sounds */ ""
	},

/*QUAKED weapon_lightning (.3 .3 1) (-16 -16 -16) (16 16 16) suspended
*/
	{
		"weapon_lightning", 
		"sound/misc/w_pkup.wav",
        { "models/weapons2/lightning/lightning.md3", 
		NULL, NULL, NULL},
/* icon */		"icons/iconw_lightning",
/* pickup */	"Lightning Gun",
		100,
		IT_WEAPON,
		WP_LIGHTNING,
/* precache */ "",
/* sounds */ ""
	},

/*QUAKED weapon_railgun (.3 .3 1) (-16 -16 -16) (16 16 16) suspended
*/
	{
		"weapon_railgun", 
		"sound/misc/w_pkup.wav",
        { "models/weapons2/railgun/railgun.md3", 
		NULL, NULL, NULL},
/* icon */		"icons/iconw_railgun",
/* pickup */	"Railgun",
		10,
		IT_WEAPON,
		WP_RAILGUN,
/* precache */ "",
/* sounds */ ""
	},

/*QUAKED weapon_plasmagun (.3 .3 1) (-16 -16 -16) (16 16 16) suspended
*/
	{
		"weapon_plasmagun", 
		"sound/misc/w_pkup.wav",
        { "models/weapons2/plasma/plasma.md3", 
		NULL, NULL, NULL},
/* icon */		"icons/iconw_plasma",
/* pickup */	"Plasma Gun",
		50,
		IT_WEAPON,
		WP_PLASMAGUN,
/* precache */ "",
/* sounds */ ""
	},

/*QUAKED weapon_bfg (.3 .3 1) (-16 -16 -16) (16 16 16) suspended
*/
	{
		"weapon_bfg",
		"sound/misc/w_pkup.wav",
        { "models/weapons2/bfg/bfg.md3", 
		NULL, NULL, NULL},
/* icon */		"icons/iconw_bfg",
/* pickup */	"BFG10K",
		20,
		IT_WEAPON,
		WP_BFG,
/* precache */ "",
/* sounds */ ""
	},

/*QUAKED weapon_grapplinghook (.3 .3 1) (-16 -16 -16) (16 16 16) suspended
*/
	{
		"weapon_grapplinghook",
		"sound/misc/w_pkup.wav",
        { "models/weapons2/grapple/grapple.md3", 
		NULL, NULL, NULL},
/* icon */		"icons/iconw_grapple",
/* pickup */	"Grappling Hook",
		0,
		IT_WEAPON,
		WP_GRAPPLING_HOOK,
/* precache */ "",
/* sounds */ ""
	},

	//
	// AMMO ITEMS
	//

/*QUAKED ammo_shells (.3 .3 1) (-16 -16 -16) (16 16 16) suspended
*/
	{
		"ammo_shells",
		"sound/misc/am_pkup.wav",
        { "models/powerups/ammo/shotgunam.md3", 
		NULL, NULL, NULL},
/* icon */		"icons/icona_shotgun",
/* pickup */	"Shells",
		10,
		IT_AMMO,
		WP_SHOTGUN,
/* precache */ "",
/* sounds */ ""
	},

/*QUAKED ammo_bullets (.3 .3 1) (-16 -16 -16) (16 16 16) suspended
*/
	{
		"ammo_bullets",
		"sound/misc/am_pkup.wav",
        { "models/powerups/ammo/machinegunam.md3", 
		NULL, NULL, NULL},
/* icon */		"icons/icona_machinegun",
/* pickup */	"Bullets",
		50,
		IT_AMMO,
		WP_MACHINEGUN,
/* precache */ "",
/* sounds */ ""
	},

/*QUAKED ammo_grenades (.3 .3 1) (-16 -16 -16) (16 16 16) suspended
*/
	{
		"ammo_grenades",
		"sound/misc/am_pkup.wav",
        { "models/powerups/ammo/grenadeam.md3", 
		NULL, NULL, NULL},
/* icon */		"icons/icona_grenade",
/* pickup */	"Grenades",
		5,
		IT_AMMO,
		WP_GRENADE_LAUNCHER,
/* precache */ "",
/* sounds */ ""
	},

/*QUAKED ammo_cells (.3 .3 1) (-16 -16 -16) (16 16 16) suspended
*/
	{
		"ammo_cells",
		"sound/misc/am_pkup.wav",
        { "models/powerups/ammo/plasmaam.md3", 
		NULL, NULL, NULL},
/* icon */		"icons/icona_plasma",
/* pickup */	"Cells",
		30,
		IT_AMMO,
		WP_PLASMAGUN,
/* precache */ "",
/* sounds */ ""
	},

/*QUAKED ammo_lightning (.3 .3 1) (-16 -16 -16) (16 16 16) suspended
*/
	{
		"ammo_lightning",
		"sound/misc/am_pkup.wav",
        { "models/powerups/ammo/lightningam.md3", 
		NULL, NULL, NULL},
/* icon */		"icons/icona_lightning",
/* pickup */	"Lightning",
		60,
		IT_AMMO,
		WP_LIGHTNING,
/* precache */ "",
/* sounds */ ""
	},

/*QUAKED ammo_rockets (.3 .3 1) (-16 -16 -16) (16 16 16) suspended
*/
	{
		"ammo_rockets",
		"sound/misc/am_pkup.wav",
        { "models/powerups/ammo/rocketam.md3", 
		NULL, NULL, NULL},
/* icon */		"icons/icona_rocket",
/* pickup */	"Rockets",
		5,
		IT_AMMO,
		WP_ROCKET_LAUNCHER,
/* precache */ "",
/* sounds */ ""
	},

/*QUAKED ammo_slugs (.3 .3 1) (-16 -16 -16) (16 16 16) suspended
*/
	{
		"ammo_slugs",
		"sound/misc/am_pkup.wav",
        { "models/powerups/ammo/railgunam.md3", 
		NULL, NULL, NULL},
/* icon */		"icons/icona_railgun",
/* pickup */	"Slugs",
		10,
		IT_AMMO,
		WP_RAILGUN,
/* precache */ "",
/* sounds */ ""
	},

/*QUAKED ammo_bfg (.3 .3 1) (-16 -16 -16) (16 16 16) suspended
*/
	{
		"ammo_bfg",
		"sound/misc/am_pkup.wav",
        { "models/powerups/ammo/bfgam.md3", 
		NULL, NULL, NULL},
/* icon */		"icons/icona_bfg",
/* pickup */	"Bfg Ammo",
		15,
		IT_AMMO,
		WP_BFG,
/* precache */ "",
/* sounds */ ""
	},

	//
	// HOLDABLE ITEMS
	//
/*QUAKED holdable_teleporter (.3 .3 1) (-16 -16 -16) (16 16 16) suspended
*/
	{
		"holdable_teleporter", 
		"sound/items/holdable.wav",
        { "models/powerups/holdable/teleporter.md3", 
		NULL, NULL, NULL},
/* icon */		"icons/teleporter",
/* pickup */	"Personal Teleporter",
		60,
		IT_HOLDABLE,
		HI_TELEPORTER,
/* precache */ "",
/* sounds */ ""
	},
/*QUAKED holdable_medkit (.3 .3 1) (-16 -16 -16) (16 16 16) suspended
*/
	{
		"holdable_medkit", 
		"sound/items/holdable.wav",
        { 
		"models/powerups/holdable/medkit.md3", 
		"models/powerups/holdable/medkit_sphere.md3",
		NULL, NULL},
/* icon */		"icons/medkit",
/* pickup */	"Medkit",
		60,
		IT_HOLDABLE,
		HI_MEDKIT,
/* precache */ "",
/* sounds */ "sound/items/use_medkit.wav"
	},

	//
	// POWERUP ITEMS
	//
/*QUAKED item_quad (.3 .3 1) (-16 -16 -16) (16 16 16) suspended
*/
	{
		"item_quad", 
		"sound/items/quaddamage.wav",
        { "models/powerups/instant/quad.md3", 
        "models/powerups/instant/quad_ring.md3",
		NULL, NULL },
/* icon */		"icons/quad",
/* pickup */	"Quad Damage",
		30,
		IT_POWERUP,
		PW_QUAD,
/* precache */ "",
/* sounds */ "sound/items/damage2.wav sound/items/damage3.wav"
	},

/*QUAKED item_enviro (.3 .3 1) (-16 -16 -16) (16 16 16) suspended
*/
	{
		"item_enviro",
		"sound/items/protect.wav",
        { "models/powerups/instant/enviro.md3", 
		"models/powerups/instant/enviro_ring.md3", 
		NULL, NULL },
/* icon */		"icons/envirosuit",
/* pickup */	"Battle Suit",
		30,
		IT_POWERUP,
		PW_BATTLESUIT,
/* precache */ "",
/* sounds */ "sound/items/airout.wav sound/items/protect3.wav"
	},

/*QUAKED item_haste (.3 .3 1) (-16 -16 -16) (16 16 16) suspended
*/
	{
		"item_haste",
		"sound/items/haste.wav",
        { "models/powerups/instant/haste.md3", 
		"models/powerups/instant/haste_ring.md3", 
		NULL, NULL },
/* icon */		"icons/haste",
/* pickup */	"Speed",
		30,
		IT_POWERUP,
		PW_HASTE,
/* precache */ "",
/* sounds */ ""
	},

/*QUAKED item_invis (.3 .3 1) (-16 -16 -16) (16 16 16) suspended
*/
	{
		"item_invis",
		"sound/items/invisibility.wav",
        { "models/powerups/instant/invis.md3", 
		"models/powerups/instant/invis_ring.md3", 
		NULL, NULL },
/* icon */		"icons/invis",
/* pickup */	"Invisibility",
		30,
		IT_POWERUP,
		PW_INVIS,
/* precache */ "",
/* sounds */ ""
	},

/*QUAKED item_regen (.3 .3 1) (-16 -16 -16) (16 16 16) suspended
*/
	{
		"item_regen",
		"sound/items/regeneration.wav",
        { "models/powerups/instant/regen.md3", 
		"models/powerups/instant/regen_ring.md3", 
		NULL, NULL },
/* icon */		"icons/regen",
/* pickup */	"Regeneration",
		30,
		IT_POWERUP,
		PW_REGEN,
/* precache */ "",
/* sounds */ "sound/items/regen.wav"
	},

/*QUAKED item_flight (.3 .3 1) (-16 -16 -16) (16 16 16) suspended
*/
	{
		"item_flight",
		"sound/items/flight.wav",
        { "models/powerups/instant/flight.md3", 
		"models/powerups/instant/flight_ring.md3", 
		NULL, NULL },
/* icon */		"icons/flight",
/* pickup */	"Flight",
		60,
		IT_POWERUP,
		PW_FLIGHT,
/* precache */ "",
/* sounds */ "sound/items/flight.wav"
	},

/*QUAKED team_CTF_redflag (1 0 0) (-16 -16 -16) (16 16 16)
Only in CTF games
*/
	{
		"team_CTF_redflag",
		NULL,
        { "models/flags/r_flag.md3",
		NULL, NULL, NULL },
/* icon */		"icons/iconf_red1",
/* pickup */	"Red Flag",
		0,
		IT_TEAM,
		PW_REDFLAG,
/* precache */ "",
/* sounds */ ""
	},

/*QUAKED team_CTF_blueflag (0 0 1) (-16 -16 -16) (16 16 16)
Only in CTF games
*/
	{
		"team_CTF_blueflag",
		NULL,
        { "models/flags/b_flag.md3",
		NULL, NULL, NULL },
/* icon */		"icons/iconf_blu1",
/* pickup */	"Blue Flag",
		0,
		IT_TEAM,
		PW_BLUEFLAG,
/* precache */ "",
/* sounds */ ""
	},

#ifdef MISSIONPACK
/*QUAKED holdable_kamikaze (.3 .3 1) (-16 -16 -16) (16 16 16) suspended
*/
	{
		"holdable_kamikaze", 
		"sound/items/holdable.wav",
        { "models/powerups/kamikazi.md3", 
		NULL, NULL, NULL},
/* icon */		"icons/kamikaze",
/* pickup */	"Kamikaze",
		60,
		IT_HOLDABLE,
		HI_KAMIKAZE,
/* precache */ "",
/* sounds */ "sound/items/kamikazerespawn.wav"
	},

/*QUAKED holdable_portal (.3 .3 1) (-16 -16 -16) (16 16 16) suspended
*/
	{
		"holdable_portal", 
		"sound/items/holdable.wav",
        { "models/powerups/holdable/porter.md3",
		NULL, NULL, NULL},
/* icon */		"icons/portal",
/* pickup */	"Portal",
		60,
		IT_HOLDABLE,
		HI_PORTAL,
/* precache */ "",
/* sounds */ ""
	},

/*QUAKED holdable_invulnerability (.3 .3 1) (-16 -16 -16) (16 16 16) suspended
*/
	{
		"holdable_invulnerability", 
		"sound/items/holdable.wav",
        { "models/powerups/holdable/invulnerability.md3", 
		NULL, NULL, NULL},
/* icon */		"icons/invulnerability",
/* pickup */	"Invulnerability",
		60,
		IT_HOLDABLE,
		HI_INVULNERABILITY,
/* precache */ "",
/* sounds */ ""
	},

/*QUAKED ammo_nails (.3 .3 1) (-16 -16 -16) (16 16 16) suspended
*/
	{
		"ammo_nails",
		"sound/misc/am_pkup.wav",
        { "models/powerups/ammo/nailgunam.md3", 
		NULL, NULL, NULL},
/* icon */		"icons/icona_nailgun",
/* pickup */	"Nails",
		20,
		IT_AMMO,
		WP_NAILGUN,
/* precache */ "",
/* sounds */ ""
	},

/*QUAKED ammo_mines (.3 .3 1) (-16 -16 -16) (16 16 16) suspended
*/
	{
		"ammo_mines",
		"sound/misc/am_pkup.wav",
        { "models/powerups/ammo/proxmineam.md3", 
		NULL, NULL, NULL},
/* icon */		"icons/icona_proxlauncher",
/* pickup */	"Proximity Mines",
		10,
		IT_AMMO,
		WP_PROX_LAUNCHER,
/* precache */ "",
/* sounds */ ""
	},

/*QUAKED ammo_belt (.3 .3 1) (-16 -16 -16) (16 16 16) suspended
*/
	{
		"ammo_belt",
		"sound/misc/am_pkup.wav",
        { "models/powerups/ammo/chaingunam.md3", 
		NULL, NULL, NULL},
/* icon */		"icons/icona_chaingun",
/* pickup */	"Chaingun Belt",
		100,
		IT_AMMO,
		WP_CHAINGUN,
/* precache */ "",
/* sounds */ ""
	},

	//
	// PERSISTANT POWERUP ITEMS
	//
/*QUAKED item_scout (.3 .3 1) (-16 -16 -16) (16 16 16) suspended redTeam blueTeam
*/
	{
		"item_scout",
		"sound/items/scout.wav",
        { "models/powerups/scout.md3", 
		NULL, NULL, NULL },
/* icon */		"icons/scout",
/* pickup */	"Scout",
		30,
		IT_PERSISTANT_POWERUP,
		PW_SCOUT,
/* precache */ "",
/* sounds */ ""
	},

/*QUAKED item_guard (.3 .3 1) (-16 -16 -16) (16 16 16) suspended redTeam blueTeam
*/
	{
		"item_guard",
		"sound/items/guard.wav",
        { "models/powerups/guard.md3", 
		NULL, NULL, NULL },
/* icon */		"icons/guard",
/* pickup */	"Guard",
		30,
		IT_PERSISTANT_POWERUP,
		PW_GUARD,
/* precache */ "",
/* sounds */ ""
	},

/*QUAKED item_doubler (.3 .3 1) (-16 -16 -16) (16 16 16) suspended redTeam blueTeam
*/
	{
		"item_doubler",
		"sound/items/doubler.wav",
        { "models/powerups/doubler.md3", 
		NULL, NULL, NULL },
/* icon */		"icons/doubler",
/* pickup */	"Doubler",
		30,
		IT_PERSISTANT_POWERUP,
		PW_DOUBLER,
/* precache */ "",
/* sounds */ ""
	},

/*QUAKED item_doubler (.3 .3 1) (-16 -16 -16) (16 16 16) suspended redTeam blueTeam
*/
	{
		"item_ammoregen",
		"sound/items/ammoregen.wav",
        { "models/powerups/ammo.md3",
		NULL, NULL, NULL },
/* icon */		"icons/ammo_regen",
/* pickup */	"Ammo Regen",
		30,
		IT_PERSISTANT_POWERUP,
		PW_AMMOREGEN,
/* precache */ "",
/* sounds */ ""
	},

	/*QUAKED team_CTF_neutralflag (0 0 1) (-16 -16 -16) (16 16 16)
Only in One Flag CTF games
*/
	{
		"team_CTF_neutralflag",
		NULL,
        { "models/flags/n_flag.md3",
		NULL, NULL, NULL },
/* icon */		"icons/iconf_neutral1",
/* pickup */	"Neutral Flag",
		0,
		IT_TEAM,
		PW_NEUTRALFLAG,
/* precache */ "",
/* sounds */ ""
	},

	{
		"item_redcube",
		"sound/misc/am_pkup.wav",
        { "models/powerups/orb/r_orb.md3",
		NULL, NULL, NULL },
/* icon */		"icons/iconh_rorb",
/* pickup */	"Red Cube",
		0,
		IT_TEAM,
		0,
/* precache */ "",
/* sounds */ ""
	},

	{
		"item_bluecube",
		"sound/misc/am_pkup.wav",
        { "models/powerups/orb/b_orb.md3",
		NULL, NULL, NULL },
/* icon */		"icons/iconh_borb",
/* pickup */	"Blue Cube",
		0,
		IT_TEAM,
		0,
/* precache */ "",
/* sounds */ ""
	},
/*QUAKED weapon_nailgun (.3 .3 1) (-16 -16 -16) (16 16 16) suspended
*/
	{
		"weapon_nailgun", 
		"sound/misc/w_pkup.wav",
        { "models/weapons/nailgun/nailgun.md3", 
		NULL, NULL, NULL},
/* icon */		"icons/iconw_nailgun",
/* pickup */	"Nailgun",
		10,
		IT_WEAPON,
		WP_NAILGUN,
/* precache */ "",
/* sounds */ ""
	},

/*QUAKED weapon_prox_launcher (.3 .3 1) (-16 -16 -16) (16 16 16) suspended
*/
	{
		"weapon_prox_launcher", 
		"sound/misc/w_pkup.wav",
        { "models/weapons/proxmine/proxmine.md3", 
		NULL, NULL, NULL},
/* icon */		"icons/iconw_proxlauncher",
/* pickup */	"Prox Launcher",
		5,
		IT_WEAPON,
		WP_PROX_LAUNCHER,
/* precache */ "",
/* sounds */ "sound/weapons/proxmine/wstbtick.wav "
			"sound/weapons/proxmine/wstbactv.wav "
			"sound/weapons/proxmine/wstbimpl.wav "
			"sound/weapons/proxmine/wstbimpm.wav "
			"sound/weapons/proxmine/wstbimpd.wav "
			"sound/weapons/proxmine/wstbactv.wav"
	},

/*QUAKED weapon_chaingun (.3 .3 1) (-16 -16 -16) (16 16 16) suspended
*/
	{
		"weapon_chaingun", 
		"sound/misc/w_pkup.wav",
        { "models/weapons/vulcan/vulcan.md3", 
		NULL, NULL, NULL},
/* icon */		"icons/iconw_chaingun",
/* pickup */	"Chaingun",
		80,
		IT_WEAPON,
		WP_CHAINGUN,
/* precache */ "",
/* sounds */ "sound/weapons/vulcan/wvulwind.wav"
	},
#endif

	// =========================================================================
	// Return to Castle Wolfenstein Weapons & Ammo (appended after Q3 items so
	// all Quake III Arena & Team Arena item indices remain 100% unchanged)
	// =========================================================================

	{
		"weapon_mp40",
		"sound/misc/w_pkup.wav",
		{ "models/weapons2/mp40/mp40.md3",
		  "models/weapons2/mp40/v_mp40.md3",
		  "models/weapons2/mp40/pu_mp40.md3",
		  NULL },
		"icons/iconw_mp40_1",
		"MP40",
		32,
		IT_WEAPON,
		WP_MP40,
		"",
		"sound/weapons/mp40/mp40f1.wav"
	},
	{
		"ammo_9mm_small",
		"sound/misc/am_pkup.wav",
		{ "models/powerups/ammo/am9mm_s.md3", NULL, NULL, NULL },
		"icons/iconw_luger_1",
		"9mm Rounds",
		16,
		IT_AMMO,
		WP_LUGER,
		"",
		""
	},
	{
		"ammo_9mm",
		"sound/misc/am_pkup.wav",
		{ "models/powerups/ammo/am9mm_m.md3", NULL, NULL, NULL },
		"icons/iconw_luger_1",
		"9mm",
		32,
		IT_AMMO,
		WP_LUGER,
		"",
		""
	},
	{
		"ammo_9mm_large",
		"sound/misc/am_pkup.wav",
		{ "models/powerups/ammo/am9mm_l.md3", NULL, NULL, NULL },
		"icons/iconw_luger_1",
		"9mm Box",
		64,
		IT_AMMO,
		WP_LUGER,
		"",
		""
	},
	{
		"weapon_knife",
		"sound/misc/w_pkup.wav",
		{ "models/weapons2/knife/knife.md3",
		  "models/weapons2/knife/v_knife.md3",
		  "models/weapons2/knife/pu_knife.md3",
		  NULL },
		"icons/iconw_knife_1",
		"Knife",
		1,
		IT_WEAPON,
		WP_RTCW_KNIFE,
		"",
		""
	},
	{
		"weapon_luger",
		"sound/misc/w_pkup.wav",
		{ "models/weapons2/luger/luger.md3",
		  "models/weapons2/luger/v_luger.md3",
		  "models/weapons2/luger/pu_luger.md3",
		  NULL },
		"icons/iconw_luger_1",
		"Luger",
		8,
		IT_WEAPON,
		WP_LUGER,
		"",
		"sound/weapons/luger/lugerf1.wav"
	},
	{
		"weapon_silencer",
		"sound/misc/w_pkup.wav",
		{ "models/weapons2/silencer/silencer.md3",
		  "models/weapons2/silencer/v_silencer.md3",
		  "models/weapons2/silencer/pu_silencer.md3",
		  NULL },
		"icons/iconw_silencer_1",
		"SP5 Pistol",
		8,
		IT_WEAPON,
		WP_SILENCER,
		"",
		"sound/weapons/luger/silencerf1.wav"
	},
	{
		"weapon_colt",
		"sound/misc/w_pkup.wav",
		{ "models/weapons2/colt/colt.md3",
		  "models/weapons2/colt/v_colt.md3",
		  "models/weapons2/colt/pu_colt.md3",
		  NULL },
		"icons/iconw_colt_1",
		"Colt",
		8,
		IT_WEAPON,
		WP_COLT,
		"",
		"sound/weapons/colt/coltf1.wav"
	},
	{
		"weapon_akimbo",
		"sound/misc/w_pkup.wav",
		{ "models/weapons2/colt2/colt2.md3",
		  "models/weapons2/colt2/v_colt2.md3",
		  "models/weapons2/colt2/pu_colt2.md3",
		  NULL },
		"icons/iconw_colt_1",
		"Dual Colts",
		16,
		IT_WEAPON,
		WP_AKIMBO,
		"",
		"sound/weapons/colt/coltf1.wav"
	},
	{
		"weapon_thompson",
		"sound/misc/w_pkup.wav",
		{ "models/weapons2/thompson/thompson.md3",
		  "models/weapons2/thompson/v_thompson.md3",
		  "models/weapons2/thompson/pu_thompson.md3",
		  NULL },
		"icons/iconw_thompson_1",
		"Thompson",
		30,
		IT_WEAPON,
		WP_THOMPSON,
		"",
		"sound/weapons/thompson/thompson.wav"
	},
	{
		"weapon_sten",
		"sound/misc/w_pkup.wav",
		{ "models/weapons2/sten/sten.md3",
		  "models/weapons2/sten/v_sten.md3",
		  "models/weapons2/sten/pu_sten.md3",
		  NULL },
		"icons/iconw_sten_1",
		"Sten",
		32,
		IT_WEAPON,
		WP_STEN,
		"",
		"sound/weapons/sten/stenf1.wav"
	},
	{
		"weapon_mauserRifle",
		"sound/misc/w_pkup.wav",
		{ "models/weapons2/mauser/mauser.md3",
		  "models/weapons2/mauser/v_mauser.md3",
		  "models/weapons2/mauser/pu_mauser.md3",
		  NULL },
		"icons/iconw_mauser_1",
		"Mauser Rifle",
		10,
		IT_WEAPON,
		WP_MAUSER,
		"",
		"sound/weapons/mauser/mauserf1.wav"
	},
	{
		"weapon_sniperScope",
		"sound/misc/w_pkup.wav",
		{ "models/weapons2/mauser/mauser.md3",
		  "models/weapons2/mauser/v_mauser.md3",
		  "models/weapons2/mauser/pu_mauser_scope.md3",
		  NULL },
		"icons/iconw_mauser_1",
		"Sniper Scope",
		10,
		IT_WEAPON,
		WP_SNIPERRIFLE,
		"",
		""
	},
	{
		"NOT_weapon_garandRifle",
		"sound/misc/w_pkup.wav",
		{ "models/weapons2/garand/garand.md3",
		  "models/weapons2/garand/v_garand.md3",
		  "models/weapons2/garand/pu_garand.md3",
		  NULL },
		"icons/iconw_garand_1",
		"Snooper Base",
		5,
		IT_WEAPON,
		WP_GARAND,
		"",
		""
	},
	{
		"weapon_snooperrifle",
		"sound/misc/w_pkup.wav",
		{ "models/weapons2/garand/garand.md3",
		  "models/weapons2/garand/v_garand.md3",
		  "models/weapons2/garand/pu_garand.md3",
		  NULL },
		"icons/iconw_garand_1",
		"Snooper Rifle",
		5,
		IT_WEAPON,
		WP_SNOOPERSCOPE,
		"",
		""
	},
	{
		"weapon_fg42",
		"sound/misc/w_pkup.wav",
		{ "models/weapons2/fg42/fg42.md3",
		  "models/weapons2/fg42/v_fg42.md3",
		  "models/weapons2/fg42/pu_fg42.md3",
		  NULL },
		"icons/iconw_fg42_1",
		"FG42 Paratroop Rifle",
		20,
		IT_WEAPON,
		WP_FG42,
		"",
		""
	},
	{
		"weapon_fg42scope",
		"sound/misc/w_pkup.wav",
		{ "models/weapons2/fg42/fg42.md3",
		  "models/weapons2/fg42/v_fg42.md3",
		  "models/weapons2/fg42/pu_fg42.md3",
		  NULL },
		"icons/iconw_fg42_1",
		"FG42 Scope",
		10,
		IT_WEAPON,
		WP_FG42SCOPE,
		"",
		""
	},
	{
		"weapon_panzerfaust",
		"sound/misc/w_pkup.wav",
		{ "models/weapons2/panzerfaust/pf.md3",
		  "models/weapons2/panzerfaust/v_pf.md3",
		  "models/weapons2/panzerfaust/pu_pf.md3",
		  NULL },
		"icons/iconw_panzerfaust_1",
		"Panzerfaust",
		4,
		IT_WEAPON,
		WP_PANZERFAUST,
		"",
		""
	},
	{
		"weapon_rtcw_grenade",
		"sound/misc/w_pkup.wav",
		{ "models/weapons2/grenade/grenade.md3",
		  "models/weapons2/grenade/v_grenade.md3",
		  "models/weapons2/grenade/pu_grenade.md3",
		  NULL },
		"icons/iconw_grenade_1",
		"Grenade",
		4,
		IT_WEAPON,
		WP_RTCW_GRENADE,
		"",
		""
	},
	{
		"weapon_grenadepineapple",
		"sound/misc/w_pkup.wav",
		{ "models/weapons2/grenade/pineapple.md3",
		  "models/weapons2/grenade/v_pineapple.md3",
		  "models/weapons2/grenade/pu_pineapple.md3",
		  NULL },
		"icons/iconw_pineapple_1",
		"Pineapple",
		4,
		IT_WEAPON,
		WP_RTCW_PINEAPPLE,
		"",
		""
	},
	{
		"weapon_dynamite",
		"sound/misc/w_pkup.wav",
		{ "models/weapons2/dynamite/dynamite.md3",
		  "models/weapons2/dynamite/v_dynamite.md3",
		  "models/weapons2/dynamite/pu_dynamite.md3",
		  NULL },
		"icons/iconw_dynamite_1",
		"Dynamite Weapon",
		2,
		IT_WEAPON,
		WP_RTCW_DYNAMITE,
		"",
		""
	},
	{
		"weapon_venom",
		"sound/misc/w_pkup.wav",
		{ "models/weapons2/venom/venom.md3",
		  "models/weapons2/venom/v_venom.md3",
		  "models/weapons2/venom/pu_venom.md3",
		  NULL },
		"icons/iconw_venom_1",
		"Venom",
		100,
		IT_WEAPON,
		WP_VENOM,
		"",
		"sound/weapons/venom/venomf1.wav"
	},
	{
		"weapon_flamethrower",
		"sound/misc/w_pkup.wav",
		{ "models/weapons2/flamethrower/flamethrower.md3",
		  "models/weapons2/flamethrower/v_flamethrower.md3",
		  "models/weapons2/flamethrower/pu_flamethrower.md3",
		  NULL },
		"icons/iconw_flamethrower_1",
		"Flamethrower",
		100,
		IT_WEAPON,
		WP_FLAMETHROWER,
		"",
		""
	},
	{
		"weapon_tesla",
		"sound/misc/w_pkup.wav",
		{ "models/weapons2/tesla/tesla.md3",
		  "models/weapons2/tesla/v_tesla.md3",
		  "models/weapons2/tesla/pu_tesla.md3",
		  NULL },
		"icons/iconw_tesla_1",
		"Tesla Gun",
		100,
		IT_WEAPON,
		WP_TESLA,
		"",
		""
	},
	{
		"ammo_45cal_small",
		"sound/misc/am_pkup.wav",
		{ "models/powerups/ammo/am45cal_s.md3", NULL, NULL, NULL },
		"icons/iconw_colt_1",
		".45cal Rounds",
		15,
		IT_AMMO,
		WP_COLT,
		"",
		""
	},
	{
		"ammo_45cal",
		"sound/misc/am_pkup.wav",
		{ "models/powerups/ammo/am45cal_m.md3", NULL, NULL, NULL },
		"icons/iconw_colt_1",
		".45cal",
		30,
		IT_AMMO,
		WP_COLT,
		"",
		""
	},
	{
		"ammo_45cal_large",
		"sound/misc/am_pkup.wav",
		{ "models/powerups/ammo/am45cal_l.md3", NULL, NULL, NULL },
		"icons/iconw_colt_1",
		".45cal Box",
		60,
		IT_AMMO,
		WP_COLT,
		"",
		""
	},
	{
		"ammo_792mm_small",
		"sound/misc/am_pkup.wav",
		{ "models/powerups/ammo/am792mm_s.md3", NULL, NULL, NULL },
		"icons/iconw_mauser_1",
		"7.92mm Rounds",
		8,
		IT_AMMO,
		WP_MAUSER,
		"",
		""
	},
	{
		"ammo_792mm",
		"sound/misc/am_pkup.wav",
		{ "models/powerups/ammo/am792mm_m.md3", NULL, NULL, NULL },
		"icons/iconw_mauser_1",
		"7.92mm",
		16,
		IT_AMMO,
		WP_MAUSER,
		"",
		""
	},
	{
		"ammo_792mm_large",
		"sound/misc/am_pkup.wav",
		{ "models/powerups/ammo/am792mm_l.md3", NULL, NULL, NULL },
		"icons/iconw_mauser_1",
		"7.92mm Box",
		32,
		IT_AMMO,
		WP_MAUSER,
		"",
		""
	},
	{
		"ammo_30cal_small",
		"sound/misc/am_pkup.wav",
		{ "models/powerups/ammo/am30cal_s.md3", NULL, NULL, NULL },
		"icons/iconw_garand_1",
		".30cal Rounds",
		5,
		IT_AMMO,
		WP_GARAND,
		"",
		""
	},
	{
		"ammo_30cal",
		"sound/misc/am_pkup.wav",
		{ "models/powerups/ammo/am30cal_m.md3", NULL, NULL, NULL },
		"icons/iconw_garand_1",
		".30cal",
		10,
		IT_AMMO,
		WP_GARAND,
		"",
		""
	},
	{
		"ammo_30cal_large",
		"sound/misc/am_pkup.wav",
		{ "models/powerups/ammo/am30cal_l.md3", NULL, NULL, NULL },
		"icons/iconw_garand_1",
		".30cal Box",
		20,
		IT_AMMO,
		WP_GARAND,
		"",
		""
	},
	{
		"ammo_127mm",
		"sound/misc/am_pkup.wav",
		{ "models/powerups/ammo/am127mm.md3", NULL, NULL, NULL },
		"icons/iconw_venom_1",
		"12.7mm",
		50,
		IT_AMMO,
		WP_VENOM,
		"",
		""
	},
	{
		"ammo_grenades_american",
		"sound/misc/am_pkup.wav",
		{ "models/powerups/ammo/amgrenus_bag.md3", NULL, NULL, NULL },
		"icons/icona_pineapple",
		"Pineapples",
		4,
		IT_AMMO,
		WP_RTCW_PINEAPPLE,
		"",
		""
	},
	{
		"ammo_dynamite",
		"sound/misc/am_pkup.wav",
		{ "models/powerups/ammo/dynamite.md3", NULL, NULL, NULL },
		"icons/icona_dynamite",
		"Dynamite",
		1,
		IT_AMMO,
		WP_RTCW_DYNAMITE,
		"",
		""
	},
	{
		"ammo_cell",
		"sound/misc/am_pkup.wav",
		{ "models/powerups/ammo/amcell.md3", NULL, NULL, NULL },
		"icons/iconw_tesla_1",
		"Cell",
		50,
		IT_AMMO,
		WP_TESLA,
		"",
		""
	},
	{
		"ammo_fuel",
		"sound/misc/am_pkup.wav",
		{ "models/powerups/ammo/amfuel.md3", NULL, NULL, NULL },
		"icons/iconw_flamethrower_1",
		"Fuel",
		50,
		IT_AMMO,
		WP_FLAMETHROWER,
		"",
		""
	},
	{
		"ammo_panzerfaust",
		"sound/misc/am_pkup.wav",
		{ "models/powerups/ammo/ampf.md3", NULL, NULL, NULL },
		"icons/iconw_panzerfaust_1",
		"Panzerfaust Rockets",
		3,
		IT_AMMO,
		WP_PANZERFAUST,
		"",
		""
	},

	// =========================================================================
	// Return to Castle Wolfenstein Health Meals, Medkits, Stamina, Armor,
	// Treasure, Clipboards, Books & Inventory Keys
	// =========================================================================
	{
		"item_clipboard",
		"sound/pickup/holdable/use_book.wav",
		{ "models/powerups/clipboard/clipboard.md3", NULL, NULL, NULL },
		"icons/iconh_small",
		"Clipboard",
		1,
		IT_CLIPBOARD,
		0,
		"",
		""
	},
	{
		"item_treasure",
		"sound/pickup/treasure/gold.wav",
		{ "models/powerups/treasure/goldbar.md3", NULL, NULL, NULL },
		"icons/iconh_small",
		"Treasure Item",
		100,
		IT_TREASURE,
		0,
		"",
		""
	},
	{
		"item_health_turkey",
		"sound/pickup/health/hot_pickup.wav",
		{ "models/powerups/health/health_t1.md3",
		  "models/powerups/health/health_t2.md3",
		  "models/powerups/health/health_t3.md3",
		  NULL },
		"icons/iconh_turkey",
		"Hot Meal",
		45,
		IT_HEALTH,
		0,
		"",
		""
	},
	{
		"item_health_breadandmeat",
		"sound/pickup/health/cold_pickup.wav",
		{ "models/powerups/health/health_b1.md3",
		  "models/powerups/health/health_b2.md3",
		  "models/powerups/health/health_b3.md3",
		  NULL },
		"icons/iconh_turkey",
		"Cold Meal",
		30,
		IT_HEALTH,
		0,
		"",
		""
	},
	{
		"item_health_wall_box",
		"sound/pickup/health/health_pickup.wav",
		{ "models/powerups/health/health_wallbox1.md3",
		  "models/powerups/health/health_wallbox2.md3",
		  NULL,
		  NULL },
		"icons/iconh_wall",
		"Health",
		50,
		IT_HEALTH,
		0,
		"",
		""
	},
	{
		"item_health_wall",
		"sound/pickup/health/health_pickup.wav",
		{ "models/powerups/health/health_w.md3", NULL, NULL, NULL },
		"icons/iconh_wall",
		"Health",
		25,
		IT_HEALTH,
		0,
		"",
		""
	},
	{
		"item_stamina_stein",
		"sound/pickup/health/stamina_pickup.wav",
		{ "models/powerups/instant/stamina_stein.md3", NULL, NULL, NULL },
		"icons/stamina",
		"Stamina",
		20,
		IT_POWERUP,
		PW_NOFATIGUE,
		"",
		""
	},
	{
		"item_stamina_brandy",
		"sound/pickup/health/stamina_pickup.wav",
		{ "models/powerups/instant/stamina_brandy1.md3",
		  "models/powerups/instant/stamina_brandy2.md3",
		  NULL,
		  NULL },
		"icons/stamina",
		"Stamina",
		20,
		IT_POWERUP,
		PW_NOFATIGUE,
		"",
		""
	},
	{
		"item_armor_body_hang",
		"sound/pickup/armor/body_pickup.wav",
		{ "models/powerups/armor/armor_body2.md3", NULL, NULL, NULL },
		"icons/iconh_med",
		"Flak Jacket",
		75,
		IT_ARMOR,
		0,
		"",
		""
	},
	{
		"item_armor_head",
		"sound/pickup/armor/head_pickup.wav",
		{ "models/powerups/armor/armor_head1.md3", NULL, NULL, NULL },
		"icons/iconh_small",
		"Armored Helmet",
		25,
		IT_ARMOR,
		0,
		"",
		""
	},
	{
		"holdable_wine",
		"sound/pickup/holdable/get_wine.wav",
		{ "models/powerups/holdable/wine.md3", NULL, NULL, NULL },
		"icons/wine",
		"1921 Chateau Lafite",
		1,
		IT_HOLDABLE,
		HI_MEDKIT,
		"",
		"sound/pickup/holdable/use_wine.wav"
	},
	{
		"holdable_stamina",
		"sound/pickup/holdable/get_stamina.wav",
		{ "models/powerups/holdable/stamina.md3", NULL, NULL, NULL },
		"icons/stamina",
		"Added Stamina",
		1,
		IT_HOLDABLE,
		HI_STAMINA,
		"",
		"sound/pickup/holdable/use_stamina.wav"
	},
	{
		"holdable_book1",
		"sound/pickup/holdable/use_book.wav",
		{ "models/powerups/holdable/venom_book.md3", NULL, NULL, NULL },
		"icons/icon_vbook",
		"Venom Tech Manual",
		1,
		IT_CLIPBOARD,
		1,
		"",
		""
	},
	{
		"holdable_book2",
		"sound/pickup/holdable/use_book.wav",
		{ "models/powerups/holdable/paranormal_book.md3", NULL, NULL, NULL },
		"icons/icon_pbook",
		"Project Book",
		1,
		IT_CLIPBOARD,
		2,
		"",
		""
	},
	{
		"holdable_book3",
		"sound/pickup/holdable/use_book.wav",
		{ "models/powerups/holdable/zemphr_book.md3", NULL, NULL, NULL },
		"icons/icon_zbook",
		"Dr. Zemph's Journal",
		1,
		IT_CLIPBOARD,
		3,
		"",
		""
	},
	{
		"key_binocs",
		"sound/pickup/keys/binocs.wav",
		{ "models/powerups/keys/binoculars.md3", NULL, NULL, NULL },
		"icons/iconh_small",
		"Binoculars",
		1,
		IT_KEY,
		1,
		"",
		""
	},

	// end of list marker
	{NULL}
};

int		bg_numItems = ARRAY_LEN( bg_itemlist ) - 1;

qboolean BG_IsRtcwItem( int itemIndex ) {
	int i;
	if ( itemIndex <= 0 || itemIndex >= bg_numItems ) {
		return qfalse;
	}
	for ( i = 1; i < bg_numItems; i++ ) {
		if ( bg_itemlist[i].classname && !strcmp( bg_itemlist[i].classname, "weapon_mp40" ) ) {
			return ( itemIndex >= i ) ? qtrue : qfalse;
		}
	}
	return qfalse;
}

qboolean BG_IsRtcwWeapon( int weapon ) {
	return ( weapon >= WP_RTCW_KNIFE && weapon < WP_NUM_WEAPONS ) ? qtrue : qfalse;
}

// The original SP tests inventory, scopes, MG42 and a cooked grenade before
// raising binoculars. Keep these conditions shared by the client and server.
qboolean BG_CanUseBinoculars( const playerState_t *ps ) {
	return ( ( ps->stats[STAT_KEYS] & RTCW_KEY_BINOCULARS ) &&
		ps->pm_type == PM_NORMAL && ps->stats[STAT_HEALTH] > 0 &&
		!( ps->eFlags & ( EF_MG42_ACTIVE | EF_VIEWING_CAMERA | EF_MELEE_ACTIVE ) ) &&
		ps->stats[STAT_GRENADETIME] <= 0 &&
		ps->weapon != WP_SNIPERRIFLE && ps->weapon != WP_SNOOPERSCOPE &&
		ps->weapon != WP_FG42SCOPE ) ? qtrue : qfalse;
}

qboolean BG_IsOneHandedRtcwWeapon( int weapon ) {
	switch ( weapon ) {
	case WP_RTCW_KNIFE:
	case WP_LUGER:
	case WP_SILENCER:
	case WP_COLT:
	case WP_RTCW_GRENADE:
	case WP_RTCW_PINEAPPLE:
		return qtrue;
	default:
		return qfalse;
	}
}

qboolean BG_IsClipOnlyWeapon( int weapon ) {
	switch ( weapon ) {
	case WP_RTCW_GRENADE:
	case WP_RTCW_PINEAPPLE:
	case WP_RTCW_DYNAMITE:
	case WP_TESLA:
	case WP_FLAMETHROWER:
		return qtrue;
	default:
		return qfalse;
	}
}

qboolean BG_PlayerHasWeapon( const playerState_t *ps, int weapon ) {
	if ( !ps || weapon <= WP_NONE || weapon >= MAX_WEAPONS ) {
		return qfalse;
	}
	if ( weapon < 16 && ( ps->stats[STAT_WEAPONS] & ( 1 << weapon ) ) ) {
		return qtrue;
	}
	return COM_BitCheck( ps->weapons, weapon );
}

void BG_GivePlayerWeapon( playerState_t *ps, int weapon ) {
	if ( !ps || weapon <= WP_NONE || weapon >= MAX_WEAPONS ) {
		return;
	}
	COM_BitSet( ps->weapons, weapon );
	if ( weapon < 16 ) {
		ps->stats[STAT_WEAPONS] |= ( 1 << weapon );
	}
}

/*
==============
BG_GiveRtcwWeaponWithModes

Grants an RTCW weapon together with the base weapon / alternate mode it is
bound to (Silencer -> Luger, Akimbo -> Colt, Sniper Scope -> Mauser,
Snooper Rifle <-> Garand base, FG42 <-> FG42 Scope), shared by item pickups
and .ai/.script giveweapon.
==============
*/
void BG_GiveRtcwWeaponWithModes( playerState_t *ps, int weapon ) {
	BG_GivePlayerWeapon( ps, weapon );
	switch ( weapon ) {
	case WP_AKIMBO:
		BG_GivePlayerWeapon( ps, WP_COLT );
		break;
	case WP_SILENCER:
		BG_GivePlayerWeapon( ps, WP_LUGER );
		break;
	case WP_SNIPERRIFLE:
		BG_GivePlayerWeapon( ps, WP_MAUSER );
		break;
	case WP_SNOOPERSCOPE:
		BG_GivePlayerWeapon( ps, WP_GARAND );
		break;
	case WP_GARAND:
		BG_GivePlayerWeapon( ps, WP_SNOOPERSCOPE );
		break;
	case WP_FG42:
		BG_GivePlayerWeapon( ps, WP_FG42SCOPE );
		break;
	case WP_FG42SCOPE:
		BG_GivePlayerWeapon( ps, WP_FG42 );
		break;
	default:
		break;
	}
}

void BG_RemovePlayerWeapon( playerState_t *ps, int weapon ) {
	if ( !ps || weapon <= WP_NONE || weapon >= MAX_WEAPONS ) {
		return;
	}
	COM_BitClear( ps->weapons, weapon );
	if ( weapon < 16 ) {
		ps->stats[STAT_WEAPONS] &= ~( 1 << weapon );
	}
}

int BG_FindAmmoForWeapon( int weapon ) {
	switch ( weapon ) {
	case WP_LUGER:
	case WP_SILENCER:
	case WP_MP40:
	case WP_STEN:
		return WP_LUGER;
	case WP_COLT:
	case WP_AKIMBO:
	case WP_THOMPSON:
		return WP_COLT;
	case WP_MAUSER:
	case WP_SNIPERRIFLE:
	case WP_FG42:
	case WP_FG42SCOPE:
		return WP_MAUSER;
	case WP_GARAND:
	case WP_SNOOPERSCOPE:
		return WP_GARAND;
	default:
		if ( weapon < 0 || weapon >= MAX_WEAPONS ) {
			return WP_NONE;
		}
		return weapon;
	}
}

int BG_FindClipForWeapon( int weapon ) {
	switch ( weapon ) {
	case WP_SILENCER:
		return WP_LUGER;
	case WP_SNIPERRIFLE:
		return WP_MAUSER;
	case WP_SNOOPERSCOPE:
		return WP_GARAND;
	case WP_FG42SCOPE:
		return WP_FG42;
	default:
		if ( weapon < 0 || weapon >= MAX_WEAPONS ) {
			return WP_NONE;
		}
		return weapon;
	}
}

qboolean BG_AkimboFireSequence( int weapon, int akimboClip, int coltClip ) {
	if ( weapon != WP_AKIMBO ) {
		return qfalse;
	}
	if ( !akimboClip ) {
		return qfalse;
	}
	if ( !coltClip ) {
		return qtrue;
	}
	if ( ( akimboClip + coltClip ) & 1 ) {
		return qfalse;
	}
	return qtrue;
}


/*
==============
BG_FindItemForPowerup
==============
*/
gitem_t	*BG_FindItemForPowerup( powerup_t pw ) {
	int		i;

	for ( i = 0 ; i < bg_numItems ; i++ ) {
		if ( (bg_itemlist[i].giType == IT_POWERUP || 
					bg_itemlist[i].giType == IT_TEAM ||
					bg_itemlist[i].giType == IT_PERSISTANT_POWERUP) && 
			bg_itemlist[i].giTag == pw ) {
			return &bg_itemlist[i];
		}
	}

	return NULL;
}


/*
==============
BG_FindItemForHoldable
==============
*/
gitem_t	*BG_FindItemForHoldable( holdable_t pw ) {
	int		i;

	for ( i = 0 ; i < bg_numItems ; i++ ) {
		if ( bg_itemlist[i].giType == IT_HOLDABLE && bg_itemlist[i].giTag == pw ) {
			return &bg_itemlist[i];
		}
	}

	Com_Error( ERR_DROP, "HoldableItem not found" );

	return NULL;
}


/*
===============
BG_FindItemForWeapon

===============
*/
gitem_t	*BG_FindItemForWeapon( weapon_t weapon ) {
	gitem_t	*it;
	
	for ( it = bg_itemlist + 1 ; it->classname ; it++) {
		if ( it->giType == IT_WEAPON && it->giTag == weapon ) {
			return it;
		}
	}

	Com_Error( ERR_DROP, "Couldn't find item for weapon %i", weapon);
	return NULL;
}

typedef struct {
	const char	*stem;
	weapon_t	q3Weapon;
	weapon_t	rtcwWeapon;
	weapon_t	defaultUniqueWeapon;
	qboolean	sharedArchetype;
} weaponAliasEntry_t;

static const weaponAliasEntry_t s_weaponAliasTable[] = {
	// Shared cross-game weapon archetypes (dry-remapped by VFS location when unsuffixed)
	{ "machinegun",       WP_MACHINEGUN,       WP_MP40,           WP_MACHINEGUN,       qtrue  },
	{ "grenadelauncher",  WP_GRENADE_LAUNCHER, WP_RTCW_GRENADE,   WP_GRENADE_LAUNCHER, qtrue  },
	{ "grenade",          WP_GRENADE_LAUNCHER, WP_RTCW_GRENADE,   WP_GRENADE_LAUNCHER, qtrue  },
	{ "rocketlauncher",   WP_ROCKET_LAUNCHER,  WP_PANZERFAUST,    WP_ROCKET_LAUNCHER,  qtrue  },
	{ "rocket",           WP_ROCKET_LAUNCHER,  WP_PANZERFAUST,    WP_ROCKET_LAUNCHER,  qtrue  },
	{ "melee",            WP_GAUNTLET,         WP_RTCW_KNIFE,     WP_GAUNTLET,         qtrue  },

	// Quake III Arena weapons (with optional _rtcw cross-mapping where applicable)
	{ "gauntlet",         WP_GAUNTLET,         WP_RTCW_KNIFE,     WP_GAUNTLET,         qfalse },
	{ "shotgun",          WP_SHOTGUN,          WP_NONE,           WP_SHOTGUN,          qfalse },
	{ "lightning",        WP_LIGHTNING,        WP_TESLA,          WP_LIGHTNING,        qfalse },
	{ "lightninggun",     WP_LIGHTNING,        WP_TESLA,          WP_LIGHTNING,        qfalse },
	{ "railgun",          WP_RAILGUN,          WP_SNIPERRIFLE,    WP_RAILGUN,          qfalse },
	{ "plasmagun",        WP_PLASMAGUN,        WP_FLAMETHROWER,   WP_PLASMAGUN,        qfalse },
	{ "plasma",           WP_PLASMAGUN,        WP_FLAMETHROWER,   WP_PLASMAGUN,        qfalse },
	{ "bfg",              WP_BFG,              WP_PANZERFAUST,    WP_BFG,              qfalse },
	{ "bfg10k",           WP_BFG,              WP_PANZERFAUST,    WP_BFG,              qfalse },
	{ "grapplinghook",    WP_GRAPPLING_HOOK,   WP_NONE,           WP_GRAPPLING_HOOK,   qfalse },
#ifdef MISSIONPACK
	{ "nailgun",          WP_NAILGUN,          WP_NONE,           WP_NAILGUN,          qfalse },
	{ "proxlauncher",     WP_PROX_LAUNCHER,    WP_RTCW_DYNAMITE,  WP_PROX_LAUNCHER,    qfalse },
	{ "chaingun",         WP_CHAINGUN,         WP_VENOM,          WP_CHAINGUN,         qfalse },
#else
	{ "chaingun",         WP_MACHINEGUN,       WP_VENOM,          WP_VENOM,            qfalse },
#endif

	// Return to Castle Wolfenstein weapons (with optional _q3 cross-mapping where applicable)
	{ "knife",            WP_GAUNTLET,         WP_RTCW_KNIFE,     WP_RTCW_KNIFE,       qfalse },
	{ "luger",            WP_MACHINEGUN,       WP_LUGER,          WP_LUGER,            qfalse },
	{ "silencer",         WP_MACHINEGUN,       WP_SILENCER,       WP_SILENCER,         qfalse },
	{ "colt",             WP_MACHINEGUN,       WP_COLT,           WP_COLT,             qfalse },
	{ "akimbo",           WP_MACHINEGUN,       WP_AKIMBO,         WP_AKIMBO,           qfalse },
	{ "dualcolts",        WP_MACHINEGUN,       WP_AKIMBO,         WP_AKIMBO,           qfalse },
	{ "mp40",             WP_MACHINEGUN,       WP_MP40,           WP_MP40,             qfalse },
	{ "thompson",         WP_MACHINEGUN,       WP_THOMPSON,       WP_THOMPSON,         qfalse },
	{ "sten",             WP_MACHINEGUN,       WP_STEN,           WP_STEN,             qfalse },
	{ "mauser",           WP_RAILGUN,          WP_MAUSER,         WP_MAUSER,           qfalse },
	{ "mauserrifle",      WP_RAILGUN,          WP_MAUSER,         WP_MAUSER,           qfalse },
	{ "sniperrifle",      WP_RAILGUN,          WP_SNIPERRIFLE,    WP_SNIPERRIFLE,      qfalse },
	{ "sniperscope",      WP_RAILGUN,          WP_SNIPERRIFLE,    WP_SNIPERRIFLE,      qfalse },
	{ "sniper",           WP_RAILGUN,          WP_SNIPERRIFLE,    WP_SNIPERRIFLE,      qfalse },
	{ "garand",           WP_RAILGUN,          WP_GARAND,         WP_GARAND,           qfalse },
	{ "snooperscope",     WP_RAILGUN,          WP_SNOOPERSCOPE,   WP_SNOOPERSCOPE,     qfalse },
	{ "snooperrifle",     WP_RAILGUN,          WP_SNOOPERSCOPE,   WP_SNOOPERSCOPE,     qfalse },
	{ "snooper",          WP_RAILGUN,          WP_SNOOPERSCOPE,   WP_SNOOPERSCOPE,     qfalse },
	{ "fg42",             WP_MACHINEGUN,       WP_FG42,           WP_FG42,             qfalse },
	{ "fg42scope",        WP_RAILGUN,          WP_FG42SCOPE,      WP_FG42SCOPE,        qfalse },
	{ "panzerfaust",      WP_ROCKET_LAUNCHER,  WP_PANZERFAUST,    WP_PANZERFAUST,      qfalse },
	{ "panzer",           WP_ROCKET_LAUNCHER,  WP_PANZERFAUST,    WP_PANZERFAUST,      qfalse },
	{ "venom",            WP_PLASMAGUN,        WP_VENOM,          WP_VENOM,            qfalse },
	{ "venomgun",         WP_PLASMAGUN,        WP_VENOM,          WP_VENOM,            qfalse },
	{ "flamethrower",     WP_PLASMAGUN,        WP_FLAMETHROWER,   WP_FLAMETHROWER,     qfalse },
	{ "flamer",           WP_PLASMAGUN,        WP_FLAMETHROWER,   WP_FLAMETHROWER,     qfalse },
	{ "tesla",            WP_LIGHTNING,        WP_TESLA,          WP_TESLA,            qfalse },
	{ "teslagun",         WP_LIGHTNING,        WP_TESLA,          WP_TESLA,            qfalse },
	{ "pineapple",        WP_GRENADE_LAUNCHER, WP_RTCW_PINEAPPLE, WP_RTCW_PINEAPPLE,   qfalse },
	{ "grenadepineapple", WP_GRENADE_LAUNCHER, WP_RTCW_PINEAPPLE, WP_RTCW_PINEAPPLE,   qfalse },
	{ "dynamite",         WP_GRENADE_LAUNCHER, WP_RTCW_DYNAMITE,  WP_RTCW_DYNAMITE,    qfalse }
};

weapon_t BG_ResolveWeaponAlias( const char *name, assetGame_t vfsContextGame, qboolean requireWeaponPrefix ) {
	char		raw[128];
	char		stem[128];
	const char	*p;
	int			rawLen, outLen, i;
	qboolean	hasPrefix = qfalse;
	assetGame_t	forcedGame = ASSET_GAME_UNKNOWN;

	if ( !name || !name[0] ) {
		return WP_NONE;
	}

	Q_strncpyz( raw, name, sizeof( raw ) );
	p = raw;
	while ( *p == ' ' || *p == '\t' ) {
		p++;
	}

	if ( !Q_stricmpn( p, "wp_", 3 ) ) {
		p += 3;
		hasPrefix = qtrue;
	} else if ( !Q_stricmpn( p, "weapon_", 7 ) ) {
		p += 7;
		hasPrefix = qtrue;
	}

	if ( requireWeaponPrefix && !hasPrefix ) {
		return WP_NONE;
	}

	rawLen = (int)strlen( p );
	while ( rawLen > 0 && ( p[rawLen - 1] == ' ' || p[rawLen - 1] == '\t' ) ) {
		rawLen--;
	}

	if ( rawLen > 3 && !Q_stricmpn( p + rawLen - 3, "_q3", 3 ) ) {
		forcedGame = ASSET_GAME_Q3;
		rawLen -= 3;
	} else if ( rawLen > 7 && !Q_stricmpn( p + rawLen - 7, "_quake3", 7 ) ) {
		forcedGame = ASSET_GAME_Q3;
		rawLen -= 7;
	} else if ( rawLen > 5 && !Q_stricmpn( p + rawLen - 5, "_rtcw", 5 ) ) {
		forcedGame = ASSET_GAME_RTCW;
		rawLen -= 5;
	} else if ( rawLen > 5 && !Q_stricmpn( p + rawLen - 5, "_wolf", 5 ) ) {
		forcedGame = ASSET_GAME_RTCW;
		rawLen -= 5;
	}

	outLen = 0;
	for ( i = 0; i < rawLen && outLen < (int)sizeof( stem ) - 1; i++ ) {
		char c = p[i];
		if ( c == ' ' || c == '-' || c == '_' ) {
			continue;
		}
		if ( c >= 'A' && c <= 'Z' ) {
			c = (char)( c - 'A' + 'a' );
		}
		stem[outLen++] = c;
	}
	stem[outLen] = '\0';

	if ( !stem[0] ) {
		return WP_NONE;
	}

	for ( i = 0; i < (int)ARRAY_LEN( s_weaponAliasTable ); i++ ) {
		const weaponAliasEntry_t *e = &s_weaponAliasTable[i];
		if ( !strcmp( stem, e->stem ) ) {
			if ( forcedGame == ASSET_GAME_Q3 ) {
				return e->q3Weapon;
			}
			if ( forcedGame == ASSET_GAME_RTCW ) {
				return e->rtcwWeapon;
			}
			if ( e->sharedArchetype ) {
				return ( vfsContextGame == ASSET_GAME_RTCW ) ? e->rtcwWeapon : e->q3Weapon;
			}
			return e->defaultUniqueWeapon;
		}
	}

	return WP_NONE;
}

gitem_t *BG_FindItemForWeaponAlias( const char *name, assetGame_t vfsContextGame, qboolean requireWeaponPrefix ) {
	weapon_t weap = BG_ResolveWeaponAlias( name, vfsContextGame, requireWeaponPrefix );
	gitem_t *it;

	if ( weap <= WP_NONE || weap >= WP_NUM_WEAPONS ) {
		return NULL;
	}
	for ( it = bg_itemlist + 1; it->classname; it++ ) {
		if ( it->giType == IT_WEAPON && it->giTag == weap ) {
			return it;
		}
	}
	return NULL;
}

/*
===============
BG_FindItem

===============
*/
gitem_t	*BG_FindItem( const char *pickupName ) {
	gitem_t	*it;
	
	for ( it = bg_itemlist + 1 ; it->classname ; it++ ) {
		if ( !Q_stricmp( it->pickup_name, pickupName ) )
			return it;
	}

	return NULL;
}

/*
============
BG_PlayerTouchesItem

Items can be picked up without actually touching their physical bounds to make
grabbing them easier
============
*/
qboolean	BG_PlayerTouchesItem( playerState_t *ps, entityState_t *item, int atTime ) {
	vec3_t		origin;

	BG_EvaluateTrajectory( &item->pos, atTime, origin );

	// we are ignoring ducked differences here
	if ( ps->origin[0] - origin[0] > 44
		|| ps->origin[0] - origin[0] < -50
		|| ps->origin[1] - origin[1] > 36
		|| ps->origin[1] - origin[1] < -36
		|| ps->origin[2] - origin[2] > 36
		|| ps->origin[2] - origin[2] < -36 ) {
		return qfalse;
	}

	return qtrue;
}



/*
================
BG_CanItemBeGrabbed

Returns false if the item should not be picked up.
This needs to be the same for client side prediction and server use.
================
*/
qboolean BG_CanItemBeGrabbed( int gametype, const entityState_t *ent, const playerState_t *ps ) {
	gitem_t	*item;
#ifdef MISSIONPACK
	int		upperBound;
#endif

	if ( ent->modelindex < 1 || ent->modelindex >= bg_numItems ) {
		Com_Error( ERR_DROP, "BG_CanItemBeGrabbed: index out of range" );
	}

	item = &bg_itemlist[ent->modelindex];

	switch( item->giType ) {
	case IT_WEAPON:
		if ( BG_IsRtcwWeapon( item->giTag ) ) {
			int checkWeap = item->giTag;
			int ammoWeap = BG_FindAmmoForWeapon( checkWeap );
			if ( checkWeap == WP_COLT && BG_PlayerHasWeapon( ps, WP_COLT ) ) {
				checkWeap = WP_AKIMBO;
			}
			if ( BG_PlayerHasWeapon( ps, checkWeap ) ) {
				if ( BG_IsClipOnlyWeapon( checkWeap ) ) {
					if ( ps->ammoclip[ammoWeap] >= ammoTable[ammoWeap].maxclip ) {
						return qfalse;
					}
				} else if ( ps->ammo[ammoWeap] >= ammoTable[ammoWeap].maxammo ) {
					return qfalse;
				}
			}
		}
		return qtrue;	// weapons are always picked up

	case IT_AMMO:
		if ( ps->stats[STAT_RTCW_MODE] && item->classname && !Q_stricmp( item->classname, "ammo_grenades" ) ) {
			if ( ps->ammoclip[WP_RTCW_GRENADE] >= ammoTable[WP_RTCW_GRENADE].maxclip ) {
				return qfalse;
			}
			return qtrue;
		}
		if ( BG_IsRtcwWeapon( item->giTag ) ) {
			int ammoWeap = BG_FindAmmoForWeapon( item->giTag );
			if ( BG_IsClipOnlyWeapon( ammoWeap ) ) {
				if ( ps->ammoclip[ammoWeap] >= ammoTable[ammoWeap].maxclip ) {
					return qfalse;
				}
			} else if ( ps->ammo[ammoWeap] >= ammoTable[ammoWeap].maxammo ) {
				return qfalse;
			}
			return qtrue;
		}
		if ( ps->ammo[ item->giTag ] >= 200 ) {
			return qfalse;		// can't hold any more
		}
		return qtrue;

	case IT_ARMOR:
#ifdef MISSIONPACK
		if( bg_itemlist[ps->stats[STAT_PERSISTANT_POWERUP]].giTag == PW_SCOUT ) {
			return qfalse;
		}

		// we also clamp armor to the maxhealth for handicapping
		if( bg_itemlist[ps->stats[STAT_PERSISTANT_POWERUP]].giTag == PW_GUARD ) {
			upperBound = ps->stats[STAT_MAX_HEALTH];
		}
		else {
			upperBound = ps->stats[STAT_MAX_HEALTH] * 2;
		}

		if ( ps->stats[STAT_ARMOR] >= upperBound ) {
			return qfalse;
		}
#else
		if ( ps->stats[STAT_ARMOR] >= ps->stats[STAT_MAX_HEALTH] * 2 ) {
			return qfalse;
		}
#endif
		return qtrue;

	case IT_HEALTH:
		if ( BG_IsRtcwItem( ent->modelindex ) && item->world_model[1] &&
			 ent->frame >= ( item->world_model[2] ? 2 : 1 ) ) {
			return qfalse;
		}
		// small and mega healths will go over the max, otherwise
		// don't pick up if already at max
#ifdef MISSIONPACK
		if( bg_itemlist[ps->stats[STAT_PERSISTANT_POWERUP]].giTag == PW_GUARD ) {
		}
		else
#endif
		if ( item->quantity == 5 || item->quantity == 100 ) {
			if ( ps->stats[STAT_HEALTH] >= ps->stats[STAT_MAX_HEALTH] * 2 ) {
				return qfalse;
			}
			return qtrue;
		}

		if ( ps->stats[STAT_HEALTH] >= ps->stats[STAT_MAX_HEALTH] ) {
			return qfalse;
		}
		return qtrue;

	case IT_POWERUP:
		return qtrue;	// powerups are always picked up

#ifdef MISSIONPACK
	case IT_PERSISTANT_POWERUP:
		// can only hold one item at a time
		if ( ps->stats[STAT_PERSISTANT_POWERUP] ) {
			return qfalse;
		}

		// check team only
		if( ( ent->generic1 & 2 ) && ( ps->persistant[PERS_TEAM] != TEAM_RED ) ) {
			return qfalse;
		}
		if( ( ent->generic1 & 4 ) && ( ps->persistant[PERS_TEAM] != TEAM_BLUE ) ) {
			return qfalse;
		}

		return qtrue;
#endif

	case IT_TEAM: // team items, such as flags
#ifdef MISSIONPACK		
		if( gametype == GT_1FCTF ) {
			// neutral flag can always be picked up
			if( item->giTag == PW_NEUTRALFLAG ) {
				return qtrue;
			}
			if (ps->persistant[PERS_TEAM] == TEAM_RED) {
				if (item->giTag == PW_BLUEFLAG  && ps->powerups[PW_NEUTRALFLAG] ) {
					return qtrue;
				}
			} else if (ps->persistant[PERS_TEAM] == TEAM_BLUE) {
				if (item->giTag == PW_REDFLAG  && ps->powerups[PW_NEUTRALFLAG] ) {
					return qtrue;
				}
			}
		}
#endif
		if( gametype == GT_CTF ) {
			// ent->modelindex2 is non-zero on items if they are dropped
			// we need to know this because we can pick up our dropped flag (and return it)
			// but we can't pick up our flag at base
			if (ps->persistant[PERS_TEAM] == TEAM_RED) {
				if (item->giTag == PW_BLUEFLAG ||
					(item->giTag == PW_REDFLAG && ent->modelindex2) ||
					(item->giTag == PW_REDFLAG && ps->powerups[PW_BLUEFLAG]) )
					return qtrue;
			} else if (ps->persistant[PERS_TEAM] == TEAM_BLUE) {
				if (item->giTag == PW_REDFLAG ||
					(item->giTag == PW_BLUEFLAG && ent->modelindex2) ||
					(item->giTag == PW_BLUEFLAG && ps->powerups[PW_REDFLAG]) )
					return qtrue;
			}
		}

#ifdef MISSIONPACK
		if( gametype == GT_HARVESTER ) {
			return qtrue;
		}
#endif
		return qfalse;

	case IT_HOLDABLE:
		// can only hold one item at a time
		if ( ps->stats[STAT_HOLDABLE_ITEM] ) {
			return qfalse;
		}
		return qtrue;

	case IT_TREASURE:
		return qtrue;

	case IT_KEY:
		return item->giTag >= 0 && item->giTag < 16
			&& !( ps->stats[STAT_KEYS] & ( 1 << item->giTag ) );

	case IT_CLIPBOARD:
		if ( ent->frame ) {
			return qfalse;
		}
		return qtrue;

        case IT_BAD:
            Com_Error( ERR_DROP, "BG_CanItemBeGrabbed: IT_BAD" );
        default:
#ifndef Q3_VM
#ifndef NDEBUG
          Com_Printf("BG_CanItemBeGrabbed: unknown enum %d\n", item->giType );
#endif
#endif
         break;
	}

	return qfalse;
}

//======================================================================

/*
================
BG_EvaluateTrajectory

================
*/
void BG_EvaluateTrajectory( const trajectory_t *tr, int atTime, vec3_t result ) {
	float		deltaTime;
	float		phase;

	switch( tr->trType ) {
	case TR_STATIONARY:
	case TR_INTERPOLATE:
		VectorCopy( tr->trBase, result );
		break;
	case TR_LINEAR:
		deltaTime = ( atTime - tr->trTime ) * 0.001;	// milliseconds to seconds
		VectorMA( tr->trBase, deltaTime, tr->trDelta, result );
		break;
	case TR_SINE:
		deltaTime = ( atTime - tr->trTime ) / (float) tr->trDuration;
		phase = sin( deltaTime * M_PI * 2 );
		VectorMA( tr->trBase, phase, tr->trDelta, result );
		break;
	case TR_LINEAR_STOP:
		if ( atTime > tr->trTime + tr->trDuration ) {
			atTime = tr->trTime + tr->trDuration;
		}
		deltaTime = ( atTime - tr->trTime ) * 0.001;	// milliseconds to seconds
		if ( deltaTime < 0 ) {
			deltaTime = 0;
		}
		VectorMA( tr->trBase, deltaTime, tr->trDelta, result );
		break;
	case TR_GRAVITY:
		deltaTime = ( atTime - tr->trTime ) * 0.001;	// milliseconds to seconds
		VectorMA( tr->trBase, deltaTime, tr->trDelta, result );
		result[2] -= 0.5 * DEFAULT_GRAVITY * deltaTime * deltaTime;		// FIXME: local gravity...
		break;
	case TR_GRAVITY_LOW:
		deltaTime = ( atTime - tr->trTime ) * 0.001;	// milliseconds to seconds
		VectorMA( tr->trBase, deltaTime, tr->trDelta, result );
		result[2] -= 0.5 * ( DEFAULT_GRAVITY * 0.3 ) * deltaTime * deltaTime;
		break;
	case TR_GRAVITY_FLOAT:
		deltaTime = ( atTime - tr->trTime ) * 0.001;	// milliseconds to seconds
		VectorMA( tr->trBase, deltaTime, tr->trDelta, result );
		result[2] -= 0.5 * ( DEFAULT_GRAVITY * 0.2 ) * deltaTime * deltaTime;
		break;
	case TR_ACCELERATE:
		if ( atTime > tr->trTime + tr->trDuration ) {
			atTime = tr->trTime + tr->trDuration;
		}
		deltaTime = ( atTime - tr->trTime ) * 0.001f;
		if ( deltaTime < 0.0f || tr->trDuration <= 0 ) {
			VectorCopy( tr->trBase, result );
		} else {
			phase = (float)( atTime - tr->trTime ) / (float)tr->trDuration;
			VectorMA( tr->trBase, 0.5f * deltaTime * phase, tr->trDelta, result );
		}
		break;
	case TR_DECCELERATE:
		if ( atTime > tr->trTime + tr->trDuration ) {
			atTime = tr->trTime + tr->trDuration;
		}
		deltaTime = ( atTime - tr->trTime ) * 0.001f;
		if ( deltaTime < 0.0f || tr->trDuration <= 0 ) {
			VectorCopy( tr->trBase, result );
		} else {
			phase = (float)( atTime - tr->trTime ) / (float)tr->trDuration;
			VectorMA( tr->trBase, deltaTime * ( 1.0f - 0.5f * phase ), tr->trDelta, result );
		}
		break;
	default:
		Com_Error( ERR_DROP, "BG_EvaluateTrajectory: unknown trType: %i", tr->trType );
		break;
	}
}

/*
================
BG_EvaluateTrajectoryDelta

For determining velocity at a given time
================
*/
void BG_EvaluateTrajectoryDelta( const trajectory_t *tr, int atTime, vec3_t result ) {
	float	deltaTime;
	float	phase;

	switch( tr->trType ) {
	case TR_STATIONARY:
	case TR_INTERPOLATE:
		VectorClear( result );
		break;
	case TR_LINEAR:
		VectorCopy( tr->trDelta, result );
		break;
	case TR_SINE:
		deltaTime = ( atTime - tr->trTime ) / (float) tr->trDuration;
		phase = cos( deltaTime * M_PI * 2 );	// derivative of sin = cos
		phase *= 0.5;
		VectorScale( tr->trDelta, phase, result );
		break;
	case TR_LINEAR_STOP:
		if ( atTime > tr->trTime + tr->trDuration ) {
			VectorClear( result );
			return;
		}
		VectorCopy( tr->trDelta, result );
		break;
	case TR_GRAVITY:
		deltaTime = ( atTime - tr->trTime ) * 0.001;	// milliseconds to seconds
		VectorCopy( tr->trDelta, result );
		result[2] -= DEFAULT_GRAVITY * deltaTime;		// FIXME: local gravity...
		break;
	case TR_GRAVITY_LOW:
		deltaTime = ( atTime - tr->trTime ) * 0.001;	// milliseconds to seconds
		VectorCopy( tr->trDelta, result );
		result[2] -= ( DEFAULT_GRAVITY * 0.3 ) * deltaTime;
		break;
	case TR_GRAVITY_FLOAT:
		deltaTime = ( atTime - tr->trTime ) * 0.001;	// milliseconds to seconds
		VectorCopy( tr->trDelta, result );
		result[2] -= ( DEFAULT_GRAVITY * 0.2 ) * deltaTime;
		break;
	case TR_ACCELERATE:
		if ( atTime > tr->trTime + tr->trDuration || atTime < tr->trTime || tr->trDuration <= 0 ) {
			VectorClear( result );
			return;
		}
		phase = (float)( atTime - tr->trTime ) / (float)tr->trDuration;
		VectorScale( tr->trDelta, phase, result );
		break;
	case TR_DECCELERATE:
		if ( atTime > tr->trTime + tr->trDuration || atTime < tr->trTime || tr->trDuration <= 0 ) {
			VectorClear( result );
			return;
		}
		phase = 1.0f - ( (float)( atTime - tr->trTime ) / (float)tr->trDuration );
		VectorScale( tr->trDelta, phase, result );
		break;
	default:
		Com_Error( ERR_DROP, "BG_EvaluateTrajectoryDelta: unknown trType: %i", tr->trType );
		break;
	}
}

char *eventnames[] = {
	"EV_NONE",

	"EV_FOOTSTEP",
	"EV_FOOTSTEP_METAL",
	"EV_FOOTSPLASH",
	"EV_FOOTWADE",
	"EV_SWIM",

	"EV_STEP_4",
	"EV_STEP_8",
	"EV_STEP_12",
	"EV_STEP_16",

	"EV_FALL_SHORT",
	"EV_FALL_MEDIUM",
	"EV_FALL_FAR",

	"EV_JUMP_PAD",			// boing sound at origin", jump sound on player

	"EV_JUMP",
	"EV_WATER_TOUCH",	// foot touches
	"EV_WATER_LEAVE",	// foot leaves
	"EV_WATER_UNDER",	// head touches
	"EV_WATER_CLEAR",	// head leaves

	"EV_ITEM_PICKUP",			// normal item pickups are predictable
	"EV_GLOBAL_ITEM_PICKUP",	// powerup / team sounds are broadcast to everyone

	"EV_NOAMMO",
	"EV_CHANGE_WEAPON",
	"EV_FIRE_WEAPON",

	"EV_USE_ITEM0",
	"EV_USE_ITEM1",
	"EV_USE_ITEM2",
	"EV_USE_ITEM3",
	"EV_USE_ITEM4",
	"EV_USE_ITEM5",
	"EV_USE_ITEM6",
	"EV_USE_ITEM7",
	"EV_USE_ITEM8",
	"EV_USE_ITEM9",
	"EV_USE_ITEM10",
	"EV_USE_ITEM11",
	"EV_USE_ITEM12",
	"EV_USE_ITEM13",
	"EV_USE_ITEM14",
	"EV_USE_ITEM15",

	"EV_ITEM_RESPAWN",
	"EV_ITEM_POP",
	"EV_PLAYER_TELEPORT_IN",
	"EV_PLAYER_TELEPORT_OUT",

	"EV_GRENADE_BOUNCE",		// eventParm will be the soundindex

	"EV_GENERAL_SOUND",
	"EV_GLOBAL_SOUND",		// no attenuation
	"EV_GLOBAL_TEAM_SOUND",

	"EV_BULLET_HIT_FLESH",
	"EV_BULLET_HIT_WALL",

	"EV_MISSILE_HIT",
	"EV_MISSILE_MISS",
	"EV_MISSILE_MISS_METAL",
	"EV_RAILTRAIL",
	"EV_SHOTGUN",
	"EV_BULLET",				// otherEntity is the shooter

	"EV_PAIN",
	"EV_DEATH1",
	"EV_DEATH2",
	"EV_DEATH3",
	"EV_OBITUARY",

	"EV_POWERUP_QUAD",
	"EV_POWERUP_BATTLESUIT",
	"EV_POWERUP_REGEN",

	"EV_GIB_PLAYER",			// gib a previously living player
	"EV_SCOREPLUM",			// score plum

//#ifdef MISSIONPACK
	"EV_PROXIMITY_MINE_STICK",
	"EV_PROXIMITY_MINE_TRIGGER",
	"EV_KAMIKAZE",			// kamikaze explodes
	"EV_OBELISKEXPLODE",		// obelisk explodes
	"EV_OBELISKPAIN",		// obelisk pain
	"EV_INVUL_IMPACT",		// invulnerability sphere impact
	"EV_JUICED",				// invulnerability juiced effect
	"EV_LIGHTNINGBOLT",		// lightning bolt bounced of invulnerability sphere
//#endif

	"EV_DEBUG_LINE",
	"EV_STOPLOOPINGSOUND",
	"EV_TAUNT",
	"EV_TAUNT_YES",
	"EV_TAUNT_NO",
	"EV_TAUNT_FOLLOWME",
	"EV_TAUNT_GETFLAG",
	"EV_TAUNT_GUARDBASE",
	"EV_TAUNT_PATROL",

	"EV_EXPLODE",
	"EV_SHARD",
	"EV_EFFECT",
	"EV_SMOKE",
	"EV_SPARKS",
	"EV_SPARKS_ELECTRIC",
	"EV_GUNSPARKS",
	"EV_DUST",
	"EV_EMPTYCLIP",
	"EV_FILL_CLIP",
	"EV_WEAP_OVERHEAT",
	"EV_FIRE_WEAPONB",
	"EV_FIRE_WEAPON_LASTSHOT",
	"EV_NOFIRE_UNDERWATER",
	"EV_VENOM",
	"EV_GRENADE_SUICIDE",
	"EV_WOLFKICK_HIT_FLESH",
	"EV_WOLFKICK_HIT_WALL",
	"EV_WOLFKICK_MISS",
	"EV_FIRE_WEAPON_MG42",
	"EV_RTCW_LEAK",
	"EV_RTCW_RUMBLE",
	"EV_RTCW_BARREL"

};

/*
===============
BG_AddPredictableEventToPlayerstate

Handles the sequence numbers
===============
*/

void	trap_Cvar_VariableStringBuffer( const char *var_name, char *buffer, int bufsize );

void BG_AddPredictableEventToPlayerstate( int newEvent, int eventParm, playerState_t *ps ) {

#ifdef _DEBUG
	{
		char buf[256];
		trap_Cvar_VariableStringBuffer("showevents", buf, sizeof(buf));
		if ( atof(buf) != 0 ) {
#ifdef QAGAME
			Com_Printf(" game event svt %5d -> %5d: num = %20s parm %d\n", ps->pmove_framecount/*ps->commandTime*/, ps->eventSequence, eventnames[newEvent], eventParm);
#else
			Com_Printf("Cgame event svt %5d -> %5d: num = %20s parm %d\n", ps->pmove_framecount/*ps->commandTime*/, ps->eventSequence, eventnames[newEvent], eventParm);
#endif
		}
	}
#endif
	ps->events[ps->eventSequence & (MAX_PS_EVENTS-1)] = newEvent;
	ps->eventParms[ps->eventSequence & (MAX_PS_EVENTS-1)] = eventParm;
	ps->eventSequence++;
}

/*
========================
BG_TouchJumpPad
========================
*/
void BG_TouchJumpPad( playerState_t *ps, entityState_t *jumppad ) {
	vec3_t	angles;
	float p;
	int effectNum;

	// spectators don't use jump pads
	if ( ps->pm_type != PM_NORMAL ) {
		return;
	}

	// flying characters don't hit bounce pads
	if ( ps->powerups[PW_FLIGHT] ) {
		return;
	}

	// if we didn't hit this same jumppad the previous frame
	// then don't play the event sound again if we are in a fat trigger
	if ( ps->jumppad_ent != jumppad->number ) {

		vectoangles( jumppad->origin2, angles);
		p = fabs( AngleNormalize180( angles[PITCH] ) );
		if( p < 45 ) {
			effectNum = 0;
		} else {
			effectNum = 1;
		}
		BG_AddPredictableEventToPlayerstate( EV_JUMP_PAD, effectNum, ps );
	}
	// remember hitting this jumppad this frame
	ps->jumppad_ent = jumppad->number;
	ps->jumppad_frame = ps->pmove_framecount;
	// give the player the velocity from the jumppad
	VectorCopy( jumppad->origin2, ps->velocity );
}

/*
========================
BG_PlayerStateToEntityState

This is done after each set of usercmd_t on the server,
and after local prediction on the client
========================
*/
void BG_PlayerStateToEntityState( playerState_t *ps, entityState_t *s, qboolean snap ) {
	int		i;

	if ( ps->pm_type == PM_INTERMISSION || ps->pm_type == PM_SPECTATOR ) {
		s->eType = ET_INVISIBLE;
	} else if ( ps->stats[STAT_HEALTH] <= GIB_HEALTH ) {
		s->eType = ET_INVISIBLE;
	} else {
		s->eType = ET_PLAYER;
	}

	s->number = ps->clientNum;

	s->pos.trType = TR_INTERPOLATE;
	VectorCopy( ps->origin, s->pos.trBase );
	if ( snap ) {
		SnapVector( s->pos.trBase );
	}
	// set the trDelta for flag direction
	VectorCopy( ps->velocity, s->pos.trDelta );

	s->apos.trType = TR_INTERPOLATE;
	VectorCopy( ps->viewangles, s->apos.trBase );
	if ( snap ) {
		SnapVector( s->apos.trBase );
	}

	s->angles2[YAW] = ps->movementDir;
	s->legsAnim = ps->legsAnim;
	s->torsoAnim = ps->torsoAnim;
	s->clientNum = ps->clientNum;		// ET_PLAYER looks here instead of at number
										// so corpses can also reference the proper config
	s->eFlags = ps->eFlags;
	if ( ps->stats[STAT_HEALTH] <= 0 ) {
		s->eFlags |= EF_DEAD;
	} else {
		s->eFlags &= ~EF_DEAD;
	}

	if ( ps->externalEvent ) {
		s->event = ps->externalEvent;
		s->eventParm = ps->externalEventParm;
	} else if ( ps->entityEventSequence < ps->eventSequence ) {
		int		seq;

		if ( ps->entityEventSequence < ps->eventSequence - MAX_PS_EVENTS) {
			ps->entityEventSequence = ps->eventSequence - MAX_PS_EVENTS;
		}
		seq = ps->entityEventSequence & (MAX_PS_EVENTS-1);
		s->event = ps->events[ seq ] | ( ( ps->entityEventSequence & 3 ) << 8 );
		s->eventParm = ps->eventParms[ seq ];
		ps->entityEventSequence++;
	}

	s->weapon = ps->weapon;
	s->groundEntityNum = ps->groundEntityNum;

	s->powerups = 0;
	for ( i = 0 ; i < MAX_POWERUPS ; i++ ) {
		if ( i == PW_NOFATIGUE ) {
			continue;
		}
		if ( ps->powerups[ i ] ) {
			s->powerups |= 1 << i;
		}
	}

	s->loopSound = ps->loopSound;
	s->generic1 = ps->generic1;
}

/*
========================
BG_PlayerStateToEntityStateExtraPolate

This is done after each set of usercmd_t on the server,
and after local prediction on the client
========================
*/
void BG_PlayerStateToEntityStateExtraPolate( playerState_t *ps, entityState_t *s, int time, qboolean snap ) {
	int		i;

	if ( ps->pm_type == PM_INTERMISSION || ps->pm_type == PM_SPECTATOR ) {
		s->eType = ET_INVISIBLE;
	} else if ( ps->stats[STAT_HEALTH] <= GIB_HEALTH ) {
		s->eType = ET_INVISIBLE;
	} else {
		s->eType = ET_PLAYER;
	}

	s->number = ps->clientNum;

	s->pos.trType = TR_LINEAR_STOP;
	VectorCopy( ps->origin, s->pos.trBase );
	if ( snap ) {
		SnapVector( s->pos.trBase );
	}
	// set the trDelta for flag direction and linear prediction
	VectorCopy( ps->velocity, s->pos.trDelta );
	// set the time for linear prediction
	s->pos.trTime = time;
	// set maximum extra polation time
	s->pos.trDuration = 50; // 1000 / sv_fps (default = 20)

	s->apos.trType = TR_INTERPOLATE;
	VectorCopy( ps->viewangles, s->apos.trBase );
	if ( snap ) {
		SnapVector( s->apos.trBase );
	}

	s->angles2[YAW] = ps->movementDir;
	s->legsAnim = ps->legsAnim;
	s->torsoAnim = ps->torsoAnim;
	s->clientNum = ps->clientNum;		// ET_PLAYER looks here instead of at number
										// so corpses can also reference the proper config
	s->eFlags = ps->eFlags;
	if ( ps->stats[STAT_HEALTH] <= 0 ) {
		s->eFlags |= EF_DEAD;
	} else {
		s->eFlags &= ~EF_DEAD;
	}

	if ( ps->externalEvent ) {
		s->event = ps->externalEvent;
		s->eventParm = ps->externalEventParm;
	} else if ( ps->entityEventSequence < ps->eventSequence ) {
		int		seq;

		if ( ps->entityEventSequence < ps->eventSequence - MAX_PS_EVENTS) {
			ps->entityEventSequence = ps->eventSequence - MAX_PS_EVENTS;
		}
		seq = ps->entityEventSequence & (MAX_PS_EVENTS-1);
		s->event = ps->events[ seq ] | ( ( ps->entityEventSequence & 3 ) << 8 );
		s->eventParm = ps->eventParms[ seq ];
		ps->entityEventSequence++;
	}

	s->weapon = ps->weapon;
	s->groundEntityNum = ps->groundEntityNum;

	s->powerups = 0;
	for ( i = 0 ; i < MAX_POWERUPS ; i++ ) {
		if ( i == PW_NOFATIGUE ) {
			continue;
		}
		if ( ps->powerups[ i ] ) {
			s->powerups |= 1 << i;
		}
	}

	s->loopSound = ps->loopSound;
	s->generic1 = ps->generic1;
}
