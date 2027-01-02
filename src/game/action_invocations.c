// The human controller: key states and client-local widgets in, value messages on the team's channel out.

#include <math.h>
#include <string.h>
#include "ball_physics.h"
#include "field.h"
#include "key_states.h"
#include "rules_state.h"
#include "intents.h"
#include "world.h"
#include "client_input.h"
#include "action_invocations.h"
#include "ball_catch.h"
#include "fielding.h"
#include "intent_channel.h"
#include "actions/throwing_system.h"
#include "actions/pitching_system.h"
#include "actions_pure/pitching_physics.h" // the windup's crouch, which the aim widget times itself to
#include "actions/batting_system.h" // the batter arc constants — the aim cursor moves across the same arc
#include "actions_pure/swing_geometry.h" // the swing minigame's shape, shared with the engine and the test
#include "actions_pure/batting_physics.h" // the flight solution, so the descent sizes itself from the ball
#include "rules_pure/player_utils.h"
#include "field_layout.h"
#include "runner_paths.h"
#include "vector_math.h"
#include "rules_pure/base_control.h"

// How long after a base-run key release a second release still counts as a double-press (= RUN_COMMIT).
#define RUN_DOUBLE_PRESS_WINDOW 20

// Human pitch meter feel knobs (client-local; the engine windup clock is separate and authoritative).
// Power sweeps match SWING_POWER_SWEEP_FRAMES (36 frames) and aim descents match SWING_VERTICAL_SWEEP_FRAMES
// (52 frames), so both meters carry one steady marker speed regardless of toss height.
#define PITCH_POWER_WIDGET_MAX SWING_POWER_SWEEP_FRAMES
#define PITCH_AIM_SWEEP_FRAMES SWING_VERTICAL_SWEEP_FRAMES
#define PITCH_AIM_FOCAL SWING_VERTICAL_FOCAL // on-the-plate strike mark (4/13), shared with the swing bar

// Human throw charge meter feel knob (client-local). The charge widget rises for CHARGE_FRAMES then holds
// at full; a release samples it to a declared power in [THROW_POWER_MIN, 1]. Independent of the AI windup
// length by design — the engine clock drives only the render gather animation — kept close to
// THROW_WINDUP_MAX_FRAMES for visual coherence.
#define THROW_CHARGE_FRAMES 35 // frames to reach full charge on a held throw (0.7 s at 50 Hz)

static int check_throw_gesture(
    const MatchSession* match, const FieldPositions* field, ClientInputState* input, const KeyStates* keys,
    TeamControlMode control, BaseID target, IntentChannel* channel
);
static void check_move(
    const MatchSession* match, const ArenaGeometry* arena, ClientInputState* input, const KeyStates* keys,
    TeamControlMode control, IntentChannel* channel
);
static void advance_widget(InputWidget* w);
static float charge_to_power(int counter, int counter_max);
static void check_pitch(
    const MatchSession* match, const RefereeState* referee, int correct_pitches_received, PitchRightsState pitch_rights,
    ClientInputState* input, int open_meter, int sample_meter, IntentChannel* channel
);
static void check_batter_selection(
    const MatchSession* match, const Scoreboard* scoreboard, const HalfInningState* half_inning,
    ClientInputState* input, const KeyStates* keys, int change, int select, TeamControlMode control,
    IntentChannel* channel
);
static void check_free_walk_decision(
    const KeyStates* keys, int accept, int reject, TeamControlMode control, IntentChannel* channel
);
static void check_batter_angle(
    const MatchSession* match, ClientInputState* input, const KeyStates* keys, int increase, int decrease,
    TeamControlMode control, IntentChannel* channel
);
static void check_swing(
    const MatchSession* match, ClientInputState* input, const KeyStates* keys, int swing_key, int withdraw_key,
    TeamControlMode control, IntentChannel* channel
);
static void check_batting_lead(
    const MatchSession* match, const FieldPositions* field, ClientInputState* input, const KeyStates* keys,
    TeamControlMode control, const RefereeState* referee, IntentChannel* channel
);
static void check_batting_team_run(
    const MatchSession* match, ClientInputState* input, const KeyStates* keys, int key, TeamControlMode control,
    BaseID base, const RefereeState* referee, IntentChannel* channel
);

// Skip is a whole tap of Action 1 made during the walk. A press that began in the play before it, a throw or a swing
// still held as the last out is called, ends without skipping anything.
static void check_skip(ClientInputState* input, const KeyStates* keys, TeamControlMode control, IntentChannel* channel)
{
    if (team_is_ai(control)) return;
    int* pressed = &input->skip_pressed[control];
    if (keys->pressed[control][KEY_2]) *pressed = 1;
    if (keys->released[control][KEY_2] && *pressed) {
        intent_push(channel, (IntentMessage){.kind = INTENT_SKIP_RETURN});
    }
    if (!keys->down[control][KEY_2]) *pressed = 0;
}

int fielding_primary_pitches(const MatchSession* match, const RefereeState* referee)
{
    const int holder = match->ball.holder;
    return holder != -1 && holder == match->fielding_posts.baseman[BASE_HOME] && fielder_at_post(match, holder) &&
           referee->wounding_evaluation_active != 1;
}

