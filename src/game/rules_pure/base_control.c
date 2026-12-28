#include "base_control.h"
#include "field.h"
#include "rules_state.h"
#include "world.h"
#include "vector_math.h"
#include <math.h>

int get_base_controller(const MatchSession* game, const RefereeState* referee, BaseID base)
{
    if (base < 0 || base >= BASE_COUNT) return -1;

    int bestCandidate = -1;
    int highestBaseAtPitch = -2;
    const int bat_base = team_player_begin(game->batting_team);

    for (int slot = 0; slot < ROSTER_SIZE; slot++) {
        const int pid = bat_base + slot;
        if (referee->batting_players[slot].current_safety_base == base &&
            game->players[pid].batting.presence.base_id == base) {
            int baseAtPitch = (int)referee->batting_players[slot].base_at_pitch_start;
            if (baseAtPitch > highestBaseAtPitch) {
                highestBaseAtPitch = baseAtPitch;
                bestCandidate = pid;
            }
        }
    }
    return bestCandidate;
}

// §15: a fielder is in a base when he touches it, and a foot touches this far from the middle of the body.
#define FOOT_REACH 0.40f

// Is (x, z) on the left of the line from `from` towards `towards`, or within a foot of it?
static bool on_left_of(Vector3D from, Vector3D towards, float x, float z)
{
    const float dx = towards.x - from.x;
    const float dz = towards.z - from.z;
    return dx * (z - from.z) - dz * (x - from.x) <= FOOT_REACH * sqrtf(dx * dx + dz * dz);
}

bool field_base_touched(const FieldPositions* field, BaseID base, float x, float z)
{
    const Vector3D centre = base == BASE_FIRST    ? field->first_base
                            : base == BASE_SECOND ? field->second_base
                                                  : field->third_base;
    if (!vec3_is_small_enough_circle_xz(x - centre.x, z - centre.z, BASE_RADIUS + FOOT_REACH)) return false;
    // First base is the quarter between the side line and the line to second base; the other two are the halves of
    // their circles inside the field.
    if (base == BASE_FIRST) {
        return on_left_of(field->first_base, field->second_base, x, z) &&
               on_left_of(field->left_point, field->first_base, x, z);
    }
    return fabsf(x) <= fabsf(centre.x) + FOOT_REACH;
}

int get_ball_at_base_index(const MatchSession* match, const FieldPositions* field_positions)
{
    if (match->ball.holder == -1) return -1;

    // A held ball is where its holder is (update_ball_to_player), so its place answers for his feet.
    const Vector3D ball = match->ball.location;

    // Home is the half circle behind the home line, round the line's middle.
    if (ball.z > HOME_LINE_Z &&
        vec3_is_small_enough_circle_xz(ball.x - field_positions->pitch_plate.x, ball.z - HOME_LINE_Z, HOME_RADIUS)) {
        return BASE_HOME;
    }
    for (int base = BASE_FIRST; base < BASE_COUNT; base++) {
        if (field_base_touched(field_positions, (BaseID)base, ball.x, ball.z)) return base;
    }
    return -1;
}

int ball_is_home(const MatchSession* match, const FieldPositions* field_positions)
{
    return get_ball_at_base_index(match, field_positions) == 0;
}
