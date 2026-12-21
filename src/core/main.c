/*
    Desktop GLFW host entry point.
    Owns window/context creation, HiDPI framebuffer resize & focus-loss callbacks, vsync +
    fallback frame pacing, and the desktop event loop. All game/app logic lives in app.c and
    all OpenGL calls live in render.c so other hosts (e.g. Emscripten/WASM) stay thin wrappers.
*/

#include <stdio.h>
#include <stdlib.h>

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

#include "app.h"
#include "gamepad.h"
#include "input.h"
#include "input_profile.h"
#include "key_config.h"
#include "platform.h"
#include "pointer.h"
#include "raw_input.h"
#include "render.h"
#include "version.h"

static AppContext app_context;
static PointerInputBuffer glfw_pointer_buf;
static RawInputState glfw_raw_buf;
static unsigned char glfw_captured_keys[GLFW_KEY_LAST + 1];

static int physical_key_to_glfw(PhysicalKey key)
{
    if (key >= PHYS_KEY_A && key <= PHYS_KEY_Z) {
        return GLFW_KEY_A + (int)(key - PHYS_KEY_A);
    }
    if (key >= PHYS_KEY_0 && key <= PHYS_KEY_9) {
        return GLFW_KEY_0 + (int)(key - PHYS_KEY_0);
    }
    if (key >= PHYS_KEY_F1 && key <= PHYS_KEY_F12) {
        return GLFW_KEY_F1 + (int)(key - PHYS_KEY_F1);
    }

    switch (key) {
    case PHYS_KEY_UP:
        return GLFW_KEY_UP;
    case PHYS_KEY_DOWN:
        return GLFW_KEY_DOWN;
    case PHYS_KEY_LEFT:
        return GLFW_KEY_LEFT;
    case PHYS_KEY_RIGHT:
        return GLFW_KEY_RIGHT;
    case PHYS_KEY_ENTER:
        return GLFW_KEY_ENTER;
    case PHYS_KEY_SPACE:
        return GLFW_KEY_SPACE;
    case PHYS_KEY_TAB:
        return GLFW_KEY_TAB;
    case PHYS_KEY_BACKSPACE:
        return GLFW_KEY_BACKSPACE;
    case PHYS_KEY_ESCAPE:
        return GLFW_KEY_ESCAPE;
    case PHYS_KEY_LEFT_SHIFT:
        return GLFW_KEY_LEFT_SHIFT;
    case PHYS_KEY_RIGHT_SHIFT:
        return GLFW_KEY_RIGHT_SHIFT;
    case PHYS_KEY_LEFT_CTRL:
        return GLFW_KEY_LEFT_CONTROL;
    case PHYS_KEY_RIGHT_CTRL:
        return GLFW_KEY_RIGHT_CONTROL;
    case PHYS_KEY_LEFT_ALT:
        return GLFW_KEY_LEFT_ALT;
    case PHYS_KEY_RIGHT_ALT:
        return GLFW_KEY_RIGHT_ALT;
    case PHYS_KEY_COMMA:
        return GLFW_KEY_COMMA;
    case PHYS_KEY_PERIOD:
        return GLFW_KEY_PERIOD;
    case PHYS_KEY_SLASH:
        return GLFW_KEY_SLASH;
    case PHYS_KEY_SEMICOLON:
        return GLFW_KEY_SEMICOLON;
    case PHYS_KEY_APOSTROPHE:
        return GLFW_KEY_APOSTROPHE;
    case PHYS_KEY_MINUS:
        return GLFW_KEY_MINUS;
    case PHYS_KEY_EQUAL:
        return GLFW_KEY_EQUAL;
    case PHYS_KEY_LEFT_BRACKET:
        return GLFW_KEY_LEFT_BRACKET;
    case PHYS_KEY_RIGHT_BRACKET:
        return GLFW_KEY_RIGHT_BRACKET;
    case PHYS_KEY_BACKSLASH:
        return GLFW_KEY_BACKSLASH;
    case PHYS_KEY_GRAVE:
        return GLFW_KEY_GRAVE_ACCENT;
    default:
        return GLFW_KEY_UNKNOWN;
    }
}

