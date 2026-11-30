#ifndef BALL_H
#define BALL_H

#include "world.h"
#include "resource_manager.h"

int init_ball(ResourceManager* rm);
void draw_ball(const BallInfo* ballInfo, double alpha);
int clean_ball(void);

#endif /* BALL_H */
