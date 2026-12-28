#ifndef BALL_RENDERER_H
#define BALL_RENDERER_H

#include "world.h"
#include "../core/resource_manager.h"

int init_ball_renderer(ResourceManager* rm);
void draw_ball_renderer(const BallInfo* ball, double alpha, Vector3D eye);
int clean_ball_renderer(void);

#endif /* BALL_RENDERER_H */
