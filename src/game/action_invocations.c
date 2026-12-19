// The human controller: key states and client-local widgets in, value messages on the team's channel out.

#include "field.h"
#include "key_states.h"
#include "rules_state.h"
#include "intents.h"
#include "world.h"
#include "client_input.h"
#include "action_invocations.h"
#include "intent_channel.h"
#include "actions/throwing_system.h"
#include "actions/pitching_system.h"
#include "actions_pure/pitching_physics.h" // the windup's crouch, which the aim widget times itself to
#include "actions/batting_system.h" // the batter arc constants — the aim cursor moves across the same arc
#include "actions_pure/swing_geometry.h" // the swing minigame's shape, shared with the engine and the test
#include "actions_pure/batting_physics.h" // the flight solution, so the descent sizes itself from the ball
#include "rules_pure/player_utils.h"
#include "field_layout.h"
#include "vector_math.h"
#include "rules_pure/base_control.h"

// How long after a base-run key release a second release still counts as a double-press (= RUN_COMMIT).
#define RUN_DOUBLE_PRESS_WINDOW 20

// Human pitch meter feel knobs (client-local; the engine windup clock is separate and authoritative).
#define PITCH_POWER_WIDGET_MAX 30 // power ping-pong half-length (frames); pre-windup & untimed — right peak = max power
#define PITCH_AIM_FOCAL                                                                                                \
    0.31f // cursor fraction of the on-the-plate strike (the meter's warm spot ≈ legacy
          // 4/13); direction is 0 here
#define PITCH_AIM_SCALE 1.45f // maps the [0,1] cursor to direction [-1,1] about FOCAL (≈ 1/(1-FOCAL))
// The aim meter is a one-way right→left descent whose length matches the pre-throw windup (crouch DOWN +
// power-scaled HOLD), so the cursor reaches the left exactly as the throw (UP) begins — an honest aim lands
// in time, a missed one rests at the left (valesyöttö). Sized from the windup CONSTANTS (client-side, not the
// live engine clock), so it stays in sync.

// Human throw charge meter feel knob (client-local). The charge widget rises for CHARGE_FRAMES then holds
// at full; a release samples it to a declared power in [THROW_POWER_MIN, 1]. Independent of the AI windup
// length by design — the engine clock drives only the render gather animation — kept close to
// THROW_WINDUP_MAX_FRAMES for visual coherence.
#define THROW_CHARGE_FRAMES 45 // frames to reach full charge on a held throw (~0.9s at 50Hz)

static int checkThrowGesture(
    const MatchSession* match, ClientInputState* clientInput, const KeyStates* key_states, TeamControlMode control,
    BaseID target, IntentChannel* channel
);
static void advance_widget(InputWidget* w);
static float charge_to_power(int counter, int counter_max);
static void checkDrop(
    const MatchSession* match, const KeyStates* key_states, int key, TeamControlMode control, IntentChannel* channel
);
static void checkMove(
    const MatchSession* match, const ArenaGeometry* arena, ClientInputState* clientInput, const KeyStates* key_states,
    TeamControlMode control, IntentChannel* channel
);
static void checkChangePlayer(
    const MatchSession* match, const KeyStates* key_states, int key, TeamControlMode control, IntentChannel* channel
);
static void checkPitch(
    const MatchSession* match, const RefereeState* referee, int correct_pitches_received, PitchRightsState pitch_rights,
    ClientInputState* clientInput, int open_meter, int sample_meter, IntentChannel* channel
);
static void checkBatterSelection(
    const MatchSession* match, const Scoreboard* scoreboard, const HalfInningState* halfInningState,
    ClientInputState* clientInput, const KeyStates* key_states, int change, int select, TeamControlMode control,
    IntentChannel* channel
);
static void checkFreeWalkDecision(
    const KeyStates* key_states, int accept, int reject, TeamControlMode control, IntentChannel* channel
);
static void checkBatterAngle(
    const MatchSession* match, ClientInputState* clientInput, const KeyStates* key_states, int increase, int decrease,
    TeamControlMode control, IntentChannel* channel
);
static void checkSwing(
    const MatchSession* match, ClientInputState* clientInput, const KeyStates* key_states, int swingKey,
    int withdrawKey, TeamControlMode control, IntentChannel* channel
);
static void checkBattingTeamRun(
    const MatchSession* match, ClientInputState* clientInput, const KeyStates* key_states, int key,
    TeamControlMode control, BaseID base, const RefereeState* referee, IntentChannel* channel
);

int fielding_primary_pitches(const MatchSession* match, const RefereeState* referee)
{
    const int holder = match->ball.holder;
    return holder != -1 && holder == match->fielding_posts.baseman[BASE_HOME] &&
           match->players[holder].fielding.near_home == 1 && referee->wounding_evaluation_active != 1;
}

static void check_fielding_primary(
    const MatchSession* match, const RefereeState* referee, const HalfInningState* half_inning, ClientInputState* input,
    const KeyStates* keys, TeamControlMode control, int primary_pitches, IntentChannel* channel
)
{
    FieldingPress* press = &input->fielding_press;
    if (team_is_ai(control)) {
        *press = FIELDING_PRESS_IDLE;
        return;
    }

    const int pressed = keys->pressed[control][KEY_2];
    const int released = keys->released[control][KEY_2];
    const int held = keys->down[control][KEY_2];
    const int can_start = match->catching_action.kind == CATCHING_ACTION_NONE;
    static const int direction_keys[BASE_COUNT] = {KEY_DOWN, KEY_LEFT, KEY_RIGHT, KEY_UP};
    int directions = 0;
    BaseID target = BASE_NONE;
    for (BaseID base = BASE_HOME; base < BASE_COUNT; base++) {
        if (keys->down[control][direction_keys[base]]) {
            directions++;
            target = base;
        }
    }

    if (pressed) {
        *press = primary_pitches && can_start && input->pitch_widget.meter.mode == WIDGET_IDLE
                     ? FIELDING_PRESS_PITCH_TAP
                     : FIELDING_PRESS_IDLE;
    }
    const int throw_engaged =
        checkThrowGesture(match, input, keys, control, directions == 1 ? target : BASE_NONE, channel);
    // Even an ambiguous or refused chord spends the hold. A tap opens the pitch meter only when completed.
    if (throw_engaged || (can_start && (held || released) && directions && match->ball.holder != -1) ||
        (*press == FIELDING_PRESS_PITCH_TAP && (!primary_pitches || !can_start))) {
        *press = FIELDING_PRESS_CONSUMED;
    }
    if (!throw_engaged && primary_pitches) {
        checkPitch(
            match, referee, half_inning->strikes, half_inning->pitch_rights, input,
            released && *press == FIELDING_PRESS_PITCH_TAP, pressed && *press == FIELDING_PRESS_IDLE, channel
        );
    } else if (*press == FIELDING_PRESS_IDLE) {
        if (match->ball.holder == -1) {
            checkChangePlayer(match, keys, KEY_2, control, channel);
        } else {
            checkDrop(match, keys, KEY_2, control, channel);
        }
    }
    if (!held) *press = FIELDING_PRESS_IDLE;
}

