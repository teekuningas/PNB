#include "all_contracts.h"
#include "body_step.h"
#include "fielder_behaviours.h"
#include "game_reset.h"
#include "player_motion.h"
#include "rules_pure/player_utils.h"
#include "scenario_builder.h"
#include "test_helpers.h"

int test_player_facing_preserves_planar_displacement(void)
{
    PlayerBody body = {.location = {2.0f, 4.0f, 3.0f}, .orientation = {99.0f, 42.0f, -97.0f}};
    Vector3D ball_location = {5.0f, 17.0f, -1.0f};

    set_orientation(&body, &ball_location);
    ASSERT_FLOAT_EQ(3.0f, body.orientation.x, 1e-6f, "facing retains displacement, not a unit vector");
    ASSERT_FLOAT_EQ(-4.0f, body.orientation.z, 1e-6f, "facing follows the ball in the ground plane");
    ASSERT_FLOAT_EQ(42.0f, body.orientation.y, 1e-6f, "planar facing does not overwrite the vertical pose");

    ball_location = body.location;
    set_orientation(&body, &ball_location);
    ASSERT_FLOAT_EQ(0.0f, body.orientation.x, 1e-6f, "coincident positions need no invented direction");
    ASSERT_FLOAT_EQ(0.0f, body.orientation.z, 1e-6f, "coincident positions stay finite");
    ASSERT_FLOAT_EQ(42.0f, body.orientation.y, 1e-6f, "coincidence still preserves the vertical pose");
    return TEST_PASSED;
}

int test_player_stops_preserve_distinct_facing_and_sync(void)
{
    ScenarioContext* ctx = create_scenario();
    MatchSession* m = ctx->state->match;
    m->ball.location = (Vector3D){5.0f, 17.0f, -1.0f};
    m->ball.moving = 1;
    m->ball.holder = -1;
    for (int i = 15; i <= 16; i++) {
        PlayerInfo* p = &m->players[i];
        p->body.location = (Vector3D){2.0f, 4.0f, 3.0f};
        p->body.previous_location = (Vector3D){-30.0f, 37.0f, -40.0f};
        p->body.orientation = (Vector3D){99.0f, 42.0f, -97.0f};
        p->body.target_location = (Vector3D){11.0f, 12.0f, 13.0f};
        p->body.velocity = (Vector3D){0.2f, 0.3f, 0.4f};
        p->motion.moving = 1;
        p->motion.running = 1;
        p->motion.following_target = 1;
    }

    stop_movement(m->players, 15);
    stop_target_looking_player(&m->players[16].motion);
    player_location_orientation_and_targets(m, ctx->state->field_positions);

    ASSERT_FLOAT_EQ(99.0f, m->players[15].body.orientation.x, 1e-6f, "a stopped runner keeps its facing lock");
    ASSERT_FLOAT_EQ(-97.0f, m->players[15].body.orientation.z, 1e-6f, "stopping movement does not stop running mode");
    ASSERT_FLOAT_EQ(3.0f, m->players[16].body.orientation.x, 1e-6f, "stopping a target walk releases facing");
    ASSERT_FLOAT_EQ(-4.0f, m->players[16].body.orientation.z, 1e-6f, "the next body step can face the moving ball");
    for (int i = 15; i <= 16; i++) {
        PlayerInfo* p = &m->players[i];
        ASSERT_FLOAT_EQ(2.0f, p->body.location.x, 1e-6f, "a stopped body does not integrate its retained velocity");
        ASSERT_FLOAT_EQ(3.0f, p->body.location.z, 1e-6f, "neither stop drifts toward the old target");
        ASSERT_FLOAT_EQ(11.0f, p->body.target_location.x, 1e-6f, "neither stop rewrites the destination");
        ASSERT_FLOAT_EQ(13.0f, p->body.target_location.z, 1e-6f, "the old destination is ignored, not moved");
        ASSERT_FLOAT_EQ(
            p->body.location.x, p->body.previous_location.x, 1e-6f, "the next step catches interpolation up"
        );
        ASSERT_FLOAT_EQ(
            p->body.location.z, p->body.previous_location.z, 1e-6f, "both stops request previous-position sync"
        );
        ASSERT_FLOAT_EQ(37.0f, p->body.previous_location.y, 1e-6f, "the interpolation sync is planar");
        ASSERT_EQ(0, p->motion.sync_previous_location, "the body step consumes the sync request");
    }
    ASSERT_FLOAT_EQ(
        0.0f, m->players[15].body.velocity.x, 1e-6f, "stop_movement clears velocity for fresh acceleration"
    );
    ASSERT_FLOAT_EQ(0.0f, m->players[15].body.velocity.z, 1e-6f, "stop_movement clears Z velocity");
    cleanup_scenario(ctx);
    return TEST_PASSED;
}

