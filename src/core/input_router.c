#include "input_router.h"

#include <stdio.h>
#include <string.h>
#include "input.h"

int input_source_is_valid(InputSource src)
{
    return (src >= INPUT_SRC_KEYBOARD_1 && src < INPUT_SRC_COUNT) ? 1 : 0;
}

static InputDeviceKind input_source_device_kind(InputSource src)
{
    if (src == INPUT_SRC_TOUCH) return INPUT_DEVICE_TOUCH;
    if (src >= INPUT_SRC_GAMEPAD_0 && src <= INPUT_SRC_GAMEPAD_3) return INPUT_DEVICE_GAMEPAD;
    return INPUT_DEVICE_KEYBOARD;
}

static int input_source_keyboard_slot(InputSource src)
{
    return (src == INPUT_SRC_KEYBOARD_2) ? 1 : 0;
}

void input_router_init(InputRouter* router)
{
    if (!router) return;
    memset(router, 0, sizeof(*router));
    router->routing_active = 0;
    router->pad_source[0] = INPUT_SRC_NONE;
    router->pad_source[1] = INPUT_SRC_NONE;
    router->last_active_source = INPUT_SRC_KEYBOARD_1;
}

void input_router_reset_input(InputRouter* router)
{
    if (!router) return;
    memset(router->down, 0, sizeof(router->down));
    memset(router->pressed, 0, sizeof(router->pressed));
    memset(router->released, 0, sizeof(router->released));
}

void input_router_clear_edges(InputRouter* router)
{
    if (!router) return;
    memset(router->pressed, 0, sizeof(router->pressed));
    memset(router->released, 0, sizeof(router->released));
}

static void apply_routed_profile(const InputRouter* router, InputProfile* profile)
{
    if (!router || !profile) return;
    int routed_pads = 0;
    for (int pad = 0; pad < HUMAN_PAD_COUNT; pad++) {
        InputSource src = router->pad_source[pad];
        if (input_source_is_valid(src)) {
            routed_pads = pad + 1;
            input_profile_set_pad_device(profile, pad, input_source_device_kind(src));
        }
    }
    if (routed_pads < 1) routed_pads = 1;
    if (profile->available_human_pads < routed_pads) {
        profile->available_human_pads = routed_pads;
    }
}

void input_router_set_match_routing(InputRouter* router, InputSource pad0_source, InputSource pad1_source)
{
    if (!router) return;
    router->pad_source[0] = input_source_is_valid(pad0_source) ? pad0_source : INPUT_SRC_NONE;
    router->pad_source[1] = input_source_is_valid(pad1_source) ? pad1_source : INPUT_SRC_NONE;
    router->routing_active =
        (router->pad_source[0] != INPUT_SRC_NONE || router->pad_source[1] != INPUT_SRC_NONE) ? 1 : 0;
}

void input_router_clear_match_routing(InputRouter* router)
{
    if (!router) return;
    router->routing_active = 0;
    router->pad_source[0] = INPUT_SRC_NONE;
    router->pad_source[1] = INPUT_SRC_NONE;
}

static int source_pad(const InputRouter* router, InputSource src, int gamepad_ordinal)
{
    if (router->routing_active) {
        for (int pad = 0; pad < HUMAN_PAD_COUNT; pad++) {
            if (router->pad_source[pad] == src) return pad;
        }
        return -1;
    }
    if (src == INPUT_SRC_TOUCH || src == INPUT_SRC_KEYBOARD_1) return 0;
    if (src == INPUT_SRC_KEYBOARD_2) return 1;
    return gamepad_ordinal < HUMAN_PAD_COUNT ? gamepad_ordinal : -1;
}

