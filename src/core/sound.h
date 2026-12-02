#ifndef SOUND_H
#define SOUND_H

int init_sound(int sound_enabled);
void update_sound(int sound_enabled, int* play_sound_effect, int* stop_sound_effect);
int clean_sound(void);

#endif /* SOUND_H */
