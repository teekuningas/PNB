#include "all_contracts.h"
#include "body_step.h"
#include "fielding.h"
#include "formations.h"
#include "game_reset.h"
#include "field_layout.h"
#include "player_motion.h"
#include "rules_pure/base_control.h"
#include "rules_pure/player_utils.h"
#include "scenario_builder.h"
#include "test_helpers.h"
#include "intent_channel.h"
#include "simulate.h"
#include "vector_math.h"
#include <math.h>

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

// A stopped man stands where he is, forgets nothing he was not told to, and turns to watch the ball.
int test_a_stopped_player_stands_and_faces_the_ball(void)
{
    ScenarioContext* ctx = create_scenario();
    MatchSession* m = ctx->state->match;
    m->ball.location = (Vector3D){5.0f, 17.0f, -1.0f};
    m->ball.moving = 1;
    m->ball.holder = -1;
    PlayerInfo* p = &m->players[15];
    p->body.location = (Vector3D){2.0f, 4.0f, 3.0f};
    p->body.orientation = (Vector3D){99.0f, 42.0f, -97.0f};
    p->body.target_location = (Vector3D){11.0f, 12.0f, 13.0f};
    run_to_target(m->players, 15, &p->body.target_location);

    stop_movement(m->players, 15);
    player_location_orientation_and_targets(m, ctx->state->field_positions);

    ASSERT_FLOAT_EQ(3.0f, p->body.orientation.x, 1e-6f, "he faces the ball");
    ASSERT_FLOAT_EQ(-4.0f, p->body.orientation.z, 1e-6f, "and not where he was going");
    ASSERT_FLOAT_EQ(2.0f, p->body.location.x, 1e-6f, "a stopped body does not drift");
    ASSERT_FLOAT_EQ(3.0f, p->body.location.z, 1e-6f, "in either direction");
    ASSERT_FLOAT_EQ(0.0f, hypotf(p->body.velocity.x, p->body.velocity.z), 1e-6f, "and has no speed left over");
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
        for (int i = 0; i < TOTAL_PLAYERS; i++) {
            m->players[i].body.home_location = (Vector3D){1000.0f, 1000.0f, 1000.0f};
            m->players[i].path.arrived_at_base = 1;
            m->players[i].path.waypoint = 2;
            m->players[i].path.going_forward = 1;
            m->players[i].fielding.throw_recovery_ticks = 17;
            if (!player_is_batting(m, i)) {
                m->players[i].body.location = (Vector3D){3.0f, 0.0f, -50.0f};
                m->players[i].motion = (PlayerMotion){.moving = 1, .running = 1, .following_target = 1};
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
                if (player_is_fielding(m, i)) ASSERT(fielder_at_post(m, i), "every fielder starts at his post");
                ASSERT_EQ(0, m->players[i].motion.moving, "the old chase does not survive a reset");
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
        const FormationPattern expected_pattern = (recipe == 2) ? FORMATION_PATTERN_THIRD : FORMATION_PATTERN_EMPTY;
        for (int i = 0; i < TOTAL_PLAYERS; i++) {
            if (!player_is_fielding(m, i)) continue;
            const int post = m->players[i].fielding.post;
            const Vector3D expected = formation_post_location(&positions, expected_pattern, post);
            const Vector3D* home = &m->players[i].body.home_location;
            ASSERT_FLOAT_EQ(expected.x, home->x, 1e-6f, "each fielder's home is its current formation post");
            ASSERT_FLOAT_EQ(expected.y, home->y, 1e-6f, "formation height is not discarded");
            ASSERT_FLOAT_EQ(expected.z, home->z, 1e-6f, "all reset recipes rebuild every fielding home");
        }
        cleanup_scenario(ctx);
    }
    return TEST_PASSED;
}

// Nothing to do is a job too: a man away from his post goes back to it, at a walk if it is a place in the field.
int test_idle_fielder_returns_to_its_home_geometry(void)
{
    ScenarioContext* ctx = create_scenario();
    MatchSession* m = ctx->state->match;
    give_ball_to_pitcher(ctx);
    PlayerInfo* p = &m->players[17];
    const Vector3D home = p->body.home_location;
    p->body.location = (Vector3D){home.x - 3.0f, home.y, home.z - 4.0f};

    move_fielders(m, ctx->state->field_positions, NO_FIELDER_ORDER);
    ASSERT_FLOAT_EQ(home.x, p->body.target_location.x, 1e-6f, "an idle fielder returns to its own formation post");
    ASSERT_FLOAT_EQ(home.z, p->body.target_location.z, 1e-6f, "the return uses home geometry, not the stale target");
    ASSERT_FLOAT_EQ(WALK_SPEED * 3.0f / 5.0f, p->body.velocity.x, 1e-6f, "the homeward walk has the right direction");
    ASSERT_FLOAT_EQ(WALK_SPEED * 4.0f / 5.0f, p->body.velocity.z, 1e-6f, "the homeward walk has walking speed");
    for (int tick = 0; tick < 200; tick++) {
        simulate(m, ctx->state->field_positions, NO_FIELDER_ORDER);
    }
    ASSERT(vec3_distance_xz(&home, &p->body.location) <= TARGET_ACHIEVED_THRESHOLD, "and he walks all the way");
    ASSERT_EQ(0, p->motion.moving, "and stands there");
    cleanup_scenario(ctx);
    return TEST_PASSED;
}

// A loose ball lying in the open field, everybody else at his post.
static MatchSession* ball_lies_at(ScenarioContext* ctx, Vector3D at)
{
    MatchSession* m = ctx->state->match;
    initialize_referee_from_physical_state(ctx);
    m->ball = (BallInfo){.location = at, .holder = -1, .released_by = -1, .thrown_to = BASE_NONE, .visible = 1};
    m->catching.controlled_fielder = -1;
    return m;
}

static float metres_per_tick(const PlayerInfo* player)
{
    return hypotf(player->body.velocity.x, player->body.velocity.z);
}

// One man fetches the ball, whoever can have it first; each open base gets its soonest free man; nobody else runs
// about.
int test_one_man_fetches_the_ball_and_another_takes_his_base(void)
{
    ScenarioContext* ctx = create_scenario();
    const FieldPositions* field = ctx->state->field_positions;
    const Vector3D second = field->second_base_post;
    MatchSession* m = ball_lies_at(ctx, (Vector3D){second.x - 6.0f, BALL_RADIUS, second.z + 6.0f});
    move_fielders(m, field, NO_FIELDER_ORDER);

    const int chaser = m->catching.controlled_fielder;
    ASSERT(chaser != -1 && player_is_fielding(m, chaser), "the nearest fielder is sent after the ball");
    int covering[BASE_COUNT] = {0};
    int running = 0;
    for (int i = 0; i < TOTAL_PLAYERS; i++) {
        const PlayerInfo* p = &m->players[i];
        if (!player_is_fielding(m, i) || i == chaser || !p->motion.moving) continue;
        if (p->motion.running) running++;
        for (int b = BASE_FIRST; b < BASE_COUNT; b++) {
            const Vector3D guard = field_base_guard_point(field, (BaseID)b);
            if (vec3_distance_xz(&p->body.target_location, &guard) < 1e-4f) covering[b]++;
        }
    }
    ASSERT_EQ(1, covering[BASE_FIRST], "one man covers first base");
    ASSERT_EQ(1, covering[BASE_SECOND], "one man covers second base");
    ASSERT_EQ(1, covering[BASE_THIRD], "one man covers third base");
    ASSERT_EQ(3, running, "and nobody else runs");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

// How many men leave their places to stand in on `base` while its own man is ordered about at (x, z).
static int stand_ins(BaseID base, float x, float z, bool* on_the_base, int* ball_at)
{
    ScenarioContext* ctx = create_scenario();
    MatchSession* m = ctx->state->match;
    const FieldPositions* field = ctx->state->field_positions;
    const int man = m->fielding_posts.baseman[base];
    const Vector3D post = field_base_guard_point(field, base);
    m->players[man].body.location = (Vector3D){x, 0.0f, z};
    m->ball.holder = man;
    m->ball.location = m->players[man].body.location;
    m->catching.controlled_fielder = man;
    // Sent far out into the field: he has not left before he has left.
    move_fielders(m, field, (FielderOrder){man, {0.0f, 0.0f, -60.0f}});
    int coming = 0;
    for (int i = 0; i < TOTAL_PLAYERS; i++) {
        const PlayerInfo* p = &m->players[i];
        if (i == man || !player_is_fielding(m, i) || !p->motion.moving) continue;
        if (vec3_distance_xz(&p->body.target_location, &post) < 1e-4f) coming++;
    }
    *on_the_base = base_touched(field, base, x, z);
    *ball_at = get_ball_at_base_index(m, field);
    cleanup_scenario(ctx);
    return coming;
}

// One shape for every question: wherever a man on his base can burn a runner nobody stands in for him, and wherever
// he cannot somebody does. The rear of second base is as good as its front.
int test_a_base_is_covered_exactly_where_it_is_not_held(void)
{
    FieldPositions field;
    field_init_positions(&field);
    const Vector3D middle[BASE_COUNT] = {
        {0.0f, 0.0f, HOME_LINE_Z}, field.first_base, field.second_base, field.third_base
    };
    for (int base = BASE_HOME; base < BASE_COUNT; base++) {
        int held = 0;
        int left = 0;
        for (float dx = -6.0f; dx <= 6.0f; dx += 1.5f) {
            for (float dz = -6.0f; dz <= 6.0f; dz += 1.5f) {
                bool on_the_base;
                int ball_at;
                const int coming =
                    stand_ins((BaseID)base, middle[base].x + dx, middle[base].z + dz, &on_the_base, &ball_at);
                ASSERT_EQ(on_the_base, ball_at == base, "the law asks the same shape");
                ASSERT_EQ(!on_the_base, coming, "and so does the man who would stand in");
                if (on_the_base) held++;
                if (!on_the_base) left++;
            }
        }
        ASSERT(held > 0 && left > 0, "both sides of the edge were tried");
    }
    bool on_the_base;
    int ball_at;
    const int coming =
        stand_ins(BASE_SECOND, field.second_base.x - 0.8f, field.second_base.z - 2.6f, &on_the_base, &ball_at);
    ASSERT(on_the_base && ball_at == BASE_SECOND && coming == 0, "the rear of second base is second base");
    return TEST_PASSED;
}

// An order replaces one man's instinct for as long as it is given: the next man fetches the ball meanwhile, and a man
// let go of does the sensible thing again at once.
int test_an_order_replaces_the_instinct_while_it_is_given(void)
{
    ScenarioContext* ctx = create_scenario();
    MatchSession* m = ball_lies_at(ctx, (Vector3D){0.0f, BALL_RADIUS, -60.0f});
    const FieldPositions* field = ctx->state->field_positions;
    move_fielders(m, field, NO_FIELDER_ORDER);
    const int ordered = m->catching.controlled_fielder;
    const Vector3D to_the_ball = m->players[ordered].body.target_location;

    const Vector3D elsewhere = {-15.0f, 0.0f, -10.0f};
    move_fielders(m, field, (FielderOrder){ordered, elsewhere});
    ASSERT_FLOAT_EQ(elsewhere.x, m->players[ordered].body.target_location.x, 1e-6f, "he goes where he is told");
    int fetching = 0;
    for (int i = 0; i < TOTAL_PLAYERS; i++) {
        if (!player_is_fielding(m, i) || i == ordered || !m->players[i].motion.running) continue;
        if (vec3_distance_xz(&m->players[i].body.target_location, &m->ball.location) < 3.0f) fetching++;
    }
    ASSERT_EQ(1, fetching, "and the next man goes for the ball");

    move_fielders(m, field, NO_FIELDER_ORDER);
    ASSERT_FLOAT_EQ(
        to_the_ball.x, m->players[ordered].body.target_location.x, 1e-6f, "let go of, he turns back to the ball"
    );
    ASSERT_FLOAT_EQ(to_the_ball.z, m->players[ordered].body.target_location.z, 1e-6f, "at once");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

// Taking another man over names him, so saying it twice changes nothing, and it stops nobody.
int test_taking_a_fielder_over_is_repeat_safe_and_stops_nobody(void)
{
    ScenarioContext* ctx = create_scenario();
    MatchSession* m = ball_lies_at(ctx, (Vector3D){0.0f, BALL_RADIUS, -60.0f});
    simulate_frames(ctx, 5);
    const int first = m->catching.controlled_fielder;
    const int other = (first == 19) ? 20 : 19;
    float speed = metres_per_tick(&m->players[first]);

    for (int repeat = 0; repeat < 3; repeat++) {
        intent_push(
            &ctx->state->channels.catching,
            (IntentMessage){.kind = INTENT_TAKE_FIELDER, .as.take_fielder = {.index = player_slot(other)}}
        );
        simulate_frames(ctx, 1);
        ASSERT_EQ(other, m->catching.controlled_fielder, "the named man is taken over, however often he is named");
        ASSERT(metres_per_tick(&m->players[first]) > speed, "he runs on, faster and faster");
        speed = metres_per_tick(&m->players[first]);
    }

    give_ball_to_pitcher(ctx);
    const int holder = m->ball.holder;
    m->catching.controlled_fielder = holder;
    intent_push(
        &ctx->state->channels.catching,
        (IntentMessage){.kind = INTENT_TAKE_FIELDER, .as.take_fielder = {.index = player_slot(other)}}
    );
    simulate_frames(ctx, 1);
    ASSERT_EQ(holder, m->catching.controlled_fielder, "whoever has the ball is the one who is played");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

// The lukkari cannot be thrown to from his own side: whoever has walked the ball up to him hands it over.
int test_the_ball_is_handed_to_a_lukkari_within_arms_reach(void)
{
    ScenarioContext* ctx = create_scenario();
    MatchSession* m = ball_lies_at(ctx, (Vector3D){0.0f, BALL_RADIUS, -60.0f});
    const int lukkari = m->fielding_posts.baseman[BASE_HOME];
    const int carrier = 17;
    m->players[lukkari].body.location = m->players[lukkari].body.home_location;
    m->ball.holder = carrier;

    m->players[carrier].body.location = m->players[lukkari].body.location;
    m->players[carrier].body.location.x += 4.0f;
    move_fielders(m, ctx->state->field_positions, NO_FIELDER_ORDER);
    ASSERT_EQ(carrier, m->ball.holder, "from four metres away it is still his to throw");

    m->players[carrier].body.location.x -= 3.0f;
    move_fielders(m, ctx->state->field_positions, NO_FIELDER_ORDER);
    ASSERT_EQ(lukkari, m->ball.holder, "beside him he hands it over");
    ASSERT_EQ(lukkari, m->catching.controlled_fielder, "and control goes with the ball");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}
