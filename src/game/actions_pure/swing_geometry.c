#include "swing_geometry.h"

float swing_loft_off_level(float vertical, float ball_vy)
{
    return SWING_LOFT_GAIN * ball_vy * (SWING_VERTICAL_FOCAL - vertical);
}

float swing_vertical_for_loft(float off_level, float ball_vy)
{
    if (ball_vy == 0.0f) return SWING_VERTICAL_FOCAL;
    const float vertical = SWING_VERTICAL_FOCAL - off_level / (SWING_LOFT_GAIN * ball_vy);
    return (vertical < 0.0f) ? 0.0f : (vertical > 1.0f) ? 1.0f : vertical;
}

float swing_contact_half_width(float ball_vy)
{
    if (ball_vy >= 0.0f) return 0.0f;
    const float half = SWING_LOFT_LIMIT / (SWING_LOFT_GAIN * -ball_vy);
    return (half > 1.0f) ? 1.0f : half;
}

int swing_vertical_sweep_frames(int frames_to_contact)
{
    int length = frames_to_contact - SWING_LEAD_FRAMES;
    if (length > SWING_VERTICAL_SWEEP_FRAMES) length = SWING_VERTICAL_SWEEP_FRAMES;
    if (length < 1) length = 1;
    return length;
}
