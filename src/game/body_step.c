/*
    body_step.c — every body takes its step, part of SIMULATE (the bodies' counterpart to ball_flight.c).

    Location and orientation from velocity, runners along their paths, and a runner's arrival at a base,
    which is where the frame's player_arrived_at_base event is born — detected inside the step that makes
    it, then answered at once by the runners' own movement on arrival.
*/

#include "body_step.h"
#include "collision.h"
#include "field.h"
#include "world.h"
#include "player_motion.h"
#include "runner_paths.h"
#include "actions/batting_system.h"
#include "vector_math.h"
#include "base_logic.h"
#include "rules_pure/player_utils.h"

static void orient_idle_players_to_ball(MatchSession* match, int activeBatterIndex)
{
    for (int i = 0; i < TOTAL_PLAYERS; i++) {
        if (match->ball.moving != 1 && match->players[i].motion.moving != 1) continue;
        if (i == match->ball.holder || match->players[i].motion.running != 0 || i == activeBatterIndex) continue;
        set_orientation(&match->players[i].body, &match->ball.location);
    }
}

static void handle_exiting_batter_arrival(MatchSession* match, const FieldPositions* field_positions, int i)
{
    PlayerInfo* p = &match->players[i];
    Vector3D target;
    if (p->path.waypoint == 0) {
        const Vector3D loc = p->body.location;
        const Vector3D home = p->body.home_location;
        const int same_side = (loc.x <= 0.0f && home.x <= 0.50f) || (loc.x >= 0.0f && home.x >= -0.50f);
        if (same_side) {
            p->path.waypoint = 2;
            target.x = home.x;
            target.z = home.z;
        } else {
            p->path.waypoint = 1;
            target.x = field_positions->pitch_plate.x;
            target.z = HOME_LINE_Z + HOME_SAFETY_RADIUS + 0.80f;
        }
    } else if (p->path.waypoint == 1) {
        p->path.waypoint = 2;
        target.x = p->body.home_location.x;
        target.z = p->body.home_location.z;
    } else {
        vec3_set_xz(&p->body.velocity, 0.0f, 0.0f);
        stop_target_looking_player(&p->motion);
        set_orientation(&p->body, &match->ball.location);
        return;
    }
    move_to_target(match->players, i, &target);
}

static int handle_third_base_arrival(MatchSession* match, const FieldPositions* field_positions, int i)
{
    PlayerInfo* p = &match->players[i];
    if (p->path.going_forward == 1) {
        if (p->path.waypoint == 0) {
            p->path.waypoint = 1;
            run_to_next_base(match, field_positions, i, BASE_THIRD);
            return 0;
        }
        if (p->path.waypoint == 1) {
            Vector3D target;
            p->path.waypoint = 2;
            p->batting.presence.base_id = BASE_HOME_SCORED;
            if (p->batting.presence.state != PLAYER_STATE_WOUNDED && p->batting.presence.state != PLAYER_STATE_OUT) {
                p->batting.presence.state = PLAYER_STATE_ON_BASE;
            }
            p->path.going_forward = 0;
            match->events.player_arrived_at_base = 1;
            p->path.arrived_at_base = 1;
            if (p->body.home_location.x > 1.0f) {
                p->path.waypoint = 1;
                target.x = field_positions->pitch_plate.x;
                target.z = HOME_LINE_Z + HOME_SAFETY_RADIUS + 0.80f;
            } else {
                target.x = p->body.home_location.x;
                target.z = p->body.home_location.z;
            }
            move_to_target(match->players, i, &target);
            return 0;
        }
        return 1;
    }

    if (p->path.waypoint == 1) {
        p->path.waypoint = 0;
        run_to_previous_base(match, field_positions, i, BASE_THIRD);
        return 0;
    }
    if (p->batting.presence.state != PLAYER_STATE_WOUNDED && p->batting.presence.state != PLAYER_STATE_OUT) {
        p->batting.presence.state = PLAYER_STATE_ON_BASE;
    }
    vec3_set_xz(&p->body.velocity, 0.0f, 0.0f);
    stop_target_looking_player(&p->motion);
    return 0;
}

