/* CoD1 compiled XAnim v14: native sparse channels, no format conversion.
 * Layout and loop/index edge cases verified against all 2,947 retail clips.
 * See media/part074 for the independent decoder and format evidence. */
#include "tr_common.h"
#include "tr_xanim.h"

#define XANIM_MAX_FILE_SIZE (16 * 1024 * 1024)
#define XANIM_MAX_TRANSLATION 1048576.0f

typedef struct {
	const byte *data;
	int size, pos;
	qboolean failed;
} xanimReader_t;

static qboolean XAnim_Finite( float value ) {
	floatint_t f;
	f.f = value;
	return ( f.ui & 0x7f800000 ) != 0x7f800000;
}

static const byte *XAnim_Take( xanimReader_t *r, int count ) {
	const byte *p;
	if ( r->failed || count < 0 || count > r->size - r->pos ) {
		r->failed = qtrue;
		return NULL;
	}
	p = r->data + r->pos;
	r->pos += count;
	return p;
}

static int XAnim_U8( xanimReader_t *r ) {
	const byte *p = XAnim_Take( r, 1 );
	return p ? p[0] : 0;
}

static int XAnim_ReadU16( const byte *p ) {
	return p[0] | ( p[1] << 8 );
}

static int XAnim_U16( xanimReader_t *r ) {
	const byte *p = XAnim_Take( r, 2 );
	return p ? XAnim_ReadU16( p ) : 0;
}

static float XAnim_ReadFloat( const byte *p ) {
	floatint_t f;
	f.ui = (unsigned)p[0] | ( (unsigned)p[1] << 8 ) |
		( (unsigned)p[2] << 16 ) | ( (unsigned)p[3] << 24 );
	return f.f;
}

static qboolean XAnim_String( xanimReader_t *r, char out[MAX_QPATH], qboolean allowEmpty ) {
	int n = 0;
	while ( !r->failed ) {
		int c = XAnim_U8( r );
		if ( r->failed ) return qfalse;
		if ( !c ) {
			out[n] = '\0';
			return n > 0 || allowEmpty;
		}
		if ( c < 32 || c > 126 || n >= MAX_QPATH - 1 ) return qfalse;
		out[n++] = (char)c;
	}
	return qfalse;
}

qboolean R_XAnimNormalizeName( const char *name, char out[MAX_QPATH] ) {
	char canonical[MAX_QPATH];
	const char *clip;
	int i, length;
	if ( !out ) return qfalse;
	if ( !name || !name[0] ) { out[0] = '\0'; return qfalse; }
	clip = !Q_stricmpn( name, "xanim/", 6 ) ? name + 6 : name;
	length = strlen( clip );
	if ( length < 1 || length + 6 >= MAX_QPATH || clip[0] == '/' ||
		clip[length - 1] == '/' || strstr( clip, "//" ) ) {
		out[0] = '\0'; return qfalse;
	}
	for ( i = 0; i < length; i++ ) {
		int c = (unsigned char)clip[i];
		if ( !( ( c >= 'a' && c <= 'z' ) || ( c >= 'A' && c <= 'Z' ) ||
			( c >= '0' && c <= '9' ) || c == '_' || c == '-' || c == '/' ) ) {
			out[0] = '\0'; return qfalse;
		}
	}
	Com_sprintf( canonical, sizeof( canonical ), "xanim/%s", clip );
	Q_strlwr( canonical );
	Q_strncpyz( out, canonical, MAX_QPATH );
	return qtrue;
}

static int XAnim_KeyFrame( const byte *data, const xanimTrack_t *track, int key ) {
	if ( track->indexBytes == 1 ) return data[track->indexOffset + key];
	if ( track->indexBytes == 2 ) return XAnim_ReadU16( data + track->indexOffset + 2 * key );
	return key;
}

