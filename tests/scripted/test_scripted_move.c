#include "test_helpers.h"
#include "actions/batting_system.h"
#include "ball_flight.h"
#include "scripted_harness.h"
#include "actions/pitching_system.h"
#include "field.h"
#include "key_states.h"
#include "world.h"
#include "client_input.h"
#include "fielding.h"
#include "vector_math.h"
#include "player_motion.h"
#include "running.h"
#include <math.h>

/*
 * Scripted-human MOVE test: the human input→intent path for steering a fielder, driven entirely through the real
 * action_invocations via scripted KeyStates.
 *
 * What the human sends is an ORDER, a destination far along the way he points, for as long as he holds a direction. The
 * engine owns the run. A man nobody has steered does the sensible thing by himself; once steered he is the human's, and
 * is told to stand where he was let go of.
 */

#define HUMAN_PAD CONTROL_PLAYER_1 /* the catching team is the human */
#define MOVE_TEST_FRAMES 60

// As above, but also waiting for a batter who is ready to receive — the engine will not begin a
// windup without one, and the pitch is how this file reaches the engine's "not now" state.
static int tick_until_pitch_ready(ScriptedGame* g, int budget)
{
    for (int i = 0; i < budget; i++) {
        scripted_tick(g);
        MatchSession* m = scripted_match(g);
        int p = m->fielding_posts.baseman[0];
        if (p != -1 && m->ball.holder == p && fielder_at_post(m, p) && m->catching.controlled_fielder == p &&
            batter_stands_ready(&m->at_bat) && m->catching_action.kind == CATCHING_ACTION_NONE &&
            !m->ball.pitch_in_flight) {
            return 1;
        }
    }
    return 0;
}

// Tick until the human controls the pitcher holding the ball at home, with nothing in progress —
// a settled state in which the engine will walk the controlled fielder wherever it is sent.
static int tick_until_steerable(ScriptedGame* g, int budget)
{
    for (int i = 0; i < budget; i++) {
        scripted_tick(g);
        MatchSession* m = scripted_match(g);
        int p = m->fielding_posts.baseman[0];
        if (p != -1 && m->catching.controlled_fielder == p && m->ball.holder == p &&
            m->catching_action.kind == CATCHING_ACTION_NONE && !m->ball.pitch_in_flight) {
            return 1;
        }
    }
    return 0;
}

// 1. Hold UP for N ticks and the fielder has run north for N ticks by the law of running, with no sideways drift.
int test_scripted_move_held_key_runs_at_run_speed(void)
{
    ScriptedGame* g = scripted_create(0, 1, CONTROL_AI, HUMAN_PAD, 0x30FFEE01u);
    ASSERT_NOT_NULL(g, "scripted_create returned NULL");
    ASSERT(tick_until_steerable(g, 8000), "never reached a steerable state");

    MatchSession* m = scripted_match(g);
    int fielder = m->catching.controlled_fielder;
    Vector3D start = m->players[fielder].body.location;

    scripted_hold(g, HUMAN_PAD, KEY_UP);
    scripted_run(g, MOVE_TEST_FRAMES);

    ASSERT_EQ(fielder, m->catching.controlled_fielder, "the same fielder was steered throughout");
    const float north = start.z - m->players[fielder].body.location.z;
    const float top_speed = player_run_speed(&m->players[fielder]);
    const float meant = running_metres(0.0f, top_speed, (float)MOVE_TEST_FRAMES);
    ASSERT(fabsf(north - meant) <= 2.0f * top_speed, "a held key runs him every tick");
    ASSERT(fabsf(m->players[fielder].body.location.x - start.x) < 0.01f, "with no sideways drift");

    scripted_destroy(g);
    return TEST_PASSED;
}

