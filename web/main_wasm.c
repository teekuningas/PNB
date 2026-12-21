/*
    Browser WebAssembly (Emscripten) host entry point.
    Owns WebGL 1 context creation, HiDPI canvas resize & focus/visibility callbacks,
    DOM KeyboardEvent.code -> PhysicalKey mapping, virtual touch-pad logical input bridge
    (with 1-tick tap latching for 50 Hz edge fidelity), dynamic InputProfile updates,
    WebAudio user-gesture unlock, IndexedDB (IDBFS) save-slot persistence, and the browser
    requestAnimationFrame loop.
    All game/app logic lives in src/core/app.c and all OpenGL/WebGL calls live in src/core/render.c.
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <emscripten.h>
#include <emscripten/html5.h>

#include "app.h"
#include "gamepad.h"
#include "i18n.h"
#include "input.h"
#include "input_profile.h"
#include "key_config.h"
#include "pointer.h"
#include "raw_input.h"
#include "render.h"
#include "sound.h"

typedef enum {
    WASM_PHASE_LOAD_GAME = 0,
    WASM_PHASE_RUNNING = 1,
} WasmBootPhase;

static AppContext app_context;
static AppConfig app_config;
static unsigned char wasm_phys_down[PHYS_KEY_COUNT];
static unsigned char wasm_phys_latch[PHYS_KEY_COUNT];
static unsigned char wasm_virtual_down[KEY_COUNT];
static unsigned char wasm_virtual_latch[KEY_COUNT];
static unsigned char wasm_virtual_cancelled[KEY_COUNT];
static int wasm_discard_primary_release;
static PointerInputBuffer wasm_pointer_buf;
static RawInputState wasm_raw_buf;
static ScreenSurface last_surface;
static int last_notified_ui_ctx = -1;
static int last_notified_lang = -1;
static int wasm_touch_present;
static int wasm_kb_present;
static WasmBootPhase wasm_phase = WASM_PHASE_LOAD_GAME;

void pnb_wasm_start(void);
void pnb_wasm_set_virtual_key(int key_code, int level);
void pnb_wasm_set_input_profile(int available_pads, int device_kind);
int pnb_wasm_get_ui_context(void);
int pnb_wasm_get_language(void);
void pnb_wasm_pointer_move(float norm_x, float norm_y, int kind);
void pnb_wasm_pointer_press(float norm_x, float norm_y, int kind);
void pnb_wasm_pointer_release(float norm_x, float norm_y, int kind);
void pnb_wasm_pointer_cancel(void);
void pnb_wasm_pointer_leave(void);
void pnb_wasm_pointer_scroll(float delta_y);

static PhysicalKey dom_code_to_physical_key(const char* code)
{
    if (code == NULL || code[0] == '\0') return PHYS_KEY_NONE;

    if (strncmp(code, "Key", 3) == 0 && code[3] >= 'A' && code[3] <= 'Z' && code[4] == '\0') {
        return (PhysicalKey)(PHYS_KEY_A + (code[3] - 'A'));
    }
    if (strncmp(code, "Digit", 5) == 0 && code[5] >= '0' && code[5] <= '9' && code[6] == '\0') {
        return (PhysicalKey)(PHYS_KEY_0 + (code[5] - '0'));
    }
    if (code[0] == 'F' && code[1] >= '1' && code[1] <= '9') {
        int fn = atoi(code + 1);
        if (fn >= 1 && fn <= 12) {
            return (PhysicalKey)(PHYS_KEY_F1 + (fn - 1));
        }
    }

    if (strcmp(code, "ArrowUp") == 0) return PHYS_KEY_UP;
    if (strcmp(code, "ArrowDown") == 0) return PHYS_KEY_DOWN;
    if (strcmp(code, "ArrowLeft") == 0) return PHYS_KEY_LEFT;
    if (strcmp(code, "ArrowRight") == 0) return PHYS_KEY_RIGHT;
    if (strcmp(code, "Enter") == 0 || strcmp(code, "NumpadEnter") == 0) return PHYS_KEY_ENTER;
    if (strcmp(code, "Space") == 0) return PHYS_KEY_SPACE;
    if (strcmp(code, "Tab") == 0) return PHYS_KEY_TAB;
    if (strcmp(code, "Backspace") == 0) return PHYS_KEY_BACKSPACE;
    if (strcmp(code, "Escape") == 0) return PHYS_KEY_ESCAPE;
    if (strcmp(code, "ShiftLeft") == 0) return PHYS_KEY_LEFT_SHIFT;
    if (strcmp(code, "ShiftRight") == 0) return PHYS_KEY_RIGHT_SHIFT;
    if (strcmp(code, "ControlLeft") == 0) return PHYS_KEY_LEFT_CTRL;
    if (strcmp(code, "ControlRight") == 0) return PHYS_KEY_RIGHT_CTRL;
    if (strcmp(code, "AltLeft") == 0) return PHYS_KEY_LEFT_ALT;
    if (strcmp(code, "AltRight") == 0) return PHYS_KEY_RIGHT_ALT;
    if (strcmp(code, "Comma") == 0) return PHYS_KEY_COMMA;
    if (strcmp(code, "Period") == 0) return PHYS_KEY_PERIOD;
    if (strcmp(code, "Slash") == 0) return PHYS_KEY_SLASH;
    if (strcmp(code, "Semicolon") == 0) return PHYS_KEY_SEMICOLON;
    if (strcmp(code, "Quote") == 0) return PHYS_KEY_APOSTROPHE;
    if (strcmp(code, "Minus") == 0) return PHYS_KEY_MINUS;
    if (strcmp(code, "Equal") == 0) return PHYS_KEY_EQUAL;
    if (strcmp(code, "BracketLeft") == 0) return PHYS_KEY_LEFT_BRACKET;
    if (strcmp(code, "BracketRight") == 0) return PHYS_KEY_RIGHT_BRACKET;
    if (strcmp(code, "Backslash") == 0) return PHYS_KEY_BACKSLASH;
    if (strcmp(code, "Backquote") == 0) return PHYS_KEY_GRAVE;

    return PHYS_KEY_NONE;
}

static int is_bound_game_key(PhysicalKey key)
{
    if (key == PHYS_KEY_NONE) return 0;
    const KeyBindings* bindings = key_config_get_active();
    if (bindings->pause == key) return 1;
    for (int pad = 0; pad < HUMAN_PAD_COUNT; pad++) {
        const PadBindings* b = &bindings->pads[pad];
        if (b->up == key || b->down == key || b->left == key || b->right == key || b->action == key ||
            b->second_action == key || b->strafe_left == key || b->strafe_right == key) {
            return 1;
        }
    }
    return 0;
}

// Resume miniaudio's WebAudio AudioContext on user gestures (keyboard, click, or touch).
// Checked on every gesture (cheap when already running) so audio recovers even if the browser
// or OS re-suspends the AudioContext after backgrounding or an audio-device change.
static void unlock_web_audio(void)
{
    /* clang-format off */
    EM_ASM({
        if (typeof window === "undefined" || !window.miniaudio || !window.miniaudio.devices) {
            return;
        }
        for (var i = 0; i < window.miniaudio.devices.length; i++) {
            var dev = window.miniaudio.devices[i];
            if (dev && dev.webaudio && dev.webaudio.state === "suspended") {
                try {
                    var p = dev.webaudio.resume();
                    if (p && typeof p.catch === "function") {
                        p.catch(function() {});
                    }
                } catch (e) {
                }
            }
        }
    });
    /* clang-format on */
}

