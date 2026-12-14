#include "return_play.h"

#include <math.h>
#include <stddef.h>
#include "ball_flight.h"
#include "collision.h"
#include "field_layout.h"
#include "game_reset.h"
#include "player_motion.h"
#include "referee.h"
#include "rules_pure/player_utils.h"
#include "vector_math.h"

#define RETURN_FOUL_HOLD_TICKS 35
#define RETURN_FOUL_DEADLINE_TICKS 320
#define RETURN_CONTEST_PAIR_HOLD_TICKS 35
#define RETURN_CONTEST_PAIR_DEADLINE_TICKS 360
#define RETURN_SIDE_CHANGE_HOLD_TICKS 45
#define RETURN_SIDE_CHANGE_DEADLINE_TICKS 490
#define RETURN_BREAK_HOLD_TICKS 40
#define RETURN_BREAK_DEADLINE_TICKS 140

#define RETURN_WALK_SPEED 0.085f
#define RETURN_JOG_SPEED 0.21f
#define RETURN_CROSSING_JOG_SPEED 0.24f
#define RETURN_JOG_THRESHOLD 10.0f
#define RETURN_DECEL_DISTANCE 3.0f
#define RETURN_ARRIVAL_EPSILON 0.05f

static int segment_passes_near_plate(Vector3D a, Vector3D b, Vector3D plate)
{
    const float abx = b.x - a.x;
    const float abz = b.z - a.z;
    const float len2 = abx * abx + abz * abz;
    if (len2 < 4.0f) return 0;

    // Never add a detour if the destination itself is right at home plate (pitcher or batter).
    const float tdx = b.x - plate.x;
    const float tdz = b.z - plate.z;
    if (tdx * tdx + tdz * tdz < 4.0f * 4.0f) return 0;

    const float apx = plate.x - a.x;
    const float apz = plate.z - a.z;
    float t = (apx * abx + apz * abz) / len2;
    if (t <= 0.08f || t >= 0.92f) return 0;

    const float cx = a.x + t * abx - plate.x;
    const float cz = a.z + t * abz - plate.z;
    return (cx * cx + cz * cz) < (2.8f * 2.8f);
}

// Bijective 2-row bench grid centered on `bench`, aligned parallel to the main stand behind home.
// Every slot (0..11) maps to a unique spot 1.45 u apart in X (matching kaari spacing) and 1.60 u
// apart in Z, strictly inside ArenaGeometry so wall clamping can never collapse two players together.
static Vector3D bench_slot_location(Vector3D bench, int slot, int cols)
{
    const int col = slot % cols;
    const int row = slot / cols;
    const float dx = ((float)col - 0.5f * (float)(cols - 1)) * 1.45f;
    const float dz = (float)row * 1.60f;
    return (Vector3D){bench.x + dx, bench.y, bench.z + dz};
}

static void assign_target(
    ReturnPlayState* rp, int player_index, Vector3D start, Vector3D target, const FieldPositions* field_positions,
    int clamp_to_arena
)
{
    if (clamp_to_arena) {
        target = arena_clamp_point(&field_positions->arena, target, FENCE_OFFSET + 0.15f);
    }
    target.y = BALL_HEIGHT_WITH_PLAYER;
    rp->target_location[player_index] = target;
    rp->has_waypoint[player_index] = 0;
    rp->arrived[player_index] = 0;
    rp->move_mode[player_index] = 0;

    if (segment_passes_near_plate(start, target, field_positions->pitch_plate)) {
        Vector3D wp;
        if (start.z > -4.0f && target.z > -4.0f) {
            wp = (Vector3D){field_positions->pitch_plate.x, BALL_HEIGHT_WITH_PLAYER,
                            field_positions->pitch_plate.z + HOME_RADIUS + 2.0f};
        } else {
            const float side = ((start.x + target.x) < 0.0f) ? -1.0f : 1.0f;
            wp = (Vector3D){side * (HOME_RADIUS + 2.2f), BALL_HEIGHT_WITH_PLAYER, 1.5f};
        }
        if (clamp_to_arena) {
            wp = arena_clamp_point(&field_positions->arena, wp, FENCE_OFFSET + 0.15f);
        }
        rp->waypoint_location[player_index] = wp;
        rp->has_waypoint[player_index] = 1;
    }
}

