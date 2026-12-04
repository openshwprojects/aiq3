/*
==========================================================================
Copyright (C) 1999-2005 Id Software, Inc.

This file is part of Quake III Arena source code.

Quake III Arena source code is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the License,
or (at your option) any later version.
===========================================================================
*/

#include "sys_gameselector.h"
#include "sys_local.h"

#include <stdio.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#elif !defined(DEDICATED)
#ifdef USE_INTERNAL_SDL_HEADERS
#	include "SDL.h"
#else
#	include <SDL.h>
#endif
#endif

static const gameSelectorEntry_t s_gameEntries[] = {
	{
		"q3",
		"Quake III Arena",
		"W:\\GAMES\\Q3\\Quake III Arena (Complete)",
		"baseq3",
		"aiq3_q3"
	},
	{
		"rtcw",
		"Return to Castle Wolfenstein",
		"W:\\GAMES\\RTCW",
		"Main",
		"aiq3_rtcw"
	},
	{
		"cod",
		"Call of Duty",
		"W:\\GAMES\\Call of Duty\\Call of Duty",
		"Main",
		"aiq3_cod"
	}
};

static const gameSelectorEntry_t *s_selectedEntries[MAX_SELECTED_GAME_ENTRIES];
static int s_selectedEntryCount = 0;

int Sys_GetGameSelectorEntryCount( void )
{
	return (int)ARRAY_LEN( s_gameEntries );
}

const gameSelectorEntry_t *Sys_GetGameSelectorEntry( int index )
{
	if ( index < 0 || index >= (int)ARRAY_LEN( s_gameEntries ) ) {
		return NULL;
	}
	return &s_gameEntries[index];
}

const gameSelectorEntry_t *Sys_FindGameSelectorEntryById( const char *id )
{
	int i;

	if ( !id || !id[0] ) {
		return NULL;
	}

	for ( i = 0; i < (int)ARRAY_LEN( s_gameEntries ); i++ ) {
		if ( !Q_stricmp( s_gameEntries[i].id, id ) ) {
			return &s_gameEntries[i];
		}
	}

	return NULL;
}

qboolean Sys_GameSelectorPathExists( const gameSelectorEntry_t *entry )
{
	char checkPath[MAX_OSPATH];

	if ( !entry || !entry->basePath || !entry->baseGame ) {
		return qfalse;
	}

	Com_sprintf( checkPath, sizeof( checkPath ), "%s%c%s",
		entry->basePath, PATH_SEP, entry->baseGame );

#ifdef _WIN32
	{
		DWORD attrs = GetFileAttributesA( checkPath );
		return ( attrs != INVALID_FILE_ATTRIBUTES && ( attrs & FILE_ATTRIBUTE_DIRECTORY ) ) ? qtrue : qfalse;
	}
#else
	return ( Sys_FileTime( checkPath ) != -1 ) ? qtrue : qfalse;
#endif
}

void Sys_PrintGameSelectorEntries( void )
{
	int i;

	fprintf( stdout, "Configured aiq3 game paths (pass comma/+ list such as --game q3,rtcw or --game cod,q3 to mount multiple):\n" );
	for ( i = 0; i < (int)ARRAY_LEN( s_gameEntries ); i++ ) {
		const gameSelectorEntry_t *e = &s_gameEntries[i];
		qboolean exists = Sys_GameSelectorPathExists( e );
		fprintf( stdout, "  %-6s : %-30s | %s%c%s [%s]\n",
			e->id, e->title, e->basePath, PATH_SEP, e->baseGame,
			exists ? "FOUND" : "MISSING" );
	}
}

const gameSelectorEntry_t *Sys_GetSelectedGameEntry( void )
{
	return ( s_selectedEntryCount > 0 ) ? s_selectedEntries[0] : NULL;
}

int Sys_GetSelectedGameEntryCount( void )
{
	return s_selectedEntryCount;
}

const gameSelectorEntry_t *Sys_GetSelectedGameEntryAt( int index )
{
	if ( index < 0 || index >= s_selectedEntryCount ) {
		return NULL;
	}
	return s_selectedEntries[index];
}