static int is_dom_overlay_blocking_input(void)
{
    /* clang-format off */
    return EM_ASM_INT({
        var err = document.getElementById("error-overlay");
        if (err && !err.classList.contains("hidden")) return 1;
        var quit = document.getElementById("quit-overlay");
        if (quit && !quit.classList.contains("hidden")) return 1;
        return 0;
    });
    /* clang-format on */
}

static int is_browser_shortcut(const EmscriptenKeyboardEvent* e)
{
    // Meta (Cmd/Win) is never a game binding; preserve all OS/browser chords using it.
    if (e->metaKey) return 1;
    // Preserve Ctrl+* and Alt+* browser shortcuts (Ctrl+W, Ctrl+R, Alt+Left, etc.) unless
    // the corresponding modifier key itself is bound as a game control.
    if (e->ctrlKey && !is_bound_game_key(PHYS_KEY_LEFT_CTRL) && !is_bound_game_key(PHYS_KEY_RIGHT_CTRL)) {
        return 1;
    }
    if (e->altKey && !is_bound_game_key(PHYS_KEY_LEFT_ALT) && !is_bound_game_key(PHYS_KEY_RIGHT_ALT)) {
        return 1;
    }
    return 0;
}

static int touch_has_match_seat(void)
{
    const InputRouter* router = &app_context.input_router;
    return router->routing_active &&
           (router->pad_source[0] == INPUT_SRC_TOUCH || router->pad_source[1] == INPUT_SRC_TOUCH);
}

static int keep_touch_layout(void)
{
    return touch_has_match_seat() || app_context.menu_data.stage == MENU_STAGE_SIDE_SELECT;
}

