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

// §6 / §29(1): check whether a ball's XZ position is outside the legal playing field, including
// behind kotiraja, outside the diagonal front lines or parallel sidelines, beyond takaraja, or
// inside/on the front arc (etukaari, R = ETUKAARI_RADIUS from the centre of the pitching plate).
int is_ball_out_of_bounds(const BallInfo* ballInfo, const FieldPositions* fieldPositions)
{
    const float bx = ballInfo->location.x;
    const float bz = ballInfo->location.z;

    if (bz <= fieldPositions->back_left_point.z || bx >= fieldPositions->back_right_point.x ||
        bx <= fieldPositions->back_left_point.x || bz >= HOME_LINE_Z) {
        return 1;
    }

    const float dx_plate = bx - fieldPositions->pitch_plate.x;
    const float dz_plate = bz - fieldPositions->pitch_plate.z;
    if (dx_plate * dx_plate + dz_plate * dz_plate <= ETUKAARI_RADIUS * ETUKAARI_RADIUS) {
        return 1;
    }

    const float z0 = SIDELINE_APEX_Z;
    const float slope_right = (fieldPositions->right_point.z - z0) / fieldPositions->right_point.x;
    const float slope_left = -(fieldPositions->left_point.z - z0) / (-fieldPositions->left_point.x);
    if (bz - slope_right * bx - z0 < 0.0f && bz - slope_left * bx - z0 < 0.0f) {
        return 0;
    }
    return 1;
}
