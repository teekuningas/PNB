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
#include "touch_deck.h"

#define APP_MAX_FRAME_TIME_MS 250u

// When the touch deck shows: once a finger touches the screen, until a key or a gamepad is used; from the start on a
// device whose first input is touch; or as a person or a tool insists.
typedef enum { DECK_WHEN_TOUCHED, DECK_FROM_THE_START, DECK_ALWAYS, DECK_NEVER } DeckUse;

typedef struct {
    unsigned int seed; // the app's random stream: the host's choice, so a tool can replay a session exactly
    int fullscreen;
    int sound_enabled;
    DeckUse deck_use;
    int debug_state_enabled;
    const char* debug_state_path;
    int has_language;
    Language language;
    int disable_resume; // 1 for tests/tools so local resume.bin never redirects boot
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

    // The touch deck: when it shows, whether a finger was the last thing used, and what the fingers hold.
    DeckUse deck_use;
    int touch_in_use;
    HostFullscreen fullscreen;
    int fullscreen_held; // mouse currently pressing the fullscreen button
    TouchDeck deck;
    int gamepad_active; // a gamepad gave input past its deadzone in the last tick
    unsigned char field_keys[PHYS_KEY_COUNT]; // keys that went down while a field took keys, until they lift

    unsigned int rng_seed;
    unsigned int current_time_ms;
    unsigned int accumulator_ms;
    int time_initialized;
    float menu_backdrop_seconds;
    int resume_enabled; // 1 unless fixture or disable_resume suppressed local match recovery
    int resume_settled_saved; // 1 while the current quiet between-pitch moment is already saved
} AppContext;

// A host's side of one tick: fill `input` with what its devices say. The app does the rest.
typedef void (*AppInputPollFn)(HostInput* input, const HostInputRequest* request, void* user_data);

// Read-only view the app projects for its host (window title, keyboard shortcut filtering, the fullscreen button).
// Hosts read this instead of reaching inside AppContext.
typedef struct {
    AppUiContext ui_context;
    int capturing_raw_input;
    int gamepad_active;
    const char* screen_title;
    float reference_per_unit; // how big a unit of the picture looks, for tools that measure it
    ScreenRect frame; // the picture in units, and the part of it nothing of the device covers, for the same tools
    ScreenRect safe;
    ScreenRect fullscreen_button; // in fractions of the surface; empty when none is drawn
} AppHostView;

void app_parse_args(int argc, char* argv[], AppConfig* config);
int app_init_core(AppContext* app, const AppConfig* config, ScreenSurface surface);
void app_draw_loading(AppContext* app);
int app_init_game(AppContext* app, const AppConfig* config);

// The host's screen changed: its size, or how many of its pixels make a reference pixel.
void app_on_resize(AppContext* app, ScreenSurface surface);
void app_on_focus_lost(AppContext* app);
// Called when the browser tab or app is backgrounded/hidden: pauses and checkpoints an active human match.
void app_on_suspend(AppContext* app);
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
