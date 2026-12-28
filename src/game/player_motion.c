/*
    player_motion.c — a body's movement primitives.

    They set where a body is going and how fast; SIMULATE's body step then moves it.
*/

#include "player_motion.h"
#include <math.h>
#include "field.h"
#include "rating.h"
#include "world.h"
#include "vector_math.h"

// One body, one sprint speed: 7.6 .. 9.6 m/s across speed ratings 1..5 (centred on RUN_SPEED = 8.6 m/s).
float player_run_speed(const PlayerInfo* player)
{
    return RUN_SPEED + RUN_SPEED_ATTR_STEP * rating_from_middle(player->attributes.speed);
}

void player_accelerate_toward(Vector3D* velocity, float dir_x, float dir_z, float max_speed, float accel_per_tick)
{
    const float desired_x = dir_x * max_speed;
    const float desired_z = dir_z * max_speed;
    const float dvx = desired_x - velocity->x;
    const float dvz = desired_z - velocity->z;
    const float dv = sqrtf(dvx * dvx + dvz * dvz);
    // Forward acceleration from rest stays at exact accel_per_tick; braking or cutting against current momentum
    // plants the cleats harder (up to 2.5x on a 180-degree reversal) so runners turn sharply instead of skating.
    float step_limit = accel_per_tick;
    const float v_len = sqrtf(velocity->x * velocity->x + velocity->z * velocity->z);
    if (v_len > EPSILON) {
        float align = (velocity->x * dir_x + velocity->z * dir_z) / v_len;
        if (align > 1.0f) align = 1.0f;
        if (align < -1.0f) align = -1.0f;
        const float turn_share = 0.5f * (1.0f - align);
        step_limit = accel_per_tick * (1.0f + 1.5f * turn_share);
    }
    if (dv <= step_limit || dv < EPSILON) {
        velocity->x = desired_x;
        velocity->z = desired_z;
    } else {
        const float s = step_limit / dv;
        velocity->x += dvx * s;
        velocity->z += dvz * s;
    }
}

// Above 1.5 m/s (0.03 m/tick), a running body faces along its actual velocity vector rather than snapping opposite
// momentum; from a slow start or near-stop it turns immediately toward its target.
#define RUN_FACE_VELOCITY_SPEED 0.03f

void player_face_running_motion(PlayerBody* body, float target_dx, float target_dz)
{
    const float vsq = body->velocity.x * body->velocity.x + body->velocity.z * body->velocity.z;
    if (vsq > RUN_FACE_VELOCITY_SPEED * RUN_FACE_VELOCITY_SPEED) {
        body->orientation.x = body->velocity.x;
        body->orientation.z = body->velocity.z;
    } else {
        body->orientation.x = target_dx;
        body->orientation.z = target_dz;
    }
}

/*
    Index is index of the player in the playerInfo-array. stop_movement stops a body where it stands.
    A change of controlled fielder, a catch or a throw can leave a fielder walking toward a destination
    that no longer matters, so this is commonly used to stop those.
*/
void stop_movement(PlayerInfo* playerInfo, int index)
{
    if (index != -1) {
        if (playerInfo[index].fielding.throw_recovery_ticks == 0) {
            record_player_activity(&playerInfo[index].events, PLAYER_ACTIVITY_MOVEMENT_CANCELLED, false);
        }
        playerInfo[index].motion.following_target = 0;
        playerInfo[index].motion.moving = 0;
        vec3_set_xz(&playerInfo[index].body.velocity, 0.0f, 0.0f);

        playerInfo[index].motion.sync_previous_location = 1;
    }
}
// this is for batting team players
void stop_target_looking_player(PlayerMotion* motion)
{
    motion->moving = 0;
    motion->running = 0;
    motion->following_target = 0;
    motion->sync_previous_location = 1;
}

void set_orientation(PlayerBody* body, const Vector3D* ball_location)
{
    float dx = ball_location->x - body->location.x;
    float dz = ball_location->z - body->location.z;
    body->orientation.x = dx;
    body->orientation.z = dz;
}

/*
    this function puts player with index in the argument moving to some specified
    target by walking. is used for both fielders and batting team.
*/
void move_to_target(PlayerInfo* playerInfo, int index, const Vector3D* target)
{
    if (index != -1) {
        if (playerInfo[index].fielding.throw_recovery_ticks == 0) {
            float dx;
            float dz;
            float norm;
            playerInfo[index].body.target_location.x = target->x;
            playerInfo[index].body.target_location.z = target->z;
            // following_target is important flag to avoid unnecessary
            // overhead of checking whether the player has
            // arrived to target location.
            playerInfo[index].motion.following_target = 1;
            // first find the unit vector for direction and then set player's
            // velocity to be the direction vector times the walk_speed.
            dx = playerInfo[index].body.target_location.x - playerInfo[index].body.location.x;
            dz = playerInfo[index].body.target_location.z - playerInfo[index].body.location.z;

            norm = vec3_distance_xz(&playerInfo[index].body.target_location, &playerInfo[index].body.location);

            if (norm < EPSILON) norm = 1.0f;
            vec3_set_xz(&playerInfo[index].body.velocity, dx * WALK_SPEED / norm, dz * WALK_SPEED / norm);
            // if the player for some reason was running before this, set that to 0.
            // could happen for example if baserunner gets out.
            playerInfo[index].motion.running = 0;
            // and set moving to 1 so that player's location will be updated.
            playerInfo[index].motion.moving = 1;

            record_player_activity(&playerInfo[index].events, PLAYER_ACTIVITY_WALKING_TO_TARGET, true);
        }
    }
}
void run_to_target(PlayerInfo* playerInfo, int index, const Vector3D* target)
{
    if (index == -1 || playerInfo[index].fielding.throw_recovery_ticks != 0) return;
    PlayerInfo* player = &playerInfo[index];
    // From rest he starts from nothing; turning on the run he keeps the speed he has.
    if (player->motion.moving == 0 || player->motion.running == 0) {
        vec3_set_xz(&player->body.velocity, 0.0f, 0.0f);
    }
    player->body.target_location.x = target->x;
    player->body.target_location.z = target->z;
    player->motion.following_target = 1;
    player->motion.running = 1;
    player->motion.moving = 1;
    player->body.orientation.x = target->x - player->body.location.x;
    player->body.orientation.z = target->z - player->body.location.z;
    record_player_activity(&player->events, PLAYER_ACTIVITY_RUNNING, true);
}

// Route an out or wounded batting player off the field and smoothly around the outside of kaari
// back to their own home_location without doubling back through (0, +HOME_RADIUS) or crossing the plate.
void move_player_out(PlayerInfo* playerInfo, const FieldPositions* field_positions, int index)
{
    Vector3D target;
    const Vector3D loc = playerInfo[index].body.location;
    const Vector3D home = playerInfo[index].body.home_location;
    playerInfo[index].motion.running = 0;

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
    playerInfo[index].motion.running = 0;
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
// so we have the ranked fielders-array and those are players who are somewhat important in relation
// to ball's current location and velocity. so its natural that we have those players moving to catch
// the ball.
