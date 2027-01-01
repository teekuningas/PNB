#include "fielding.h"
#include "test_helpers.h"
#include "scripted_harness.h"
#include <stdio.h>
#include "key_states.h"
#include "world.h"
#include "client_input.h"
#include "action_invocations.h" // catching_widget_view — what the thrower sees on the bar
#include "actions/throwing_system.h" // THROW_WINDUP_MAX_FRAMES (release-window budget)
#include "ball_flight.h"
#include <math.h>

/*
 * Scripted-human THROW test — the human input→intent path for the throw (the phased shape and the
 * engine↔client fix), driven entirely through the real action_invocations via scripted KeyStates (no AI, no
 * direct state pokes).
 *
 * It proves the two-frame gesture: holding KEY_2 + a direction declares INITIATED (direction) and STARTS a
 * client-local CHARGE widget; the widget builds while the key is held; releasing KEY_2 SAMPLES the widget and
 * completes the intent as COMMITTED with power as a VALUE. The power comes from the client widget, never the
 * engine clock; the ENGINE then releases the ball once its windup for that power completes. The human
 * here is the catching team, holding the ball at home; it throws a pickoff to first (home→first is far enough
 * to throw) instead of pitching.
 */

#define HUMAN_PAD CONTROL_PLAYER_1 /* the catching team is the human (holds the ball at home to start) */

// Tick until the human controls the pitcher holding the ball at home with no catching action in progress —
// the same idle ready state the pitch test reaches, but here the human will THROW to a base.
static int tick_until_ball_holder_ready(ScriptedGame* g, int budget)
{
    for (int i = 0; i < budget; i++) {
        scripted_tick(g);
        MatchSession* m = scripted_match(g);
        int p = m->fielding_posts.baseman[0];
        if (p != -1 && m->ball.holder == p && m->catching.controlled_fielder == p &&
            m->catching_action.kind == CATCHING_ACTION_NONE && !m->ball.pitch_in_flight) {
            return 1;
        }
    }
    return 0;
}

// Hold KEY_2 + a direction to gather a throw, hold to build power, release KEY_2 to fire → the ball is
// thrown to the chosen base.
int test_scripted_throw_hold_release_to_base(void)
{
    ScriptedGame* g = scripted_create(0, 1, CONTROL_AI, HUMAN_PAD, 0x2C0FFEE1u);
    ASSERT_NOT_NULL(g, "scripted_create returned NULL");
    ASSERT(tick_until_ball_holder_ready(g, 8000), "never reached a human ball-holder ready state");

    MatchSession* m = scripted_match(g);
    int thrower = m->ball.holder;
    ASSERT(thrower >= 0, "the human should hold the ball at home");

    // The client-local throw charge widget — the human's power comes from THIS, never the engine clock.
    InputWidget* tw = &scripted_state(g)->client_input->throw_widget.meter;

    // Begin the gesture: hold KEY_2 + KEY_LEFT (a pickoff throw to first). One tick to register the hold.
    scripted_hold(g, HUMAN_PAD, KEY_2);
    scripted_hold(g, HUMAN_PAD, KEY_LEFT);
    scripted_tick(g);

    // The windup is now running (GATHERING → the engine's THROWING), ball still in hand, and the client
    // charge widget is armed (CHARGE mode) — the input mechanism that will carry the declared power.
    ASSERT_EQ(
        CATCHING_ACTION_THROWING, (int)m->catching_action.kind,
        "holding KEY_2 + a direction must begin the throw windup"
    );
    ASSERT_EQ(thrower, m->ball.holder, "the ball is still in hand while gathering");
    ASSERT_EQ((int)WIDGET_CHARGE, (int)tw->mode, "the client charge widget must arm when the gather begins");

    // Keep holding to build power (the charge widget rises while held) — the throw must NOT auto-release.
    scripted_run(g, 20);
    ASSERT_EQ(thrower, m->ball.holder, "a held throw does not auto-release before the human lets go");
    ASSERT_EQ(CATCHING_ACTION_THROWING, (int)m->catching_action.kind, "still gathering while held");
    ASSERT(tw->counter > 0, "the client charge widget builds power while KEY_2 is held (the input signal)");

    // Release KEY_2 → completes the intent as COMMITTED (power sampled from the widget); the ENGINE then
    // releases the ball once its windup for that power finishes (the gather ran while held, so it fires
    // within a few frames of key-up — but never on the raw release edge).
    scripted_release(g, HUMAN_PAD, KEY_2);
    int released = 0;
    for (int i = 0; i < THROW_WINDUP_MAX_FRAMES && !released; i++) {
        scripted_tick(g);
        if (m->ball.holder == -1) released = 1;
    }
    float vx = m->ball.velocity.x, vz = m->ball.velocity.z;
    float horiz = sqrtf(vx * vx + vz * vz);
    int widget_retired = (tw->mode == WIDGET_IDLE); // the sampled widget is retired at the release edge

    int failed = scripted_failed(g);
    char reason[SIM_FAIL_REASON_LEN];
    snprintf(reason, sizeof(reason), "%s", scripted_fail_reason(g));
    scripted_destroy(g);

    ASSERT(!failed, reason);
    ASSERT(released, "releasing KEY_2 must fire the throw (the ball leaves the hand)");
    ASSERT(horiz > 0.01f, "the thrown ball must have a real horizontal velocity");
    ASSERT(widget_retired, "the client charge widget is retired once its value is sampled into the declaration");
    return TEST_PASSED;
}

