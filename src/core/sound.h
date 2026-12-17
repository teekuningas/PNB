#ifndef SOUND_H
#define SOUND_H

// What the client plays. The engine never names a sound: the client's soundscape derives
// crisp one-shot triggers from TickFacts and the crowd's rounds of applause, while the menus
// start and stop the classic menu music (`data/sounds/menu.flac`). All audio assets live
// uniformly under `data/sounds/` and are decoded once at startup.
#include "soundscape.h"

#define SOUND_MENU 1

int init_sound(int sound_enabled);
void update_sound(int sound_enabled, int* play_sound_effect, int* stop_sound_effect);
void sound_apply_frame(int sound_enabled, const SoundscapeFrame* frame);
int clean_sound(void);

#endif /* SOUND_H */