static qboolean XAnim_Track( xanimReader_t *r, int samples, qboolean rotation,
	qboolean simple, qboolean flip, xanimTrack_t *track ) {
	int i, j, previous = -1, components = rotation ? ( simple ? 1 : 3 ) : 3;
	const byte *values;
	memset( track, 0, sizeof( *track ) );
	track->simple = simple; track->flip = flip;
	track->numKeys = XAnim_U16( r );
	if ( r->failed || track->numKeys > samples ) return qfalse;
	track->indexOffset = r->pos;
	if ( track->numKeys > 1 && track->numKeys != samples ) {
		/* The highest sample is samples-1: 256 samples still fit byte indices. */
		track->indexBytes = samples > 256 ? 2 : 1;
		if ( !XAnim_Take( r, track->numKeys * track->indexBytes ) ) return qfalse;
	}
	for ( i = 0; i < track->numKeys; i++ ) {
		int index = XAnim_KeyFrame( r->data, track, i );
		if ( index <= previous || index >= samples || ( i == 0 && index != 0 ) ) return qfalse;
		previous = index;
	}
	if ( track->numKeys > 1 && previous != samples - 1 ) return qfalse;
	track->valueOffset = r->pos;
	values = XAnim_Take( r, track->numKeys * components * ( rotation ? 2 : 4 ) );
	if ( r->failed ) return qfalse;
	for ( i = 0; i < track->numKeys; i++ ) {
		float length = 0;
		for ( j = 0; j < components; j++ ) {
			if ( rotation ) {
				int raw = XAnim_ReadU16( values );
				float v;
				if ( raw >= 32768 ) raw -= 65536;
				v = raw / 32767.0f;
				length += v * v;
				values += 2;
			} else {
				float v = XAnim_ReadFloat( values );
				if ( !XAnim_Finite( v ) || fabsf( v ) > XANIM_MAX_TRANSLATION ) return qfalse;
				values += 4;
			}
		}
		/* Quantization can put XYZ just outside the unit sphere. */
		if ( rotation && length > 1.001f ) return qfalse;
	}
	return qtrue;
}

static qboolean XAnim_Parse( const byte *data, int size, xanim_t *animation,
	xanimBone_t bones[XANIM_MAX_BONES], xanimNotify_t notifies[255] ) {
	xanimReader_t r = { data, size, 0, qfalse };
	byte flips[32], simple[32];
	int frames, count, i, j, samples;
	memset( animation, 0, sizeof( *animation ) );
	if ( XAnim_U16( &r ) != 14 ) return qfalse;
	frames = XAnim_U16( &r );
	animation->numBones = XAnim_U16( &r );
	animation->flags = XAnim_U8( &r );
	animation->info.frameRate = (float)XAnim_U16( &r );
	if ( r.failed || !frames || animation->numBones > XANIM_MAX_BONES ||
		!animation->info.frameRate || ( animation->flags & ~3 ) ) return qfalse;
	samples = frames + ( animation->flags & 1 );
	animation->info.numFrames = samples;
	animation->info.loopFrames = ( animation->flags & 1 ) ? samples - 1 : 0;
	if ( animation->flags & 2 ) {
		if ( !XAnim_Track( &r, samples, qtrue, qtrue, qfalse, &animation->deltaRotation ) ||
			!XAnim_Track( &r, samples, qfalse, qfalse, qfalse, &animation->deltaTranslation ) ) return qfalse;
	}
	count = ( animation->numBones + 7 ) / 8;
	for ( i = 0; i < count; i++ ) flips[i] = (byte)XAnim_U8( &r );
	for ( i = 0; i < count; i++ ) simple[i] = (byte)XAnim_U8( &r );
	if ( r.failed ) return qfalse;
	if ( ( animation->numBones & 7 ) &&
		( ( flips[count - 1] | simple[count - 1] ) >> ( animation->numBones & 7 ) ) ) return qfalse;
	for ( i = 0; i < animation->numBones; i++ ) {
		if ( !XAnim_String( &r, bones[i].name, qfalse ) ) return qfalse;
		for ( j = 0; j < i; j++ ) if ( !Q_stricmp( bones[i].name, bones[j].name ) ) return qfalse;
	}
	for ( i = 0; i < animation->numBones; i++ ) {
		qboolean isSimple = ( simple[i >> 3] & ( 1 << ( i & 7 ) ) ) != 0;
		qboolean flip = ( flips[i >> 3] & ( 1 << ( i & 7 ) ) ) != 0;
		if ( !XAnim_Track( &r, samples, qtrue, isSimple, flip, &bones[i].rotation ) ||
			!XAnim_Track( &r, samples, qfalse, qfalse, qfalse, &bones[i].translation ) ) return qfalse;
	}
	animation->numNotifies = XAnim_U8( &r );
	for ( i = 0; i < animation->numNotifies; i++ ) {
		/* Four shipped clips contain an empty notification name. Preserve it. */
		if ( !XAnim_String( &r, notifies[i].name, qtrue ) ) return qfalse;
		notifies[i].frame = XAnim_U16( &r );
		if ( notifies[i].frame >= samples ) return qfalse;
	}
	return !r.failed && r.pos == r.size;
}