static EM_BOOL on_key_down(int event_type, const EmscriptenKeyboardEvent* e, void* user_data)
{
    (void)event_type;
    (void)user_data;
    if (is_dom_overlay_blocking_input()) return EM_FALSE;
    unlock_web_audio();

    PhysicalKey key = dom_code_to_physical_key(e->code);
    int capturing = app_is_capturing_raw_input(&app_context);

    if (is_browser_shortcut(e)) {
        return EM_FALSE;
    }

    if (capturing) {
        if (key != PHYS_KEY_NONE) {
            if (!e->repeat) {
                raw_input_push_key(&wasm_raw_buf, key);
            } else if (key == PHYS_KEY_BACKSPACE) {
                wasm_raw_buf.backspace_pressed = 1;
            }
        }
        if (!e->ctrlKey && !e->metaKey && !e->altKey) {
            raw_input_push_utf8(&wasm_raw_buf, e->key);
        }
        return EM_TRUE;
    }

    if (key == PHYS_KEY_NONE) return EM_FALSE;

    int bound = is_bound_game_key(key);
    // A repeat cannot turn a press consumed by a modal into a menu button.
    if (e->repeat && !wasm_phys_down[key]) return bound ? EM_TRUE : EM_FALSE;
    if (bound) wasm_kb_present = 1;
    if (bound && !keep_touch_layout()) {
        /* clang-format off */
        EM_ASM({
            if (window.pnbOnPhysicalKeyboard) window.pnbOnPhysicalKeyboard();
        });
        /* clang-format on */
    }

    if (!e->repeat) {
        raw_input_push_key(&wasm_raw_buf, key);
    } else if (key == PHYS_KEY_BACKSPACE) {
        wasm_raw_buf.backspace_pressed = 1;
    }
    if (!e->ctrlKey && !e->metaKey && !e->altKey) {
        raw_input_push_utf8(&wasm_raw_buf, e->key);
    }

    wasm_phys_down[key] = 1;
    wasm_phys_latch[key] = 1;
    return bound ? EM_TRUE : EM_FALSE;
}

static EM_BOOL on_key_up(int event_type, const EmscriptenKeyboardEvent* e, void* user_data)
{
    (void)event_type;
    (void)user_data;
    if (is_dom_overlay_blocking_input()) return EM_FALSE;

    PhysicalKey key = dom_code_to_physical_key(e->code);
    if (key == PHYS_KEY_NONE) return EM_FALSE;

    wasm_phys_down[key] = 0;
    return is_bound_game_key(key) ? EM_TRUE : EM_FALSE;
}

static EM_BOOL on_pointer_gesture(int event_type, const EmscriptenMouseEvent* e, void* user_data)
{
    (void)event_type;
    (void)e;
    (void)user_data;
    unlock_web_audio();
    return EM_FALSE;
}

static EM_BOOL on_touch_gesture(int event_type, const EmscriptenTouchEvent* e, void* user_data)
{
    (void)event_type;
    (void)e;
    (void)user_data;
    unlock_web_audio();
    return EM_FALSE;
}

static void clear_focus_state(void)
{
    memset(wasm_phys_down, 0, sizeof(wasm_phys_down));
    memset(wasm_phys_latch, 0, sizeof(wasm_phys_latch));
    memset(wasm_virtual_down, 0, sizeof(wasm_virtual_down));
    memset(wasm_virtual_latch, 0, sizeof(wasm_virtual_latch));
    memset(wasm_virtual_cancelled, 0, sizeof(wasm_virtual_cancelled));
    pointer_buffer_reset(&wasm_pointer_buf);
    raw_input_clear(&wasm_raw_buf);
    app_on_focus_lost(&app_context);
}

static EM_BOOL on_window_blur(int event_type, const EmscriptenFocusEvent* e, void* user_data)
{
    (void)event_type;
    (void)e;
    (void)user_data;
    clear_focus_state();
    return EM_FALSE;
}

static EM_BOOL on_visibility_change(int event_type, const EmscriptenVisibilityChangeEvent* e, void* user_data)
{
    (void)event_type;
    (void)user_data;
    if (e->hidden) {
        clear_focus_state();
    }
    return EM_FALSE;
}

