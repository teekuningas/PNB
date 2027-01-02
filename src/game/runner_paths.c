/*
    runner_paths.c — a batting player runs the bases or takes a lead off 1st/2nd.

    Each base is a path point; a runner is sent toward the next or the previous one at his own running
    speed, or walks to a declared lead distance beyond the 3 m rim of 1st or 2nd. Every primitive here
    is repeat-safe: re-declaring the same run direction or the same lead distance is a no-op. Pure
    movement mechanics: §32 and base-lead permissions are judged at the INGEST gate (ingest.c).
*/

#include "runner_paths.h"
#include "player_motion.h"
#include <math.h>
#include "actions/batting_system.h"
#include "ball_catch.h"
#include "field.h"
#include "field_layout.h"
#include "fielding.h"
#include "running.h"
#include "world.h"
#include "rules_pure/base_control.h"
#include "vector_math.h"

static bool same_xz_point(Vector3D a, Vector3D b)
{
    return fabsf(a.x - b.x) < 1e-4f && fabsf(a.z - b.z) < 1e-4f;
}

void run_to_next_base(MatchSession* match, const FieldPositions* field_positions, int index, BaseID base)
{
    if (index == -1) return;

    Vector3D target = {0};
    if (base == BASE_HOME) {
        target.x = field_positions->first_base_run.x;
        target.z = field_positions->first_base_run.z;
        // Leaving home closes the batting cycle so the batter runs freely.
        match->at_bat.cycle = BATTING_CYCLE_CLOSED;
    } else if (base == BASE_FIRST) {
        target.x = field_positions->second_base_run.x;
        target.z = field_positions->second_base_run.z;
    } else if (base == BASE_SECOND) {
        target.x = field_positions->third_base_run.x;
        target.z = field_positions->third_base_run.z;
    } else if (base == BASE_THIRD) {
        // 3rd -> home routes through the turning flag (kiertoviitta, §19(4)).
        if (match->players[index].path.waypoint == 0) {
            target.x = field_positions->run_left_point.x;
            target.z = field_positions->run_left_point.z;
        } else if (match->players[index].path.waypoint == 1) {
            target.x = field_positions->home_run_point.x;
            target.z = field_positions->home_run_point.z;
        } else {
            return;
        }
    } else {
        return;
    }

    PlayerInfo* p = &match->players[index];
    match->runner_commitments.armed[base] = 0;
    p->path.lead_metres = 0.0f;

    // Repeat-safe: if already sprinting forward to this exact leg target, leave motion untouched.
    if (p->batting.presence.state == PLAYER_STATE_RUNNING && p->path.going_forward == 1 && p->motion.moving == 1 &&
        p->motion.running == 1 && same_xz_point(p->body.target_location, target)) {
        return;
    }

    if (p->batting.presence.state != PLAYER_STATE_WOUNDED && p->batting.presence.state != PLAYER_STATE_OUT &&
        p->batting.presence.state != PLAYER_STATE_ADVANCING_FREELY) {
        p->batting.presence.state = PLAYER_STATE_RUNNING;
    }
    p->path.going_forward = 1;
    run_to_target(match->players, index, &target);
}

