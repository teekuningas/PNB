#include "throwing_system.h"
#include "field.h"
#include "intents.h"
#include "world.h"
#include "ball_flight.h"
#include "ball_physics.h"
#include "player_motion.h"
#include "fielder_behaviours.h"
#include <math.h>

// A dropped ball leaves the hand at 1.2 m/s forward and as much up: just enough to be seen let go.
#define DROP_SPEED 0.024f
// Steepest rise-per-metre for an athletic field throw (~14.0 deg): carries crisply across the infield and mid-outfield,
// while weak or very deep throws cap here and arrive naturally on a bounce (pomppuheitto) instead of lobbing sky-high.
#define THROW_ATHLETIC_LOFT 0.25f

Vector3D throw_target_point(const FieldPositions* fieldPositions, BaseID base)
{
    switch (base) {
    case BASE_FIRST:
        return fieldPositions->first_base_post;
    case BASE_SECOND:
        return fieldPositions->second_base_post;
    case BASE_THIRD:
        return fieldPositions->third_base_post;
    case BASE_HOME:
    default:
        return fieldPositions->pitcher;
    }
}

// The line from the ball-holder to `base`, unnormalized: what a throw there would travel along.
static Vector3D line_to_base(const MatchSession* match, const FieldPositions* fieldPositions, BaseID base)
{
    Vector3D target = throw_target_point(fieldPositions, base);
    const Vector3D* from = &match->players[match->ball.holder].body.location;
    return (Vector3D){.x = target.x - from->x, .y = 0.0f, .z = target.z - from->z};
}

static float horizontal_length(Vector3D v)
{
    return (float)sqrt(v.x * v.x + v.z * v.z);
}

// May a throw to `base` begin in the world as it stands? Asked by the INGEST gate of a declared target:
// nothing else is being done with the ball, somebody is holding it, and they are not already standing on
// the base they would throw to.
Permission throw_may_begin(const MatchSession* match, const FieldPositions* fieldPositions, BaseID base)
{
    if (match->catching_action.kind != CATCHING_ACTION_NONE) {
        return (Permission){0, RULE_CATCHING_ACTION_IN_PROGRESS};
    }
    if (match->ball.holder == -1) {
        return (Permission){0, RULE_THROW_NEEDS_BALL_IN_HAND};
    }
    if (horizontal_length(line_to_base(match, fieldPositions, base)) <= THROW_TO_BASE_DISTANCE) {
        return (Permission){0, RULE_THROW_TARGET_TOO_CLOSE};
    }
    return (Permission){1, RULE_NONE};
}

// Begin the engine-owned windup for a throw toward `base`: latch the line to the target, stop and orient
// the thrower, and start the deterministic clock. The gate has already established that it may begin; the
// gather animation follows the clock downstream.
static void begin_throw_windup(MatchSession* match, const FieldPositions* fieldPositions, BaseID base)
{
    int thrower = match->ball.holder;
    ThrowWindup windup = {.target = base, .direction = line_to_base(match, fieldPositions, base)};
    windup.distance = horizontal_length(windup.direction);

    // Stop the thrower if moving — the gather animation has no foot movement.
    if (match->players[thrower].motion.moving == 1) {
        stop_movement(match->players, thrower);
    }
    record_player_activity(&match->players[thrower].events, PLAYER_ACTIVITY_THROW_BEGUN, true);
    // Avoid twitching if a move key is still down while the thrower can't move.
    match->players[thrower].motion.sync_previous_location = 1;
    // Face the target base.
    match->players[thrower].body.orientation.x = windup.direction.x;
    match->players[thrower].body.orientation.z = windup.direction.z;

    match->catching_action = (CatchingAction){.kind = CATCHING_ACTION_THROWING, .timer = 0, .as.throw = windup};
}

