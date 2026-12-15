#include "game_reset.h"
#include <math.h>
#include <stddef.h>
#include "field.h"
#include "team_data.h"
#include "rules_state.h"
#include "world.h"
#include "player_motion.h"
#include "actions/batting_system.h"
#include "frame_events.h"
#include "rng.h"
#include "rules_pure/player_utils.h"

static void initialize_ball_info(MatchSession* match);
static void initialize_inning_permanent_player_information(
    MatchSession* match, const Scoreboard* scoreboard, const TeamData* team_data
);
static void initialize_non_critical_player_information(MatchSession* match);
static void initialize_spatial_player_information(
    MatchSession* match, const FieldPositions* field_positions, const Scoreboard* scoreboard, int roll_kaari
);
static void reset_flow_state(MatchSession* match);
static void setup_homerun_physical_state(
    MatchSession* match, const Scoreboard* scoreboard, const HomeRunContestState* hrcs,
    const FieldPositions* field_positions, int batterResumesInPlace
);

Vector3D reset_fielder_post_location(const FieldPositions* field_positions, int post_index)
{
    switch (post_index) {
    case 0:
        return field_positions->pitcher;
    case 1:
        return field_positions->first_base;
    case 2:
        return field_positions->second_base;
    case 3:
        return field_positions->third_base;
    case 4:
        return field_positions->bottom_right_catcher;
    case 5:
        return field_positions->middle_left_catcher;
    case 6:
        return field_positions->middle_right_catcher;
    case 7:
        return field_positions->back_left_catcher;
    case 8:
        return field_positions->back_right_catcher;
    default:
        return field_positions->pitch_plate;
    }
}

Vector3D reset_batter_ready_location(const FieldPositions* field_positions)
{
    return (Vector3D){
        (float)(field_positions->pitch_plate.x + cos(ZERO_BATTING_ANGLE) * BATTING_RADIUS),
        BALL_HEIGHT_WITH_PLAYER,
        (float)(field_positions->pitch_plate.z - sin(ZERO_BATTING_ANGLE) * BATTING_RADIUS),
    };
}

Vector3D reset_batter_ready_orientation(const FieldPositions* field_positions)
{
    const Vector3D ready = reset_batter_ready_location(field_positions);
    const float dx = field_positions->pitch_plate.x - ready.x;
    const float dz = field_positions->pitch_plate.z - ready.z;
    // Matches batting_system.c's BATTER_ANGLE_FIX (PI/2): (cos*dx - sin*dz, 0, sin*dx + cos*dz).
    return (Vector3D){-dz, 0.0f, dx};
}

Vector3D reset_contest_waiting_location(const FieldPositions* field_positions, int queue_offset)
{
    return (Vector3D){
        field_positions->third_base_run.x - 2.0f - (float)queue_offset * 1.5f,
        field_positions->third_base_run.y,
        field_positions->third_base_run.z,
    };
}

Vector3D reset_bench_slot_location(Vector3D bench, int slot, int cols)
{
    const int col = slot % cols;
    const int row = slot / cols;
    const float dx = ((float)col - 0.5f * (float)(cols - 1)) * 1.45f;
    const float dz = (float)row * 1.60f;
    return (Vector3D){bench.x + dx, bench.y, bench.z + dz};
}

static void extract_clean_order(const int* raw_order, int out[ROSTER_SIZE])
{
    int seen[ROSTER_SIZE] = {0};
    int valid = (raw_order != NULL);
    for (int i = 0; i < ROSTER_SIZE && valid; i++) {
        int idx = raw_order[i];
        if (idx < 0 || idx >= ROSTER_SIZE || seen[idx]) {
            valid = 0;
        } else {
            seen[idx] = 1;
            out[i] = idx;
        }
    }
    if (!valid) {
        for (int i = 0; i < ROSTER_SIZE; i++) {
            out[i] = i;
        }
    }
}