static void sample_glfw_key(GLFWwindow* window, PhysicalKey key, unsigned char phys_down[PHYS_KEY_COUNT])
{
    if (key <= PHYS_KEY_NONE || key >= PHYS_KEY_COUNT) return;
    int glfw_key = physical_key_to_glfw(key);
    if (glfw_key != GLFW_KEY_UNKNOWN && !glfw_captured_keys[glfw_key] && glfwGetKey(window, glfw_key) == GLFW_PRESS) {
        phys_down[key] = 1;
    } else if (key == PHYS_KEY_ENTER && !glfw_captured_keys[GLFW_KEY_KP_ENTER] &&
               glfwGetKey(window, GLFW_KEY_KP_ENTER) == GLFW_PRESS) {
        phys_down[key] = 1;
    }
}

// The window's surface: its framebuffer, and GLFW's content scale as pixels per reference pixel. The content scale is
// the platform's own size for the eye (Windows' display scale, Xft.dpi on X11, the output scale under Wayland or
// macOS), so it holds whether window coordinates are framebuffer pixels or logical ones.
static ScreenSurface glfw_surface(GLFWwindow* window)
{
    ScreenSurface surface = {0};
    glfwGetFramebufferSize(window, &surface.width_px, &surface.height_px);
    float scale_y = 0.0f;
    glfwGetWindowContentScale(window, &surface.px_per_reference, &scale_y);
    return surface;
}

static void on_framebuffer_size(GLFWwindow* window, int width, int height)
{
    (void)width;
    (void)height;
    app_on_resize(&app_context, glfw_surface(window));
}

static void on_content_scale(GLFWwindow* window, float scale_x, float scale_y)
{
    (void)scale_x;
    (void)scale_y;
    app_on_resize(&app_context, glfw_surface(window));
}

static PhysicalKey glfw_to_physical_key(int key)
{
    if (key >= GLFW_KEY_A && key <= GLFW_KEY_Z) {
        return (PhysicalKey)(PHYS_KEY_A + (key - GLFW_KEY_A));
    }
    if (key >= GLFW_KEY_0 && key <= GLFW_KEY_9) {
        return (PhysicalKey)(PHYS_KEY_0 + (key - GLFW_KEY_0));
    }
    if (key >= GLFW_KEY_F1 && key <= GLFW_KEY_F12) {
        return (PhysicalKey)(PHYS_KEY_F1 + (key - GLFW_KEY_F1));
    }
    switch (key) {
    case GLFW_KEY_UP:
        return PHYS_KEY_UP;
    case GLFW_KEY_DOWN:
        return PHYS_KEY_DOWN;
    case GLFW_KEY_LEFT:
        return PHYS_KEY_LEFT;
    case GLFW_KEY_RIGHT:
        return PHYS_KEY_RIGHT;
    case GLFW_KEY_ENTER:
    case GLFW_KEY_KP_ENTER:
        return PHYS_KEY_ENTER;
    case GLFW_KEY_SPACE:
        return PHYS_KEY_SPACE;
    case GLFW_KEY_TAB:
        return PHYS_KEY_TAB;
    case GLFW_KEY_BACKSPACE:
        return PHYS_KEY_BACKSPACE;
    case GLFW_KEY_ESCAPE:
        return PHYS_KEY_ESCAPE;
    case GLFW_KEY_LEFT_SHIFT:
        return PHYS_KEY_LEFT_SHIFT;
    case GLFW_KEY_RIGHT_SHIFT:
        return PHYS_KEY_RIGHT_SHIFT;
    case GLFW_KEY_LEFT_CONTROL:
        return PHYS_KEY_LEFT_CTRL;
    case GLFW_KEY_RIGHT_CONTROL:
        return PHYS_KEY_RIGHT_CTRL;
    case GLFW_KEY_LEFT_ALT:
        return PHYS_KEY_LEFT_ALT;
    case GLFW_KEY_RIGHT_ALT:
        return PHYS_KEY_RIGHT_ALT;
    case GLFW_KEY_COMMA:
        return PHYS_KEY_COMMA;
    case GLFW_KEY_PERIOD:
        return PHYS_KEY_PERIOD;
    case GLFW_KEY_SLASH:
        return PHYS_KEY_SLASH;
    case GLFW_KEY_SEMICOLON:
        return PHYS_KEY_SEMICOLON;
    case GLFW_KEY_APOSTROPHE:
        return PHYS_KEY_APOSTROPHE;
    case GLFW_KEY_MINUS:
        return PHYS_KEY_MINUS;
    case GLFW_KEY_EQUAL:
        return PHYS_KEY_EQUAL;
    case GLFW_KEY_LEFT_BRACKET:
        return PHYS_KEY_LEFT_BRACKET;
    case GLFW_KEY_RIGHT_BRACKET:
        return PHYS_KEY_RIGHT_BRACKET;
    case GLFW_KEY_BACKSLASH:
        return PHYS_KEY_BACKSLASH;
    case GLFW_KEY_GRAVE_ACCENT:
        return PHYS_KEY_GRAVE;
    default:
        return PHYS_KEY_NONE;
    }
}

