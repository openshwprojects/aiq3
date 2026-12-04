/*
===========================================================================
Copyright (C) 1999-2010 id Software LLC, a ZeniMax Media company.

RTCW .camera spline parser, velocity integrator, and cutscene controller
for cgame (pure C89, native DLL + QVM compatible).
===========================================================================
*/

#ifndef CG_CAMERA_H
#define CG_CAMERA_H

#include "../qcommon/q_shared.h"

void CG_SetScreenFade( float targetAlpha, int startTime, int duration );
void CG_ClearCameraState( void );
void CG_StartCamera( const char *name, qboolean startBlack );
void CG_StopCamera( void );
qboolean CG_GetCameraInfo( int time, vec3_t origin, vec3_t angles, float *fov );
void CG_Camera_f( void );
void CG_Fade_f( void );

#endif
