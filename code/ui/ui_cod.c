/*
===========================================================================
Copyright (C) 2026 aiq3 contributors

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
===========================================================================
*/

#include "ui_local.h"
#include "ui_cod.h"

/* Separate from the menu String_Alloc pool: translated pointers must remain
 * stable while additional menu files and namespaces are parsed. These bounds
 * also apply to native builds, where untrusted mod files use the same path. */
#define COD_TEXT_ENTRIES 2048
#define COD_TEXT_POOL (192 * 1024)
#define COD_TEXT_HASH 256
#define COD_NAMESPACES 64
#define COD_NAMESPACE_SIZE 32
#define COD_FILE_BUFFER (256 * 1024)
#define COD_MENU_SOUNDS 32
#define COD_CSV_COLUMNS 32
#define COD_CSV_FIELD_SIZE 256

typedef struct {
	int key;
	int value;
	int next;
} codTextEntry_t;

typedef struct {
	char name[MAX_QPATH];
	char path[MAX_QPATH];
} codMenuSound_t;

static codTextEntry_t codTexts[COD_TEXT_ENTRIES];
static int codTextHeads[COD_TEXT_HASH];
static char codTextPool[COD_TEXT_POOL];
static int codTextCount, codTextUsed;
static char codNamespaces[COD_NAMESPACES][COD_NAMESPACE_SIZE];
static int codNamespaceCount;
static codMenuSound_t codSounds[COD_MENU_SOUNDS];
static int codSoundCount;
static char codFileBuffer[COD_FILE_BUFFER];

static int UI_CodHash( const char *s ) {
	unsigned int hash = 0;
	int c;
	while ( ( c = (unsigned char)*s++ ) != 0 ) {
		if ( c >= 'A' && c <= 'Z' ) c += 'a' - 'A';
		hash = hash * 33 + c;
	}
	return hash & ( COD_TEXT_HASH - 1 );
}

static int UI_CodReadFile( const char *path ) {
	fileHandle_t f = 0;
	int len = trap_FS_FOpenFile( path, &f, FS_READ );
	if ( !f ) return 0;
	if ( len <= 0 || len >= (int)sizeof( codFileBuffer ) ) {
		trap_FS_FCloseFile( f );
		return 0;
	}
	trap_FS_Read( codFileBuffer, len, f );
	trap_FS_FCloseFile( f );
	codFileBuffer[len] = '\0';
	return len;
}

/* StringEd uses escaped quotes/newlines. COM_ParseExt does not decode those
 * escapes, and its global token would also be clobbered during menu parsing. */
static qboolean UI_CodStringToken( const char **cursor, char *out, int size ) {
	const char *p = *cursor;
	int n = 0, c;
	qboolean quoted, overflow = qfalse;
	for ( ;; ) {
		while ( *p && (unsigned char)*p <= ' ' ) p++;
		if ( p[0] == '/' && p[1] == '/' ) {
			while ( *p && *p != '\n' && *p != '\r' ) p++;
		} else if ( p[0] == '/' && p[1] == '*' ) {
			p += 2;
			while ( *p && !( p[0] == '*' && p[1] == '/' ) ) p++;
			if ( *p ) p += 2;
		} else break;
	}
	if ( !*p ) { *cursor = p; out[0] = '\0'; return qfalse; }
	quoted = *p == '"';
	if ( quoted ) p++;
	while ( *p ) {
		if ( quoted ? *p == '"' : (unsigned char)*p <= ' ' ) break;
		c = (unsigned char)*p++;
		if ( quoted && c == '\\' && *p ) {
			if ( *p == 'n' ) { c = '\n'; p++; }
			else if ( *p == 'r' ) { c = '\r'; p++; }
			else if ( *p == 't' ) { c = '\t'; p++; }
			else if ( *p == '"' || *p == '\\' ) c = (unsigned char)*p++;
		}
		if ( n + 1 < size ) out[n++] = c;
		else overflow = qtrue;
	}
	if ( quoted ) {
		if ( *p != '"' ) overflow = qtrue;
		else p++;
	}
	out[n] = '\0';
	*cursor = p;
	return !overflow;
}