static void on_glfw_key(GLFWwindow* window, int key, int scancode, int action, int mods)
{
    (void)window;
    (void)scancode;
    (void)mods;
    if (key >= 0 && key <= GLFW_KEY_LAST) {
        // A key captured by a modal stays out of menu input until it is released.
        if (action == GLFW_RELEASE) glfw_captured_keys[key] = 0;
        if (action == GLFW_PRESS) glfw_captured_keys[key] = app_is_capturing_raw_input(&app_context);
    }
    if (action == GLFW_PRESS || action == GLFW_REPEAT) {
        PhysicalKey pk = glfw_to_physical_key(key);
        if (action == GLFW_PRESS) {
            raw_input_push_key(&glfw_raw_buf, pk);
        } else if (pk == PHYS_KEY_BACKSPACE) {
            glfw_raw_buf.backspace_pressed = 1;
        }
    }
}

static void on_glfw_char(GLFWwindow* window, unsigned int codepoint)
{
    (void)window;
    raw_input_push_codepoint(&glfw_raw_buf, codepoint);
}

static void on_window_focus(GLFWwindow* window, int focused)
{
    (void)window;
    if (focused == GLFW_FALSE) {
        pointer_buffer_reset(&glfw_pointer_buf);
        raw_input_clear(&glfw_raw_buf);
        app_on_focus_lost(&app_context);
    }
}

static int glfw_cursor_norm(GLFWwindow* window, double xpos, double ypos, float* out_nx, float* out_ny)
{
    int win_w = 0;
    int win_h = 0;
    glfwGetWindowSize(window, &win_w, &win_h);
    if (win_w <= 0 || win_h <= 0) return 0;
    *out_nx = (float)(xpos / (double)win_w);
    *out_ny = (float)(ypos / (double)win_h);
    return 1;
}

static void on_cursor_pos(GLFWwindow* window, double xpos, double ypos)
{
    float nx = 0.0f;
    float ny = 0.0f;
    if (glfw_cursor_norm(window, xpos, ypos, &nx, &ny)) {
        pointer_buffer_move(&glfw_pointer_buf, nx, ny, POINTER_KIND_MOUSE);
    }
}

static void on_cursor_enter(GLFWwindow* window, int entered)
{
    (void)window;
    if (!entered) {
        pointer_buffer_leave(&glfw_pointer_buf);
    }
}

