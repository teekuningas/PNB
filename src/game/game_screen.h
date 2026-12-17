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
#include "player_view.h"
#include "rules_pure/match_phase.h"
#include "stadium.h"

typedef enum {
    PAUSE_ACTION_NONE = 0,
    PAUSE_ACTION_RESUME = 1,
    PAUSE_ACTION_MAIN_MENU = 2,
} PauseAction;

// The HUD's own memory: tick-sampled meter endpoints for refresh-rate-independent render
// interpolation, the info line's current message and how long it has been up, and the pause-overlay
// menu cursor. Client-local render memory, owned by whoever runs the screen — never in the World,
// never on the wire, never reached by the engine.
typedef struct _MatchStatsObserver {
    MatchPlayerStats totals;
    int prev_bat_team;
    int prev_inning;
    int prev_runs;
    int last_batter_roster;
    int prev_scored[PLAYERS_IN_TEAM + JOKER_COUNT];
    int prev_roh[PLAYERS_IN_TEAM + JOKER_COUNT];
} MatchStatsObserver;

typedef struct _HudState {
    float prev_catching_meter; // catching marker [0, 1] at previous tick
    float curr_catching_meter; // catching marker [0, 1] at current tick
    // Batting marker [0, 1] at previous/current ticks. NEGATIVE means no live cursor on that tick —
    // the batter's bar legitimately has no cursor between his two beats — so a marker that has just
    // appeared snaps instead of streaking across the bar from wherever the last one ended.
    float prev_swing_meter;
    float curr_swing_meter;
    GameEventType info_event; // the message on the info line
    int info_event_timer; // frames it has been up; -1 when the line is empty
    RuleId hint_rule; // active refusal hint shown on the top broadcast pill (RULE_NONE when empty)
    int hint_timer; // frames hint has been shown; -1 when empty
    RuleId last_hint_rule; // most recent rule shown, used with hint_cooldown to prevent spam
    int hint_cooldown; // ticks remaining before last_hint_rule may re-trigger
    float viewport_top_y; // cached 2D ortho bounds for matching pointer hitboxes on HUD offers
    float viewport_bottom_y;
    int pause_focus; // 0 = Resume, 1 = Main menu
    unsigned int sky_ticks; // client-only simulated ticks for slow cloud drift (freezes on pause)
    CrowdMood crowd_mood; // client-only crowd: its round of applause, its taputus and its pre-pitch hush
    CameraDirector director; // client-only dead-ball camera director wrapping CameraView
    BallView ball_view; // client-only marks of the ball's flight: its trail, sand thrown up, a high ball's soft shadow
    BodyView body_view; // client-only moments of every body's clip at the last two ticks, and the fades between clips
    int celebration_ticks; // ticks the match's winners have celebrated, counting this one; 0 before the match is won
    int trophy_ticks; // ticks since the champions' trophy appeared on home plate as a final was won; -1 before
    MatchStatsObserver stats_observer;
} HudState;

// What the screen draws from, const all the way down: the two worlds, the field's geometry, the rosters, this
// machine's widgets and player presentation, and whether the session is paused. A const StateInfo
// was not that — its members are pointers, and const does not reach through them; the draw code once cleared
// legal state that way. The caller assembles this from what it holds, and the draw code can name nothing else.
typedef struct _SceneView {
    const MatchSession* match;
    const GameRulesState* rules;
    const FieldPositions* field;
    const TeamData* teams;
    int num_teams;
    const ClientInputState* input;
    const PlayerView* players;
    int paused;
    int season_fixture; // 1 when the match is a Season fixture: the pause card's way out leads to the Season
    const GameConclusion* ended; // how the match ended, once it has; NULL while it is played
} SceneView;

// The numbers the HUD strip shows this frame. Derived from the World, the rules and the human's batter
// cursor every frame and never stored, so a number on screen cannot fall out of step with the fact it
// shows: a stored display number once read "0." for four seconds while the contest called its next pair.
typedef struct {
    int outs; // 0..3; -1 in the contest, which counts pairs instead
    int batter_index; // the player the batter panel is about, or -1 for no panel
    int batter_is_joker; // shown as "J" instead of a number
    int batter_number; // 1..9 by batting-order place; in the contest the pair's number (0 for a joker)
    MatchPhase phase;
    int pair_number; // the contest pair being played or called, 1..pair_count; 0 outside the contest
    int pair_count;
    int balls;
    int strikes;
    int runs[2];
} HudFigures;

HudFigures hud_figures(const SceneView* scene);

// `bodies` are the app's, read once and kept as long as the screen.
int init_game_screen(
    StateInfo* stateInfo, HudState* hud, CameraView* camera, PlayerView* players, Stadium* stadium,
    const BodyData* bodies, ResourceManager* rm
);
void update_game_screen(
    StateInfo* stateInfo, HudState* hud, CameraView* camera, PlayerView* players, const BodyData* bodies,
    MenuInfo* menuInfo, PointerState* pointer
);
void draw_game_screen(
    const SceneView* scene, const HudState* hud, const CameraView* camera, Stadium* stadium, double alpha,
    const PointerState* pointer, const RenderState* rs
);
// The match's 3D scene alone, at sub-tick `alpha`: the sky, the stadium and its crowd, and every body where the World
// holds it. The game screen draws its HUD over it; once the match has ended, its last card floats over it.
void draw_match_scene(
    const SceneView* scene, const HudState* hud, const CameraView* camera, Stadium* stadium, double alpha,
    const RenderState* rs
);
// One tick of the ended match's scene, behind its last card: the engine no longer ticks and nobody walks, but the
// winners and their supporters keep cheering, the celebration's camera keeps telling it, and the clouds drift on.
void update_ended_match_scene(HudState* hud, const BodyData* bodies, const GameConclusion* conclusion);
// Pure state-machine step for the in-game pause overlay (0 = Resume, 1 = Main menu).
PauseAction update_pause_menu(int* focus, const KeyStates* keyStates, const PointerState* mouse);

// The screen's side of one tick that ran: the info line's clock advances, then the referee's announcement
// is shown and consumed.
void hud_after_tick(HudState* hud, GameEventType* announcement);
// Advance refusal-hint timers and promote any player-actionable human refusal into HudState.
void hud_ingest_refusals(
    HudState* hud, const TickRefusals* refusals, RuleId pitch_denied_rule, const Scoreboard* scoreboard
);
// Pure lookup mapping a gate refusal RuleId to its localized hint string, or STR_COUNT if silent.
StringId hud_hint_string_for_rule(RuleId rule);
// Sync 2D virtual viewport bounds into HudState so interactive HUD offer buttons match draw geometry.
void hud_set_viewport(HudState* hud, const RenderState* rs);
int clean_game_screen(Stadium* stadium);

#endif /* GAME_SCREEN_H */
