/*
    body_step.c — every body takes its step, part of SIMULATE (the bodies' counterpart to ball_flight.c).

    Location and orientation from velocity, runners along their paths, and a runner's arrival at a base,
    which is where the frame's player_arrived_at_base event is born — detected inside the step that makes
    it, then answered at once by the runners' own movement on arrival.
*/

#include "body_step.h"
#include <math.h>
#include "collision.h"
#include "field.h"
#include "field_layout.h"
#include "fielding.h"
#include "world.h"
#include "player_motion.h"
#include "runner_paths.h"
#include "running.h"
#include "actions/batting_system.h"
#include "vector_math.h"
#include "base_logic.h"
#include "rules_pure/player_utils.h"

// A man who goes somewhere looks where he goes, and one who stands watches the ball. Two take a few steps without
// taking their eyes off it: a runner leading off his base, and the lukkari making room on his own.
static bool watches_the_ball(const MatchSession* match, const FieldPositions* field_positions, int i)
{
    const PlayerInfo* player = &match->players[i];
    if (!player->motion.moving) return true;
    if (player->motion.running) return false;
    if (player_is_batting(match, i)) {
        return player->batting.presence.state == PLAYER_STATE_LEADING ||
               (player->batting.presence.state == PLAYER_STATE_ON_BASE && player->path.lead_metres > 0.0f);
    }
    return i == match->fielding_posts.baseman[BASE_HOME] && fielder_guards_base(match, field_positions, i, BASE_HOME);
}

