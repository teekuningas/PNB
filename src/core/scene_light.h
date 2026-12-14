#ifndef SCENE_LIGHT_H
#define SCENE_LIGHT_H

// Single source of outdoor lighting for a 3D scene: sun direction and colour, hemisphere ambient
// (cool sky above, warm ground bounce below), sky dome palette, horizon haze, and planar shadows.
// Pure and GL-free so it can be unit-tested, shared with static scenery baking, and animated as
// one struct for time of day or weather.

#include "foundation.h"

typedef struct {
    float r;
    float g;
    float b;
} LightColor;

typedef struct {
    Vector3D sun_dir; // unit vector pointing from the world toward the sun (y > 0)
    LightColor sun_color; // direct sunlight colour and intensity
    LightColor sky_ambient; // upper-hemisphere (+Y) sky fill
    LightColor ground_ambient; // lower-hemisphere (-Y) ground bounce
    LightColor sky_zenith; // sky dome colour overhead
    LightColor sky_horizon; // sky dome colour at the horizon (also base haze colour)
    LightColor sun_glow; // warm atmospheric scatter around the sun
    float haze_start; // world distance where horizon haze begins
    float haze_end; // world distance where haze reaches haze_max
    float haze_max; // maximum haze blend [0, 1]
    LightColor shadow_color; // planar shadow tint
    float shadow_opacity; // planar shadow opacity at zero distance [0, 1]
} SceneLight;

// Unit sun direction from azimuth (degrees from +Z toward +X) and elevation (degrees above horizon).
Vector3D scene_light_sun_dir(float azimuth_deg, float elevation_deg);

// The 1.6 default: a Finnish summer evening — low warm sun behind and to the right of the batting
// view, clear Nordic blue sky, sunlit warm horizon haze, and cool-tinted long shadows.
SceneLight scene_light_summer_evening(void);

// Evaluate the directional + hemisphere lighting equation for a world-space surface normal.
// Matches the 3D shader so baked static scenery and dynamic meshes agree under one light.
LightColor scene_light_eval(const SceneLight* light, Vector3D normal);

// Project a world-space point onto y = plane_y along the sun direction. Points at or below plane_y
// keep their XZ so vertices touching the ground never slide backward toward the sun.
Vector3D scene_light_project_shadow(const SceneLight* light, Vector3D world_pos, float plane_y);

#endif /* SCENE_LIGHT_H */
