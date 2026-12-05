/*
 * Adapt the original CoD menu definitions to supported engine features.
 * The retail layout, artwork, translated labels and interaction scripts remain
 * authoritative; unavailable gameplay settings must not pretend to work.
 */
#include "ui_codmenu.h"

extern displayContextDef_t *DC;
extern int BindingIDFromName(const char *name);

static qboolean Cod_MenuName(const menuDef_t *menu, const char *name) {
	return menu->window.name && !Q_stricmp(menu->window.name, name);
}

static qboolean Cod_ItemName(const itemDef_t *item, const char *name) {
	return item->window.name && !Q_stricmp(item->window.name, name);
}

static qboolean Cod_ItemCvar(const itemDef_t *item, const char *name) {
	return item->cvar && !Q_stricmp(item->cvar, name);
}

static qboolean Cod_ScriptCalls(const char *script, const char *command, const char *argument) {
	char *cursor = (char *)script;
	const char *token;
	if (!script) return qfalse;
	while (*(token = COM_ParseExt(&cursor, qfalse))) {
		if (!Q_stricmp(token, command)) {
			token = COM_ParseExt(&cursor, qfalse);
			if (!Q_stricmp(token, argument)) return qtrue;
		}
	}
	return qfalse;
}

static void Cod_Unavailable(itemDef_t *item, qboolean mainMenu) {
	char label[512];
	if (item->text && *item->text) {
		Com_sprintf(label, sizeof(label), "%s (unavailable)", item->text);
		item->text = String_Alloc(label);
	}
	item->type = ITEM_TYPE_TEXT;
	item->window.flags |= WINDOW_DECORATION | WINDOW_FORECOLORSET;
	item->window.flags &= ~(WINDOW_HASFOCUS | WINDOW_MOUSEOVER | WINDOW_MOUSEOVERTEXT);
	item->window.foreColor[0] = item->window.foreColor[1] = item->window.foreColor[2] = 0.55f;
	item->window.foreColor[3] = 1.0f;
	item->action = item->onAccept = item->onFocus = item->leaveFocus = NULL;
	item->mouseEnter = item->mouseExit = item->mouseEnterText = item->mouseExitText = NULL;
	item->textalignment = ITEM_ALIGN_LEFT;
	item->textalignx = mainMenu ? 0 : 8;
	item->textscale = mainMenu ? 0.28f : 0.20f;
	if (mainMenu) item->window.rectClient.w = 245;
	item->textRect.w = item->textRect.h = 0;
}

static void Cod_ResolutionList(itemDef_t *item) {
	multiDef_t *multi;
	int i, width, height;
	char label[64];
	if (!item || item->type != ITEM_TYPE_MULTI) return;
	multi = (multiDef_t *)item->typeData;
	if (!multi || multi->strDef || multi->count >= MAX_MULTI_CVARS) return;
	width = (int)DC->getCVarValue("r_customwidth");
	height = (int)DC->getCVarValue("r_customheight");
	if (width < 1 || height < 1) {
		width = DC->glconfig.vidWidth;
		height = DC->glconfig.vidHeight;
	}
	Com_sprintf(label, sizeof(label), "%dx%d (custom)", width, height);
	for (i = multi->count; i > 0; i--) {
		multi->cvarList[i] = multi->cvarList[i - 1];
		multi->cvarValue[i] = multi->cvarValue[i - 1];
	}
	multi->cvarList[0] = String_Alloc(label);
	multi->cvarValue[0] = -1;
	multi->count++;
}