static Vector3D kaari_arc_slot_location(const FieldPositions* field_positions, int arc_slot)
{
    // Center on (pitch_plate.x, HOME_LINE_Z) — the exact center of the drawn double chalk kaari arcs
    // [HOME_RADIUS, HOME_RADIUS + 1.15] — with gentle organic per-slot stagger so the team stands
    // naturally inside the painted kaari corridor while keeping >= 1.45 u pairwise separation.
    static const float RADIUS_OFFSETS[ROSTER_SIZE] = {
        0.88f, 0.74f, 0.98f, 0.72f, 0.94f, 0.76f, 1.02f, 0.74f, 0.96f, 0.76f, 0.98f, 0.84f,
    };
    static const float ANGLE_JITTER[ROSTER_SIZE] = {
        0.000f, 0.012f, -0.010f, 0.014f, -0.008f, 0.010f, -0.014f, 0.008f, -0.012f, 0.010f, -0.008f, 0.000f,
    };
    const int s = (arc_slot < 0) ? 0 : ((arc_slot >= ROSTER_SIZE) ? (ROSTER_SIZE - 1) : arc_slot);
    const float t = (float)s / (float)(ROSTER_SIZE - 1);
    const double angle = (double)PI * (0.92 - 0.84 * (double)t) + (double)ANGLE_JITTER[s];
    const double r = (double)(HOME_RADIUS + RADIUS_OFFSETS[s]);
    return (Vector3D){
        (float)(field_positions->pitch_plate.x + r * cos(angle)),
        BALL_HEIGHT_WITH_PLAYER,
        (float)(field_positions->pitch_plate.z + HOME_LINE_Z + r * sin(angle)),
    };
}

// Compute the 12 kaari (home-arc) positions for a half-inning: the 9 regulars occupy a shuffled
// permutation of the 9 inner arc slots (1..9) and the 3 jokers occupy the outer wings (0, 10, 11)
// nearest the team benches. Falls back to identity order if a synthetic test leaves batter_order unset.
void reset_compute_kaari_locations(
    unsigned int* rng_seed, const FieldPositions* field_positions, const int batter_order[ROSTER_SIZE],
    Vector3D out_locations[ROSTER_SIZE]
)
{
    int order[ROSTER_SIZE];
    extract_clean_order(batter_order, order);

    int regular_slots[PLAYERS_IN_TEAM];
    for (int i = 0; i < PLAYERS_IN_TEAM; i++) {
        regular_slots[i] = -1;
    }
    int placed = 0;
    while (placed < PLAYERS_IN_TEAM) {
        int pick = seeded_rand(rng_seed, PLAYERS_IN_TEAM);
        if (regular_slots[pick] == -1) {
            regular_slots[pick] = placed + 1; // inner arc slots 1..9
            placed++;
        }
    }

    for (int i = 0; i < PLAYERS_IN_TEAM; i++) {
        out_locations[order[i]] = kaari_arc_slot_location(field_positions, regular_slots[i]);
    }

    static const int JOKER_ARC_SLOTS[JOKER_COUNT] = {0, 10, 11};
    for (int j = 0; j < JOKER_COUNT; j++) {
        out_locations[order[PLAYERS_IN_TEAM + j]] = kaari_arc_slot_location(field_positions, JOKER_ARC_SLOTS[j]);
    }
}

static void reset_physical_world(
    MatchSession* match, const FieldPositions* field_positions, const Scoreboard* scoreboard, int roll_kaari
)
{
    initialize_ball_info(match);
    initialize_action_info(match);
    initialize_spatial_player_information(match, field_positions, scoreboard, roll_kaari);
    initialize_non_critical_player_information(match);
}

// Recipe 1: Full physical + flow + team reset for new half-inning.
// Called by consolidation when referee signals END_INNING_STATE_RESETTING.
// NOTE: Referee has already cleared its own legal state at DETECTED→RESETTING.
// This function does NOT touch referee-owned state (ownership boundary).
void reset_for_new_half_inning(
    MatchSession* match, const FieldPositions* field_positions, const TeamData* team_data, const GameRulesState* rules
)
{
    // Assign team sides, defensive posts, fielding_posts, joker statuses, and roster attributes first
    // so reset_physical_world reads batting_team and fielding.post directly.
    initialize_inning_permanent_player_information(match, &rules->scoreboard, team_data);

    reset_physical_world(match, field_positions, &rules->scoreboard, 1);
    reset_flow_state(match);

    if (rules->scoreboard.period >= 4) {
        // The referee has already set the contest's pair counter for this half-inning (at the side change),
        // or the menu has (starting a contest).
        setup_homerun_physical_state(match, &rules->scoreboard, &rules->homerun_contest, field_positions, 0);
    }

    match->return_play = (ReturnPlayState){0};
}