void Sys_ClearSelectedGameEntries( void )
{
	int i;
	for ( i = 0; i < MAX_SELECTED_GAME_ENTRIES; i++ ) {
		s_selectedEntries[i] = NULL;
	}
	s_selectedEntryCount = 0;
}

qboolean Sys_AddSelectedGameEntry( const gameSelectorEntry_t *entry )
{
	int i;

	if ( !entry ) {
		return qfalse;
	}
	for ( i = 0; i < s_selectedEntryCount; i++ ) {
		if ( s_selectedEntries[i] == entry ) {
			return qtrue;
		}
	}
	if ( s_selectedEntryCount >= MAX_SELECTED_GAME_ENTRIES ) {
		return qfalse;
	}
	s_selectedEntries[s_selectedEntryCount++] = entry;
	return qtrue;
}

void Sys_SetSelectedGameEntry( const gameSelectorEntry_t *entry )
{
	Sys_ClearSelectedGameEntries();
	if ( entry ) {
		Sys_AddSelectedGameEntry( entry );
	}
}

qboolean Sys_ParseGameSelectorSpec( const char *spec )
{
	char buf[256];
	char *p;
	int i;

	if ( !spec || !spec[0] ) {
		return qfalse;
	}

	Sys_ClearSelectedGameEntries();

	if ( !Q_stricmp( spec, "both" ) || !Q_stricmp( spec, "all" ) ) {
		for ( i = 0; i < (int)ARRAY_LEN( s_gameEntries ); i++ ) {
			Sys_AddSelectedGameEntry( &s_gameEntries[i] );
		}
		return ( s_selectedEntryCount > 0 ) ? qtrue : qfalse;
	}

	Q_strncpyz( buf, spec, sizeof( buf ) );
	p = buf;
	while ( *p ) {
		char *tok;
		const gameSelectorEntry_t *entry;

		while ( *p == ',' || *p == '+' || *p == ';' || *p == ' ' ) {
			p++;
		}
		if ( !*p ) {
			break;
		}
		tok = p;
		while ( *p && *p != ',' && *p != '+' && *p != ';' && *p != ' ' ) {
			p++;
		}
		if ( *p ) {
			*p++ = '\0';
		}

		if ( !Q_stricmp( tok, "both" ) || !Q_stricmp( tok, "all" ) ) {
			for ( i = 0; i < (int)ARRAY_LEN( s_gameEntries ); i++ ) {
				Sys_AddSelectedGameEntry( &s_gameEntries[i] );
			}
			continue;
		}

		entry = Sys_FindGameSelectorEntryById( tok );
		if ( !entry ) {
			Sys_ClearSelectedGameEntries();
			return qfalse;
		}
		Sys_AddSelectedGameEntry( entry );
	}

	return ( s_selectedEntryCount > 0 ) ? qtrue : qfalse;
}

#if defined(_WIN32) && !defined(DEDICATED)

#define IDC_SELECTOR_CHECK_BASE 1100
#define IDC_SELECTOR_PRIMARY    1201
#define IDC_SELECTOR_STATUS     1202
#define IDC_SELECTOR_BOTH       1203
#define IDC_SELECTOR_LAUNCH     IDOK
#define IDC_SELECTOR_QUIT       IDCANCEL

typedef struct {
	HWND hwndChecks[ARRAY_LEN( s_gameEntries )];
	HWND hwndPrimaryCombo;
	HWND hwndStatus;
	HWND hwndLaunch;
	int primaryEntryIndices[ARRAY_LEN( s_gameEntries )];
	int primaryComboCount;
	int preferredPrimaryIndex;
	qboolean done;
	qboolean accepted;
} winSelectorState_t;

