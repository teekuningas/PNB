/*
    player_motion.c — a body's movement primitives.

    They set where a body is going and how fast; SIMULATE's body step then moves it.
*/

#include "player_motion.h"
#include <math.h>
#include "field.h"
#include "rating.h"
#include "running.h"
#include "world.h"
#include "vector_math.h"

float player_run_speed(const PlayerInfo* player)
{
    return RUN_SPEED + RUN_SPEED_ATTR_STEP * rating_from_middle(player->attributes.speed);
}

float player_ticks_to(const PlayerInfo* player, const Vector3D* point, float short_of)
{
    const PlayerBody* body = &player->body;
    const float dx = point->x - body->location.x;
    const float dz = point->z - body->location.z;
    const float speed = running_speed_toward(body->velocity.x, body->velocity.z, dx, dz);
    return running_ticks(speed, player_run_speed(player), hypotf(dx, dz) - short_of);
}

// Stop a body where it stands. A catch, a throw or a change of plan can leave a man on his way to a place that no
// longer matters.
void stop_movement(PlayerInfo* playerInfo, int index)
{
    if (index == -1) return;
    PlayerInfo* player = &playerInfo[index];
    if (player->fielding.throw_recovery_ticks == 0) {
        record_player_activity(&player->events, PLAYER_ACTIVITY_MOVEMENT_CANCELLED, false);
    }
    stop_target_looking_player(&player->motion);
    vec3_set_xz(&player->body.velocity, 0.0f, 0.0f);
}
void stop_target_looking_player(PlayerMotion* motion)
{
    motion->moving = 0;
    motion->running = 0;
    motion->following_target = 0;
}

void set_orientation(PlayerBody* body, const Vector3D* ball_location)
{
    float dx = ball_location->x - body->location.x;
    float dz = ball_location->z - body->location.z;
    body->orientation.x = dx;
    body->orientation.z = dz;
}

// Send a body toward `target` at `speed`. Where he is going may change on the way, as often as every tick: his step
// carries on, and only a new gait is a fresh start.
static void set_off(PlayerInfo* player, const Vector3D* target, float speed, int running, PlayerActivity gait)
{
    const float dx = target->x - player->body.location.x;
    const float dz = target->z - player->body.location.z;
    const float way = fmaxf(sqrtf(dx * dx + dz * dz), EPSILON);
    if (!player->motion.moving || player->motion.running != running) {
        record_player_activity(&player->events, gait, true);
    }
    vec3_set_xz(&player->body.target_location, target->x, target->z);
    vec3_set_xz(&player->body.velocity, dx * speed / way, dz * speed / way);
    vec3_set_xz(&player->body.orientation, dx, dz);
    player->motion = (PlayerMotion){.moving = 1, .running = running, .following_target = 1};
}

void move_to_target(PlayerInfo* playerInfo, int index, const Vector3D* target)
{
    if (index == -1 || playerInfo[index].fielding.throw_recovery_ticks != 0) return;
    set_off(&playerInfo[index], target, WALK_SPEED, 0, PLAYER_ACTIVITY_WALKING_TO_TARGET);
}

void run_to_target(PlayerInfo* playerInfo, int index, const Vector3D* target)
{
    if (index == -1 || playerInfo[index].fielding.throw_recovery_ticks != 0) return;
    PlayerInfo* player = &playerInfo[index];
    const PlayerBody* body = &player->body;
    // He keeps what speed he has that way; body_step.c lets him gain the rest.
    const float speed = running_speed_toward(
        body->velocity.x, body->velocity.z, target->x - body->location.x, target->z - body->location.z
    );
    set_off(player, target, speed, 1, PLAYER_ACTIVITY_RUNNING);
}

// Route an out or wounded batting player off the field and smoothly around the outside of kaari
// back to their own home_location without doubling back through (0, +HOME_RADIUS) or crossing the plate.
void move_player_out(PlayerInfo* playerInfo, const FieldPositions* field_positions, int index)
{
    Vector3D target;
    const Vector3D loc = playerInfo[index].body.location;
    const Vector3D home = playerInfo[index].body.home_location;

    // Already near home (e.g. burned at the plate or just off home): curve directly around the outside of kaari.
    if (loc.z > -10.0f && fabsf(loc.x) < 15.0f) {
        const int opposite_sides = (loc.x < -1.0f && home.x > 1.0f) || (loc.x > 1.0f && home.x < -1.0f);
        if (opposite_sides) {
            playerInfo[index].path.waypoint = 1;
            target.x = field_positions->pitch_plate.x;
            target.z = HOME_LINE_Z + HOME_SAFETY_RADIUS + 0.80f;
        } else if (loc.z < 1.50f && vec3_is_small_enough_circle_xz(loc.x, loc.z - HOME_LINE_Z, HOME_RADIUS)) {
            playerInfo[index].path.waypoint = 1;
            target.x = (home.x < 0.0f ? -1.0f : 1.0f) * (HOME_SAFETY_RADIUS + 0.80f);
            target.z = 1.20f;
        } else {
            playerInfo[index].path.waypoint = 2;
            target.x = home.x;
            target.z = home.z;
        }
        move_to_target(playerInfo, index, &target);
        return;
    }

    // Out in the field: step off to the nearest foul sideline, then body_step routes cleanly to kaari.
    if (loc.x < 0.0f) {
        target.x = field_positions->left_point.x - 3.0f;
    } else {
        target.x = field_positions->right_point.x + 3.0f;
    }
    target.z = (loc.z > -26.0f) ? loc.z : -26.0f;
    if (target.z > -10.0f) target.z = -10.0f;
    playerInfo[index].path.waypoint = 0;

    move_to_target(playerInfo, index, &target);
}
// Walk a scoring runner home rather than off to the sideline (move_player_out is for outs and wounds):
// already at home -> straight to their home-circle spot (or curving behind kaari if on the opposite flank,
// so they never cut across the pitching plate); scoring from 3rd -> along the 3rd-to-home path via body_step.c.
void move_scored_player_home(
    PlayerInfo* playerInfo, const FieldPositions* field_positions, int index, BaseID scored_from
)
{
    Vector3D target;
    const Vector3D loc = playerInfo[index].body.location;
    const Vector3D home = playerInfo[index].body.home_location;
    if (scored_from == BASE_HOME_SCORED || scored_from == BASE_HOME) {
        if (home.x > 1.0f && loc.x < 0.0f) {
            playerInfo[index].path.waypoint = 1;
            target.x = field_positions->pitch_plate.x;
            target.z = HOME_LINE_Z + HOME_SAFETY_RADIUS + 0.80f;
        } else {
            playerInfo[index].path.waypoint = 2;
            target.x = home.x;
            target.z = home.z;
        }
    } else if (scored_from == BASE_THIRD) {
        if (playerInfo[index].path.waypoint >= 1) {
            playerInfo[index].path.waypoint = 1;
            target.x = field_positions->pitch_plate.x;
            target.z = HOME_LINE_Z + HOME_SAFETY_RADIUS + 0.80f;
        } else {
            playerInfo[index].path.waypoint = 0;
            target.x = field_positions->run_left_point.x;
            target.z = field_positions->run_left_point.z;
        }
    } else {
        move_player_out(playerInfo, field_positions, index);
        return;
    }
    move_to_target(playerInfo, index, &target);
}