// Recipe 2: Foul play — referee already restored legal state from snapshot.
// Preserves each batting player's kaari home_location (no musical chairs on fouls).
void reset_for_foul_play(MatchSession* match, const FieldPositions* field_positions, const GameRulesState* rules)
{
    reset_physical_world(match, field_positions, &rules->scoreboard, 0);
    reset_flow_state(match);

    if (rules->scoreboard.period >= 4) {
        // Homerun Contest: same batter resumes after a foul/out-of-bounds, so keep them at the plate.
        setup_homerun_physical_state(match, &rules->scoreboard, &rules->homerun_contest, field_positions, 1);
    } else {
        // restorePlayersToRefereePositions: Restore players to their bases at the start of the pitch
        const int bat_base = team_player_begin(match->batting_team);
        for (int slot = 0; slot < ROSTER_SIZE; slot++) {
            const int pid = bat_base + slot;
            if (rules->referee.batting_players[slot].base_at_pitch_start != BASE_NONE) {
                BaseID restoreBase = rules->referee.batting_players[slot].base_at_pitch_start;

                // 1. Restore Player State and ID (Physical/Logical State)
                if (restoreBase == BASE_HOME) {
                    match->players[pid].batting.presence.state = PLAYER_STATE_AT_BAT;
                } else {
                    match->players[pid].batting.presence.state = PLAYER_STATE_ON_BASE;
                }
                match->players[pid].batting.presence.base_id = restoreBase;

                // 5. Handle the Batter - Physical State Only
                if (restoreBase == BASE_HOME) {
                    // Place batter cleanly at the ready spot and restore readiness for the next pitch.
                    Vector3D ready = reset_batter_ready_location(field_positions);
                    match->players[pid].body.location = ready;
                    match->players[pid].body.previous_location = ready;
                    match->players[pid].body.orientation = reset_batter_ready_orientation(field_positions);
                    prepare_batter(match);
                }

                // 6. Restore Physical Locations for field runners (sync previous_location so
                // render interpolation does not streak from the home circle on the first frame)
                if (match->players[pid].batting.presence.base_id == BASE_FIRST) {
                    match->players[pid].body.location.x = field_positions->first_base_run.x;
                    match->players[pid].body.location.z = field_positions->first_base_run.z;
                    match->players[pid].body.previous_location = match->players[pid].body.location;
                } else if (match->players[pid].batting.presence.base_id == BASE_SECOND) {
                    match->players[pid].body.location.x = field_positions->second_base_run.x;
                    match->players[pid].body.location.z = field_positions->second_base_run.z;
                    match->players[pid].body.previous_location = match->players[pid].body.location;
                } else if (match->players[pid].batting.presence.base_id == BASE_THIRD) {
                    match->players[pid].body.location.x = field_positions->third_base_run.x;
                    match->players[pid].body.location.z = field_positions->third_base_run.z;
                    match->players[pid].body.previous_location = match->players[pid].body.location;
                }
            } else {
                // Restore OUT/SCORED/WOUNDED so enforcement does not start their exit again.
                // This is physical state sync
                if (rules->referee.batting_players[slot].status == PLAYER_STATUS_OUT) {
                    match->players[pid].batting.presence.state = PLAYER_STATE_OUT;
                    match->players[pid].batting.presence.base_id = BASE_NONE;
                } else if (rules->referee.batting_players[slot].has_scored) {
                    match->players[pid].batting.presence.state = PLAYER_STATE_SCORED;
                    match->players[pid].batting.presence.base_id = BASE_NONE;
                } else if (rules->referee.batting_players[slot].status == PLAYER_STATUS_WOUNDED) {
                    match->players[pid].batting.presence.state = PLAYER_STATE_WOUNDED;
                    match->players[pid].batting.presence.base_id = BASE_NONE;
                }
            }
        }
    }

    match->return_play = (ReturnPlayState){0};
}

// Recipe 3: Next HR pair — referee already cleared per-pair state.
// Preserves kaari home_location and places the next batter ready at the plate (already walked there).
void reset_for_next_pair(
    MatchSession* match, const FieldPositions* field_positions, const Scoreboard* scoreboard,
    const HomeRunContestState* hrcs
)
{
    reset_physical_world(match, field_positions, scoreboard, 0);
    reset_flow_state(match);
    setup_homerun_physical_state(match, scoreboard, hrcs, field_positions, 1);
    match->return_play = (ReturnPlayState){0};
}

