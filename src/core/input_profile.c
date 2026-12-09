#include "input_profile.h"

#include <stdio.h>

static InputProfile active_profile;
static int active_initialized = 0;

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

static int sanitize_kb_slot(int kb_slot, int fallback)
{
    if (kb_slot >= 0 && kb_slot < HUMAN_PAD_COUNT) return kb_slot;
    return (fallback >= 0 && fallback < HUMAN_PAD_COUNT) ? fallback : 0;
}

void input_profile_set_defaults(InputProfile* profile)
{
    if (!profile) return;
    profile->available_human_pads = HUMAN_PAD_COUNT;
    for (int i = 0; i < HUMAN_PAD_COUNT; i++) {
        profile->pad_device[i] = INPUT_DEVICE_KEYBOARD;
        profile->pad_kb_slot[i] = i;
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

void input_profile_set_pad_kb_slot(InputProfile* profile, int pad_index, int kb_slot)
{
    if (!profile || pad_index < 0 || pad_index >= HUMAN_PAD_COUNT) return;
    profile->pad_kb_slot[pad_index] = sanitize_kb_slot(kb_slot, pad_index);
}

int input_profile_pad_available(const InputProfile* profile, int pad_index)
{
    if (!profile) return (pad_index >= 0 && pad_index < HUMAN_PAD_COUNT) ? 1 : 0;
    int available = clamp_human_pads(profile->available_human_pads);
    return (pad_index >= 0 && pad_index < available) ? 1 : 0;
}

static const char* touch_role_label(InputControlRole role, Language lang)
{
    const int is_en = (lang == LANG_EN);
    switch (role) {
    case INPUT_CONTROL_UP:
        return is_en ? "Up" : "Ylös";
    case INPUT_CONTROL_DOWN:
        return is_en ? "Down" : "Alas";
    case INPUT_CONTROL_LEFT:
        return is_en ? "Left" : "Vasen";
    case INPUT_CONTROL_RIGHT:
        return is_en ? "Right" : "Oikea";
    case INPUT_CONTROL_ACTION:
        return "A";
    case INPUT_CONTROL_SECOND_ACTION:
        return "B";
    case INPUT_CONTROL_STRAFE_LEFT:
        return "<";
    case INPUT_CONTROL_STRAFE_RIGHT:
        return ">";
    case INPUT_CONTROL_PAUSE:
        return is_en ? "Pause" : "Tauko";
    }
    return "-";
}

static const char* gamepad_role_label(InputControlRole role, Language lang)
{
    const int is_en = (lang == LANG_EN);
    switch (role) {
    case INPUT_CONTROL_UP:
        return is_en ? "Up" : "Ylös";
    case INPUT_CONTROL_DOWN:
        return is_en ? "Down" : "Alas";
    case INPUT_CONTROL_LEFT:
        return is_en ? "Left" : "Vasen";
    case INPUT_CONTROL_RIGHT:
        return is_en ? "Right" : "Oikea";
    case INPUT_CONTROL_ACTION:
        return "A";
    case INPUT_CONTROL_SECOND_ACTION:
        return "B";
    case INPUT_CONTROL_STRAFE_LEFT:
        return "LB";
    case INPUT_CONTROL_STRAFE_RIGHT:
        return "RB";
    case INPUT_CONTROL_PAUSE:
        return "Start";
    }
    return "-";
}

static PhysicalKey keyboard_key_for_role(const KeyBindings* bindings, int pad_index, InputControlRole role)
{
    const PadBindings* pad = &bindings->pads[pad_index];
    switch (role) {
    case INPUT_CONTROL_UP:
        return pad->up;
    case INPUT_CONTROL_DOWN:
        return pad->down;
    case INPUT_CONTROL_LEFT:
        return pad->left;
    case INPUT_CONTROL_RIGHT:
        return pad->right;
    case INPUT_CONTROL_ACTION:
        return pad->action;
    case INPUT_CONTROL_SECOND_ACTION:
        return pad->second_action;
    case INPUT_CONTROL_STRAFE_LEFT:
        return pad->strafe_left;
    case INPUT_CONTROL_STRAFE_RIGHT:
        return pad->strafe_right;
    case INPUT_CONTROL_PAUSE:
        return bindings->pause;
    }
    return PHYS_KEY_NONE;
}

const char* input_profile_control_label(
    const InputProfile* profile, const KeyBindings* bindings, int pad_index, InputControlRole role, Language lang
)
{
    if (pad_index < 0 || pad_index >= HUMAN_PAD_COUNT) pad_index = 0;
    const InputDeviceKind device = profile ? sanitize_device(profile->pad_device[pad_index]) : INPUT_DEVICE_KEYBOARD;

    if (device == INPUT_DEVICE_TOUCH) {
        return touch_role_label(role, lang);
    }
    if (device == INPUT_DEVICE_GAMEPAD) {
        return gamepad_role_label(role, lang);
    }

    const KeyBindings* active = bindings ? bindings : key_config_get_active();
    const int kb_slot = profile ? sanitize_kb_slot(profile->pad_kb_slot[pad_index], pad_index) : pad_index;
    return key_config_key_label(keyboard_key_for_role(active, kb_slot, role), lang);
}

void input_profile_format_directions(
    const InputProfile* profile, const KeyBindings* bindings, int pad_index, Language lang, int compact, char* out,
    size_t out_size
)
{
    if (!out || out_size == 0) return;
    if (pad_index < 0 || pad_index >= HUMAN_PAD_COUNT) pad_index = 0;

    const InputDeviceKind device = profile ? sanitize_device(profile->pad_device[pad_index]) : INPUT_DEVICE_KEYBOARD;
    if (device == INPUT_DEVICE_TOUCH) {
        const char* label;
        if (lang == LANG_EN) {
            label = "D-pad";
        } else {
            label = compact ? "Ohjain" : "Ristiohjain";
        }
        snprintf(out, out_size, "%s", label);
        return;
    }
    if (device == INPUT_DEVICE_GAMEPAD) {
        const char* label;
        if (lang == LANG_EN) {
            label = compact ? "D-pad / Stick" : "D-pad / Left Stick";
        } else {
            label = compact ? "Ohjain / Sauva" : "Ristiohjain / vasen sauva";
        }
        snprintf(out, out_size, "%s", label);
        return;
    }

    const KeyBindings* active = bindings ? bindings : key_config_get_active();
    const int kb_slot = profile ? sanitize_kb_slot(profile->pad_kb_slot[pad_index], pad_index) : pad_index;
    key_config_format_directions(&active->pads[kb_slot], lang, compact, out, out_size);
}

const InputProfile* input_profile_get_active(void)
{
    if (!active_initialized) {
        input_profile_set_defaults(&active_profile);
        active_initialized = 1;
    }
    return &active_profile;
}

void input_profile_set_active(const InputProfile* profile)
{
    if (!profile) {
        input_profile_set_defaults(&active_profile);
        active_initialized = 1;
        return;
    }
    active_profile.available_human_pads = clamp_human_pads(profile->available_human_pads);
    for (int i = 0; i < HUMAN_PAD_COUNT; i++) {
        active_profile.pad_device[i] = sanitize_device(profile->pad_device[i]);
        active_profile.pad_kb_slot[i] = sanitize_kb_slot(profile->pad_kb_slot[i], i);
    }
    active_initialized = 1;
}