static void sync_canvas_size(int notify_app)
{
    double css_w = 0.0;
    double css_h = 0.0;
    if (emscripten_get_element_css_size("#canvas", &css_w, &css_h) != EMSCRIPTEN_RESULT_SUCCESS || css_w <= 0.0 ||
        css_h <= 0.0) {
        css_w = 1280.0;
        css_h = 720.0;
    }

    double dpr = emscripten_get_device_pixel_ratio();
    if (dpr < 1.0) dpr = 1.0;
    if (dpr > 3.0) dpr = 3.0;

    int fb_w = (int)(css_w * dpr + 0.5);
    int fb_h = (int)(css_h * dpr + 0.5);
    if (fb_w < 1) fb_w = 1;
    if (fb_h < 1) fb_h = 1;

    // A CSS pixel is the browser's reference pixel; the clamp above can make the framebuffer's ratio differ from
    // devicePixelRatio, so the ratio reported is the one the canvas really has.
    const ScreenSurface surface = {fb_w, fb_h, (float)((double)fb_w / css_w)};
    if (surface.width_px != last_surface.width_px || surface.height_px != last_surface.height_px ||
        surface.px_per_reference != last_surface.px_per_reference) {
        if (surface.width_px != last_surface.width_px || surface.height_px != last_surface.height_px) {
            emscripten_set_canvas_element_size("#canvas", fb_w, fb_h);
        }
        last_surface = surface;
        if (notify_app) {
            app_on_resize(&app_context, surface);
        }
    }
}

static EM_BOOL on_window_resize(int event_type, const EmscriptenUiEvent* e, void* user_data)
{
    (void)event_type;
    (void)e;
    (void)user_data;
    sync_canvas_size(1);
    return EM_FALSE;
}

static void unregister_browser_callbacks(void)
{
    emscripten_set_keydown_callback(EMSCRIPTEN_EVENT_TARGET_WINDOW, NULL, EM_FALSE, NULL);
    emscripten_set_keyup_callback(EMSCRIPTEN_EVENT_TARGET_WINDOW, NULL, EM_FALSE, NULL);
    emscripten_set_mousedown_callback("#canvas", NULL, EM_FALSE, NULL);
    emscripten_set_touchstart_callback(EMSCRIPTEN_EVENT_TARGET_WINDOW, NULL, EM_FALSE, NULL);
    emscripten_set_blur_callback(EMSCRIPTEN_EVENT_TARGET_WINDOW, NULL, EM_FALSE, NULL);
    emscripten_set_visibilitychange_callback(NULL, EM_FALSE, NULL);
    emscripten_set_resize_callback(EMSCRIPTEN_EVENT_TARGET_WINDOW, NULL, EM_FALSE, NULL);
    emscripten_set_webglcontextlost_callback("#canvas", NULL, EM_FALSE, NULL);
    memset(wasm_phys_down, 0, sizeof(wasm_phys_down));
    memset(wasm_phys_latch, 0, sizeof(wasm_phys_latch));
    memset(wasm_virtual_down, 0, sizeof(wasm_virtual_down));
    memset(wasm_virtual_latch, 0, sizeof(wasm_virtual_latch));
    pointer_buffer_reset(&wasm_pointer_buf);
}

static EM_BOOL on_webgl_context_lost(int event_type, const void* reserved, void* user_data)
{
    (void)event_type;
    (void)reserved;
    (void)user_data;
    fprintf(stderr, "PNB: WebGL context lost\n");
    emscripten_cancel_main_loop();
    unregister_browser_callbacks();
    clean_sound();
    /* clang-format off */
    EM_ASM({
        if (window.pnbOnError) {
            window.pnbOnError(
                "WebGL-grafiikkayhteys katkesi. Lataa sivu uudelleen.\n"
                + "WebGL graphics context was lost. Please reload the page."
            );
        }
    });
    /* clang-format on */
    return EM_FALSE;
}

EMSCRIPTEN_KEEPALIVE
void pnb_wasm_set_virtual_key(int key_code, int level)
{
    if (key_code < 0 || key_code >= KEY_COUNT) return;
    if (level > 0) {
        unlock_web_audio();
        wasm_virtual_down[key_code] = 1;
        wasm_virtual_latch[key_code] = 1;
    } else {
        wasm_virtual_down[key_code] = 0;
        if (level < 0) {
            wasm_virtual_cancelled[key_code] = 1;
            wasm_virtual_latch[key_code] = 0;
        }
    }
}

EMSCRIPTEN_KEEPALIVE
void pnb_wasm_set_input_profile(int available_pads, int device_kind)
{
    InputProfile profile = *input_profile_get_active();
    // A change of layout does not unplug a controller. On a phone a bound key reveals the keyboard.
    profile.touch_overlay_active = device_kind == INPUT_DEVICE_TOUCH;
    if (profile.touch_overlay_active) wasm_touch_present = 1;
    if (!wasm_touch_present && available_pads >= HUMAN_PAD_COUNT) wasm_kb_present = 1;
    if (!app_context.input_router.routing_active &&
        (profile.touch_overlay_active || profile.pad_device[0] != INPUT_DEVICE_GAMEPAD)) {
        input_profile_set_pad_device(&profile, 0, (InputDeviceKind)device_kind);
    }
    input_profile_set_active(&profile);
}

