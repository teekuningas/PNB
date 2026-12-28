#include "return_play.h"

#include <math.h>
#include <string.h>
#include <stddef.h>
#include "ball_flight.h"
#include "collision.h"
#include "field_layout.h"
#include "game_reset.h"
#include "player_motion.h"
#include "referee.h"
#include "rules_pure/player_utils.h"
#include "vector_math.h"

#define RETURN_FOUL_HOLD_TICKS 15
#define RETURN_FOUL_BALL_LINGER_TICKS 30
#define RETURN_FOUL_BALL_WATCH_CAP 60
#define RETURN_FOUL_OUTER_BALL_WATCH_CAP 220
#define RETURN_FOUL_ROLL_SETTLE_SPEED_SQ (0.0924f * 0.0924f)
#define RETURN_FOUL_DEADLINE_TICKS 750
#define RETURN_CONTEST_PAIR_HOLD_TICKS 18
#define RETURN_CONTEST_PAIR_DEADLINE_TICKS 650
#define RETURN_SIDE_CHANGE_HOLD_TICKS 18
#define RETURN_SIDE_CHANGE_DEADLINE_TICKS 1700
#define RETURN_BREAK_HOLD_TICKS 25
#define RETURN_BREAK_DEADLINE_TICKS 1700
#define RETURN_ENTRANCE_HOLD_TICKS 25
#define RETURN_ENTRANCE_DEADLINE_TICKS 1700
#define RETURN_MATCH_END_HOLD_TICKS 25
#define RETURN_MATCH_END_CELEBRATION_TICKS 500
#define RETURN_MATCH_END_DEADLINE_TICKS 2200

// Calm, authentic return paces — strictly slower than controlled-fielder RUN_SPEED
// and offensive base sprints; players who prefer an instant jump can skip anytime.
#define RETURN_WALK_SPEED WALK_SPEED
#define RETURN_JOG_SPEED 0.121275f
#define RETURN_CROSSING_JOG_SPEED 0.132825f
#define RETURN_JOG_THRESHOLD 11.55f
#define RETURN_DECEL_DISTANCE 3.465f
#define RETURN_BENCH_DECEL_DISTANCE 1.7325f
#define RETURN_ARRIVAL_EPSILON 0.05775f
#define RETURN_MAX_SETTLE_BEAT_TICKS 75

static int segment_passes_near_plate(Vector3D a, Vector3D b, Vector3D plate)
{
    const float abx = b.x - a.x;
    const float abz = b.z - a.z;
    const float len2 = abx * abx + abz * abz;
    if (len2 < 2.31f * 2.31f) return 0;

    // Never add a detour if the destination itself is right at home plate (pitcher or batter).
    const float tdx = b.x - plate.x;
    const float tdz = b.z - plate.z;
    if (tdx * tdx + tdz * tdz < 4.62f * 4.62f) return 0;

    const float apx = plate.x - a.x;
    const float apz = plate.z - a.z;
    float t = (apx * abx + apz * abz) / len2;
    if (t <= 0.08f || t >= 0.92f) return 0;

    const float cx = a.x + t * abx - plate.x;
    const float cz = a.z + t * abz - plate.z;
    return (cx * cx + cz * cz) < (3.234f * 3.234f);
}

static void plan_leg_detour(
    ReturnPlayState* rp, int player_index, Vector3D start, Vector3D dest, const FieldPositions* field_positions,
    int clamp_to_arena
)
{
    rp->has_waypoint[player_index] = 0;
    if (segment_passes_near_plate(start, dest, field_positions->pitch_plate)) {
        Vector3D wp;
        if (start.z > -4.62f && dest.z > -4.62f) {
            wp = (Vector3D){field_positions->pitch_plate.x, BALL_HEIGHT_WITH_PLAYER,
                            field_positions->pitch_plate.z + HOME_RADIUS + 2.31f};
        } else {
            const float side = ((start.x + dest.x) < 0.0f) ? -1.0f : 1.0f;
            wp = (Vector3D){side * (HOME_RADIUS + 2.541f), BALL_HEIGHT_WITH_PLAYER, 1.7325f};
        }
        if (clamp_to_arena) {
            wp = arena_clamp_point(&field_positions->arena, wp, FENCE_OFFSET + 0.17325f);
        }
        rp->waypoint_location[player_index] = wp;
        rp->has_waypoint[player_index] = 1;
    }
}

