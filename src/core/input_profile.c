#include "input_profile.h"

static int clamp_human_pads(int available_pads)
{
    if (available_pads < 1) return 1;
    if (available_pads > HUMAN_PAD_COUNT) return HUMAN_PAD_COUNT;
    return available_pads;
}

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

void input_profile_configure(InputProfile* profile, int available_pads, InputDeviceKind pad0_device)
{
    if (!profile) return;
    input_profile_set_defaults(profile);
    profile->available_human_pads = clamp_human_pads(available_pads);
    profile->pad_device[0] = sanitize_device(pad0_device);
}

void input_profile_set_pad_device(InputProfile* profile, int pad_index, InputDeviceKind device)
{
    if (!profile || pad_index < 0 || pad_index >= HUMAN_PAD_COUNT) return;
    profile->pad_device[pad_index] = sanitize_device(device);
}

int input_profile_pad_available(const InputProfile* profile, int pad_index)
{
    if (!profile) return (pad_index >= 0 && pad_index < HUMAN_PAD_COUNT) ? 1 : 0;
    int available = clamp_human_pads(profile->available_human_pads);
    return (pad_index >= 0 && pad_index < available) ? 1 : 0;
}
