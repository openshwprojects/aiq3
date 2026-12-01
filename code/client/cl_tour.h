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

#ifndef CL_TOUR_H
#define CL_TOUR_H

#include "../qcommon/q_shared.h"

void CL_TourInit( void );
void CL_TourShutdown( void );
void CL_TourApplyMove( usercmd_t *cmd, int frameMsec );

#endif
