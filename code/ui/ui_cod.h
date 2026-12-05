/* CoD menu asset helpers. Call only while the CoD menu set is active. */
#ifndef UI_COD_H
#define UI_COD_H

/* Resets the stable translation/sound caches and reads menu sound aliases. */
void UI_CodInit( void );

/* Resolves @NAMESPACE_REFERENCE from English localizedstrings .str files.
 * Untranslated strings are returned unchanged. Cached results last until init. */
const char *UI_CodTranslate( const char *text );

/* Known aliases resolve to existing VFS sound paths; literal paths pass through.
 * Unknown aliases return NULL so callers do not register the default beep. */
const char *UI_CodSoundPath( const char *name );

#endif