void action_invocations(
    const MatchSession* match, const ArenaGeometry* arena, ClientInputState* clientInput, const KeyStates* key_states,
    const Scoreboard* scoreboard, const RefereeState* referee, const HalfInningState* halfInningState,
    IntentChannels* channels
)
{
    int battingTeamIndex = get_batting_team_index(scoreboard);
    TeamControlMode battingControl = scoreboard->teams[battingTeamIndex].control;
    TeamControlMode catchingControl = scoreboard->teams[(battingTeamIndex + 1) % 2].control;
    clientInput->pitch_denied_rule = RULE_NONE;

    // Tick down base-run double-press windows and self-retire client-local arming memory
    // whenever the physical runner leaves the base or a play reset clears commitments.
    const int play_resetting = (referee->foul_state != FOUL_STATE_NONE) ||
                               (referee->end_of_inning_state != END_INNING_STATE_NONE) ||
                               (referee->next_pair_state != HR_PAIR_STATE_NONE);
    for (int b = 0; b < BASE_COUNT; b++) {
        if (clientInput->run_press_window[b] > 0) clientInput->run_press_window[b]--;
        if (clientInput->run_armed_player[b] != -1) {
            int ctrl = get_base_controller(match, referee, (BaseID)b);
            PlayerUnitState st = (ctrl != -1) ? match->players[ctrl].batting.presence.state : PLAYER_STATE_OUT;
            if (play_resetting || ctrl != clientInput->run_armed_player[b] ||
                (st != PLAYER_STATE_ON_BASE && st != PLAYER_STATE_AT_BAT)) {
                clientInput->run_armed_player[b] = -1;
            }
        }
    }

    // Retire a finished pitch widget EVERY frame, not only inside checkPitch (which stops being called the
    // instant the ball leaves the pitcher's hand). A power ping-pong that ran out cancels; an aim widget
    // whose windup is over (released or faked) resets. Without this the widget stays "active" forever
    // after a pitch (bug #4, which starved the batter's meter back when one display value was shared
    // between the two sides; the sides have their own now, but a widget stuck active is still a widget
    // drawn over a gesture that is over).
    //
    // What these read is the catching action in progress — a windup running, a throw gathering — which is
    // the actualized physical world, the same thing a second peer would see the pitcher's body doing.
    // Never what the engine stored from this controller: there is no declaration left to read.
    const CatchingActionKind catching = match->catching_action.kind;
    const int primary_pitches = fielding_primary_pitches(match, referee);
    {
        InputWidget* w = &clientInput->pitch_widget.meter;
        // A power sweep abandoned to a throw. KEY_2 is shared, and sampling the pitch on the press
        // edge means a press followed by a direction key arms this meter one frame before the throw
        // claims the key — where waiting for the release used to hide the overlap, since the throw
        // suppressed the pitch before any release arrived. Nothing was declared (the sweep is
        // client-local), so retiring it is all that is owed.
        if (w->mode == WIDGET_PING_PONG && (catching == CATCHING_ACTION_THROWING || !primary_pitches)) {
            w->mode = WIDGET_IDLE;
            w->counter_max = 0;
            w->dir = 0;
        } else if (w->mode == WIDGET_PING_PONG && w->dir == 0) {
            w->mode = WIDGET_IDLE;
            w->counter_max = 0;
        } else if (w->mode == WIDGET_DESCENT && catching != CATCHING_ACTION_PITCHING) {
            w->mode = WIDGET_IDLE;
            w->counter_max = 0;
            w->dir = 0;
        }
    }

    // Retire the throw charge widget whenever no throw is gathering, whatever ended it. The committed
    // bar mark stays visible across the remaining windup and airborne throw flight until the ball is
    // caught, hits the ground, or a reset clears it. Must run here rather than inside checkThrowGesture,
    // which stops firing once the ball leaves the hand. An AI throw arms none of this.
    {
        ThrowWidget* tw = &clientInput->throw_widget;
        if (tw->meter.mode != WIDGET_IDLE && catching != CATCHING_ACTION_THROWING) {
            tw->meter.mode = WIDGET_IDLE;
            tw->meter.counter_max = 0;
            tw->meter.dir = 0;
        }
        if (tw->power_committed && catching != CATCHING_ACTION_THROWING &&
            (match->ball.thrown_to == BASE_NONE || match->ball.flight_has_hit_ground)) {
            tw->power_committed = 0;
            tw->power = 0.0f;
        }
    }

    // During a dead-ball return, retire client-local gestures cleanly and offer only Action 1 skip.
    if (match->return_play.kind != RETURN_NONE) {
        clientInput->fielding_press = FIELDING_PRESS_IDLE;
        clientInput->pitch_widget.meter.mode = WIDGET_IDLE;
        clientInput->pitch_widget.meter.counter_max = 0;
        clientInput->pitch_widget.meter.dir = 0;
        clientInput->throw_widget.meter.mode = WIDGET_IDLE;
        clientInput->throw_widget.meter.counter_max = 0;
        clientInput->throw_widget.meter.dir = 0;
        clientInput->throw_widget.power_committed = 0;
        clientInput->throw_widget.power = 0.0f;
        clientInput->swing_widget = (SwingWidget){.flight_frames = -1};
        clientInput->batter_widget.selected = 0;
        clientInput->batter_widget.highlight = 0;

        if (!team_is_ai(battingControl) && key_states->released[battingControl][KEY_2]) {
            intent_push(&channels->batting, (IntentMessage){.kind = INTENT_SKIP_RETURN});
        }
        if (!team_is_ai(catchingControl) && key_states->released[catchingControl][KEY_2]) {
            intent_push(&channels->catching, (IntentMessage){.kind = INTENT_SKIP_RETURN});
        }
        return;
    }

    check_fielding_primary(
        match, referee, halfInningState, clientInput, key_states, catchingControl, primary_pitches, &channels->catching
    );
    checkMove(match, arena, clientInput, key_states, catchingControl, &channels->catching);

    // check these only if necessary. also if it happened to be so that
    // they are both asked the same time, choose the free walk first
    if (match->offers.free_walk == 1) {
        checkFreeWalkDecision(key_states, KEY_2, KEY_1, battingControl, &channels->batting);
    } else if (match->offers.batter_seat == 1) {
        checkBatterSelection(
            match, scoreboard, halfInningState, clientInput, key_states, KEY_1, KEY_2, battingControl,
            &channels->batting
        );
    }
    // No batter question on the table, so no answer is being held. Keyed on the QUESTION and not on
    // which branch above ran: a free walk offered in the same frame must not leave a stale choice
    // behind it. The widget self-clears the way every other client-local gesture does, which is why
    // a physical-world reset never has to reach in here.
    if (match->offers.batter_seat != 1) {
        clientInput->batter_widget.selected = 0;
        clientInput->batter_widget.highlight = 0;
    }
    checkBatterAngle(match, clientInput, key_states, KEY_PLUS, KEY_MINUS, battingControl, &channels->batting);
    checkSwing(match, clientInput, key_states, KEY_2, KEY_1, battingControl, &channels->batting);

    checkBattingTeamRun(
        match, clientInput, key_states, KEY_DOWN, battingControl, BASE_HOME, referee, &channels->batting
    );
    checkBattingTeamRun(
        match, clientInput, key_states, KEY_LEFT, battingControl, BASE_FIRST, referee, &channels->batting
    );
    checkBattingTeamRun(
        match, clientInput, key_states, KEY_RIGHT, battingControl, BASE_SECOND, referee, &channels->batting
    );
    checkBattingTeamRun(
        match, clientInput, key_states, KEY_UP, battingControl, BASE_THIRD, referee, &channels->batting
    );
}

