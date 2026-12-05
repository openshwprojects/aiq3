/*
 * Translate equivalent engine fields used by the original CoD menus.
 * Preserve authored labels, choices, visibility, item types and scripts,
 * including controls whose underlying gameplay is not implemented yet.
 */
#include "ui_codmenu.h"

extern displayContextDef_t *DC;

void UI_CodConfigureMenu(menuDef_t *menu) {
	int i;
	if (!DC->codMenus) return;

	for (i = 0; i < menu->itemCount; i++) {
		itemDef_t *item = menu->items[i];
		if (!item->cvar) continue;
		if (item->type == ITEM_TYPE_BIND) {
			if (!Q_stricmp(item->cvar, "+gostand")) {
				item->cvar = String_Alloc("+moveup");
			}
			continue;
		}
		if (!Q_stricmp(item->cvar, "mss_volume")) {
			item->cvar = String_Alloc("s_volume");
		} else if (!Q_stricmp(item->cvar, "cg_blood")) {
			item->cvar = String_Alloc("com_blood");
		} else if (item->type == ITEM_TYPE_MULTI && !Q_stricmp(item->cvar, "cg_brass")) {
			multiDef_t *multi = (multiDef_t *)item->typeData;
			item->cvar = String_Alloc("cg_brassTime");
			if (multi && !multi->strDef && multi->count == 2) multi->cvarValue[0] = 2500;
		}
	}
}
