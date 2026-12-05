/* Shared snapshot contract for diagnostic native CoD character previews. */
#ifndef BG_COD_ACTOR_H
#define BG_COD_ACTOR_H

/* ET_GENERAL only; the RTCW preview/spirit markers occupy 0x41 and 0x42. */
#define COD_ACTOR_MARKER 0x43
#define COD_ACTOR_MOODY 1
#define COD_ACTOR_BARE 0
#define COD_ACTOR_HEAD 1
#define COD_ACTOR_EQUIPPED 2
#define COD_ACTOR_IDLE 3
#define COD_ACTOR_BODY "xmodel/character_Moody"
#define COD_ACTOR_HEAD_MODEL "xmodel/head_Moody_training"
#define COD_ACTOR_HELMET_MODEL "xmodel/gear_US_helmet"
#define COD_ACTOR_GEAR_MODEL "xmodel/gear_US_Moody"
#define COD_ACTOR_IDLE_CLIP "xanim/training_foley_breathing_loop"

/* generic1: marker; clientNum: appearance profile; frame: appearance/animation stage;
 * modelindex: body CS_MODELS index; modelindex2: head index (zero when bare);
 * torsoAnim: helmet index; legsAnim: gear index (zero before equipped);
 * time: spawn time and idle animation epoch. All model indexes are 8 bits.
 * pos.trBase is the model's feet, not the Q3 player hull's centre.
 * These stationary previews do not imply CoD AI or campaign script support. */

#endif