// Human throw gesture (hold-release) → a target, then a power, each a declared VALUE; the power is sampled
// from a client-local CHARGE widget (the engine↔client contract — input NEVER reads the engine windup clock;
// that clock drives only the render gather animation). Returns 1 if a throw gesture owns the action key
// (KEY_2) this frame — the caller then suppresses pitch/drop/change so one key edge is not consumed twice.
//
//   KEY_2 held + exactly one direction (and a throw can begin) → declare THROW_TARGET and START the charge
//     widget: the engine begins the gather (its clock drives the animation) and the widget starts rising.
//     The direction is latched — the body has turned to face it, there is no redirect.
//   KEY_2 released while the widget charges → SAMPLE it and declare THROW_POWER: a longer hold charged it
//     further = a harder throw, and a bare tap still throws, at floor power. The widget is retired here
//     (its value has been said). The engine — not the client — decides WHEN the ball leaves.
// The AI never uses this — it declares both values directly in catching_ai.c — so AI control returns early.
//
// Where the gesture has got to is the widget's own account (a charge running means a power is still owed)
// plus what the world shows (a throw is gathering). It never asks the engine what it stored from us.
static int checkThrowGesture(
    const MatchSession* match, ClientInputState* clientInput, const KeyStates* key_states, TeamControlMode control,
    BaseID target, IntentChannel* channel
)
{
    const CatchingActionKind catching = match->catching_action.kind;
    ThrowWidget* gesture = &clientInput->throw_widget;
    InputWidget* w = &gesture->meter;

    // A throw is gathering and our power is still owed: keep charging while KEY_2 stays held; a KEY_2
    // release — or losing the held key without a release edge (e.g. window focus loss / Alt-Tab) —
    // samples the widget and declares power so the thrower can never freeze waiting for a lost edge.
    // The gesture owns KEY_2 for the whole hold, so a lone arrow release does not cancel and the KEY_2
    // release does not also drop.
    if (catching == CATCHING_ACTION_THROWING && w->mode == WIDGET_CHARGE) {
        advance_widget(w); // client-local charge; independent of the engine clock
        if (key_states->released[control][KEY_2] || !key_states->down[control][KEY_2]) {
            float bar_level = (w->counter_max > 0) ? (float)w->counter / (float)w->counter_max : 0.0f;
            if (bar_level < 0.0f) bar_level = 0.0f;
            if (bar_level > 1.0f) bar_level = 1.0f;
            float power = charge_to_power(w->counter, w->counter_max);
            intent_push(channel, (IntentMessage){.kind = INTENT_THROW_POWER, .as.throw_power = {.power = power}});
            gesture->power_committed = 1; // keep the committed level visible on the bar until the throw finishes
            gesture->power = bar_level;
            w->mode = WIDGET_IDLE; // said — retire the live charge cursor
            w->counter_max = 0;
            w->dir = 0;
        }
        return 1;
    }

    // Not started yet — begin a throw only if the action key is held together with exactly one direction,
    // a ball-holder is controlled, and no catching action is already in progress.
    if (catching == CATCHING_ACTION_NONE && key_states->down[control][KEY_2] && match->ball.holder != -1 &&
        target != BASE_NONE) {
        intent_push(channel, (IntentMessage){.kind = INTENT_THROW_TARGET, .as.throw_target = {.base = target}});
        // Start the charge widget: rise from 0 and hold at max (sampled on release).
        gesture->power_committed = 0;
        gesture->power = 0.0f;
        w->mode = WIDGET_CHARGE;
        w->counter = 0;
        w->counter_max = THROW_CHARGE_FRAMES;
        w->dir = 1;
        return 1;
    }
    return 0;
}

