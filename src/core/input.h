#ifndef INPUT_H
#define INPUT_H

#include "key_config.h"
#include "key_states.h"
#include "session.h"

int init_input(StateInfo* stateInfo);
void update_input(StateInfo* stateInfo, const unsigned char phys_down[PHYS_KEY_COUNT]);
void reset_input_state(KeyStates* keyStates);
void clear_released_keys(KeyStates* keyStates);

// True if any human pad released `key` this frame. Input source is independent
// of team control, so watcher-facing screens (e.g. game over) use this to accept
// input regardless of which team(s) the AI controlled. Only real pads are read,
// never the phantom CONTROL_AI slot.
int any_human_released(const KeyStates* keyStates, int key);

#endif /* INPUT_H */
