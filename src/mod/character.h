#ifndef BANJOCOOP_CHARACTER_H
#define BANJOCOOP_CHARACTER_H

#include "ultra64.h"

/* Update the live character-swap menu (D-pad Left) and keep the selected model applied. */
void character_update(void);

/* Returns the currently selected custom model asset ID, or 0 for Default (Banjo & transformations). */
u32 character_get_model_id(void);

/* Non-zero while the character-select overlay is open and capturing input. */
u32 character_is_menu_open(void);

#endif