// ---- the reset building blocks the recipes above compose ----

static void initialize_spatial_player_information(
    MatchSession* match, const FieldPositions* field_positions, const Scoreboard* scoreboard, int roll_kaari
)
{
    const int bat_team = match->batting_team;
    const int catch_team = (bat_team + 1) % 2;
    const int bat_base = team_player_begin(bat_team);
    const int catch_base = team_player_begin(catch_team);
    Vector3D kaari[ROSTER_SIZE];

    // If a side-change return pre-computed the incoming team's kaari locations, reuse them verbatim
    // so walked and skipped returns draw from rng_seed identically and land on the exact same spots.
    // On fouls and contest pairs, preserve the existing kaari spots (no musical chairs) unless they
    // have not been built around the current pitching plate yet.
    int need_kaari = roll_kaari;
    if (!need_kaari) {
        const float dx0 = match->players[bat_base].body.home_location.x - field_positions->pitch_plate.x;
        const float dz0 =
            match->players[bat_base].body.home_location.z - (field_positions->pitch_plate.z + HOME_LINE_Z);
        const float r0 = sqrtf(dx0 * dx0 + dz0 * dz0);
        if (r0 < HOME_RADIUS - 0.1f || r0 > HOME_RADIUS * 1.35f) {
            need_kaari = 1;
        }
    }

    if (roll_kaari && match->return_play.has_next_home_locations) {
        for (int slot = 0; slot < ROSTER_SIZE; slot++) {
            kaari[slot] = match->return_play.next_home_location[slot];
        }
    } else if (need_kaari) {
        const int* order = (scoreboard != NULL) ? scoreboard->teams[bat_team].batter_order : NULL;
        reset_compute_kaari_locations(&match->rng_seed, field_positions, order, kaari);
    } else {
        for (int slot = 0; slot < ROSTER_SIZE; slot++) {
            kaari[slot] = match->players[bat_base + slot].body.home_location;
        }
    }

    // Fresh pallopoika toss from the home sideline arching into the lukkari's glove.
    match->ball.velocity.x = BALL_INIT_SPEED_X;
    match->ball.velocity.y = BALL_INIT_SPEED_Y;
    match->ball.velocity.z = BALL_INIT_SPEED_Z;
    match->ball.location.x = BALL_INIT_LOCATION_X;
    match->ball.location.y = BALL_INIT_LOCATION_Y;
    match->ball.location.z = BALL_INIT_LOCATION_Z;

    match->ball.previous_location.x = match->ball.location.x;
    match->ball.previous_location.y = match->ball.location.y;
    match->ball.previous_location.z = match->ball.location.z;

    // Place the batting team around home (kaari).
    for (int slot = 0; slot < ROSTER_SIZE; slot++) {
        const int pid = bat_base + slot;
        match->players[pid].body.home_location = kaari[slot];
        match->players[pid].body.location = kaari[slot];
        match->players[pid].body.orientation.x = match->ball.location.x - match->players[pid].body.location.x;
        match->players[pid].body.orientation.y = match->ball.location.y - match->players[pid].body.location.y;
        match->players[pid].body.orientation.z = match->ball.location.z - match->players[pid].body.location.z;
        match->players[pid].body.previous_location = match->players[pid].body.location;
    }

    // Place the catching team: 9 active fielders at their defensive posts, 3 bench jokers at their team bench.
    int catch_order[ROSTER_SIZE];
    extract_clean_order((scoreboard != NULL) ? scoreboard->teams[catch_team].batter_order : NULL, catch_order);
    const Vector3D catch_bench = (catch_team == 0) ? field_positions->home_bench : field_positions->away_bench;
    for (int slot = 0; slot < ROSTER_SIZE; slot++) {
        const int pid = catch_base + slot;
        Vector3D spot;
        if (match->players[pid].fielding.post != FIELDING_POST_BENCH) {
            spot = reset_fielder_post_location(field_positions, match->players[pid].fielding.post);
        } else {
            int bench_idx = 0;
            for (int j = 0; j < JOKER_COUNT; j++) {
                if (catch_order[PLAYERS_IN_TEAM + j] == slot) {
                    bench_idx = j;
                    break;
                }
            }
            spot = reset_bench_slot_location(catch_bench, bench_idx, JOKER_COUNT);
        }
        match->players[pid].body.home_location = spot;
        match->players[pid].body.location = spot;
        match->players[pid].body.orientation.x = match->ball.location.x - match->players[pid].body.location.x;
        match->players[pid].body.orientation.y = match->ball.location.y - match->players[pid].body.location.y;
        match->players[pid].body.orientation.z = match->ball.location.z - match->players[pid].body.location.z;
        match->players[pid].body.previous_location = match->players[pid].body.location;
    }

    // Zero velocities and targets for all 24 players.
    for (int i = 0; i < TOTAL_PLAYERS; i++) {
        match->players[i].body.velocity.x = 0.0f;
        match->players[i].body.velocity.y = 0.0f;
        match->players[i].body.velocity.z = 0.0f;
        match->players[i].body.target_location.x = 0.0f;
        match->players[i].body.target_location.y = 0.0f;
        match->players[i].body.target_location.z = 0.0f;
    }
}