// 2. Once steered he is yours: let go of, the lukkari stands with the ball where you left him, on his own base or off
// it.
int test_scripted_move_release_leaves_him_where_he_is(void)
{
    static const int steps[2] = {40, 70}; // still on home base, and well out in the field
    for (int c = 0; c < 2; c++) {
        ScriptedGame* g = scripted_create(0, 1, CONTROL_AI, HUMAN_PAD, 0x30FFEE02u);
        ASSERT_NOT_NULL(g, "scripted_create returned NULL");
        ASSERT(tick_until_steerable(g, 8000), "never reached a steerable state");

        MatchSession* m = scripted_match(g);
        const FieldPositions* field = scripted_state(g)->field_positions;
        const int lukkari = m->catching.controlled_fielder;
        const int key = (c == 0) ? KEY_RIGHT : KEY_UP;
        scripted_hold(g, HUMAN_PAD, key);
        scripted_run(g, steps[c]);
        scripted_release(g, HUMAN_PAD, key);
        scripted_tick(g);
        const Vector3D left_at = m->players[lukkari].body.location;
        ASSERT(!fielder_at_post(m, lukkari), "he has been steered away from the plate");
        ASSERT_EQ(c == 0, fielder_guards_base(m, field, lukkari, BASE_HOME), "on his base, and off it");
        scripted_run(g, 100);
        ASSERT_EQ(lukkari, m->ball.holder, "he still has the ball");
        ASSERT(vec3_distance_xz(&left_at, &m->players[lukkari].body.location) < 0.01f, "and has not moved");
        scripted_destroy(g);
    }
    return TEST_PASSED;
}

// 2b. Direction keys never hijack a chaser while the ball is loose; pressing Action 1 during an airborne hit
//     arms "Leave it!" so fielders let the ball drop and wake up right after a fair bounce.
int test_scripted_move_loose_ball_ignores_direction_and_leave_works(void)
{
    ScriptedGame* g = scripted_create(0, 1, CONTROL_AI, HUMAN_PAD, 0x30FFEE05u);
    ASSERT_NOT_NULL(g, "scripted_create returned NULL");
    ASSERT(tick_until_steerable(g, 8000), "never reached a steerable state");
    MatchSession* m = scripted_match(g);
    m->ball = (BallInfo){.location = {0.0f, BALL_RADIUS, -60.0f}, .holder = -1, .released_by = -1, .visible = 1};
    m->ball.thrown_to = BASE_NONE;
    m->catching.controlled_fielder = -1;

    scripted_run(g, 10);
    const int man = m->catching.controlled_fielder;
    ASSERT(man != -1 && m->players[man].motion.running, "the man the ball is for runs to it automatically");

    // Grazing direction while chasing must not hijack or freeze the fielder, and an Action 1 press begun while
    // the ball is rolling must not accidentally drop it on release after the catch.
    scripted_hold(g, HUMAN_PAD, KEY_RIGHT);
    scripted_run(g, 5);
    scripted_release(g, HUMAN_PAD, KEY_RIGHT);
    scripted_hold(g, HUMAN_PAD, KEY_2);
    for (int i = 0; i < 120 && m->ball.holder == -1; i++)
        scripted_tick(g);
    ASSERT_EQ(man, m->ball.holder, "grazing direction never hijacked the chaser; he fetched the ball cleanly");
    scripted_release(g, HUMAN_PAD, KEY_2);
    scripted_tick(g);
    ASSERT_EQ(man, m->ball.holder, "releasing an Action 1 press begun before the catch never drops the ball");

    // Airborne batted fly ball over a fielder: pressing KEY_2 arms Leave, lets it bounce without a koppi,
    // and wakes the fielder on the bounce (without releasing KEY_2 triggering a drop!).
    m->ball.holder = -1;
    m->ball.location = (Vector3D){0.0f, 2.0f, -45.0f};
    m->players[man].body.location = (Vector3D){0.0f, 0.0f, -45.0f};
    launch_batted_ball(&m->ball, (Vector3D){0.0f, -0.05f, 0.0f}, 0);
    scripted_state(g)->rules->between_pitch.bat_outcome = BAT_OUTCOME_HIT;
    scripted_state(g)->rules->between_pitch.has_ball_hit_ground = 0;
    scripted_state(g)->rules->between_pitch.catch_has_been_made = 0;

    scripted_hold(g, HUMAN_PAD, KEY_2);
    scripted_tick(g);
    ASSERT_EQ(1, scripted_state(g)->client_input->leave_ball_armed, "pressing Action 1 arms Leave it");
    for (int i = 0; i < 80 && m->ball.holder == -1; i++)
        scripted_tick(g);
    ASSERT_EQ(1, scripted_state(g)->rules->between_pitch.has_ball_hit_ground, "ball hit the ground first");
    ASSERT_EQ(0, scripted_state(g)->rules->referee.wounding_evaluation_active, "no koppi after fair bounce");
    ASSERT_EQ(man, m->ball.holder, "fielder woke up and fielded the bounce");
    scripted_release(g, HUMAN_PAD, KEY_2);
    scripted_tick(g);
    ASSERT_EQ(man, m->ball.holder, "releasing Action 1 after Leave never accidentally drops the caught ball");

    scripted_destroy(g);
    return TEST_PASSED;
}

