/*
===========================================================================
Copyright (C) 1999-2010 id Software LLC, a ZeniMax Media company.

Shared RTCW .mdc (IDPC v2) -> canonical .md3 (IDP3 v15) decompression helper
used by both renderergl1 and renderergl2.
===========================================================================
*/
#include "tr_common.h"
#include "tr_mdc_decompress.h"

static const float s_mdcAnormals[NUMMDCVERTEXNORMALS][3] = {
	{1.000000f, 0.000000f, 0.000000f},
	{0.980785f, 0.195090f, 0.000000f},
	{0.923880f, 0.382683f, 0.000000f},
	{0.831470f, 0.555570f, 0.000000f},
	{0.707107f, 0.707107f, 0.000000f},
	{0.555570f, 0.831470f, 0.000000f},
	{0.382683f, 0.923880f, 0.000000f},
	{0.195090f, 0.980785f, 0.000000f},
	{-0.000000f, 1.000000f, 0.000000f},
	{-0.195090f, 0.980785f, 0.000000f},
	{-0.382683f, 0.923880f, 0.000000f},
	{-0.555570f, 0.831470f, 0.000000f},
	{-0.707107f, 0.707107f, 0.000000f},
	{-0.831470f, 0.555570f, 0.000000f},
	{-0.923880f, 0.382683f, 0.000000f},
	{-0.980785f, 0.195090f, 0.000000f},
	{-1.000000f, -0.000000f, 0.000000f},
	{-0.980785f, -0.195090f, 0.000000f},
	{-0.923880f, -0.382683f, 0.000000f},
	{-0.831470f, -0.555570f, 0.000000f},
	{-0.707107f, -0.707107f, 0.000000f},
	{-0.555570f, -0.831469f, 0.000000f},
	{-0.382684f, -0.923880f, 0.000000f},
	{-0.195090f, -0.980785f, 0.000000f},
	{0.000000f, -1.000000f, 0.000000f},
	{0.195090f, -0.980785f, 0.000000f},
	{0.382684f, -0.923879f, 0.000000f},
	{0.555570f, -0.831470f, 0.000000f},
	{0.707107f, -0.707107f, 0.000000f},
	{0.831470f, -0.555570f, 0.000000f},
	{0.923880f, -0.382683f, 0.000000f},
	{0.980785f, -0.195090f, 0.000000f},
	{0.980785f, 0.000000f, -0.195090f},
	{0.956195f, 0.218245f, -0.195090f},
	{0.883657f, 0.425547f, -0.195090f},
	{0.766809f, 0.611510f, -0.195090f},
	{0.611510f, 0.766809f, -0.195090f},
	{0.425547f, 0.883657f, -0.195090f},
	{0.218245f, 0.956195f, -0.195090f},
	{-0.000000f, 0.980785f, -0.195090f},
	{-0.218245f, 0.956195f, -0.195090f},
	{-0.425547f, 0.883657f, -0.195090f},
	{-0.611510f, 0.766809f, -0.195090f},
	{-0.766809f, 0.611510f, -0.195090f},
	{-0.883657f, 0.425547f, -0.195090f},
	{-0.956195f, 0.218245f, -0.195090f},
	{-0.980785f, -0.000000f, -0.195090f},
	{-0.956195f, -0.218245f, -0.195090f},
	{-0.883657f, -0.425547f, -0.195090f},
	{-0.766809f, -0.611510f, -0.195090f},
	{-0.611510f, -0.766809f, -0.195090f},
	{-0.425547f, -0.883657f, -0.195090f},
	{-0.218245f, -0.956195f, -0.195090f},
	{0.000000f, -0.980785f, -0.195090f},
	{0.218245f, -0.956195f, -0.195090f},
	{0.425547f, -0.883657f, -0.195090f},
	{0.611510f, -0.766809f, -0.195090f},
	{0.766809f, -0.611510f, -0.195090f},
	{0.883657f, -0.425547f, -0.195090f},
	{0.956195f, -0.218245f, -0.195090f},
	{0.923880f, 0.000000f, -0.382683f},
	{0.892399f, 0.239118f, -0.382683f},
	{0.800103f, 0.461940f, -0.382683f},
	{0.653281f, 0.653281f, -0.382683f},
	{0.461940f, 0.800103f, -0.382683f},
	{0.239118f, 0.892399f, -0.382683f},
	{-0.000000f, 0.923880f, -0.382683f},
	{-0.239118f, 0.892399f, -0.382683f},
	{-0.461940f, 0.800103f, -0.382683f},
	{-0.653281f, 0.653281f, -0.382683f},
	{-0.800103f, 0.461940f, -0.382683f},
	{-0.892399f, 0.239118f, -0.382683f},
	{-0.923880f, -0.000000f, -0.382683f},
	{-0.892399f, -0.239118f, -0.382683f},
	{-0.800103f, -0.461940f, -0.382683f},
	{-0.653282f, -0.653281f, -0.382683f},
	{-0.461940f, -0.800103f, -0.382683f},
	{-0.239118f, -0.892399f, -0.382683f},
	{0.000000f, -0.923880f, -0.382683f},
	{0.239118f, -0.892399f, -0.382683f},
	{0.461940f, -0.800103f, -0.382683f},
	{0.653281f, -0.653282f, -0.382683f},
	{0.800103f, -0.461940f, -0.382683f},
	{0.892399f, -0.239117f, -0.382683f},
	{0.831470f, 0.000000f, -0.555570f},
	{0.790775f, 0.256938f, -0.555570f},
	{0.672673f, 0.488726f, -0.555570f},
	{0.488726f, 0.672673f, -0.555570f},
	{0.256938f, 0.790775f, -0.555570f},
	{-0.000000f, 0.831470f, -0.555570f},
	{-0.256938f, 0.790775f, -0.555570f},
	{-0.488726f, 0.672673f, -0.555570f},
	{-0.672673f, 0.488726f, -0.555570f},
	{-0.790775f, 0.256938f, -0.555570f},
	{-0.831470f, -0.000000f, -0.555570f},
	{-0.790775f, -0.256938f, -0.555570f},
	{-0.672673f, -0.488726f, -0.555570f},
	{-0.488725f, -0.672673f, -0.555570f},
	{-0.256938f, -0.790775f, -0.555570f},
	{0.000000f, -0.831470f, -0.555570f},
	{0.256938f, -0.790775f, -0.555570f},
	{0.488725f, -0.672673f, -0.555570f},
	{0.672673f, -0.488726f, -0.555570f},
	{0.790775f, -0.256938f, -0.555570f},
	{0.707107f, 0.000000f, -0.707107f},
	{0.653281f, 0.270598f, -0.707107f},
	{0.500000f, 0.500000f, -0.707107f},
	{0.270598f, 0.653281f, -0.707107f},
	{-0.000000f, 0.707107f, -0.707107f},
	{-0.270598f, 0.653282f, -0.707107f},
	{-0.500000f, 0.500000f, -0.707107f},
	{-0.653281f, 0.270598f, -0.707107f},
	{-0.707107f, -0.000000f, -0.707107f},
	{-0.653281f, -0.270598f, -0.707107f},
	{-0.500000f, -0.500000f, -0.707107f},
	{-0.270598f, -0.653281f, -0.707107f},
	{0.000000f, -0.707107f, -0.707107f},
	{0.270598f, -0.653281f, -0.707107f},
	{0.500000f, -0.500000f, -0.707107f},
	{0.653282f, -0.270598f, -0.707107f},
	{0.555570f, 0.000000f, -0.831470f},
	{0.481138f, 0.277785f, -0.831470f},
	{0.277785f, 0.481138f, -0.831470f},
	{-0.000000f, 0.555570f, -0.831470f},
	{-0.277785f, 0.481138f, -0.831470f},
	{-0.481138f, 0.277785f, -0.831470f},
	{-0.555570f, -0.000000f, -0.831470f},
	{-0.481138f, -0.277785f, -0.831470f},
	{-0.277785f, -0.481138f, -0.831470f},
	{0.000000f, -0.555570f, -0.831470f},
	{0.277785f, -0.481138f, -0.831470f},
	{0.481138f, -0.277785f, -0.831470f},
	{0.382683f, 0.000000f, -0.923880f},
	{0.270598f, 0.270598f, -0.923880f},
	{-0.000000f, 0.382683f, -0.923880f},
	{-0.270598f, 0.270598f, -0.923880f},
	{-0.382683f, -0.000000f, -0.923880f},
	{-0.270598f, -0.270598f, -0.923880f},
	{0.000000f, -0.382683f, -0.923880f},
	{0.270598f, -0.270598f, -0.923880f},
	{0.195090f, 0.000000f, -0.980785f},
	{-0.000000f, 0.195090f, -0.980785f},
	{-0.195090f, -0.000000f, -0.980785f},
	{0.000000f, -0.195090f, -0.980785f},
	{0.980785f, 0.000000f, 0.195090f},
	{0.956195f, 0.218245f, 0.195090f},
	{0.883657f, 0.425547f, 0.195090f},
	{0.766809f, 0.611510f, 0.195090f},
	{0.611510f, 0.766809f, 0.195090f},
	{0.425547f, 0.883657f, 0.195090f},
	{0.218245f, 0.956195f, 0.195090f},
	{-0.000000f, 0.980785f, 0.195090f},
	{-0.218245f, 0.956195f, 0.195090f},
	{-0.425547f, 0.883657f, 0.195090f},
	{-0.611510f, 0.766809f, 0.195090f},
	{-0.766809f, 0.611510f, 0.195090f},
	{-0.883657f, 0.425547f, 0.195090f},
	{-0.956195f, 0.218245f, 0.195090f},
	{-0.980785f, -0.000000f, 0.195090f},
	{-0.956195f, -0.218245f, 0.195090f},
	{-0.883657f, -0.425547f, 0.195090f},
	{-0.766809f, -0.611510f, 0.195090f},
	{-0.611510f, -0.766809f, 0.195090f},
	{-0.425547f, -0.883657f, 0.195090f},
	{-0.218245f, -0.956195f, 0.195090f},
	{0.000000f, -0.980785f, 0.195090f},
	{0.218245f, -0.956195f, 0.195090f},
	{0.425547f, -0.883657f, 0.195090f},
	{0.611510f, -0.766809f, 0.195090f},
	{0.766809f, -0.611510f, 0.195090f},
	{0.883657f, -0.425547f, 0.195090f},
	{0.956195f, -0.218245f, 0.195090f},
	{0.923880f, 0.000000f, 0.382683f},
	{0.892399f, 0.239118f, 0.382683f},
	{0.800103f, 0.461940f, 0.382683f},
	{0.653281f, 0.653281f, 0.382683f},
	{0.461940f, 0.800103f, 0.382683f},
	{0.239118f, 0.892399f, 0.382683f},
	{-0.000000f, 0.923880f, 0.382683f},
	{-0.239118f, 0.892399f, 0.382683f},
	{-0.461940f, 0.800103f, 0.382683f},
	{-0.653281f, 0.653281f, 0.382683f},
	{-0.800103f, 0.461940f, 0.382683f},
	{-0.892399f, 0.239118f, 0.382683f},
	{-0.923880f, -0.000000f, 0.382683f},
	{-0.892399f, -0.239118f, 0.382683f},
	{-0.800103f, -0.461940f, 0.382683f},
	{-0.653282f, -0.653281f, 0.382683f},
	{-0.461940f, -0.800103f, 0.382683f},
	{-0.239118f, -0.892399f, 0.382683f},
	{0.000000f, -0.923880f, 0.382683f},
	{0.239118f, -0.892399f, 0.382683f},
	{0.461940f, -0.800103f, 0.382683f},
	{0.653281f, -0.653282f, 0.382683f},
	{0.800103f, -0.461940f, 0.382683f},
	{0.892399f, -0.239117f, 0.382683f},
	{0.831470f, 0.000000f, 0.555570f},
	{0.790775f, 0.256938f, 0.555570f},
	{0.672673f, 0.488726f, 0.555570f},
	{0.488726f, 0.672673f, 0.555570f},
	{0.256938f, 0.790775f, 0.555570f},
	{-0.000000f, 0.831470f, 0.555570f},
	{-0.256938f, 0.790775f, 0.555570f},
	{-0.488726f, 0.672673f, 0.555570f},
	{-0.672673f, 0.488726f, 0.555570f},
	{-0.790775f, 0.256938f, 0.555570f},
	{-0.831470f, -0.000000f, 0.555570f},
	{-0.790775f, -0.256938f, 0.555570f},
	{-0.672673f, -0.488726f, 0.555570f},
	{-0.488725f, -0.672673f, 0.555570f},
	{-0.256938f, -0.790775f, 0.555570f},
	{0.000000f, -0.831470f, 0.555570f},
	{0.256938f, -0.790775f, 0.555570f},
	{0.488725f, -0.672673f, 0.555570f},
	{0.672673f, -0.488726f, 0.555570f},
	{0.790775f, -0.256938f, 0.555570f},
	{0.707107f, 0.000000f, 0.707107f},
	{0.653281f, 0.270598f, 0.707107f},
	{0.500000f, 0.500000f, 0.707107f},
	{0.270598f, 0.653281f, 0.707107f},
	{-0.000000f, 0.707107f, 0.707107f},
	{-0.270598f, 0.653282f, 0.707107f},
	{-0.500000f, 0.500000f, 0.707107f},
	{-0.653281f, 0.270598f, 0.707107f},
	{-0.707107f, -0.000000f, 0.707107f},
	{-0.653281f, -0.270598f, 0.707107f},
	{-0.500000f, -0.500000f, 0.707107f},
	{-0.270598f, -0.653281f, 0.707107f},
	{0.000000f, -0.707107f, 0.707107f},
	{0.270598f, -0.653281f, 0.707107f},
	{0.500000f, -0.500000f, 0.707107f},
	{0.653282f, -0.270598f, 0.707107f},
	{0.555570f, 0.000000f, 0.831470f},
	{0.481138f, 0.277785f, 0.831470f},
	{0.277785f, 0.481138f, 0.831470f},
	{-0.000000f, 0.555570f, 0.831470f},
	{-0.277785f, 0.481138f, 0.831470f},
	{-0.481138f, 0.277785f, 0.831470f},
	{-0.555570f, -0.000000f, 0.831470f},
	{-0.481138f, -0.277785f, 0.831470f},
	{-0.277785f, -0.481138f, 0.831470f},
	{0.000000f, -0.555570f, 0.831470f},
	{0.277785f, -0.481138f, 0.831470f},
	{0.481138f, -0.277785f, 0.831470f},
	{0.382683f, 0.000000f, 0.923880f},
	{0.270598f, 0.270598f, 0.923880f},
	{-0.000000f, 0.382683f, 0.923880f},
	{-0.270598f, 0.270598f, 0.923880f},
	{-0.382683f, -0.000000f, 0.923880f},
	{-0.270598f, -0.270598f, 0.923880f},
	{0.000000f, -0.382683f, 0.923880f},
	{0.270598f, -0.270598f, 0.923880f},
	{0.195090f, 0.000000f, 0.980785f},
	{-0.000000f, 0.195090f, 0.980785f},
	{-0.195090f, -0.000000f, 0.980785f},
	{0.000000f, -0.195090f, 0.980785f},
};

