#include "scene_light.h"

#include <math.h>
#include <stddef.h>

#define DEG_TO_RAD (3.14159265358979323846f / 180.0f)
#define MIN_SUN_ELEVATION_Y 0.05f

Vector3D scene_light_sun_dir(float azimuth_deg, float elevation_deg)
{
    const float az = azimuth_deg * DEG_TO_RAD;
    const float el = elevation_deg * DEG_TO_RAD;
    const float cos_el = cosf(el);
    return (Vector3D){
        .x = sinf(az) * cos_el,
        .y = sinf(el),
        .z = cosf(az) * cos_el,
    };
}

SceneLight scene_light_summer_evening(void)
{
    return (SceneLight){
        .sun_dir = scene_light_sun_dir(56.0f, 25.0f),
        .sun_color = {1.02f, 0.85f, 0.60f},
        .sky_ambient = {0.46f, 0.56f, 0.70f},
        .ground_ambient = {0.51f, 0.37f, 0.26f},
        .sky_zenith = {0.16f, 0.45f, 0.84f},
        .sky_horizon = {0.90f, 0.89f, 0.85f},
        .sun_glow = {1.00f, 0.77f, 0.42f},
        .haze_start = 52.0f,
        .haze_end = 240.0f,
        .haze_max = 0.42f,
        .shadow_color = {0.13f, 0.19f, 0.32f},
        .shadow_opacity = 0.45f,
    };
}

LightColor scene_light_eval(const SceneLight* light, Vector3D normal)
{
    if (light == NULL) {
        return (LightColor){1.0f, 1.0f, 1.0f};
    }

    float len = sqrtf(normal.x * normal.x + normal.y * normal.y + normal.z * normal.z);
    Vector3D n =
        (len > 1e-6f) ? (Vector3D){normal.x / len, normal.y / len, normal.z / len} : (Vector3D){0.0f, 1.0f, 0.0f};

    float ndotl = n.x * light->sun_dir.x + n.y * light->sun_dir.y + n.z * light->sun_dir.z;
    if (ndotl < 0.0f) {
        ndotl = 0.0f;
    }

    float hemi = n.y * 0.5f + 0.5f;
    float amb_r = light->ground_ambient.r + (light->sky_ambient.r - light->ground_ambient.r) * hemi;
    float amb_g = light->ground_ambient.g + (light->sky_ambient.g - light->ground_ambient.g) * hemi;
    float amb_b = light->ground_ambient.b + (light->sky_ambient.b - light->ground_ambient.b) * hemi;

    return (LightColor){
        .r = amb_r + light->sun_color.r * ndotl,
        .g = amb_g + light->sun_color.g * ndotl,
        .b = amb_b + light->sun_color.b * ndotl,
    };
}

Vector3D scene_light_project_shadow(const SceneLight* light, Vector3D world_pos, float plane_y)
{
    if (light == NULL) {
        return (Vector3D){world_pos.x, plane_y, world_pos.z};
    }

    float h = world_pos.y - plane_y;
    if (h <= 0.0f) {
        return (Vector3D){world_pos.x, plane_y, world_pos.z};
    }

    float sy = (light->sun_dir.y > MIN_SUN_ELEVATION_Y) ? light->sun_dir.y : MIN_SUN_ELEVATION_Y;
    float inv_sy = 1.0f / sy;
    return (Vector3D){
        .x = world_pos.x - light->sun_dir.x * inv_sy * h,
        .y = plane_y,
        .z = world_pos.z - light->sun_dir.z * inv_sy * h,
    };
}