// How far the computed destination may drift before it is worth restating. Normally zero work: a
// fielder walking along its heading recomputes the SAME fence point every frame, because the far end
// of a ray does not move as you travel along it. What this catches is the fielder being put somewhere
// else without the keys changing — a reset moving it home — where the old destination now describes a
// different journey. (Control passing to another player is caught by its own clause below, which is
// exact rather than distance-based.) Like the heartbeat, it reads only the client's own inputs and
// the physical world, never what the engine did with the last message.
#define MOVE_REDECLARE_DRIFT 1.0f

// The blind heartbeat: restate the destination at least this often even when nothing changed.
//
// The drift clause cannot see every way the engine can lose a destination. A reset clears it and
// moves the fielder — and if that move happens to be ALONG the held heading, the far end of the
// heading is the same point it always was, so nothing looks different from here and the fielder
// would stand there with the key held down. This closes that without the widget ever asking the
// engine what it currently holds, which is the part that matters: a client that watches the world
// and corrects itself is deriving intent from actualization, stale under input delay, and two peers
// watching slightly different worlds would correct themselves differently. A heartbeat watches
// nothing. Re-sending a value the engine already has is a no-op by construction, so it can cost a
// message and never a behaviour. The AI carries the same mechanism on its own side of the boundary.
#define MOVE_HEARTBEAT_FRAMES 30

// The move widget: held arrows in, a destination out.
//
// The producer never sends "north", "start" or "stop". It sends WHERE — the far end of the heading
// the keys describe, or, when nothing is held, the point the fielder is standing on, which is what
// "stop" means to an engine that only knows destinations. The velocity that comes out is identical to
// the one the four key flags used to produce, because the destination lies along the same vector.
//
// It speaks only when something changed: the held set, the fielder being steered, or the destination
// itself. Holding a key is a state, not a stream of events, so a widget that re-declared every frame
// would be paying messages to tell the engine what it already holds.
static void checkMove(
    const MatchSession* match, const ArenaGeometry* arena, ClientInputState* clientInput, const KeyStates* key_states,
    TeamControlMode control, IntentChannel* channel
)
{
    if (control == CONTROL_AI) return;

    MoveWidget* w = &clientInput->move_widget;

    // KEY_2 held means the throw gesture owns the direction keys this frame, so nothing is being
    // steered — the same suppression the key path had, kept because it is an input-binding rule and
    // input bindings are the client's business.
    int held = 0;
    if (key_states->down[control][KEY_2] == 0) {
        if (key_states->down[control][KEY_UP]) held |= MOVE_HELD_UP;
        if (key_states->down[control][KEY_RIGHT]) held |= MOVE_HELD_RIGHT;
        if (key_states->down[control][KEY_DOWN]) held |= MOVE_HELD_DOWN;
        if (key_states->down[control][KEY_LEFT]) held |= MOVE_HELD_LEFT;
    }

    w->frames_since_declared++;

    int index = match->catching.controlled_fielder;
    if (index == -1) {
        // Nobody to steer: forget what was said, so whoever is handed control next is told afresh.
        w->declared = 0;
        w->held = held;
        w->control_index = -1;
        return;
    }

    Vector3D from = match->players[index].body.location;
    Vector3D point;
    if (held == 0) {
        point = from;
    } else {
        // The same axes the key flags fed: x is right minus left, z is down minus up.
        float dirX = ((held & MOVE_HELD_RIGHT) ? 1.0f : 0.0f) - ((held & MOVE_HELD_LEFT) ? 1.0f : 0.0f);
        float dirZ = ((held & MOVE_HELD_DOWN) ? 1.0f : 0.0f) - ((held & MOVE_HELD_UP) ? 1.0f : 0.0f);
        point = field_boundary_point_along(arena, &from, dirX, dirZ);
    }

    int worth_saying =
        !w->declared || w->held != held || w->control_index != index ||
        w->frames_since_declared >= MOVE_HEARTBEAT_FRAMES ||
        !vec3_is_small_enough_circle_xz(point.x - w->point.x, point.z - w->point.z, MOVE_REDECLARE_DRIFT);
    if (!worth_saying) return;

    intent_push(channel, (IntentMessage){.kind = INTENT_MOVE_TARGET, .as.move_target.point = point});
    w->declared = 1;
    w->held = held;
    w->control_index = index;
    w->point = point;
    w->frames_since_declared = 0;
}

// Both of these declare a one-shot command on the same key edge. The producer's own check — that no
// catching action is running — is a controller reading the physical world to know what is worth
// declaring; the gate makes the binding decision, and disagreeing with the producer here would only
// cost a message, never a wrong action.
static void checkChangePlayer(
    const MatchSession* match, const KeyStates* key_states, int key, TeamControlMode control, IntentChannel* channel
)
{
    if (control != CONTROL_AI) {
        if (match->catching_action.kind == CATCHING_ACTION_NONE) {
            if (key_states->released[control][key] == 1) {
                intent_push(channel, (IntentMessage){.kind = INTENT_CHANGE_PLAYER});
            }
        }
    } else {
        // The AI declares this on its own channel in catching_ai.c
    }
}

static void checkDrop(
    const MatchSession* match, const KeyStates* key_states, int key, TeamControlMode control, IntentChannel* channel
)
{
    if (control != CONTROL_AI) {
        if (match->catching_action.kind == CATCHING_ACTION_NONE) {
            if (key_states->released[control][key] == 1) {
                intent_push(channel, (IntentMessage){.kind = INTENT_DROP_BALL});
            }
        }
    } else {
        // The AI declares this on its own channel in catching_ai.c
    }
}

