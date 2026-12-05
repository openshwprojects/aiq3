/*
===========================================================================
Copyright (C) 1999-2005 Id Software, Inc.
Copyright (C) 2005 Stuart Dalton (badcdev@gmail.com)
Copyright (C) 2005-2006 Joerg Dietrich <dietrich_joerg@gmx.de>
Copyright (C) 2006 Thilo Schulz <arny@ats.s.bawue.de>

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

// Adapted from OpenMoHAA's ioquake3/libmad codec. The decoder remains libmad;
// this adapter owns bounded VFS input, PCM buffering and engine allocation.
#ifdef USE_CODEC_MAD

#include "client.h"
#include "snd_codec.h"
#include "mad.h"

#define MP3_INPUT_BYTES       16384
#define MP3_MAX_PCM_BYTES     (256 * 1024 * 1024)
#define MP3_SAMPLE_WIDTH      2
#define MP3_FRAME_SAMPLES     1152

typedef struct {
	struct mad_stream stream;
	struct mad_frame frame;
	struct mad_synth synth;
	byte input[MP3_INPUT_BYTES + MAD_BUFFER_GUARD];
	short pcm[MP3_FRAME_SAMPLES * 2];
	int filePos;
	int pcmPos;
	int pcmBytes;
	qboolean eof;
	qboolean failed;
} mp3_state_t;

snd_codec_t mp3_codec = {
	"mp3",
	S_MP3_CodecLoad,
	S_MP3_CodecOpenStream,
	S_MP3_CodecReadStream,
	S_MP3_CodecCloseStream,
	NULL
};

// Preserve the undecoded tail, then append input and the final zero guard
// required by libmad. Once EOF is supplied it is never supplied again.
static qboolean S_MP3_Fill( snd_stream_t *stream ) {
	mp3_state_t *mp3 = stream->ptr;
	int left = 0, want, got;

	if ( mp3->eof || mp3->failed ) {
		return qfalse;
	}
	if ( mp3->stream.next_frame ) {
		left = (int)( mp3->stream.bufend - mp3->stream.next_frame );
	}
	if ( left < 0 || left >= MP3_INPUT_BYTES ) {
		mp3->failed = qtrue;
		return qfalse;
	}
	if ( left ) {
		memmove( mp3->input, mp3->stream.next_frame, left );
	}
	want = MP3_INPUT_BYTES - left;
	if ( want > stream->length - mp3->filePos ) {
		want = stream->length - mp3->filePos;
	}
	got = want ? FS_Read( mp3->input + left, want, stream->file ) : 0;
	if ( got < 0 || got > want ) {
		mp3->failed = qtrue;
		return qfalse;
	}
	mp3->filePos += got;
	left += got;
	if ( got < want || mp3->filePos == stream->length ) {
		memset( mp3->input + left, 0, MAD_BUFFER_GUARD );
		left += MAD_BUFFER_GUARD;
		mp3->eof = qtrue;
	}
	mad_stream_buffer( &mp3->stream, mp3->input, left );
	return qtrue;
}

// Skip a bounded ID3v2 tag through VFS (including tags larger than input[]).
// Invalid/truncated tag lengths must not become seeks beyond the file.
static int S_MP3_DataOffset( snd_stream_t *stream ) {
	byte tag[10];
	int size, offset = 0;

	if ( stream->length >= 10 ) {
		if ( FS_Read( tag, sizeof( tag ), stream->file ) != sizeof( tag ) ) {
			return -1;
		}
		if ( !memcmp( tag, "ID3", 3 ) ) {
			if ( tag[3] < 2 || tag[3] > 4 || tag[4] == 255 ||
				( (tag[6] | tag[7] | tag[8] | tag[9]) & 128 ) ) {
				return -1;
			}
			size = (tag[6] << 21) | (tag[7] << 14) | (tag[8] << 7) | tag[9];
			offset = 10 + size;
			if ( tag[3] == 4 && (tag[5] & 16) ) {
				offset += 10; // ID3v2.4 optional footer
			}
			if ( offset >= stream->length ) {
				return -1;
			}
		}
	}
	return FS_Seek( stream->file, offset, FS_SEEK_SET ) < 0 ? -1 : offset;
}

// Header scanning keeps memory constant even for VBR files. It supplies the
// accurate upper bound needed by full sound loads, without decoding all PCM.
static qboolean S_MP3_Scan( snd_stream_t *stream ) {
	mp3_state_t *mp3 = stream->ptr;
	struct mad_header header;
	int frames, channels, bytes;
	const byte *previous;

	mad_header_init( &header );
	if ( !S_MP3_Fill( stream ) ) {
		return qfalse;
	}
	for ( ;; ) {
		previous = mp3->stream.next_frame;
		if ( mad_header_decode( &header, &mp3->stream ) == 0 ) {
			channels = MAD_NCHANNELS( &header );
			if ( header.layer != MAD_LAYER_III || channels < 1 || channels > 2 ||
				header.samplerate < 8000 || header.samplerate > 48000 ) {
				return qfalse;
			}
			if ( !stream->info.samples ) {
				stream->info.rate = header.samplerate;
				stream->info.width = MP3_SAMPLE_WIDTH;
				stream->info.channels = channels;
			} else if ( (unsigned int)stream->info.rate != header.samplerate ||
				stream->info.channels != channels ) {
				return qfalse;
			}
			frames = MAD_NSBSAMPLES( &header ) * 32;
			bytes = frames * channels * MP3_SAMPLE_WIDTH;
			if ( bytes <= 0 || stream->info.size > MP3_MAX_PCM_BYTES - bytes ) {
				return qfalse;
			}
			stream->info.samples += frames;
			stream->info.size += bytes;
			continue;
		}
		if ( mp3->stream.error == MAD_ERROR_BUFLEN ) {
			if ( !S_MP3_Fill( stream ) ) {
				break;
			}
		} else if ( !MAD_RECOVERABLE( mp3->stream.error ) || !previous ||
			!mp3->stream.next_frame || mp3->stream.next_frame <= previous ) {
			return qfalse;
		}
	}
	return !mp3->failed && stream->info.samples > 0;
}

static short S_MP3_Scale( mad_fixed_t sample ) {
	// Clip before rounding to avoid signed overflow from corrupt extremes.
	if ( sample >= MAD_F_ONE ) {
		return 32767;
	}
	if ( sample <= -MAD_F_ONE ) {
		return -32768;
	}
	sample += 1L << (MAD_F_FRACBITS - 16);
	if ( sample >= MAD_F_ONE ) {
		return 32767;
	}
	return (short)(sample >> (MAD_F_FRACBITS + 1 - 16));
}

static qboolean S_MP3_DecodeFrame( snd_stream_t *stream ) {
	mp3_state_t *mp3 = stream->ptr;
	const byte *previous;
	int sample, channel;

	while ( !mp3->failed ) {
		previous = mp3->stream.next_frame;
		if ( mad_frame_decode( &mp3->frame, &mp3->stream ) == 0 ) {
			if ( mp3->frame.header.layer != MAD_LAYER_III ||
				mp3->frame.header.samplerate != (unsigned int)stream->info.rate ||
				MAD_NCHANNELS( &mp3->frame.header ) != stream->info.channels ) {
				break;
			}
			mad_synth_frame( &mp3->synth, &mp3->frame );
			if ( !mp3->synth.pcm.length || mp3->synth.pcm.length > MP3_FRAME_SAMPLES ) {
				break;
			}
			for ( sample = 0; sample < mp3->synth.pcm.length; sample++ ) {
				for ( channel = 0; channel < stream->info.channels; channel++ ) {
					mp3->pcm[sample * stream->info.channels + channel] =
						S_MP3_Scale( mp3->synth.pcm.samples[channel][sample] );
				}
			}
			mp3->pcmPos = 0;
			mp3->pcmBytes = mp3->synth.pcm.length * stream->info.channels * MP3_SAMPLE_WIDTH;
			return qtrue;
		}
		if ( mp3->stream.error == MAD_ERROR_BUFLEN ) {
			if ( !S_MP3_Fill( stream ) ) {
				return qfalse;
			}
		} else if ( !MAD_RECOVERABLE( mp3->stream.error ) || !previous ||
			!mp3->stream.next_frame || mp3->stream.next_frame <= previous ) {
			break;
		}
	}
	mp3->failed = qtrue;
	return qfalse;
}

snd_stream_t *S_MP3_CodecOpenStream( const char *filename ) {
	snd_stream_t *stream;
	mp3_state_t *mp3;
	int offset;

	stream = S_CodecUtilOpen( filename, &mp3_codec );
	if ( !stream ) {
		return NULL;
	}
	if ( stream->length <= 0 || (offset = S_MP3_DataOffset( stream )) < 0 ) {
		S_CodecUtilClose( &stream );
		return NULL;
	}
	mp3 = Z_Malloc( sizeof( *mp3 ) );
	stream->ptr = mp3;
	mp3->filePos = offset;
	mad_stream_init( &mp3->stream );
	mad_frame_init( &mp3->frame );
	mad_synth_init( &mp3->synth );
	if ( !S_MP3_Scan( stream ) || FS_Seek( stream->file, offset, FS_SEEK_SET ) < 0 ) {
		S_MP3_CodecCloseStream( stream );
		return NULL;
	}
	mad_stream_finish( &mp3->stream );
	mad_stream_init( &mp3->stream );
	mp3->filePos = offset;
	mp3->eof = qfalse;
	// Validate real PCM before handing the stream to either mixer. A valid
	// looking header without decodable audio must not loop forever as music.
	if ( !S_MP3_Fill( stream ) || !S_MP3_DecodeFrame( stream ) ) {
		S_MP3_CodecCloseStream( stream );
		return NULL;
	}
	return stream;
}

void S_MP3_CodecCloseStream( snd_stream_t *stream ) {
	mp3_state_t *mp3;
	if ( !stream ) {
		return;
	}
	mp3 = stream->ptr;
	if ( mp3 ) {
		mad_synth_finish( &mp3->synth );
		mad_frame_finish( &mp3->frame );
		mad_stream_finish( &mp3->stream );
		Z_Free( mp3 );
	}
	S_CodecUtilClose( &stream );
}

int S_MP3_CodecReadStream( snd_stream_t *stream, int bytes, void *buffer ) {
	mp3_state_t *mp3;
	int written = 0, count, frameBytes;
	if ( !stream || !buffer || bytes <= 0 ) {
		return 0;
	}
	mp3 = stream->ptr;
	frameBytes = stream->info.channels * MP3_SAMPLE_WIDTH;
	bytes -= bytes % frameBytes;
	while ( written < bytes ) {
		if ( mp3->pcmPos == mp3->pcmBytes && !S_MP3_DecodeFrame( stream ) ) {
			break;
		}
		count = mp3->pcmBytes - mp3->pcmPos;
		if ( count > bytes - written ) {
			count = bytes - written;
		}
		memcpy( (byte *)buffer + written, (byte *)mp3->pcm + mp3->pcmPos, count );
		mp3->pcmPos += count;
		written += count;
	}
	stream->pos += written;
	return written;
}

void *S_MP3_CodecLoad( const char *filename, snd_info_t *info ) {
	snd_stream_t *stream;
	void *buffer;
	int bytes;
	if ( !filename || !info ) {
		return NULL;
	}
	stream = S_MP3_CodecOpenStream( filename );
	if ( !stream ) {
		return NULL;
	}
	*info = stream->info;
	buffer = Hunk_AllocateTempMemory( info->size );
	bytes = S_MP3_CodecReadStream( stream, info->size, buffer );
	S_MP3_CodecCloseStream( stream );
	if ( bytes <= 0 ) {
		Hunk_FreeTempMemory( buffer );
		return NULL;
	}
	// A damaged/truncated final frame may decode fewer samples than its header.
	info->size = bytes;
	info->samples = bytes / (info->width * info->channels);
	return buffer;
}

#endif // USE_CODEC_MAD