static void check_formation_toggle(
    const MatchSession* match, ClientInputState* input, const KeyStates* keys, TeamControlMode control,
    IntentChannel* channel
)
{
    if (team_is_ai(control)) {
        input->formation_chord_used = false;
        return;
    }
    const int held = keys->down[control][KEY_1];
    const int released = keys->released[control][KEY_1];

    static const int shift_keys[4] = {KEY_LEFT, KEY_RIGHT, KEY_DOWN, KEY_UP};
    static const FieldingFormation shift_formations[4] = {
        FORMATION_SHIFT_LEFT,
        FORMATION_SHIFT_RIGHT,
        FORMATION_SHIFT_SHORT,
        FORMATION_SHIFT_DEEP,
    };

    int dirs = 0;
    int dir_pressed = 0;
    FieldingFormation dir_target = FORMATION_AUTO;
    for (int i = 0; i < 4; i++) {
        if (keys->down[control][shift_keys[i]]) {
            dirs++;
            dir_target = shift_formations[i];
            if (keys->pressed[control][shift_keys[i]]) dir_pressed = 1;
        }
    }

    if (held && dirs > 0) {
        input->direction_spent_on_chord = true;
        if (dirs == 1 && (!input->formation_chord_used || dir_pressed)) {
            const FieldingFormation next =
                (match->fielding_posts.formation == dir_target) ? FORMATION_AUTO : dir_target;
            intent_push(
                channel, (IntentMessage){.kind = INTENT_SET_FORMATION, .as.set_formation = {.formation = next}}
            );
            input->formation_chord_used = true;
        }
    } else if (released && !input->formation_chord_used) {
        const FieldingFormation next =
            (match->fielding_posts.formation == FORMATION_AUTO) ? FORMATION_EDGES : FORMATION_AUTO;
        intent_push(channel, (IntentMessage){.kind = INTENT_SET_FORMATION, .as.set_formation = {.formation = next}});
    }

    if (!held) input->formation_chord_used = false;
}

static void check_fielding_primary(
    const MatchSession* match, const FieldPositions* field, const RefereeState* referee,
    const HalfInningState* half_inning, ClientInputState* input, const KeyStates* keys, TeamControlMode control,
    int primary_pitches, IntentChannel* channel
)
{
    FieldingPress* press = &input->fielding_press;
    if (team_is_ai(control)) {
        *press = FIELDING_PRESS_UNCLAIMED;
        input->leave_ball_armed = 0;
        return;
    }

    const int pressed = keys->pressed[control][KEY_2];
    const int released = keys->released[control][KEY_2];
    const int held = keys->down[control][KEY_2];
    const int can_start = match->catching_action.kind == CATCHING_ACTION_NONE;
    const int has_ball = match->ball.holder != -1;
    const int can_leave = ball_may_be_left(match);
    if (!can_leave) input->leave_ball_armed = 0;

    InputWidget* pitch_meter = &input->pitch_widget.meter;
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
        if (can_leave && directions == 0) {
            input->leave_ball_armed = !input->leave_ball_armed;
            *press = FIELDING_PRESS_LEAVE;
        } else if (!has_ball || match->catching_action.kind == CATCHING_ACTION_THROWING) {
            // A press begun while nobody holds the ball (or while a previous throw finishes) never turns into
            // a drop on release after a catch, and holding a direction with Action 1 preemptively queues a throw.
            *press = FIELDING_PRESS_LEAVE;
        } else {
            *press = primary_pitches && can_start && pitch_meter->mode == WIDGET_IDLE ? FIELDING_PRESS_PITCH_TAP
                                                                                      : FIELDING_PRESS_UNCLAIMED;
        }
    }

    // Holding a direction with Action 1 during an airborne hit queues a throw instead of leaving the ball.
    if (can_leave && held && directions > 0) {
        input->leave_ball_armed = 0;
    }

    if (can_leave && input->leave_ball_armed) {
        intent_push(channel, (IntentMessage){.kind = INTENT_LEAVE_BALL});
    }

    // A direction claims the hold whenever both inputs are down together while holding the ball — either to begin
    // a throw or to re-aim an unpowered gathering throw. Multiple directions spend the hold without naming a target.
    const int throw_charging =
        match->catching_action.kind == CATCHING_ACTION_THROWING && input->throw_widget.meter.mode == WIDGET_CHARGE;
    const int throw_chord = (can_start || throw_charging) && held && has_ball && directions > 0;
    const int throw_engaged = check_throw_gesture(
        match, field, input, keys, control, throw_chord && directions == 1 ? target : BASE_NONE, channel
    );
    if (throw_chord || throw_engaged) {
        *press = FIELDING_PRESS_THROW_CHORD;
        if (pitch_meter->mode == WIDGET_PING_PONG) *pitch_meter = (InputWidget){0};
    } else if (*press == FIELDING_PRESS_PITCH_TAP && (!primary_pitches || !can_start)) {
        *press = FIELDING_PRESS_CANCELLED_PITCH;
    }

    if (*press != FIELDING_PRESS_THROW_CHORD && primary_pitches) {
        // A direction on the release tick could be a missed chord. Never start a pitch on that
        // ambiguity; outside the pitch context an unclaimed release can still drop while moving.
        check_pitch(
            match, referee, half_inning->strikes, half_inning->pitch_rights, input,
            released && *press == FIELDING_PRESS_PITCH_TAP && directions == 0,
            pressed && *press == FIELDING_PRESS_UNCLAIMED, channel
        );
    } else if (released && can_start && *press == FIELDING_PRESS_UNCLAIMED && has_ball) {
        intent_push(channel, (IntentMessage){.kind = INTENT_DROP_BALL});
    }
    if (!held) *press = FIELDING_PRESS_UNCLAIMED;
}

