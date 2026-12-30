#include "base_control.h"
#include "base_logic.h"
#include "field.h"
#include "field_layout.h"
#include "rules_state.h"
#include "world.h"

bool runner_holds_base(const RefereePlayerState* legal, BaseID base)
{
    if (!base_is_safe_haven(base)) return false;
    if (legal->current_safety_base != base) return false;
    return legal->status == PLAYER_STATUS_ACTIVE;
}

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

int get_ball_at_base_index(const MatchSession* match, const FieldPositions* field_positions)
{
    if (match->ball.holder == -1) return -1;

    // A held ball is where its holder is (update_ball_to_player), so its place answers for his feet.
    const Vector3D ball = match->ball.location;

    for (int base = BASE_HOME; base < BASE_COUNT; base++) {
        if (base_touched(field_positions, (BaseID)base, ball.x, ball.z)) return base;
    }
    return -1;
}

int ball_is_home(const MatchSession* match, const FieldPositions* field_positions)
{
    return get_ball_at_base_index(match, field_positions) == 0;
}
