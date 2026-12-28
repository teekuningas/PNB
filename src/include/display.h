#ifndef DISPLAY_H
#define DISPLAY_H

// The screen's own constants: the size a screen is designed at, the perspective, the light.
// Client-side only — nothing in the engine may need them, and nothing headless reads them.

#define PERSPECTIVE_ASPECT_RATIO (16.0f / 9.0f)
// The vertical field of view at PERSPECTIVE_ASPECT_RATIO and wider; a narrower view opens it to keep the same breadth,
// up to the widest that does not bend the field.
#define PERSPECTIVE_FOV_Y_DEGREES 45.0f
#define PERSPECTIVE_WIDEST_FOV_Y_DEGREES 60.0f
#define VIRTUAL_WIDTH 1920
#define VIRTUAL_HEIGHT 1080

#define SHADOW_HEIGHT 0.01386f

#endif /* DISPLAY_H */