// Releasing KEY_2 commits the throw power and keeps that level visible on the catching bar while the
// throw finishes winding up and flying cleanly, then returns the bar to rest once caught or grounded.
int test_scripted_throw_committed_power_stays_on_bar(void)
{
    ScriptedGame* g = scripted_create(0, 1, CONTROL_AI, HUMAN_PAD, 0x2C0FFEE2u);
    ASSERT_NOT_NULL(g, "scripted_create returned NULL");
    ASSERT(tick_until_ball_holder_ready(g, 8000), "never reached a human ball-holder ready state");

    MatchSession* m = scripted_match(g);
    const ClientInputState* ci = scripted_state(g)->client_input;

    // Hold KEY_2 + KEY_LEFT to charge a throw to 1st base.
    scripted_hold(g, HUMAN_PAD, KEY_2);
    scripted_hold(g, HUMAN_PAD, KEY_LEFT);
    scripted_run(g, 21); // 1 tick to arm + 20 ticks charging

    MeterView before_release = catching_widget_view(ci);
    ASSERT_EQ((int)METER_FACE_POWER, (int)before_release.face, "charging throw uses the power bar face");
    ASSERT(
        before_release.cursor_live && before_release.cursor > 0.3f, "bar must show the rising throw charge while held"
    );

    // Release KEY_2: the live charge meter retires, but the committed power stays visible on the bar.
    scripted_release(g, HUMAN_PAD, KEY_2);
    scripted_release(g, HUMAN_PAD, KEY_LEFT);
    scripted_tick(g);

    MeterView after_release = catching_widget_view(ci);
    ASSERT_EQ(WIDGET_IDLE, (int)ci->throw_widget.meter.mode, "charge meter retires on KEY_2 release");
    ASSERT_EQ(1, ci->throw_widget.power_committed, "committed throw power flag must arm on release");
    ASSERT_EQ(1, after_release.power_committed, "bar view carries the committed throw mark");
    ASSERT_EQ(0, after_release.cursor_live, "live needle retires on release");
    ASSERT(after_release.power >= before_release.cursor, "committed bar level must not drop back to 0 on release");
    const float committed_level = after_release.power;

    // Watch every frame through windup and clean airborne flight: the bar must hold the committed mark,
    // and then return to rest once the throw is caught or touches the ground.
    int airborne_frames_held = 0;
    int bar_dropped_early = 0;
    int returned_to_rest = 0;
    for (int f = 0; f < 300; f++) {
        scripted_tick(g);
        const int in_flight = (m->catching_action.kind == CATCHING_ACTION_THROWING) ||
                              (m->ball.thrown_to != BASE_NONE && !m->ball.flight_has_hit_ground);
        const MeterView view = catching_widget_view(ci);
        if (in_flight) {
            if (m->ball.holder == -1) airborne_frames_held++;
            if (!view.power_committed || fabsf(view.power - committed_level) > 1e-6f) bar_dropped_early = 1;
        } else if (!ci->throw_widget.power_committed && view.face == METER_FACE_IDLE && !view.power_committed) {
            returned_to_rest = 1;
            break;
        }
    }

    int failed = scripted_failed(g);
    char reason[SIM_FAIL_REASON_LEN];
    snprintf(reason, sizeof(reason), "%s", scripted_fail_reason(g));
    scripted_destroy(g);

    ASSERT(!failed, reason);
    ASSERT(airborne_frames_held > 0, "the thrown ball must fly in the air while the committed mark holds");
    ASSERT(!bar_dropped_early, "committed throw power must stay steady on the bar until the throw finishes");
    ASSERT(returned_to_rest, "once the throw is caught or grounded, the bar must return to rest");
    return TEST_PASSED;
}

