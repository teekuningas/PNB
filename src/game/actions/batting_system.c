#include "actions/batting_system.h"
#include "actions_pure/pitching_physics.h"
#include "field.h"
#include "tick_outputs.h"
#include "rules_state.h"
#include "world.h"
#include "player_motion.h"
#include "runner_paths.h"
#include "vector_math.h"
#include "ball_flight.h"
#include "ball_catch.h"
#include "actions/pitching_system.h"
#include "actions_pure/batting_physics.h"
#include "actions_pure/swing_geometry.h"
#include "ball_physics.h"
#include <math.h>
#include "base_control.h"
#include "rules_pure/player_utils.h"

// How the batter's body takes this swing: a full swing, a bunt, or no swing at all.
typedef enum { BATTING_MODE_SWING = 0, BATTING_MODE_BUNT = 1, BATTING_MODE_STOP = 2 } BattingMode;

// The batting actualizer's own constants (the arc constants live in the header — the aim widget
// nudges its cursor across the same arc at the same rate).
#define GENERIC_BATTER_ADVANCE_SPEED_CONSTANT 0.7f

#define SWING_PREPARATION_TICKS 60
#define SWING_RECOVERY_TICKS 42
#define BUNT_THRESHOLD 20

#define BUNT_ADVANCE 1.0f
#define SWING_ADVANCE 0.5f
#define SPREAD_ADVANCE 0.3f

#define BATTER_ANGLE_FIX (2 * PI / 4)

void init_batting_system(MatchSession* match)
{
    match->at_bat.flight_frame = 0;
    match->at_bat.flight_clock_running = 0;
    match->at_bat.swing = (SwingActualization){0};
    match->at_bat.swing.contact_frame = -1;
    match->at_bat.arc_angle = 0;
    match->at_bat.step_in_speed = 0;
    match->at_bat.step_in = 0;
    match->at_bat.step_in_limit = 0;
    match->at_bat.swing_stopped = 0;
    match->at_bat.swing_started = 0;
    match->at_bat.pose_dirty = 0;
}

int batter_stands_ready(const AtBat* at_bat)
{
    return at_bat->cycle == BATTING_CYCLE_ARRIVED || at_bat->cycle == BATTING_CYCLE_AWAITING_PITCH;
}

int batting_cycle_is_open(const AtBat* at_bat)
{
    return at_bat->cycle == BATTING_CYCLE_AWAITING_PITCH || at_bat->cycle == BATTING_CYCLE_FACING_PITCH;
}

// §27 — a named player takes the bat ("asettuu lyömään"), if the seat is free.
//
// WHO may be seated was already settled by the INGEST gate against §27, §12 and §7. What is left
// here is the one thing the gate deliberately did not ask: whether the seat is physically free. A
// batter who has set off keeps safety at home until he is established elsewhere or the ball comes
// home, so for some frames — measured at 54 in bug #9 — the plate is empty while its safety is not.
// Seating over that produced a base controlled by one player and occupied by another.
//
// It is a claim on a body, not a fact about the message: it holds whether or not anyone declared
// anything this tick, so putting it at the gate would only mean the same question asked twice. The
// producer is not told to wait and does not need to be — it restates its choice while the decision
// is open, so the seating simply happens on the first tick it can.
void seat_batter(MatchSession* match, const RefereeState* referee, const FieldPositions* fieldPositions, int index)
{
    if (match->offers.batter_seat != 1) return;
    if (get_base_controller(match, referee, BASE_HOME) != -1) return;
    // No range check: an index that is not a player never reaches here, because the drain treats one
    // as a malformed message and fails the frame. A guard here could not fire, and a guard that
    // cannot fire reads exactly like a guard that never has (bug #9).

    Vector3D target;
    // The decision is made and, per §27, is not revisited: "Lyömään asettunutta pelaajaa ei voi
    // vaihtaa pois lyömästä."
    match->offers.batter_seat = 0;

    // new batting team player on the field.
    // has base of zero, is on base and original base is zero too.
    match->players[index].batting.presence.base_id = BASE_HOME;
    match->players[index].batting.presence.state = PLAYER_STATE_AT_BAT;

    // Event-driven: Signal referee that a new batter has entered
    // This triggers strike/ball/§32 reset and safety initialization (referee.c)
    match->events.batter_entered = 1;

    // just set default values so that the player can have a fresh start at
    // the field.
    match->players[index].path.going_forward = 0;
    match->players[index].path.waypoint = 0;
    // if he is a (unused) joker player, mark him as used.
    // The referee spends the joker (half_inning.jokers_left) on the batter_entered event.
    if (match->players[index].batting.joker == JOKER_AVAILABLE) {
        match->players[index].batting.joker = JOKER_USED;
    }
    // move player to default batter ready position
    target.x = (float)(fieldPositions->pitch_plate.x + cos(ZERO_BATTING_ANGLE) * BATTING_RADIUS);
    target.z = (float)(fieldPositions->pitch_plate.z - sin(ZERO_BATTING_ANGLE) * BATTING_RADIUS);
    // move to target can take care of the rest.
    move_to_target(match->players, index, &target);
}