static void Sys_SyncWinSelectorState( winSelectorState_t *state, qboolean rebuildCombo )
{
	int i, checkedCount = 0, comboSel = 0;
	char statusBuf[MAX_OSPATH * 3];

	if ( !state ) {
		return;
	}

	if ( rebuildCombo && state->hwndPrimaryCombo ) {
		SendMessageA( state->hwndPrimaryCombo, CB_RESETCONTENT, 0, 0 );
		state->primaryComboCount = 0;

		for ( i = 0; i < (int)ARRAY_LEN( s_gameEntries ); i++ ) {
			if ( state->hwndChecks[i] &&
				 SendMessageA( state->hwndChecks[i], BM_GETCHECK, 0, 0 ) == BST_CHECKED ) {
				const gameSelectorEntry_t *e = &s_gameEntries[i];
				char label[128];
				int idx;

				Com_sprintf( label, sizeof( label ), "%s (%s)", e->title, e->baseGame );
				idx = (int)SendMessageA( state->hwndPrimaryCombo, CB_ADDSTRING, 0, (LPARAM)label );
				if ( idx >= 0 && state->primaryComboCount < (int)ARRAY_LEN( s_gameEntries ) ) {
					if ( i == state->preferredPrimaryIndex ) {
						comboSel = state->primaryComboCount;
					}
					state->primaryEntryIndices[state->primaryComboCount++] = i;
				}
				checkedCount++;
			}
		}

		if ( state->primaryComboCount > 0 ) {
			SendMessageA( state->hwndPrimaryCombo, CB_SETCURSEL, (WPARAM)comboSel, 0 );
			state->preferredPrimaryIndex = state->primaryEntryIndices[comboSel];
			EnableWindow( state->hwndPrimaryCombo, ( state->primaryComboCount > 1 ) ? TRUE : FALSE );
		} else {
			EnableWindow( state->hwndPrimaryCombo, FALSE );
		}
	} else {
		for ( i = 0; i < (int)ARRAY_LEN( s_gameEntries ); i++ ) {
			if ( state->hwndChecks[i] &&
				 SendMessageA( state->hwndChecks[i], BM_GETCHECK, 0, 0 ) == BST_CHECKED ) {
				checkedCount++;
			}
		}
		if ( state->hwndPrimaryCombo && state->primaryComboCount > 0 ) {
			int cur = (int)SendMessageA( state->hwndPrimaryCombo, CB_GETCURSEL, 0, 0 );
			if ( cur >= 0 && cur < state->primaryComboCount ) {
				state->preferredPrimaryIndex = state->primaryEntryIndices[cur];
			}
		}
	}

	if ( state->hwndLaunch ) {
		EnableWindow( state->hwndLaunch, ( checkedCount > 0 ) ? TRUE : FALSE );
	}

	if ( !state->hwndStatus ) {
		return;
	}

	if ( checkedCount <= 0 ) {
		SetWindowTextA( state->hwndStatus, "Check at least one game installation to mount." );
		return;
	}

	{
		const gameSelectorEntry_t *prim = Sys_GetGameSelectorEntry( state->preferredPrimaryIndex );
		statusBuf[0] = '\0';
		if ( prim ) {
			Com_sprintf( statusBuf, sizeof( statusBuf ),
				"Primary: %s\\%s", prim->basePath, prim->baseGame );
		}
		for ( i = 0; i < (int)ARRAY_LEN( s_gameEntries ); i++ ) {
			if ( i != state->preferredPrimaryIndex &&
				 state->hwndChecks[i] &&
				 SendMessageA( state->hwndChecks[i], BM_GETCHECK, 0, 0 ) == BST_CHECKED ) {
				const gameSelectorEntry_t *sec = &s_gameEntries[i];
				Q_strcat( statusBuf, sizeof( statusBuf ),
					va( "   +   Extra Mount: %s\\%s", sec->basePath, sec->baseGame ) );
			}
		}
		SetWindowTextA( state->hwndStatus, statusBuf );
	}
}

static void Sys_CommitWinSelectorSelection( winSelectorState_t *state )
{
	int i;
	const gameSelectorEntry_t *prim;

	Sys_ClearSelectedGameEntries();
	prim = Sys_GetGameSelectorEntry( state->preferredPrimaryIndex );
	if ( prim && state->hwndChecks[state->preferredPrimaryIndex] &&
		 SendMessageA( state->hwndChecks[state->preferredPrimaryIndex], BM_GETCHECK, 0, 0 ) == BST_CHECKED ) {
		Sys_AddSelectedGameEntry( prim );
	}
	for ( i = 0; i < (int)ARRAY_LEN( s_gameEntries ); i++ ) {
		if ( state->hwndChecks[i] &&
			 SendMessageA( state->hwndChecks[i], BM_GETCHECK, 0, 0 ) == BST_CHECKED ) {
			Sys_AddSelectedGameEntry( &s_gameEntries[i] );
		}
	}
}