static void plan_foul_targets(MatchSession* match, const FieldPositions* field_positions, const GameRulesState* rules)
{
    ReturnPlayState* rp = &match->return_play;
    const int total_batting = PLAYERS_IN_TEAM + JOKER_COUNT;
    const int total_players = 2 * PLAYERS_IN_TEAM + JOKER_COUNT;

    if (rules->scoreboard.period >= 4) {
        const int bat_team = get_batting_team_index(&rules->scoreboard);
        const int pair = rules->homerun_contest.pair_index;
        for (int i = 0; i < total_batting; i++) {
            assign_target(
                rp, i, match->players[i].body.location, match->players[i].body.home_location, field_positions, 0
            );
        }
        if (pair >= 0 && pair < rules->scoreboard.pair_count) {
            const int batter = rules->scoreboard.teams[bat_team].batter_runner_indices[0][pair];
            const int runner = rules->scoreboard.teams[bat_team].batter_runner_indices[1][pair];
            if (batter >= 0 && batter < total_batting) {
                assign_target(
                    rp, batter, match->players[batter].body.location, reset_batter_ready_location(field_positions),
                    field_positions, 0
                );
            }
            if (runner >= 0 && runner < total_batting) {
                assign_target(
                    rp, runner, match->players[runner].body.location, field_positions->third_base_run, field_positions,
                    0
                );
            }
            for (int k = pair + 1; k < rules->scoreboard.pair_count; k++) {
                const int wait_runner = rules->scoreboard.teams[bat_team].batter_runner_indices[1][k];
                if (wait_runner >= 0 && wait_runner < total_batting) {
                    assign_target(
                        rp, wait_runner, match->players[wait_runner].body.location,
                        reset_contest_waiting_location(field_positions, k - (pair + 1)), field_positions, 0
                    );
                }
            }
        }
    } else {
        for (int i = 0; i < total_batting; i++) {
            const BaseID base = rules->referee.batting_players[i].base_at_pitch_start;
            Vector3D dest = match->players[i].body.home_location;
            if (base == BASE_HOME) {
                dest = reset_batter_ready_location(field_positions);
            } else if (base == BASE_FIRST) {
                dest = field_positions->first_base_run;
            } else if (base == BASE_SECOND) {
                dest = field_positions->second_base_run;
            } else if (base == BASE_THIRD) {
                dest = field_positions->third_base_run;
            }
            assign_target(rp, i, match->players[i].body.location, dest, field_positions, 0);
        }
    }

    for (int i = total_batting; i < total_players; i++) {
        Vector3D post = reset_fielder_post_location(field_positions, i - total_batting);
        assign_target(rp, i, match->players[i].body.location, post, field_positions, 1);
    }
}

static void
plan_contest_pair_targets(MatchSession* match, const FieldPositions* field_positions, const GameRulesState* rules)
{
    ReturnPlayState* rp = &match->return_play;
    const int total_batting = PLAYERS_IN_TEAM + JOKER_COUNT;
    const int total_players = 2 * PLAYERS_IN_TEAM + JOKER_COUNT;
    const int bat_team = get_batting_team_index(&rules->scoreboard);
    const int pair = rules->homerun_contest.pair_index;

    for (int i = 0; i < total_batting; i++) {
        assign_target(rp, i, match->players[i].body.location, match->players[i].body.home_location, field_positions, 0);
    }

    if (pair >= 0 && pair < rules->scoreboard.pair_count) {
        const int batter = rules->scoreboard.teams[bat_team].batter_runner_indices[0][pair];
        const int runner = rules->scoreboard.teams[bat_team].batter_runner_indices[1][pair];
        if (batter >= 0 && batter < total_batting) {
            assign_target(
                rp, batter, match->players[batter].body.location, reset_batter_ready_location(field_positions),
                field_positions, 0
            );
        }
        if (runner >= 0 && runner < total_batting) {
            assign_target(
                rp, runner, match->players[runner].body.location, field_positions->third_base_run, field_positions, 0
            );
        }
        for (int k = pair + 1; k < rules->scoreboard.pair_count; k++) {
            const int wait_runner = rules->scoreboard.teams[bat_team].batter_runner_indices[1][k];
            if (wait_runner >= 0 && wait_runner < total_batting) {
                assign_target(
                    rp, wait_runner, match->players[wait_runner].body.location,
                    reset_contest_waiting_location(field_positions, k - (pair + 1)), field_positions, 0
                );
            }
        }
    }

    for (int i = total_batting; i < total_players; i++) {
        Vector3D post = reset_fielder_post_location(field_positions, i - total_batting);
        assign_target(rp, i, match->players[i].body.location, post, field_positions, 1);
    }
}

