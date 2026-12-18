#ifndef RULES_SITUATION_H
#define RULES_SITUATION_H

#include <stdbool.h>
#include "world.h"

// True during the quiet live-play beat from the lukkari's pitch windup through the vertical pitch.
bool is_pitch_hush_active(const MatchSession* match);

#endif /* RULES_SITUATION_H */
