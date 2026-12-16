/*
    ball_flight.c — the ball's own motion, part of SIMULATE.

    A loose ball flies: velocity, the fence, gravity, and its contact with the ground, which is where the
    frame's ball_hit_ground event is born — detected inside the integration step that produces it, because
    a bounce changes the velocity the next step reads. A held ball is carried by its holder. And every
    actualizer that launches the ball (a pitch, a hit, a throw, a drop) does it through its typed launch
    helper here, setting the complete flight state in one place.
*/

#include "ball_flight.h"
#include "field.h"
#include "field_layout.h"
#include "world.h"
#include "fielder_behaviours.h"
#include "ball_physics.h"
#include "collision.h"
#include "vector_math.h"

#define BALL_ON_GROUND_SLOW_FACTOR 0.98f
#define BALL_SLOW_FACTOR_X 0.8f
#define BALL_SLOW_FACTOR_Z 0.8f
#define BALL_SLOW_FACTOR_Y 0.55f
#define BALL_BOUNCE_THRESHOLD 0.02f

void update_ball_status(MatchSession* match, const ArenaGeometry* arena)
{
    if (match->ball.sync_previous_location == 1) {
        vec3_set_from_vector(&(match->ball.previous_location), &(match->ball.location));
        match->ball.sync_previous_location = 0;
    }
    // check first if ball's moving flag is 1, so that no overhead of doing updates on nothing.
    if (match->ball.moving == 1) {
        // update previous_location and location.
        vec3_set_from_vector(&(match->ball.previous_location), &(match->ball.location));
        physics_apply_velocity(&(match->ball.location), &(match->ball.velocity));
        if (match->ball.holder == -1) {
            const float ball_radius = BALL_SIZE / 2.0f;
            int resting_on_obstacle = 0;

            // Interior arena perimeter: keep bounced/thrown/pitched/dropped live balls strictly inside so every
            // live play stays reachable; let an unbounced batted fly ball above fence height clear the perimeter
            // with a simultaneous laiton. A dead batted ball (a foul being walked back from) is out of play and
            // flies wherever its flight takes it, so a bounced foul sails over the boards instead of ricocheting.
            if (match->ball.left_arena == 0) {
                const int live_fly = (match->ball.batted_in_flight == 1 && match->ball.flight_has_hit_ground == 0);
                const int dead_batted = (match->ball.batted_in_flight == 1 && match->return_play.kind != RETURN_NONE);
                const int can_clear_fence = live_fly || dead_batted;
                ArenaBallBoundaryResult boundary = physics_resolve_arena_ball(
                    arena, match->ball.previous_location, &(match->ball.location), &(match->ball.velocity), ball_radius,
                    BALL_SLOW_FACTOR_Y, can_clear_fence
                );
                if (boundary == ARENA_BALL_BOUNCED_WALL) {
                    // if ball hit a wall, refresh fielder targets because the prediction is now wrong
                    match->events.ball_bounced_wall = 1;
                    request_chase_replan(match, CHASE_REPLAN);
                } else if (boundary == ARENA_BALL_LEFT_ARENA) {
                    match->ball.left_arena = 1;
                    match->events.ball_left_arena = 1;
                }
            }

            // Once clear of the perimeter, bounce off coarse outer stand/roof/scoreboard boxes.
            if (match->ball.left_arena == 1) {
                ArenaObstacleResult obs = physics_resolve_arena_obstacles(
                    arena, match->ball.previous_location, &(match->ball.location), &(match->ball.velocity), ball_radius,
                    BALL_SLOW_FACTOR_Y, BALL_SLOW_FACTOR_X, BALL_SLOW_FACTOR_Y, BALL_BOUNCE_THRESHOLD,
                    BALL_ON_GROUND_SLOW_FACTOR
                );
                if (obs == ARENA_OBSTACLE_BOUNCED) {
                    match->events.ball_bounced_wall = 1;
                }
                if (obs == ARENA_OBSTACLE_STOPPED) {
                    match->ball.moving = 0;
                    match->ball.sync_previous_location = 1;
                    vec3_set_xyz(&(match->ball.velocity), 0.0f, 0.0f, 0.0f);
                    return;
                }
                if (obs == ARENA_OBSTACLE_RESTING) {
                    resting_on_obstacle = 1;
                }
            }

            if (match->ball.on_ground == 0) {
                // if ball is not on the ground or resting on a stand surface, let gravity act.
                if (!resting_on_obstacle) {
                    physics_apply_gravity(&(match->ball.velocity), 1.0f);
                }
                // if ball now comes close to the ground
                if (physics_check_ground_collision(match->ball.location.y, ball_radius)) {
                    // Over-the-fence ball splashing into the scenic lake vanishes cleanly.
                    if (match->ball.left_arena == 1 &&
                        arena_point_in_lake(arena, match->ball.location.x, match->ball.location.z, 0.0f)) {
                        match->ball.location.y = ball_radius;
                        match->ball.visible = 0;
                        match->ball.moving = 0;
                        match->ball.on_ground = 1;
                        match->ball.flight_has_hit_ground = 1;
                        match->ball.sync_previous_location = 1;
                        vec3_set_xyz(&(match->ball.velocity), 0.0f, 0.0f, 0.0f);
                        match->events.ball_splashed_lake = 1;
                        return;
                    }
                    // it could be its first time
                    if (match->ball.flight_has_hit_ground ==
                        0) { // to avoid situation where it feels like player changing key doesnt work
                        // because if this wasnt here, rankedindicesarrayindex would be always initialized to 0 with
                        // every change.
                        match->ball.flight_has_hit_ground = 1;
                        match->events.ball_hit_ground = 1;
                        // §30: only a deliberately dropped ball (tactical drop) may cancel an active
                        // koppi wounding evaluation on ground contact — never a bounced throw.
                        if (match->ball.dropped_in_flight == 1) {
                            match->ball.hit_ground_to_unwound = 1;
                        }
                    }
                    // Strike/Ball counting logic moved to Referee_Update (referee.c)
                    // Pitch state reset moved to consolidation (game_consolidation.c)

                    // if ball has enough y-velocity it will bounce
                    if (match->ball.velocity.y < -BALL_BOUNCE_THRESHOLD) {
                        match->events.ball_bounced_ground = 1;
                        if (match->ball.left_arena == 0) {
                            // so try to update ranks of fielders
                            request_chase_replan(match, CHASE_REPLAN);
                        }
                        // change the direction of y-velocity
                        match->ball.velocity.y = -match->ball.velocity.y;
                        vec3_set_xyz(
                            &(match->ball.velocity), BALL_SLOW_FACTOR_X * match->ball.velocity.x,
                            BALL_SLOW_FACTOR_Y * match->ball.velocity.y, BALL_SLOW_FACTOR_Z * match->ball.velocity.z
                        );

                    }
                    // if instead we dont have enough y-velocity to bounce, we just set velocity to 0, location to
                    // ground and change ranked indices for the last time.
                    else if (match->ball.velocity.y < 0) {
                        match->ball.on_ground = 1;
                        if (match->ball.left_arena == 0) {
                            request_chase_replan(match, CHASE_REPLAN);
                        }
                        match->ball.location.y = ball_radius;
                        match->ball.velocity.y = 0.0f;
                    }
                }

            } else {
                // An over-the-fence ball rolling onto the lake shoreline splashes and vanishes.
                if (match->ball.left_arena == 1 &&
                    arena_point_in_lake(arena, match->ball.location.x, match->ball.location.z, 0.0f)) {
                    match->ball.visible = 0;
                    match->ball.moving = 0;
                    match->ball.sync_previous_location = 1;
                    vec3_set_xyz(&(match->ball.velocity), 0.0f, 0.0f, 0.0f);
                    match->events.ball_splashed_lake = 1;
                    return;
                }
                // if we are rolling on the ground already, slow down the velocity a bit and stop ball if x and z
                // -velocities are small enough
                vec3_set_xz(
                    &(match->ball.velocity), BALL_ON_GROUND_SLOW_FACTOR * match->ball.velocity.x,
                    BALL_ON_GROUND_SLOW_FACTOR * match->ball.velocity.z
                );
                if (vec3_is_small_enough_circle_xz_v(&(match->ball.velocity), 0.01f)) {
                    match->ball.moving = 0;
                    match->ball.sync_previous_location = 1;
                    vec3_set_xyz(&(match->ball.velocity), 0.0f, 0.0f, 0.0f);
                }
            }
        }
    }
}