static void assign_target(
    ReturnPlayState* rp, int player_index, Vector3D start, Vector3D target, const FieldPositions* field_positions,
    int clamp_to_arena, ReturnArrivalPose arrival_pose
)
{
    if (clamp_to_arena) {
        target = arena_clamp_point(&field_positions->arena, target, FENCE_OFFSET + 0.17325f);
    }
    target.y = BALL_HEIGHT_WITH_PLAYER;
    rp->target_location[player_index] = target;
    rp->bench_location[player_index] = (Vector3D){0.0f, 0.0f, 0.0f};
    rp->bench_stage[player_index] = RETURN_BENCH_NONE;
    rp->arrival_pose[player_index] = arrival_pose;
    rp->arrived[player_index] = 0;
    rp->move_mode[player_index] = 0;
    plan_leg_detour(rp, player_index, start, target, field_positions, clamp_to_arena);
}

static void assign_bench_exchange_target(
    ReturnPlayState* rp, int player_index, Vector3D start, Vector3D bench_stall, Vector3D target,
    const FieldPositions* field_positions, int clamp_to_arena, ReturnArrivalPose arrival_pose
)
{
    if (clamp_to_arena) {
        bench_stall = arena_clamp_point(&field_positions->arena, bench_stall, FENCE_OFFSET + 0.17325f);
        target = arena_clamp_point(&field_positions->arena, target, FENCE_OFFSET + 0.17325f);
    }
    bench_stall.y = BALL_HEIGHT_WITH_PLAYER;
    target.y = BALL_HEIGHT_WITH_PLAYER;
    rp->bench_location[player_index] = bench_stall;
    rp->target_location[player_index] = target;
    rp->bench_stage[player_index] = RETURN_BENCH_PENDING;
    rp->arrival_pose[player_index] = arrival_pose;
    rp->arrived[player_index] = 0;
    rp->move_mode[player_index] = 0;
    plan_leg_detour(rp, player_index, start, bench_stall, field_positions, clamp_to_arena);
}

static void plan_catching_team_hold_targets(MatchSession* match, const FieldPositions* field_positions)
{
    ReturnPlayState* rp = &match->return_play;
    const int catch_team = (match->batting_team + 1) % 2;
    const int catch_begin = team_player_begin(catch_team);
    const int catch_end = team_player_end(catch_team);

    for (int pid = catch_begin; pid < catch_end; pid++) {
        if (player_is_fielding(match, pid)) {
            Vector3D post = reset_fielder_post_location(field_positions, match->players[pid].fielding.post);
            assign_target(rp, pid, match->players[pid].body.location, post, field_positions, 1, RETURN_ARRIVAL_DEFAULT);
        } else {
            assign_target(
                rp, pid, match->players[pid].body.location, match->players[pid].body.home_location, field_positions, 0,
                RETURN_ARRIVAL_DEFAULT
            );
        }
    }
}

static void
plan_contest_batting_targets(MatchSession* match, const FieldPositions* field_positions, const GameRulesState* rules)
{
    ReturnPlayState* rp = &match->return_play;
    const int bat_team = match->batting_team;
    const int bat_base = team_player_begin(bat_team);
    const int pair = rules->homerun_contest.pair_index;

    for (int slot = 0; slot < ROSTER_SIZE; slot++) {
        const int pid = bat_base + slot;
        assign_target(
            rp, pid, match->players[pid].body.location, match->players[pid].body.home_location, field_positions, 0,
            RETURN_ARRIVAL_DEFAULT
        );
    }

    if (pair >= 0 && pair < rules->scoreboard.pair_count) {
        const int batter_slot = rules->scoreboard.teams[bat_team].batter_runner_indices[0][pair];
        const int runner_slot = rules->scoreboard.teams[bat_team].batter_runner_indices[1][pair];
        if (batter_slot >= 0 && batter_slot < ROSTER_SIZE) {
            const int pid = bat_base + batter_slot;
            assign_target(
                rp, pid, match->players[pid].body.location, reset_batter_ready_location(field_positions),
                field_positions, 0, RETURN_ARRIVAL_BATTER_READY
            );
        }
        if (runner_slot >= 0 && runner_slot < ROSTER_SIZE) {
            const int pid = bat_base + runner_slot;
            assign_target(
                rp, pid, match->players[pid].body.location, field_positions->third_base_run, field_positions, 0,
                RETURN_ARRIVAL_CONTEST_RUNNER
            );
        }
        for (int k = pair + 1; k < rules->scoreboard.pair_count; k++) {
            const int wait_slot = rules->scoreboard.teams[bat_team].batter_runner_indices[1][k];
            if (wait_slot >= 0 && wait_slot < ROSTER_SIZE) {
                const int pid = bat_base + wait_slot;
                assign_target(
                    rp, pid, match->players[pid].body.location,
                    reset_contest_waiting_location(field_positions, k - (pair + 1)), field_positions, 0,
                    RETURN_ARRIVAL_CONTEST_RUNNER
                );
            }
        }
    }
}