EMSCRIPTEN_KEEPALIVE
int pnb_wasm_get_ui_context(void)
{
    return (int)app_get_ui_context(&app_context);
}

EMSCRIPTEN_KEEPALIVE
int pnb_wasm_get_language(void)
{
    return (int)i18n_get_language();
}

static PointerKind sanitize_pointer_kind(int kind)
{
    if (kind == (int)POINTER_KIND_TOUCH) return POINTER_KIND_TOUCH;
    if (kind == (int)POINTER_KIND_MOUSE) return POINTER_KIND_MOUSE;
    return POINTER_KIND_NONE;
}

EMSCRIPTEN_KEEPALIVE
void pnb_wasm_pointer_move(float norm_x, float norm_y, int kind)
{
    if (is_dom_overlay_blocking_input()) return;
    pointer_buffer_move(&wasm_pointer_buf, norm_x, norm_y, sanitize_pointer_kind(kind));
}

EMSCRIPTEN_KEEPALIVE
void pnb_wasm_pointer_press(float norm_x, float norm_y, int kind)
{
    if (is_dom_overlay_blocking_input()) return;
    unlock_web_audio();
    if (kind == POINTER_KIND_TOUCH) app_context.input_router.last_active_source = INPUT_SRC_TOUCH;
    pointer_buffer_press(&wasm_pointer_buf, norm_x, norm_y, sanitize_pointer_kind(kind));
}

EMSCRIPTEN_KEEPALIVE
void pnb_wasm_pointer_release(float norm_x, float norm_y, int kind)
{
    if (is_dom_overlay_blocking_input()) return;
    pointer_buffer_release(&wasm_pointer_buf, norm_x, norm_y, sanitize_pointer_kind(kind));
}

EMSCRIPTEN_KEEPALIVE
void pnb_wasm_pointer_cancel(void)
{
    pointer_buffer_cancel(&wasm_pointer_buf);
}

EMSCRIPTEN_KEEPALIVE
void pnb_wasm_pointer_leave(void)
{
    pointer_buffer_leave(&wasm_pointer_buf);
}

EMSCRIPTEN_KEEPALIVE
void pnb_wasm_pointer_scroll(float delta_y)
{
    if (is_dom_overlay_blocking_input()) return;
    pointer_buffer_scroll(&wasm_pointer_buf, delta_y);
}

static void notify_ui_state_if_changed(void)
{
    int ctx = (int)app_get_ui_context(&app_context);
    if (app_context.state_info.screen == SCREEN_GAME && ctx != APP_UI_CTX_PAUSED &&
        app_context.input_router.routing_active && !touch_has_match_seat()) {
        ctx = APP_UI_CTX_WATCHING;
    }
    int lang = (int)i18n_get_language();
    if (ctx != last_notified_ui_ctx || lang != last_notified_lang) {
        if ((ctx == APP_UI_CTX_RETURN) != (last_notified_ui_ctx == APP_UI_CTX_RETURN)) {
            // Swing and Skip use the same key, but a gesture cannot change its meaning mid-hold.
            wasm_discard_primary_release = app_context.input_router.down[INPUT_SRC_TOUCH][KEY_2];
            wasm_virtual_down[KEY_2] = 0;
            wasm_virtual_latch[KEY_2] = 0;
        }
        last_notified_ui_ctx = ctx;
        last_notified_lang = lang;
        /* clang-format off */
        EM_ASM({
            if (window.pnbOnUiState) window.pnbOnUiState($0, $1, $2);
        }, ctx, lang, touch_has_match_seat());
        /* clang-format on */
    }
}