static void
extract_clean_order(const int raw_order[PLAYERS_IN_TEAM + JOKER_COUNT], int out[PLAYERS_IN_TEAM + JOKER_COUNT])
{
    int seen[PLAYERS_IN_TEAM + JOKER_COUNT] = {0};
    int valid = 1;
    for (int i = 0; i < PLAYERS_IN_TEAM + JOKER_COUNT; i++) {
        int idx = raw_order[i];
        if (idx < 0 || idx >= PLAYERS_IN_TEAM + JOKER_COUNT || seen[idx]) {
            valid = 0;
            break;
        }
        seen[idx] = 1;
        out[i] = idx;
    }
    if (!valid) {
        for (int i = 0; i < PLAYERS_IN_TEAM + JOKER_COUNT; i++) {
            out[i] = i;
        }
    }
}

static void
plan_side_change_targets(MatchSession* match, const FieldPositions* field_positions, const GameRulesState* rules)
{
    ReturnPlayState* rp = &match->return_play;
    const int total_batting = PLAYERS_IN_TEAM + JOKER_COUNT;
    const int cur_bat_team = get_batting_team_index(&rules->scoreboard);
    const int next_bat_team = (cur_bat_team + 1) % 2;

    int cur_order[PLAYERS_IN_TEAM + JOKER_COUNT];
    int next_order[PLAYERS_IN_TEAM + JOKER_COUNT];
    extract_clean_order(rules->scoreboard.teams[cur_bat_team].batter_order, cur_order);
    extract_clean_order(rules->scoreboard.teams[next_bat_team].batter_order, next_order);

    // Pre-roll the incoming team's kaari spots once so reset_for_new_half_inning reuses them verbatim.
    reset_compute_kaari_locations(&match->rng_seed, field_positions, next_order, rp->next_home_location);
    rp->has_next_home_locations = 1;

    // 1. Departing batting team (0..11): 9 regulars jog out to the 9 defensive posts; 3 jokers head to bench.
    const Vector3D cur_bench = (cur_bat_team == 0) ? field_positions->home_bench : field_positions->away_bench;
    for (int r = 0; r < PLAYERS_IN_TEAM; r++) {
        const int idx = cur_order[r];
        Vector3D post = reset_fielder_post_location(field_positions, r);
        assign_target(rp, idx, match->players[idx].body.location, post, field_positions, 0);
    }
    for (int j = 0; j < JOKER_COUNT; j++) {
        const int idx = cur_order[PLAYERS_IN_TEAM + j];
        Vector3D bench_spot = bench_slot_location(cur_bench, j, JOKER_COUNT);
        assign_target(rp, idx, match->players[idx].body.location, bench_spot, field_positions, 0);
    }

    // 2. Departing fielding team (12..20): jog in to the exact 9 spots of the incoming regulars
    // (kaari in normal play; 3rd base / 3rd-base waiting line for contest runners).
    for (int r = 0; r < PLAYERS_IN_TEAM; r++) {
        const int fielder_idx = total_batting + r;
        const int incoming_slot = next_order[r];
        Vector3D dest = rp->next_home_location[incoming_slot];

        if (rules->scoreboard.period >= 4 && rules->scoreboard.pair_count > 0) {
            if (rules->scoreboard.teams[next_bat_team].batter_runner_indices[0][0] == incoming_slot) {
                dest = reset_batter_ready_location(field_positions);
            } else {
                for (int p = 0; p < rules->scoreboard.pair_count; p++) {
                    if (rules->scoreboard.teams[next_bat_team].batter_runner_indices[1][p] == incoming_slot) {
                        dest = (p == 0) ? field_positions->third_base_run
                                        : reset_contest_waiting_location(field_positions, p - 1);
                        break;
                    }
                }
            }
        }
        assign_target(rp, fielder_idx, match->players[fielder_idx].body.location, dest, field_positions, 1);
    }
}

