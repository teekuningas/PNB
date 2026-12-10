#ifndef SOUND_H
#define SOUND_H

// What the client plays. The engine never names a sound: the game screen chooses one from the tick's facts,
// and the menus start and stop their music.
#define SOUND_MENU 1
#define SOUND_SWING 2
#define SOUND_CATCH 3

int init_sound(int sound_enabled);
void update_sound(int sound_enabled, int* play_sound_effect, int* stop_sound_effect);
int clean_sound(void);

#endif /* SOUND_H */