// Advance a sampling widget's cursor one frame, per its mode (client-local input interpretation only; never
// reads or feeds an engine clock). PING_PONG bounces off the top edge (0 → max → 0 then stop); DESCENT and
// CHARGE do not bounce — DESCENT starts at the top and stops at 0, CHARGE rises and HOLDS at the top (the
// human keeps holding until release). All reach a terminal edge and stop (dir = 0), except PING_PONG which
// reverses at the top.
static void advance_widget(InputWidget* w)
{
    if (w->dir == 0) return;
    w->counter += w->dir;
    if (w->counter >= w->counter_max) {
        w->counter = w->counter_max;
        w->dir = (w->mode == WIDGET_PING_PONG) ? -1 : 0; // a ping-pong bounces; a charge holds
    } else if (w->counter <= 0) {
        w->counter = 0;
        w->dir = 0; // a ping-pong that ran out unclicked, or a descent that reached the bottom
    }
}

// Map a throw charge widget reading to a declared power in [THROW_POWER_MIN, 1] — the client-side value the
// human declares on release (mirroring the AI's declared power). Floored so a bare tap still throws.
static float charge_to_power(int counter, int counter_max)
{
    if (counter_max <= 0) return THROW_POWER_MIN;
    float f = (float)counter / (float)counter_max; // [0,1]
    if (f < 0.0f) f = 0.0f;
    if (f > 1.0f) f = 1.0f;
    return THROW_POWER_MIN + (1.0f - THROW_POWER_MIN) * f;
}

// Human pitch input — a power meter then an aim meter, one click each, each click a declared VALUE.
//
// Sampled on the PRESS edge, not the release. A meter reading is a value the human is aiming at with
// their timing, so every frame between intending and declaring is error added to that value — and
// waiting for the release adds one systematically, in one direction. That is a whole frame out of a
// hit window that is single-digit frames wide at its tightest. A hold gesture (the throw) is the
// opposite case and keeps its release, because there the holding IS the meaning. Power selection is
// pre-windup and client-local; the power click is what STARTS the engine windup:
//   tap KEY_2 (idle)          → start the power ping-pong (0 → max → 0); nothing declared yet.
//   click during power sweep  → PITCH_POWER = cursor fraction (right peak = max); the engine windup
//                               begins; the aim meter starts descending from the right.
//   click during aim descent  → PITCH_AIM = (cursor − FOCAL)·SCALE (FOCAL = on the plate / strike).
// A meter that runs out unclicked: the power ping-pong cancels (press again to retry); the aim descent
// rests at the left and the windup elapses unaimed → valesyöttö — see update_pitch_actualization.
//
// What it reads of the world is the windup itself — physical, the pitcher's body — and never the values
// it sent: those it keeps for itself, in the widget. The AI declares values directly and never touches it.
static void checkPitch(
    const MatchSession* match, const RefereeState* referee, int correct_pitches_received, PitchRightsState pitch_rights,
    ClientInputState* clientInput, int open_meter, int sample_meter, IntentChannel* channel
)
{
    PitchWidget* gesture = &clientInput->pitch_widget;
    InputWidget* w = &gesture->meter;
    const CatchingActionKind catching = match->catching_action.kind;

    // (The widget is retired in action_invocations every frame — see the top of that function — so it
    // stops being drawn even after the ball leaves the pitcher's hand and checkPitch goes quiet.)
    advance_widget(w); // move the cursor (if running) before reading a click

    if (!open_meter && !sample_meter) {
        return; // a meter is sampled on the PRESS edge — see above
    }

    if (catching != CATCHING_ACTION_PITCHING) {
        if (open_meter && w->mode == WIDGET_IDLE) {
            // this click STARTS the power meter (client-local; nothing is declared until power is
            // locked). Only when a pitch could legally begin.
            Permission p = pitch_may_begin(match, referee, correct_pitches_received, pitch_rights);
            if (p.allowed) {
                w->mode = WIDGET_PING_PONG;
                w->counter = 0;
                w->counter_max = PITCH_POWER_WIDGET_MAX;
                w->dir = 1; // ping-pong: rise first
            } else {
                clientInput->pitch_denied_rule = p.denied_by;
            }
        } else if (sample_meter && w->mode == WIDGET_PING_PONG) {
            // click while the power meter sweeps → declare the power (right peak = max), which STARTS
            // the windup.
            float power = (float)w->counter / (float)w->counter_max; // [0,1]
            intent_push(channel, (IntentMessage){.kind = INTENT_PITCH_POWER, .as.pitch_power = {.power = power}});
            gesture->power = power; // our own copy, for the bar's committed mark
            // start the aim meter: a one-way descent from the right, as long as the crouch, so the
            // cursor reaches the left as the rise begins.
            int aim_len = pitch_windup_crouch_frames(power);
            if (aim_len < 1) aim_len = 1;
            w->mode = WIDGET_DESCENT;
            w->counter = aim_len; // start fully to the right
            w->counter_max = aim_len; // meter reads 1.0 and descends to 0.0
            w->dir = -1; // one-way right → left
        }
    } else if (sample_meter && w->mode == WIDGET_DESCENT && w->dir != 0) {
        // click while the aim meter descends → declare the aim (FOCAL = on the plate → strike).
        float f = (float)w->counter / (float)w->counter_max;
        float dir = (f - PITCH_AIM_FOCAL) * PITCH_AIM_SCALE;
        if (dir < -1.0f) dir = -1.0f;
        if (dir > 1.0f) dir = 1.0f;
        intent_push(channel, (IntentMessage){.kind = INTENT_PITCH_AIM, .as.pitch_aim = {.direction = dir}});
        w->dir = 0; // stop the meter at the locked position; the engine releases at the windup end
    }
}