static void
plan_break_exit_targets(MatchSession* match, const FieldPositions* field_positions, const GameRulesState* rules)
{
    ReturnPlayState* rp = &match->return_play;
    const int total_batting = PLAYERS_IN_TEAM + JOKER_COUNT;
    const int cur_bat_team = get_batting_team_index(&rules->scoreboard);
    const Vector3D bat_bench = (cur_bat_team == 0) ? field_positions->home_bench : field_positions->away_bench;
    const Vector3D catch_bench = (cur_bat_team == 0) ? field_positions->away_bench : field_positions->home_bench;

    for (int i = 0; i < total_batting; i++) {
        Vector3D spot = bench_slot_location(bat_bench, i, 6);
        assign_target(rp, i, match->players[i].body.location, spot, field_positions, 0);
    }
    for (int i = 0; i < PLAYERS_IN_TEAM; i++) {
        const int idx = total_batting + i;
        Vector3D spot = bench_slot_location(catch_bench, i, 5);
        assign_target(rp, idx, match->players[idx].body.location, spot, field_positions, 1);
    }
}

void return_play_begin_if_needed(
    MatchSession* match, const FieldPositions* field_positions, const GameRulesState* rules
)
{
    if (match->return_play.kind != RETURN_NONE) return;

    ReturnKind kind = RETURN_NONE;
    int hold_ticks = 0;
    int deadline_ticks = 0;

    if (rules->referee.end_of_inning_state == END_INNING_STATE_DETECTED) {
        PeriodTransitionType transition = referee_predict_period_transition(&rules->scoreboard, NULL);
        if (transition == PERIOD_TRANSITION_NONE) {
            kind = RETURN_SIDE_CHANGE;
            hold_ticks = RETURN_SIDE_CHANGE_HOLD_TICKS;
            deadline_ticks = RETURN_SIDE_CHANGE_DEADLINE_TICKS;
        } else {
            kind = RETURN_BREAK_EXIT;
            hold_ticks = RETURN_BREAK_HOLD_TICKS;
            deadline_ticks = RETURN_BREAK_DEADLINE_TICKS;
        }
    } else if (rules->scoreboard.period >= 4 && rules->referee.next_pair_state == HR_PAIR_STATE_DETECTED) {
        kind = RETURN_CONTEST_PAIR;
        hold_ticks = RETURN_CONTEST_PAIR_HOLD_TICKS;
        deadline_ticks = RETURN_CONTEST_PAIR_DEADLINE_TICKS;
    } else if (rules->referee.foul_state == FOUL_STATE_DETECTED) {
        kind = RETURN_FOUL;
        hold_ticks = RETURN_FOUL_HOLD_TICKS;
        deadline_ticks = RETURN_FOUL_DEADLINE_TICKS;
    }

    if (kind == RETURN_NONE) return;

    match->return_play = (ReturnPlayState){
        .kind = kind,
        .hold_ticks = hold_ticks,
        .deadline_ticks = deadline_ticks,
    };

    // Cleanly stop any in-progress play actions/offers while keeping physical presence intact for validators.
    match->catching_action = (CatchingAction){0};
    match->catching.controlled_fielder = -1;
    match->catching.controlled_move_target_active = 0;
    match->offers = (BattingOffers){0};
    match->runner_commitments = (RunnerCommitments){0};
    match->chase_replan = CHASE_REPLAN_NONE;
    match->ball.pitch_in_flight = 0;
    if (match->at_bat.cycle != BATTING_CYCLE_FACING_PITCH) {
        match->at_bat.cycle = BATTING_CYCLE_CLOSED;
    }

    if (kind == RETURN_FOUL) {
        plan_foul_targets(match, field_positions, rules);
    } else if (kind == RETURN_CONTEST_PAIR) {
        plan_contest_pair_targets(match, field_positions, rules);
    } else if (kind == RETURN_SIDE_CHANGE) {
        plan_side_change_targets(match, field_positions, rules);
    } else {
        plan_break_exit_targets(match, field_positions, rules);
    }
}

