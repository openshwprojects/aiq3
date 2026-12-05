/* Shared snapshot contract for diagnostic native CoD character previews. */
#ifndef BG_COD_ACTOR_H
#define BG_COD_ACTOR_H

/* ET_GENERAL only; the RTCW preview/spirit markers occupy 0x41 and 0x42. */
#define COD_ACTOR_MARKER 0x43
#define COD_ACTOR_MOODY 1
#define COD_ACTOR_BARE 0
#define COD_ACTOR_BODY "xmodel/character_Moody"

/* generic1: marker; clientNum: appearance profile; frame: appearance stage;
 * modelindex: body CS_MODELS index; time: spawn time, reserved for animation.
 * pos.trBase is the model's feet, not the Q3 player hull's centre.
 * These stationary previews do not imply CoD AI or campaign script support. */

#endif