// §27's choice, made by a human: a cursor over the legal candidates, and a key that accepts one.
//
// The candidate list is rebuilt from the world every frame rather than remembered, which is what
// makes the cursor unable to go stale — and it is the same function the INGEST gate will judge the
// answer with, so the client can be helpful without owning a second copy of the rule. If a run
// scored mid-decision takes the regular out of the list, the list shortens and the cursor comes with
// it; there is nothing to withdraw, because nothing was stored. Consolidation used to carry that
// withdrawal, because the cursor was engine state.
//
// Once accepted, the choice is restated every frame the decision is open. That is not a retry: the
// seat may not be free yet — the previous batter can hold safety at home for some frames after
// leaving the plate — and a producer that says the same true thing every tick never has to know it.
static void checkBatterSelection(
    const MatchSession* match, const Scoreboard* scoreboard, const HalfInningState* halfInningState,
    ClientInputState* clientInput, const KeyStates* key_states, int change, int select, TeamControlMode control,
    IntentChannel* channel
)
{
    if (control == CONTROL_AI) return; // the AI declares its choice in batting_ai.c

    BatterSelectWidget* w = &clientInput->batter_widget;

    int candidates[BATTER_CANDIDATE_MAX];
    const int count = list_batter_candidates(match, scoreboard, halfInningState, candidates);
    if (count <= 0) return; // §12: nobody may bat — the half-inning is ending, not waiting

    if (w->highlight < 0 || w->highlight >= count) w->highlight = 0;

    if (key_states->released[control][change] == 1) {
        // Cycling is now purely a change of view. It used to be an engine action — a flag that moved
        // the engine's offer — so a human merely browsing the list was mutating state the rules then
        // had to be kept true of.
        w->highlight = (w->highlight + 1) % count;
        w->selected = 0;
    } else if (key_states->released[control][select] == 1) {
        w->selected = 1;
    }

    if (w->selected) {
        intent_push(
            channel,
            (IntentMessage){.kind = INTENT_SELECT_BATTER, .as.select_batter = {.index = candidates[w->highlight]}}
        );
    }
}

// One answer per tick: if both keys are released on the same frame, accepting wins. That was implicit
// before — the second writer found the flag already set and left it alone — and is said outright here.
static void checkFreeWalkDecision(
    const KeyStates* key_states, int accept, int reject, TeamControlMode control, IntentChannel* channel
)
{
    if (control != CONTROL_AI) {
        if (key_states->released[control][accept] == 1) {
            intent_push(channel, (IntentMessage){.kind = INTENT_TAKE_FREE_WALK, .as.free_walk = {.accept = 1}});
        } else if (key_states->released[control][reject] == 1) {
            intent_push(channel, (IntentMessage){.kind = INTENT_TAKE_FREE_WALK, .as.free_walk = {.accept = 0}});
        }
    } else {
        // The AI declares this on its own channel in batting_ai.c
    }
}

// The human's aim: held keys in, an ANGLE out.
//
// The cursor moves at the same rate the engine walks the body, so the batter tracks the keys exactly
// as before — the difference is what crosses the boundary. A key edge used to be the message, which
// meant the engine had to be told when the human started AND stopped pressing, and a lost "stop"
// left the batter walking. An angle is a complete value: the worst a lost message can do is leave
// the aim where it was.
//
// The cursor lives here rather than in the World because it is a gesture, and it self-clears when
// there is no batting to aim — the same rule every other client-local widget follows, and the reason
// a physical-world reset never has to reach into this file.
static void checkBatterAngle(
    const MatchSession* match, ClientInputState* clientInput, const KeyStates* key_states, int increase, int decrease,
    TeamControlMode control, IntentChannel* channel
)
{
    if (control == CONTROL_AI) return; // the AI declares its aim in batting_ai.c

    if (!batting_cycle_is_open(&match->at_bat)) {
        // Between cycles the engine puts the batter back at zero (when the next one opens), so the cursor goes
        // with it. Without this the next batter would start walking toward the last one's aim.
        clientInput->batter_aim = 0.0f;
        return;
    }

    if (key_states->down[control][increase] == 1) {
        clientInput->batter_aim += BATTER_ANGLE_SPEED_CONSTANT;
    } else if (key_states->down[control][decrease] == 1) {
        clientInput->batter_aim -= BATTER_ANGLE_SPEED_CONSTANT;
    }
    if (clientInput->batter_aim > BATTER_ANGLE_LIMIT) clientInput->batter_aim = BATTER_ANGLE_LIMIT;
    if (clientInput->batter_aim < -BATTER_ANGLE_LIMIT) clientInput->batter_aim = -BATTER_ANGLE_LIMIT;

    intent_push(
        channel, (IntentMessage){.kind = INTENT_SWING_ANGLE, .as.swing_angle = {.angle = clientInput->batter_aim}}
    );
}

// What the batter's bar shows — see SwingMeterView. Render-only, and the only thing outside this file
// that looks at the widget.
//
// The cursor is the bar's raw level, and on the descent that level IS the value the press would
// declare: the batter aims at the mark he can see and declares exactly it, with nothing in between.
// The committed mark is the client's own copy of what it said, so it appears the instant the human
// presses rather than a wire's delay later — and it survives the WAIT between the two beats, which is
// the whole reason this is a view over the gesture's `beat` and not over its meter's mode.
SwingMeterView swing_widget_view(const SwingWidget* w)
{
    SwingMeterView view = {0};
    view.cursor_live = (w->meter.mode != WIDGET_IDLE && w->meter.counter_max > 0);
    if (view.cursor_live) view.cursor = (float)w->meter.counter / (float)w->meter.counter_max;
    view.power_committed = (w->beat == SWING_BEAT_LOADED || w->beat == SWING_BEAT_COMMITTED);
    if (view.power_committed) view.power = w->power;
    return view;
}

