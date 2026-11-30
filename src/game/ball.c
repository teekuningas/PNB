#include "ball.h"
#ifndef NO_RENDER
#include "../renderer/ball_renderer.h"
#endif

int init_ball(ResourceManager* rm)
{
#ifndef NO_RENDER
    if (init_ball_renderer(rm) != 0) return -1;
#else
    (void)rm;
#endif
    return 0;
}

void draw_ball(const BallInfo* ballInfo, double alpha)
{
#ifndef NO_RENDER
    draw_ball_renderer(ballInfo, alpha);
#else
    (void)ballInfo;
    (void)alpha;
#endif
}

int clean_ball(void)
{
#ifndef NO_RENDER
    return clean_ball_renderer();
#else
    return 0;
#endif
}