// Is there a pitch to swing at, and has this swing not already been resolved? The whole of the
// ordering that the deleted phase machine used to carry, as one question over durable world state.
//
// The power window opens at the WINDUP and not at the release, which is what makes the four-beat
// dance legal: the batter loads while the pitcher is still crouching, reading the crouch and nothing
// else. That is information the actualized world makes physical, never a message — the pitcher's
// declared power is not readable from here and must not become so.
int swing_may_be_declared(const MatchSession* match)
{
    if (!batting_cycle_is_open(&match->at_bat)) return 0; // nobody is at the plate swinging
    // There has to be a pitch on its way — the windup or the flight. The two-human soak caught this
    // asked of the old `pitch_state == WINDUP`, which was wrong from the second pitch of every
    // half-inning onward and cost the batter his entire power beat: declarable in 87 of the first
    // windup's 87 frames, and in 0 of 87 on every windup after it.
    if (!pitch_is_being_delivered(match)) return 0;
    if (match->at_bat.swing_stopped == 1) return 0; // withdrawn, or never begun
    // Spent: the bat has already met the ball. Asked of THIS swing's own record of it and not of the
    // referee's bat_outcome, which is the correction the sim caught. bat_outcome is sticky and
    // survives into the next pitch's windup, so a gate consulting it refused every power a batter
    // tried to commit during a crouch — and let the elevation through once the flight had cleared
    // it. Eleven pitches in twelve went unswung at, and the eleven looked like a batting problem
    // rather than a stale read. The rule that came out of that: a producer-facing gate must not
    // consult state that outlives the play it describes.
    //
    // The actualizer sets this at the instant it fires and reads the same field to refuse a second
    // firing, so the question has ONE answer rather than two that happen to agree.
    if (match->at_bat.swing.consumed) return 0;
    return 1;
}

// The shape the body should be making, given what has been declared so far. Called every frame while
// the batter is live, so a power that arrives after the animation has visibly begun re-shapes it
// mid-motion rather than being ignored — the animation follows the declaration, never gates it.
//
// NOTHING DECLARED IS ITS OWN SHAPE, and it is spread hands rather than a swing. The default used to
// be a full swing, so a batter who had said nothing wound up and swung at the ball anyway, and only
// on the contact frame — after the motion was already committed — did the engine's backstop conclude
// there had been no swing and spread his hands. Read as a gesture it was a lie: the body claimed a
// decision the producer had never made. Read against this function's own first line, it was simply
// wrong — the shape is supposed to follow what has been declared, and what had been declared was
// nothing.
//
// It costs nothing to say so, because this is re-asked every frame: a batter stands ready, and the
// instant a power arrives — during the crouch, or late in the flight — he takes the swing or the
// bunt. The backstop at contact still records the DECISION (swing_stopped, so the referee judges
// the pitch on where it landed rather than on a swing that never came); this only decides what the
// body does while the decision is still open, which is a different question with a different owner.
static BattingMode swing_shape(const MatchSession* match)
{
    if (match->at_bat.swing_stopped == 1) return BATTING_MODE_STOP;
    if (!match->at_bat.swing.power_active) return BATTING_MODE_STOP;
    if (match->at_bat.swing.power < SWING_BUNT_MAX_POWER) return BATTING_MODE_BUNT;
    return BATTING_MODE_SWING;
}

