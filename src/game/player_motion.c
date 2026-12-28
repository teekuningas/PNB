/*
    player_motion.c — a body's movement primitives.

    They set where a body is going and how fast; SIMULATE's body step then moves it.
*/

#include "player_motion.h"
#include <math.h>
#include "field.h"
#include "world.h"
#include "vector_math.h"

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
// Route an out or wounded batting player off the field and smoothly around the outside of kaari
// back to their own home_location without doubling back through (0, +HOME_RADIUS) or crossing the plate.
void move_player_out(PlayerInfo* playerInfo, const FieldPositions* field_positions, int index)
{
    Vector3D target;
    const Vector3D loc = playerInfo[index].body.location;
    const Vector3D home = playerInfo[index].body.home_location;
    playerInfo[index].motion.running = 0;

    // Already near home (e.g. burned at the plate or just off home): curve directly around the outside of kaari.
    if (loc.z > -13.86f && fabsf(loc.x) < 20.79f) {
        const int opposite_sides = (loc.x < -1.155f && home.x > 1.155f) || (loc.x > 1.155f && home.x < -1.155f);
        if (opposite_sides) {
            playerInfo[index].path.waypoint = 1;
            target.x = field_positions->pitch_plate.x;
            target.z = field_positions->pitch_plate.z + HOME_RADIUS + 2.31f;
        } else if (loc.z < 1.7325f && (loc.x * loc.x + loc.z * loc.z) < HOME_RADIUS * HOME_RADIUS) {
            playerInfo[index].path.waypoint = 1;
            target.x = (home.x < 0.0f ? -1.0f : 1.0f) * (HOME_RADIUS + 2.079f);
            target.z = 1.7325f;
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
        target.x = field_positions->left_point.x - 4.0425f;
    } else {
        target.x = field_positions->right_point.x + 4.0425f;
    }
    target.z = (loc.z > -30.03f) ? loc.z : -30.03f;
    if (target.z > -13.86f) target.z = -13.86f;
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
        if (home.x > 1.155f && loc.x < 0.0f) {
            playerInfo[index].path.waypoint = 1;
            target.x = field_positions->pitch_plate.x;
            target.z = field_positions->pitch_plate.z + HOME_RADIUS + 2.31f;
        } else {
            playerInfo[index].path.waypoint = 2;
            target.x = home.x;
            target.z = home.z;
        }
    } else if (scored_from == BASE_THIRD) {
        if (playerInfo[index].path.waypoint >= 1) {
            playerInfo[index].path.waypoint = 1;
            target.x = field_positions->pitch_plate.x;
            target.z = field_positions->pitch_plate.z + HOME_RADIUS + 2.31f;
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