void update_ball_to_player(MatchSession* match)
{
    if (match->ball.holder != -1) {
        // if someone has ball and that someone is moving and ball movement needs updating, give it same v as the player
        // has
        if (match->players[match->ball.holder].motion.moving == 1) {
            if (match->ball.needs_move_update == 1) {
                match->ball.moving = 1;
                match->ball.needs_move_update = 0;
                vec3_set_xyz(
                    &(match->ball.velocity), match->players[match->ball.holder].body.velocity.x, 0.0f,
                    match->players[match->ball.holder].body.velocity.z
                );
            }
        }
        // if someone has ball and that someone doesn't move but ball still moves, stop the ball
        else {
            if (match->ball.moving == 1) {
                match->ball.moving = 0;
                match->ball.sync_previous_location = 1;
                vec3_set_xyz(&(match->ball.velocity), 0.0f, 0.0f, 0.0f);
            }
        }
    }
}

static void set_ball_in_motion(BallInfo* ball, Vector3D velocity)
{
    ball->visible = 1;
    ball->moving = 1;
    ball->flight_has_hit_ground = 0;
    ball->on_ground = 0;
    ball->holder = -1;
    vec3_set_xyz(&(ball->velocity), velocity.x, velocity.y, velocity.z);
}

void launch_pitched_ball(BallInfo* ball, Vector3D velocity, int pitcher)
{
    set_ball_in_motion(ball, velocity);
    ball->hit_ground_to_unwound = 0;
    ball->pitch_in_flight = 1;
    ball->thrown_to = BASE_NONE;
    ball->dropped_in_flight = 0;
    ball->batted_in_flight = 0;
    ball->left_arena = 0;
    ball->released_by = pitcher;
    ball->catch_delay_ticks = 0;
}