static void on_mouse_button(GLFWwindow* window, int button, int action, int mods)
{
    (void)mods;
    if (button != GLFW_MOUSE_BUTTON_LEFT) return;

    double xpos = 0.0;
    double ypos = 0.0;
    glfwGetCursorPos(window, &xpos, &ypos);
    float nx = 0.0f;
    float ny = 0.0f;
    if (!glfw_cursor_norm(window, xpos, ypos, &nx, &ny)) return;

    if (action == GLFW_PRESS) {
        pointer_buffer_press(&glfw_pointer_buf, nx, ny, POINTER_KIND_MOUSE);
    } else if (action == GLFW_RELEASE) {
        pointer_buffer_release(&glfw_pointer_buf, nx, ny, POINTER_KIND_MOUSE);
    }
}

static void on_scroll(GLFWwindow* window, double xoffset, double yoffset)
{
    (void)window;
    (void)xoffset;
    pointer_buffer_scroll(&glfw_pointer_buf, (float)(-yoffset * 96.0));
}

static void poll_glfw_gamepads(GamepadSnapshot slots[GAMEPAD_MAX_SLOTS], unsigned int reserved)
{
    static GamepadSlotMap map;
    int host_ids[GLFW_JOYSTICK_LAST - GLFW_JOYSTICK_1 + 1];
    int count = 0;
    for (int jid = GLFW_JOYSTICK_1; jid <= GLFW_JOYSTICK_LAST; jid++) {
        if (glfwJoystickIsGamepad(jid)) host_ids[count++] = jid + 1;
    }
    int indices[GAMEPAD_MAX_SLOTS];
    gamepad_sync_slots(&map, host_ids, count, reserved, indices);
    for (int slot = 0; slot < GAMEPAD_MAX_SLOTS; slot++) {
        if (indices[slot] < 0) continue;
        GLFWgamepadstate gs;
        if (!glfwGetGamepadState(host_ids[indices[slot]] - 1, &gs)) continue;

        GamepadSnapshot snap = {0};
        snap.connected = 1;
        snap.left_x = gs.axes[GLFW_GAMEPAD_AXIS_LEFT_X];
        snap.left_y = gs.axes[GLFW_GAMEPAD_AXIS_LEFT_Y];
        snap.right_x = gs.axes[GLFW_GAMEPAD_AXIS_RIGHT_X];
        snap.right_y = gs.axes[GLFW_GAMEPAD_AXIS_RIGHT_Y];

        if (gs.buttons[GLFW_GAMEPAD_BUTTON_A] == GLFW_PRESS) snap.buttons |= GAMEPAD_BTN_SOUTH;
        if (gs.buttons[GLFW_GAMEPAD_BUTTON_B] == GLFW_PRESS) snap.buttons |= GAMEPAD_BTN_EAST;
        if (gs.buttons[GLFW_GAMEPAD_BUTTON_X] == GLFW_PRESS) snap.buttons |= GAMEPAD_BTN_WEST;
        if (gs.buttons[GLFW_GAMEPAD_BUTTON_Y] == GLFW_PRESS) snap.buttons |= GAMEPAD_BTN_NORTH;
        if (gs.buttons[GLFW_GAMEPAD_BUTTON_LEFT_BUMPER] == GLFW_PRESS) snap.buttons |= GAMEPAD_BTN_LB;
        if (gs.buttons[GLFW_GAMEPAD_BUTTON_RIGHT_BUMPER] == GLFW_PRESS) snap.buttons |= GAMEPAD_BTN_RB;
        if (gs.buttons[GLFW_GAMEPAD_BUTTON_BACK] == GLFW_PRESS) snap.buttons |= GAMEPAD_BTN_BACK;
        if (gs.buttons[GLFW_GAMEPAD_BUTTON_START] == GLFW_PRESS) snap.buttons |= GAMEPAD_BTN_START;
        if (gs.buttons[GLFW_GAMEPAD_BUTTON_DPAD_UP] == GLFW_PRESS) snap.buttons |= GAMEPAD_BTN_DPAD_UP;
        if (gs.buttons[GLFW_GAMEPAD_BUTTON_DPAD_RIGHT] == GLFW_PRESS) snap.buttons |= GAMEPAD_BTN_DPAD_RIGHT;
        if (gs.buttons[GLFW_GAMEPAD_BUTTON_DPAD_DOWN] == GLFW_PRESS) snap.buttons |= GAMEPAD_BTN_DPAD_DOWN;
        if (gs.buttons[GLFW_GAMEPAD_BUTTON_DPAD_LEFT] == GLFW_PRESS) snap.buttons |= GAMEPAD_BTN_DPAD_LEFT;

        slots[slot] = snap;
    }
}