// 3. While a pitch is on nobody moves, whatever is held down.
int test_scripted_move_waits_while_the_pitch_is_on(void)
{
    ScriptedGame* g = scripted_create(0, 1, CONTROL_AI, HUMAN_PAD, 0x30FFEE03u);
    ASSERT_NOT_NULL(g, "scripted_create returned NULL");
    ASSERT(tick_until_pitch_ready(g, 8000), "never reached a human pitch-ready state");

    MatchSession* m = scripted_match(g);
    ClientInputState* ci = scripted_state(g)->client_input;

    // Pitch: press to start the power meter, click during the sweep to lock power — which is what
    // begins the engine windup.
    scripted_tap(g, HUMAN_PAD, KEY_2);
    for (int i = 0; i < 8 && ci->pitch_widget.meter.dir == 0; i++) {
        scripted_tick(g);
    }
    ASSERT(ci->pitch_widget.meter.dir != 0, "the power meter did not start sweeping");
    scripted_tap(g, HUMAN_PAD, KEY_2);

    int reached = 0;
    for (int i = 0; i < 400 && !reached; i++) {
        scripted_tick(g);
        reached = pitch_is_being_delivered(m);
    }
    ASSERT(reached, "the human pitch never started");

    // Steer while the pitch is live. The fielder must not budge.
    int fielder = m->catching.controlled_fielder;
    ASSERT(fielder != -1, "somebody is still controlled during the pitch");
    Vector3D held_still = m->players[fielder].body.location;

    scripted_hold(g, HUMAN_PAD, KEY_UP);
    for (int i = 0; i < 20 && pitch_is_being_delivered(m); i++) {
        scripted_tick(g);
        ASSERT_EQ(fielder, m->catching.controlled_fielder, "control did not change during the pitch window");
        float dx = m->players[fielder].body.location.x - held_still.x;
        float dz = m->players[fielder].body.location.z - held_still.z;
        ASSERT(sqrtf(dx * dx + dz * dz) < 1e-4f, "a fielder does not move while a pitch is in progress");
    }

    scripted_destroy(g);
    return TEST_PASSED;
}