void launch_batted_ball(BallInfo* ball, Vector3D velocity, int catch_delay_ticks)
{
    set_ball_in_motion(ball, velocity);
    ball->hit_ground_to_unwound = 0;
    ball->pitch_in_flight = 0;
    ball->thrown_to = BASE_NONE;
    ball->dropped_in_flight = 0;
    ball->batted_in_flight = 1;
    ball->left_arena = 0;
    ball->released_by = -1;
    ball->catch_delay_ticks = catch_delay_ticks;
}

void launch_thrown_ball(BallInfo* ball, Vector3D velocity, int thrower, BaseID target)
{
    set_ball_in_motion(ball, velocity);
    ball->pitch_in_flight = 0;
    ball->thrown_to = target;
    ball->dropped_in_flight = 0;
    ball->batted_in_flight = 0;
    ball->left_arena = 0;
    ball->released_by = thrower;
    ball->catch_delay_ticks = 0;
}

void launch_dropped_ball(BallInfo* ball, Vector3D velocity, int dropper)
{
    set_ball_in_motion(ball, velocity);
    ball->pitch_in_flight = 0;
    ball->thrown_to = BASE_NONE;
    ball->dropped_in_flight = 1;
    ball->batted_in_flight = 0;
    ball->left_arena = 0;
    ball->released_by = dropper;
    ball->catch_delay_ticks = 0;
}
