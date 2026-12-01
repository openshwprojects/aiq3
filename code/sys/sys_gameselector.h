/*
===========================================================================
Copyright (C) 1999-2005 Id Software, Inc.

This file is part of Quake III Arena source code.

Quake III Arena source code is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the License,
or (at your option) any later version.
===========================================================================
*/

#ifndef SYS_GAMESELECTOR_H
#define SYS_GAMESELECTOR_H

#include "../qcommon/q_shared.h"

typedef struct {
	const char *id;
	const char *title;
	const char *basePath;
	const char *baseGame;
	const char *homeName;
} gameSelectorEntry_t;

int Sys_GetGameSelectorEntryCount( void );
const gameSelectorEntry_t *Sys_GetGameSelectorEntry( int index );
const gameSelectorEntry_t *Sys_FindGameSelectorEntryById( const char *id );
qboolean Sys_GameSelectorPathExists( const gameSelectorEntry_t *entry );
void Sys_PrintGameSelectorEntries( void );
const gameSelectorEntry_t *Sys_PromptGameSelector( void );

const gameSelectorEntry_t *Sys_GetSelectedGameEntry( void );
void Sys_SetSelectedGameEntry( const gameSelectorEntry_t *entry );

#endif
