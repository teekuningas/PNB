#include <math.h>
#include "all_sims.h"
#include "player_view.h"
#include "season.h"
#include "sim_harness.h"
#include "test_helpers.h"
#include "world.h"

// A person on foot is seen to be on foot. The engine moves a body and announces what he does, and the client draws only
// what was announced, so a walk nobody announced is drawn as a man standing who slides over the grass. Whole matches,
// because the ways to walk off, to come home and to turn a corner are many.
#define BODIES_WATCHED_TICKS 60000L
#define ON_FOOT 0.02f // metres in a tick; the slowest walk is well over it
#define SET_DOWN 0.5f // and more than anybody runs: he was put somewhere, not walked

typedef enum { GAIT_NONE = 0, GAIT_WALK, GAIT_RUN } Gait;

static Gait gait_drawn(PlayerAnimationModel model)
{
    switch (model) {
    case PLAYER_ANIM_WALK_NO_BALL:
    case PLAYER_ANIM_WALK_WITH_BALL:
    case PLAYER_ANIM_WALK_BARE:
        return GAIT_WALK;
    case PLAYER_ANIM_RUN_NO_BALL:
    case PLAYER_ANIM_RUN_WITH_BALL:
    case PLAYER_ANIM_RUN_BARE:
        return GAIT_RUN;
    default:
        return GAIT_NONE;
    }
}

int test_a_moving_body_is_seen_to_move(void)
{
    GameSetup setup;
    sim_make_normal_setup(&setup, 0, 5, CONTROL_AI, CONTROL_AI);
    SimGame* g = sim_create(&setup, 0xB0D1E5u);
    ASSERT_NOT_NULL(g, "sim_create returned NULL");
    const MatchSession* m = g->state->match;
    PlayerView view;
    player_view_init(&view, m);
    Vector3D was[TOTAL_PLAYERS];
    for (int i = 0; i < TOTAL_PLAYERS; i++) {
        was[i] = m->players[i].body.location;
    }

    long walked_off = 0;
    long fielders_moved = 0;
    while (g->frame < BODIES_WATCHED_TICKS && sim_tick(g)) {
        player_view_after_tick(&view, &g->state->tick_facts);
        for (int i = 0; i < TOTAL_PLAYERS; i++) {
            const PlayerInfo* p = &m->players[i];
            const float dx = p->body.location.x - was[i].x;
            const float dz = p->body.location.z - was[i].z;
            const float metres = hypotf(dx, dz);
            was[i] = p->body.location;
            // The tick he stops in still moved him.
            if (metres < ON_FOOT || metres > SET_DOWN || !p->motion.moving) continue;

            if (player_is_fielding(m, i)) {
                // The lukkari steps aside from the plate inside his pitch-release follow-through pose.
                if (i == m->fielding_posts.baseman[BASE_HOME] && view.players[i].model == PLAYER_ANIM_PITCH_THROW) {
                    continue;
                }
                ASSERT_EQ(
                    p->motion.running ? GAIT_RUN : GAIT_WALK, gait_drawn(view.players[i].model),
                    "fielder drawn as he goes"
                );
                if (m->return_play.kind == RETURN_NONE &&
                    !(m->catching_action.kind == CATCHING_ACTION_THROWING && i == m->ball.holder)) {
                    fielders_moved++;
                    const Vector3D* faces = &p->body.orientation;
                    const Vector3D* going = &p->body.velocity;
                    ASSERT(faces->x * going->x + faces->z * going->z > 0.0f, "fielder looks where he is going");
                }
                continue;
            }

            const PlayerUnitState state = p->batting.presence.state;
            const bool off_the_field =
                state == PLAYER_STATE_OUT || state == PLAYER_STATE_WOUNDED || state == PLAYER_STATE_SCORED;
            const bool runs_the_bases = state == PLAYER_STATE_RUNNING || state == PLAYER_STATE_ADVANCING_FREELY;
            if (i / ROSTER_SIZE != m->batting_team || !(off_the_field || runs_the_bases)) continue;
            ASSERT_EQ(p->motion.running ? GAIT_RUN : GAIT_WALK, gait_drawn(view.players[i].model), "drawn as he goes");
            if (!off_the_field || m->return_play.kind != RETURN_NONE) continue;
            walked_off++;
            const Vector3D* faces = &p->body.orientation;
            const Vector3D* going = &p->body.velocity;
            ASSERT(faces->x * going->x + faces->z * going->z > 0.0f, "and he looks where he is going");
        }
    }
    ASSERT(walked_off > 1000, "enough men were out, wounded or home for this to mean something");
    ASSERT(fielders_moved > 10000, "enough fielders shifted posts and chased balls for this to mean something");
    sim_destroy(g);
    return TEST_PASSED;
}