static void turn_to_the_ball(MatchSession* match, const FieldPositions* field_positions, int activeBatterIndex)
{
    for (int i = 0; i < TOTAL_PLAYERS; i++) {
        if (match->ball.moving != 1 && match->players[i].motion.moving != 1) continue;
        if (i == match->ball.holder || i == activeBatterIndex) continue;
        if (watches_the_ball(match, field_positions, i)) {
            set_orientation(&match->players[i].body, &match->ball.location);
        }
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

// Whether his way ends here or only turns: a man at the end of it is stopped, one at a corner sent on.
static void settle_arrival(MatchSession* match, const FieldPositions* field_positions, int i)
{
    PlayerInfo* p = &match->players[i];
    int needToStop = 1;
    if (player_is_batting(match, i)) {
        const PlayerUnitState st = p->batting.presence.state;
        if (st == PLAYER_STATE_OUT || st == PLAYER_STATE_SCORED ||
            (st == PLAYER_STATE_WOUNDED && p->motion.running == 0)) {
            handle_exiting_batter_arrival(match, field_positions, i);
            return;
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
}

static void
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
    const bool takes_his_stance = i == *activeBatterIndex && p->path.going_forward == 0;
    settle_arrival(match, field_positions, i);
    if (p->motion.moving) return; // he is seen to walk or run on
    if (takes_his_stance) {
        prepare_batter(match);
    } else {
        record_player_activity(&p->events, PLAYER_ACTIVITY_TARGET_REACHED, false);
    }
}

// A running man gains speed toward the point he runs to.
static void gain_speed(PlayerInfo* player)
{
    PlayerBody* body = &player->body;
    const float dx = body->target_location.x - body->location.x;
    const float dz = body->target_location.z - body->location.z;
    const float way = fmaxf(hypotf(dx, dz), EPSILON);
    const float speed = running_speed_next(hypotf(body->velocity.x, body->velocity.z), player_run_speed(player));
    vec3_set_xz(&body->velocity, dx * speed / way, dz * speed / way);
}

static void stop_at_base(MatchSession* match, int i, bool takes_his_stance)
{
    PlayerInfo* p = &match->players[i];
    vec3_set_xz(&p->body.velocity, 0.0f, 0.0f);
    stop_target_looking_player(&p->motion);
    set_orientation(&p->body, &match->ball.location);
    if (takes_his_stance) {
        prepare_batter(match);
    } else {
        record_player_activity(&p->events, PLAYER_ACTIVITY_TARGET_REACHED, false);
    }
}

// §14: a runner arrives at or returns to a base the exact tick he touches it, decoupled from the
// smooth walk that settles his body onto the interior stop point (*_base_run / ready spot).
// Returns true if a §14 touch transition occurred this tick.
static bool
handle_runner_base_touch(MatchSession* match, const FieldPositions* field_positions, int i, int* activeBatterIndex)
{
    PlayerInfo* p = &match->players[i];
    if (!player_is_batting(match, i)) return false;

    const PlayerUnitState st = p->batting.presence.state;
    const BaseID base = p->batting.presence.base_id;
    const float x = p->body.location.x;
    const float z = p->body.location.z;

    // §14: moving out to or back from a lead transitions ON_BASE <-> LEADING at the exact base rim.
    if ((st == PLAYER_STATE_ON_BASE || st == PLAYER_STATE_LEADING) && (base == BASE_FIRST || base == BASE_SECOND)) {
        const bool touching = runner_touches_base(field_positions, base, x, z);
        if (p->path.lead_metres > 0.0f && !touching) {
            p->batting.presence.state = PLAYER_STATE_LEADING;
        } else if (touching && st == PLAYER_STATE_LEADING) {
            p->batting.presence.state = PLAYER_STATE_ON_BASE;
        }
        return false;
    }

    const int is_running_bases =
        (st == PLAYER_STATE_RUNNING || st == PLAYER_STATE_ADVANCING_FREELY ||
         (st == PLAYER_STATE_WOUNDED && p->motion.running == 1));
    if (!is_running_bases) return false;

    if (p->path.going_forward == 1) {
        if (base_can_advance(base)) {
            const BaseID next = base_get_next(base);
            if (!runner_touches_base(field_positions, next, x, z)) return false;

            p->path.going_forward = 0;
            p->path.lead_metres = 0.0f;
            p->batting.presence.base_id = next;
            if (st != PLAYER_STATE_WOUNDED && st != PLAYER_STATE_OUT) {
                p->batting.presence.state = PLAYER_STATE_ON_BASE;
            }
            match->events.player_arrived_at_base = 1;
            p->path.arrived_at_base = 1;

            const Vector3D stop = field_base_run_point(field_positions, next);
            if (vec3_is_small_enough_circle_xz(x - stop.x, z - stop.z, TARGET_ACHIEVED_THRESHOLD) == 1) {
                stop_at_base(match, i, false);
            } else {
                move_to_target(match->players, i, &stop);
            }
            return true;
        }
        if (base == BASE_THIRD && p->path.waypoint == 1 && runner_touches_base(field_positions, BASE_HOME, x, z)) {
            handle_third_base_arrival(match, field_positions, i);
            return true;
        }
        return false;
    }

    // Retreating back to `base` (going_forward == 0). From 3rd past the flag (waypoint == 1),
    // the runner must return around the flag first before touching 3rd.
    if (base == BASE_THIRD && p->path.waypoint == 1) return false;
    if (!base_is_safe_haven(base) || !runner_touches_base(field_positions, base, x, z)) return false;

    const Vector3D stop = p->body.target_location;
    bool takes_his_stance = false;
    if (base == BASE_HOME && st == PLAYER_STATE_RUNNING && *activeBatterIndex == -1) {
        p->batting.presence.state = PLAYER_STATE_AT_BAT;
        *activeBatterIndex = i;
        takes_his_stance = true;
    } else if (st != PLAYER_STATE_WOUNDED && st != PLAYER_STATE_OUT && st != PLAYER_STATE_ADVANCING_FREELY &&
               st != PLAYER_STATE_AT_BAT) {
        p->batting.presence.state = PLAYER_STATE_ON_BASE;
    }

    if (vec3_is_small_enough_circle_xz(x - stop.x, z - stop.z, TARGET_ACHIEVED_THRESHOLD) == 1) {
        stop_at_base(match, i, takes_his_stance);
    } else {
        move_to_target(match->players, i, &stop);
    }
    return true;
}

void player_location_orientation_and_targets(MatchSession* match, const FieldPositions* field_positions)
{
    int activeBatterIndex = get_active_batter_index(match);
    turn_to_the_ball(match, field_positions, activeBatterIndex);

    for (int i = 0; i < TOTAL_PLAYERS; i++) {
        PlayerInfo* p = &match->players[i];
        if (p->motion.moving == 1) {
            if (p->motion.running && p->motion.following_target) gain_speed(p);
            vec3_add_xz(&p->body.location, p->body.velocity.x, p->body.velocity.z);
            if (player_is_fielding(match, i)) {
                physics_constrain_fielder_to_arena(
                    &field_positions->arena, &p->body.location, &p->body.velocity, FENCE_OFFSET
                );
            }

            if (p->motion.following_target == 1) {
                if (handle_runner_base_touch(match, field_positions, i, &activeBatterIndex)) continue;
                const float dx = p->body.location.x - p->body.target_location.x;
                const float dz = p->body.location.z - p->body.target_location.z;
                if (vec3_is_small_enough_circle_xz(dx, dz, TARGET_ACHIEVED_THRESHOLD) == 1) {
                    handle_target_arrival(match, field_positions, i, &activeBatterIndex);
                }
            }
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