static void XAnim_SetPointers( xanim_t *animation ) {
	animation->bones = (xanimBone_t *)( animation + 1 );
	animation->notifies = (xanimNotify_t *)( animation->bones + animation->numBones );
	animation->fileData = (byte *)( animation->notifies + animation->numNotifies );
}

xanim_t *R_LoadXAnim( const char *canonicalName ) {
	char name[MAX_QPATH], origin[MAX_OSPATH];
	void *file = NULL;
	xanim_t parsed, *animation;
	xanimBone_t bones[XANIM_MAX_BONES];
	xanimNotify_t notifies[255];
	long size;
	int bytes;
	if ( !R_XAnimNormalizeName( canonicalName, name ) ) return NULL;
	if ( !ri.FS_GetReadFileOriginPath ||
		!ri.FS_GetReadFileOriginPath( name, origin, sizeof( origin ) ) ||
		COM_DetectAssetGameFromPath( origin ) != ASSET_GAME_COD ) return NULL;
	size = ri.FS_ReadFile( name, &file );
	if ( size < 10 || size > XANIM_MAX_FILE_SIZE || !file ) {
		if ( file ) ri.FS_FreeFile( file );
		return NULL;
	}
	if ( !XAnim_Parse( file, (int)size, &parsed, bones, notifies ) ) {
		ri.Printf( PRINT_WARNING, "XAnim: invalid or unsupported v14 clip '%s'\n", name );
		ri.FS_FreeFile( file );
		return NULL;
	}
	bytes = sizeof( *animation ) + parsed.numBones * sizeof( *bones ) +
		parsed.numNotifies * sizeof( *notifies ) + (int)size;
	animation = ri.Malloc( bytes );
	*animation = parsed;
	animation->dataSize = bytes;
	animation->fileSize = (int)size;
	XAnim_SetPointers( animation );
	memcpy( animation->bones, bones, parsed.numBones * sizeof( *bones ) );
	memcpy( animation->notifies, notifies, parsed.numNotifies * sizeof( *notifies ) );
	memcpy( animation->fileData, file, size );
	ri.FS_FreeFile( file );
	return animation;
}

void R_FreeXAnim( xanim_t *animation ) {
	if ( animation ) ri.Free( animation );
}

xanim_t *R_XAnimRetain( const xanim_t *animation ) {
	xanim_t *copy;
	if ( !animation ) return NULL;
	copy = ri.Hunk_Alloc( animation->dataSize, h_low );
	memcpy( copy, animation, animation->dataSize );
	XAnim_SetPointers( copy );
	return copy;
}

int R_XAnimFindBone( const xanim_t *animation, const char *name ) {
	int i;
	if ( !animation || !name || !name[0] ) return -1;
	for ( i = 0; i < animation->numBones; i++ ) {
		if ( !Q_stricmp( animation->bones[i].name, name ) ) return i;
	}
	return -1;
}

static void XAnim_KeyPair( const xanim_t *animation, const xanimTrack_t *track,
	int frame, int *first, int *second, float *fraction ) {
	int low = 0, high = track->numKeys - 1;
	if ( high == 0 ) { *first = *second = 0; *fraction = 0; return; }
	while ( high - low > 1 ) {
		int mid = ( low + high ) / 2;
		if ( XAnim_KeyFrame( animation->fileData, track, mid ) <= frame ) low = mid;
		else high = mid;
	}
	*first = low; *second = high;
	*fraction = (float)( frame - XAnim_KeyFrame( animation->fileData, track, low ) ) /
		( XAnim_KeyFrame( animation->fileData, track, high ) - XAnim_KeyFrame( animation->fileData, track, low ) );
}

/* Internal quaternions are XYZW. A flip bit selects the first hemisphere;
 * interpolation additionally uses the shortest arc for each adjacent pair. */
static void XAnim_Quaternion( const xanim_t *animation, const xanimTrack_t *track,
	int key, vec4_t out ) {
	int i, count = track->simple ? 1 : 3;
	const byte *p = animation->fileData + track->valueOffset + key * count * 2;
	float length = 0, scale;
	out[0] = out[1] = out[2] = out[3] = 0;
	for ( i = 0; i < count; i++ ) {
		int raw = XAnim_ReadU16( p + i * 2 ), component = track->simple ? 2 : i;
		if ( raw >= 32768 ) raw -= 65536;
		out[component] = raw / 32767.0f;
		length += out[component] * out[component];
	}
	out[3] = length < 1 ? sqrtf( 1 - length ) : 0;
	scale = 1.0f / sqrtf( length + out[3] * out[3] );
	if ( track->flip ) scale = -scale;
	for ( i = 0; i < 4; i++ ) out[i] *= scale;
}