// What the catching side's bar shows: the live cursor of whichever of the pitcher's or thrower's
// widgets is sweeping, or a throw's committed power held until the throw finishes, or the bar's left
// end at rest. Render-only, answered here for the same reason the batter's bar is — the bar IS the
// gesture, and the engine has no business carrying a copy of it.
float catching_widget_view(const ClientInputState* clientInput)
{
    const InputWidget* pitch = &clientInput->pitch_widget.meter;
    const ThrowWidget* throwing = &clientInput->throw_widget;
    if (pitch->mode != WIDGET_IDLE && pitch->counter_max > 0) return (float)pitch->counter / pitch->counter_max;
    if (throwing->meter.mode != WIDGET_IDLE && throwing->meter.counter_max > 0)
        return (float)throwing->meter.counter / throwing->meter.counter_max;
    if (throwing->power_committed) return throwing->power;
    return 0.0f;
}

// The client's input memory, fresh. Initialized once; after that every gesture clears itself when its
// preconditions fail, which is why no physical-world reset ever has to reach in here.
void init_client_input(ClientInputState* clientInput)
{
    for (int i = 0; i < BASE_COUNT; i++) {
        clientInput->run_press_window[i] = 0;
        clientInput->run_armed_player[i] = -1;
    }
    clientInput->pitch_widget.meter.counter = 0;
    clientInput->pitch_widget.meter.counter_max = 0;
    clientInput->pitch_widget.meter.dir = 0;
    clientInput->pitch_widget.meter.mode = WIDGET_IDLE;
    clientInput->pitch_widget.power = 0.0f;
    clientInput->fielding_press = FIELDING_PRESS_IDLE;
    clientInput->throw_widget.meter.counter = 0;
    clientInput->throw_widget.meter.counter_max = 0;
    clientInput->throw_widget.meter.dir = 0;
    clientInput->throw_widget.meter.mode = WIDGET_IDLE;
    clientInput->throw_widget.power_committed = 0;
    clientInput->throw_widget.power = 0.0f;
    clientInput->move_widget.held = 0;
    clientInput->move_widget.control_index = -1;
    clientInput->move_widget.declared = 0;
    clientInput->move_widget.frames_since_declared = 0;
    clientInput->move_widget.point = (Vector3D){0};
    clientInput->batter_widget.highlight = 0;
    clientInput->batter_widget.selected = 0;
    clientInput->batter_aim = 0.0f;
    clientInput->pitch_denied_rule = RULE_NONE;
    clientInput->swing_widget.meter.counter = 0;
    clientInput->swing_widget.meter.counter_max = 0;
    clientInput->swing_widget.meter.dir = 0;
    clientInput->swing_widget.meter.mode = WIDGET_IDLE;
    clientInput->swing_widget.flight_frames = -1;
    clientInput->swing_widget.beat = SWING_BEAT_POWER;
    clientInput->swing_widget.power = 0.0f;
}