void UI_CodConfigureMenu(menuDef_t *menu) {
	int i;
	qboolean mainMenu = Cod_MenuName(menu, "main");
	if (!DC->codMenus) return;

	if (menu->window.name && !Q_stricmpn(menu->window.name, "options_", 8) &&
		!(menu->window.flags & WINDOW_POPUP)) {
		// Retail pages delegate cleanup to options_menu's onClose. Make it
		// explicit so Escape also closes a page opened without that parent.
		menu->onESC = String_Alloc(
			"close options_look ; close options_move ; close options_shoot ; "
			"close options_misc ; close options_graphics ; close options_sound ; "
			"close options_performance ; close options_credits ; close options_defaults ; "
			"close options_control_defaults ; close options_graphics_defaults ; "
			"close options_menu ; open main ;");
	}

	if (mainMenu) {
		// Keep the unavailable save/resume entries visible with an explanation.
		menu->onOpen = String_Alloc("play music_mainmenu ;");
	} else if (Cod_MenuName(menu, "options_sound")) {
		menu->onOpen = String_Alloc("uiScript loadControls ;");
	} else if (Cod_MenuName(menu, "options_graphics")) {
		menu->onOpen = String_Alloc(
			"uiScript loadControls ; "
			"exec \"setfromcvar ui_r_mode r_mode\"; "
			"exec \"setfromcvar ui_r_fullscreen r_fullscreen\"; "
			"exec \"setfromcvar ui_r_picmip r_picmip\"; "
			"exec \"setfromcvar ui_r_texturemode r_texturemode\"; "
			"exec \"setfromcvar ui_r_texturebits r_texturebits\";");
	} else if (Cod_MenuName(menu, "options_performance")) {
		// CoD's LOD scale/bias pairs do not describe the native XModel path.
		menu->onOpen = String_Alloc("uiScript loadControls ;");
		menu->onClose = NULL;
	}

	for (i = 0; i < menu->itemCount; i++) {
		itemDef_t *item = menu->items[i];
		if (mainMenu && (Cod_ItemName(item, "play") || Cod_ItemName(item, "resume") ||
			Cod_ItemName(item, "restart") || Cod_ItemName(item, "loadgame") ||
			Cod_ItemName(item, "playselection") || Cod_ItemName(item, "credit"))) {
			Cod_Unavailable(item, qtrue);
			continue;
		}

		if (item->type == ITEM_TYPE_BIND) {
			if (Cod_ItemCvar(item, "+gostand")) {
				item->cvar = String_Alloc("+moveup");
				item->text = String_Alloc("Jump");
			} else if (Cod_ItemCvar(item, "+moveup")) {
				item->text = String_Alloc("Jump");
			} else if (Cod_ItemCvar(item, "+speed")) {
				item->text = String_Alloc("Walk");
			} else if (Cod_ItemCvar(item, "toggle cl_run")) {
				item->text = String_Alloc("Toggle always run");
			} else if (Cod_ItemCvar(item, "weapalt")) {
				item->text = String_Alloc("Alternate weapon mode");
			}
			if (!item->cvar || BindingIDFromName(item->cvar) < 0) {
				Cod_Unavailable(item, qfalse);
			}
			continue;
		}

		if (Cod_ItemCvar(item, "mss_volume")) {
			item->cvar = String_Alloc("s_volume");
		} else if (item->type == ITEM_TYPE_MULTI && Cod_ItemCvar(item, "cg_brass")) {
			multiDef_t *multi = (multiDef_t *)item->typeData;
			item->cvar = String_Alloc("cg_brassTime");
			if (multi && !multi->strDef && multi->count == 2) multi->cvarValue[0] = 2500;
		} else if (item->type == ITEM_TYPE_MULTI && Cod_ItemCvar(item, "r_dynamiclight")) {
			multiDef_t *multi = (multiDef_t *)item->typeData;
			if (multi && !multi->strDef && multi->count == 3) {
				multi->cvarList[1] = multi->cvarList[2];
				multi->cvarValue[1] = multi->cvarValue[2];
				multi->count = 2;
			}
		} else if (Cod_ItemCvar(item, "ui_r_mode")) {
			Cod_ResolutionList(item);
		} else if (Cod_ItemCvar(item, "cg_subtitles") || Cod_ItemCvar(item, "ui_mss_khz") ||
			Cod_ItemCvar(item, "ui_mss_3d_provider") || Cod_ItemCvar(item, "ui_r_picmip2") ||
			Cod_ItemCvar(item, "ui_r_nv_fog_dist") || Cod_ItemCvar(item, "ui_language") ||
			Cod_ItemCvar(item, "r_dlightQuality") || Cod_ItemCvar(item, "ui_lod") ||
			Cod_ItemCvar(item, "ai_corpsecount") || Cod_ItemCvar(item, "r_nv_fogdist_mode") ||
			Cod_ItemCvar(item, "monkeytoy")) {
			Cod_Unavailable(item, qfalse);
		}

		if (Cod_MenuName(menu, "options_graphics") && Cod_ItemName(item, "graphicsapply")) {
			item->action = String_Alloc("play mouse_click ; open vid_restart_popmenu ;");
		}
		if (Cod_ItemName(item, "applylanguage") ||
			(Cod_MenuName(menu, "options_sound") && Cod_ItemName(item, "applysystem"))) {
			item->window.flags &= ~WINDOW_VISIBLE;
			item->action = NULL;
		}
		if (item->action && (Cod_ScriptCalls(item->action, "open", "options_control_defaults") ||
			Cod_ScriptCalls(item->action, "open", "options_graphics_defaults") ||
			Q_stristr(item->action, "default.cfg") || Q_stristr(item->action, "default_mp.cfg") ||
			Q_stristr(item->action, "cvar_restart") || Q_stristr(item->action, "setrecommended"))) {
			Cod_Unavailable(item, qfalse);
		}
	}
}