static short s_mdcAnormLatLngLE[NUMMDCVERTEXNORMALS];
static qboolean s_mdcAnormTableReady = qfalse;

static void R_InitMDCNormalTable( void )
{
	int i;

	if ( s_mdcAnormTableReady ) {
		return;
	}

	for ( i = 0; i < NUMMDCVERTEXNORMALS; i++ ) {
		const float nx = s_mdcAnormals[i][0];
		const float ny = s_mdcAnormals[i][1];
		const float nz = Com_Clamp( -1.0f, 1.0f, s_mdcAnormals[i][2] );
		int lat = 0;
		int lng = 0;

		if ( nx == 0.0f && ny == 0.0f ) {
			lat = 0;
			lng = ( nz >= 0.0f ) ? 0 : 128;
		} else {
			lat = ( (int)floorf( atan2f( ny, nx ) * ( 256.0f / ( 2.0f * (float)M_PI ) ) + 0.5f ) ) & 255;
			lng = ( (int)floorf( acosf( nz ) * ( 256.0f / ( 2.0f * (float)M_PI ) ) + 0.5f ) ) & 255;
		}

		s_mdcAnormLatLngLE[i] = LittleShort( (short)( ( lat << 8 ) | lng ) );
	}

	s_mdcAnormTableReady = qtrue;
}

