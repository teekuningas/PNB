#include "test_frames.h"
#include "scenario_builder.h"
#include "test_bodies.h"
#include "test_helpers.h"
#include "all_contracts.h"
#include "game_reset.h"
#include "game_setup.h"
#include "game_screen.h"
#include "client_input.h"
#include "intent_channel.h"
#include "field.h"
#include "world.h"
#include <math.h>
#include <string.h>

/**
 * CONTRACT: a reset leaves no declared intent behind.
 *
 * The reset recipes put the physical world back to a known state between plays. A pitch or throw
 * declaration that survives one is a producer's intent from a play that no longer exists — and the
 * engine would act on it, beginning a windup nobody asked for.
 *
 * This test exists because the channel slice broke exactly that and nothing noticed. The declarations
 * used to live inside ActionFlags, which the reset cleared as one struct; moving them to
 * PendingActionState left the reset clearing only the sentinel field it named explicitly. All five
 * tiers stayed green, because in AI-vs-AI play the engine happens to have cleared both declarations
 * before every reset — a latent bug, invisible to a determinism hash by construction.
 *
 * It asserts the CLAIM ("nothing declared survives a reset"), not the mechanism, which is why it kept its
 * meaning when the declarations merged into the catching action they describe.
 */
static void skip_the_walk_out(StateInfo* st, HudState* hud, MatchSceneState* view, MenuInfo* menu);