static void poll_glfw_input(
    KeyStates* key_states, PointerState* pointer_state, InputRouter* input_router, RawInputState* raw_input,
    void* user_data
)
{
    GLFWwindow* window = user_data;
    const KeyBindings* bindings = key_config_get_active();
    unsigned char phys_down[PHYS_KEY_COUNT] = {0};

    if (!app_is_capturing_raw_input(&app_context)) {
        for (int pad = 0; pad < HUMAN_PAD_COUNT; pad++) {
            const PadBindings* b = &bindings->pads[pad];
            sample_glfw_key(window, b->up, phys_down);
            sample_glfw_key(window, b->down, phys_down);
            sample_glfw_key(window, b->left, phys_down);
            sample_glfw_key(window, b->right, phys_down);
            sample_glfw_key(window, b->action, phys_down);
            sample_glfw_key(window, b->second_action, phys_down);
            sample_glfw_key(window, b->strafe_left, phys_down);
            sample_glfw_key(window, b->strafe_right, phys_down);
        }
        sample_glfw_key(window, bindings->pause, phys_down);
    }

    unsigned char kb_down[HUMAN_PAD_COUNT][KEY_COUNT] = {{0}};
    input_sample_keyboard(phys_down, bindings, kb_down);

    InputSourceFrame frame = {0};
    frame.present[INPUT_SRC_KEYBOARD_1] = 1;
    frame.present[INPUT_SRC_KEYBOARD_2] = 1;
    for (int k = 0; k < KEY_COUNT; k++) {
        frame.down[INPUT_SRC_KEYBOARD_1][k] = kb_down[0][k];
        frame.down[INPUT_SRC_KEYBOARD_2][k] = kb_down[1][k];
    }
    frame.pause_down = kb_down[0][KEY_HOME];

    GamepadSnapshot gp_slots[GAMEPAD_MAX_SLOTS] = {0};
    poll_glfw_gamepads(gp_slots, input_router_reserved_gamepad_slots(input_router));
    int pad_cardinal[HUMAN_PAD_COUNT];
    for (int pad = 0; pad < HUMAN_PAD_COUNT; pad++) {
        pad_cardinal[pad] = app_pad_prefers_cardinal(&app_context, pad);
    }
    int ordinal = 0;
    for (int i = 0; i < GAMEPAD_MAX_SLOTS; i++) {
        if (!gp_slots[i].connected) continue;
        InputSource src = (InputSource)(INPUT_SRC_GAMEPAD_0 + i);
        frame.present[src] = 1;
        int cardinal =
            input_router_gamepad_cardinal(input_router, input_router->routing_active ? i : ordinal, pad_cardinal);
        ordinal++;
        gamepad_sample_single(&gp_slots[i], cardinal, frame.down[src]);
        if (frame.down[src][KEY_HOME]) {
            frame.pause_down = 1;
        }
    }

    InputProfile profile = *input_profile_get_active();
    input_router_step(input_router, &frame, key_states, &profile);
    input_profile_set_active(&profile);

    pointer_update(pointer_state, &glfw_pointer_buf, &app_context.screen);
    if (raw_input != NULL) {
        *raw_input = glfw_raw_buf;
    }
    raw_input_clear(&glfw_raw_buf);
}