static LRESULT CALLBACK Sys_GameSelectorWndProc( HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam )
{
	winSelectorState_t *state = (winSelectorState_t *)GetWindowLongPtrA( hwnd, GWLP_USERDATA );

	switch ( msg ) {
		case WM_NCCREATE: {
			CREATESTRUCTA *cs = (CREATESTRUCTA *)lParam;
			SetWindowLongPtrA( hwnd, GWLP_USERDATA, (LONG_PTR)cs->lpCreateParams );
			return DefWindowProcA( hwnd, msg, wParam, lParam );
		}

		case WM_COMMAND: {
			WORD ctrlId = LOWORD( wParam );
			WORD notifyCode = HIWORD( wParam );

			if ( !state ) {
				break;
			}

			if ( ctrlId >= IDC_SELECTOR_CHECK_BASE &&
				 ctrlId < IDC_SELECTOR_CHECK_BASE + (int)ARRAY_LEN( s_gameEntries ) ) {
				if ( notifyCode == BN_CLICKED ) {
					Sys_SyncWinSelectorState( state, qtrue );
					return 0;
				}
			} else if ( ctrlId == IDC_SELECTOR_PRIMARY ) {
				if ( notifyCode == CBN_SELCHANGE ) {
					Sys_SyncWinSelectorState( state, qfalse );
					return 0;
				}
			} else if ( ctrlId == IDC_SELECTOR_BOTH ) {
				if ( notifyCode == BN_CLICKED ) {
					int i;
					for ( i = 0; i < (int)ARRAY_LEN( s_gameEntries ); i++ ) {
						if ( state->hwndChecks[i] ) {
							SendMessageA( state->hwndChecks[i], BM_SETCHECK, BST_CHECKED, 0 );
						}
					}
					Sys_SyncWinSelectorState( state, qtrue );
					return 0;
				}
			} else if ( ctrlId == IDC_SELECTOR_LAUNCH ) {
				Sys_SyncWinSelectorState( state, qfalse );
				Sys_CommitWinSelectorSelection( state );
				if ( Sys_GetSelectedGameEntryCount() > 0 ) {
					state->accepted = qtrue;
					state->done = qtrue;
				}
				return 0;
			} else if ( ctrlId == IDC_SELECTOR_QUIT ) {
				state->accepted = qfalse;
				state->done = qtrue;
				return 0;
			}
			break;
		}

		case WM_CLOSE:
			if ( state ) {
				state->accepted = qfalse;
				state->done = qtrue;
			}
			return 0;
	}

	return DefWindowProcA( hwnd, msg, wParam, lParam );
}