void input_router_step(
    InputRouter* router, const InputSourceFrame* frame, KeyStates* out_keys, InputProfile* out_profile
)
{
    if (!router || !frame || !out_keys) return;

    int src_active[INPUT_SRC_COUNT] = {0};
    int present_count = 0;
    int connected_gp[HUMAN_PAD_COUNT] = {INPUT_SRC_NONE, INPUT_SRC_NONE};
    int gp_found = 0;
    int sources_changed = 0;
    unsigned char logical_down[HUMAN_PAD_COUNT][KEY_COUNT] = {{0}};
    unsigned char previous[HUMAN_PAD_COUNT][KEY_COUNT] = {{0}};
    unsigned char cancelled[HUMAN_PAD_COUNT][KEY_COUNT] = {{0}};

    for (int s = 0; s < INPUT_SRC_COUNT; s++) {
        const int is_present = frame->present[s] ? 1 : 0;
        const int gamepad = s >= INPUT_SRC_GAMEPAD_0 && s <= INPUT_SRC_GAMEPAD_3;
        const int pad = is_present ? source_pad(router, (InputSource)s, gp_found) : -1;
        if (router->present[s] != is_present) sources_changed = 1;
        router->present[s] = is_present;
        if (is_present) {
            present_count++;
            if (gamepad && gp_found < HUMAN_PAD_COUNT) {
                connected_gp[gp_found++] = s;
            }
            previous[0][KEY_HOME] |= router->down[s][KEY_HOME] && !frame->cancelled[s][KEY_HOME];
            cancelled[0][KEY_HOME] |= frame->cancelled[s][KEY_HOME];
        }
        for (int k = 0; k < KEY_COUNT; k++) {
            const unsigned char level = (is_present && frame->down[s][k]) ? 1 : 0;
            const unsigned char was_down = router->down[s][k] && !frame->cancelled[s][k];
            if (pad >= 0) {
                previous[pad][k] |= was_down;
                logical_down[pad][k] |= level;
                cancelled[pad][k] |= frame->cancelled[s][k];
            }
            router->pressed[s][k] = (level && !was_down) ? 1 : 0;
            router->released[s][k] = (is_present && !level && was_down) ? 1 : 0;
            router->down[s][k] = level;
            if (level) {
                src_active[s] = 1;
            }
        }
        if (src_active[s]) {
            router->last_active_source = (InputSource)s;
        }
    }

    // When a source comes or goes (a gamepad unplugged, the touch deck put away) or a hold is cancelled, compare
    // against the remaining sources. The disappearing hold is not a release; a real release from another source still
    // counts.
    for (int pad = 0; pad < HUMAN_PAD_COUNT; pad++) {
        for (int k = 0; k < KEY_COUNT; k++) {
            if (sources_changed || cancelled[pad][k]) {
                out_keys->down[pad][k] = previous[pad][k];
            }
        }
    }

    if (frame->pause_down) {
        logical_down[0][KEY_HOME] = 1;
    }

    update_input_logical(out_keys, logical_down);

    if (out_profile) {
        int available = (present_count >= 2) ? HUMAN_PAD_COUNT : 1;
        out_profile->available_human_pads = available;

        if (router->routing_active) {
            apply_routed_profile(router, out_profile);
        } else {
            if (connected_gp[0] != INPUT_SRC_NONE && src_active[connected_gp[0]]) {
                input_profile_set_pad_device(out_profile, 0, INPUT_DEVICE_GAMEPAD);
            } else if (src_active[INPUT_SRC_KEYBOARD_1]) {
                input_profile_set_pad_device(out_profile, 0, INPUT_DEVICE_KEYBOARD);
            } else if (src_active[INPUT_SRC_TOUCH]) {
                input_profile_set_pad_device(out_profile, 0, INPUT_DEVICE_TOUCH);
            }

            if (connected_gp[1] != INPUT_SRC_NONE && src_active[connected_gp[1]]) {
                input_profile_set_pad_device(out_profile, 1, INPUT_DEVICE_GAMEPAD);
            } else if (src_active[INPUT_SRC_KEYBOARD_2]) {
                input_profile_set_pad_device(out_profile, 1, INPUT_DEVICE_KEYBOARD);
            }
        }
    }
}

unsigned int input_router_reserved_gamepad_slots(const InputRouter* router)
{
    unsigned int reserved = 0;
    if (router->routing_active) {
        for (int pad = 0; pad < HUMAN_PAD_COUNT; pad++) {
            InputSource src = router->pad_source[pad];
            if (src >= INPUT_SRC_GAMEPAD_0 && src <= INPUT_SRC_GAMEPAD_3) {
                reserved |= 1u << (src - INPUT_SRC_GAMEPAD_0);
            }
        }
    }
    return reserved;
}

int input_router_gamepad_cardinal(const InputRouter* router, int gp_slot, const int pad_cardinal[HUMAN_PAD_COUNT])
{
    if (!pad_cardinal || gp_slot < 0 || gp_slot >= 4) return 1;
    if (!router || !router->routing_active) {
        return (gp_slot < HUMAN_PAD_COUNT) ? pad_cardinal[gp_slot] : 1;
    }
    const InputSource src = (InputSource)(INPUT_SRC_GAMEPAD_0 + gp_slot);
    for (int pad = 0; pad < HUMAN_PAD_COUNT; pad++) {
        if (router->pad_source[pad] == src) {
            return pad_cardinal[pad];
        }
    }
    return 1;
}

void input_source_format_label(InputSource src, const KeyBindings* bindings, Language lang, char* out, size_t out_size)
{
    if (!out || out_size == 0) return;

    if (src == INPUT_SRC_KEYBOARD_1 || src == INPUT_SRC_KEYBOARD_2) {
        const int kb_slot = input_source_keyboard_slot(src);
        KeyBindings defaults;
        if (!bindings) {
            key_config_set_defaults(&defaults);
            bindings = &defaults;
        }
        char dir_buf[48];
        key_config_format_directions(&bindings->pads[kb_slot], lang, 1, dir_buf, sizeof(dir_buf));
        snprintf(out, out_size, i18n_get(lang, STR_INPUT_SRC_KB_FMT), kb_slot + 1, dir_buf);
        return;
    }
    if (src >= INPUT_SRC_GAMEPAD_0 && src <= INPUT_SRC_GAMEPAD_3) {
        int gp_num = (int)(src - INPUT_SRC_GAMEPAD_0) + 1;
        snprintf(out, out_size, i18n_get(lang, STR_INPUT_SRC_GAMEPAD_FMT), gp_num);
        return;
    }
    if (src == INPUT_SRC_TOUCH) {
        snprintf(out, out_size, "%s", i18n_get(lang, STR_TOUCH_CONTROLS));
        return;
    }
    snprintf(out, out_size, "%s", i18n_get(lang, STR_AI));
}
