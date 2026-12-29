#ifndef PLAYER_MOTION_H
#define PLAYER_MOTION_H

#include "field.h"
#include "world.h"

// A body's movement primitives: stop it, face it at the ball, walk it to a point, walk it off the field.
// Every mover in the engine — the actualizers, the fielders' behaviours, enforcement — moves a body
// through these.

// His top speed, in metres a tick: RUN_SPEED for the middle rating and for a fixture's player with none.
float player_run_speed(const PlayerInfo* player);
// How many ticks he needs to run to within `short_of` metres of a point, from where he is and at the speed he has.
float player_ticks_to(const PlayerInfo* player, const Vector3D* point, float short_of);

void stop_movement(PlayerInfo* playerInfo, int index);
void stop_target_looking_player(PlayerMotion* motion);
void set_orientation(PlayerBody* body, const Vector3D* ball_location);
// Walk to a point, calmly.
void move_to_target(PlayerInfo* playerInfo, int index, const Vector3D* target);
// Run to a point: runners between bases, fielders after the ball and to a base.
void run_to_target(PlayerInfo* playerInfo, int index, const Vector3D* target);
void move_player_out(PlayerInfo* playerInfo, const FieldPositions* field_positions, int index);
void move_scored_player_home(
    PlayerInfo* playerInfo, const FieldPositions* field_positions, int index, BaseID scored_from
);

#endif /* PLAYER_MOTION_H */