static void plan_foul_targets(MatchSession* match, const FieldPositions* field_positions, const GameRulesState* rules)
{
    ReturnPlayState* rp = &match->return_play;
    const int bat_team = match->batting_team;
    const int bat_base = team_player_begin(bat_team);

    if (rules->scoreboard.period >= 4) {
        plan_contest_batting_targets(match, field_positions, rules);
    } else {
        for (int slot = 0; slot < ROSTER_SIZE; slot++) {
            const int pid = bat_base + slot;
            const BaseID base = rules->referee.batting_players[slot].base_at_pitch_start;
            Vector3D dest = match->players[pid].body.home_location;
            ReturnArrivalPose pose = RETURN_ARRIVAL_DEFAULT;
            if (base == BASE_HOME) {
                dest = reset_batter_ready_location(field_positions);
                pose = RETURN_ARRIVAL_BATTER_READY;
            } else if (base == BASE_FIRST) {
                dest = field_positions->first_base_run;
            } else if (base == BASE_SECOND) {
                dest = field_positions->second_base_run;
            } else if (base == BASE_THIRD) {
                dest = field_positions->third_base_run;
            }
            assign_target(rp, pid, match->players[pid].body.location, dest, field_positions, 0, pose);
        }
    }

    plan_catching_team_hold_targets(match, field_positions);
}

static void
plan_contest_pair_targets(MatchSession* match, const FieldPositions* field_positions, const GameRulesState* rules)
{
    plan_contest_batting_targets(match, field_positions, rules);
    plan_catching_team_hold_targets(match, field_positions);
}

static void extract_clean_order(const int raw_order[ROSTER_SIZE], int out[ROSTER_SIZE])
{
    int seen[ROSTER_SIZE] = {0};
    int valid = 1;
    for (int i = 0; i < ROSTER_SIZE; i++) {
        int idx = raw_order[i];
        if (idx < 0 || idx >= ROSTER_SIZE || seen[idx]) {
            valid = 0;
            break;
        }
        seen[idx] = 1;
        out[i] = idx;
    }
    if (!valid) {
        for (int i = 0; i < ROSTER_SIZE; i++) {
            out[i] = i;
        }
    }
}