static void UI_CodStoreText( const char *key, const char *value ) {
	int hash = UI_CodHash( key );
	int keyLen = strlen( key ) + 1, valueLen = strlen( value ) + 1;
	int i;
	for ( i = codTextHeads[hash]; i >= 0; i = codTexts[i].next ) {
		if ( !Q_stricmp( codTextPool + codTexts[i].key, key ) ) return;
	}
	if ( codTextCount >= COD_TEXT_ENTRIES ||
		keyLen + valueLen > COD_TEXT_POOL - codTextUsed ) return;
	i = codTextCount++;
	codTexts[i].key = codTextUsed;
	memcpy( codTextPool + codTextUsed, key, keyLen );
	codTextUsed += keyLen;
	codTexts[i].value = codTextUsed;
	memcpy( codTextPool + codTextUsed, value, valueLen );
	codTextUsed += valueLen;
	codTexts[i].next = codTextHeads[hash];
	codTextHeads[hash] = i;
}

static void UI_CodLoadNamespace( const char *name ) {
	char path[MAX_QPATH], token[MAX_TOKEN_CHARS], reference[MAX_TOKEN_CHARS];
	char value[MAX_TOKEN_CHARS], key[MAX_TOKEN_CHARS];
	const char *cursor;
	int i;
	for ( i = 0; i < codNamespaceCount; i++ ) {
		if ( !Q_stricmp( codNamespaces[i], name ) ) return;
	}
	if ( codNamespaceCount >= COD_NAMESPACES ) return;
	Q_strncpyz( codNamespaces[codNamespaceCount++], name, COD_NAMESPACE_SIZE );
	Com_sprintf( path, sizeof( path ), "localizedstrings/english/%s.str", name );
	Q_strlwr( path );
	if ( !UI_CodReadFile( path ) ) return;
	cursor = codFileBuffer;
	reference[0] = '\0';
	while ( UI_CodStringToken( &cursor, token, sizeof( token ) ) ) {
		if ( !Q_stricmp( token, "ENDMARKER" ) ) break;
		if ( !Q_stricmp( token, "REFERENCE" ) ) {
			if ( !UI_CodStringToken( &cursor, reference, sizeof( reference ) ) ) break;
		} else if ( !Q_stricmp( token, "LANG_ENGLISH" ) ) {
			if ( !UI_CodStringToken( &cursor, value, sizeof( value ) ) ) break;
			if ( !reference[0] || !strcmp( value, "#same" ) ||
				strlen( name ) + strlen( reference ) + 2 > sizeof( key ) ) continue;
			Com_sprintf( key, sizeof( key ), "%s_%s", name, reference );
			UI_CodStoreText( key, value );
		} else {
			/* VERSION, CONFIG, FILENOTES and other languages are key/value pairs. */
			if ( !UI_CodStringToken( &cursor, value, sizeof( value ) ) ) break;
		}
	}
}

const char *UI_CodTranslate( const char *text ) {
	char name[COD_NAMESPACE_SIZE];
	const char *p;
	int i, n = 0;
	if ( !text || text[0] != '@' ) return text;
	for ( p = text + 1; *p && *p != '_'; p++ ) {
		if ( n + 1 >= (int)sizeof( name ) ||
			!( ( *p >= 'a' && *p <= 'z' ) || ( *p >= 'A' && *p <= 'Z' ) ||
			( *p >= '0' && *p <= '9' ) ) ) return text;
		name[n++] = *p;
	}
	if ( !n || *p != '_' || !p[1] ) return text;
	name[n] = '\0';
	UI_CodLoadNamespace( name );
	for ( i = codTextHeads[UI_CodHash( text + 1 )]; i >= 0; i = codTexts[i].next ) {
		if ( !Q_stricmp( text + 1, codTextPool + codTexts[i].key ) )
			return codTextPool + codTexts[i].value;
	}
	return text;
}

/* CSV is not token script syntax: commas, quoted comments and escaped double
 * quotes must not desynchronize the column layout or subsequent rows. */
