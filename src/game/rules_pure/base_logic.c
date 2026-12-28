#include "base_logic.h"
#include "field.h"
#include "world.h"

BaseID base_get_next(BaseID id)
{
    if (id == BASE_HOME) return BASE_FIRST;
    if (id == BASE_FIRST) return BASE_SECOND;
    if (id == BASE_SECOND) return BASE_THIRD;
    if (id == BASE_THIRD) return BASE_HOME_SCORED;
    if (id == BASE_HOME_SCORED) return BASE_NONE;
    return BASE_NONE;
}

BaseID base_get_prev(BaseID id)
{
    if (id == BASE_FIRST) return BASE_HOME;
    if (id == BASE_SECOND) return BASE_FIRST;
    if (id == BASE_THIRD) return BASE_SECOND;
    if (id == BASE_HOME_SCORED) return BASE_THIRD;
    return BASE_NONE;
}

bool base_is_safe_haven(BaseID id)
{
    return (id >= BASE_HOME && id <= BASE_THIRD);
}

bool base_is_index(BaseID id)
{
    return (id >= BASE_HOME && id <= BASE_THIRD);
}

bool base_can_advance(BaseID id)
{
    // Logic from legacy code: "base >= 0 &&base < 3" -> HOME, 1st, 2nd.
    return (id >= BASE_HOME && id <= BASE_SECOND);
}

bool base_is_at_least(BaseID id, BaseID threshold)
{
    return id >= threshold;
}

int base_cmp(BaseID a, BaseID b)
{
    if (a > b) return 1;
    if (a < b) return -1;
    return 0;
}

int base_to_int_index(BaseID id)
{
    if (base_is_index(id)) {
        return (int)id;
    }
    return -1;
}

bool player_is_safe_from_fly(PlayerUnitState state, BaseID current_base, BaseID original_base)
{
    // §36 / §39: A runner is safe from a caught fly (koppi) only while advancing on a free walk,
    // or while still settled (ON_BASE / AT_BAT) on their pitch-start base. Leaving that base —
    // whether still between bases or already arrived at a later base — leaves them vulnerable.
    if (state == PLAYER_STATE_ADVANCING_FREELY) {
        return true;
    }
    if (current_base != original_base) {
        return false;
    }
    return state == PLAYER_STATE_ON_BASE || state == PLAYER_STATE_AT_BAT;
}

int count_active_batting_players(const MatchSession* match)
{
    int count = 0;
    const int begin = team_player_begin(match->batting_team);
    const int end = team_player_end(match->batting_team);
    for (int i = begin; i < end; i++) {
        // Player is considered active on field if they have a valid base assignment.
        // This includes AT_BAT (Base 0), SAFE (Bases 1-3), RUNNING (between bases).
        // It excludes BASE_NONE (Out, Wounded/removed, Scored/removed).
        if (match->players[i].batting.presence.base_id != BASE_NONE) {
            count++;
        }
    }
    return count;
}

// so a little function to check if ball's x and z coordinates indicate that ball is out of the
// playing field.
int is_ball_out_of_bounds(const BallInfo* ballInfo, const FieldPositions* fieldPositions)
{
    int value = 1;
    // first, is ball behind the line at the back, or too much at right or too much at left
    // or in front of the homeline
    // if not, continue
    if (ballInfo->location.z > fieldPositions->back_left_point.z &&
        ballInfo->location.x < fieldPositions->back_right_point.x &&
        ballInfo->location.x > fieldPositions->back_left_point.x && ballInfo->location.z < HOME_LINE_Z) {
        float z0 = 1.155f;
        float x = fieldPositions->right_point.x;
        float z = fieldPositions->right_point.z - z0;
        float slope1 = z / x;
        float slope2;
        x = -fieldPositions->left_point.x;
        z = -(fieldPositions->left_point.z - z0);
        slope2 = z / x;
        // then here we just have basic line equations to check if the ball is
        // out or inside the lines from pitch_plate to right_point and left_point.
        if (ballInfo->location.z - slope1 * ballInfo->location.x - z0 < 0 &&
            ballInfo->location.z - slope2 * ballInfo->location.x - z0 < 0) {
            value = 0;
        }
    }
    return value;
}