int test_reset_clears_declared_intent(void)
{
    ScenarioContext* ctx = create_scenario();
    MatchSession* match = ctx->state->match;

    // A pitch aimed and mid-windup, as far as the engine is concerned.
    match->catching_action = (CatchingAction){.kind = CATCHING_ACTION_PITCHING,
                                              .timer = 30,
                                              .as.pitch = {.power = 0.75f, .aimed = 1, .direction = -0.4f}};

    initialize_action_info(match);

    ASSERT_EQ(CATCHING_ACTION_NONE, (int)match->catching_action.kind, "no pitch survives a reset");
    ASSERT_EQ(0, match->catching_action.timer, "no windup clock survives a reset");

    // And a throw gathering, with its power in.
    match->catching_action = (CatchingAction){.kind = CATCHING_ACTION_THROWING,
                                              .timer = 12,
                                              .as.throw = {.target = BASE_SECOND, .powered = 1, .power = 1.0f}};

    initialize_action_info(match);

    ASSERT_EQ(CATCHING_ACTION_NONE, (int)match->catching_action.kind, "no throw survives a reset");
    ASSERT_EQ(0, match->catching_action.as.throw.powered, "no declared throw power survives");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

int test_game_setup_clamps_homerun_pairs_and_clears_trailing_slots(void)
{
    ScenarioContext* ctx = create_scenario();
    GameSetup setup;
    memset(&setup, 0, sizeof(setup));
    setup.game_mode = GAME_MODE_HOMERUN_CONTEST;
    setup.teams[0].club = 0;
    setup.teams[1].club = 1;
    setup.teams[0].control = CONTROL_AI;
    setup.teams[1].control = CONTROL_AI;
    setup.half_innings_in_period = 4;
    for (int i = 0; i < PLAYERS_IN_TEAM + JOKER_COUNT; i++) {
        setup.teams[0].batting_order[i] = i;
        setup.teams[1].batting_order[i] = i;
    }

    // 1. Out-of-range contest_pairs must clamp to MAX_HOMERUN_PAIRS without OOB write.
    setup.contest_pairs = 99;
    ctx->state->rules->scoreboard.period = 4;
    initialize_game_from_menu(ctx->state, &setup, &ctx->seed);
    ASSERT_EQ(MAX_HOMERUN_PAIRS, ctx->state->rules->scoreboard.pair_count, "oversized contest_pairs clamps to max");

    // 2. Partial count (e.g. 3 pairs even at period == 4) must clear trailing slots [3..4] to -1.
    for (int i = 0; i < 2; i++) {
        for (int j = 0; j < MAX_HOMERUN_PAIRS; j++) {
            ctx->state->rules->scoreboard.teams[0].batter_runner_indices[i][j] = 7;
            ctx->state->rules->scoreboard.teams[1].batter_runner_indices[i][j] = 7;
        }
    }
    setup.contest_pairs = 3;
    for (int j = 0; j < 3; j++) {
        setup.teams[0].contest_line_up[0][j] = j;
        setup.teams[0].contest_line_up[1][j] = j + 3;
        setup.teams[1].contest_line_up[0][j] = j;
        setup.teams[1].contest_line_up[1][j] = j + 3;
    }
    initialize_game_from_menu(ctx->state, &setup, &ctx->seed);
    ASSERT_EQ(3, ctx->state->rules->scoreboard.pair_count, "pair_count matches clamped choice count");
    ASSERT_EQ(-1, ctx->state->rules->scoreboard.teams[0].batter_runner_indices[0][3], "trailing slot 3 cleared");
    ASSERT_EQ(-1, ctx->state->rules->scoreboard.teams[1].batter_runner_indices[1][4], "trailing slot 4 cleared");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

int test_foul_reset_syncs_restored_runner_previous_location(void)
{
    ScenarioContext* ctx = create_scenario();
    MatchSession* m = ctx->state->match;
    GameRulesState* r = ctx->state->rules;
    const FieldPositions* field = ctx->state->field_positions;

    setup_batter_at_home(ctx, 0);
    place_runner_at_base(ctx, 1, BASE_FIRST, 0.0f);
    place_runner_at_base(ctx, 2, BASE_SECOND, 0.0f);
    place_runner_at_base(ctx, 3, BASE_THIRD, 0.0f);
    initialize_referee_from_physical_state(ctx);
    snapshot_pitch_start_state(ctx);

    reset_for_foul_play(m, field, r);

    ASSERT_FLOAT_EQ(field->first_base_run.x, m->players[1].body.previous_location.x, 1e-5f, "1st runner prev_x synced");
    ASSERT_FLOAT_EQ(field->first_base_run.z, m->players[1].body.previous_location.z, 1e-5f, "1st runner prev_z synced");
    ASSERT_FLOAT_EQ(
        field->second_base_run.x, m->players[2].body.previous_location.x, 1e-5f, "2nd runner prev_x synced"
    );
    ASSERT_FLOAT_EQ(
        field->second_base_run.z, m->players[2].body.previous_location.z, 1e-5f, "2nd runner prev_z synced"
    );
    ASSERT_FLOAT_EQ(field->third_base_run.x, m->players[3].body.previous_location.x, 1e-5f, "3rd runner prev_x synced");
    ASSERT_FLOAT_EQ(field->third_base_run.z, m->players[3].body.previous_location.z, 1e-5f, "3rd runner prev_z synced");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

int test_game_screen_entry_resets_client_input_hud_and_snaps_camera(void)
{
    ScenarioContext* ctx = create_scenario();
    StateInfo* st = ctx->state;
    st->rules->scoreboard.teams[0].control = CONTROL_PLAYER_1;
    st->rules->scoreboard.teams[1].control = CONTROL_PLAYER_2;

    // Pollute client input, HUD, and camera before entering the game screen.
    st->client_input->pitch_widget.meter = (InputWidget){.mode = WIDGET_DESCENT, .counter = 40, .counter_max = 100};
    st->client_input->pitch_widget.power = 0.7f;
    st->client_input->swing_widget.beat = SWING_BEAT_LOADED;
    st->client_input->run_press_window[0] = 5;

    HudState hud = {
        .prev_catching_meter = 0.9f,
        .curr_catching_meter = 0.9f,
        .prev_swing_meter = 0.4f,
        .curr_swing_meter = 0.4f,
        .info_event = EVENT_OUT,
        .info_event_timer = 12,
        .pause_focus = 1
    };
    MatchSceneState view = {0};
    MenuInfo menu = {0};

    st->change_screen = 1;
    update_game_screen(st, &hud, &view, test_bodies(), &menu, NULL, NULL);

    ASSERT_EQ(WIDGET_IDLE, st->client_input->pitch_widget.meter.mode, "screen entry resets pitch widget");
    ASSERT_EQ(SWING_BEAT_POWER, st->client_input->swing_widget.beat, "screen entry resets swing widget");
    ASSERT_EQ(0, st->client_input->run_press_window[0], "screen entry resets run press windows");
    ASSERT_EQ(EVENT_NONE, hud.info_event, "screen entry clears stale HUD announcement");
    ASSERT_EQ(-1, hud.info_event_timer, "screen entry resets HUD announcement timer");
    ASSERT_EQ(0, hud.pause_focus, "screen entry resets pause pointer");
    ASSERT_FLOAT_EQ(-1.0f, hud.curr_catching_meter, 1e-5f, "screen entry clears catching meter sentinel");
    ASSERT_FLOAT_EQ(-1.0f, hud.curr_swing_meter, 1e-5f, "screen entry clears swing meter sentinel");
    // Camera must have snapped on entry rather than interpolating from origin (0,0,0) on Frame 1.
    ASSERT(fabsf(view.camera.last_pose.eye.z) > 5.0f, "entry frame snaps the previous pose to the ball, not origin");
    ASSERT(fabsf(view.camera.last_pose.eye.y) > 1.0f, "entry frame snaps the previous eye above ground");

    // Tick-side meter sampling advances prev -> curr once per tick while a real catching widget runs.
    skip_the_walk_out(st, &hud, &view, &menu);
    st->rules->scoreboard.teams[0].control = CONTROL_AI;
    st->rules->scoreboard.teams[1].control = CONTROL_AI;
    st->match->catching_action.kind = CATCHING_ACTION_THROWING;
    st->match->catching_action.as.throw.target = BASE_FIRST;
    st->client_input->throw_widget.meter = (InputWidget){.mode = WIDGET_CHARGE, .counter = 25, .counter_max = 100};
    update_game_screen(st, &hud, &view, test_bodies(), &menu, NULL, NULL);
    ASSERT_FLOAT_EQ(0.25f, hud.prev_catching_meter, 1e-5f, "first live tick snaps prev to curr (no streak from 0)");
    ASSERT_FLOAT_EQ(0.25f, hud.curr_catching_meter, 1e-5f, "curr_catching_meter captures current tick value");

    st->client_input->throw_widget.meter.counter = 50;
    update_game_screen(st, &hud, &view, test_bodies(), &menu, NULL, NULL);
    ASSERT_FLOAT_EQ(0.25f, hud.prev_catching_meter, 1e-5f, "next tick shifts previous curr into prev");
    ASSERT_FLOAT_EQ(0.50f, hud.curr_catching_meter, 1e-5f, "next tick samples updated curr");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

// Entering the field begins with both teams walking out of their dugouts; a test of live play skips that walk the
// way any producer does, with INTENT_SKIP_RETURN on its channel.
static void skip_the_walk_out(StateInfo* st, HudState* hud, MatchSceneState* view, MenuInfo* menu)
{
    intent_push(&st->channels.batting, (IntentMessage){.kind = INTENT_SKIP_RETURN});
    update_game_screen(st, hud, view, test_bodies(), menu, NULL, NULL);
}

int test_hud_pitch_hint_retires_when_throw_takes_over(void)
{
    ScenarioContext* ctx = create_scenario();
    StateInfo* st = ctx->state;
    MatchSceneState view = {0};
    HudState hud = {0};
    MenuInfo menu = {0};
    st->rules->scoreboard.teams[1].control = CONTROL_PLAYER_2;
    st->change_screen = 1;
    update_game_screen(st, &hud, &view, test_bodies(), &menu, NULL, NULL);
    skip_the_walk_out(st, &hud, &view, &menu);
    give_ball_to_pitcher(ctx);

    KeyStates* keys = st->key_states;
    keys->down[CONTROL_PLAYER_2][KEY_2] = 1;
    keys->pressed[CONTROL_PLAYER_2][KEY_2] = 1;
    update_game_screen(st, &hud, &view, test_bodies(), &menu, NULL, NULL);
    ASSERT_EQ(RULE_NONE, hud.hint_rule, "the ambiguous press says nothing about pitching");
    ASSERT_EQ(WIDGET_IDLE, st->client_input->pitch_widget.meter.mode, "the ambiguous press does not arm a meter");

    keys->pressed[CONTROL_PLAYER_2][KEY_2] = 0;
    keys->down[CONTROL_PLAYER_2][KEY_DOWN] = 1;
    update_game_screen(st, &hud, &view, test_bodies(), &menu, NULL, NULL);
    ASSERT_EQ(RULE_THROW_TARGET_TOO_CLOSE, hud.hint_rule, "a refused chord gives throw feedback, not pitch feedback");
    keys->down[CONTROL_PLAYER_2][KEY_DOWN] = 0;
    update_game_screen(st, &hud, &view, test_bodies(), &menu, NULL, NULL);
    keys->down[CONTROL_PLAYER_2][KEY_2] = 0;
    keys->released[CONTROL_PLAYER_2][KEY_2] = 1;
    update_game_screen(st, &hud, &view, test_bodies(), &menu, NULL, NULL);
    ASSERT_EQ(RULE_THROW_TARGET_TOO_CLOSE, hud.hint_rule, "the same hold cannot turn into a pitch on release");

    keys->released[CONTROL_PLAYER_2][KEY_2] = 0;
    keys->pressed[CONTROL_PLAYER_2][KEY_2] = keys->down[CONTROL_PLAYER_2][KEY_2] = 1;
    update_game_screen(st, &hud, &view, test_bodies(), &menu, NULL, NULL);
    keys->pressed[CONTROL_PLAYER_2][KEY_2] = keys->down[CONTROL_PLAYER_2][KEY_2] = 0;
    keys->released[CONTROL_PLAYER_2][KEY_2] = 1;
    update_game_screen(st, &hud, &view, test_bodies(), &menu, NULL, NULL);
    ASSERT_EQ(
        RULE_PITCH_NEEDS_A_READY_BATTER, hud.hint_rule, "a completed plain tap can explain why pitching is blocked"
    );

    keys->released[CONTROL_PLAYER_2][KEY_2] = 0;
    keys->pressed[CONTROL_PLAYER_2][KEY_2] = keys->down[CONTROL_PLAYER_2][KEY_2] = 1;
    keys->down[CONTROL_PLAYER_2][KEY_LEFT] = keys->down[CONTROL_PLAYER_2][KEY_RIGHT] = 1;
    update_game_screen(st, &hud, &view, test_bodies(), &menu, NULL, NULL);
    ASSERT_EQ(RULE_NONE, hud.hint_rule, "an ambiguous chord retires an earlier pitch hint");
    ASSERT_EQ(CATCHING_ACTION_NONE, st->match->catching_action.kind, "two directions do not name a throw target");
    keys->down[CONTROL_PLAYER_2][KEY_LEFT] = keys->down[CONTROL_PLAYER_2][KEY_RIGHT] = 0;
    keys->pressed[CONTROL_PLAYER_2][KEY_2] = keys->down[CONTROL_PLAYER_2][KEY_2] = 0;
    keys->released[CONTROL_PLAYER_2][KEY_2] = 1;
    update_game_screen(st, &hud, &view, test_bodies(), &menu, NULL, NULL);
    ASSERT_EQ(RULE_NONE, hud.hint_rule, "releasing an ambiguous chord cannot become a pitch tap");

    keys->released[CONTROL_PLAYER_2][KEY_2] = 0;
    keys->pressed[CONTROL_PLAYER_2][KEY_2] = keys->down[CONTROL_PLAYER_2][KEY_2] = 1;
    update_game_screen(st, &hud, &view, test_bodies(), &menu, NULL, NULL);
    keys->pressed[CONTROL_PLAYER_2][KEY_2] = keys->down[CONTROL_PLAYER_2][KEY_2] = 0;
    keys->released[CONTROL_PLAYER_2][KEY_2] = keys->down[CONTROL_PLAYER_2][KEY_RIGHT] = 1;
    update_game_screen(st, &hud, &view, test_bodies(), &menu, NULL, NULL);
    ASSERT_EQ(RULE_NONE, hud.hint_rule, "starting to move on release does not start or refuse a pitch");
    ASSERT_EQ(WIDGET_IDLE, st->client_input->pitch_widget.meter.mode, "the ambiguous release leaves the meter idle");
    ASSERT_EQ(st->match->fielding_posts.baseman[BASE_HOME], st->match->ball.holder, "the pitcher does not drop either");
    keys->down[CONTROL_PLAYER_2][KEY_RIGHT] = 0;
    keys->released[CONTROL_PLAYER_2][KEY_2] = 0;
    keys->pressed[CONTROL_PLAYER_2][KEY_2] = keys->down[CONTROL_PLAYER_2][KEY_2] = 1;
    update_game_screen(st, &hud, &view, test_bodies(), &menu, NULL, NULL);
    keys->pressed[CONTROL_PLAYER_2][KEY_2] = 0;
    for (int tick = 0; tick < 12; tick++) {
        update_game_screen(st, &hud, &view, test_bodies(), &menu, NULL, NULL);
        ASSERT_EQ(RULE_NONE, hud.hint_rule, "waiting for a direction never flashes a pitch hint");
    }
    keys->down[CONTROL_PLAYER_2][KEY_LEFT] = 1;
    update_game_screen(st, &hud, &view, test_bodies(), &menu, NULL, NULL);
    ASSERT_EQ(CATCHING_ACTION_THROWING, st->match->catching_action.kind, "a direction added late still starts a throw");
    ASSERT_EQ(BASE_FIRST, st->match->catching_action.as.throw.target, "the throw targets the pressed base");
    ASSERT_EQ(RULE_NONE, hud.hint_rule, "starting the throw does not show a pitch hint");

    const TickRefusals batting_refusal = {
        .count = 1, .items = {{.side = REFUSAL_SIDE_BATTING, .rule = RULE_BASE_RUN_BATTER_NEEDS_FIRST_PITCH}}
    };
    hud_ingest_refusals(&hud, &batting_refusal, RULE_NONE, &st->rules->scoreboard);
    update_game_screen(st, &hud, &view, test_bodies(), &menu, NULL, NULL);
    ASSERT_EQ(RULE_BASE_RUN_BATTER_NEEDS_FIRST_PITCH, hud.hint_rule, "the throw does not suppress batting feedback");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

int test_hud_refusal_hints_and_offer_pointer_buttons(void)
{
    ScenarioContext* ctx = create_scenario();
    StateInfo* st = ctx->state;

    // 1. Player-facing rule hint table maps actionable rules and ignores internal/unmapped rules.
    ASSERT_EQ(STR_HINT_PITCH_RIGHTS, hud_hint_string_for_rule(RULE_PITCH_NEEDS_PITCH_RIGHTS), "pitch rights hint");
    ASSERT_EQ(STR_HINT_PITCHER_OFF_PLATE, hud_hint_string_for_rule(RULE_PITCHER_OFF_THE_PLATE), "off plate hint");
    ASSERT_EQ(
        STR_HINT_BATTER_FIRST_PITCH, hud_hint_string_for_rule(RULE_BASE_RUN_BATTER_NEEDS_FIRST_PITCH),
        "first pitch hint"
    );
    ASSERT_EQ(STR_HINT_THROW_TOO_CLOSE, hud_hint_string_for_rule(RULE_THROW_TARGET_TOO_CLOSE), "throw close hint");
    ASSERT_EQ(STR_COUNT, hud_hint_string_for_rule(RULE_NONE), "RULE_NONE has no hint");

    // 2. AI-side refusals are ignored, human-side refusals show a hint with cooldown anti-spam.
    st->rules->scoreboard.teams[0].control = CONTROL_PLAYER_1; // batting
    st->rules->scoreboard.teams[1].control = CONTROL_AI; // catching
    st->rules->scoreboard.inning = 0; // team 0 bats

    HudState hud = {0};
    hud.info_event_timer = -1;
    hud.hint_timer = -1;

    TickRefusals ai_refusals = {
        .count = 1, .items = {{.side = REFUSAL_SIDE_CATCHING, .rule = RULE_THROW_TARGET_TOO_CLOSE}}
    };
    hud_ingest_refusals(&hud, &ai_refusals, RULE_NONE, &st->rules->scoreboard);
    ASSERT_EQ(RULE_NONE, hud.hint_rule, "AI catching refusal must not trigger human HUD hint");
    ASSERT_EQ(-1, hud.hint_timer, "AI refusal leaves hint timer idle");

    TickRefusals bat_refusals = {
        .count = 1, .items = {{.side = REFUSAL_SIDE_BATTING, .rule = RULE_BASE_RUN_BATTER_NEEDS_FIRST_PITCH}}
    };
    hud_ingest_refusals(&hud, &bat_refusals, RULE_NONE, &st->rules->scoreboard);
    ASSERT_EQ(RULE_BASE_RUN_BATTER_NEEDS_FIRST_PITCH, hud.hint_rule, "human batting refusal surfaces hint");
    ASSERT_EQ(0, hud.hint_timer, "new hint starts at tick 0");

    // Advance 10 ticks, then re-send the same refusal — cooldown must prevent resetting the timer.
    for (int i = 0; i < 10; i++) {
        hud_ingest_refusals(&hud, NULL, RULE_NONE, &st->rules->scoreboard);
    }
    ASSERT_EQ(10, hud.hint_timer, "hint timer advances once per tick");
    hud_ingest_refusals(&hud, &bat_refusals, RULE_NONE, &st->rules->scoreboard);
    ASSERT_EQ(11, hud.hint_timer, "duplicate refusal within cooldown does not reset hint timer");

    // Pre-arming pitch refusal promotes directly through pitch_denied_rule.
    hud_ingest_refusals(&hud, NULL, RULE_PITCHER_OFF_THE_PLATE, &st->rules->scoreboard);
    ASSERT_EQ(RULE_PITCHER_OFF_THE_PLATE, hud.hint_rule, "pre-arming pitch refusal promotes to HUD hint");
    ASSERT_EQ(0, hud.hint_timer, "distinct rule replaces active hint immediately");

    // 3. Clicking the primary Free Walk button in the top-center banner resolves the offer via KEY_2.
    MatchSceneState view = {0};
    MenuInfo menu = {0};
    st->change_screen = 1;
    update_game_screen(st, &hud, &view, test_bodies(), &menu, NULL, NULL);
    skip_the_walk_out(st, &hud, &view, &menu);

    // Open a free walk offer for the human batting side (team 0, CONTROL_PLAYER_1).
    place_runner_at_base(ctx, 1, BASE_FIRST, 0.0f);
    initialize_referee_from_physical_state(ctx);
    st->match->offers.free_walk = 1;
    st->match->free_walk.runner = 1;
    st->match->free_walk.from = BASE_FIRST;

    // Click the primary Free Walk button inside the unified decision card beneath the scorebug.
    const HudSpace space = {.frame = *test_desktop_frame()};
    const HudLayout at = hud_layout(&space);
    const UiRect accept_btn = hud_choice_button(&space, &at, 0);
    const float click_x = accept_btn.x + 0.5f * accept_btn.w;
    const float click_y = accept_btn.y + 0.5f * accept_btn.h;
    PointerState ptr = {
        .active = 1,
        .clicked = 1,
        .kind = POINTER_KIND_MOUSE,
        .x = click_x,
        .y = click_y,
        .start_x = click_x,
        .start_y = click_y,
    };
    update_game_screen(st, &hud, &view, test_bodies(), &menu, &space, &ptr);
    ASSERT_EQ(0, st->match->offers.free_walk, "clicking primary HUD Free Walk button accepts and closes the offer");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

// The HUD keeps the turn's batter from his taking the plate until he is a runner for good (§18): through a swing, a run
// he may still be called back from, and the ball's flight wherever it goes. Then he is a runner, and the strip is
// empty.
int test_the_hud_names_the_batter_until_he_is_a_runner(void)
{
    ScenarioContext* ctx = create_scenario();
    StateInfo* st = ctx->state;
    MatchSession* m = st->match;
    setup_batter_at_home(ctx, 0);
    initialize_referee_from_physical_state(ctx);
    const SceneView scene = {
        .match = m, .rules = st->rules, .field = st->field_positions, .input = st->client_input, .language = LANG_FI
    };
    ASSERT_EQ(0, hud_figures(&scene).batter_index, "at the plate he is the batter");
    m->ball.holder = -1;
    m->ball.location = (Vector3D){10.0f, 5.0f, -50.0f};
    ASSERT_EQ(0, hud_figures(&scene).batter_index, "wherever the ball is");
    trigger_player_run_to_next_base(ctx, 0, BASE_HOME);
    ASSERT_EQ(PLAYER_STATE_RUNNING, (int)m->players[0].batting.presence.state, "setup: he sets off");
    ASSERT_EQ(0, hud_figures(&scene).batter_index, "off home but holding it still, he may be called back");
    st->rules->referee.batting_players[0].current_safety_base = BASE_NONE;
    ASSERT_EQ(-1, hud_figures(&scene).batter_index, "a runner for good is no batter");
    cleanup_scenario(ctx);
    return TEST_PASSED;
}
