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
// tr_image_dds_s3tc.c -- CPU decoder for DXT1/DXT3/DXT5 compressed .dds images
// (Call of Duty ships most of its textures this way). Produces the canonical
// 32 bit RGBA image used by the renderers' generic image loaders; renderergl2
// keeps uploading DDS files compressed through its own R_LoadDDS.

#include "tr_common.h"

#define DDS_HEADER_SIZE			128		// "DDS " magic + 124 byte DDSURFACEDESC2
#define DDS_OFS_HEIGHT			12
#define DDS_OFS_WIDTH			16
#define DDS_OFS_PF_FLAGS		80
#define DDS_OFS_PF_FOURCC		84
#define DDS_PF_FOURCC			0x4

#define DDS_FOURCC( a, b, c, d )	( (unsigned)(a) | ( (unsigned)(b) << 8 ) | ( (unsigned)(c) << 16 ) | ( (unsigned)(d) << 24 ) )

static unsigned DDS_ReadU32( const byte *p ) {
	return (unsigned)p[0] | ( (unsigned)p[1] << 8 ) | ( (unsigned)p[2] << 16 ) | ( (unsigned)p[3] << 24 );
}

/*
=================
DDS_DecodeColorBlock

Decodes the 8 byte color part of a DXT block into 16 RGBA texels.
=================
*/
static void DDS_DecodeColorBlock( const byte *block, byte out[16][4], qboolean dxt1 ) {
	unsigned	c0 = block[0] | ( block[1] << 8 );
	unsigned	c1 = block[2] | ( block[3] << 8 );
	unsigned	bits = DDS_ReadU32( block + 4 );
	byte		palette[4][4];
	int			i;

	palette[0][0] = ( ( c0 >> 11 ) & 31 ) * 255 / 31;
	palette[0][1] = ( ( c0 >> 5 ) & 63 ) * 255 / 63;
	palette[0][2] = ( c0 & 31 ) * 255 / 31;
	palette[0][3] = 255;
	palette[1][0] = ( ( c1 >> 11 ) & 31 ) * 255 / 31;
	palette[1][1] = ( ( c1 >> 5 ) & 63 ) * 255 / 63;
	palette[1][2] = ( c1 & 31 ) * 255 / 31;
	palette[1][3] = 255;

	if ( c0 > c1 || !dxt1 ) {
		for ( i = 0; i < 3; i++ ) {
			palette[2][i] = ( 2 * palette[0][i] + palette[1][i] ) / 3;
			palette[3][i] = ( palette[0][i] + 2 * palette[1][i] ) / 3;
		}
		palette[2][3] = palette[3][3] = 255;
	} else {
		// DXT1 three color mode with transparent black
		for ( i = 0; i < 3; i++ ) {
			palette[2][i] = ( palette[0][i] + palette[1][i] ) / 2;
			palette[3][i] = 0;
		}
		palette[2][3] = 255;
		palette[3][3] = 0;
	}

	for ( i = 0; i < 16; i++ ) {
		const byte *c = palette[( bits >> ( i * 2 ) ) & 3];
		out[i][0] = c[0];
		out[i][1] = c[1];
		out[i][2] = c[2];
		out[i][3] = c[3];
	}
}

/*
=================
DDS_DecodeExplicitAlpha (DXT3)
=================
*/
static void DDS_DecodeExplicitAlpha( const byte *block, byte out[16][4] ) {
	int i;

	for ( i = 0; i < 16; i++ ) {
		int nibble = ( block[i >> 1] >> ( ( i & 1 ) * 4 ) ) & 15;
		out[i][3] = nibble * 17;
	}
}

/*
=================
DDS_DecodeInterpolatedAlpha (DXT5)
=================
*/
static void DDS_DecodeInterpolatedAlpha( const byte *block, byte out[16][4] ) {
	int		a0 = block[0], a1 = block[1];
	int		palette[8];
	int		i;

	palette[0] = a0;
	palette[1] = a1;
	if ( a0 > a1 ) {
		for ( i = 1; i < 7; i++ ) {
			palette[i + 1] = ( ( 7 - i ) * a0 + i * a1 ) / 7;
		}
	} else {
		for ( i = 1; i < 5; i++ ) {
			palette[i + 1] = ( ( 5 - i ) * a0 + i * a1 ) / 5;
		}
		palette[6] = 0;
		palette[7] = 255;
	}

	for ( i = 0; i < 16; i++ ) {
		int bit = i * 3;
		int byteOfs = 2 + ( bit >> 3 );
		int shift = bit & 7;
		int code = block[byteOfs] >> shift;
		if ( shift > 5 ) {
			code |= block[byteOfs + 1] << ( 8 - shift );
		}
		out[i][3] = palette[code & 7];
	}
}