static int
handle_target_arrival(MatchSession* match, const FieldPositions* field_positions, int i, int* activeBatterIndex)
{
    PlayerInfo* p = &match->players[i];
    // A batter who set off toward 1st and retreated safely back to the ready spot arrives in
    // PLAYER_STATE_RUNNING (so activeBatterIndex was -1). Restore AT_BAT before prepare_batter.
    if (player_is_batting(match, i) && p->path.going_forward == 0 && p->batting.presence.base_id == BASE_HOME &&
        p->batting.presence.state == PLAYER_STATE_RUNNING && *activeBatterIndex == -1) {
        p->batting.presence.state = PLAYER_STATE_AT_BAT;
        *activeBatterIndex = i;
    }
    if (i == *activeBatterIndex && p->path.going_forward == 0) {
        prepare_batter(match);
    } else {
        record_player_activity(&p->events, PLAYER_ACTIVITY_TARGET_REACHED, false);
    }

    int needToStop = 1;
    if (player_is_batting(match, i)) {
        const PlayerUnitState st = p->batting.presence.state;
        if (st == PLAYER_STATE_OUT || st == PLAYER_STATE_SCORED ||
            (st == PLAYER_STATE_WOUNDED && p->motion.running == 0)) {
            handle_exiting_batter_arrival(match, field_positions, i);
            return 1;
        }
        if (base_can_advance(p->batting.presence.base_id) && st != PLAYER_STATE_LEADING) {
            if (p->path.going_forward == 1) {
                p->path.going_forward = 0;
                p->batting.presence.base_id = base_get_next(p->batting.presence.base_id);
                if (st != PLAYER_STATE_WOUNDED && st != PLAYER_STATE_OUT) {
                    p->batting.presence.state = PLAYER_STATE_ON_BASE;
                }
                match->events.player_arrived_at_base = 1;
                p->path.arrived_at_base = 1;
            } else if (st != PLAYER_STATE_WOUNDED && st != PLAYER_STATE_OUT && st != PLAYER_STATE_AT_BAT) {
                p->batting.presence.state = PLAYER_STATE_ON_BASE;
            }
        } else if (p->batting.presence.base_id == BASE_THIRD) {
            needToStop = handle_third_base_arrival(match, field_positions, i);
        }
    }

    if (needToStop == 1) {
        vec3_set_xz(&p->body.velocity, 0.0f, 0.0f);
        stop_target_looking_player(&p->motion);
        set_orientation(&p->body, &match->ball.location);
    }
    return 0;
}

void player_location_orientation_and_targets(MatchSession* match, const FieldPositions* field_positions)
{
    int activeBatterIndex = get_active_batter_index(match);
    orient_idle_players_to_ball(match, activeBatterIndex);

    for (int i = 0; i < TOTAL_PLAYERS; i++) {
        PlayerInfo* p = &match->players[i];
        if (p->motion.moving == 1) {
            vec3_set_xz(&p->body.previous_location, p->body.location.x, p->body.location.z);

            if (p->motion.running == 1 && p->motion.following_target == 1) {
                const float tdx = p->body.target_location.x - p->body.location.x;
                const float tdz = p->body.target_location.z - p->body.location.z;
                const float tnorm = vec3_distance_xz(&p->body.target_location, &p->body.location);
                if (tnorm >= EPSILON) {
                    player_accelerate_toward(
                        &p->body.velocity, tdx / tnorm, tdz / tnorm, player_run_speed(p), RUN_ACCEL_PER_TICK
                    );
                    player_face_running_motion(&p->body, tdx, tdz);
                }
            }

            vec3_add_xz(&p->body.location, p->body.velocity.x, p->body.velocity.z);
            if (player_is_fielding(match, i) &&
                physics_constrain_fielder_to_arena(
                    &field_positions->arena, &p->body.location, &p->body.velocity, FENCE_OFFSET
                )) {
                match->ball.needs_move_update = 1;
            }

            if (p->motion.following_target == 1) {
                const float dx = p->body.location.x - p->body.target_location.x;
                const float dz = p->body.location.z - p->body.target_location.z;
                if (vec3_is_small_enough_circle_xz(dx, dz, TARGET_ACHIEVED_THRESHOLD) == 1) {
                    if (handle_target_arrival(match, field_positions, i, &activeBatterIndex)) continue;
                }
            }
        }
        if (p->motion.sync_previous_location == 1) {
            vec3_set_xz(&p->body.previous_location, p->body.location.x, p->body.location.z);
            p->motion.sync_previous_location = 0;
        }
    }
}

void base_runner_movements_on_base_arrivals(MatchSession* match)
{
    if (match->events.player_arrived_at_base != 1) return;

    const int begin = team_player_begin(match->batting_team);
    const int end = team_player_end(match->batting_team);
    for (int i = begin; i < end; i++) {
        if (match->players[i].batting.presence.base_id != BASE_NONE && match->players[i].path.arrived_at_base == 1) {
            // Consume each per-player arrival latch within SIMULATE; the aggregate frame event
            // remains raised for ADJUDICATE and is cleared by clear_frame_events.
            // (PLAYER_STATE_ADVANCING_FREELY -> PLAYER_STATE_ON_BASE already happened on arrival
            // inside player_location_orientation_and_targets.)
            match->players[i].path.arrived_at_base = 0;
        }
    }
}