// 4. A throw in the air is for the man on its base, and he is in your hands at once. The direction that aimed the throw
//    does not lead him off his base however long it is held; let go of and pressed again, it does.
int test_scripted_the_receiver_of_a_throw_is_in_your_hands(void)
{
    ScriptedGame* g = scripted_create(0, 1, CONTROL_AI, HUMAN_PAD, 0x30FFEE04u);
    ASSERT_NOT_NULL(g, "scripted_create returned NULL");
    ASSERT(tick_until_pitch_ready(g, 8000), "never reached a human pitch-ready state");
    MatchSession* m = scripted_match(g);
    const int first = m->fielding_posts.baseman[BASE_FIRST];

    for (int again = 0; again < 2; again++) {
        const int thrower = m->ball.holder;
        const int to_first = (thrower != first);
        const int key = to_first ? KEY_LEFT : KEY_DOWN;
        const int receiver = to_first ? first : m->fielding_posts.baseman[BASE_HOME];
        scripted_hold(g, HUMAN_PAD, KEY_2);
        scripted_hold(g, HUMAN_PAD, key);
        scripted_run(g, 25);
        scripted_release(g, HUMAN_PAD, KEY_2);
        for (int i = 0; i < 60 && m->ball.holder != -1; i++)
            scripted_tick(g);
        scripted_tick(g);
        ASSERT_EQ(-1, m->ball.holder, "the throw is in the air");
        ASSERT_EQ(receiver, m->catching.controlled_fielder, "and the man it is thrown to is in your hands");

        const Vector3D stood = m->players[receiver].body.location;
        if (to_first) {
            for (int i = 0; i < 200 && m->ball.holder == -1; i++)
                scripted_tick(g);
            ASSERT_EQ(receiver, m->ball.holder, "he takes it with the direction still held");
            const Vector3D caught_at = m->players[receiver].body.location;
            ASSERT(
                fielder_guards_base(m, g->sim->state->field_positions, receiver, BASE_FIRST), "catches it on 1st base"
            );
            scripted_run(g, 15);
            ASSERT(
                vec3_distance_xz(&caught_at, &m->players[receiver].body.location) < 0.5f,
                "without leaving his base while the aim key stays held"
            );
            scripted_release(g, HUMAN_PAD, key);
            scripted_run(g, 40);
        } else {
            scripted_release(g, HUMAN_PAD, key);
            scripted_tick(g);
            // Steering while the throw is still in the air does not pull the receiver off his base.
            scripted_hold(g, HUMAN_PAD, KEY_UP);
            for (int i = 0; i < 200 && m->ball.holder == -1; i++)
                scripted_tick(g);
            ASSERT_EQ(receiver, m->ball.holder, "he waits on base and takes the throw");
            scripted_run(g, 25);
            ASSERT(
                m->players[receiver].body.location.z < stood.z - 0.5f, "once holding the ball, the direction runs him"
            );
            scripted_release(g, HUMAN_PAD, KEY_UP);
        }
    }
    scripted_destroy(g);
    return TEST_PASSED;
}

// 5. Action 2 (KEY_1) while fielding shifts the defence to the edges and back to automatic.
int test_scripted_formation_toggle_shifts_to_edges_and_back(void)
{
    ScriptedGame* g = scripted_create(0, 1, CONTROL_AI, HUMAN_PAD, 0x30FFEE05u);
    ASSERT_NOT_NULL(g, "scripted_create returned NULL");
    ASSERT(tick_until_pitch_ready(g, 8000), "never reached a human pitch-ready state");
    MatchSession* m = scripted_match(g);
    ASSERT_EQ(FORMATION_AUTO, m->fielding_posts.formation, "starts automatic");

    const int begin = team_player_begin((m->batting_team + 1) % 2);
    float width_before = 0.0f;
    for (int i = begin; i < begin + ROSTER_SIZE; i++) {
        if (player_is_fielding(m, i) && i != m->fielding_posts.baseman[BASE_HOME]) {
            width_before += fabsf(m->players[i].body.location.x);
        }
    }

    scripted_tap(g, HUMAN_PAD, KEY_1);
    ASSERT_EQ(FORMATION_EDGES, m->fielding_posts.formation, "first tap shifts to edges");
    scripted_run(g, 120);

    float width_edges = 0.0f;
    for (int i = begin; i < begin + ROSTER_SIZE; i++) {
        if (player_is_fielding(m, i) && i != m->fielding_posts.baseman[BASE_HOME]) {
            width_edges += fabsf(m->players[i].body.location.x);
        }
    }
    ASSERT(width_edges > width_before + 15.0f, "fielders move out toward the sidelines");

    scripted_tap(g, HUMAN_PAD, KEY_1);
    ASSERT_EQ(FORMATION_AUTO, m->fielding_posts.formation, "second tap returns to automatic");
    scripted_run(g, 160);

    float width_after = 0.0f;
    for (int i = begin; i < begin + ROSTER_SIZE; i++) {
        if (player_is_fielding(m, i) && i != m->fielding_posts.baseman[BASE_HOME]) {
            width_after += fabsf(m->players[i].body.location.x);
        }
    }
    ASSERT(width_after < width_edges - 10.0f, "fielders walk back inward when returning to automatic");

    scripted_destroy(g);
    return TEST_PASSED;
}