// Focus loss (Alt-Tab) clears held keys without emitting a release edge. A fielder mid-throw-charge
// must sample the current charge and finish the throw cleanly rather than stalling in CATCHING_ACTION_THROWING.
int test_scripted_throw_focus_loss_finishes_charge(void)
{
    ScriptedGame* g = scripted_create(0, 1, CONTROL_AI, HUMAN_PAD, 0x2C0FFEE3u);
    ASSERT_NOT_NULL(g, "scripted_create returned NULL");
    ASSERT(tick_until_ball_holder_ready(g, 8000), "never reached a human ball-holder ready state");

    MatchSession* m = scripted_match(g);
    InputWidget* tw = &scripted_state(g)->client_input->throw_widget.meter;

    // Begin and charge a throw to 1st base.
    scripted_hold(g, HUMAN_PAD, KEY_2);
    scripted_hold(g, HUMAN_PAD, KEY_LEFT);
    scripted_run(g, 11);
    ASSERT_EQ(CATCHING_ACTION_THROWING, (int)m->catching_action.kind, "throw should be charging before focus loss");
    ASSERT_EQ((int)WIDGET_CHARGE, (int)tw->mode, "charge widget must be active before focus loss");

    // Lose window focus: keys clear silently with no release edge.
    scripted_lose_focus(g);

    int released = 0;
    for (int i = 0; i < THROW_WINDUP_MAX_FRAMES + 5 && !released; i++) {
        scripted_tick(g);
        if (m->ball.holder == -1) released = 1;
    }
    int widget_retired = (tw->mode == WIDGET_IDLE);

    int failed = scripted_failed(g);
    char reason[SIM_FAIL_REASON_LEN];
    snprintf(reason, sizeof(reason), "%s", scripted_fail_reason(g));
    scripted_destroy(g);

    ASSERT(!failed, reason);
    ASSERT(widget_retired, "focus loss must retire the throw charge widget");
    ASSERT(released, "focus loss during throw charge must release the throw instead of stalling");
    return TEST_PASSED;
}