// Assign half-inning roles (side, defensive posts, fielding_posts, joker statuses) and load roster
// attributes for all 24 players. Not re-run on foul or contest-pair resets.
static void initialize_inning_permanent_player_information(
    MatchSession* match, const Scoreboard* scoreboard, const TeamData* team_data
)
{
    const int bat_team = get_batting_team_index(scoreboard);
    const int catch_team = (bat_team + 1) % 2;
    match->batting_team = bat_team;

    // Load roster attributes for both teams so fielders and batters alike carry their real club ratings.
    if (team_data != NULL) {
        for (int t = 0; t < 2; t++) {
            const int club = scoreboard->teams[t].value - 1;
            if (club >= 0 && team_data[club].players != NULL) {
                const int base = team_player_begin(t);
                for (int slot = 0; slot < ROSTER_SIZE; slot++) {
                    match->players[base + slot].attributes.power = team_data[club].players[slot].power;
                    match->players[base + slot].attributes.speed = team_data[club].players[slot].speed;
                }
            }
        }
    }

    // Batting team: 9 regulars + 3 available jokers, no defensive posts.
    int bat_order[ROSTER_SIZE];
    extract_clean_order(scoreboard->teams[bat_team].batter_order, bat_order);
    const int bat_base = team_player_begin(bat_team);
    for (int i = 0; i < ROSTER_SIZE; i++) {
        const int pid = bat_base + bat_order[i];
        match->players[pid].side = TEAM_BATTING;
        match->players[pid].fielding.post = FIELDING_POST_BENCH;
        match->players[pid].batting.joker = (i < PLAYERS_IN_TEAM) ? JOKER_REGULAR : JOKER_AVAILABLE;
    }

    // Catching team: regulars bat_order[0..8] take defensive posts 0..8; jokers bat_order[9..11] rest on the bench.
    int catch_order[ROSTER_SIZE];
    extract_clean_order(scoreboard->teams[catch_team].batter_order, catch_order);
    const int catch_base = team_player_begin(catch_team);
    for (int r = 0; r < PLAYERS_IN_TEAM; r++) {
        const int pid = catch_base + catch_order[r];
        match->players[pid].side = TEAM_CATCHING;
        match->players[pid].fielding.post = r;
        match->players[pid].batting.joker = JOKER_REGULAR;

        switch (r) {
        case 0:
            match->fielding_posts.baseman[0] = pid;
            break;
        case 1:
            match->fielding_posts.baseman[1] = pid;
            break;
        case 2:
            match->fielding_posts.baseman[2] = pid;
            break;
        case 3:
            match->fielding_posts.baseman[3] = pid;
            break;
        case 4:
            match->fielding_posts.cover[0] = pid;
            match->fielding_posts.cover[1] = pid;
            break;
        case 5:
            match->fielding_posts.cover[3] = pid;
            break;
        case 6:
            match->fielding_posts.cover[2] = pid;
            break;
        }
    }
    for (int j = 0; j < JOKER_COUNT; j++) {
        const int pid = catch_base + catch_order[PLAYERS_IN_TEAM + j];
        match->players[pid].side = TEAM_CATCHING;
        match->players[pid].fielding.post = FIELDING_POST_BENCH;
        match->players[pid].batting.joker = JOKER_AVAILABLE;
    }
}

