#include "rules_situation.h"

#include <stddef.h>

bool is_pitch_hush_active(const MatchSession* match)
{
    if (match == NULL) return false;
    if (match->return_play.kind != RETURN_NONE) return false;
    return match->catching_action.kind == CATCHING_ACTION_PITCHING || match->ball.pitch_in_flight == 1;
}
