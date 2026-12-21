#ifndef KEY_CONFIG_H
#define KEY_CONFIG_H

// Platform-independent keyboard binding configuration (parsed from data/controls.cfg, with
// universal European/laptop built-in defaults). Zero GLFW/platform includes so unit tests and
// client UI screens can parse, inspect, and format active key names directly.

#include <stddef.h>
#include "i18n.h"
#include "key_states.h"

typedef enum {
    PHYS_KEY_NONE = 0,
    PHYS_KEY_A,
    PHYS_KEY_B,
    PHYS_KEY_C,
    PHYS_KEY_D,
    PHYS_KEY_E,
    PHYS_KEY_F,
    PHYS_KEY_G,
    PHYS_KEY_H,
    PHYS_KEY_I,
    PHYS_KEY_J,
    PHYS_KEY_K,
    PHYS_KEY_L,
    PHYS_KEY_M,
    PHYS_KEY_N,
    PHYS_KEY_O,
    PHYS_KEY_P,
    PHYS_KEY_Q,
    PHYS_KEY_R,
    PHYS_KEY_S,
    PHYS_KEY_T,
    PHYS_KEY_U,
    PHYS_KEY_V,
    PHYS_KEY_W,
    PHYS_KEY_X,
    PHYS_KEY_Y,
    PHYS_KEY_Z,
    PHYS_KEY_0,
    PHYS_KEY_1,
    PHYS_KEY_2,
    PHYS_KEY_3,
    PHYS_KEY_4,
    PHYS_KEY_5,
    PHYS_KEY_6,
    PHYS_KEY_7,
    PHYS_KEY_8,
    PHYS_KEY_9,
    PHYS_KEY_UP,
    PHYS_KEY_DOWN,
    PHYS_KEY_LEFT,
    PHYS_KEY_RIGHT,
    PHYS_KEY_ENTER,
    PHYS_KEY_SPACE,
    PHYS_KEY_TAB,
    PHYS_KEY_BACKSPACE,
    PHYS_KEY_ESCAPE,
    PHYS_KEY_LEFT_SHIFT,
    PHYS_KEY_RIGHT_SHIFT,
    PHYS_KEY_LEFT_CTRL,
    PHYS_KEY_RIGHT_CTRL,
    PHYS_KEY_LEFT_ALT,
    PHYS_KEY_RIGHT_ALT,
    PHYS_KEY_COMMA,
    PHYS_KEY_PERIOD,
    PHYS_KEY_SLASH,
    PHYS_KEY_SEMICOLON,
    PHYS_KEY_APOSTROPHE,
    PHYS_KEY_MINUS,
    PHYS_KEY_EQUAL,
    PHYS_KEY_LEFT_BRACKET,
    PHYS_KEY_RIGHT_BRACKET,
    PHYS_KEY_BACKSLASH,
    PHYS_KEY_GRAVE,
    PHYS_KEY_F1,
    PHYS_KEY_F2,
    PHYS_KEY_F3,
    PHYS_KEY_F4,
    PHYS_KEY_F5,
    PHYS_KEY_F6,
    PHYS_KEY_F7,
    PHYS_KEY_F8,
    PHYS_KEY_F9,
    PHYS_KEY_F10,
    PHYS_KEY_F11,
    PHYS_KEY_F12,
    PHYS_KEY_COUNT
} PhysicalKey;

typedef struct {
    PhysicalKey up;
    PhysicalKey down;
    PhysicalKey left;
    PhysicalKey right;
    PhysicalKey action; // KEY_2: select / swing / pitch / throw
    PhysicalKey second_action; // KEY_1: back / undo / withdraw / cycle batter
    PhysicalKey strafe_left; // KEY_MINUS: batter aim left
    PhysicalKey strafe_right; // KEY_PLUS: batter aim right
} PadBindings;

typedef struct {
    PadBindings pads[HUMAN_PAD_COUNT];
    PhysicalKey pause; // shared pause key (KEY_HOME)
} KeyBindings;

typedef enum {
    KEY_BIND_P1_UP = 0,
    KEY_BIND_P1_DOWN,
    KEY_BIND_P1_LEFT,
    KEY_BIND_P1_RIGHT,
    KEY_BIND_P1_ACTION,
    KEY_BIND_P1_SECOND_ACTION,
    KEY_BIND_P1_STRAFE_LEFT,
    KEY_BIND_P1_STRAFE_RIGHT,
    KEY_BIND_P2_UP,
    KEY_BIND_P2_DOWN,
    KEY_BIND_P2_LEFT,
    KEY_BIND_P2_RIGHT,
    KEY_BIND_P2_ACTION,
    KEY_BIND_P2_SECOND_ACTION,
    KEY_BIND_P2_STRAFE_LEFT,
    KEY_BIND_P2_STRAFE_RIGHT,
    KEY_BIND_PAUSE,
    KEY_BIND_SLOT_COUNT
} KeyBindSlot;

// Populate `bindings` with the built-in universal laptop/browser-friendly defaults.
void key_config_set_defaults(KeyBindings* bindings);

// Overlay INI-formatted keybinding text onto `bindings` (caller usually calls
// key_config_set_defaults first). Returns the number of malformed or unrecognized lines ignored.
int key_config_parse_string(const char* text, KeyBindings* bindings);

// Load bindings from `path`, starting from defaults. Missing files silently keep defaults.
// Returns 0 on success (including missing-file fallback), or >0 for ignored malformed lines.
int key_config_load_file(const char* path, KeyBindings* bindings);

// Overlay bindings from `path` onto existing `bindings` (missing file is a no-op).
int key_config_load_overlay_file(const char* path, KeyBindings* bindings);

// Write `bindings` to `path` in INI format compatible with key_config_load_file. Returns 0 on success, -1 on error.
int key_config_save_file(const char* path, const KeyBindings* bindings);

// Query or rebind a binding slot. If another slot already holds `new_key`, the two slots swap cleanly.
PhysicalKey key_config_get_slot(const KeyBindings* bindings, KeyBindSlot slot);
void key_config_rebind_slot(KeyBindings* bindings, KeyBindSlot slot, PhysicalKey new_key);

// Human-readable localized label for a physical key (safe for LiberationSerif glyph atlas).
const char* key_config_key_label(PhysicalKey key, Language lang);

// Format a pad's 4 direction keys ("Nuolinäppäimet"/"Arrow keys", compact "Nuolet"/"Arrows",
// or "W, A, S, D" when bound to custom keys).
void key_config_format_directions(const PadBindings* pad, Language lang, int compact, char* out, size_t out_size);

// Load base bindings from `base_path` (starting from defaults), then overlay `user_path` when provided.
void key_config_load_with_user_file(const char* base_path, const char* user_path, KeyBindings* bindings);

// True if `key` is bound to pause or any human pad control in `bindings`.
int key_config_is_bound(const KeyBindings* bindings, PhysicalKey key);

#endif /* KEY_CONFIG_H */
