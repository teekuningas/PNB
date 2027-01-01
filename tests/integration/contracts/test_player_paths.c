#include "all_contracts.h"
#include "actions/batting_system.h"
#include "body_step.h"
#include "field_layout.h"
#include "frame_events.h"
#include "player_motion.h"
#include "rules_pure/player_utils.h"
#include "runner_paths.h"
#include "scenario_builder.h"
#include "simulate.h"
#include "state_validator.h"
#include "test_helpers.h"
#include "vector_math.h"

static ScenarioContext* third_base_runner(void)
{
    ScenarioContext* ctx = create_scenario();
    PlayerInfo* p = &ctx->state->match->players[0];
    p->batting.presence = (BattingPresence){PLAYER_STATE_ON_BASE, BASE_THIRD};
    p->body.location = ctx->state->field_positions->third_base_run;
    p->body.previous_location = p->body.location;
    return ctx;
}

int test_third_home_route_visits_flag_before_physical_arrival(void)
{
    ScenarioContext* ctx = third_base_runner();
    MatchSession* m = ctx->state->match;
    const FieldPositions* field = ctx->state->field_positions;
    PlayerInfo* p = &m->players[0];
    int passed_flag = 0, arrivals = 0;
    run_to_next_base(m, field, 0, BASE_THIRD);
    ASSERT_FLOAT_EQ(field->run_left_point.x, p->body.target_location.x, 1e-6f, "the route starts toward the flag");
    ASSERT_FLOAT_EQ(
        field->run_left_point.z, p->body.target_location.z, 1e-6f, "the first leg is not a direct run home"
    );

    // These are physical steps only; reaching home here does not adjudicate a legal run.
    for (int tick = 0; tick < 2000 && p->motion.moving; tick++) {
        player_location_orientation_and_targets(m, field);
        if (!passed_flag && m->players[0].path.waypoint == 1) {
            passed_flag = 1;
            ASSERT(
                vec3_distance_xz(&p->body.location, &field->run_left_point) < TARGET_ACHIEVED_THRESHOLD,
                "the body actually reaches the flag before the route changes"
            );
            ASSERT_EQ(BASE_THIRD, p->batting.presence.base_id, "passing the flag is not arriving home");
            ASSERT_EQ(0, m->players[0].path.arrived_at_base, "the intermediate waypoint raises no arrival");
            ASSERT_FLOAT_EQ(field->home_run_point.x, p->body.target_location.x, 1e-6f, "the second leg targets home");
            ASSERT_FLOAT_EQ(field->home_run_point.z, p->body.target_location.z, 1e-6f, "home is the scoring approach");
        }
        if (m->players[0].path.arrived_at_base) {
            arrivals++;
            ASSERT_EQ(1, passed_flag, "home is reached only after the flag");
            ASSERT_EQ(BASE_HOME_SCORED, p->batting.presence.base_id, "the arrival is a physical home marker");
            ASSERT_EQ(2, m->players[0].path.waypoint, "home completes the second leg");
            ASSERT(
                runner_touches_base(field, BASE_HOME, p->body.location.x, p->body.location.z),
                "§14: arrival triggers on touching kotipesän suoja-alue"
            );
            ASSERT(
                vec3_distance_xz(&p->body.location, &field->home_run_point) > TARGET_ACHIEVED_THRESHOLD,
                "§14: touch arrival precedes the deceleration stop at home_run_point"
            );
        }
        base_runner_movements_on_base_arrivals(m);
        ASSERT_EQ(0, m->players[0].path.arrived_at_base, "each physical arrival is consumed immediately");
    }
    ASSERT_EQ(1, passed_flag, "the complete route crosses its intermediate waypoint");
    ASSERT_EQ(1, arrivals, "there is exactly one physical base arrival");
    ASSERT_EQ(0, p->motion.moving, "the runner finishes the walk to its own home place");
    ASSERT_EQ(0, p->motion.running, "the final walk releases the running facing lock");
    ASSERT(
        vec3_distance_xz(&p->body.location, &p->body.home_location) < TARGET_ACHIEVED_THRESHOLD,
        "the full physical journey ends at this player's home place"
    );
    cleanup_scenario(ctx);
    return TEST_PASSED;
}