static float advance_for_shape(BattingMode shape)
{
    if (shape == BATTING_MODE_BUNT) return BUNT_ADVANCE; // the bunt needs the body nearer the ball
    if (shape == BATTING_MODE_STOP) return SPREAD_ADVANCE; // hands spread, barely a step
    return SWING_ADVANCE;
}

// Actualize the stroke and its physical step-in limit. The client chooses its animation from
// the published activity; no model or clip value enters the engine.
//
// They used to be set in three, and the third only set two of them — which is how a withdrawal came
// to stop the swing everywhere except on screen. There was a `batting_mode` field holding the shape,
// stop_the_swing assigned it directly, and the re-shape below applied the model only
// `if (shape != batting_mode)` — so it found them already equal and left the bat swinging. The state
// was right, the rules were right, and the player watched himself swing at a ball he had just called
// off.
//
// The field is gone. Nothing ever read it except that guard, so it was a cache of a pure function of
// the declaration that could disagree with the declaration — and the one time it did, it cost the
// withdrawal its whole visible effect. The shape is derived, not cached as persistent physical state.
static void apply_shape(MatchSession* match, int batterIndex, BattingMode shape, bool started)
{
    match->at_bat.step_in_limit = advance_for_shape(shape);
    if (batterIndex != -1) {
        PlayerActivity activity = PLAYER_ACTIVITY_SWINGING;
        if (shape == BATTING_MODE_BUNT) activity = PLAYER_ACTIVITY_BUNTING;
        if (shape == BATTING_MODE_STOP) activity = PLAYER_ACTIVITY_WITHDRAWING;
        record_player_activity(&match->players[batterIndex].events, activity, started);
    }
}

// Withdraw the swing: the bat is not coming, so there is nothing to miss with. Reached by an explicit
// INTENT_SWING_PASS — the "väärä!" call, which is worth a ball where a swing and a miss is worth a
// strike — or by the engine's own backstop at contact when a producer simply never declared a power.
//
// It records the FACT and nothing else. Everything the body does about it is derived from that fact
// by swing_shape/apply_shape, on this frame and every frame after, which is what stops the two from
// disagreeing about whose job the animation was.
static void stop_the_swing(MatchSession* match)
{
    match->at_bat.swing_stopped = 1;
}