/*
=================
R_LoadDDSDecompressed

Loads the top mip level of a DXT1/DXT3/DXT5 .dds file as RGBA.
=================
*/
void R_LoadDDSDecompressed( const char *name, byte **pic, int *width, int *height ) {
	union {
		byte	*b;
		void	*v;
	} buffer;
	int			length, w, h, bx, by, blockBytes, blocksWide, blocksHigh;
	unsigned	fourCC;
	const byte	*data;
	byte		*out;

	*pic = NULL;
	if ( width ) {
		*width = 0;
	}
	if ( height ) {
		*height = 0;
	}

	length = ri.FS_ReadFile( name, &buffer.v );
	if ( !buffer.b || length < 0 ) {
		return;
	}

	if ( length < DDS_HEADER_SIZE || DDS_ReadU32( buffer.b ) != DDS_FOURCC( 'D', 'D', 'S', ' ' ) ) {
		ri.Printf( PRINT_WARNING, "R_LoadDDSDecompressed: %s is not a DDS file\n", name );
		ri.FS_FreeFile( buffer.v );
		return;
	}

	h = (int)DDS_ReadU32( buffer.b + DDS_OFS_HEIGHT );
	w = (int)DDS_ReadU32( buffer.b + DDS_OFS_WIDTH );
	fourCC = DDS_ReadU32( buffer.b + DDS_OFS_PF_FOURCC );

	if ( !( DDS_ReadU32( buffer.b + DDS_OFS_PF_FLAGS ) & DDS_PF_FOURCC ) ||
		( fourCC != DDS_FOURCC( 'D', 'X', 'T', '1' ) && fourCC != DDS_FOURCC( 'D', 'X', 'T', '3' ) &&
		  fourCC != DDS_FOURCC( 'D', 'X', 'T', '5' ) ) ) {
		ri.Printf( PRINT_WARNING, "R_LoadDDSDecompressed: %s uses an unsupported pixel format\n", name );
		ri.FS_FreeFile( buffer.v );
		return;
	}

	blockBytes = ( fourCC == DDS_FOURCC( 'D', 'X', 'T', '1' ) ) ? 8 : 16;
	blocksWide = ( w + 3 ) / 4;
	blocksHigh = ( h + 3 ) / 4;
	if ( w <= 0 || h <= 0 || w > 8192 || h > 8192 ||
		length - DDS_HEADER_SIZE < blocksWide * blocksHigh * blockBytes ) {
		ri.Printf( PRINT_WARNING, "R_LoadDDSDecompressed: %s has a bad size (%ix%i)\n", name, w, h );
		ri.FS_FreeFile( buffer.v );
		return;
	}

	out = ri.Malloc( w * h * 4 );
	data = buffer.b + DDS_HEADER_SIZE;

	for ( by = 0; by < blocksHigh; by++ ) {
		for ( bx = 0; bx < blocksWide; bx++, data += blockBytes ) {
			byte	texels[16][4];
			int		x, y;

			if ( fourCC == DDS_FOURCC( 'D', 'X', 'T', '1' ) ) {
				DDS_DecodeColorBlock( data, texels, qtrue );
			} else {
				DDS_DecodeColorBlock( data + 8, texels, qfalse );
				if ( fourCC == DDS_FOURCC( 'D', 'X', 'T', '3' ) ) {
					DDS_DecodeExplicitAlpha( data, texels );
				} else {
					DDS_DecodeInterpolatedAlpha( data, texels );
				}
			}

			for ( y = 0; y < 4; y++ ) {
				int py = by * 4 + y;
				if ( py >= h ) {
					break;
				}
				for ( x = 0; x < 4; x++ ) {
					int px = bx * 4 + x;
					if ( px >= w ) {
						break;
					}
					Com_Memcpy( out + ( py * w + px ) * 4, texels[y * 4 + x], 4 );
				}
			}
		}
	}

	ri.FS_FreeFile( buffer.v );

	*pic = out;
	if ( width ) {
		*width = w;
	}
	if ( height ) {
		*height = h;
	}
}