// §30: a human-controlled lukkari (baseman[0]) holding the ball during an active koppi evaluation
// must be able to tap KEY_2 alone to tactically drop the ball (matching AI lukkari parity), while
// at the plate outside koppi evaluation KEY_2 still routes to pitching instead of dropping.
int test_scripted_lukkari_drops_ball_during_koppi_evaluation(void)
{
    ScriptedGame* g = scripted_create(0, 1, CONTROL_AI, HUMAN_PAD, 0x2C0FFEE4u);
    ASSERT_NOT_NULL(g, "scripted_create returned NULL");
    ASSERT(tick_until_ball_holder_ready(g, 8000), "never reached human lukkari ready state");

    MatchSession* m = scripted_match(g);
    GameRulesState* r = scripted_state(g)->rules;
    int lukkari = m->fielding_posts.baseman[BASE_HOME];
    ASSERT_EQ(lukkari, m->ball.holder, "setup: human lukkari holds the ball");
    ASSERT_EQ(lukkari, m->catching.controlled_fielder, "setup: human controls the lukkari");
    ASSERT(fielder_at_post(m, lukkari), "setup: the lukkari is beside the plate");

    // 1. Outside wounding_evaluation_active: tapping KEY_2 alone must NOT drop the ball.
    ASSERT_EQ(0, r->referee.wounding_evaluation_active, "setup: no koppi evaluation active");
    scripted_tap(g, HUMAN_PAD, KEY_2);
    ASSERT_EQ(lukkari, m->ball.holder, "normal KEY_2 tap on lukkari must not drop the ball");
    ASSERT_EQ(0, m->ball.dropped_in_flight, "normal tap does not launch a drop");

    // Retire any pitch meter widget before testing the koppi drop.
    scripted_state(g)->client_input->pitch_widget.meter = (InputWidget){0};

    // 2. During a fly catch evaluation, the tap still drops if movement starts on its release tick.
    r->referee.wounding_evaluation_active = 1;
    r->referee.wounding_evaluation_timer = 5;
    scripted_hold(g, HUMAN_PAD, KEY_2);
    ASSERT(scripted_tick(g), "the tactical drop press keeps play live");
    ASSERT_EQ(lukkari, m->ball.holder, "a tactical drop waits for release");
    scripted_release(g, HUMAN_PAD, KEY_2);
    scripted_hold(g, HUMAN_PAD, KEY_RIGHT);
    ASSERT(scripted_tick(g), "dropping while starting to move keeps play live");

    int dropped_holder = m->ball.holder;
    int dropped_flag = m->ball.dropped_in_flight;
    int failed = scripted_failed(g);
    char reason[SIM_FAIL_REASON_LEN];
    snprintf(reason, sizeof(reason), "%s", scripted_fail_reason(g));
    scripted_destroy(g);

    ASSERT(!failed, reason);
    ASSERT_EQ(-1, dropped_holder, "§30: human lukkari tapping KEY_2 during koppi evaluation must drop the ball");
    ASSERT_EQ(1, dropped_flag, "dropped ball must have dropped_in_flight == 1");
    return TEST_PASSED;
}

int test_scripted_lukkari_can_drop_away_from_plate(void)
{
    ScriptedGame* g = scripted_create(0, 1, CONTROL_AI, HUMAN_PAD, 0x2C0FFEE5u);
    ASSERT_NOT_NULL(g, "scripted_create returned NULL");
    ASSERT(tick_until_ball_holder_ready(g, 8000), "never reached human lukkari ready state");

    MatchSession* m = scripted_match(g);
    const int lukkari = m->ball.holder;
    ASSERT(fielder_at_post(m, lukkari), "setup: the lukkari starts beside the plate");

    scripted_hold(g, HUMAN_PAD, KEY_RIGHT);
    for (int i = 0; i < 40; i++) {
        ASSERT(scripted_tick(g), "walking away from the plate must keep the game live");
    }
    scripted_release(g, HUMAN_PAD, KEY_RIGHT);
    ASSERT(scripted_tick(g), "stop the lukkari before tapping");
    ASSERT(!fielder_at_post(m, lukkari), "the lukkari has left the plate");
    ASSERT_EQ(lukkari, m->ball.holder, "the lukkari walked away holding the ball");
    ASSERT_EQ(0, scripted_state(g)->rules->referee.wounding_evaluation_active, "no fly catch is being evaluated");

    scripted_hold(g, HUMAN_PAD, KEY_2);
    scripted_hold(g, HUMAN_PAD, KEY_LEFT);
    scripted_hold(g, HUMAN_PAD, KEY_RIGHT);
    ASSERT(scripted_tick(g), "an ambiguous throw chord keeps play live");
    scripted_release(g, HUMAN_PAD, KEY_LEFT);
    scripted_release(g, HUMAN_PAD, KEY_RIGHT);
    ASSERT(scripted_tick(g), "releasing both directions leaves the chord spent");
    scripted_release(g, HUMAN_PAD, KEY_2);
    ASSERT(scripted_tick(g), "the spent chord releases quietly");
    ASSERT_EQ(lukkari, m->ball.holder, "an ambiguous throw chord does not become a drop");

    scripted_hold(g, HUMAN_PAD, KEY_2);
    ASSERT(scripted_tick(g), "the drop press keeps play live");
    ASSERT_EQ(lukkari, m->ball.holder, "the ball stays in hand until release");
    scripted_release(g, HUMAN_PAD, KEY_2);
    scripted_hold(g, HUMAN_PAD, KEY_RIGHT);
    ASSERT(scripted_tick(g), "dropping while resuming movement keeps play live");
    const int holder = m->ball.holder;
    const int dropped = m->ball.dropped_in_flight;
    scripted_destroy(g);
    ASSERT_EQ(-1, holder, "movement beginning on release does not swallow the drop away from the plate");
    ASSERT_EQ(1, dropped, "the ball was dropped, not pitched or thrown");
    return TEST_PASSED;
}