static HWND Sys_CreateWinSelectorWindow( HINSTANCE hInst, winSelectorState_t *state, HFONT *outFont, HFONT *outBoldFont, qboolean precheckAll )
{
	static const char *CLASS_NAME = "Aiq3GameSelectorWindow";
	WNDCLASSEXA wc;
	NONCLIENTMETRICSA ncm;
	HFONT hFont = NULL;
	HFONT hBoldFont = NULL;
	HWND hwnd, hwndTitle, hwndSubtitle, hwndGroup, hwndPrimLabel, hwndBoth, hwndQuit;
	RECT winRect;
	int winW, winH, screenW, screenH, posX, posY, i;
	// the layout was designed for two installation rows; grow it for each extra game
	const int listShift = ( (int)ARRAY_LEN( s_gameEntries ) - 2 ) * 32;

	Com_Memset( state, 0, sizeof( *state ) );
	state->preferredPrimaryIndex = 0;

	Com_Memset( &wc, 0, sizeof( wc ) );
	wc.cbSize = sizeof( wc );
	wc.lpfnWndProc = Sys_GameSelectorWndProc;
	wc.hInstance = hInst;
	wc.hCursor = LoadCursor( NULL, IDC_ARROW );
	wc.hIcon = LoadIcon( hInst, MAKEINTRESOURCE( 1 ) );
	if ( !wc.hIcon ) {
		wc.hIcon = LoadIcon( NULL, IDI_APPLICATION );
	}
	wc.hbrBackground = (HBRUSH)( COLOR_BTNFACE + 1 );
	wc.lpszClassName = CLASS_NAME;
	RegisterClassExA( &wc );

	Com_Memset( &ncm, 0, sizeof( ncm ) );
	ncm.cbSize = sizeof( ncm );
	if ( SystemParametersInfoA( SPI_GETNONCLIENTMETRICS, sizeof( ncm ), &ncm, 0 ) ) {
		hFont = CreateFontIndirectA( &ncm.lfMessageFont );
		ncm.lfMessageFont.lfWeight = FW_BOLD;
		ncm.lfMessageFont.lfHeight = (LONG)( ncm.lfMessageFont.lfHeight * 12 / 10 );
		hBoldFont = CreateFontIndirectA( &ncm.lfMessageFont );
	}
	if ( !hFont ) {
		hFont = (HFONT)GetStockObject( DEFAULT_GUI_FONT );
	}
	if ( !hBoldFont ) {
		hBoldFont = hFont;
	}

	*outFont = hFont;
	*outBoldFont = hBoldFont;

	winRect.left = 0;
	winRect.top = 0;
	winRect.right = 700;
	winRect.bottom = 310 + listShift;
	AdjustWindowRectEx( &winRect,
		WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
		FALSE, 0 );

	winW = winRect.right - winRect.left;
	winH = winRect.bottom - winRect.top;
	screenW = GetSystemMetrics( SM_CXSCREEN );
	screenH = GetSystemMetrics( SM_CYSCREEN );
	posX = ( screenW - winW ) / 2;
	posY = ( screenH - winH ) / 2;

	hwnd = CreateWindowExA(
		0,
		CLASS_NAME,
		"aiq3 - Select Game Assets (Multi-Mount)",
		WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
		posX, posY, winW, winH,
		NULL, NULL, hInst, state );

	if ( !hwnd ) {
		return NULL;
	}

	hwndTitle = CreateWindowExA(
		0, "STATIC", "Select Game Installations to Mount",
		WS_CHILD | WS_VISIBLE,
		18, 14, 664, 24,
		hwnd, NULL, hInst, NULL );
	SendMessageA( hwndTitle, WM_SETFONT, (WPARAM)hBoldFont, TRUE );

	hwndSubtitle = CreateWindowExA(
		0, "STATIC", "Check one or multiple game paths to mount together in aiq3's unified VFS:",
		WS_CHILD | WS_VISIBLE,
		18, 40, 664, 20,
		hwnd, NULL, hInst, NULL );
	SendMessageA( hwndSubtitle, WM_SETFONT, (WPARAM)hFont, TRUE );

	hwndGroup = CreateWindowExA(
		0, "BUTTON", "Mounted Asset Paths",
		WS_CHILD | WS_VISIBLE | BS_GROUPBOX,
		18, 64, 664, 96 + listShift,
		hwnd, NULL, hInst, NULL );
	SendMessageA( hwndGroup, WM_SETFONT, (WPARAM)hFont, TRUE );

	for ( i = 0; i < (int)ARRAY_LEN( s_gameEntries ); i++ ) {
		const gameSelectorEntry_t *e = &s_gameEntries[i];
		char itemText[MAX_OSPATH * 2];
		Com_sprintf( itemText, sizeof( itemText ),
			"%s  [%s]  -  %s  (%s)",
			e->title,
			e->baseGame,
			e->basePath,
			Sys_GameSelectorPathExists( e ) ? "Found" : "Missing" );

		state->hwndChecks[i] = CreateWindowExA(
			0, "BUTTON", itemText,
			WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX,
			32, 88 + i * 32, 636, 24,
			hwnd, (HMENU)(intptr_t)( IDC_SELECTOR_CHECK_BASE + i ), hInst, NULL );
		SendMessageA( state->hwndChecks[i], WM_SETFONT, (WPARAM)hFont, TRUE );

		if ( precheckAll || i == 0 ) {
			SendMessageA( state->hwndChecks[i], BM_SETCHECK, BST_CHECKED, 0 );
		}
	}

	hwndPrimLabel = CreateWindowExA(
		0, "STATIC", "Primary Game Mode (UI, HUD && Default Config):",
		WS_CHILD | WS_VISIBLE,
		18, 174 + listShift, 290, 22,
		hwnd, NULL, hInst, NULL );
	SendMessageA( hwndPrimLabel, WM_SETFONT, (WPARAM)hFont, TRUE );

	state->hwndPrimaryCombo = CreateWindowExA(
		0, "COMBOBOX", "",
		WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST,
		312, 170 + listShift, 370, 140,
		hwnd, (HMENU)(intptr_t)IDC_SELECTOR_PRIMARY, hInst, NULL );
	SendMessageA( state->hwndPrimaryCombo, WM_SETFONT, (WPARAM)hFont, TRUE );

	state->hwndStatus = CreateWindowExA(
		0, "STATIC", "",
		WS_CHILD | WS_VISIBLE,
		18, 206 + listShift, 664, 38,
		hwnd, (HMENU)(intptr_t)IDC_SELECTOR_STATUS, hInst, NULL );
	SendMessageA( state->hwndStatus, WM_SETFONT, (WPARAM)hFont, TRUE );

	hwndBoth = CreateWindowExA(
		0, "BUTTON", "Select All",
		WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
		18, 260 + listShift, 120, 32,
		hwnd, (HMENU)(intptr_t)IDC_SELECTOR_BOTH, hInst, NULL );
	SendMessageA( hwndBoth, WM_SETFONT, (WPARAM)hFont, TRUE );

	state->hwndLaunch = CreateWindowExA(
		0, "BUTTON", "Launch",
		WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON,
		466, 260 + listShift, 104, 32,
		hwnd, (HMENU)(intptr_t)IDC_SELECTOR_LAUNCH, hInst, NULL );
	SendMessageA( state->hwndLaunch, WM_SETFONT, (WPARAM)hFont, TRUE );

	hwndQuit = CreateWindowExA(
		0, "BUTTON", "Quit",
		WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
		578, 260 + listShift, 104, 32,
		hwnd, (HMENU)(intptr_t)IDC_SELECTOR_QUIT, hInst, NULL );
	SendMessageA( hwndQuit, WM_SETFONT, (WPARAM)hFont, TRUE );

	Sys_SyncWinSelectorState( state, qtrue );
	return hwnd;
}

