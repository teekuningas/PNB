#ifndef PLAYER_MOTION_H
#define PLAYER_MOTION_H

#include "field.h"
#include "world.h"

// A body's movement primitives: stop it, face it at the ball, walk it to a point, walk it off the field.
// Every mover in the engine — the actualizers, the fielders' behaviours, enforcement — moves a body
// through these.
// One body, one sprint speed: top running speed in metres/tick for any player (batting or fielding),
// scaled by attributes.speed (1..5; 0/unset yields RUN_SPEED for synthetic test fixtures).
float player_run_speed(const PlayerInfo* player);

// Step a body's XZ velocity toward (dir_x, dir_z) * max_speed by at most accel_per_tick (braking/cutting plants
// harder).
void player_accelerate_toward(Vector3D* velocity, float dir_x, float dir_z, float max_speed, float accel_per_tick);
// Face a running body along its actual velocity above 1.5 m/s so cuts never skate backwards, or toward target at start.
void player_face_running_motion(PlayerBody* body, float target_dx, float target_dz);

void stop_movement(PlayerInfo* playerInfo, int index);
void stop_target_looking_player(PlayerMotion* motion);
void set_orientation(PlayerBody* body, const Vector3D* ball_location);
// Walk to a point, calmly.
void move_to_target(PlayerInfo* playerInfo, int index, const Vector3D* target);
// Run to a point as fast as he can: runners between bases, fielders after the ball and to a base. body_step.c gives
// him his speed.
void run_to_target(PlayerInfo* playerInfo, int index, const Vector3D* target);
void move_player_out(PlayerInfo* playerInfo, const FieldPositions* field_positions, int index);
void move_scored_player_home(
    PlayerInfo* playerInfo, const FieldPositions* field_positions, int index, BaseID scored_from
);

#endif /* PLAYER_MOTION_H */