static void
plan_side_change_targets(MatchSession* match, const FieldPositions* field_positions, const GameRulesState* rules)
{
    ReturnPlayState* rp = &match->return_play;
    const int cur_bat_team = match->batting_team;
    const int next_bat_team = (cur_bat_team + 1) % 2;

    int cur_order[ROSTER_SIZE];
    int next_order[ROSTER_SIZE];
    extract_clean_order(rules->scoreboard.teams[cur_bat_team].batter_order, cur_order);
    extract_clean_order(rules->scoreboard.teams[next_bat_team].batter_order, next_order);

    // Pre-roll the incoming team's kaari spots once so reset_for_new_half_inning reuses them verbatim.
    reset_compute_kaari_locations(&match->rng_seed, field_positions, next_order, rp->next_home_location);
    rp->has_next_home_locations = 1;

    // 1. Departing batting team: 9 regulars pass by their own dugout spots to pick up gloves before
    // jogging out to their defensive posts; 3 jokers head straight to their dugout spots.
    for (int r = 0; r < PLAYERS_IN_TEAM; r++) {
        const int pid = team_player_id(cur_bat_team, cur_order[r]);
        Vector3D post = reset_fielder_post_location(field_positions, r);
        assign_bench_exchange_target(
            rp, pid, match->players[pid].body.location, reset_dugout_spot(field_positions, pid), post, field_positions,
            0, RETURN_ARRIVAL_DEFAULT
        );
    }
    for (int j = 0; j < JOKER_COUNT; j++) {
        const int pid = team_player_id(cur_bat_team, cur_order[PLAYERS_IN_TEAM + j]);
        assign_target(
            rp, pid, match->players[pid].body.location, reset_dugout_spot(field_positions, pid), field_positions, 0,
            RETURN_ARRIVAL_DEFAULT
        );
    }

    // 2. Departing catching team: 9 active fielders pass by their own dugout spots to drop gloves (and
    // any held ball) before walking to their exact incoming kaari / contest slots; 3 bench jokers are
    // already bare-handed at their dugout and walk directly onto kaari wings (or contest runner slots).
    for (int r = 0; r < ROSTER_SIZE; r++) {
        const int incoming_slot = next_order[r];
        const int pid = team_player_id(next_bat_team, incoming_slot);
        Vector3D dest = rp->next_home_location[incoming_slot];
        ReturnArrivalPose pose = RETURN_ARRIVAL_DEFAULT;

        if (rules->scoreboard.period >= 4 && rules->scoreboard.pair_count > 0) {
            for (int p = 0; p < rules->scoreboard.pair_count; p++) {
                if (rules->scoreboard.teams[next_bat_team].batter_runner_indices[1][p] == incoming_slot) {
                    dest = (p == 0) ? field_positions->third_base_run
                                    : reset_contest_waiting_location(field_positions, p - 1);
                    pose = RETURN_ARRIVAL_CONTEST_RUNNER;
                    break;
                }
            }
        }
        if (player_is_fielding(match, pid)) {
            assign_bench_exchange_target(
                rp, pid, match->players[pid].body.location, reset_dugout_spot(field_positions, pid), dest,
                field_positions, 1, pose
            );
        } else {
            assign_target(rp, pid, match->players[pid].body.location, dest, field_positions, 0, pose);
        }
    }
}

static void plan_break_exit_targets(MatchSession* match, const FieldPositions* field_positions)
{
    ReturnPlayState* rp = &match->return_play;

    for (int pid = 0; pid < TOTAL_PLAYERS; pid++) {
        assign_target(
            rp, pid, match->players[pid].body.location, reset_dugout_spot(field_positions, pid), field_positions,
            player_is_fielding(match, pid), RETURN_ARRIVAL_DEFAULT
        );
    }
}

