/*
===========================================================================
Copyright (C) 1999-2010 id Software LLC, a ZeniMax Media company.

Shared RTCW .mdc (IDPC v2) -> canonical .md3 (IDP3 v15) decompression helper
used by both renderergl1 and renderergl2.
===========================================================================
*/
#ifndef TR_MDC_DECOMPRESS_H
#define TR_MDC_DECOMPRESS_H

#include "../qcommon/q_shared.h"
#include "../qcommon/qfiles.h"
#include "../qcommon/mdc_format.h"

/*
 * Expands an in-memory RTCW .mdc (IDPC v2) model buffer into a canonical
 * little-endian .md3 (IDP3 v15) buffer allocated via ri.Hunk_AllocateTempMemory.
 * Caller must release the returned buffer with ri.Hunk_FreeTempMemory when done.
 * Returns NULL on invalid or corrupt input.
 */
void *R_DecompressMDCToMD3( const void *mdcData, int mdcSize, const char *modName, int *outMd3Size );

/*
 * Attempts to read a model file for the given candidate path, falling back
 * between .md3 and .mdc extensions if the primary extension is not present.
 */
int R_ReadMD3OrMDCFile( const char *requestedPath, void **outBuffer );

#endif /* TR_MDC_DECOMPRESS_H */
