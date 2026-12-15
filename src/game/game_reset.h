#ifndef GAME_RESET_H
#define GAME_RESET_H

#include "field.h"
#include "team_data.h"
#include "rules_state.h"
#include "world.h"

// Shared destination helpers — one source of truth for both dead-ball returns and reset recipes.
Vector3D reset_fielder_post_location(const FieldPositions* field_positions, int post_index);
Vector3D reset_batter_ready_location(const FieldPositions* field_positions);
Vector3D reset_batter_ready_orientation(const FieldPositions* field_positions);
Vector3D reset_contest_waiting_location(const FieldPositions* field_positions, int queue_offset);
Vector3D reset_bench_slot_location(Vector3D bench, int slot, int cols);
void reset_compute_kaari_locations(
    unsigned int* rng_seed, const FieldPositions* field_positions, const int batter_order[ROSTER_SIZE],
    Vector3D out_locations[ROSTER_SIZE]
);

void reset_for_new_half_inning(
    MatchSession* match, const FieldPositions* field_positions, const TeamData* team_data, const GameRulesState* rules
);
void reset_for_foul_play(MatchSession* match, const FieldPositions* field_positions, const GameRulesState* rules);
void reset_for_next_pair(
    MatchSession* match, const FieldPositions* field_positions, const Scoreboard* scoreboard,
    const HomeRunContestState* hrcs
);

void initialize_action_info(MatchSession* match);

#endif // GAME_RESET_H
