#include "actions/fielder_movement.h"
#include "field.h"
#include "world.h"
#include "vector_math.h"
#include "actions/pitching_system.h" // pitch_is_being_delivered — the one honest reading of "a pitch is on"
#include <math.h>

/*
    fielder_movement.c — the controlled fielder's walk.

    One engine behaviour, one destination. Every producer — human, AI, scripted, one day a peer —
    declares a point and this walks the fielder to it at fielder_run_speed(player), orienting along
    the path and handing a carried ball the same velocity. The producer never says "start", "stop",
    "north" or "now": it says where, and re-saying where is a no-op.
*/

// Gentle athleticism centered on RUN_SPEED at attributes.speed == 3 (±4% across 1..5), keeping
// controlled fielders strictly slower than base runners (0.14..0.17). Unset speed (<= 0) yields
// exact RUN_SPEED for synthetic test fixtures.
float fielder_run_speed(const PlayerInfo* player)
{
    int attr = player->attributes.speed;
    if (attr <= 0) return RUN_SPEED;
    if (attr < 1) attr = 1;
    if (attr > 5) attr = 5;
    return RUN_SPEED * (1.0f + 0.02f * (float)(attr - 3));
}

// Whether the engine may move the controlled fielder's feet at all this tick.
//
// These are physical claims on the fielder, not rules of pesäpallo, and they belong here rather than
// at the INGEST gate for a reason worth stating: they hold whoever declared what. A fielder mid-throw
// stays put even if nobody declared anything this tick, so the suppression has to live where the
// walking happens; asking the same questions at the gate as well would be two homes for one rule,
// and two homes drift. The gate asks the one question that IS about the message — whether there is a
// controlled fielder to send anywhere at all.
//
// The pitch clause is deliberate engine behaviour, not §31: the rulebook's fielders-in-bounds
// requirement is about where fielders are standing when the ball leaves the hand, and this engine
// makes no positioning check at all. Holding the fielders still through a
// pitch is a design decision of this game, and calling it §31 would be exactly the silent
// interpretation the rules work is trying to end.
static int controlled_fielder_may_walk(const MatchSession* match)
{
    if (match->catching.controlled_fielder == -1) return 0;
    // A gathered throw owns the thrower's feet until the ball leaves the hand.
    if (match->catching_action.kind == CATCHING_ACTION_THROWING) return 0;
    // Fielders hold their positions while a pitch is in progress — its windup included.
    if (pitch_is_being_delivered(match)) return 0;
    if (match->players[match->catching.controlled_fielder].fielding.throw_recovery_ticks != 0) return 0;
    return 1;
}

void update_controlled_fielder_movement(MatchSession* match)
{
    if (match->catching.controlled_move_target_active == 0) return;
    if (!controlled_fielder_may_walk(match)) return;
    // A destination belongs to the fielder it was given to. Control can pass mid-walk — a catch
    // hands it to whoever took the ball — and the newcomer has not been told anything yet.
    if (match->catching.controlled_move_target_for != match->catching.controlled_fielder) return;

    int index = match->catching.controlled_fielder;
    PlayerInfo* player = &match->players[index];

    float dx = match->catching.controlled_move_target.x - player->body.location.x;
    float dz = match->catching.controlled_move_target.z - player->body.location.z;

    // Arrival is adjudicated here and nowhere else. following_target is the AUTO-movers' arrival
    // machinery in SIMULATE (runners on their paths, ranked fielders chasing a ball); a
    // player that was auto-chasing a moment before it became the controlled one would otherwise be
    // walked by one mover and stopped by another, on two different notions of "there".
    player->motion.following_target = 0;

    if (vec3_is_small_enough_circle_xz(dx, dz, TARGET_ACHIEVED_THRESHOLD)) {
        // Already standing on it: nothing to do, and doing nothing is the point. This branch is what
        // makes a restated destination a no-op rather than a fresh departure.
        if (player->motion.moving == 1) {
            vec3_set_xz(&player->body.velocity, 0.0f, 0.0f);
            player->motion.moving = 0;
            player->motion.sync_previous_location = 1;
            record_player_activity(&player->events, PLAYER_ACTIVITY_CONTROLLED_ARRIVAL, false);
            // A carried ball comes to rest with its carrier.
            match->ball.needs_move_update = 1;
        }
        return;
    }

    float norm = (float)sqrt(dx * dx + dz * dz);
    if (norm < EPSILON) norm = 1.0f;

    // Facing along the path. For a fielder NOT carrying the ball, body_step.c turns this toward
    // the ball again later in the same frame — the override the key-driven path lived under too, kept
    // unchanged here.
    player->body.orientation.x = dx;
    player->body.orientation.z = dz;

    const float speed = fielder_run_speed(player);
    vec3_set_xz(&player->body.velocity, dx * speed / norm, dz * speed / norm);
    // Only a raised needs_move_update hands the carrier's velocity to the ball it is holding.
    match->ball.needs_move_update = 1;

    record_player_activity(&player->events, PLAYER_ACTIVITY_CONTROLLED_RUNNING, player->motion.moving == 0);

    // An interruption leaves the destination standing, so movement resumes on the next tick.
    if (player->motion.moving == 0) {
        player->motion.moving = 1;
    }
}