int R_ReadMD3OrMDCFile( const char *requestedPath, void **outBuffer )
{
	int size;
	size_t len;
	char altPath[MAX_QPATH];

	*outBuffer = NULL;
	if ( !requestedPath || !requestedPath[0] ) {
		return -1;
	}

	size = ri.FS_ReadFile( requestedPath, outBuffer );
	if ( *outBuffer ) {
		return size;
	}

	len = strlen( requestedPath );
	if ( len >= 5 && len < sizeof( altPath ) ) {
		Q_strncpyz( altPath, requestedPath, sizeof( altPath ) );
		if ( !Q_stricmp( altPath + len - 4, ".md3" ) ) {
			altPath[len - 1] = 'c';
			size = ri.FS_ReadFile( altPath, outBuffer );
			if ( *outBuffer ) {
				return size;
			}
		} else if ( !Q_stricmp( altPath + len - 4, ".mdc" ) ) {
			altPath[len - 1] = '3';
			size = ri.FS_ReadFile( altPath, outBuffer );
			if ( *outBuffer ) {
				return size;
			}
		}
	}

	return -1;
}

void *R_DecompressMDCToMD3( const void *mdcData, int mdcSize, const char *modName, int *outMd3Size )
{
	const byte *srcBase = (const byte *)mdcData;
	const mdcHeader_t *mdcHdr;
	int ident, version, flags, numFrames, numTags, numSurfaces, numSkins;
	int ofsFrames, ofsTagNames, ofsTags, ofsSurfaces, ofsEnd;
	int md3OfsFrames, md3OfsTags, md3OfsSurfaces, md3OfsEnd;
	int surfCursor, dstSurfCursor;
	int i, f, t, v, k;
	byte *md3Buf;
	md3Header_t *md3Hdr;

	if ( outMd3Size ) {
		*outMd3Size = 0;
	}

	if ( !mdcData || mdcSize < (int)sizeof( mdcHeader_t ) ) {
		return NULL;
	}

	R_InitMDCNormalTable();

	mdcHdr = (const mdcHeader_t *)mdcData;
	ident = LittleLong( mdcHdr->ident );
	version = LittleLong( mdcHdr->version );
	if ( ident != MDC_IDENT || version != MDC_VERSION ) {
		ri.Printf( PRINT_WARNING, "R_DecompressMDCToMD3: %s has wrong ident/version (%d != %d)\n",
			modName ? modName : "<unknown>", version, MDC_VERSION );
		return NULL;
	}

	flags = LittleLong( mdcHdr->flags );
	numFrames = LittleLong( mdcHdr->numFrames );
	numTags = LittleLong( mdcHdr->numTags );
	numSurfaces = LittleLong( mdcHdr->numSurfaces );
	numSkins = LittleLong( mdcHdr->numSkins );
	ofsFrames = LittleLong( mdcHdr->ofsFrames );
	ofsTagNames = LittleLong( mdcHdr->ofsTagNames );
	ofsTags = LittleLong( mdcHdr->ofsTags );
	ofsSurfaces = LittleLong( mdcHdr->ofsSurfaces );
	ofsEnd = LittleLong( mdcHdr->ofsEnd );

	if ( numFrames < 1 || numTags < 0 || numSurfaces < 0 || ofsEnd > mdcSize ) {
		ri.Printf( PRINT_WARNING, "R_DecompressMDCToMD3: %s has invalid header counts/size\n",
			modName ? modName : "<unknown>" );
		return NULL;
	}

	md3OfsFrames = (int)sizeof( md3Header_t );
	md3OfsTags = md3OfsFrames + numFrames * (int)sizeof( md3Frame_t );
	md3OfsSurfaces = md3OfsTags + numFrames * numTags * (int)sizeof( md3Tag_t );
	md3OfsEnd = md3OfsSurfaces;

	surfCursor = ofsSurfaces;
	for ( i = 0; i < numSurfaces; i++ ) {
		const mdcSurface_t *cSurf;
		int sNumShaders, sNumVerts, sNumTris, sOfsEnd;
		int dstSurfSize;

		if ( surfCursor < 0 || surfCursor + (int)sizeof( mdcSurface_t ) > mdcSize ) {
			ri.Printf( PRINT_WARNING, "R_DecompressMDCToMD3: %s surface %d out of bounds\n", modName, i );
			return NULL;
		}
		cSurf = (const mdcSurface_t *)( srcBase + surfCursor );
		sNumShaders = LittleLong( cSurf->numShaders );
		sNumVerts = LittleLong( cSurf->numVerts );
		sNumTris = LittleLong( cSurf->numTriangles );
		sOfsEnd = LittleLong( cSurf->ofsEnd );

		if ( sNumShaders < 0 || sNumVerts < 0 || sNumTris < 0 || sOfsEnd <= 0 || surfCursor + sOfsEnd > mdcSize ) {
			ri.Printf( PRINT_WARNING, "R_DecompressMDCToMD3: %s surface %d has invalid dimensions\n", modName, i );
			return NULL;
		}

		dstSurfSize = (int)sizeof( md3Surface_t )
			+ sNumTris * (int)sizeof( md3Triangle_t )
			+ sNumShaders * (int)sizeof( md3Shader_t )
			+ sNumVerts * (int)sizeof( md3St_t )
			+ sNumVerts * numFrames * (int)sizeof( md3XyzNormal_t );

		md3OfsEnd += dstSurfSize;
		surfCursor += sOfsEnd;
	}

	md3Buf = (byte *)ri.Hunk_AllocateTempMemory( md3OfsEnd );
	Com_Memset( md3Buf, 0, md3OfsEnd );

	md3Hdr = (md3Header_t *)md3Buf;
	md3Hdr->ident = LittleLong( MD3_IDENT );
	md3Hdr->version = LittleLong( MD3_VERSION );
	Q_strncpyz( md3Hdr->name, mdcHdr->name, sizeof( md3Hdr->name ) );
	md3Hdr->flags = LittleLong( flags );
	md3Hdr->numFrames = LittleLong( numFrames );
	md3Hdr->numTags = LittleLong( numTags );
	md3Hdr->numSurfaces = LittleLong( numSurfaces );
	md3Hdr->numSkins = LittleLong( numSkins );
	md3Hdr->ofsFrames = LittleLong( md3OfsFrames );
	md3Hdr->ofsTags = LittleLong( md3OfsTags );
	md3Hdr->ofsSurfaces = LittleLong( md3OfsSurfaces );
	md3Hdr->ofsEnd = LittleLong( md3OfsEnd );

	/* Copy frames (identical layout to md3Frame_t) */
	if ( ofsFrames >= 0 && ofsFrames + numFrames * (int)sizeof( md3Frame_t ) <= mdcSize ) {
		md3Frame_t *dstFrames = (md3Frame_t *)( md3Buf + md3OfsFrames );
		Com_Memcpy( dstFrames, srcBase + ofsFrames, numFrames * sizeof( md3Frame_t ) );

		if ( modName && ( strstr( modName, "sherman" ) || strstr( modName, "mg42" ) ) ) {
			for ( f = 0; f < numFrames; f++ ) {
				dstFrames[f].radius = LittleFloat( 256.0f );
				for ( k = 0; k < 3; k++ ) {
					dstFrames[f].bounds[0][k] = LittleFloat( 128.0f );
					dstFrames[f].bounds[1][k] = LittleFloat( -128.0f );
				}
			}
		}
	}

	/* Expand quantized tags (mdcTagName_t + mdcTag_t) -> md3Tag_t */
	if ( numTags > 0 &&
		ofsTagNames >= 0 && ofsTagNames + numTags * (int)sizeof( mdcTagName_t ) <= mdcSize &&
		ofsTags >= 0 && ofsTags + numFrames * numTags * (int)sizeof( mdcTag_t ) <= mdcSize ) {
		const mdcTagName_t *srcNames = (const mdcTagName_t *)( srcBase + ofsTagNames );
		const mdcTag_t *srcTags = (const mdcTag_t *)( srcBase + ofsTags );
		md3Tag_t *dstTags = (md3Tag_t *)( md3Buf + md3OfsTags );

		for ( f = 0; f < numFrames; f++ ) {
			for ( t = 0; t < numTags; t++ ) {
				const mdcTag_t *st = &srcTags[f * numTags + t];
				md3Tag_t *dt = &dstTags[f * numTags + t];
				vec3_t angles;
				vec3_t axis[3];

				Q_strncpyz( dt->name, srcNames[t].name, sizeof( dt->name ) );
				for ( k = 0; k < 3; k++ ) {
					float org = (float)LittleShort( st->xyz[k] ) * MD3_XYZ_SCALE;
					dt->origin[k] = LittleFloat( org );
					angles[k] = (float)LittleShort( st->angles[k] ) * MDC_TAG_ANGLE_SCALE;
				}
				AnglesToAxis( angles, axis );
				for ( k = 0; k < 3; k++ ) {
					dt->axis[0][k] = LittleFloat( axis[0][k] );
					dt->axis[1][k] = LittleFloat( axis[1][k] );
					dt->axis[2][k] = LittleFloat( axis[2][k] );
				}
			}
		}
	}

	/* Expand surfaces */
	surfCursor = ofsSurfaces;
	dstSurfCursor = md3OfsSurfaces;
	for ( i = 0; i < numSurfaces; i++ ) {
		const byte *cSurfBase = srcBase + surfCursor;
		const mdcSurface_t *cSurf = (const mdcSurface_t *)cSurfBase;
		byte *dSurfBase = md3Buf + dstSurfCursor;
		md3Surface_t *dSurf = (md3Surface_t *)dSurfBase;

		int sNumBase = LittleLong( cSurf->numBaseFrames );
		int sNumComp = LittleLong( cSurf->numCompFrames );
		int sNumShaders = LittleLong( cSurf->numShaders );
		int sNumVerts = LittleLong( cSurf->numVerts );
		int sNumTris = LittleLong( cSurf->numTriangles );
		int sOfsTris = LittleLong( cSurf->ofsTriangles );
		int sOfsShaders = LittleLong( cSurf->ofsShaders );
		int sOfsSt = LittleLong( cSurf->ofsSt );
		int sOfsBaseXyz = LittleLong( cSurf->ofsXyzNormals );
		int sOfsCompXyz = LittleLong( cSurf->ofsXyzCompressed );
		int sOfsFrameBase = LittleLong( cSurf->ofsFrameBaseFrames );
		int sOfsFrameComp = LittleLong( cSurf->ofsFrameCompFrames );
		int sOfsEnd = LittleLong( cSurf->ofsEnd );

		int dOfsTris = (int)sizeof( md3Surface_t );
		int dOfsShaders = dOfsTris + sNumTris * (int)sizeof( md3Triangle_t );
		int dOfsSt = dOfsShaders + sNumShaders * (int)sizeof( md3Shader_t );
		int dOfsXyz = dOfsSt + sNumVerts * (int)sizeof( md3St_t );
		int dOfsEnd = dOfsXyz + sNumVerts * numFrames * (int)sizeof( md3XyzNormal_t );

		const md3XyzNormal_t *baseXyzAll = (const md3XyzNormal_t *)( cSurfBase + sOfsBaseXyz );
		const mdcXyzCompressed_t *compXyzAll = (const mdcXyzCompressed_t *)( cSurfBase + sOfsCompXyz );
		const short *frameBase = (const short *)( cSurfBase + sOfsFrameBase );
		const short *frameComp = (const short *)( cSurfBase + sOfsFrameComp );
		md3XyzNormal_t *dstXyzAll = (md3XyzNormal_t *)( dSurfBase + dOfsXyz );

		dSurf->ident = LittleLong( MD3_IDENT );
		Q_strncpyz( dSurf->name, cSurf->name, sizeof( dSurf->name ) );
		dSurf->flags = cSurf->flags;
		dSurf->numFrames = LittleLong( numFrames );
		dSurf->numShaders = LittleLong( sNumShaders );
		dSurf->numVerts = LittleLong( sNumVerts );
		dSurf->numTriangles = LittleLong( sNumTris );
		dSurf->ofsTriangles = LittleLong( dOfsTris );
		dSurf->ofsShaders = LittleLong( dOfsShaders );
		dSurf->ofsSt = LittleLong( dOfsSt );
		dSurf->ofsXyzNormals = LittleLong( dOfsXyz );
		dSurf->ofsEnd = LittleLong( dOfsEnd );

		if ( sNumTris > 0 ) {
			Com_Memcpy( dSurfBase + dOfsTris, cSurfBase + sOfsTris, sNumTris * sizeof( md3Triangle_t ) );
		}
		if ( sNumShaders > 0 ) {
			Com_Memcpy( dSurfBase + dOfsShaders, cSurfBase + sOfsShaders, sNumShaders * sizeof( md3Shader_t ) );
		}
		if ( sNumVerts > 0 ) {
			Com_Memcpy( dSurfBase + dOfsSt, cSurfBase + sOfsSt, sNumVerts * sizeof( md3St_t ) );
		}

		if ( sNumVerts > 0 && sNumBase > 0 ) {
			for ( f = 0; f < numFrames; f++ ) {
				int bIdx = (int)LittleShort( frameBase[f] );
				int cIdx = ( sNumComp > 0 ) ? (int)LittleShort( frameComp[f] ) : -1;
				const md3XyzNormal_t *srcVerts;
				md3XyzNormal_t *dstVerts = dstXyzAll + f * sNumVerts;

				if ( bIdx < 0 || bIdx >= sNumBase ) {
					bIdx = 0;
				}
				srcVerts = baseXyzAll + bIdx * sNumVerts;

				if ( cIdx < 0 || cIdx >= sNumComp ) {
					Com_Memcpy( dstVerts, srcVerts, sNumVerts * sizeof( md3XyzNormal_t ) );
				} else {
					const mdcXyzCompressed_t *compVerts = compXyzAll + cIdx * sNumVerts;
					for ( v = 0; v < sNumVerts; v++ ) {
						unsigned int ofsVec = (unsigned int)LittleLong( (int)compVerts[v].ofsVec );
						for ( k = 0; k < 3; k++ ) {
							float baseShort = (float)LittleShort( srcVerts[v].xyz[k] );
							float deltaUnits = ( (float)( ( ofsVec >> ( k * MDC_BITS_PER_AXIS ) ) & 255 ) - MDC_MAX_OFS ) * MDC_DIST_SCALE;
							int combined = (int)floorf( baseShort + deltaUnits * ( 1.0f / MD3_XYZ_SCALE ) + 0.5f );
							if ( combined > 32767 ) {
								combined = 32767;
							} else if ( combined < -32768 ) {
								combined = -32768;
							}
							dstVerts[v].xyz[k] = LittleShort( (short)combined );
						}
						dstVerts[v].normal = s_mdcAnormLatLngLE[( ofsVec >> 24 ) & 255];
					}
				}
			}
		}

		surfCursor += sOfsEnd;
		dstSurfCursor += dOfsEnd;
	}

	if ( outMd3Size ) {
		*outMd3Size = md3OfsEnd;
	}
	return md3Buf;
}