// 6. Holding Action 2 (KEY_1) + a direction shifts the defence left/right/short/deep without steering
// the pitcher off the plate, and a plain tap of Action 2 returns from any shift to automatic.
int test_scripted_formation_directional_shifts_keep_pitcher_still(void)
{
    ScriptedGame* g = scripted_create(0, 1, CONTROL_AI, HUMAN_PAD, 0x30FFEE06u);
    ASSERT_NOT_NULL(g, "scripted_create returned NULL");
    ASSERT(tick_until_pitch_ready(g, 8000), "never reached a human pitch-ready state");
    MatchSession* m = scripted_match(g);
    const int lukkari = m->fielding_posts.baseman[BASE_HOME];
    const Vector3D pitcher_start = m->players[lukkari].body.location;

    // Hold KEY_1 + KEY_LEFT, then release KEY_1 BEFORE releasing KEY_LEFT: pitcher must not drift.
    scripted_hold(g, HUMAN_PAD, KEY_1);
    scripted_tick(g);
    scripted_hold(g, HUMAN_PAD, KEY_LEFT);
    scripted_run(g, 3);
    ASSERT_EQ(FORMATION_SHIFT_LEFT, m->fielding_posts.formation, "KEY_1 + LEFT shifts left");
    scripted_release(g, HUMAN_PAD, KEY_1);
    scripted_run(g, 8);
    scripted_release(g, HUMAN_PAD, KEY_LEFT);
    scripted_run(g, 10);
    ASSERT_EQ(FORMATION_SHIFT_LEFT, m->fielding_posts.formation, "releasing KEY_1 after chord does not toggle edges");
    ASSERT(
        vec3_distance_xz(&m->players[lukkari].body.location, &pitcher_start) < 0.05f,
        "pitcher stays on the plate even when direction outlives KEY_1"
    );

    // Hold KEY_1 and step through RIGHT, SHORT (DOWN), and DEEP (UP) without releasing KEY_1.
    scripted_hold(g, HUMAN_PAD, KEY_1);
    scripted_tap(g, HUMAN_PAD, KEY_RIGHT);
    ASSERT_EQ(FORMATION_SHIFT_RIGHT, m->fielding_posts.formation, "KEY_1 + RIGHT shifts right");
    scripted_tap(g, HUMAN_PAD, KEY_DOWN);
    ASSERT_EQ(FORMATION_SHIFT_SHORT, m->fielding_posts.formation, "KEY_1 + DOWN shifts short");
    scripted_tap(g, HUMAN_PAD, KEY_UP);
    ASSERT_EQ(FORMATION_SHIFT_DEEP, m->fielding_posts.formation, "KEY_1 + UP shifts deep");
    // Same direction again toggles back to automatic.
    scripted_tap(g, HUMAN_PAD, KEY_UP);
    ASSERT_EQ(FORMATION_AUTO, m->fielding_posts.formation, "repeating same chord returns to automatic");
    scripted_release(g, HUMAN_PAD, KEY_1);
    scripted_tick(g);
    ASSERT_EQ(FORMATION_AUTO, m->fielding_posts.formation, "releasing KEY_1 after chord stays automatic");

    // Enter SHIFT_LEFT, let fielders walk left, then plain tap KEY_1 returns directly to automatic.
    const int begin = team_player_begin((m->batting_team + 1) % 2);
    float sum_x_auto = 0.0f;
    for (int i = begin; i < begin + ROSTER_SIZE; i++) {
        if (player_is_fielding(m, i) && i != lukkari) sum_x_auto += m->players[i].body.location.x;
    }
    scripted_hold(g, HUMAN_PAD, KEY_1);
    scripted_tap(g, HUMAN_PAD, KEY_LEFT);
    scripted_release(g, HUMAN_PAD, KEY_1);
    scripted_run(g, 120);
    float sum_x_left = 0.0f;
    for (int i = begin; i < begin + ROSTER_SIZE; i++) {
        if (player_is_fielding(m, i) && i != lukkari) sum_x_left += m->players[i].body.location.x;
    }
    ASSERT(sum_x_left < sum_x_auto - 20.0f, "fielders actually shift toward the 3rd-base side");
    ASSERT(
        vec3_distance_xz(&m->players[lukkari].body.location, &pitcher_start) < 0.05f,
        "pitcher never moved off the plate across all formation shifts"
    );

    scripted_tap(g, HUMAN_PAD, KEY_1);
    ASSERT_EQ(FORMATION_AUTO, m->fielding_posts.formation, "plain tap from a shift returns directly to automatic");

    scripted_destroy(g);
    return TEST_PASSED;
}