// Launch the ball toward the latched base with the DECLARED power — a trusted value (the AI's strategy, or
// the human's charge-widget sample), never a live meter or the engine clock. The action resolves here: the
// record is zeroed, which is the engine's "this one is done".
static void throw_release(MatchSession* match)
{
    ThrowWindup windup = match->catching_action.as.throw;
    match->catching_action = (CatchingAction){0};
    if (match->ball.holder == -1) {
        return;
    }
    float power = windup.power;
    if (power < 0.0f) power = 0.0f;
    if (power > 1.0f) power = 1.0f;

    record_player_activity(&match->players[match->ball.holder].events, PLAYER_ACTIVITY_THROW_RELEASED, true);
    match->players[match->ball.holder].fielding.throw_recovery_ticks = THROW_RECOVERY_TICKS;

    const PlayerInfo* thrower = &match->players[match->ball.holder];
    const Vector3D from = match->ball.location;
    const Vector3D hands = {from.x + windup.direction.x, BALL_HEIGHT_WITH_PLAYER, from.z + windup.direction.z};
    const Vector3D velocity =
        ball_throw_velocity(from, hands, throw_speed(power, thrower->attributes.power), THROW_ATHLETIC_LOFT);
    // The flight is a throw to that base, which keeps the baseman there from wandering out to meet it,
    // and released_by prevents the thrower from catching it right out of his own hand.
    launch_thrown_ball(&(match->ball), velocity, match->ball.holder, windup.target);
    // Trigger fielder selection update after throw
    request_chase_replan(match, CHASE_REPLAN_AND_HAND_OVER);
    // set running flag to 0 so that orientation will change
    if (match->catching.controlled_fielder != -1) {
        match->players[match->catching.controlled_fielder].motion.running = 0;
    }
    // set control to -1 (the change key is the same as the throw key) — let chase replanning handle
    // player changing.
    match->catching.controlled_fielder = -1;
}

void advance_throw_recovery(FieldingPlayerState* fielding)
{
    if (fielding->throw_recovery_ticks > 0) fielding->throw_recovery_ticks--;
}

// The throw actualizer — the single engine entry point, the throw's counterpart of the pitch's. A declared
// target begins the gather (the gate has already established that it may); a declared power, whenever it arrives, is
// held on it; and the ball leaves once the power is known and the windup for that power has elapsed. ONE rule for both
// producers: the AI declares both values at once, so its clock starts with the power known; a human declares the target
// first, so the gather runs WHILE it picks power on its own meter and the release usually follows the
// moment the power arrives. The client never commands the release instant; the engine owns it.
void update_throw_actualization(MatchSession* match, const FieldPositions* fieldPositions, const ThrowValues* declared)
{
    CatchingAction* action = &match->catching_action;

    // The gate has settled what these may do: a target only when nothing else is in progress, a power
    // only while a throw is gathering or begins this tick.
    if (declared->target_declared) {
        begin_throw_windup(match, fieldPositions, declared->target);
    }
    if (declared->power_declared) {
        action->as.throw.powered = 1;
        action->as.throw.power = declared->power;
    }
    if (declared->target_declared)
        return; // never begin and release in the same frame — the windup is at least one tick

    if (action->kind == CATCHING_ACTION_THROWING) {
        action->timer++;
        if (action->as.throw.powered) {
            if (action->timer >= throw_windup_total_frames(action->as.throw.power)) {
                throw_release(match);
            }
        } else if (action->timer > THROW_WINDUP_MAX_FRAMES) {
            // No power yet: keep the gather arc resting fully wound while the human is still choosing.
            action->timer = THROW_WINDUP_MAX_FRAMES;
        }
    }
}

void drop_ball(MatchSession* match)
{
    // there is a possibility to drop ball if to the ground if you want. it could be convenient when
    // you want a baserunner to be able to get safe from a base for some strategical reason.
    //
    // This is the actualization only. Whether the drop was allowed at all — somebody is holding the
    // ball, and neither a throw nor a pitch has a claim on it — was decided once, at the INGEST gate,
    // against the world at the top of this tick; nothing between there and here can have taken the
    // ball away, since that would need the very throw the gate refuses to drop through. Re-asking the
    // question here would be a second home for one rule, and the two homes drift.
    float norm;
    float dx;
    float dz;

    // players' movement will be stopped when doing this, similar to throwing.
    if (match->players[match->ball.holder].motion.moving == 1) {
        stop_movement(match->players, match->ball.holder);
    }
    record_player_activity(&match->players[match->ball.holder].events, PLAYER_ACTIVITY_BALL_DROPPED, false);
    // and then just set a little upward-forward -directed value for ball so that we'll see the dropping
    dx = match->players[match->ball.holder].body.orientation.x;
    dz = match->players[match->ball.holder].body.orientation.z;
    norm = (float)sqrt(dx * dx + dz * dz);
    if (norm < EPSILON) norm = 1.0f;
    dx = dx / norm;
    dz = dz / norm;
    Vector3D velocity = {dx * DROP_SPEED, DROP_SPEED, dz * DROP_SPEED};
    // launch the dropped ball with released_by set so the dropper cannot catch it before it hits ground
    launch_dropped_ball(&(match->ball), velocity, match->ball.holder);
    // Trigger fielder selection update after drop
    request_chase_replan(match, CHASE_REPLAN_AND_HAND_OVER);
}