static void Sys_DestroyWinSelectorWindow( HINSTANCE hInst, HWND hwnd, HFONT hFont, HFONT hBoldFont )
{
	if ( hwnd ) {
		DestroyWindow( hwnd );
	}
	UnregisterClassA( "Aiq3GameSelectorWindow", hInst );
	if ( hBoldFont && hBoldFont != hFont ) {
		DeleteObject( hBoldFont );
	}
	if ( hFont && hFont != GetStockObject( DEFAULT_GUI_FONT ) ) {
		DeleteObject( hFont );
	}
}

const gameSelectorEntry_t *Sys_PromptGameSelector( void )
{
	HINSTANCE hInst = GetModuleHandleA( NULL );
	HFONT hFont = NULL, hBoldFont = NULL;
	winSelectorState_t state;
	HWND hwnd;
	MSG msg;

	hwnd = Sys_CreateWinSelectorWindow( hInst, &state, &hFont, &hBoldFont, qfalse );
	if ( !hwnd ) {
		Sys_DestroyWinSelectorWindow( hInst, NULL, hFont, hBoldFont );
		Sys_SetSelectedGameEntry( &s_gameEntries[0] );
		return Sys_GetSelectedGameEntry();
	}

	ShowWindow( hwnd, SW_SHOWNORMAL );
	UpdateWindow( hwnd );
	SetForegroundWindow( hwnd );
	if ( state.hwndChecks[0] ) {
		SetFocus( state.hwndChecks[0] );
	}

	while ( !state.done ) {
		BOOL ret = GetMessageA( &msg, NULL, 0, 0 );
		if ( ret <= 0 ) {
			state.accepted = qfalse;
			break;
		}
		if ( msg.message == WM_KEYDOWN && msg.wParam == VK_RETURN ) {
			SendMessageA( hwnd, WM_COMMAND, MAKEWPARAM( IDC_SELECTOR_LAUNCH, BN_CLICKED ), (LPARAM)state.hwndLaunch );
			continue;
		}
		if ( msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE ) {
			SendMessageA( hwnd, WM_COMMAND, MAKEWPARAM( IDC_SELECTOR_QUIT, BN_CLICKED ), 0 );
			continue;
		}
		if ( !IsDialogMessageA( hwnd, &msg ) ) {
			TranslateMessage( &msg );
			DispatchMessageA( &msg );
		}
	}

	Sys_DestroyWinSelectorWindow( hInst, hwnd, hFont, hBoldFont );

	if ( !state.accepted ) {
		return NULL;
	}

	return Sys_GetSelectedGameEntry();
}