static void poll_wasm_gamepads(GamepadSnapshot slots[GAMEPAD_MAX_SLOTS], unsigned int reserved)
{
    static GamepadSlotMap map;
    float axes[GAMEPAD_MAX_HOST_SLOTS * 4] = {0};
    unsigned int masks[GAMEPAD_MAX_HOST_SLOTS] = {0};
    int host_ids[GAMEPAD_MAX_HOST_SLOTS];
    /* clang-format off */
    int count = EM_ASM_INT({
        if (typeof navigator === "undefined" || !navigator.getGamepads) return 0;
        var pads = null;
        try {
            pads = navigator.getGamepads();
        } catch (e) {
            return 0;
        }
        if (!pads) return 0;
        var out = 0;
        var maxSlots = $0;
        var axesPtr = $1 >> 2;
        var masksPtr = $2 >> 2;
        var idsPtr = $3 >> 2;
        for (var i = 0; i < pads.length && out < maxSlots; i++) {
            var gp = pads[i];
            if (!gp || !gp.connected) continue;
            HEAP32[idsPtr + out] = i + 1;
            var a = gp.axes || [];
            HEAPF32[axesPtr + out * 4 + 0] = (a.length > 0 && isFinite(a[0])) ? a[0] : 0;
            HEAPF32[axesPtr + out * 4 + 1] = (a.length > 1 && isFinite(a[1])) ? a[1] : 0;
            HEAPF32[axesPtr + out * 4 + 2] = (a.length > 2 && isFinite(a[2])) ? a[2] : 0;
            HEAPF32[axesPtr + out * 4 + 3] = (a.length > 3 && isFinite(a[3])) ? a[3] : 0;

            var b = gp.buttons || [];
            var m = 0;
            function down(idx) {
                var btn = b[idx];
                return btn && (btn.pressed || btn.value > 0.5);
            }
            if (down(0)) m |= 1;
            if (down(1)) m |= 2;
            if (down(2)) m |= 4;
            if (down(3)) m |= 8;
            if (down(4)) m |= 16;
            if (down(5)) m |= 32;
            if (down(8)) m |= 64;
            if (down(9)) m |= 128;
            if (down(12)) m |= 256;
            if (down(15)) m |= 512;
            if (down(13)) m |= 1024;
            if (down(14)) m |= 2048;
            HEAPU32[masksPtr + out] = m >>> 0;
            out++;
        }
        return out;
    }, GAMEPAD_MAX_HOST_SLOTS, axes, masks, host_ids);
    /* clang-format on */

    int indices[GAMEPAD_MAX_SLOTS];
    gamepad_sync_slots(&map, host_ids, count, reserved, indices);
    for (int slot = 0; slot < GAMEPAD_MAX_SLOTS; slot++) {
        const int i = indices[slot];
        if (i < 0) continue;
        slots[slot] = (GamepadSnapshot){1, axes[i * 4], axes[i * 4 + 1], axes[i * 4 + 2], axes[i * 4 + 3], masks[i]};
    }
}

static void poll_wasm_input(
    KeyStates* key_states, PointerState* pointer_state, InputRouter* input_router, RawInputState* raw_input,
    void* user_data
)
{
    (void)user_data;
    unsigned char effective_phys[PHYS_KEY_COUNT];
    for (int i = 0; i < PHYS_KEY_COUNT; i++) {
        effective_phys[i] = (wasm_phys_down[i] || wasm_phys_latch[i]) ? 1 : 0;
        wasm_phys_latch[i] = 0;
    }
    unsigned char kb_down[HUMAN_PAD_COUNT][KEY_COUNT] = {{0}};
    input_sample_keyboard(effective_phys, key_config_get_active(), kb_down);

    InputSourceFrame frame = {0};
    if (wasm_kb_present) {
        frame.present[INPUT_SRC_KEYBOARD_1] = 1;
        frame.present[INPUT_SRC_KEYBOARD_2] = 1;
        for (int k = 0; k < KEY_COUNT; k++) {
            frame.down[INPUT_SRC_KEYBOARD_1][k] = kb_down[0][k];
            frame.down[INPUT_SRC_KEYBOARD_2][k] = kb_down[1][k];
        }
        if (kb_down[0][KEY_HOME]) frame.pause_down = 1;
    }

    if (wasm_touch_present) {
        frame.present[INPUT_SRC_TOUCH] = 1;
        for (int k = 0; k < KEY_COUNT; k++) {
            frame.cancelled[INPUT_SRC_TOUCH][k] = wasm_virtual_cancelled[k];
            wasm_virtual_cancelled[k] = 0;
            if (wasm_virtual_down[k] || wasm_virtual_latch[k]) {
                frame.down[INPUT_SRC_TOUCH][k] = 1;
                wasm_virtual_latch[k] = 0;
                if (k == KEY_HOME) frame.pause_down = 1;
            }
        }
    }

    GamepadSnapshot gp_slots[GAMEPAD_MAX_SLOTS] = {0};
    poll_wasm_gamepads(gp_slots, input_router_reserved_gamepad_slots(input_router));
    int pad_cardinal[HUMAN_PAD_COUNT];
    for (int pad = 0; pad < HUMAN_PAD_COUNT; pad++) {
        pad_cardinal[pad] = app_pad_prefers_cardinal(&app_context, pad);
    }
    int any_gp_active = 0;
    int ordinal = 0;
    for (int i = 0; i < GAMEPAD_MAX_SLOTS; i++) {
        if (!gp_slots[i].connected) continue;
        InputSource src = (InputSource)(INPUT_SRC_GAMEPAD_0 + i);
        frame.present[src] = 1;
        int cardinal =
            input_router_gamepad_cardinal(input_router, input_router->routing_active ? i : ordinal, pad_cardinal);
        ordinal++;
        if (gamepad_sample_single(&gp_slots[i], cardinal, frame.down[src])) {
            any_gp_active = 1;
        }
        if (frame.down[src][KEY_HOME]) {
            frame.pause_down = 1;
        }
    }

    InputProfile profile = *input_profile_get_active();
    input_router_step(input_router, &frame, key_states, &profile);
    if (wasm_discard_primary_release) {
        for (int pad = 0; pad < HUMAN_PAD_COUNT; pad++) {
            const int routes_touch =
                input_router->routing_active ? input_router->pad_source[pad] == INPUT_SRC_TOUCH : pad == 0;
            if (routes_touch) key_states->released[pad][KEY_2] = 0;
        }
        wasm_discard_primary_release = 0;
    }
    input_profile_set_active(&profile);

    if (any_gp_active) unlock_web_audio();
    if (any_gp_active && !keep_touch_layout()) {
        /* clang-format off */
        EM_ASM({
            if (window.pnbOnExternalController) window.pnbOnExternalController();
        });
        /* clang-format on */
    }

    pointer_update(pointer_state, &wasm_pointer_buf, &app_context.screen);
    if (raw_input != NULL) {
        *raw_input = wasm_raw_buf;
    }
    raw_input_clear(&wasm_raw_buf);
}