static GLFWwindow* create_glfw_window(int fullscreen, int samples, int* out_refresh_rate)
{
    GLFWmonitor* monitor = glfwGetPrimaryMonitor();
    const GLFWvidmode* mode = (monitor != NULL) ? glfwGetVideoMode(monitor) : NULL;

    int mon_w = (mode != NULL && mode->width > 0) ? mode->width : 1280;
    int mon_h = (mode != NULL && mode->height > 0) ? mode->height : 720;
    *out_refresh_rate = (mode != NULL && mode->refreshRate > 0) ? mode->refreshRate : 60;

    glfwDefaultWindowHints();
    glfwWindowHint(GLFW_STENCIL_BITS, 8);
    glfwWindowHint(GLFW_SAMPLES, samples);
    glfwWindowHint(GLFW_RESIZABLE, fullscreen ? GLFW_FALSE : GLFW_TRUE);
    if (fullscreen) {
        glfwWindowHint(GLFW_DECORATED, GLFW_FALSE);
    }

    int width = fullscreen ? mon_w : (int)(mon_w * 0.75);
    int height = fullscreen ? mon_h : (int)(mon_h * 0.75);
    GLFWwindow* window = glfwCreateWindow(width, height, PNB_WINDOW_TITLE, fullscreen ? monitor : NULL, NULL);
    return window;
}

static int init_desktop_window(GLFWwindow** out_window, int fullscreen, ScreenSurface* out_surface, int* out_hz)
{
    if (!glfwInit()) {
        fprintf(stderr, "Failed to initialize GLFW\n");
        return -1;
    }

    // Prefer 4x MSAA, falling back to 0 samples on older OpenGL 2.1 GPUs or software renderers.
    GLFWwindow* window = create_glfw_window(fullscreen, 4, out_hz);
    if (window == NULL) {
        window = create_glfw_window(fullscreen, 0, out_hz);
    }
    if (window == NULL) {
        fprintf(stderr, "Failed to open GLFW window\n");
        glfwTerminate();
        return -1;
    }

    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);

    *out_surface = glfw_surface(window);
    glfwSetFramebufferSizeCallback(window, on_framebuffer_size);
    glfwSetWindowContentScaleCallback(window, on_content_scale);
    glfwSetWindowFocusCallback(window, on_window_focus);
    glfwSetCursorPosCallback(window, on_cursor_pos);
    glfwSetCursorEnterCallback(window, on_cursor_enter);
    glfwSetMouseButtonCallback(window, on_mouse_button);
    glfwSetScrollCallback(window, on_scroll);
    glfwSetKeyCallback(window, on_glfw_key);
    glfwSetCharCallback(window, on_glfw_char);
    pointer_buffer_reset(&glfw_pointer_buf);
    raw_input_clear(&glfw_raw_buf);

    if (render_init() != 0) {
        fprintf(stderr, "Failed to initialize render backend\n");
        glfwDestroyWindow(window);
        glfwTerminate();
        return -1;
    }

    *out_window = window;
    return 0;
}