// The winners' twelve stand in a ring round home plate, a step and a half apart, by roster slot; everyone else
// walks to his own dugout spot, as at any break.
static void plan_match_end_targets(MatchSession* match, const FieldPositions* field_positions, int winner)
{
    ReturnPlayState* rp = &match->return_play;
    for (int pid = 0; pid < TOTAL_PLAYERS; pid++) {
        if (player_team(pid) == winner) {
            const Vector3D offset = field_voittorinki_offset(player_slot(pid));
            const Vector3D spot = {
                field_positions->pitch_plate.x + offset.x, BALL_HEIGHT_WITH_PLAYER,
                field_positions->pitch_plate.z + offset.z
            };
            assign_target(
                rp, pid, match->players[pid].body.location, spot, field_positions, 0, RETURN_ARRIVAL_VOITTORINKI
            );
        } else {
            assign_target(
                rp, pid, match->players[pid].body.location, reset_dugout_spot(field_positions, pid), field_positions,
                player_is_fielding(match, pid), RETURN_ARRIVAL_DEFAULT
            );
        }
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

    int closing_beat_ticks = 0;
    int winner = -1;

    if (rules->referee.end_of_inning_state == END_INNING_STATE_DETECTED) {
        PeriodTransitionType transition =
            referee_predict_period_transition(&rules->scoreboard, &rules->record, &winner);
        if (transition == PERIOD_TRANSITION_NONE) {
            kind = RETURN_SIDE_CHANGE;
            hold_ticks = RETURN_SIDE_CHANGE_HOLD_TICKS;
            deadline_ticks = RETURN_SIDE_CHANGE_DEADLINE_TICKS;
        } else if (transition == PERIOD_TRANSITION_GAME_OVER) {
            kind = RETURN_MATCH_END;
            hold_ticks = RETURN_MATCH_END_HOLD_TICKS;
            deadline_ticks = RETURN_MATCH_END_DEADLINE_TICKS;
            closing_beat_ticks = RETURN_MATCH_END_CELEBRATION_TICKS;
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
        .closing_beat_ticks = closing_beat_ticks,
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
    } else if (kind == RETURN_MATCH_END) {
        plan_match_end_targets(match, field_positions, winner);
    } else {
        plan_break_exit_targets(match, field_positions);
    }
}

// A runner of the contest's current or a waiting pair: he stands by 3rd base facing the plate.
static int is_contest_runner(const GameRulesState* rules, int team, int slot)
{
    if (rules->scoreboard.period < 4) return 0;
    for (int k = rules->homerun_contest.pair_index; k < rules->scoreboard.pair_count; k++) {
        if (rules->scoreboard.teams[team].batter_runner_indices[1][k] == slot) return 1;
    }
    return 0;
}

void return_play_begin_entrance(
    MatchSession* match, const FieldPositions* field_positions, const GameRulesState* rules, EntranceFormation formation
)
{
    match->return_play = (ReturnPlayState){
        .kind = RETURN_ENTRANCE,
        .entrance = formation,
        .hold_ticks = RETURN_ENTRANCE_HOLD_TICKS,
        .deadline_ticks = RETURN_ENTRANCE_DEADLINE_TICKS,
        .has_next_home_locations = 1,
    };
    ReturnPlayState* rp = &match->return_play;
    const int bat_base = team_player_begin(match->batting_team);
    for (int slot = 0; slot < ROSTER_SIZE; slot++) {
        rp->next_home_location[slot] = match->players[bat_base + slot].body.home_location;
    }

    // The pallopoika keeps the fresh ball in his hand until both teams are out: a held ball, out of sight until the
    // reset that ends the walk puts it in the air.
    match->ball.visible = 0;
    match->ball.moving = 0;
    match->ball.velocity = (Vector3D){0.0f, 0.0f, 0.0f};
    match->ball.previous_location = match->ball.location;

    // Where the recipe placed each player is where he walks, facing as it faces him: the contest's runners toward
    // the plate, everyone else toward the pallopoika.
    for (int pid = 0; pid < TOTAL_PLAYERS; pid++) {
        PlayerInfo* p = &match->players[pid];
        const int side = player_team(pid);
        const int slot = player_slot(pid);
        const bool at_toss = formation == ENTRANCE_TOSS && slot == rules->scoreboard.teams[side].batter_order[0];
        const Vector3D destination = p->body.location;
        const Vector3D dugout = reset_dugout_spot(field_positions, pid);
        const FieldFigure toss = field_toss_captain(side);
        const bool runner = player_is_batting(match, pid) && is_contest_runner(rules, side, slot);
        const ReturnArrivalPose pose = runner ? RETURN_ARRIVAL_CONTEST_RUNNER : RETURN_ARRIVAL_DEFAULT;
        p->body.location = at_toss ? toss.position : dugout;
        p->body.previous_location = p->body.location;
        p->body.orientation =
            at_toss ? toss.facing : (Vector3D){destination.x - dugout.x, 0.0f, destination.z - dugout.z};
        if (at_toss && player_is_fielding(match, pid)) {
            assign_bench_exchange_target(rp, pid, p->body.location, dugout, destination, field_positions, 0, pose);
        } else {
            assign_target(rp, pid, p->body.location, destination, field_positions, 0, pose);
        }
    }
}

static void drop_ball_at_dugout(MatchSession* match, int pid)
{
    if (match->ball.holder != pid) return;
    match->ball.holder = -1;
    match->ball.visible = 0;
    match->ball.moving = 0;
    match->ball.on_ground = 1;
    match->ball.velocity = (Vector3D){0.0f, 0.0f, 0.0f};
    match->ball.location = match->players[pid].body.location;
    match->ball.previous_location = match->players[pid].body.location;
}

static void emit_return_move_activity(MatchSession* match, int index, int new_mode)
{
    ReturnPlayState* rp = &match->return_play;
    if (rp->move_mode[index] == new_mode) return;
    rp->move_mode[index] = new_mode;

    if (new_mode == 2) {
        const PlayerActivity act =
            player_wears_glove(match, index) ? PLAYER_ACTIVITY_CONTROLLED_RUNNING : PLAYER_ACTIVITY_RUNNING_ROUTE;
        record_player_activity(&match->players[index].events, act, true);
    } else if (new_mode == 1) {
        record_player_activity(&match->players[index].events, PLAYER_ACTIVITY_WALKING_TO_TARGET, true);
    } else {
        const PlayerActivity act =
            (match->ball.holder == index) ? PLAYER_ACTIVITY_CONTROLLED_ARRIVAL : PLAYER_ACTIVITY_TARGET_REACHED;
        record_player_activity(&match->players[index].events, act, false);
    }
}

static float xz_distance(Vector3D a, Vector3D b)
{
    const float dx = b.x - a.x;
    const float dz = b.z - a.z;
    return sqrtf(dx * dx + dz * dz);
}

static void apply_arrival_pose(MatchSession* match, const FieldPositions* field_positions, int index)
{
    ReturnPlayState* rp = &match->return_play;
    PlayerInfo* p = &match->players[index];
    const ReturnArrivalPose pose = rp->arrival_pose[index];

    if (pose == RETURN_ARRIVAL_BATTER_READY) {
        p->body.orientation = reset_batter_ready_orientation(field_positions);
        rp->move_mode[index] = 0;
        record_player_activity(&p->events, PLAYER_ACTIVITY_BATTER_READY, false);
        return;
    }

    if (pose == RETURN_ARRIVAL_CONTEST_RUNNER) {
        p->body.orientation = (Vector3D){-p->body.location.x, 0.0f, -p->body.location.z};
    } else if (pose == RETURN_ARRIVAL_VOITTORINKI) {
        p->body.orientation = (Vector3D){field_positions->pitch_plate.x - p->body.location.x, 0.0f,
                                         field_positions->pitch_plate.z - p->body.location.z};
    } else {
        // Match initialize_spatial_player_information verbatim: everyone faces pallopoika's toss origin.
        p->body.orientation = (Vector3D){
            BALL_INIT_LOCATION_X - p->body.location.x,
            BALL_INIT_LOCATION_Y - p->body.location.y,
            BALL_INIT_LOCATION_Z - p->body.location.z,
        };
    }
    emit_return_move_activity(match, index, 0);
}

static void step_body_during_return(MatchSession* match, const FieldPositions* field_positions, int index)
{
    ReturnPlayState* rp = &match->return_play;
    PlayerInfo* p = &match->players[index];

    if (rp->arrived[index]) {
        p->body.previous_location = p->body.location;
        return;
    }

    const int heading_to_bench = (rp->bench_stage[index] == RETURN_BENCH_PENDING);
    const Vector3D leg_goal = heading_to_bench ? rp->bench_location[index] : rp->target_location[index];
    const Vector3D goal = rp->has_waypoint[index] ? rp->waypoint_location[index] : leg_goal;
    const float dx = goal.x - p->body.location.x;
    const float dz = goal.z - p->body.location.z;
    const float dist = sqrtf(dx * dx + dz * dz);

    // Remaining distance along the full planned path determines jog vs. walk pace, decelerating
    // briefly into the dugout spot and cleanly over the final 3 units into the resting spot.
    const float leg_rem = rp->has_waypoint[index] ? (dist + xz_distance(goal, leg_goal)) : dist;
    const float total_rem = heading_to_bench ? (leg_rem + xz_distance(leg_goal, rp->target_location[index])) : leg_rem;
    const float decel_rem = heading_to_bench ? leg_rem : total_rem;
    const float decel_radius = heading_to_bench ? RETURN_BENCH_DECEL_DISTANCE : RETURN_DECEL_DISTANCE;

    const int crossing = (rp->kind == RETURN_SIDE_CHANGE || rp->kind == RETURN_ENTRANCE);
    const float jog_speed = crossing ? RETURN_CROSSING_JOG_SPEED : RETURN_JOG_SPEED;
    int desired_mode;
    if (decel_rem <= decel_radius) {
        desired_mode = 1;
    } else if (rp->move_mode[index] == 2) {
        desired_mode = 2;
    } else {
        desired_mode = (total_rem > RETURN_JOG_THRESHOLD) ? 2 : 1;
    }
    const float step_speed = (desired_mode == 2) ? jog_speed : RETURN_WALK_SPEED;

    p->body.previous_location = p->body.location;

    if (dist <= step_speed + RETURN_ARRIVAL_EPSILON) {
        p->body.location.x = goal.x;
        p->body.location.z = goal.z;
        if (rp->has_waypoint[index]) {
            rp->has_waypoint[index] = 0;
        } else if (heading_to_bench) {
            // Reached own team dugout: swap glove right here and drop any carried ball into the dugout.
            rp->bench_stage[index] = RETURN_BENCH_DONE;
            drop_ball_at_dugout(match, index);
            rp->move_mode[index] = -1;
            plan_leg_detour(
                rp, index, rp->bench_location[index], rp->target_location[index], field_positions,
                player_is_fielding(match, index)
            );
            emit_return_move_activity(match, index, 1);
        } else {
            const int arrived_at_dugout = (rp->kind == RETURN_BREAK_EXIT || rp->kind == RETURN_MATCH_END) &&
                                          rp->arrival_pose[index] == RETURN_ARRIVAL_DEFAULT;
            if (arrived_at_dugout && player_is_fielding(match, index)) {
                rp->bench_stage[index] = RETURN_BENCH_DONE;
                drop_ball_at_dugout(match, index);
                rp->move_mode[index] = -1;
            }
            rp->arrived[index] = 1;
            p->body.velocity = (Vector3D){0.0f, 0.0f, 0.0f};
            p->motion.moving = 0;
            p->motion.running = 0;
            p->motion.following_target = 0;
            p->motion.sync_previous_location = 1;
            apply_arrival_pose(match, field_positions, index);
        }
        return;
    }

    const float inv = 1.0f / dist;
    p->body.velocity.x = dx * inv * step_speed;
    p->body.velocity.z = dz * inv * step_speed;
    p->body.location.x += p->body.velocity.x;
    p->body.location.z += p->body.velocity.z;

    if (player_is_fielding(match, index)) {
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

static int foul_ball_still_active(const MatchSession* match)
{
    const ReturnPlayState* rp = &match->return_play;
    if (rp->kind != RETURN_FOUL) return 0;
    if (match->ball.holder != -1) return 0;
    if (match->ball.left_arena) {
        return match->ball.moving && rp->phase_ticks < RETURN_FOUL_OUTER_BALL_WATCH_CAP;
    }
    if (!match->ball.moving) return 0;
    if (rp->phase_ticks >= RETURN_FOUL_BALL_WATCH_CAP) return 0;
    if (!match->ball.on_ground) return 1;
    const float vx = match->ball.velocity.x;
    const float vz = match->ball.velocity.z;
    return (vx * vx + vz * vz) > RETURN_FOUL_ROLL_SETTLE_SPEED_SQ;
}

static void step_settling_batter(MatchSession* match, int active_batter)
{
    PlayerInfo* p = &match->players[active_batter];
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

    const int total_players = TOTAL_PLAYERS;
    const int active_batter = get_active_batter_index(match);
    const int batter_settling =
        (active_batter != -1 && match->players[active_batter].motion.moving &&
         match->players[active_batter].motion.following_target && match->at_bat.flight_clock_running);
    const int batter_finishing_swing =
        ((match->at_bat.cycle == BATTING_CYCLE_FACING_PITCH || batter_settling) &&
         rp->phase_ticks < RETURN_SWING_FOLLOWTHROUGH_CAP_TICKS);

    // 1. Dead-ball settle beat (decoupled from body movement): on fouls, keep dead_ball_settled == 0 while the
    // ball finishes flying/bouncing/splashing into the lake plus a brief linger beat so the ball's story plays out
    // in full while players already walk back in parallel.
    if (!rp->dead_ball_settled) {
        if (foul_ball_still_active(match)) {
            rp->ball_settle_ticks = 0;
        } else {
            rp->ball_settle_ticks++;
        }
        const int settle_needed = (rp->kind == RETURN_FOUL) ? RETURN_FOUL_BALL_LINGER_TICKS : rp->hold_ticks;
        if (rp->phase_ticks >= rp->hold_ticks && rp->ball_settle_ticks >= settle_needed) {
            rp->dead_ball_settled = 1;
            rp->settled_ticks = 0;
            const float ball_dist = sqrtf(
                match->ball.location.x * match->ball.location.x + match->ball.location.z * match->ball.location.z
            );
            if (ball_dist > HOME_RADIUS + 4.62f) {
                int beat = (int)(ball_dist * (0.55f / 1.155f));
                if (beat > RETURN_MAX_SETTLE_BEAT_TICKS) beat = RETURN_MAX_SETTLE_BEAT_TICKS;
                rp->min_settled_ticks = beat;
            } else {
                rp->min_settled_ticks = 0;
            }
        }
    } else {
        rp->settled_ticks++;
    }

    // 2. Body movement: brief reaction beat (0.3-0.5s), then everyone walks back immediately (only a
    // mid-swing batter finishes their follow-through before stepping to their slot).
    if (!rp->walking) {
        if (rp->phase_ticks < rp->hold_ticks) {
            for (int i = 0; i < total_players; i++) {
                if (i == active_batter && batter_finishing_swing) {
                    step_settling_batter(match, i);
                    continue;
                }
                PlayerInfo* p = &match->players[i];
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
    }

    if (!batter_finishing_swing) {
        match->at_bat.cycle = BATTING_CYCLE_CLOSED;
    }

    // Finish only once all 24 bodies were ALREADY settled at the start of this tick AND the dead ball's
    // watch + home glide have concluded, so every position, orientation, glove state, and idle mesh has
    // already converged before the reset recipe commits (literal zero-pop boundary).
    int all_already_settled = 1;
    for (int i = 0; i < total_players; i++) {
        if (i == active_batter && batter_finishing_swing) {
            all_already_settled = 0;
            step_settling_batter(match, i);
            continue;
        }
        if (!rp->arrived[i]) {
            all_already_settled = 0;
        }
        step_body_during_return(match, field_positions, i);
    }

    update_ball_to_player(match);

    const int waiting_on_outer_ball = (rp->kind == RETURN_FOUL && match->ball.left_arena && match->ball.moving);

    // Once everyone has arrived, they stay there for the closing beat (the match-end celebration) before it ends.
    rp->arrived_ticks = all_already_settled ? rp->arrived_ticks + 1 : 0;
    if ((all_already_settled && !waiting_on_outer_ball && rp->dead_ball_settled &&
         rp->settled_ticks >= rp->min_settled_ticks && rp->arrived_ticks > rp->closing_beat_ticks) ||
        rp->phase_ticks >= rp->deadline_ticks) {
        rp->finished = 1;
    }
}

void return_play_arrive(MatchSession* match, const FieldPositions* field_positions)
{
    ReturnPlayState* rp = &match->return_play;
    match->at_bat.cycle = BATTING_CYCLE_CLOSED;
    for (int i = 0; i < TOTAL_PLAYERS; i++) {
        for (int t = 0; !rp->arrived[i] && t < rp->deadline_ticks; t++) {
            step_body_during_return(match, field_positions, i);
        }
        match->players[i].body.previous_location = match->players[i].body.location;
    }
    BallInfo* ball = &match->ball;
    for (int t = 0; ball->holder == -1 && ball->moving && t < rp->deadline_ticks; t++) {
        update_ball_status(match, &field_positions->arena);
    }
    match->chase_replan = CHASE_REPLAN_NONE;

    // At rest, whether it lies on the ground or in a hand, with nothing left of how it was carried or flew there.
    ball->velocity = (Vector3D){0.0f, 0.0f, 0.0f};
    ball->previous_location = ball->location;
    ball->moving = 0;
    ball->needs_move_update = 0;
    ball->sync_previous_location = 0;
    ball->catch_delay_ticks = 0;

    ReturnPlayState rest = {.kind = rp->kind, .walking = 1, .dead_ball_settled = 1, .finished = 1};
    memcpy(rest.arrived, rp->arrived, sizeof(rest.arrived));
    memcpy(rest.arrival_pose, rp->arrival_pose, sizeof(rest.arrival_pose));
    memcpy(rest.bench_stage, rp->bench_stage, sizeof(rest.bench_stage));
    *rp = rest;
}
