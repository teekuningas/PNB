#ifndef BALL_H
#define BALL_H

#include "world.h"
#include "resource_manager.h"

int init_ball(ResourceManager* rm);
// `eye` is where the picture is taken from: the ball is drawn no smaller than the eye can follow from there.
void draw_ball(const BallInfo* ball, double alpha, Vector3D eye);
int clean_ball(void);

#endif /* BALL_H */