// information that can be flushed
static void initialize_non_critical_player_information(MatchSession* match)
{
    for (int i = 0; i < TOTAL_PLAYERS; i++) {
        match->players[i].path.arrived_at_base = 0;
        match->players[i].path.waypoint = 0;
        match->players[i].path.going_forward = 0;

        match->players[i].events =
            (PlayerActivityEvents){.latest = PLAYER_ACTIVITY_RESET, .started = PLAYER_ACTIVITY_RESET};
        match->players[i].motion.moving = 0;
        match->players[i].motion.running = 0;
        match->players[i].motion.following_target = 0;
        match->players[i].motion.sync_previous_location = 1;

        match->players[i].fielding.throw_recovery_ticks = 0;
        match->players[i].fielding.near_home = player_is_batting(match, i) ? 0 : 1;
        match->players[i].fielding.replacement = REPLACEMENT_IDLE;
        match->players[i].fielding.replacement_base = BASE_NONE;
        match->players[i].fielding.busy_catching = 0;

        match->players[i].batting.presence.state = PLAYER_STATE_IDLE;
        match->players[i].batting.presence.base_id = BASE_NONE;
    }
}
// ball flags
static void initialize_ball_info(MatchSession* match)
{
    match->ball.visible = 1;
    match->ball.moving = 1;
    match->ball.flight_has_hit_ground = 0;
    match->ball.on_ground = 0;
    match->ball.hit_ground_to_unwound = 0;
    match->ball.needs_move_update = 0;
    match->ball.sync_previous_location = 0;
    match->ball.pitch_in_flight = 0;
    match->ball.thrown_to = BASE_NONE;
    match->ball.dropped_in_flight = 0;
    match->ball.batted_in_flight = 0;
    match->ball.left_arena = 0;
    match->ball.holder = -1;
    match->ball.released_by = -1;
    match->ball.catch_delay_ticks = 0;
}
// Empty everything a play can have left on the table that is not physics: the catching action in progress,
// the at-bat swing cycle, the runners' standing orders, a chase
// re-plan not yet answered, and the catching team's own state — who is controlled and who chases, where
// the controlled fielder was told to go, and the engine's prediction of where the ball can next be met. The last of
// those is not producer-set, but it is just as stale after a reset and it is cleared here so that ONE recipe owns the
// whole struct; the alternative was two recipes clearing two fields of it, which is how the channel slice lost a
// declaration. Each is cleared as a WHOLE STRUCT, never field by field — the field-by-field version this
// replaced had silently missed two, and a struct assignment cannot miss a field that gets added later.
//
// The message channel needs no counterpart here: it is drained to empty inside every tick, so a
// reset has nothing of it to clean up.
void initialize_action_info(MatchSession* match)
{
    match->catching = (CatchingTeamState){0};
    // Nobody is controlled until a fielder takes the ball, and until the ball's first flight is ranked the
    // chase order is the first five fielders by position.
    match->catching.controlled_fielder = -1;
    match->catching.ranking_cursor = -1;
    for (int k = 0; k < RANKED_FIELDERS_COUNT; k++) {
        match->catching.chase_ranking[k] = -1;
    }
    const int catch_team = (match->batting_team + 1) % 2;
    const int catch_begin = team_player_begin(catch_team);
    const int catch_end = team_player_end(catch_team);
    for (int i = catch_begin; i < catch_end; i++) {
        const int post = match->players[i].fielding.post;
        if (post >= 0 && post < RANKED_FIELDERS_COUNT) {
            match->catching.chase_ranking[post] = i;
        }
    }

    match->catching_action = (CatchingAction){0};

    match->at_bat = (AtBat){0};
    match->at_bat.swing.contact_frame = -1; // no ball in the air, so no frame to meet it on

    match->runner_commitments = (RunnerCommitments){0};

    match->chase_replan = CHASE_REPLAN_NONE;
}
// Resets flow control, subsystems, and frame events for a clean restart.
// Does NOT touch referee-owned state (BPS, HIS, RefereeState).
static void reset_flow_state(MatchSession* match)
{
    // No question is open after a reset, and no free-walk entitlement stands.
    match->offers = (BattingOffers){0};
    match->free_walk = (FreeWalkEntitlement){.runner = -1, .from = BASE_NONE};

    // Frame events (cleared every frame, but ensure clean start)
    clear_frame_events(&match->events);

    // The catching action in progress belongs to initialize_action_info, and the ball's flight to
    // initialize_ball_info (both in reset_physical_world, which every recipe runs before this) — one
    // owner per field.
    // NOTE: client-local input (run_press_window, pitch_widget — in ClientInputState) is deliberately
    // NOT reset here. A physical-world reset must not reach into the client-local input world, the same
    // separation as the reset-recipe rule: physical resets never touch referee state. Client input is initialized once
    // and self-clears during play (each gesture's own guards disengage when its preconditions fail), so a foul/inning
    // reset needs to do nothing to it.
    // The same holds for the AI's memory (AIControllerState), in both directions: a controller notices a reset by
    // observing the world it leaves behind, never by the engine reaching in to clear it.
}

