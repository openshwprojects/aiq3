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
	}
};

static const gameSelectorEntry_t *s_selectedEntry = NULL;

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

	fprintf( stdout, "Configured aiq3 game paths:\n" );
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
	return s_selectedEntry;
}

void Sys_SetSelectedGameEntry( const gameSelectorEntry_t *entry )
{
	s_selectedEntry = entry;
}

#if defined(_WIN32) && !defined(DEDICATED)

#define IDC_SELECTOR_LIST   1001
#define IDC_SELECTOR_STATUS 1002
#define IDC_SELECTOR_LAUNCH IDOK
#define IDC_SELECTOR_QUIT   IDCANCEL

typedef struct {
	HWND hwndList;
	HWND hwndStatus;
	int selectedIndex;
	qboolean done;
	qboolean accepted;
} winSelectorState_t;

static void Sys_UpdateWinSelectorStatus( winSelectorState_t *state )
{
	int sel;
	const gameSelectorEntry_t *entry;
	char statusBuf[MAX_OSPATH * 2];

	if ( !state || !state->hwndList || !state->hwndStatus ) {
		return;
	}

	sel = (int)SendMessageA( state->hwndList, LB_GETCURSEL, 0, 0 );
	entry = Sys_GetGameSelectorEntry( sel );
	if ( !entry ) {
		SetWindowTextA( state->hwndStatus, "No game selected." );
		return;
	}

	Com_sprintf( statusBuf, sizeof( statusBuf ),
		"Asset directory: %s\\%s   (%s)",
		entry->basePath,
		entry->baseGame,
		Sys_GameSelectorPathExists( entry ) ? "Found on disk" : "Directory not found" );
	SetWindowTextA( state->hwndStatus, statusBuf );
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

			if ( ctrlId == IDC_SELECTOR_LIST ) {
				if ( notifyCode == LBN_SELCHANGE ) {
					Sys_UpdateWinSelectorStatus( state );
					return 0;
				}
				if ( notifyCode == LBN_DBLCLK ) {
					int sel = (int)SendMessageA( state->hwndList, LB_GETCURSEL, 0, 0 );
					if ( sel != LB_ERR ) {
						state->selectedIndex = sel;
						state->accepted = qtrue;
						state->done = qtrue;
					}
					return 0;
				}
			} else if ( ctrlId == IDC_SELECTOR_LAUNCH ) {
				int sel = (int)SendMessageA( state->hwndList, LB_GETCURSEL, 0, 0 );
				if ( sel != LB_ERR ) {
					state->selectedIndex = sel;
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

const gameSelectorEntry_t *Sys_PromptGameSelector( void )
{
	static const char *CLASS_NAME = "Aiq3GameSelectorWindow";
	HINSTANCE hInst = GetModuleHandleA( NULL );
	WNDCLASSEXA wc;
	NONCLIENTMETRICSA ncm;
	HFONT hFont = NULL;
	HFONT hBoldFont = NULL;
	HWND hwnd;
	HWND hwndTitle;
	HWND hwndSubtitle;
	HWND hwndLaunch;
	HWND hwndQuit;
	RECT winRect;
	int winW, winH, screenW, screenH, posX, posY, i;
	winSelectorState_t state;
	MSG msg;

	Com_Memset( &state, 0, sizeof( state ) );
	state.selectedIndex = 0;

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

	winRect.left = 0;
	winRect.top = 0;
	winRect.right = 660;
	winRect.bottom = 260;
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
		"aiq3 - Select Game Assets",
		WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
		posX, posY, winW, winH,
		NULL, NULL, hInst, &state );

	if ( !hwnd ) {
		if ( hBoldFont && hBoldFont != hFont ) {
			DeleteObject( hBoldFont );
		}
		if ( hFont && hFont != GetStockObject( DEFAULT_GUI_FONT ) ) {
			DeleteObject( hFont );
		}
		return &s_gameEntries[0];
	}

	hwndTitle = CreateWindowExA(
		0, "STATIC", "Select Game Installation",
		WS_CHILD | WS_VISIBLE,
		18, 14, 624, 24,
		hwnd, NULL, hInst, NULL );
	SendMessageA( hwndTitle, WM_SETFONT, (WPARAM)hBoldFont, TRUE );

	hwndSubtitle = CreateWindowExA(
		0, "STATIC", "Choose which game path aiq3 should mount for loading assets:",
		WS_CHILD | WS_VISIBLE,
		18, 40, 624, 20,
		hwnd, NULL, hInst, NULL );
	SendMessageA( hwndSubtitle, WM_SETFONT, (WPARAM)hFont, TRUE );

	state.hwndList = CreateWindowExA(
		WS_EX_CLIENTEDGE, "LISTBOX", "",
		WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT,
		18, 66, 624, 112,
		hwnd, (HMENU)(intptr_t)IDC_SELECTOR_LIST, hInst, NULL );
	SendMessageA( state.hwndList, WM_SETFONT, (WPARAM)hFont, TRUE );

	for ( i = 0; i < (int)ARRAY_LEN( s_gameEntries ); i++ ) {
		const gameSelectorEntry_t *e = &s_gameEntries[i];
		char itemText[MAX_OSPATH * 2];
		Com_sprintf( itemText, sizeof( itemText ),
			"%s  [%s]  -  %s  (%s)",
			e->title,
			e->baseGame,
			e->basePath,
			Sys_GameSelectorPathExists( e ) ? "Found" : "Missing" );
		SendMessageA( state.hwndList, LB_ADDSTRING, 0, (LPARAM)itemText );
	}

	SendMessageA( state.hwndList, LB_SETCURSEL, 0, 0 );

	state.hwndStatus = CreateWindowExA(
		0, "STATIC", "",
		WS_CHILD | WS_VISIBLE,
		18, 186, 624, 20,
		hwnd, (HMENU)(intptr_t)IDC_SELECTOR_STATUS, hInst, NULL );
	SendMessageA( state.hwndStatus, WM_SETFONT, (WPARAM)hFont, TRUE );

	hwndLaunch = CreateWindowExA(
		0, "BUTTON", "Launch",
		WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON,
		434, 214, 100, 30,
		hwnd, (HMENU)(intptr_t)IDC_SELECTOR_LAUNCH, hInst, NULL );
	SendMessageA( hwndLaunch, WM_SETFONT, (WPARAM)hFont, TRUE );

	hwndQuit = CreateWindowExA(
		0, "BUTTON", "Quit",
		WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
		542, 214, 100, 30,
		hwnd, (HMENU)(intptr_t)IDC_SELECTOR_QUIT, hInst, NULL );
	SendMessageA( hwndQuit, WM_SETFONT, (WPARAM)hFont, TRUE );

	Sys_UpdateWinSelectorStatus( &state );

	ShowWindow( hwnd, SW_SHOWNORMAL );
	UpdateWindow( hwnd );
	SetForegroundWindow( hwnd );
	SetFocus( state.hwndList );

	while ( !state.done ) {
		BOOL ret = GetMessageA( &msg, NULL, 0, 0 );
		if ( ret <= 0 ) {
			state.accepted = qfalse;
			break;
		}
		if ( msg.message == WM_KEYDOWN && msg.wParam == VK_RETURN ) {
			SendMessageA( hwnd, WM_COMMAND, MAKEWPARAM( IDC_SELECTOR_LAUNCH, BN_CLICKED ), (LPARAM)hwndLaunch );
			continue;
		}
		if ( msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE ) {
			SendMessageA( hwnd, WM_COMMAND, MAKEWPARAM( IDC_SELECTOR_QUIT, BN_CLICKED ), (LPARAM)hwndQuit );
			continue;
		}
		if ( !IsDialogMessageA( hwnd, &msg ) ) {
			TranslateMessage( &msg );
			DispatchMessageA( &msg );
		}
	}

	DestroyWindow( hwnd );
	UnregisterClassA( CLASS_NAME, hInst );

	if ( hBoldFont && hBoldFont != hFont ) {
		DeleteObject( hBoldFont );
	}
	if ( hFont && hFont != GetStockObject( DEFAULT_GUI_FONT ) ) {
		DeleteObject( hFont );
	}

	if ( !state.accepted ) {
		return NULL;
	}

	return Sys_GetGameSelectorEntry( state.selectedIndex );
}

#elif !defined(DEDICATED)

const gameSelectorEntry_t *Sys_PromptGameSelector( void )
{
	SDL_MessageBoxButtonData buttons[ARRAY_LEN( s_gameEntries ) + 1];
	SDL_MessageBoxData boxData;
	char message[1024];
	int i;
	int buttonId = -1;

	Q_strncpyz( message, "Choose which game path aiq3 should mount:\n\n", sizeof( message ) );
	for ( i = 0; i < (int)ARRAY_LEN( s_gameEntries ); i++ ) {
		const gameSelectorEntry_t *e = &s_gameEntries[i];
		Q_strcat( message, sizeof( message ),
			va( "%s: %s (%s)\n", e->title, e->basePath, e->baseGame ) );
		buttons[i].flags = ( i == 0 ) ? SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT : 0;
		buttons[i].buttonid = i;
		buttons[i].text = e->title;
	}

	buttons[ARRAY_LEN( s_gameEntries )].flags = SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT;
	buttons[ARRAY_LEN( s_gameEntries )].buttonid = -1;
	buttons[ARRAY_LEN( s_gameEntries )].text = "Quit";

	Com_Memset( &boxData, 0, sizeof( boxData ) );
	boxData.flags = SDL_MESSAGEBOX_INFORMATION;
	boxData.title = "aiq3 - Select Game Assets";
	boxData.message = message;
	boxData.numbuttons = (int)ARRAY_LEN( buttons );
	boxData.buttons = buttons;

	if ( SDL_ShowMessageBox( &boxData, &buttonId ) < 0 || buttonId < 0 ) {
		return NULL;
	}

	return Sys_GetGameSelectorEntry( buttonId );
}

#else

const gameSelectorEntry_t *Sys_PromptGameSelector( void )
{
	return &s_gameEntries[0];
}

#endif