int test_third_home_retreat_returns_via_flag_to_third(void)
{
    ScenarioContext* ctx = third_base_runner();
    MatchSession* m = ctx->state->match;
    const FieldPositions* field = ctx->state->field_positions;
    PlayerInfo* p = &m->players[0];
    run_to_next_base(m, field, 0, BASE_THIRD);
    for (int tick = 0; tick < 1000 && m->players[0].path.waypoint == 0; tick++)
        player_location_orientation_and_targets(m, field);
    ASSERT_EQ(1, m->players[0].path.waypoint, "first physically pass the flag");
    for (int tick = 0; tick < 10; tick++)
        player_location_orientation_and_targets(m, field);
    ASSERT(
        vec3_distance_xz(&p->body.location, &field->run_left_point) > TARGET_ACHIEVED_THRESHOLD,
        "the recall starts beyond the flag, not already on it"
    );

    run_to_previous_base(m, field, 0, BASE_THIRD);
    ASSERT_EQ(0, m->players[0].path.going_forward, "recall reverses the physical route");
    ASSERT_FLOAT_EQ(field->run_left_point.x, p->body.target_location.x, 1e-6f, "retreat first returns to the flag");
    ASSERT_FLOAT_EQ(field->run_left_point.z, p->body.target_location.z, 1e-6f, "retreat cannot cut directly to third");
    int returned_past_flag = 0;
    for (int tick = 0; tick < 2000 && p->motion.moving; tick++) {
        player_location_orientation_and_targets(m, field);
        if (!returned_past_flag && m->players[0].path.waypoint == 0) {
            returned_past_flag = 1;
            ASSERT(
                vec3_distance_xz(&p->body.location, &field->run_left_point) < TARGET_ACHIEVED_THRESHOLD,
                "the reverse route changes leg at the flag"
            );
            ASSERT_FLOAT_EQ(field->third_base_run.x, p->body.target_location.x, 1e-6f, "the next leg returns to third");
            ASSERT_FLOAT_EQ(
                field->third_base_run.z, p->body.target_location.z, 1e-6f, "third is the retreat destination"
            );
        }
    }
    ASSERT_EQ(1, returned_past_flag, "the reverse journey visits both legs");
    ASSERT_EQ(0, p->motion.moving, "the retreat stops at third");
    ASSERT_EQ(0, p->motion.running, "the completed retreat releases the facing lock");
    ASSERT_EQ(PLAYER_STATE_ON_BASE, p->batting.presence.state, "physical presence returns to on-base");
    ASSERT_EQ(BASE_THIRD, p->batting.presence.base_id, "the source base remains third throughout retreat");
    ASSERT(
        vec3_distance_xz(&p->body.location, &field->third_base_run) < TARGET_ACHIEVED_THRESHOLD,
        "the runner physically returns to third"
    );
    ASSERT_EQ(0, m->events.player_arrived_at_base, "retreat is not a new forward base arrival");
    cleanup_scenario(ctx);
    return TEST_PASSED;
}