static void wasm_frame(void)
{
    sync_canvas_size(1);

    if (wasm_phase == WASM_PHASE_LOAD_GAME) {
        double t0 = emscripten_get_now();
        if (app_init_game(&app_context, &app_config) != 0) {
            fprintf(stderr, "PNB: failed to initialize game assets\n");
            emscripten_cancel_main_loop();
            unregister_browser_callbacks();
            app_shutdown(&app_context);
            render_shutdown();
            /* clang-format off */
            EM_ASM({
                if (window.pnbOnError) {
                    window.pnbOnError(
                        "Pelin resurssien alustus epäonnistui.\nFailed to initialize game assets."
                    );
                }
            });
            /* clang-format on */
            return;
        }
        double elapsed_ms = emscripten_get_now() - t0;
        printf("PNB: loaded game assets in %.0f ms\n", elapsed_ms);
        wasm_phase = WASM_PHASE_RUNNING;
        notify_ui_state_if_changed();
        /* clang-format off */
        EM_ASM({
            if (window.pnbOnReady) window.pnbOnReady();
        });
        /* clang-format on */
        return;
    }

    unsigned int now_ms = (unsigned int)emscripten_get_now();
    int rendered = 0;
    int running = app_step_frame(&app_context, now_ms, poll_wasm_input, NULL, &rendered);
    if (!running) {
        emscripten_cancel_main_loop();
        unregister_browser_callbacks();
        app_shutdown(&app_context);
        render_shutdown();
        /* clang-format off */
        EM_ASM({
            if (window.pnbOnQuit) window.pnbOnQuit();
        });
        /* clang-format on */
        return;
    }

    notify_ui_state_if_changed();
}

static void apply_url_language_param(void)
{
    /* clang-format off */
    int lang_choice = EM_ASM_INT({
        try {
            var params = new URLSearchParams(window.location.search);
            var lang = (params.get("lang") || "").toLowerCase();
            if (lang === "en") return 2;
            if (lang === "fi") return 1;
        } catch (e) {
        }
        return 0;
    });
    /* clang-format on */
    if (lang_choice == 1) {
        i18n_set_language(LANG_FI);
    } else if (lang_choice == 2) {
        i18n_set_language(LANG_EN);
    }
}