static void retreat_runner_to_base(
    MatchSession* match, const FieldPositions* field_positions, int index, BaseID base, bool clear_lead
)
{
    if (index == -1) return;

    Vector3D target = {0};
    if (base == BASE_HOME) {
        target.x = (float)(field_positions->pitch_plate.x + cos(ZERO_BATTING_ANGLE) * BATTING_RADIUS);
        target.z = (float)(field_positions->pitch_plate.z - sin(ZERO_BATTING_ANGLE) * BATTING_RADIUS);
    } else if (base == BASE_FIRST) {
        target.x = field_positions->first_base_run.x;
        target.z = field_positions->first_base_run.z;
    } else if (base == BASE_SECOND) {
        target.x = field_positions->second_base_run.x;
        target.z = field_positions->second_base_run.z;
    } else if (base == BASE_THIRD) {
        if (match->players[index].path.waypoint == 0) {
            target.x = field_positions->third_base_run.x;
            target.z = field_positions->third_base_run.z;
        } else if (match->players[index].path.waypoint == 1) {
            target.x = field_positions->run_left_point.x;
            target.z = field_positions->run_left_point.z;
        } else {
            return;
        }
    } else {
        return;
    }

    PlayerInfo* p = &match->players[index];
    match->runner_commitments.armed[base] = 0;
    if (clear_lead) p->path.lead_metres = 0.0f;

    // Repeat-safe: already settled on base or already sprinting back to this leg target -> no-op.
    const PlayerUnitState st = p->batting.presence.state;
    if ((st == PLAYER_STATE_ON_BASE || st == PLAYER_STATE_AT_BAT) && p->motion.moving == 0) {
        p->path.going_forward = 0;
        return;
    }
    if (st == PLAYER_STATE_RUNNING && p->path.going_forward == 0 && p->motion.moving == 1 && p->motion.running == 1 &&
        same_xz_point(p->body.target_location, target)) {
        return;
    }

    p->path.going_forward = 0;
    if (st != PLAYER_STATE_WOUNDED && st != PLAYER_STATE_OUT && st != PLAYER_STATE_ADVANCING_FREELY) {
        p->batting.presence.state = PLAYER_STATE_RUNNING;
    }
    run_to_target(match->players, index, &target);
}

void run_to_previous_base(MatchSession* match, const FieldPositions* field_positions, int index, BaseID base)
{
    retreat_runner_to_base(match, field_positions, index, base, true);
}

void retreat_to_base_keeping_lead(MatchSession* match, const FieldPositions* field_positions, int index, BaseID base)
{
    retreat_runner_to_base(match, field_positions, index, base, false);
}

void send_armed_runner(
    MatchSession* match, const RefereeState* referee, const FieldPositions* field_positions, BaseID base
)
{
    if (!match->runner_commitments.armed[base]) return;
    match->runner_commitments.armed[base] = 0;
    run_to_next_base(match, field_positions, get_base_controller(match, referee, base), base);
}

float runner_max_lead_metres(const FieldPositions* field_positions, BaseID base)
{
    if (base == BASE_FIRST) {
        const float span = vec3_distance_xz(&field_positions->first_base, &field_positions->second_base);
        return fmaxf(0.0f, 0.5f * span - BASE_RADIUS);
    }
    if (base == BASE_SECOND) {
        const float span = vec3_distance_xz(&field_positions->second_base, &field_positions->third_base);
        return fmaxf(0.0f, 0.5f * span - BASE_RADIUS);
    }
    return 0.0f;
}

Vector3D runner_lead_point(const FieldPositions* field_positions, BaseID base, float metres)
{
    const float limit = runner_max_lead_metres(field_positions, base);
    if (limit <= 0.0f || metres <= 0.0f) {
        return field_base_run_point(field_positions, base);
    }
    if (metres > limit) metres = limit;

    const Vector3D from = (base == BASE_FIRST) ? field_positions->first_base : field_positions->second_base;
    const Vector3D next = (base == BASE_FIRST) ? field_positions->second_base : field_positions->third_base;
    const float dx = next.x - from.x;
    const float dz = next.z - from.z;
    const float len = fmaxf(hypotf(dx, dz), EPSILON);
    const float radius = BASE_RADIUS + metres;
    return (Vector3D){from.x + radius * dx / len, 0.0f, from.z + radius * dz / len};
}