static const char* visual_screen_title(const AppContext* app)
{
    if (app->state_info.screen == SCREEN_GAME) return app->state_info.paused ? "PNB: pause" : "PNB: match";
    if (app->state_info.screen != SCREEN_MAIN_MENU) return PNB_WINDOW_TITLE;

    const MenuData* menu = &app->menu_data;
    switch (menu->stage) {
    case MENU_STAGE_FRONT:
        return "PNB: front";
    case MENU_STAGE_MATCHUP:
        return menu->matchup.contest ? "PNB: contest-matchup" : "PNB: matchup";
    case MENU_STAGE_SIDE_SELECT:
        return "PNB: side-select";
    case MENU_STAGE_BATTING_ORDER:
        return "PNB: batting-order";
    case MENU_STAGE_CONTEST_LINE_UP:
        return "PNB: contest-line-up";
    case MENU_STAGE_HUTUNKEITTO:
        return menu->hutunkeitto.paused ? "PNB: toss-pause" : "PNB: toss";
    case MENU_STAGE_PERIOD_SUMMARY:
        return "PNB: period-summary";
    case MENU_STAGE_GAME_OVER:
        return "PNB: game-over";
    case MENU_STAGE_SEASON:
        switch (menu->season_menu.screen) {
        case SEASON_SCREEN_ENTRY:
            return "PNB: season-entry";
        case SEASON_SCREEN_SETUP:
            return "PNB: season-setup";
        case SEASON_SCREEN_PICK_CLUBS:
            return "PNB: season-pick-clubs";
        case SEASON_SCREEN_HUB:
            return "PNB: season-hub";
        case SEASON_SCREEN_CEREMONY:
            return "PNB: season-ceremony";
        case SEASON_SCREEN_LOAD:
            return "PNB: season-load";
        case SEASON_SCREEN_SAVE:
            return "PNB: season-save";
        case SEASON_SCREEN_CHAMPIONS:
            return "PNB: season-champions";
        }
        break;
    case MENU_STAGE_CLUBS:
        return "PNB: clubs";
    case MENU_STAGE_CONTROLS:
        return "PNB: controls";
    case MENU_STAGE_HELP:
        return "PNB: help";
    }
    return PNB_WINDOW_TITLE;
}

int main(int argc, char* argv[])
{
    AppConfig config;
    app_parse_args(argc, argv, &config);

    GLFWwindow* window = NULL;
    ScreenSurface surface = {0};
    int refresh_rate = 60;
    if (init_desktop_window(&window, config.fullscreen, &surface, &refresh_rate) != 0) {
        return -1;
    }

    if (app_init_core(&app_context, &config, surface) != 0) {
        app_shutdown(&app_context);
        render_shutdown();
        glfwDestroyWindow(window);
        glfwTerminate();
        return -1;
    }

    // Present the loading screen before eager-loading all 3D game meshes.
    app_draw_loading(&app_context);
    glfwSwapBuffers(window);

    if (app_init_game(&app_context, &config) != 0) {
        app_shutdown(&app_context);
        render_shutdown();
        glfwDestroyWindow(window);
        glfwTerminate();
        return -1;
    }

    // Primary frame pacing is hardware vsync (glfwSwapInterval(1)). When a driver overrides vsync off
    // or under software rendering, sleep just under the refresh period so CPU/GPU do not busy-spin
    // while still waking ahead of vblank whenever vsync is active.
    const double min_frame_sec = 1.0 / ((double)refresh_rate * 1.15);

    const int trace_screens = (getenv("PNB_VISUAL_TRACE") != NULL);
    const char* last_title = NULL;
    int running = 1;
    while (running && !glfwWindowShouldClose(window)) {
        glfwPollEvents();
        if (glfwWindowShouldClose(window)) {
            break;
        }

        double frame_start = glfwGetTime();
        unsigned int now_ms = (unsigned int)(frame_start * 1000.0);

        int rendered = 0;
        running = app_step_frame(&app_context, now_ms, poll_glfw_input, window, &rendered);
        if (rendered) {
            glfwSwapBuffers(window);
            if (trace_screens) {
                const char* title = visual_screen_title(&app_context);
                if (title != last_title) {
                    glfwSetWindowTitle(window, title);
                    last_title = title;
                }
            }
        }

        double elapsed = glfwGetTime() - frame_start;
        if (elapsed < min_frame_sec) {
            unsigned int sleep_ms = (unsigned int)((min_frame_sec - elapsed) * 1000.0);
            if (sleep_ms > 0) {
                platform_sleep_ms(sleep_ms);
            }
        }
    }

    int shutdown_result = app_shutdown(&app_context);
    render_shutdown();
    glfwDestroyWindow(window);
    glfwTerminate();

    return (shutdown_result == 0) ? 0 : -1;
}