static void XAnim_Slerp( const vec4_t a, const vec4_t b, float t, vec4_t out ) {
	float cosine = a[0]*b[0]+a[1]*b[1]+a[2]*b[2]+a[3]*b[3];
	float sign = 1, left, right, length = 0;
	int i;
	if ( cosine < 0 ) { sign = -1; cosine = -cosine; }
	if ( cosine > 0.9995f ) { left = 1 - t; right = t; }
	else {
		float angle = acosf( cosine ), invSine = 1.0f / sinf( angle );
		left = sinf( ( 1 - t ) * angle ) * invSine;
		right = sinf( t * angle ) * invSine;
	}
	for ( i = 0; i < 4; i++ ) { out[i] = left*a[i]+right*sign*b[i]; length += out[i]*out[i]; }
	length = 1.0f / sqrtf( length );
	for ( i = 0; i < 4; i++ ) out[i] *= length;
}

static void XAnim_SampleQuaternion( const xanim_t *animation,
	const xanimTrack_t *track, int frame, vec4_t out ) {
	int first, second;
	float fraction;
	vec4_t a, b;
	XAnim_KeyPair( animation, track, frame, &first, &second, &fraction );
	XAnim_Quaternion( animation, track, first, a );
	XAnim_Quaternion( animation, track, second, b );
	XAnim_Slerp( a, b, fraction, out );
}

static void XAnim_SampleTranslation( const xanim_t *animation,
	const xanimTrack_t *track, int frame, vec3_t out ) {
	int first, second, i;
	float fraction;
	XAnim_KeyPair( animation, track, frame, &first, &second, &fraction );
	for ( i = 0; i < 3; i++ ) {
		float a = XAnim_ReadFloat( animation->fileData + track->valueOffset + first * 12 + i * 4 );
		float b = XAnim_ReadFloat( animation->fileData + track->valueOffset + second * 12 + i * 4 );
		out[i] = a + fraction * ( b - a );
	}
}

qboolean R_XAnimSampleLocal( const xanim_t *animation, int channel,
	int frame, int oldframe, float backlerp, orientation_t *inOutLocal ) {
	const xanimBone_t *bone;
	orientation_t result;
	if ( !animation || !inOutLocal || channel < 0 || channel >= animation->numBones ||
		frame < 0 || frame >= animation->info.numFrames || oldframe < 0 || oldframe >= animation->info.numFrames ||
		!XAnim_Finite( backlerp ) || backlerp < 0 || backlerp > 1 ) return qfalse;
	bone = &animation->bones[channel];
	result = *inOutLocal;
	if ( bone->rotation.numKeys ) {
		vec4_t current, previous, q;
		float x, y, z, w;
		XAnim_SampleQuaternion( animation, &bone->rotation, frame, current );
		XAnim_SampleQuaternion( animation, &bone->rotation, oldframe, previous );
		XAnim_Slerp( current, previous, backlerp, q );
		x = q[0]; y = q[1]; z = q[2]; w = q[3];
		VectorSet( result.axis[0], 1 - 2*(y*y+z*z), 2*(x*y+w*z), 2*(x*z-w*y) );
		VectorSet( result.axis[1], 2*(x*y-w*z), 1 - 2*(x*x+z*z), 2*(y*z+w*x) );
		VectorSet( result.axis[2], 2*(x*z+w*y), 2*(y*z-w*x), 1 - 2*(x*x+y*y) );
	}
	if ( bone->translation.numKeys ) {
		vec3_t current, previous;
		int i;
		XAnim_SampleTranslation( animation, &bone->translation, frame, current );
		XAnim_SampleTranslation( animation, &bone->translation, oldframe, previous );
		/* Native translations are offsets from the model's bind-local origin;
		 * rotations above are absolute parent-local orientations. */
		for ( i = 0; i < 3; i++ ) result.origin[i] += current[i] + backlerp * ( previous[i] - current[i] );
	}
	*inOutLocal = result;
	return qtrue;
}