EMSCRIPTEN_KEEPALIVE
void pnb_wasm_start(void)
{
    sync_canvas_size(0);

    EmscriptenWebGLContextAttributes attrs;
    emscripten_webgl_init_context_attributes(&attrs);
    attrs.alpha = EM_FALSE;
    attrs.depth = EM_TRUE;
    attrs.stencil = EM_TRUE;
    attrs.antialias = EM_TRUE;
    attrs.premultipliedAlpha = EM_FALSE;
    attrs.preserveDrawingBuffer = EM_FALSE;
    attrs.majorVersion = 1;
    attrs.minorVersion = 0;
    attrs.enableExtensionsByDefault = EM_FALSE;

    EMSCRIPTEN_WEBGL_CONTEXT_HANDLE ctx = emscripten_webgl_create_context("#canvas", &attrs);
    if (ctx <= 0) {
        // Retry without MSAA on constrained GPUs / software renderers.
        attrs.antialias = EM_FALSE;
        ctx = emscripten_webgl_create_context("#canvas", &attrs);
    }
    if (ctx <= 0) {
        fprintf(stderr, "PNB: failed to create WebGL context (%d)\n", (int)ctx);
        /* clang-format off */
        EM_ASM({
            if (window.pnbOnError) {
                window.pnbOnError(
                    "WebGL ei ole käytettävissä tässä selaimessa.\nWebGL is not available in this browser."
                );
            }
        });
        /* clang-format on */
        return;
    }

    emscripten_webgl_make_context_current(ctx);

    if (render_init() != 0) {
        fprintf(stderr, "PNB: failed to initialize render backend\n");
        /* clang-format off */
        EM_ASM({
            if (window.pnbOnError) {
                window.pnbOnError(
                    "WebGL-varjostimien alustus epäonnistui.\nFailed to initialize WebGL shaders."
                );
            }
        });
        /* clang-format on */
        return;
    }

    if (app_init_core(&app_context, &app_config, last_surface) != 0) {
        fprintf(stderr, "PNB: failed to initialize app core\n");
        app_shutdown(&app_context);
        render_shutdown();
        /* clang-format off */
        EM_ASM({
            if (window.pnbOnError) {
                window.pnbOnError(
                    "Pelin perustietojen lataus epäonnistui.\nFailed to load core game data."
                );
            }
        });
        /* clang-format on */
        return;
    }

    // Paint the native loading screen immediately while the next animation frame uploads 3D meshes.
    app_draw_loading(&app_context);
    /* clang-format off */
    EM_ASM({
        if (window.pnbOnCanvasVisible) window.pnbOnCanvasVisible();
    });
    /* clang-format on */

    emscripten_set_keydown_callback(EMSCRIPTEN_EVENT_TARGET_WINDOW, NULL, EM_FALSE, on_key_down);
    emscripten_set_keyup_callback(EMSCRIPTEN_EVENT_TARGET_WINDOW, NULL, EM_FALSE, on_key_up);
    emscripten_set_mousedown_callback("#canvas", NULL, EM_FALSE, on_pointer_gesture);
    emscripten_set_touchstart_callback(EMSCRIPTEN_EVENT_TARGET_WINDOW, NULL, EM_FALSE, on_touch_gesture);
    emscripten_set_blur_callback(EMSCRIPTEN_EVENT_TARGET_WINDOW, NULL, EM_FALSE, on_window_blur);
    emscripten_set_visibilitychange_callback(NULL, EM_FALSE, on_visibility_change);
    emscripten_set_resize_callback(EMSCRIPTEN_EVENT_TARGET_WINDOW, NULL, EM_FALSE, on_window_resize);
    emscripten_set_webglcontextlost_callback("#canvas", NULL, EM_FALSE, on_webgl_context_lost);

    wasm_phase = WASM_PHASE_LOAD_GAME;
    emscripten_set_main_loop(wasm_frame, 0, 0);
}

int main(int argc, char* argv[])
{
    app_parse_args(argc, argv, &app_config);
    apply_url_language_param();

    // Mount IndexedDB-backed /saves for persistent Season progress, falling back smoothly to MEMFS
    // if IndexedDB is blocked (e.g. strict private browsing).
    /* clang-format off */
    EM_ASM({
        Module._pnb_idbfs_ready = false;
        var started = false;
        var boot = function() {
            if (started) return;
            started = true;
            _pnb_wasm_start();
        };
        try {
            try {
                FS.mkdir("/saves");
            } catch (e) {
            }
            if (typeof IDBFS !== "undefined") {
                FS.mount(IDBFS, {}, "/saves");
                var fallbackTimer = setTimeout(function() {
                    console.warn("PNB: IndexedDB save sync timed out, continuing with session memory.");
                    boot();
                }, 4000);
                FS.syncfs(true, function(err) {
                    clearTimeout(fallbackTimer);
                    if (err) {
                        console.warn("PNB: IndexedDB save sync unavailable, using session memory:", err);
                    } else {
                        Module._pnb_idbfs_ready = true;
                    }
                    boot();
                });
                return;
            }
        } catch (e) {
            console.warn("PNB: IDBFS mount unavailable, using session memory:", e);
        }
        boot();
    });
    /* clang-format on */

    return 0;
}
