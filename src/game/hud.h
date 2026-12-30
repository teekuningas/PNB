#ifndef HUD_H
#define HUD_H

// The match's figures over its picture: the score, who is at bat, the referee's word, the choices, the meters and the
// bases. Client-side: derived from the worlds each frame, with a little memory of its own for what must last a moment.
// Where each thing stands is hud_layout.h's to say.

#include "action_invocations.h"
#include "client_input.h"
#include "field.h"
#include "hud_layout.h"
#include "i18n.h"
#include "pointer_state.h"
#include "rules_pure/match_phase.h"
#include "rules_state.h"
#include "session.h"
#include "team_data.h"
#include "tick_outputs.h"
#include "world.h"

// The HUD's own memory: tick-sampled meter endpoints for refresh-rate-independent render
// interpolation, the info line's current message and how long it has been up, and the pause-overlay
// menu cursor. Client-local render memory, owned by whoever runs the screen — never in the World,
// never on the wire, never reached by the engine.
#define HUD_VERDICT_SLOTS 3

typedef struct {
    GameEventType event;
    int timer; // ticks shown; -1 when empty
} HudVerdictEntry;

typedef struct _HudState {
    // Catching and batting marker [0, 1] at previous/current ticks. NEGATIVE means no live cursor on
    // that tick, so a marker that has just appeared (or switched meter face) snaps instead of streaking.
    float prev_catching_meter;
    float curr_catching_meter;
    MeterFaceKind catching_meter_face;
    float prev_swing_meter;
    float curr_swing_meter;
    MeterFaceKind swing_meter_face;
    GameEventType info_event; // latest verdict on the info line (mirrors verdict_stack[0])
    int info_event_timer; // frames it has been up; -1 when the line is empty
    HudVerdictEntry verdict_stack[HUD_VERDICT_SLOTS]; // simultaneous / recent verdicts, newest first
    int verdict_count;
    RuleId hint_rule; // active refusal hint shown on the top broadcast pill (RULE_NONE when empty)
    int hint_timer; // frames hint has been shown; -1 when empty
    RuleId last_hint_rule; // most recent rule shown, used with hint_cooldown to prevent spam
    int hint_cooldown; // ticks remaining before last_hint_rule may re-trigger
    int pause_focus; // 0 = Resume, 1 = Main menu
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
    Language language;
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

void hud_init(HudState* hud);
// The screen's side of one tick that ran: advance active verdict clocks, then record every verdict
// reached this tick from RefereeVerdicts (falling back to `*announcement` when `verdicts` is NULL)
// and consume `*announcement`.
void hud_after_tick(HudState* hud, const RefereeVerdicts* verdicts, GameEventType* announcement);
// Advance refusal-hint timers and promote any player-actionable human refusal into HudState.
void hud_ingest_refusals(
    HudState* hud, const TickRefusals* refusals, RuleId pitch_denied_rule, const Scoreboard* scoreboard
);
// The referee's word for an event, "" where he calls none; the size it is drawn at, shrunk to its floor where it must
// be; and the breadth it has in the room hud_layout gives it.
const char* hud_info_event_text(GameEventType event, Language lang);
UiTextSize hud_word_size(const UiMetrics* metrics);
float hud_word_room(UiRect room);
// Pure lookup mapping a gate refusal RuleId to its localized hint string, or STR_COUNT if silent.
StringId hud_hint_string_for_rule(RuleId rule);
void hud_cancel_pitch_hint(HudState* hud);
void hud_sample_meters(HudState* hud, const ClientInputState* input);

// The human whose Action 1 skips a walk: the first there is, or CONTROL_AI.
TeamControlMode hud_skip_control(const Scoreboard* scoreboard);
// Width in reference units needed by the wider of the two team cells in the scorebug so hud_layout() can widen or
// wrap to three rows before any team name is truncated.
float hud_measure_score_team_need(
    const Scoreboard* scoreboard, const TeamData* teams, int num_teams, Language lang, const UiMetrics* metrics
);

void draw_hud(
    const SceneView* scene, const HudState* hud, double alpha, const HudSpace* space, const PointerState* pointer
);
void draw_pause_card(
    const UiFrame* ui, int focus, StringId way_out, const ScreenGeometry* screen, const PointerState* pointer,
    Language lang
);

#endif /* HUD_H */