int test_player_reset_recipes_rebuild_home_geometry(void)
{
    for (int recipe = 0; recipe < 3; recipe++) {
        ScenarioContext* ctx = create_scenario();
        MatchSession* m = ctx->state->match;
        FieldPositions positions = *ctx->state->field_positions;
        positions.pitch_plate.x += 13.0f;
        positions.pitch_plate.z -= 17.0f;
        positions.middle_left_catcher = (Vector3D){21.0f, 2.0f, -31.0f};
        const Vector3D posts[] = {
            positions.pitcher,
            positions.first_base_post,
            positions.second_base_post,
            positions.third_base_post,
            positions.bottom_right_catcher,
            positions.middle_left_catcher,
            positions.middle_right_catcher,
            positions.back_left_catcher,
            positions.back_right_catcher
        };
        for (int i = 0; i < TOTAL_PLAYERS; i++) {
            m->players[i].body.home_location = (Vector3D){1000.0f, 1000.0f, 1000.0f};
            m->players[i].path.arrived_at_base = 1;
            m->players[i].path.waypoint = 2;
            m->players[i].path.going_forward = 1;
            m->players[i].fielding.throw_recovery_ticks = 17;
            if (!player_is_batting(m, i)) {
                m->players[i].fielding.near_home = 0;
                m->players[i].fielding.replacement = REPLACEMENT_ACTIVE;
                m->players[i].fielding.replacement_base = BASE_THIRD;
                m->players[i].fielding.busy_catching = 1;
            }
        }
        if (recipe == 0) {
            reset_for_new_half_inning(m, &positions, ctx->state->match_rosters, ctx->state->rules);
        } else if (recipe == 1) {
            reset_for_foul_play(m, &positions, ctx->state->rules);
        } else {
            Scoreboard* scoreboard = &ctx->state->rules->scoreboard;
            scoreboard->period = 4;
            scoreboard->pair_count = 1;
            int side = get_batting_team_index(scoreboard);
            scoreboard->teams[side].batter_runner_indices[0][0] = 0;
            scoreboard->teams[side].batter_runner_indices[1][0] = 1;
            ctx->state->rules->homerun_contest.pair_index = 0;
            reset_for_next_pair(m, &positions, scoreboard, &ctx->state->rules->homerun_contest);
        }

        for (int i = 0; i < TOTAL_PLAYERS; i++) {
            ASSERT_EQ(0, m->players[i].path.arrived_at_base, "every reset drains every arrival latch");
            ASSERT_EQ(0, m->players[i].path.waypoint, "every reset starts a fresh route");
            ASSERT_EQ(0, m->players[i].path.going_forward, "every reset clears the old route direction");
            ASSERT_EQ(0, m->players[i].fielding.throw_recovery_ticks, "every slot loses old throw recovery");
            if (!player_is_batting(m, i)) {
                const FieldingPlayerState* fielding = &m->players[i].fielding;
                ASSERT_EQ(1, fielding->near_home, "reset catching players start at their home/post");
                ASSERT_EQ(REPLACEMENT_IDLE, fielding->replacement, "old replacement activity is cancelled");
                ASSERT_EQ(BASE_NONE, fielding->replacement_base, "the old replacement base is forgotten");
                ASSERT_EQ(0, fielding->busy_catching, "the old chase does not survive a reset");
            }
        }
        const int bat_begin = team_player_begin(m->batting_team);
        for (int s = 0; s < ROSTER_SIZE; s++) {
            const Vector3D* home = &m->players[bat_begin + s].body.home_location;
            float dx = home->x - positions.pitch_plate.x;
            float dz = home->z - (positions.pitch_plate.z + HOME_LINE_Z);
            float radius = sqrtf(dx * dx + dz * dz);
            ASSERT(
                radius >= HOME_RADIUS - 1e-5f && radius <= HOME_SAFETY_RADIUS + 1e-5f,
                "batters rest inside the 5..7 m home safety corridor"
            );
            ASSERT_FLOAT_EQ(0.0f, home->y, 1e-6f, "batting homes sit at ground level y = 0");
            for (int j = 0; j < s; j++) {
                const Vector3D* other = &m->players[bat_begin + j].body.home_location;
                ASSERT(
                    fabsf(home->x - other->x) + fabsf(home->z - other->z) > 0.1f, "batters have distinct home places"
                );
            }
        }
        for (int i = 0; i < TOTAL_PLAYERS; i++) {
            if (!player_is_fielding(m, i)) continue;
            const int post = m->players[i].fielding.post;
            const Vector3D* home = &m->players[i].body.home_location;
            ASSERT_FLOAT_EQ(posts[post].x, home->x, 1e-6f, "each fielder's home is its current formation post");
            ASSERT_FLOAT_EQ(posts[post].y, home->y, 1e-6f, "formation height is not discarded");
            ASSERT_FLOAT_EQ(posts[post].z, home->z, 1e-6f, "all reset recipes rebuild every fielding home");
        }
        cleanup_scenario(ctx);
    }
    return TEST_PASSED;
}

