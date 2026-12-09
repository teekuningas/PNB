#include "gamepad.h"

#include <math.h>

// tan(22.5 deg) — splits the unit circle into eight equal 45-degree sectors for smooth 8-way fielding.
#define GAMEPAD_DIAG_RATIO 0.41421356f

static void
sample_single_gamepad(const GamepadSnapshot* gp, int cardinal_only, unsigned char pad_down[KEY_COUNT], int* out_active)
{
    int active = 0;
    const unsigned int b = gp->buttons;

    const int primary_down = ((b & (GAMEPAD_BTN_SOUTH | GAMEPAD_BTN_WEST)) != 0u);
    if (primary_down) {
        pad_down[KEY_2] = 1;
        active = 1;
    }
    if ((b & (GAMEPAD_BTN_EAST | GAMEPAD_BTN_NORTH)) != 0u) {
        pad_down[KEY_1] = 1;
        active = 1;
    }
    if ((b & GAMEPAD_BTN_LB) != 0u || gp->right_x <= -GAMEPAD_RIGHT_STICK_DEADZONE) {
        pad_down[KEY_MINUS] = 1;
        active = 1;
    }
    if ((b & GAMEPAD_BTN_RB) != 0u || gp->right_x >= GAMEPAD_RIGHT_STICK_DEADZONE) {
        pad_down[KEY_PLUS] = 1;
        active = 1;
    }
    if ((b & (GAMEPAD_BTN_START | GAMEPAD_BTN_BACK)) != 0u) {
        pad_down[KEY_HOME] = 1;
        active = 1;
    }

    // D-pad gives crisp digital directions; cardinal snap while throwing resolves simultaneous axes cleanly.
    const int dpad_up = (b & GAMEPAD_BTN_DPAD_UP) != 0u;
    const int dpad_down = (b & GAMEPAD_BTN_DPAD_DOWN) != 0u;
    const int dpad_left = (b & GAMEPAD_BTN_DPAD_LEFT) != 0u;
    const int dpad_right = (b & GAMEPAD_BTN_DPAD_RIGHT) != 0u;
    if (dpad_up || dpad_down || dpad_left || dpad_right) {
        if (dpad_up && !dpad_down) pad_down[KEY_UP] = 1;
        if (dpad_down && !dpad_up) pad_down[KEY_DOWN] = 1;
        if (dpad_left && !dpad_right) pad_down[KEY_LEFT] = 1;
        if (dpad_right && !dpad_left) pad_down[KEY_RIGHT] = 1;
        active = 1;
    }

    // Left analog stick with radial deadzone and contextual 4-way vs 8-way sector snapping.
    const float lx = gp->left_x;
    const float ly = gp->left_y;
    const float mag_sq = lx * lx + ly * ly;
    if (mag_sq >= GAMEPAD_STICK_DEADZONE * GAMEPAD_STICK_DEADZONE) {
        const float ax = fabsf(lx);
        const float ay = fabsf(ly);
        const int strict_cardinal = cardinal_only || primary_down;
        if (strict_cardinal) {
            if (ax >= ay) {
                pad_down[(lx >= 0.0f) ? KEY_RIGHT : KEY_LEFT] = 1;
            } else {
                pad_down[(ly >= 0.0f) ? KEY_DOWN : KEY_UP] = 1;
            }
        } else {
            if (ax >= ay * GAMEPAD_DIAG_RATIO) {
                pad_down[(lx >= 0.0f) ? KEY_RIGHT : KEY_LEFT] = 1;
            }
            if (ay >= ax * GAMEPAD_DIAG_RATIO) {
                pad_down[(ly >= 0.0f) ? KEY_DOWN : KEY_UP] = 1;
            }
        }
        active = 1;
    }

    if (out_active) {
        *out_active = active;
    }
}

int gamepad_sample_pads(
    const GamepadSnapshot* slots, int slot_count, const int pad_cardinal[HUMAN_PAD_COUNT],
    unsigned char logical_down[HUMAN_PAD_COUNT][KEY_COUNT], int out_pad_active[HUMAN_PAD_COUNT]
)
{
    if (out_pad_active) {
        for (int p = 0; p < HUMAN_PAD_COUNT; p++) {
            out_pad_active[p] = 0;
        }
    }
    if (!slots || slot_count <= 0 || !logical_down) {
        return 0;
    }

    int connected_count = 0;
    int assigned_pad = 0;
    for (int i = 0; i < slot_count; i++) {
        if (!slots[i].connected) continue;
        connected_count++;
        if (assigned_pad < HUMAN_PAD_COUNT) {
            int active = 0;
            int cardinal_only = pad_cardinal ? pad_cardinal[assigned_pad] : 1;
            sample_single_gamepad(&slots[i], cardinal_only, logical_down[assigned_pad], &active);
            if (out_pad_active) {
                out_pad_active[assigned_pad] = active;
            }
            assigned_pad++;
        }
    }
    return connected_count;
}