static void apply_runner_lead(
    MatchSession* match, const FieldPositions* field_positions, int index, BaseID base, float metres, bool sprint
)
{
    if (index == -1 || (base != BASE_FIRST && base != BASE_SECOND)) return;
    PlayerInfo* p = &match->players[index];
    const PlayerUnitState st = p->batting.presence.state;
    // Allow clearing a standing lead to 0 while already retreating onto the base; otherwise never
    // interrupt a runner sprinting between bases or advancing freely.
    if (st == PLAYER_STATE_RUNNING && p->path.going_forward == 0 && metres <= 0.0f) {
        p->path.lead_metres = 0.0f;
        return;
    }
    if (st != PLAYER_STATE_ON_BASE && st != PLAYER_STATE_LEADING) return;

    const float limit = runner_max_lead_metres(field_positions, base);
    float clamped = metres;
    if (clamped < 0.0f) clamped = 0.0f;
    if (clamped > limit) clamped = limit;

    p->path.lead_metres = clamped;
    p->path.going_forward = 0;

    const Vector3D target = runner_lead_point(field_positions, base, clamped);
    const float dist = vec3_distance_xz(&p->body.location, &target);

    if (dist < TARGET_ACHIEVED_THRESHOLD) {
        if (clamped <= 0.0f) {
            p->batting.presence.state = PLAYER_STATE_ON_BASE;
        } else if (!runner_touches_base(field_positions, base, p->body.location.x, p->body.location.z)) {
            p->batting.presence.state = PLAYER_STATE_LEADING;
        }
        if (p->motion.moving) {
            vec3_set_xz(&p->body.velocity, 0.0f, 0.0f);
            stop_target_looking_player(&p->motion);
            set_orientation(&p->body, &match->ball.location);
        }
        return;
    }

    const int want_run = (sprint || clamped <= 0.0f) ? 1 : 0;
    // Repeat-safe: already moving toward this exact lead/stop point -> no-op (preserve running gait
    // if already running out to the same target).
    if (p->motion.moving == 1 && (p->motion.running == want_run || (p->motion.running == 1 && clamped > 0.0f)) &&
        same_xz_point(p->body.target_location, target)) {
        return;
    }

    if (want_run) {
        run_to_target(match->players, index, &target);
    } else {
        move_to_target(match->players, index, &target);
    }
}

void set_runner_lead(MatchSession* match, const FieldPositions* field_positions, int index, BaseID base, float metres)
{
    apply_runner_lead(match, field_positions, index, base, metres, false);
}

// Pure physical check: has the ball left home base (other than a pitch in flight)?
// Any ball out on the field — carried off home plate, thrown (after 0.20 s reaction), or batted
// (after 0.20 s hit reaction) — is a risk to a leading runner, without ever peeking at ball.thrown_to.
static bool ball_left_home_threatens_lead(const MatchSession* match, const FieldPositions* field)
{
    const BallInfo* ball = &match->ball;
    if (ball->pitch_in_flight) return false;
    if (ball->holder != -1) {
        if (match->catching_action.kind == CATCHING_ACTION_PITCHING) return false;
        return !ball_is_home(match, field);
    }
    if (ball->batted_in_flight) {
        return ball->flight_ticks > FIELDERS_REACTION_TICKS;
    }
    if (ball->released_by != -1 && ball->moving && !ball->on_ground) {
        return ball->flight_ticks >= RUNNER_THROW_REACTION_TICKS;
    }
    return !ball_is_home(match, field);
}

void update_runner_instinct(MatchSession* match, const FieldPositions* field_positions)
{
    const int lukkari = match->fielding_posts.baseman[BASE_HOME];
    const bool calm_at_home = lukkari != -1 && match->ball.holder == lukkari &&
                              fielder_guards_base(match, field_positions, lukkari, BASE_HOME) &&
                              match->catching_action.kind == CATCHING_ACTION_NONE && !match->ball.pitch_in_flight &&
                              batter_stands_ready(&match->at_bat) && match->offers.free_walk == 0;
    const bool threatened = ball_left_home_threatens_lead(match, field_positions);

    const int begin = team_player_begin(match->batting_team);
    const int end = team_player_end(match->batting_team);
    for (int i = begin; i < end; i++) {
        const PlayerInfo* p = &match->players[i];
        const BaseID base = p->batting.presence.base_id;
        if (base != BASE_FIRST && base != BASE_SECOND) continue;

        const PlayerUnitState st = p->batting.presence.state;
        const bool has_standing_lead = p->path.lead_metres > 0.0f;

        if (threatened && (st == PLAYER_STATE_LEADING || (st == PLAYER_STATE_ON_BASE && has_standing_lead))) {
            if (st == PLAYER_STATE_LEADING || p->motion.moving) {
                retreat_to_base_keeping_lead(match, field_positions, i, base);
            }
        } else if (!threatened && calm_at_home && st == PLAYER_STATE_ON_BASE && !p->motion.moving &&
                   has_standing_lead) {
            apply_runner_lead(match, field_positions, i, base, p->path.lead_metres, true);
        }
    }
}