static void setup_homerun_physical_state(
    MatchSession* match, const Scoreboard* scoreboard, const HomeRunContestState* hrcs,
    const FieldPositions* field_positions, int batterResumesInPlace
)
{
    int battingTeamIndex = get_batting_team_index(scoreboard);
    Vector3D target;
    int i;
    if (hrcs->pair_index < scoreboard->pair_count) {
        int runnerSlot = scoreboard->teams[battingTeamIndex].batter_runner_indices[1][hrcs->pair_index];
        int batterSlot = scoreboard->teams[battingTeamIndex].batter_runner_indices[0][hrcs->pair_index];
        // batter
        if (batterSlot >= 0 && batterSlot < ROSTER_SIZE) {
            int batterIndex = team_player_id(battingTeamIndex, batterSlot);
            match->players[batterIndex].batting.presence.base_id = BASE_HOME;
            match->players[batterIndex].batting.presence.state = PLAYER_STATE_AT_BAT;
            target = reset_batter_ready_location(field_positions);
            // On a foul or return-driven pair reset the batter is already at the ready spot —
            // restore readiness in place so there is zero 1-frame walk flicker.
            if (batterResumesInPlace) {
                match->players[batterIndex].body.location.x = target.x;
                match->players[batterIndex].body.location.z = target.z;
                match->players[batterIndex].body.previous_location = match->players[batterIndex].body.location;
                match->players[batterIndex].body.target_location = target;
                match->players[batterIndex].body.orientation = reset_batter_ready_orientation(field_positions);
                prepare_batter(match);
            } else {
                move_to_target(match->players, batterIndex, &target);
            }
        }
        // runner
        if (runnerSlot >= 0 && runnerSlot < ROSTER_SIZE) {
            int runnerIndex = team_player_id(battingTeamIndex, runnerSlot);
            match->players[runnerIndex].batting.presence.base_id = BASE_THIRD;
            match->players[runnerIndex].batting.presence.state = PLAYER_STATE_ON_BASE;

            match->players[runnerIndex].body.location = field_positions->third_base_run;
            match->players[runnerIndex].body.previous_location = match->players[runnerIndex].body.location;
            match->players[runnerIndex].body.orientation.x = -match->players[runnerIndex].body.location.x;
            match->players[runnerIndex].body.orientation.y = 0.0f;
            match->players[runnerIndex].body.orientation.z = -match->players[runnerIndex].body.location.z;
        }

        // set other runners next to the third base.
        for (i = hrcs->pair_index + 1; i < scoreboard->pair_count; i++) {
            int waitSlot = scoreboard->teams[battingTeamIndex].batter_runner_indices[1][i];
            if (waitSlot >= 0 && waitSlot < ROSTER_SIZE) {
                int index = team_player_id(battingTeamIndex, waitSlot);
                match->players[index].body.location =
                    reset_contest_waiting_location(field_positions, i - (hrcs->pair_index + 1));
                match->players[index].body.previous_location = match->players[index].body.location;
                match->players[index].body.orientation.x = -match->players[index].body.location.x;
                match->players[index].body.orientation.y = 0.0f;
                match->players[index].body.orientation.z = -match->players[index].body.location.z;
            }
        }
    }
}