// Walk the batter along his aim arc and step-in, updating circle pose and orientation when dirty.
static void advance_batter_walk_and_pose(
    MatchSession* match, const FieldPositions* fieldPositions, int batterIndex, int aimDeclared, float aim
)
{
    if (aimDeclared) {
        float target = aim;
        if (target > BATTER_ANGLE_LIMIT) target = BATTER_ANGLE_LIMIT;
        if (target < -BATTER_ANGLE_LIMIT) target = -BATTER_ANGLE_LIMIT;

        float delta = target - match->at_bat.arc_angle;
        if (delta > BATTER_ANGLE_SPEED_CONSTANT) {
            delta = BATTER_ANGLE_SPEED_CONSTANT;
        } else if (delta < -BATTER_ANGLE_SPEED_CONSTANT) {
            delta = -BATTER_ANGLE_SPEED_CONSTANT;
        }
        if (delta != 0.0f) {
            match->at_bat.arc_angle += delta;
            match->at_bat.pose_dirty = 1;
        }
    }
    if (match->at_bat.step_in_speed != 0 &&
        match->at_bat.step_in + match->at_bat.step_in_speed < match->at_bat.step_in_limit) {
        match->at_bat.step_in += match->at_bat.step_in_speed;
        match->at_bat.pose_dirty = 1;
    }
    if (match->at_bat.pose_dirty == 0 && batterIndex != -1) {
        match->players[batterIndex].motion.sync_previous_location = 1;
    }
    if (match->at_bat.pose_dirty == 1 && batterIndex != -1) {
        vec3_set_xz(
            &(match->players[batterIndex].body.previous_location), match->players[batterIndex].body.location.x,
            match->players[batterIndex].body.location.z
        );
        vec3_set_xz(
            &(match->players[batterIndex].body.location),
            (float)(fieldPositions->pitch_plate.x +
                    cos(ZERO_BATTING_ANGLE + match->at_bat.arc_angle) * (BATTING_RADIUS * (1 - match->at_bat.step_in))),
            (float)(fieldPositions->pitch_plate.z -
                    sin(ZERO_BATTING_ANGLE + match->at_bat.arc_angle) * (BATTING_RADIUS * (1 - match->at_bat.step_in)))
        );
        const float dx = fieldPositions->pitch_plate.x - match->players[batterIndex].body.location.x;
        const float dz = fieldPositions->pitch_plate.z - match->players[batterIndex].body.location.z;
        const float dx2 = (float)(cos(BATTER_ANGLE_FIX) * dx - sin(BATTER_ANGLE_FIX) * dz);
        const float dz2 = (float)(sin(BATTER_ANGLE_FIX) * dx + cos(BATTER_ANGLE_FIX) * dz);
        vec3_set_xz(&(match->players[batterIndex].body.orientation), dx2, dz2);
        match->at_bat.pose_dirty = 0;
    }
}

// Latch the pitch's contact frame on release, begin the stroke preparation in time for contact, and
// re-derive the body's shape from whatever power/withdrawal is currently declared.
static void advance_swing_clock(MatchSession* match, int batterIndex)
{
    if (!match->ball.pitch_in_flight) return;

    if (match->at_bat.flight_clock_running == 0) {
        match->at_bat.flight_clock_running = 1;
    }
    if (match->at_bat.swing.contact_frame < 0) {
        match->at_bat.swing.contact_frame = ball_ticks_to_fall_to(match->ball, BAT_CONTACT_HEIGHT);
        match->at_bat.cycle = BATTING_CYCLE_FACING_PITCH;
    }
    if (match->at_bat.swing_started == 0 && batterIndex != -1 &&
        match->at_bat.flight_frame > match->at_bat.swing.contact_frame - SWING_PREPARATION_TICKS) {
        match->at_bat.swing_started = 1;
        apply_shape(match, batterIndex, swing_shape(match), true);
        match->at_bat.step_in_speed = (float)GENERIC_BATTER_ADVANCE_SPEED_CONSTANT / SWING_PREPARATION_TICKS;
    }
    if (match->at_bat.swing_started == 1 && batterIndex != -1) {
        apply_shape(match, batterIndex, swing_shape(match), false);
    }
}