// The human's swing — a looping power ping-pong while the pitcher winds up, then a one-way descent
// while the ball is in the air, one press each. It is the pitch's gesture with the beats interleaved
// the other way round, and it declares VALUES at both.
//
//   press KEY_2 during the windup  → power = the sweep's level. The windup is where this belongs:
//                                    the batter loads while the pitcher is still crouching, reading
//                                    the crouch, which is the toss height made physical. That is the
//                                    only channel the fourth law allows — the pitcher's declared
//                                    power is not readable from here and must not become so.
//   press KEY_2 during the flight  → vertical = where the marker has fallen to, on a bar it crosses
//                                    whole whatever power was declared. Contact is timed off the
//                                    ball, so this is the swing's whole timing.
//   press KEY_1 after a power      → withdraw (SWING_PASS). The "väärä!" call: having loaded, the
//                                    batter sees the pitch is not coming to the plate and stops. It
//                                    is worth a ball where swinging and missing is worth a strike,
//                                    which is why it is a message and not merely an absence.
//
// Nothing here reads a declaration back. The gesture's whole progress lives in the widget: `beat` is
// the client's own account of what it has said and `power` its copy of the value, because taking
// either from the ENGINE's copy would be the read-back the fourth law forbids. What the widget reads of the world is
// physical and nothing else — a batter is batting, a ball is in the air — which is why the same code is correct when
// the declaration takes ticks to arrive instead of landing inside the tick that made it. And the descent is sized from
// the ball the client can see, through the same pure solution the engine uses, rather than from the engine's contact
// frame — the pitch's aim meter sizes itself from the windup constants for the same reason.
static void checkSwing(
    const MatchSession* match, ClientInputState* clientInput, const KeyStates* key_states, int swingKey,
    int withdrawKey, TeamControlMode control, IntentChannel* channel
)
{
    if (control == CONTROL_AI) return; // the AI decides two numbers and says them; it has no gesture

    SwingWidget* w = &clientInput->swing_widget;
    const int airborne = (match->ball.pitch_in_flight);

    // The gesture is over when there is no swing to declare into. Asked of the physical world, never
    // of what the engine has stored from us — so a swing cut short by a batter forced to run, a foul
    // reset or the end of an at-bat retires this widget without anything having to reach into it.
    if (!swing_may_be_declared(match)) {
        w->meter.mode = WIDGET_IDLE;
        w->meter.counter_max = 0;
        w->meter.dir = 0;
        w->flight_frames = -1;
        w->beat = SWING_BEAT_POWER;
        w->power = 0.0f;
        return;
    }

    // Solve the flight ONCE, on the frame the ball leaves the hand, from the launch velocity — see
    // SwingWidget. Recomputing it later reads a vertical speed that has been decaying since release.
    if (airborne && w->flight_frames < 0) {
        w->flight_frames =
            calculate_pitch_frame_time(match->ball.velocity.y, GRAVITY, 0.0f, SWING_CONTACT_TWEAK_FRAMES);
    }

    // Move the cursor before anything reads it, and BEFORE the arm chain below — the same order
    // checkPitch uses, and for the same reason. Advancing after arming spent the first frame of every
    // meter the moment it appeared, so the marker was never once drawn at the end it starts from and
    // each sweep was a frame shorter than the length it declares.
    advance_widget(&w->meter);

    // Arm the meter for the beat we are on. Power sweeps ONCE, during the windup, and is then spent:
    // that is what makes it a decision and what puts the batter's commitment before the release,
    // where the four beats need it. The descent arms when the ball is up and a power has been chosen.
    if (w->beat == SWING_BEAT_POWER && w->meter.mode != WIDGET_PING_PONG) {
        w->meter.mode = WIDGET_PING_PONG;
        w->meter.counter = 0;
        w->meter.counter_max = SWING_POWER_SWEEP_FRAMES;
        w->meter.dir = 1;
    } else if (w->beat == SWING_BEAT_POWER && w->meter.mode == WIDGET_PING_PONG && w->meter.dir == 0) {
        // The sweep ran out unpressed. There is not another: this batter is not swinging, and the
        // engine needs no message to know it.
        w->beat = SWING_BEAT_DECLINED;
        w->meter.mode = WIDGET_IDLE;
        w->meter.counter_max = 0;
    } else if (w->beat == SWING_BEAT_LOADED && airborne && w->meter.mode != WIDGET_DESCENT) {
        int sweep = swing_vertical_sweep_frames(w->flight_frames);
        w->meter.mode = WIDGET_DESCENT;
        w->meter.counter = sweep; // starts at the marker's top and falls
        w->meter.counter_max = sweep;
        w->meter.dir = -1;
    }

    // Withdrawing is only meaningful once something has been committed. A batter who let the sweep
    // run out said nothing, so there is nothing of his to take back — the engine's own backstop at
    // contact already gives that batter the same outcome, without a message.
    if (key_states->pressed[control][withdrawKey] == 1 &&
        (w->beat == SWING_BEAT_LOADED || w->beat == SWING_BEAT_COMMITTED)) {
        intent_push(channel, (IntentMessage){.kind = INTENT_SWING_PASS});
        return;
    }

    if (key_states->pressed[control][swingKey] != 1) return;

    if (w->beat == SWING_BEAT_POWER) {
        float power = (float)w->meter.counter / (float)w->meter.counter_max;
        // Our own copy of what we said, kept so the meter can go on SHOWING it while the second beat
        // runs — the pitcher's locked-power marker, on the batting side. Client-local on purpose: it
        // is instant, where the engine's copy of our own declaration is a wire's delay away.
        w->power = power;
        w->beat = SWING_BEAT_LOADED;
        intent_push(channel, (IntentMessage){.kind = INTENT_SWING_POWER, .as.swing_power = {.power = power}});
        // The descent is not armed here. It is armed above, on a frame where the ball is actually in
        // the air — which may be this one or may be several beats away, and the widget does not care.
        w->meter.mode = WIDGET_IDLE;
        w->meter.counter_max = 0;
        w->meter.dir = 0;
    } else if (w->beat == SWING_BEAT_LOADED && w->meter.mode == WIDGET_DESCENT) {
        // The declared value IS the marker's position on the meter the human is watching — the bar
        // maps to [0,1] and nothing is applied on top of it. The descent starts at the extreme
        // whatever power was declared, so the sweet spot passes at the same fraction of every sweep
        // and one learned rhythm works for a bunt and for a full swing alike. Scaling this by the
        // power was the last thing coupling the batter's two decisions, and it made the moment to
        // press depend on a choice already made.
        float vertical = (float)w->meter.counter / (float)w->meter.counter_max;
        w->beat = SWING_BEAT_COMMITTED;
        intent_push(
            channel, (IntentMessage){.kind = INTENT_SWING_VERTICAL, .as.swing_vertical = {.vertical = vertical}}
        );
        w->meter.dir = 0; // stop where it was read; the engine owns what happens at contact
    }
}

static void checkBattingTeamRun(
    const MatchSession* match, ClientInputState* clientInput, const KeyStates* key_states, int key,
    TeamControlMode control, BaseID base, const RefereeState* referee, IntentChannel* channel
)
{
    if (control != CONTROL_AI) {
        // One key per base, mapping the human's single/double press to the explicit RunIntent
        // (intents.h): a SINGLE tap = RUN_FORWARD ("arm / lead") on a settled runner, or RUN_BACK
        // ("come back") on a runner who has stepped off / is mid-run; a DOUBLE tap (a second release
        // within run_press_window frames) = RUN_COMMIT ("run now" — the steal / leg it to the next
        // base). The engine actualizes for the runner's exact state (see base_run in actualize.c).
        // This is honest input→intent interpretation in the input layer — not game logic, not an AI
        // click-sim (the AI declares RUN_COMMIT directly in batting_ai.c).
        if (key_states->released[control][key]) {
            int index = get_base_controller(match, referee, base);
            if (index != -1) {
                RunIntent command;
                if (clientInput->run_press_window[base] > 0) {
                    // Second press inside the window → deliberate "run now".
                    command = RUN_COMMIT;
                    clientInput->run_press_window[base] = 0;
                    clientInput->run_armed_player[base] = -1;
                } else {
                    // First press → arm (settled & unarmed) or disarm / come back (already armed or off the base);
                    // open the double-press window so a fast second tap still commits RUN_COMMIT ("go now").
                    PlayerUnitState state = match->players[index].batting.presence.state;
                    if ((state == PLAYER_STATE_ON_BASE || state == PLAYER_STATE_AT_BAT) &&
                        clientInput->run_armed_player[base] != index) {
                        command = RUN_FORWARD;
                        if (match->players[index].motion.moving == 0) {
                            clientInput->run_armed_player[base] = index;
                        }
                    } else {
                        command = RUN_BACK;
                        clientInput->run_armed_player[base] = -1;
                    }
                    clientInput->run_press_window[base] = RUN_DOUBLE_PRESS_WINDOW;
                }
                intent_push(
                    channel, (IntentMessage){.kind = INTENT_BASE_RUN, .as.base_run = {.base = base, .command = command}}
                );
            }
        }
    } else {
        // The AI declares the run command on its own channel in batting_ai.c
    }
}