int test_terminal_players_complete_all_exit_legs(void)
{
    const PlayerUnitState states[] = {PLAYER_STATE_OUT, PLAYER_STATE_SCORED, PLAYER_STATE_WOUNDED};
    for (int state = 0; state < 3; state++) {
        for (int side = -1; side <= 1; side += 2) {
            for (int opposite = 0; opposite <= 1; opposite++) {
                ScenarioContext* ctx = create_scenario();
                MatchSession* m = ctx->state->match;
                const FieldPositions* field = ctx->state->field_positions;
                PlayerInfo* p = &m->players[0];
                p->batting.presence = (BattingPresence){states[state], BASE_NONE};
                p->body.location = (Vector3D){side * 11.55f, 0.0f, -25.0f};
                p->body.home_location = (Vector3D){(opposite ? -side : side) * 5.2f, BALL_HEIGHT_WITH_PLAYER, 5.2f};
                p->motion.running = 1;
                m->players[0].path.waypoint = 2;
                move_player_out(m->players, field, 0);
                Vector3D outside = side < 0 ? field->left_point : field->right_point;
                outside.x += side * 3.0f;
                outside.z = -25.0f;
                ASSERT_EQ(0, m->players[0].path.waypoint, "exit restarts the waypoint sequence");
                ASSERT_EQ(0, p->motion.running, "even a wounded runner exits walking, not still running bases");
                ASSERT_FLOAT_EQ(
                    outside.x, p->body.target_location.x, 1e-6f, "exit chooses the body's side of the field"
                );
                ASSERT_FLOAT_EQ(outside.z, p->body.target_location.z, 1e-6f, "first leg steps cleanly to the sideline");
                int saw_behind_arc = 0, saw_home = 0;
                for (int tick = 0; tick < 4000 && p->motion.moving; tick++) {
                    player_location_orientation_and_targets(m, field);
                    if (!saw_behind_arc && m->players[0].path.waypoint == 1) {
                        saw_behind_arc = 1;
                        ASSERT(
                            vec3_distance_xz(&p->body.location, &outside) < TARGET_ACHIEVED_THRESHOLD,
                            "opposite-side curve starts after clearing the sideline"
                        );
                        ASSERT_FLOAT_EQ(field->pitch_plate.x, p->body.target_location.x, 1e-6f, "curves behind home");
                        ASSERT_FLOAT_EQ(
                            HOME_LINE_Z + HOME_SAFETY_RADIUS + 0.80f, p->body.target_location.z, 1e-6f,
                            "passes outside the back of kaari"
                        );
                    }
                    if (!saw_home && m->players[0].path.waypoint == 2) {
                        saw_home = 1;
                        ASSERT_EQ(opposite, saw_behind_arc, "only opposite-side exits need the behind-kaari curve");
                        ASSERT_FLOAT_EQ(
                            p->body.home_location.x, p->body.target_location.x, 1e-6f, "last, go to own place"
                        );
                        ASSERT_FLOAT_EQ(
                            p->body.home_location.z, p->body.target_location.z, 1e-6f, "not another slot's place"
                        );
                    }
                }
                ASSERT_EQ(1, saw_home, "exit reaches home_location");
                ASSERT_EQ(0, p->motion.moving, "the terminal player stops at home");
                ASSERT_EQ(
                    states[state], p->batting.presence.state, "walking off does not rewrite the terminal presence"
                );
                ASSERT(
                    vec3_distance_xz(&p->body.location, &p->body.home_location) < TARGET_ACHIEVED_THRESHOLD,
                    "the final resting place is reached physically"
                );
                ASSERT_EQ(0, m->events.player_arrived_at_base, "exit waypoints are not base arrivals");
                cleanup_scenario(ctx);
            }
        }
    }
    return TEST_PASSED;
}

int test_simulate_raises_and_consumes_each_runner_arrival(void)
{
    ScenarioContext* ctx = create_scenario();
    MatchSession* m = ctx->state->match;
    const FieldPositions* field = ctx->state->field_positions;
    give_ball_to_pitcher(ctx);
    for (int i = 0; i < 2; i++) {
        PlayerInfo* p = &m->players[i];
        BaseID base = i == 0 ? BASE_HOME : BASE_FIRST;
        Vector3D target = i == 0 ? field->first_base_run : field->second_base_run;
        p->batting.presence = (BattingPresence){PLAYER_STATE_ON_BASE, base};
        p->body.location = target;
        p->body.location.x -= 0.05f;
        run_to_next_base(m, field, i, base);
    }
    clear_frame_events(&m->events);
    MatchSession before = *m;

    player_location_orientation_and_targets(m, field);
    ASSERT_EQ(1, m->events.player_arrived_at_base, "the body substage raises the aggregate event");
    for (int i = 0; i < 2; i++)
        ASSERT_EQ(1, m->players[i].path.arrived_at_base, "both per-player latches exist before consumption");
    base_runner_movements_on_base_arrivals(m);
    for (int i = 0; i < 2; i++)
        ASSERT_EQ(0, m->players[i].path.arrived_at_base, "the consumer drains every arriving runner");

    *m = before;
    simulate(m, field, NO_FIELDER_ORDER, false, false);
    ASSERT_EQ(BASE_FIRST, m->players[0].batting.presence.base_id, "the real SIMULATE advances the first runner");
    ASSERT_EQ(BASE_SECOND, m->players[1].batting.presence.base_id, "the real SIMULATE advances the other runner");
    for (int i = 0; i < 2; i++)
        ASSERT_EQ(0, m->players[i].path.arrived_at_base, "SIMULATE consumes the latches it just raised");
    ASSERT_EQ(1, m->events.player_arrived_at_base, "the aggregate event remains for ADJUDICATE");
    clear_frame_events(&m->events);
    ASSERT_EQ(0, m->events.player_arrived_at_base, "only CLEAR drains the aggregate event");
    cleanup_scenario(ctx);
    return TEST_PASSED;
}