qboolean Sys_CaptureGameSelectorPreviewBmp( const char *bmpPath )
{
	HINSTANCE hInst = GetModuleHandleA( NULL );
	HFONT hFont = NULL, hBoldFont = NULL;
	winSelectorState_t state;
	HWND hwnd;
	MSG msg;
	RECT rc;
	int w, h, rowStride, imgSize;
	HDC hdcScreen, hdcMem;
	HBITMAP hbm, hbmOld;
	BITMAPFILEHEADER bfh;
	BITMAPINFOHEADER bih;
	byte *pixels = NULL;
	FILE *fp = NULL;
	qboolean ok = qfalse;

	if ( !bmpPath || !bmpPath[0] ) {
		return qfalse;
	}

	hwnd = Sys_CreateWinSelectorWindow( hInst, &state, &hFont, &hBoldFont, qtrue );
	if ( !hwnd ) {
		Sys_DestroyWinSelectorWindow( hInst, NULL, hFont, hBoldFont );
		return qfalse;
	}

	ShowWindow( hwnd, SW_SHOWNORMAL );
	UpdateWindow( hwnd );
	while ( PeekMessageA( &msg, NULL, 0, 0, PM_REMOVE ) ) {
		TranslateMessage( &msg );
		DispatchMessageA( &msg );
	}
	Sleep( 60 );
	while ( PeekMessageA( &msg, NULL, 0, 0, PM_REMOVE ) ) {
		TranslateMessage( &msg );
		DispatchMessageA( &msg );
	}

	GetWindowRect( hwnd, &rc );
	w = rc.right - rc.left;
	h = rc.bottom - rc.top;
	if ( w > 0 && h > 0 ) {
		hdcScreen = GetDC( NULL );
		hdcMem = CreateCompatibleDC( hdcScreen );
		hbm = CreateCompatibleBitmap( hdcScreen, w, h );
		hbmOld = (HBITMAP)SelectObject( hdcMem, hbm );

		if ( !PrintWindow( hwnd, hdcMem, 0 ) ) {
			HDC hdcWin = GetWindowDC( hwnd );
			BitBlt( hdcMem, 0, 0, w, h, hdcWin, 0, 0, SRCCOPY );
			ReleaseDC( hwnd, hdcWin );
		}

		rowStride = ( ( w * 3 + 3 ) & ~3 );
		imgSize = rowStride * h;

		Com_Memset( &bih, 0, sizeof( bih ) );
		bih.biSize = sizeof( bih );
		bih.biWidth = w;
		bih.biHeight = h;
		bih.biPlanes = 1;
		bih.biBitCount = 24;
		bih.biCompression = BI_RGB;
		bih.biSizeImage = imgSize;

		pixels = (byte *)malloc( imgSize );
		if ( pixels && GetDIBits( hdcMem, hbm, 0, h, pixels, (BITMAPINFO *)&bih, DIB_RGB_COLORS ) ) {
			Com_Memset( &bfh, 0, sizeof( bfh ) );
			bfh.bfType = 0x4D42;
			bfh.bfOffBits = sizeof( bfh ) + sizeof( bih );
			bfh.bfSize = bfh.bfOffBits + imgSize;

			fp = fopen( bmpPath, "wb" );
			if ( fp ) {
				fwrite( &bfh, sizeof( bfh ), 1, fp );
				fwrite( &bih, sizeof( bih ), 1, fp );
				fwrite( pixels, 1, imgSize, fp );
				fclose( fp );
				ok = qtrue;
			}
		}

		free( pixels );
		SelectObject( hdcMem, hbmOld );
		DeleteObject( hbm );
		DeleteDC( hdcMem );
		ReleaseDC( NULL, hdcScreen );
	}

	Sys_DestroyWinSelectorWindow( hInst, hwnd, hFont, hBoldFont );
	return ok;
}