static void emit_return_move_activity(MatchSession* match, int index, int new_mode)
{
    ReturnPlayState* rp = &match->return_play;
    if (rp->move_mode[index] == new_mode) return;
    rp->move_mode[index] = new_mode;

    if (new_mode == 2) {
        const PlayerActivity act = (index < PLAYERS_IN_TEAM + JOKER_COUNT) ? PLAYER_ACTIVITY_RUNNING_ROUTE
                                                                           : PLAYER_ACTIVITY_CONTROLLED_RUNNING;
        record_player_activity(&match->players[index].events, act, true);
    } else if (new_mode == 1) {
        record_player_activity(&match->players[index].events, PLAYER_ACTIVITY_WALKING_TO_TARGET, true);
    } else {
        const PlayerActivity act =
            (match->ball.holder == index) ? PLAYER_ACTIVITY_CONTROLLED_ARRIVAL : PLAYER_ACTIVITY_TARGET_REACHED;
        record_player_activity(&match->players[index].events, act, false);
    }
}

static void step_body_during_return(MatchSession* match, const FieldPositions* field_positions, int index)
{
    ReturnPlayState* rp = &match->return_play;
    PlayerInfo* p = &match->players[index];

    if (rp->arrived[index]) {
        p->body.previous_location = p->body.location;
        return;
    }

    const Vector3D goal = rp->has_waypoint[index] ? rp->waypoint_location[index] : rp->target_location[index];
    const float dx = goal.x - p->body.location.x;
    const float dz = goal.z - p->body.location.z;
    const float dist = sqrtf(dx * dx + dz * dz);

    // Distance to final destination determines walk vs. jog pace, decelerating smoothly in the final 3 units.
    const float fdx = rp->target_location[index].x - p->body.location.x;
    const float fdz = rp->target_location[index].z - p->body.location.z;
    const float final_dist = sqrtf(fdx * fdx + fdz * fdz);

    const float jog_speed = (rp->kind == RETURN_SIDE_CHANGE) ? RETURN_CROSSING_JOG_SPEED : RETURN_JOG_SPEED;
    int desired_mode;
    float step_speed;
    if (rp->move_mode[index] == 2) {
        // Stay jogging until close to final destination so players don't flip-flop between jog and walk.
        desired_mode = (final_dist > RETURN_DECEL_DISTANCE) ? 2 : 1;
    } else {
        desired_mode = (final_dist > RETURN_JOG_THRESHOLD) ? 2 : 1;
    }
    step_speed = (desired_mode == 2) ? jog_speed : RETURN_WALK_SPEED;

    p->body.previous_location = p->body.location;

    if (dist <= step_speed + RETURN_ARRIVAL_EPSILON) {
        p->body.location.x = goal.x;
        p->body.location.z = goal.z;
        if (rp->has_waypoint[index]) {
            rp->has_waypoint[index] = 0;
        } else {
            rp->arrived[index] = 1;
            p->body.velocity = (Vector3D){0.0f, 0.0f, 0.0f};
            p->motion.moving = 0;
            p->motion.running = 0;
            p->motion.following_target = 0;
            p->motion.sync_previous_location = 1;
            // Face the pitching plate (or outfield if standing right on the plate).
            const float ox = field_positions->pitch_plate.x - p->body.location.x;
            const float oz = field_positions->pitch_plate.z - p->body.location.z;
            if (ox * ox + oz * oz > 0.25f) {
                p->body.orientation = (Vector3D){ox, 0.0f, oz};
            } else {
                p->body.orientation = (Vector3D){0.0f, 0.0f, -1.0f};
            }
            emit_return_move_activity(match, index, 0);
        }
        return;
    }

    const float inv = 1.0f / dist;
    p->body.velocity.x = dx * inv * step_speed;
    p->body.velocity.z = dz * inv * step_speed;
    p->body.location.x += p->body.velocity.x;
    p->body.location.z += p->body.velocity.z;

    if (index >= PLAYERS_IN_TEAM + JOKER_COUNT) {
        if (physics_constrain_fielder_to_arena(
                &field_positions->arena, &p->body.location, &p->body.velocity, FENCE_OFFSET
            )) {
            match->ball.needs_move_update = 1;
        }
    }

    p->body.orientation = (Vector3D){dx, 0.0f, dz};
    p->motion.moving = 1;
    p->motion.running = (desired_mode == 2) ? 1 : 0;
    p->motion.following_target = 1;
    emit_return_move_activity(match, index, desired_mode);
}