// Preemptive throw holding (across thrown balls and airborne batted fly balls) begins charging the tick
// the ball arrives, and switching direction while holding KEY_2 re-aims and restarts charging toward the new base.
int test_scripted_throw_preemptive_hold_and_reaim(void)
{
    ScriptedGame* g = scripted_create(0, 1, CONTROL_AI, HUMAN_PAD, 0x2C0FFEE6u);
    ASSERT_NOT_NULL(g, "scripted_create returned NULL");
    ASSERT(tick_until_ball_holder_ready(g, 8000), "never reached human lukkari ready state");

    MatchSession* m = scripted_match(g);
    ClientInputState* ci = scripted_state(g)->client_input;
    const int first = m->fielding_posts.baseman[BASE_FIRST];

    // 1. Mid-charge re-aim at home: charge toward 1st for 20 ticks, briefly graze own base (DOWN = home),
    //    then switch to 2nd (RIGHT) while keeping KEY_2 held -> resets charge and throws to 2nd.
    scripted_hold(g, HUMAN_PAD, KEY_2);
    scripted_hold(g, HUMAN_PAD, KEY_LEFT);
    scripted_run(g, 21);
    ASSERT_EQ(BASE_FIRST, (int)ci->throw_widget.target, "charging toward 1st");
    const int charge_before_graze = ci->throw_widget.meter.counter;
    ASSERT(charge_before_graze >= 18, "charge built up toward 1st");

    // Grazing own base (home) must not reset or abort the active charge to 1st.
    scripted_release(g, HUMAN_PAD, KEY_LEFT);
    scripted_hold(g, HUMAN_PAD, KEY_DOWN);
    scripted_tick(g);
    ASSERT_EQ(BASE_FIRST, (int)ci->throw_widget.target, "grazing own base keeps existing target");
    ASSERT(ci->throw_widget.meter.counter >= charge_before_graze, "grazing own base keeps charge advancing");

    // Switching to 2nd (RIGHT) while still holding KEY_2 re-aims to 2nd and resets charge to 0.
    scripted_release(g, HUMAN_PAD, KEY_DOWN);
    scripted_hold(g, HUMAN_PAD, KEY_RIGHT);
    scripted_tick(g);
    ASSERT_EQ(BASE_SECOND, (int)ci->throw_widget.target, "switched target to 2nd");
    ASSERT_EQ(0, ci->throw_widget.meter.counter, "re-aiming resets charge bar to 0");
    scripted_run(g, 12);
    ASSERT(ci->throw_widget.meter.counter >= 10, "charge builds toward 2nd");

    // Release KEY_2 -> ball flies to 2nd base (not 1st!).
    scripted_release(g, HUMAN_PAD, KEY_2);
    scripted_release(g, HUMAN_PAD, KEY_RIGHT);
    for (int i = 0; i < THROW_WINDUP_MAX_FRAMES && m->ball.holder != -1; i++)
        scripted_tick(g);
    ASSERT_EQ(-1, m->ball.holder, "re-aimed throw left the hand");
    ASSERT_EQ(BASE_SECOND, (int)m->ball.thrown_to, "ball flies to the re-aimed 2nd base");

    // 2. Preemptive throw hold while the thrown ball is still in flight: hold KEY_2 + KEY_UP (to 3rd) BEFORE
    //    the 2nd baseman catches it -> charging must start on the very tick after catch.
    scripted_hold(g, HUMAN_PAD, KEY_UP);
    scripted_hold(g, HUMAN_PAD, KEY_2);
    int caught = 0;
    for (int i = 0; i < 180; i++) {
        scripted_tick(g);
        if (m->ball.holder != -1) {
            caught = 1;
            break;
        }
    }
    ASSERT_EQ(1, caught, "thrown ball reached 2nd baseman");
    scripted_tick(g);
    ASSERT_EQ(
        CATCHING_ACTION_THROWING, (int)m->catching_action.kind,
        "preemptively held KEY_2 + direction starts throw immediately on catch"
    );
    ASSERT_EQ((int)WIDGET_CHARGE, (int)ci->throw_widget.meter.mode, "charge widget armed immediately on catch");
    ASSERT_EQ(BASE_THIRD, (int)ci->throw_widget.target, "queued throw targets 3rd base");
    scripted_release(g, HUMAN_PAD, KEY_2);
    scripted_release(g, HUMAN_PAD, KEY_UP);
    for (int i = 0; i < 60 && m->ball.holder != -1; i++)
        scripted_tick(g);
    ASSERT_EQ(BASE_THIRD, (int)m->ball.thrown_to, "releasing fires the preemptively charged throw to 3rd");

    // 3. Preemptive throw chord during an airborne batted fly ball must NOT arm Leave it!
    m->ball.holder = -1;
    m->ball.location = (Vector3D){m->players[first].body.location.x, 2.2f, m->players[first].body.location.z};
    launch_batted_ball(&m->ball, (Vector3D){0.0f, -0.05f, 0.0f}, 0);
    scripted_state(g)->rules->between_pitch.bat_outcome = BAT_OUTCOME_HIT;
    scripted_state(g)->rules->between_pitch.has_ball_hit_ground = 0;
    scripted_state(g)->rules->between_pitch.catch_has_been_made = 0;

    scripted_hold(g, HUMAN_PAD, KEY_DOWN);
    scripted_hold(g, HUMAN_PAD, KEY_2);
    for (int i = 0; i < 60 && m->ball.holder == -1; i++) {
        scripted_tick(g);
        ASSERT_EQ(0, ci->leave_ball_armed, "holding direction + Action 1 on fly ball never arms Leave it");
    }
    ASSERT_EQ(first, m->ball.holder, "fielder caught the fly ball instead of leaving it");
    scripted_tick(g);
    ASSERT_EQ(CATCHING_ACTION_THROWING, (int)m->catching_action.kind, "preemptive throw starts right after fly catch");
    ASSERT_EQ(BASE_HOME, (int)ci->throw_widget.target, "preemptive throw after fly catch aims home");
    scripted_release(g, HUMAN_PAD, KEY_2);
    scripted_release(g, HUMAN_PAD, KEY_DOWN);

    int failed = scripted_failed(g);
    char reason[SIM_FAIL_REASON_LEN];
    snprintf(reason, sizeof(reason), "%s", scripted_fail_reason(g));
    scripted_destroy(g);
    ASSERT(!failed, reason);
    return TEST_PASSED;
}