#elif !defined(DEDICATED)

const gameSelectorEntry_t *Sys_PromptGameSelector( void )
{
	SDL_MessageBoxButtonData buttons[ARRAY_LEN( s_gameEntries ) + 3];
	SDL_MessageBoxData boxData;
	char message[1024];
	int i, btnCount = 0;
	int buttonId = -1;

	Q_strncpyz( message, "Choose which game path(s) aiq3 should mount:\n\n", sizeof( message ) );
	for ( i = 0; i < (int)ARRAY_LEN( s_gameEntries ); i++ ) {
		const gameSelectorEntry_t *e = &s_gameEntries[i];
		Q_strcat( message, sizeof( message ),
			va( "%s: %s (%s)\n", e->title, e->basePath, e->baseGame ) );
		buttons[btnCount].flags = ( i == 0 ) ? SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT : 0;
		buttons[btnCount].buttonid = i;
		buttons[btnCount].text = e->title;
		btnCount++;
	}

	if ( ARRAY_LEN( s_gameEntries ) >= 2 ) {
		buttons[btnCount].flags = 0;
		buttons[btnCount].buttonid = 100;
		buttons[btnCount].text = "Both (Q3 Primary)";
		btnCount++;

		buttons[btnCount].flags = 0;
		buttons[btnCount].buttonid = 101;
		buttons[btnCount].text = "Both (RTCW Primary)";
		btnCount++;
	}

	buttons[btnCount].flags = SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT;
	buttons[btnCount].buttonid = -1;
	buttons[btnCount].text = "Quit";
	btnCount++;

	Com_Memset( &boxData, 0, sizeof( boxData ) );
	boxData.flags = SDL_MESSAGEBOX_INFORMATION;
	boxData.title = "aiq3 - Select Game Assets (Multi-Mount)";
	boxData.message = message;
	boxData.numbuttons = btnCount;
	boxData.buttons = buttons;

	if ( SDL_ShowMessageBox( &boxData, &buttonId ) < 0 || buttonId < 0 ) {
		return NULL;
	}

	if ( buttonId == 100 ) {
		Sys_ParseGameSelectorSpec( "q3,rtcw" );
		return Sys_GetSelectedGameEntry();
	}
	if ( buttonId == 101 ) {
		Sys_ParseGameSelectorSpec( "rtcw,q3" );
		return Sys_GetSelectedGameEntry();
	}

	Sys_SetSelectedGameEntry( Sys_GetGameSelectorEntry( buttonId ) );
	return Sys_GetSelectedGameEntry();
}

qboolean Sys_CaptureGameSelectorPreviewBmp( const char *bmpPath )
{
	(void)bmpPath;
	return qfalse;
}

#else

const gameSelectorEntry_t *Sys_PromptGameSelector( void )
{
	Sys_SetSelectedGameEntry( &s_gameEntries[0] );
	return Sys_GetSelectedGameEntry();
}

qboolean Sys_CaptureGameSelectorPreviewBmp( const char *bmpPath )
{
	(void)bmpPath;
	return qfalse;
}

#endif
