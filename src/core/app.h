#ifndef APP_H
#define APP_H

// Platform-independent application lifecycle and fixed-timestep frame stepper.
// No GLFW or OpenGL headers cross this module: desktop (main.c) and browser/WASM
// (web/main_wasm.c) hosts are thin wrappers that supply windowing, timing, and input polling.

#include "ai/ai_memory.h"
#include "body.h"
#include "client_input.h"
#include "field.h"
#include "fixtures.h"
#include "game_screen.h"
#include "host_input.h"
#include "i18n.h"
#include "input_profile.h"
#include "input_router.h"
#include "key_config.h"
#include "key_states.h"
#include "menu_types.h"
#include "player_view.h"
#include "pointer_state.h"
#include "raw_input.h"
#include "render.h"
#include "resource_manager.h"
#include "rules_state.h"
#include "session.h"
#include "soundscape.h"
#include "stadium.h"
#include "tick_outputs.h"

#define APP_MAX_FRAME_TIME_MS 250u

typedef struct {
    unsigned int seed; // the app's random stream: the host's choice, so a tool can replay a session exactly
    int fullscreen;
    int sound_enabled;
    int debug_state_enabled;
    const char* debug_state_path;
    int has_language;
    Language language;
    FixtureRequest fixture;
} AppConfig;

typedef struct {
    MenuData menu_data;
    StateInfo state_info;
    MatchSession match;
    ClientInputState client_input;
    AIControllerState ai_controller;
    HudState hud;
    MatchSceneState match_scene;
    BodyData bodies; // read once at start-up, lent to the renderer and the match screen
    Stadium stadium;
    SoundscapeState soundscape;
    GameRulesState rules;
    GameConclusion game_conclusion;
    MenuInfo menu_info;
    KeyStates key_states;
    PointerState pointer_state;
    InputRouter input_router;
    KeyBindings key_bindings;
    InputProfile input_profile;
    Language language;
    RawInputState raw_input;
    FieldPositions field_positions;
    ScreenGeometry screen; // derived from the host's surface whenever it changes
    ResourceManager* resource_manager;

    // A held touch Action 1 whose meaning changed under it (Swing and Skip share the key) is forgotten until it lifts.
    int touch_primary_meant_skip;
    int touch_primary_forgotten;
    int gamepad_active; // a gamepad gave input past its deadzone in the last tick

    unsigned int rng_seed;
    unsigned int current_time_ms;
    unsigned int accumulator_ms;
    int time_initialized;
    float menu_backdrop_seconds;
} AppContext;

// A host's side of one tick: fill `input` with what its devices say. The app does the rest.
typedef void (*AppInputPollFn)(HostInput* input, const HostInputRequest* request, void* user_data);

// Read-only presentation context derived from AppContext for host shells (e.g. mobile touch overlay)
// so button labels and cardinal/diagonal D-pad snapping adapt to the active screen and phase.
typedef enum {
    APP_UI_CTX_MENU = 0,
    APP_UI_CTX_HUTUNKEITTO_GRIP = 1,
    APP_UI_CTX_HUTUNKEITTO_CHOICE = 2,
    APP_UI_CTX_BATTING = 3,
    APP_UI_CTX_BATTING_SELECT = 4,
    APP_UI_CTX_BATTING_WALK = 5,
    APP_UI_CTX_FIELDING_PITCH = 6,
    APP_UI_CTX_FIELDING_THROW = 7,
    APP_UI_CTX_FIELDING_CHASE = 8,
    APP_UI_CTX_WATCHING = 9,
    APP_UI_CTX_PAUSED = 10,
    APP_UI_CTX_FIELDING_DROP = 11,
    APP_UI_CTX_RETURN = 12,
} AppUiContext;

// Read-only view the app projects for its host (window title, touch deck, keyboard shortcut filtering).
// Hosts read this instead of reaching inside AppContext.
typedef struct {
    AppUiContext ui_context;
    AppUiContext touch_ui_context;
    Language language;
    int touch_seated;
    int keep_touch_layout;
    int capturing_raw_input;
    int gamepad_active;
    const char* screen_title;
} AppHostView;

void app_parse_args(int argc, char* argv[], AppConfig* config);
int app_init_core(AppContext* app, const AppConfig* config, ScreenSurface surface);
void app_draw_loading(AppContext* app);
int app_init_game(AppContext* app, const AppConfig* config);

// The host's screen changed: its size, or how many of its pixels make a reference pixel.
void app_on_resize(AppContext* app, ScreenSurface surface);
void app_on_focus_lost(AppContext* app);
AppUiContext app_get_ui_context(const AppContext* app);
int app_pad_prefers_cardinal(const AppContext* app, int pad_index);
AppHostView app_host_view(const AppContext* app);
int app_is_bound_game_key(const AppContext* app, PhysicalKey key);
void app_frame_to_point(const AppContext* app, float x, float y, float* out_norm_x, float* out_norm_y);

// Advance simulation at fixed 50 Hz (clamping frame-time spikes) and render once.
// Sets *out_rendered = 1 if a frame was drawn. Returns 1 to continue running, 0 to quit.
int app_step_frame(AppContext* app, unsigned int now_ms, AppInputPollFn poll_input, void* user_data, int* out_rendered);

int app_shutdown(AppContext* app);

#endif /* APP_H */
