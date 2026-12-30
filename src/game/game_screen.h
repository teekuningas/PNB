#ifndef GAME_SCREEN_H
#define GAME_SCREEN_H

#include "field.h"
#include "i18n.h"
#include "pointer_state.h"
#include "render.h"
#include "tick_outputs.h"
#include "team_data.h"
#include "rules_state.h"
#include "world.h"
#include "session.h"
#include "client_input.h"
#include "menu_types.h"
#include "resource_manager.h"
#include "ball_view.h"
#include "body_view.h"
#include "camera_director.h"
#include "camera_view.h"
#include "hud.h"
#include "player_view.h"
#include "rules_pure/match_phase.h"
#include "stadium.h"

typedef enum {
    PAUSE_ACTION_NONE = 0,
    PAUSE_ACTION_RESUME = 1,
    PAUSE_ACTION_MAIN_MENU = 2,
} PauseAction;

// Client-side scene memory, also used when the result card takes over from the HUD.
typedef struct {
    CameraView camera;
    CameraDirector director;
    CameraPose presented_camera; // the last rendered viewpoint, held while paused
    PlayerView players;
    BallView ball_view;
    BodyView body_view;
    CrowdMood crowd_mood;
    unsigned int sky_ticks; // client-only simulated ticks for slow cloud drift (freezes on pause)
    Celebration celebration; // the match's win, from the tick that decided it until the match screen closes
    int trophy_ticks; // ticks since the champions' trophy appeared on home plate as a final was won; -1 before
} MatchSceneState;

// `bodies` are the app's, read once and kept as long as the screen.
int init_game_screen(
    StateInfo* stateInfo, HudState* hud, MatchSceneState* view, Stadium* stadium, const BodyData* bodies,
    ResourceManager* rm
);
// `space` says where the choices stand for `pointer`; both may be NULL when nothing points.
void update_game_screen(
    StateInfo* stateInfo, HudState* hud, MatchSceneState* view, const BodyData* bodies, MenuInfo* menuInfo,
    const HudSpace* space, PointerState* pointer
);
void draw_game_screen(
    const SceneView* scene, const HudState* hud, const MatchSceneState* view, Stadium* stadium, double alpha,
    const PointerState* pointer, const ScreenGeometry* screen, const HudSpace* space
);
// The match's 3D scene alone, at sub-tick `alpha`: the sky, the stadium and its crowd, and every body where the World
// holds it. The game screen draws its HUD over it; once the match has ended, its last card floats over it.
void draw_match_scene(
    const SceneView* scene, const MatchSceneState* view, Stadium* stadium, double alpha, const ScreenGeometry* screen
);
// One tick of the scene behind a phase's card, a break's or the match's last: the engine no longer ticks and everyone
// stands where the closing walk led him, but the camera keeps telling it, the clouds drift on, and once the match is
// won its winners and their supporters keep cheering.
void update_closed_phase_scene(MatchSceneState* view, const BodyData* bodies, const MatchSession* match);
// Rebuild all client-side views (camera, bodies, ball marks, HUD, input widgets) from a restored World.
void game_screen_sync_views(StateInfo* stateInfo, HudState* hud, MatchSceneState* view);
// Pure state-machine step for the in-game pause overlay (0 = Resume, 1 = Main menu).
PauseAction update_pause_menu(int* focus, const KeyStates* keyStates, const PointerState* mouse, const UiFrame* ui);

int clean_game_screen(Stadium* stadium);

#endif /* GAME_SCREEN_H */