int test_idle_fielder_returns_to_its_home_geometry(void)
{
    ScenarioContext* ctx = create_scenario();
    MatchSession* m = ctx->state->match;
    PlayerInfo* p = &m->players[17];
    Vector3D home = p->body.home_location;
    p->body.location = (Vector3D){home.x - 3.0f, home.y, home.z - 4.0f};
    p->motion.moving = 0;
    p->fielding.near_home = 0;
    p->fielding.replacement = REPLACEMENT_IDLE;
    p->fielding.busy_catching = 0;
    p->fielding.throw_recovery_ticks = 0;
    m->catching.controlled_fielder = -1;

    move_idling_players_to_home_location(m);
    ASSERT_FLOAT_EQ(home.x, p->body.target_location.x, 1e-6f, "an idle fielder returns to its own formation post");
    ASSERT_FLOAT_EQ(home.z, p->body.target_location.z, 1e-6f, "the return uses home geometry, not the stale target");
    ASSERT_FLOAT_EQ(WALK_SPEED * 3.0f / 5.0f, p->body.velocity.x, 1e-6f, "the homeward walk has the right direction");
    ASSERT_FLOAT_EQ(WALK_SPEED * 4.0f / 5.0f, p->body.velocity.z, 1e-6f, "the homeward walk has walking speed");
    player_location_orientation_and_targets(m, ctx->state->field_positions);
    ASSERT(p->body.location.x > home.x - 3.0f && p->body.location.z > home.z - 4.0f, "the next body step walks home");
    cleanup_scenario(ctx);
    return TEST_PASSED;
}

int test_change_player_handles_empty_ranking_slots_and_clears_replacement_base(void)
{
    ScenarioContext* ctx = create_scenario();
    MatchSession* m = ctx->state->match;
    initialize_referee_from_physical_state(ctx);

    const int cover = m->fielding_posts.cover[BASE_SECOND];
    m->ball.pitch_in_flight = 0;
    m->catching.controlled_fielder = -1;
    m->catching.ranking_cursor = -1;
    change_player(m);
    ASSERT_EQ(-1, m->catching.controlled_fielder, "out-of-range ranking_cursor is a safe no-op");

    m->players[cover].fielding.replacement = REPLACEMENT_ACTIVE;
    m->players[cover].fielding.replacement_base = BASE_SECOND;
    m->catching.chase_ranking[0] = cover;
    for (int i = 1; i < RANKED_FIELDERS_COUNT; i++) {
        m->catching.chase_ranking[i] = -1;
    }
    m->catching.ranking_cursor = 0;

    change_player(m);

    ASSERT_EQ(cover, m->catching.controlled_fielder, "change_player selects the ranked cover fielder");
    ASSERT_EQ(REPLACEMENT_IDLE, m->players[cover].fielding.replacement, "taking control cancels active replacement");
    ASSERT_EQ(
        BASE_NONE, m->players[cover].fielding.replacement_base,
        "taking control clears replacement_base alongside replacement"
    );

    cleanup_scenario(ctx);
    return TEST_PASSED;
}