void return_play_step(MatchSession* match, const FieldPositions* field_positions)
{
    ReturnPlayState* rp = &match->return_play;
    if (rp->kind == RETURN_NONE || rp->finished) return;

    rp->phase_ticks++;

    // Keep any loose ball flying/bouncing/splashing naturally during the dead-ball window,
    // without triggering fielder chases or catches.
    if (match->ball.holder == -1) {
        update_ball_status(match, &field_positions->arena);
        match->chase_replan = CHASE_REPLAN_NONE;
    }

    const int total_players = 2 * PLAYERS_IN_TEAM + JOKER_COUNT;
    const int active_batter = get_active_batter_index(match);
    const int batter_settling =
        (active_batter != -1 && match->players[active_batter].motion.moving &&
         match->players[active_batter].motion.following_target && match->at_bat.flight_clock_running);
    const int finishing_swing =
        (!rp->walking && (match->at_bat.cycle == BATTING_CYCLE_FACING_PITCH || batter_settling) &&
         rp->phase_ticks < rp->hold_ticks + 60);

    if (rp->phase_ticks < rp->hold_ticks || finishing_swing) {
        // Brief verdict hold (and any in-progress swing follow-through): bring running bodies to a calm stop
        // so the bounce/splash/verdict reads cleanly, while letting a finishing batter settle out of swing.
        for (int i = 0; i < total_players; i++) {
            PlayerInfo* p = &match->players[i];
            if (i == active_batter && finishing_swing) {
                p->body.previous_location = p->body.location;
                if (p->motion.moving && p->motion.following_target) {
                    const float dx = p->body.target_location.x - p->body.location.x;
                    const float dz = p->body.target_location.z - p->body.location.z;
                    const float d = sqrtf(dx * dx + dz * dz);
                    if (d <= TARGET_ACHIEVED_THRESHOLD) {
                        p->body.location.x = p->body.target_location.x;
                        p->body.location.z = p->body.target_location.z;
                        stop_target_looking_player(&p->motion);
                        record_player_activity(&p->events, PLAYER_ACTIVITY_BATTER_READY, false);
                        match->at_bat.flight_clock_running = 0;
                    } else {
                        p->body.location.x += p->body.velocity.x;
                        p->body.location.z += p->body.velocity.z;
                    }
                }
                continue;
            }
            p->body.previous_location = p->body.location;
            if (p->motion.moving) {
                stop_movement(match->players, i);
                p->motion.running = 0;
                p->body.velocity = (Vector3D){0.0f, 0.0f, 0.0f};
            }
        }
        update_ball_to_player(match);
        return;
    }

    rp->walking = 1;
    match->at_bat.cycle = BATTING_CYCLE_CLOSED;

    int all_arrived = 1;
    for (int i = 0; i < total_players; i++) {
        step_body_during_return(match, field_positions, i);
        if (!rp->arrived[i]) {
            all_arrived = 0;
        }
    }

    update_ball_to_player(match);

    // On a foul blast that cleared the fence, let the ball finish bouncing/splashing into the lake
    // before finalizing (up to the deadline; skip_requested bypasses this in ACTUALIZE).
    const int waiting_on_outer_ball = (rp->kind == RETURN_FOUL && match->ball.left_arena && match->ball.moving);

    if ((all_arrived && !waiting_on_outer_ball) || rp->phase_ticks >= rp->deadline_ticks) {
        rp->finished = 1;
    }
}
