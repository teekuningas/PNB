#include "input_profile.h"

static InputDeviceKind sanitize_device(InputDeviceKind device)
{
    if (device != INPUT_DEVICE_KEYBOARD && device != INPUT_DEVICE_TOUCH && device != INPUT_DEVICE_GAMEPAD) {
        return INPUT_DEVICE_KEYBOARD;
    }
    return device;
}

void input_profile_set_defaults(InputProfile* profile)
{
    if (!profile) return;
    profile->available_human_pads = HUMAN_PAD_COUNT;
    profile->touch_overlay_active = false;
    for (int i = 0; i < HUMAN_PAD_COUNT; i++) {
        profile->pad_device[i] = INPUT_DEVICE_KEYBOARD;
    }
}

void input_profile_set_pad_device(InputProfile* profile, int pad_index, InputDeviceKind device)
{
    if (!profile || pad_index < 0 || pad_index >= HUMAN_PAD_COUNT) return;
    profile->pad_device[pad_index] = sanitize_device(device);
}