static int UI_CodCsvRow( const char **cursor, char fields[][COD_CSV_FIELD_SIZE] ) {
	const char *p = *cursor;
	int count = 0, n, c;
	qboolean quoted, closed, overflow = qfalse;
	while ( *p == '\r' || *p == '\n' ) p++;
	if ( !*p ) { *cursor = p; return 0; }
	for ( ;; ) {
		n = 0;
		while ( *p == ' ' || *p == '\t' ) p++;
		quoted = *p == '"';
		closed = !quoted;
		if ( quoted ) p++;
		while ( *p ) {
			if ( quoted && *p == '"' ) {
				p++;
				if ( *p != '"' ) { closed = qtrue; break; }
			} else if ( !quoted && ( *p == ',' || *p == '\r' || *p == '\n' ) ) break;
			c = (unsigned char)*p++;
			if ( count < COD_CSV_COLUMNS && n + 1 < COD_CSV_FIELD_SIZE ) fields[count][n++] = c;
			else overflow = qtrue;
		}
		if ( !closed ) overflow = qtrue;
		while ( n && ( fields[count][n-1] == ' ' || fields[count][n-1] == '\t' ) ) n--;
		if ( count < COD_CSV_COLUMNS ) fields[count][n] = '\0';
		else overflow = qtrue;
		count++;
		while ( *p == ' ' || *p == '\t' ) p++;
		if ( *p == ',' ) { p++; continue; }
		/* Junk after a closing quote invalidates only this row. */
		if ( *p && *p != '\r' && *p != '\n' ) {
			overflow = qtrue;
			while ( *p && *p != '\r' && *p != '\n' ) p++;
		}
		break;
	}
	while ( *p == '\r' || *p == '\n' ) p++;
	*cursor = p;
	return overflow ? -1 : count;
}

static void UI_CodLoadSounds( void ) {
	char fields[COD_CSV_COLUMNS][COD_CSV_FIELD_SIZE], path[MAX_QPATH];
	const char *cursor;
	int count, i, nameColumn = -1, fileColumn = -1, loadColumn = -1;
	if ( !UI_CodReadFile( "soundaliases/iw_sound.csv" ) ) return;
	cursor = codFileBuffer;
	while ( ( count = UI_CodCsvRow( &cursor, fields ) ) != 0 ) {
		if ( count < 0 || !fields[0][0] || fields[0][0] == '#' ) continue;
		if ( nameColumn < 0 ) {
			fileColumn = loadColumn = -1;
			for ( i = 0; i < count; i++ ) {
				if ( !Q_stricmp( fields[i], "name" ) ) nameColumn = i;
				else if ( !Q_stricmp( fields[i], "file" ) ) fileColumn = i;
				else if ( !Q_stricmp( fields[i], "loadspec" ) ) loadColumn = i;
			}
			if ( fileColumn < 0 || loadColumn < 0 ) nameColumn = -1;
			continue;
		}
		if ( nameColumn >= count || fileColumn >= count || loadColumn >= count ||
			Q_stricmp( fields[loadColumn], "menu" ) || !fields[nameColumn][0] ||
			!fields[fileColumn][0] || strlen( fields[nameColumn] ) >= MAX_QPATH ||
			strlen( fields[fileColumn] ) + 7 >= sizeof( path ) ||
			strchr( fields[fileColumn], ':' ) || strstr( fields[fileColumn], ".." ) ||
			fields[fileColumn][0] == '/' || fields[fileColumn][0] == '\\' ) continue;
		Com_sprintf( path, sizeof( path ), "sound/%s", fields[fileColumn] );
		for ( i = 0; path[i]; i++ ) if ( path[i] == '\\' ) path[i] = '/';
		if ( trap_FS_FOpenFile( path, NULL, FS_READ ) <= 0 ) continue;
		for ( i = 0; i < codSoundCount; i++ ) {
			if ( !Q_stricmp( codSounds[i].name, fields[nameColumn] ) ) break;
		}
		if ( i < codSoundCount || codSoundCount >= COD_MENU_SOUNDS ) continue;
		Q_strncpyz( codSounds[codSoundCount].name, fields[nameColumn], MAX_QPATH );
		Q_strncpyz( codSounds[codSoundCount].path, path, MAX_QPATH );
		codSoundCount++;
	}
}

const char *UI_CodSoundPath( const char *name ) {
	int i;
	if ( !name || !*name ) return NULL;
	for ( i = 0; i < codSoundCount; i++ ) {
		if ( !Q_stricmp( codSounds[i].name, name ) ) return codSounds[i].path;
	}
	return strchr( name, '/' ) || strchr( name, '\\' ) ? name : NULL;
}

void UI_CodInit( void ) {
	int i;
	codTextCount = codTextUsed = codNamespaceCount = codSoundCount = 0;
	for ( i = 0; i < COD_TEXT_HASH; i++ ) codTextHeads[i] = -1;
	UI_CodLoadSounds();
}