void action_invocations(
    const MatchSession* match, const FieldPositions* field, ClientInputState* input, const KeyStates* keys,
    const Scoreboard* scoreboard, const RefereeState* referee, const HalfInningState* half_inning,
    IntentChannels* channels
)
{
    int batting_team = get_batting_team_index(scoreboard);
    TeamControlMode batting_control = scoreboard->teams[batting_team].control;
    TeamControlMode catching_control = scoreboard->teams[(batting_team + 1) % 2].control;
    input->pitch_denied_rule = RULE_NONE;

    // Tick down base-run double-press windows and self-retire client-local arming memory
    // whenever the physical runner leaves the base or a play reset clears commitments.
    const int play_resetting = (referee->foul_state != FOUL_STATE_NONE) ||
                               (referee->end_of_inning_state != END_INNING_STATE_NONE) ||
                               (referee->next_pair_state != HR_PAIR_STATE_NONE);
    const int flight_ended = input->pitch_was_in_flight && !match->ball.pitch_in_flight;
    input->pitch_was_in_flight = match->ball.pitch_in_flight;
    for (int b = 0; b < BASE_COUNT; b++) {
        if (input->run_press_window[b] > 0) input->run_press_window[b]--;
        if (input->run_armed_player[b] != -1) {
            int ctrl = get_base_controller(match, referee, (BaseID)b);
            PlayerUnitState st = (ctrl != -1) ? match->players[ctrl].batting.presence.state : PLAYER_STATE_OUT;
            // A pitch that ends has settled every base runner's order; the batter's waits for the hit.
            const int order_settled = b != BASE_HOME && flight_ended;
            if (play_resetting || order_settled || ctrl != input->run_armed_player[b] ||
                (st != PLAYER_STATE_ON_BASE && st != PLAYER_STATE_AT_BAT && st != PLAYER_STATE_LEADING)) {
                input->run_armed_player[b] = -1;
            }
        }
    }

    // Retire finished pitch and throw widgets every frame by observing physical world state.
    const CatchingActionKind catching = match->catching_action.kind;
    const int primary_pitches = fielding_primary_pitches(match, referee);
    {
        InputWidget* w = &input->pitch_widget.meter;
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
    {
        ThrowWidget* tw = &input->throw_widget;
        if (tw->meter.mode != WIDGET_IDLE && catching != CATCHING_ACTION_THROWING) {
            tw->meter.mode = WIDGET_IDLE;
            tw->meter.counter_max = 0;
            tw->meter.dir = 0;
            tw->target = BASE_NONE;
        }
        if (tw->power_committed && catching != CATCHING_ACTION_THROWING &&
            (match->ball.thrown_to == BASE_NONE || match->ball.flight_has_hit_ground)) {
            tw->power_committed = 0;
            tw->power = 0.0f;
        }
    }

    // During a dead-ball return, retire client-local gestures cleanly and offer only Action 1 skip.
    if (match->return_play.kind != RETURN_NONE) {
        input->fielding_press = FIELDING_PRESS_UNCLAIMED;
        input->leave_ball_armed = 0;
        input->formation_chord_used = false;
        input->direction_spent_on_chord = false;
        memset(input->lead_hold_ticks, 0, sizeof(input->lead_hold_ticks));
        memset(input->lead_dir_spent, 0, sizeof(input->lead_dir_spent));
        input->pitch_widget.meter.mode = WIDGET_IDLE;
        input->pitch_widget.meter.counter_max = 0;
        input->pitch_widget.meter.dir = 0;
        input->throw_widget.meter.mode = WIDGET_IDLE;
        input->throw_widget.meter.counter_max = 0;
        input->throw_widget.meter.dir = 0;
        input->throw_widget.target = BASE_NONE;
        input->throw_widget.power_committed = 0;
        input->throw_widget.power = 0.0f;
        input->swing_widget = (SwingWidget){.flight_frames = -1};
        input->batter_widget.selected = 0;
        input->batter_widget.highlight = 0;

        if (team_is_ai(batting_control) && team_is_ai(catching_control)) {
            check_skip(input, keys, CONTROL_PLAYER_1, &channels->batting);
        } else {
            check_skip(input, keys, batting_control, &channels->batting);
            check_skip(input, keys, catching_control, &channels->catching);
        }
        return;
    }
    memset(input->skip_pressed, 0, sizeof(input->skip_pressed));

    check_fielding_primary(
        match, field, referee, half_inning, input, keys, catching_control, primary_pitches, &channels->catching
    );
    check_formation_toggle(match, input, keys, catching_control, &channels->catching);
    check_move(match, &field->arena, input, keys, catching_control, &channels->catching);

    // If both offers are open simultaneously, resolve the free walk first.
    if (match->offers.free_walk == 1) {
        check_free_walk_decision(keys, KEY_2, KEY_1, batting_control, &channels->batting);
    } else if (match->offers.batter_seat == 1) {
        check_batter_selection(
            match, scoreboard, half_inning, input, keys, KEY_1, KEY_2, batting_control, &channels->batting
        );
    }
    if (match->offers.batter_seat != 1) {
        input->batter_widget.selected = 0;
        input->batter_widget.highlight = 0;
    }
    check_batter_angle(match, input, keys, KEY_PLUS, KEY_MINUS, batting_control, &channels->batting);
    check_swing(match, input, keys, KEY_2, KEY_1, batting_control, &channels->batting);
    check_batting_lead(match, field, input, keys, batting_control, referee, &channels->batting);

    check_batting_team_run(match, input, keys, KEY_DOWN, batting_control, BASE_HOME, referee, &channels->batting);
    check_batting_team_run(match, input, keys, KEY_LEFT, batting_control, BASE_FIRST, referee, &channels->batting);
    check_batting_team_run(match, input, keys, KEY_RIGHT, batting_control, BASE_SECOND, referee, &channels->batting);
    check_batting_team_run(match, input, keys, KEY_UP, batting_control, BASE_THIRD, referee, &channels->batting);
}

static void arm_throw_charge(ThrowWidget* gesture, BaseID target)
{
    gesture->target = target;
    gesture->power_committed = 0;
    gesture->power = 0.0f;
    gesture->meter = (InputWidget){.counter = 0, .counter_max = THROW_CHARGE_FRAMES, .dir = 1, .mode = WIDGET_CHARGE};
}

static int check_throw_gesture(
    const MatchSession* match, const FieldPositions* field, ClientInputState* input, const KeyStates* keys,
    TeamControlMode control, BaseID target, IntentChannel* channel
)
{
    const CatchingActionKind catching = match->catching_action.kind;
    ThrowWidget* gesture = &input->throw_widget;
    InputWidget* w = &gesture->meter;

    if (catching == CATCHING_ACTION_THROWING && w->mode == WIDGET_CHARGE) {
        if (keys->released[control][KEY_2] || !keys->down[control][KEY_2]) {
            advance_widget(w);
            float bar_level = (w->counter_max > 0) ? (float)w->counter / (float)w->counter_max : 0.0f;
            if (bar_level < 0.0f) bar_level = 0.0f;
            if (bar_level > 1.0f) bar_level = 1.0f;
            float power = charge_to_power(w->counter, w->counter_max);
            intent_push(channel, (IntentMessage){.kind = INTENT_THROW_POWER, .as.throw_power = {.power = power}});
            gesture->power_committed = 1;
            gesture->power = bar_level;
            gesture->target = BASE_NONE;
            *w = (InputWidget){0};
            return 1;
        }
        if (target != BASE_NONE && target != gesture->target && throw_may_begin(match, field, target).allowed) {
            intent_push(channel, (IntentMessage){.kind = INTENT_THROW_TARGET, .as.throw_target = {.base = target}});
            arm_throw_charge(gesture, target);
            return 1;
        }
        advance_widget(w);
        return 1;
    }

    if (target != BASE_NONE) {
        intent_push(channel, (IntentMessage){.kind = INTENT_THROW_TARGET, .as.throw_target = {.base = target}});
        if (throw_may_begin(match, field, target).allowed) {
            arm_throw_charge(gesture, target);
        }
        return 1;
    }
    return 0;
}

static void order_to(IntentChannel* channel, Vector3D point)
{
    intent_push(channel, (IntentMessage){.kind = INTENT_MOVE_TARGET, .as.move_target.point = point});
}

// Whether the ball-holder is still the one this human steered, in the same possession.
static bool still_steered(const MatchSession* match, const SteeredFielder* steered)
{
    const int holder = match->ball.holder;
    return steered->fielder != -1 && holder != -1 && steered->fielder == holder && !pitch_is_being_delivered(match);
}

// Steering the ball-holder: fielders without the ball follow their instinct uninterrupted so touching a direction
// while the ball is loose never hijacks a chaser. Once a fielder holds the ball, holding direction keys runs him
// that way and releasing leaves him standing there.
// Holding KEY_2 (throw) or KEY_1 (formation shift) means the chord owns the direction keys, and a direction that
// has aimed a chord stays spent until it is let go.
static void check_move(
    const MatchSession* match, const ArenaGeometry* arena, ClientInputState* input, const KeyStates* keys,
    TeamControlMode control, IntentChannel* channel
)
{
    if (control == CONTROL_AI) return;
    const int right = keys->down[control][KEY_RIGHT] - keys->down[control][KEY_LEFT];
    const int down = keys->down[control][KEY_DOWN] - keys->down[control][KEY_UP];
    const bool pointing = right != 0 || down != 0;
    if (!pointing) input->direction_spent_on_chord = false;
    if (pointing && match->catching_action.kind == CATCHING_ACTION_THROWING) input->direction_spent_on_chord = true;

    if (!still_steered(match, &input->steered)) input->steered.fielder = -1;
    const int holder = match->ball.holder;
    if (holder == -1 || pitch_is_being_delivered(match)) return;

    if (pointing && !input->direction_spent_on_chord && !keys->down[control][KEY_2] && !keys->down[control][KEY_1]) {
        const Vector3D here = match->players[holder].body.location;
        input->steered = (SteeredFielder){.fielder = holder, .place = here};
        order_to(channel, field_boundary_point_along(arena, &here, (float)right, (float)down));
    } else if (input->steered.fielder != -1) {
        order_to(channel, input->steered.place);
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
static void check_pitch(
    const MatchSession* match, const RefereeState* referee, int correct_pitches_received, PitchRightsState pitch_rights,
    ClientInputState* input, int open_meter, int sample_meter, IntentChannel* channel
)
{
    PitchWidget* gesture = &input->pitch_widget;
    InputWidget* w = &gesture->meter;
    const CatchingActionKind catching = match->catching_action.kind;

    advance_widget(w);

    if (!open_meter && !sample_meter) {
        return;
    }

    if (catching != CATCHING_ACTION_PITCHING) {
        if (open_meter && w->mode == WIDGET_IDLE) {
            Permission p = pitch_may_begin(match, referee, correct_pitches_received, pitch_rights);
            if (p.allowed) {
                w->mode = WIDGET_PING_PONG;
                w->counter = 0;
                w->counter_max = PITCH_POWER_WIDGET_MAX;
                w->dir = 1;
            } else {
                input->pitch_denied_rule = p.denied_by;
            }
        } else if (sample_meter && w->mode == WIDGET_PING_PONG) {
            // Squaring the bar fraction makes an ordinary press a true low pitch while reaching a 10 m tolppa at peak.
            float level = (float)w->counter / (float)w->counter_max;
            float power = level * level;
            intent_push(channel, (IntentMessage){.kind = INTENT_PITCH_POWER, .as.pitch_power = {.power = power}});
            gesture->power = power;
            w->mode = WIDGET_DESCENT;
            w->counter = PITCH_AIM_SWEEP_FRAMES;
            w->counter_max = PITCH_AIM_SWEEP_FRAMES;
            w->dir = -1;
        }
    } else if (sample_meter && w->mode == WIDGET_DESCENT && w->dir != 0) {
        float f = (float)w->counter / (float)w->counter_max;
        float dir = (f - PITCH_AIM_FOCAL) * PITCH_AIM_SCALE;
        if (dir < -1.0f) dir = -1.0f;
        if (dir > 1.0f) dir = 1.0f;
        intent_push(channel, (IntentMessage){.kind = INTENT_PITCH_AIM, .as.pitch_aim = {.direction = dir}});
        w->dir = 0;
    }
}

static void check_batter_selection(
    const MatchSession* match, const Scoreboard* scoreboard, const HalfInningState* half_inning,
    ClientInputState* input, const KeyStates* keys, int change, int select, TeamControlMode control,
    IntentChannel* channel
)
{
    if (control == CONTROL_AI) return;

    BatterSelectWidget* w = &input->batter_widget;

    int candidates[BATTER_CANDIDATE_MAX];
    const int count = list_batter_candidates(match, scoreboard, half_inning, candidates);
    if (count <= 0) return;

    if (w->highlight < 0 || w->highlight >= count) w->highlight = 0;

    if (keys->released[control][change] == 1) {
        w->highlight = (w->highlight + 1) % count;
        w->selected = 0;
    } else if (keys->released[control][select] == 1) {
        w->selected = 1;
    }

    if (w->selected) {
        intent_push(
            channel,
            (IntentMessage){.kind = INTENT_SELECT_BATTER, .as.select_batter = {.index = candidates[w->highlight]}}
        );
    }
}

static void
check_free_walk_decision(const KeyStates* keys, int accept, int reject, TeamControlMode control, IntentChannel* channel)
{
    if (control == CONTROL_AI) return;
    if (keys->released[control][accept] == 1) {
        intent_push(channel, (IntentMessage){.kind = INTENT_TAKE_FREE_WALK, .as.free_walk = {.accept = 1}});
    } else if (keys->released[control][reject] == 1) {
        intent_push(channel, (IntentMessage){.kind = INTENT_TAKE_FREE_WALK, .as.free_walk = {.accept = 0}});
    }
}

static void check_batter_angle(
    const MatchSession* match, ClientInputState* input, const KeyStates* keys, int increase, int decrease,
    TeamControlMode control, IntentChannel* channel
)
{
    if (control == CONTROL_AI) return;

    if (!batting_cycle_is_open(&match->at_bat)) {
        input->batter_aim = 0.0f;
        return;
    }

    if (keys->down[control][increase] == 1) {
        input->batter_aim += BATTER_ANGLE_SPEED_CONSTANT;
    } else if (keys->down[control][decrease] == 1) {
        input->batter_aim -= BATTER_ANGLE_SPEED_CONSTANT;
    }
    if (input->batter_aim > BATTER_ANGLE_LIMIT) input->batter_aim = BATTER_ANGLE_LIMIT;
    if (input->batter_aim < -BATTER_ANGLE_LIMIT) input->batter_aim = -BATTER_ANGLE_LIMIT;

    intent_push(channel, (IntentMessage){.kind = INTENT_SWING_ANGLE, .as.swing_angle = {.angle = input->batter_aim}});
}

// What the batter's bar shows — see MeterView. Render-only, and the only thing outside this file
// that looks at the widget.
//
// The cursor is the bar's raw level, and on the descent that level IS the value the press would
// declare: the batter aims at the mark he can see and declares exactly it, with nothing in between.
// The committed mark is the client's own copy of what it said, so it appears the instant the human
// presses rather than a wire's delay later — and it survives the WAIT between the two beats.
MeterView swing_widget_view(const SwingWidget* w)
{
    MeterView view = {0};
    view.cursor_live = (w->meter.mode != WIDGET_IDLE && w->meter.counter_max > 0);
    if (view.cursor_live) view.cursor = (float)w->meter.counter / (float)w->meter.counter_max;
    view.power_committed = (w->beat == SWING_BEAT_LOADED || w->beat == SWING_BEAT_COMMITTED);
    if (view.power_committed) view.power = w->power;

    if (w->meter.mode == WIDGET_DESCENT && w->meter.counter_max > 0) {
        view.face = METER_FACE_TARGET;
        view.target_center = SWING_VERTICAL_FOCAL;
        view.target_half = swing_contact_half_width(w->contact_vy);
    } else if (w->meter.mode == WIDGET_PING_PONG || view.power_committed) {
        view.face = METER_FACE_POWER;
        view.mark = SWING_BUNT_MAX_POWER;
    } else {
        view.face = METER_FACE_IDLE;
    }
    return view;
}

// What the catching side's bar shows: pitch power/aim or throw charge/committed power, or IDLE at rest.
// Render-only, answered here for the same reason the batter's bar is — the bar IS the gesture.
MeterView catching_widget_view(const ClientInputState* clientInput)
{
    MeterView view = {0};
    const InputWidget* pitch = &clientInput->pitch_widget.meter;
    const ThrowWidget* throwing = &clientInput->throw_widget;

    if (pitch->mode == WIDGET_PING_PONG && pitch->counter_max > 0) {
        view.face = METER_FACE_POWER;
        view.cursor_live = 1;
        view.cursor = (float)pitch->counter / (float)pitch->counter_max;
        return view;
    }
    if (pitch->mode == WIDGET_DESCENT && pitch->counter_max > 0) {
        const float power = clientInput->pitch_widget.power;
        view.face = METER_FACE_TARGET;
        view.cursor_live = 1;
        view.cursor = (float)pitch->counter / (float)pitch->counter_max;
        view.power_committed = 1;
        view.power = (power > 0.0f) ? sqrtf(power) : 0.0f;
        view.target_center = PITCH_AIM_FOCAL;
        view.target_half = pitch_plate_direction_half_width(power) / PITCH_AIM_SCALE;
        return view;
    }
    if (throwing->meter.mode != WIDGET_IDLE && throwing->meter.counter_max > 0) {
        view.face = METER_FACE_POWER;
        view.cursor_live = 1;
        view.cursor = (float)throwing->meter.counter / (float)throwing->meter.counter_max;
        return view;
    }
    if (throwing->power_committed) {
        view.face = METER_FACE_POWER;
        view.power_committed = 1;
        view.power = throwing->power;
        return view;
    }
    view.face = METER_FACE_IDLE;
    return view;
}

// The client's input memory, fresh. Initialized once; after that every gesture clears itself when its
// preconditions fail, which is why no physical-world reset ever has to reach in here.
void init_client_input(ClientInputState* input)
{
    for (int i = 0; i < BASE_COUNT; i++) {
        input->run_press_window[i] = 0;
        input->run_armed_player[i] = -1;
        input->lead_hold_ticks[i] = 0;
        input->lead_dir_spent[i] = false;
    }
    input->pitch_was_in_flight = 0;
    input->leave_ball_armed = 0;
    input->steered.fielder = -1;
    memset(input->skip_pressed, 0, sizeof(input->skip_pressed));
    input->pitch_widget.meter.counter = 0;
    input->pitch_widget.meter.counter_max = 0;
    input->pitch_widget.meter.dir = 0;
    input->pitch_widget.meter.mode = WIDGET_IDLE;
    input->pitch_widget.power = 0.0f;
    input->fielding_press = FIELDING_PRESS_UNCLAIMED;
    input->throw_widget.meter.counter = 0;
    input->throw_widget.meter.counter_max = 0;
    input->throw_widget.meter.dir = 0;
    input->throw_widget.meter.mode = WIDGET_IDLE;
    input->throw_widget.target = BASE_NONE;
    input->throw_widget.power_committed = 0;
    input->throw_widget.power = 0.0f;
    input->batter_widget.highlight = 0;
    input->batter_widget.selected = 0;
    input->batter_aim = 0.0f;
    input->pitch_denied_rule = RULE_NONE;
    input->swing_widget.meter.counter = 0;
    input->swing_widget.meter.counter_max = 0;
    input->swing_widget.meter.dir = 0;
    input->swing_widget.meter.mode = WIDGET_IDLE;
    input->swing_widget.flight_frames = -1;
    input->swing_widget.contact_vy = 0.0f;
    input->swing_widget.beat = SWING_BEAT_POWER;
    input->swing_widget.power = 0.0f;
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
static void check_swing(
    const MatchSession* match, ClientInputState* input, const KeyStates* keys, int swing_key, int withdraw_key,
    TeamControlMode control, IntentChannel* channel
)
{
    if (control == CONTROL_AI) return;

    SwingWidget* w = &input->swing_widget;
    const int airborne = (match->ball.pitch_in_flight);

    if (!swing_may_be_declared(match)) {
        w->meter.mode = WIDGET_IDLE;
        w->meter.counter_max = 0;
        w->meter.dir = 0;
        w->flight_frames = -1;
        w->contact_vy = 0.0f;
        w->beat = SWING_BEAT_POWER;
        w->power = 0.0f;
        return;
    }

    // Solve flight time and contact fall speed once at release from the physical ball.
    if (airborne && w->flight_frames < 0) {
        BallInfo probe = match->ball;
        int ticks = 0;
        while (probe.moving && !probe.on_ground &&
               !(probe.velocity.y < 0.0f && probe.location.y <= BAT_CONTACT_HEIGHT)) {
            ticks++;
            const BallTouch touch = ball_step(&probe, NULL, false);
            if (touch.bounced || touch.settled) break;
        }
        w->flight_frames = ticks;
        w->contact_vy = probe.velocity.y;
    }

    advance_widget(&w->meter);

    if (w->beat == SWING_BEAT_POWER && w->meter.mode != WIDGET_PING_PONG) {
        w->meter.mode = WIDGET_PING_PONG;
        w->meter.counter = 0;
        w->meter.counter_max = SWING_POWER_SWEEP_FRAMES;
        w->meter.dir = 1;
    } else if (w->beat == SWING_BEAT_POWER && w->meter.mode == WIDGET_PING_PONG && w->meter.dir == 0) {
        w->beat = SWING_BEAT_DECLINED;
        w->meter.mode = WIDGET_IDLE;
        w->meter.counter_max = 0;
    } else if (w->beat == SWING_BEAT_LOADED && airborne && w->meter.mode != WIDGET_DESCENT) {
        int sweep = swing_vertical_sweep_frames(w->flight_frames);
        w->meter.mode = WIDGET_DESCENT;
        w->meter.counter = sweep;
        w->meter.counter_max = sweep;
        w->meter.dir = -1;
    }

    if (keys->pressed[control][withdraw_key] == 1 &&
        (w->beat == SWING_BEAT_LOADED || w->beat == SWING_BEAT_COMMITTED)) {
        intent_push(channel, (IntentMessage){.kind = INTENT_SWING_PASS});
        return;
    }

    if (keys->pressed[control][swing_key] != 1) return;

    if (w->beat == SWING_BEAT_POWER) {
        float power = (float)w->meter.counter / (float)w->meter.counter_max;
        w->power = power;
        w->beat = SWING_BEAT_LOADED;
        intent_push(channel, (IntentMessage){.kind = INTENT_SWING_POWER, .as.swing_power = {.power = power}});
        w->meter.mode = WIDGET_IDLE;
        w->meter.counter_max = 0;
        w->meter.dir = 0;
    } else if (w->beat == SWING_BEAT_LOADED && w->meter.mode == WIDGET_DESCENT) {
        float vertical = (float)w->meter.counter / (float)w->meter.counter_max;
        w->beat = SWING_BEAT_COMMITTED;
        intent_push(
            channel, (IntentMessage){.kind = INTENT_SWING_VERTICAL, .as.swing_vertical = {.vertical = vertical}}
        );
        w->meter.dir = 0;
    }
}

static float physical_lead_metres(const MatchSession* match, const FieldPositions* field, int runner, BaseID base)
{
    if (base != BASE_FIRST && base != BASE_SECOND) return 0.0f;
    const Vector3D centre = (base == BASE_FIRST) ? field->first_base : field->second_base;
    const float beyond = vec3_distance_xz(&match->players[runner].body.location, &centre) - BASE_RADIUS;
    return (beyond > 0.0f) ? beyond : 0.0f;
}

// Standing lead control (granular per base, zero conflict with standalone Action 2):
//   - Hold Action 2 (KEY_1) + hold Left (1st) or Right (2nd) past LEAD_HOLD_THRESHOLD_TICKS while calm
//     at home -> smoothly walks that runner outward and plants him right where he stands on release.
//   - Hold Action 2 (KEY_1) + quick-click Left (1st) or Right (2nd) -> resets that base's standing lead
//     to 0 m so the runner promptly runs back onto his base.
// Standalone Action 2 never touches leads (stays dedicated to batter select, free walk, swing cancel).
#define LEAD_HOLD_THRESHOLD_TICKS 10
#define LEAD_WALK_LOOKAHEAD_METRES 0.35f

static void check_batting_lead(
    const MatchSession* match, const FieldPositions* field, ClientInputState* input, const KeyStates* keys,
    TeamControlMode control, const RefereeState* referee, IntentChannel* channel
)
{
    if (team_is_ai(control)) return;

    const bool offers_open = match->offers.free_walk != 0 || match->offers.batter_seat != 0;
    const int lukkari = match->fielding_posts.baseman[BASE_HOME];
    const bool calm = !offers_open && lukkari != -1 && match->ball.holder == lukkari &&
                      fielder_guards_base(match, field, lukkari, BASE_HOME) &&
                      match->catching_action.kind == CATCHING_ACTION_NONE && !match->ball.pitch_in_flight;

    static const BaseID lead_bases[2] = {BASE_FIRST, BASE_SECOND};
    static const int lead_keys[2] = {KEY_LEFT, KEY_RIGHT};

    for (int k = 0; k < 2; k++) {
        const BaseID base = lead_bases[k];
        const int key = lead_keys[k];
        const bool chord_held =
            !offers_open && !pitch_is_being_delivered(match) && keys->down[control][KEY_1] && keys->down[control][key];

        if (chord_held) {
            input->lead_hold_ticks[base]++;
            input->lead_dir_spent[base] = true;
            if (input->lead_hold_ticks[base] >= LEAD_HOLD_THRESHOLD_TICKS && calm) {
                const int runner = get_base_controller(match, referee, base);
                if (runner != -1) {
                    const PlayerUnitState state = match->players[runner].batting.presence.state;
                    if (state == PLAYER_STATE_ON_BASE || state == PLAYER_STATE_LEADING) {
                        const float phys = physical_lead_metres(match, field, runner, base);
                        const float limit = runner_max_lead_metres(field, base);
                        const float ahead = fminf(phys + LEAD_WALK_LOOKAHEAD_METRES, limit);
                        intent_push(
                            channel, (IntentMessage){.kind = INTENT_RUNNER_LEAD,
                                                     .as.runner_lead = {.base = base, .metres = ahead}}
                        );
                    }
                }
            }
            continue;
        }

        if (input->lead_hold_ticks[base] > 0) {
            if (!offers_open && !pitch_is_being_delivered(match)) {
                const int runner = get_base_controller(match, referee, base);
                if (runner != -1) {
                    const PlayerUnitState state = match->players[runner].batting.presence.state;
                    if (input->lead_hold_ticks[base] < LEAD_HOLD_THRESHOLD_TICKS) {
                        if (state == PLAYER_STATE_ON_BASE || state == PLAYER_STATE_LEADING ||
                            (state == PLAYER_STATE_RUNNING && match->players[runner].path.going_forward == 0)) {
                            intent_push(
                                channel, (IntentMessage){.kind = INTENT_RUNNER_LEAD,
                                                         .as.runner_lead = {.base = base, .metres = 0.0f}}
                            );
                        }
                    } else if (calm && state == PLAYER_STATE_LEADING) {
                        // Plant the runner right where he stands on release (zero runaway coasting).
                        const float phys = physical_lead_metres(match, field, runner, base);
                        intent_push(
                            channel, (IntentMessage){.kind = INTENT_RUNNER_LEAD,
                                                     .as.runner_lead = {.base = base, .metres = phys}}
                        );
                    }
                }
            }
            input->lead_hold_ticks[base] = 0;
        }
    }
}

static void check_batting_team_run(
    const MatchSession* match, ClientInputState* input, const KeyStates* keys, int key, TeamControlMode control,
    BaseID base, const RefereeState* referee, IntentChannel* channel
)
{
    if (control == CONTROL_AI) return;
    if (!keys->released[control][key]) return;
    if (input->lead_dir_spent[base]) {
        input->lead_dir_spent[base] = false;
        return;
    }

    int index = get_base_controller(match, referee, base);
    if (index == -1) return;

    RunnerOrder order;
    if (input->run_press_window[base] > 0) {
        order = RUNNER_ORDER_NOW;
        input->run_press_window[base] = 0;
        input->run_armed_player[base] = -1;
    } else {
        const PlayerUnitState state = match->players[index].batting.presence.state;
        const bool throw_live =
            match->catching_action.kind == CATCHING_ACTION_THROWING ||
            (match->ball.holder == -1 && !match->ball.pitch_in_flight && !match->ball.batted_in_flight);
        if (throw_live && state == PLAYER_STATE_LEADING) {
            // Immediate manual duck-back during a pickoff gather or throw flight (keeps standing lead).
            order = RUNNER_ORDER_RETURN;
            input->run_armed_player[base] = -1;
        } else if ((state == PLAYER_STATE_ON_BASE || state == PLAYER_STATE_AT_BAT || state == PLAYER_STATE_LEADING) &&
                   input->run_armed_player[base] != index) {
            order = RUNNER_ORDER_WITH_PITCH;
            input->run_armed_player[base] = index;
        } else if (state == PLAYER_STATE_ON_BASE || state == PLAYER_STATE_AT_BAT || state == PLAYER_STATE_LEADING) {
            order = RUNNER_ORDER_STAY;
            input->run_armed_player[base] = -1;
        } else {
            order = RUNNER_ORDER_RETURN;
            input->run_armed_player[base] = -1;
        }
        input->run_press_window[base] = RUN_DOUBLE_PRESS_WINDOW;
    }
    intent_push(
        channel, (IntentMessage){.kind = INTENT_RUNNER_ORDER, .as.runner_order = {.base = base, .order = order}}
    );
}