// At the contact frame, consume the swing (hit, miss, or silent pass) and launch the ball + armed runners;
// after follow-through recovery, close the cycle and walk the batter back to the ready spot.
static void resolve_swing_contact(
    MatchSession* match, const RefereeState* referee, const FieldPositions* fieldPositions, int batterIndex
)
{
    if (match->at_bat.swing.contact_frame < 0) return;

    if ((match->at_bat.flight_frame > match->at_bat.swing.contact_frame + SWING_RECOVERY_TICKS) &&
        batting_cycle_is_open(&match->at_bat)) {
        match->at_bat.cycle = BATTING_CYCLE_CLOSED;
        if (batterIndex != -1) {
            Vector3D target = {
                (float)(fieldPositions->pitch_plate.x + cos(ZERO_BATTING_ANGLE) * BATTING_RADIUS),
                0.0f,
                (float)(fieldPositions->pitch_plate.z - sin(ZERO_BATTING_ANGLE) * BATTING_RADIUS),
            };
            move_to_target(match->players, batterIndex, &target);
        }
        return;
    }

    if (match->at_bat.flight_frame < match->at_bat.swing.contact_frame) return;

    if (match->at_bat.swing.power_active == 0) {
        stop_the_swing(match);
    }
    if (match->at_bat.swing_stopped != 0 || match->at_bat.swing.consumed != 0) return;

    match->at_bat.swing.consumed = 1;
    if (match->ball.location.x >= BALL_MAX_OFFSET || match->ball.location.x <= -BALL_MAX_OFFSET) {
        match->events.ball_missed_by_bat = 1;
        return;
    }

    const float off_level = swing_loft_off_level(
        match->at_bat.swing.vertical_active ? match->at_bat.swing.vertical : 0.0f, match->ball.velocity.y
    );
    if (fabsf(off_level) > SWING_LOFT_LIMIT) {
        match->events.ball_missed_by_bat = 1;
        return;
    }
    if (batterIndex == -1) return;

    // The arc is walked in half the angle the ball leaves at, covering the whole field and a bit over.
    const Vector3D velocity = batted_ball_velocity(
        -2.0f * match->at_bat.arc_angle, SWING_LEVEL_LOFT + off_level,
        hit_speed(match->at_bat.swing.power, match->players[batterIndex].attributes.power)
    );
    launch_batted_ball(&(match->ball), velocity, FIELDERS_REACTION_TICKS);
    match->events.ball_hit_by_bat = 1;

    for (BaseID base = BASE_HOME; base < BASE_COUNT; base++) {
        send_armed_runner(match, referee, fieldPositions, base);
    }
}

void update_batting(
    MatchSession* match, const RefereeState* referee, const FieldPositions* fieldPositions, int aimDeclared, float aim,
    int passDeclared
)
{
    int batterIndex = get_active_batter_index(match);

    // One swing per pitch, cleared before the cycle opens so a power declared during a windup is never wiped.
    if (!batting_cycle_is_open(&match->at_bat)) {
        match->at_bat.swing = (SwingActualization){0};
        match->at_bat.swing.contact_frame = -1;
    }

    int opens_now = 0;
    if (match->at_bat.cycle == BATTING_CYCLE_ARRIVED && !match->ball.pitch_in_flight) {
        match->at_bat.cycle = BATTING_CYCLE_AWAITING_PITCH;
        opens_now = 1;
    }
    if (passDeclared) {
        stop_the_swing(match);
    }
    if (!batting_cycle_is_open(&match->at_bat)) return;

    if (match->at_bat.flight_clock_running == 1) {
        match->at_bat.flight_frame += 1;
    }
    if (opens_now) {
        match->at_bat.step_in_limit = SWING_ADVANCE;
        match->at_bat.arc_angle = 0.0f;
        match->at_bat.step_in = 0.0f;
        match->at_bat.step_in_speed = 0.0f;
        match->at_bat.swing_started = 0;
        match->at_bat.flight_frame = 0;
        match->at_bat.flight_clock_running = 0;
        match->at_bat.swing_stopped = 0;
        match->at_bat.pose_dirty = 1;
        if (batterIndex != -1) {
            match->players[batterIndex].motion.sync_previous_location = 1;
        }
    }

    advance_batter_walk_and_pose(match, fieldPositions, batterIndex, aimDeclared, aim);
    advance_swing_clock(match, batterIndex);
    resolve_swing_contact(match, referee, fieldPositions, batterIndex);
}

void prepare_batter(MatchSession* match)
{
    int batterIndex = get_active_batter_index(match);
    if (batterIndex != -1) {
        record_player_activity(&match->players[batterIndex].events, PLAYER_ACTIVITY_BATTER_READY, false);
        // He has arrived: the pitch may come, and the cycle opens (and sets the body up) on the first frame
        // with no pitch in the air. An arrival only begins a cycle when none is open — the batter is walked
        // to the ready spot when a cycle has closed or before the first, and never while one is running.
        if (!batting_cycle_is_open(&match->at_bat)) match->at_bat.cycle = BATTING_CYCLE_ARRIVED;
    }
}
// so here we calculate index and base of the player who is the leadrunner so that
// we can move him if thats the decision.