int test_batter_retreat_restores_at_bat_and_validator_rejects_on_base_at_home(void)
{
    ScenarioContext* ctx = create_scenario();
    MatchSession* m = ctx->state->match;
    const FieldPositions* field = ctx->state->field_positions;
    setup_batter_at_home(ctx, 0);
    initialize_referee_from_physical_state(ctx);

    // Batter sets off toward 1st (closing the batting cycle and leaving AT_BAT -> RUNNING),
    // takes a few steps, then retreats back to BASE_HOME.
    run_to_next_base(m, field, 0, BASE_HOME);
    ASSERT_EQ(PLAYER_STATE_RUNNING, m->players[0].batting.presence.state, "leaving home puts batter in RUNNING");
    ASSERT_EQ(BATTING_CYCLE_CLOSED, m->at_bat.cycle, "leaving home closes the batting cycle");
    for (int tick = 0; tick < 15; tick++) {
        player_location_orientation_and_targets(m, field);
    }

    run_to_previous_base(m, field, 0, BASE_HOME);
    ASSERT_EQ(0, m->players[0].path.going_forward, "retreat runs backward toward home");
    for (int tick = 0; tick < 500 && m->players[0].motion.moving; tick++) {
        player_location_orientation_and_targets(m, field);
    }

    ASSERT_EQ(0, m->players[0].motion.moving, "retreating batter stops at the ready spot");
    ASSERT_EQ(BASE_HOME, m->players[0].batting.presence.base_id, "base remains BASE_HOME");
    ASSERT_EQ(
        PLAYER_STATE_AT_BAT, m->players[0].batting.presence.state,
        "returning to BASE_HOME restores AT_BAT, never ON_BASE"
    );
    ASSERT_EQ(0, get_active_batter_index(m), "get_active_batter_index finds the returned batter");
    ASSERT_EQ(BATTING_CYCLE_ARRIVED, m->at_bat.cycle, "prepare_batter re-arms the batting cycle");
    ASSERT_EQ(1, batter_stands_ready(&m->at_bat), "returned batter stands ready for the next pitch");

    // Prove the state validator accepts the restored state and rejects the illegal ON_BASE@HOME state.
    state_validator_set_active(1);
    ASSERT_EQ(1, state_validator_check(ctx->state), "restored AT_BAT@HOME state is valid");

    m->players[0].batting.presence.state = PLAYER_STATE_ON_BASE;
    ASSERT_EQ(0, state_validator_check(ctx->state), "state validator must reject PLAYER_STATE_ON_BASE on BASE_HOME");
    state_validator_set_active(0);

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

int test_run_back_preserves_advancing_freely(void)
{
    ScenarioContext* ctx = create_scenario();
    MatchSession* m = ctx->state->match;
    const FieldPositions* field = ctx->state->field_positions;

    place_runner_at_base(ctx, 1, BASE_FIRST, 0.0f);
    initialize_referee_from_physical_state(ctx);
    run_to_next_base(m, field, 1, BASE_FIRST);
    m->players[1].batting.presence.state = PLAYER_STATE_ADVANCING_FREELY;

    run_to_previous_base(m, field, 1, BASE_FIRST);

    ASSERT_EQ(
        PLAYER_STATE_ADVANCING_FREELY, m->players[1].batting.presence.state,
        "RUNNER_ORDER_RETURN must never downgrade ADVANCING_FREELY to vulnerable RUNNING"
    );
    ASSERT_EQ(0, m->players[1].path.going_forward, "direction still switches backward");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

int test_lead_from_first_and_second_clears_the_base_arc(void)
{
    ScenarioContext* ctx = create_scenario();
    MatchSession* m = ctx->state->match;
    const FieldPositions* field = ctx->state->field_positions;

    ASSERT_FLOAT_EQ(0.0f, runner_max_lead_metres(field, BASE_HOME), 1e-6f, "no lead off home");
    ASSERT_FLOAT_EQ(0.0f, runner_max_lead_metres(field, BASE_THIRD), 1e-6f, "no lead off third");
    ASSERT(runner_max_lead_metres(field, BASE_FIRST) > FIRST_BASE_LEAD_METRES, "1st base has lead room");
    ASSERT(runner_max_lead_metres(field, BASE_SECOND) > SECOND_BASE_LEAD_METRES, "2nd base has lead room");

    place_runner_at_base(ctx, 1, BASE_FIRST, 0.0f);
    place_runner_at_base(ctx, 2, BASE_SECOND, 0.0f);
    m->players[1].body.location = field->first_base_run;
    m->players[2].body.location = field->second_base_run;

    set_runner_lead(m, field, 1, BASE_FIRST, FIRST_BASE_LEAD_METRES);
    set_runner_lead(m, field, 2, BASE_SECOND, SECOND_BASE_LEAD_METRES);

    const Vector3D p1 = runner_lead_point(field, BASE_FIRST, FIRST_BASE_LEAD_METRES);
    const Vector3D p2 = runner_lead_point(field, BASE_SECOND, SECOND_BASE_LEAD_METRES);
    ASSERT_FLOAT_EQ(p1.x, m->players[1].body.target_location.x, 1e-5f, "1st lead targets runner_lead_point");
    ASSERT_FLOAT_EQ(p2.x, m->players[2].body.target_location.x, 1e-5f, "2nd lead targets runner_lead_point");
    ASSERT(
        !runner_touches_base(field, BASE_FIRST, p1.x, p1.z), "leading from 1st must step outside 1st base's 3 m arc"
    );
    ASSERT(
        !runner_touches_base(field, BASE_SECOND, p2.x, p2.z), "leading from 2nd must step outside 2nd base's 3 m arc"
    );
    // While still physically inside the base, presence stays ON_BASE until foot crosses the 3 m rim (§14).
    ASSERT_EQ(PLAYER_STATE_ON_BASE, m->players[1].batting.presence.state, "stays ON_BASE while still inside 1st rim");
    for (int t = 0; t < 200 && (m->players[1].motion.moving || m->players[2].motion.moving); t++) {
        player_location_orientation_and_targets(m, field);
    }
    ASSERT_EQ(PLAYER_STATE_LEADING, m->players[1].batting.presence.state, "1st-base runner enters LEADING outside rim");
    ASSERT_EQ(PLAYER_STATE_LEADING, m->players[2].batting.presence.state, "2nd-base runner enters LEADING outside rim");

    // Returning lead to 0 walks back and restores ON_BASE on touching the 3 m rim.
    set_runner_lead(m, field, 1, BASE_FIRST, 0.0f);
    int touched_rim_before_stop = 0;
    for (int t = 0; t < 200 && m->players[1].motion.moving; t++) {
        player_location_orientation_and_targets(m, field);
        if (m->players[1].batting.presence.state == PLAYER_STATE_ON_BASE &&
            vec3_distance_xz(&m->players[1].body.location, &field->first_base_run) > TARGET_ACHIEVED_THRESHOLD) {
            touched_rim_before_stop = 1;
        }
    }
    ASSERT_EQ(1, touched_rim_before_stop, "§14: lead retreat restores ON_BASE on touching the 3 m rim before stopping");
    ASSERT_EQ(PLAYER_STATE_ON_BASE, m->players[1].batting.presence.state, "1st runner settled back ON_BASE");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

// §14 contract: forward arrival on 1st, 2nd, 3rd and retreat to 1st trigger on the exact tick the
// runner's foot reaches runner_touches_base — strictly before the *_base_run deceleration stop — and
// the follow-through walk into *_base_run never re-raises arrived_at_base.
int test_runner_arrival_triggers_on_base_touch_before_stop_point(void)
{
    const BaseID starts[3] = {BASE_HOME, BASE_FIRST, BASE_SECOND};
    const BaseID dests[3] = {BASE_FIRST, BASE_SECOND, BASE_THIRD};

    for (int leg = 0; leg < 3; leg++) {
        ScenarioContext* ctx = create_scenario();
        MatchSession* m = ctx->state->match;
        const FieldPositions* field = ctx->state->field_positions;
        PlayerInfo* p = &m->players[0];
        const Vector3D start_pt =
            (starts[leg] == BASE_HOME) ? (Vector3D){0.0f, 0.0f, 1.0f} : field_base_run_point(field, starts[leg]);
        const Vector3D stop_pt = field_base_run_point(field, dests[leg]);

        p->batting.presence =
            (BattingPresence){starts[leg] == BASE_HOME ? PLAYER_STATE_AT_BAT : PLAYER_STATE_ON_BASE, starts[leg]};
        p->body.location = start_pt;
        p->body.previous_location = start_pt;
        run_to_next_base(m, field, 0, starts[leg]);

        int arrivals = 0;
        float dist_to_stop_on_arrival = 0.0f;
        for (int tick = 0; tick < 1000 && p->motion.moving; tick++) {
            player_location_orientation_and_targets(m, field);
            if (p->path.arrived_at_base) {
                arrivals++;
                ASSERT_EQ(dests[leg], p->batting.presence.base_id, "arrival advances base_id to destination");
                ASSERT_EQ(PLAYER_STATE_ON_BASE, p->batting.presence.state, "arrival immediately restores ON_BASE");
                ASSERT(
                    runner_touches_base(field, dests[leg], p->body.location.x, p->body.location.z),
                    "§14: arrival occurs on runner_touches_base"
                );
                dist_to_stop_on_arrival = vec3_distance_xz(&p->body.location, &stop_pt);
            }
            base_runner_movements_on_base_arrivals(m);
        }

        ASSERT_EQ(1, arrivals, "exactly one arrival raised (follow-through walk never double-arrives)");
        ASSERT(dist_to_stop_on_arrival > 0.5f, "§14: touch arrival happens > 0.5 m before *_base_run stop");
        ASSERT(
            vec3_distance_xz(&p->body.location, &stop_pt) < TARGET_ACHIEVED_THRESHOLD,
            "follow-through walk settles cleanly at *_base_run"
        );
        cleanup_scenario(ctx);
    }

    // Retreat back to 1st also restores ON_BASE on touching the 3 m rim before stopping at first_base_run.
    {
        ScenarioContext* ctx = create_scenario();
        MatchSession* m = ctx->state->match;
        const FieldPositions* field = ctx->state->field_positions;
        PlayerInfo* p = &m->players[0];
        place_runner_at_base(ctx, 0, BASE_FIRST, 0.35f);
        run_to_previous_base(m, field, 0, BASE_FIRST);

        int touched_before_stop = 0;
        for (int tick = 0; tick < 600 && p->motion.moving; tick++) {
            player_location_orientation_and_targets(m, field);
            if (!touched_before_stop && p->batting.presence.state == PLAYER_STATE_ON_BASE) {
                ASSERT(
                    runner_touches_base(field, BASE_FIRST, p->body.location.x, p->body.location.z),
                    "§14: retreat restores ON_BASE on touching 1st base rim"
                );
                if (vec3_distance_xz(&p->body.location, &field->first_base_run) > 0.5f) touched_before_stop = 1;
            }
        }
        ASSERT_EQ(1, touched_before_stop, "retreat restores ON_BASE on touching 1st rim before first_base_run");
        ASSERT_EQ(0, m->events.player_arrived_at_base, "retreat raises no forward arrival event");
        cleanup_scenario(ctx);
    }

    return TEST_PASSED;
}
