/*
    ingest.c — the INGEST gate, stage 2 of the tick.

    Drain both teams' intent channels — everything the controllers declared during the CONTROL stage at
    the frame top — decide what each message is PERMITTED to do against the world as it stands at the
    top of this tick, and interpret the survivors into engine-shaped commands. Nothing intent-shaped
    survives ingestion: what comes out is a plain per-tick command block, and the channels are empty from
    here to the end of the frame. Every permission in the game is asked here, and every refusal names the
    rule that made it.
*/

#include "ingest.h"
#include <math.h>
#include "field.h"
#include "rules_state.h"
#include "intents.h"
#include "world.h"
#include "actions/batting_system.h"
#include "ball_catch.h"
#include "base_control.h"
#include "rules_pure/player_utils.h"
#include "rules_pure/rules_batting_order.h"

static Permission permit(
    const MatchSession* match, const GameRulesState* rules, const FieldPositions* fieldPositions,
    const IntentMessage* message
);

// The permission rules — the one place a declared intent is told no.
//
// Each answer carries the rule that refused it, not just a bool. Nothing consumes the reason yet; the
// point is that the refusal is not thrown away at the moment it is made, because every later consumer
// (an on-screen hint, a replay that reads back, a rule set that can be asked what it still forbids)
// needs the rule identity and cannot recover it afterwards.
//
// These read the world as it stands at the TOP of the tick, which is the whole reason ingestion runs
// before actualization: every producer's messages are judged against the same settled world, so no
// producer can be advantaged by the engine's internal ordering. Each rule moved here only once the
// frame-top reading was shown to be the one its old site made — measured, not assumed.
//
// The two values that CONTRIBUTE to an action rather than begin one — a pitch's aim, a throw's power —
// are not asked here but after the whole channel's beginnings are known (permit_contribution), because
// what they may contribute to can be begun by another message in the very same tick.
static Permission permit_drop_ball(const MatchSession* match)
{
    if (match->ball.holder == -1) return (Permission){0, RULE_DROP_NEEDS_BALL_IN_HAND};
    if (match->catching_action.kind == CATCHING_ACTION_THROWING) return (Permission){0, RULE_DROP_NOT_WHILE_THROWING};
    if (pitch_is_being_delivered(match)) return (Permission){0, RULE_DROP_NOT_WHILE_PITCHING};
    return (Permission){1, RULE_NONE};
}

static Permission permit_leave_ball(const MatchSession* match)
{
    return ball_may_be_left(match) ? (Permission){1, RULE_NONE} : (Permission){0, RULE_LEAVE_BALL_NEEDS_FLY_BALL};
}

static Permission permit_select_batter(const MatchSession* match, const GameRulesState* rules, int slot)
{
    if (match->offers.batter_seat != 1) return (Permission){0, RULE_BATTER_SEAT_NEEDS_AN_OFFER};
    const int battingTeamIndex = get_batting_team_index(&rules->scoreboard);
    const int pid = team_player_id(battingTeamIndex, slot);
    const int inTurn = rules->scoreboard.teams[battingTeamIndex]
                           .batter_order[rules->scoreboard.teams[battingTeamIndex].batter_order_index];
    switch (batter_seat_verdict(
        slot, inTurn, rules->half_inning.last_batter.regular_order_spent, (int)match->players[pid].batting.joker
    )) {
    case SEAT_NOT_IN_BATTING_TURN:
        return (Permission){0, RULE_BATTER_NOT_IN_BATTING_TURN};
    case SEAT_REGULAR_ORDER_SPENT:
        return (Permission){0, RULE_BATTER_ORDER_SPENT};
    case SEAT_JOKER_ALREADY_USED:
        return (Permission){0, RULE_BATTER_JOKER_ALREADY_USED};
    case SEAT_ALLOWED:
    default:
        return (Permission){1, RULE_NONE};
    }
}

static Permission
permit_runner_order(const MatchSession* match, const GameRulesState* rules, BaseID base, RunnerOrder order)
{
    const int runner = get_base_controller(match, &rules->referee, base);
    if (runner == -1) return (Permission){0, RULE_BASE_RUN_NEEDS_A_RUNNER};
    // §32: the batter may not leave home until the turn's first pitch has left the lukkari's hand.
    if (base == BASE_HOME && !rules->half_inning.batter_may_leave_home && order == RUNNER_ORDER_NOW) {
        return (Permission){0, RULE_BASE_RUN_BATTER_NEEDS_FIRST_PITCH};
    }
    return (Permission){1, RULE_NONE};
}

static Permission permit_runner_lead(const MatchSession* match, const GameRulesState* rules, BaseID base)
{
    if (base != BASE_FIRST && base != BASE_SECOND) {
        return (Permission){0, RULE_RUNNER_LEAD_ONLY_FIRST_OR_SECOND};
    }
    if (get_base_controller(match, &rules->referee, base) == -1) {
        return (Permission){0, RULE_BASE_RUN_NEEDS_A_RUNNER};
    }
    return (Permission){1, RULE_NONE};
}

static Permission permit(
    const MatchSession* match, const GameRulesState* rules, const FieldPositions* fieldPositions,
    const IntentMessage* message
)
{
    if (message->kind == INTENT_SKIP_RETURN) {
        return (match->return_play.kind == RETURN_NONE) ? (Permission){0, RULE_SKIP_NEEDS_A_RETURN}
                                                        : (Permission){1, RULE_NONE};
    }
    if (match->return_play.kind != RETURN_NONE) {
        return (Permission){0, RULE_PLAY_STOPPED_FOR_RETURN};
    }

    switch (message->kind) {
    case INTENT_LEAVE_BALL:
        return permit_leave_ball(match);
    case INTENT_DROP_BALL:
        return permit_drop_ball(match);
    case INTENT_MOVE_TARGET:
        return (match->ball.holder == -1) ? (Permission){0, RULE_MOVE_NEEDS_BALL_IN_HAND} : (Permission){1, RULE_NONE};
    case INTENT_TAKE_FREE_WALK:
        return (match->offers.free_walk != 1) ? (Permission){0, RULE_FREE_WALK_NEEDS_AN_OFFER}
                                              : (Permission){1, RULE_NONE};
    case INTENT_SELECT_BATTER:
        return permit_select_batter(match, rules, message->as.select_batter.index);
    case INTENT_SWING_POWER:
    case INTENT_SWING_VERTICAL:
    case INTENT_SWING_PASS:
        return swing_may_be_declared(match) ? (Permission){1, RULE_NONE} : (Permission){0, RULE_SWING_NEEDS_A_PITCH};
    case INTENT_SWING_ANGLE:
        return (Permission){1, RULE_NONE};
    case INTENT_PITCH_POWER:
        return pitch_may_begin(match, &rules->referee, rules->half_inning.strikes, rules->half_inning.pitch_rights);
    case INTENT_THROW_TARGET:
        return throw_may_begin(match, fieldPositions, message->as.throw_target.base);
    case INTENT_SET_FORMATION:
        return pitch_is_being_delivered(match) ? (Permission){0, RULE_FORMATION_NOT_WHILE_PITCHING}
                                               : (Permission){1, RULE_NONE};
    case INTENT_RUNNER_ORDER:
        return permit_runner_order(match, rules, message->as.runner_order.base, message->as.runner_order.order);
    case INTENT_RUNNER_LEAD:
        return permit_runner_lead(match, rules, message->as.runner_lead.base);
    case INTENT_PITCH_AIM:
    case INTENT_THROW_POWER:
    case INTENT_NONE:
    default:
        return (Permission){0, RULE_NONE};
    }
}

// Which team may command what. Not a rule of pesäpallo and not a permission the gate can refuse — it
// is the authority boundary: a controller speaks for its own team and for nothing else. Today the
// worst a violation could do is act on the wrong team's behalf; the moment a channel arrives over a
// wire it is the difference between a peer playing its team and a peer playing yours.
static int intent_belongs_to_batting_team(IntentKind kind)
{
    return kind == INTENT_RUNNER_ORDER || kind == INTENT_RUNNER_LEAD || kind == INTENT_TAKE_FREE_WALK ||
           kind == INTENT_SELECT_BATTER || kind == INTENT_SWING_ANGLE || kind == INTENT_SWING_POWER ||
           kind == INTENT_SWING_VERTICAL || kind == INTENT_SWING_PASS || kind == INTENT_SKIP_RETURN;
}

static int intent_belongs_to_catching_team(IntentKind kind)
{
    return kind == INTENT_LEAVE_BALL || kind == INTENT_DROP_BALL || kind == INTENT_MOVE_TARGET ||
           kind == INTENT_PITCH_POWER || kind == INTENT_PITCH_AIM || kind == INTENT_THROW_TARGET ||
           kind == INTENT_THROW_POWER || kind == INTENT_SET_FORMATION || kind == INTENT_SKIP_RETURN;
}

// The values that add to an action rather than begin one. They are asked last, once everything in the
// channel that could begin an action has been asked, so their answer cannot depend on where they happen
// to sit in the ring.
static int contributes_to_an_action(IntentKind kind)
{
    return kind == INTENT_PITCH_AIM || kind == INTENT_THROW_POWER;
}

// An aim needs a pitch being wound up — one already running, or one this tick begins. A throw's power
// needs a throw gathering, in the same two ways. That is how the AI says a whole pitch in one tick and a
// human says its aim halfway through the windup, and the gate cannot tell which is which.
static Permission
permit_contribution(const MatchSession* match, const IntentMessage* message, const IngestedCommands* out)
{
    if (match->return_play.kind != RETURN_NONE) {
        return (Permission){0, RULE_PLAY_STOPPED_FOR_RETURN};
    }
    const CatchingActionKind running = match->catching_action.kind;
    if (message->kind == INTENT_PITCH_AIM) {
        if (running == CATCHING_ACTION_PITCHING || out->pitch.power_declared) return (Permission){1, RULE_NONE};
        return (Permission){0, RULE_PITCH_AIM_NEEDS_A_WINDUP};
    }
    if (running == CATCHING_ACTION_THROWING || out->throw.target_declared) return (Permission){1, RULE_NONE};
    return (Permission){0, RULE_THROW_POWER_NEEDS_A_THROW};
}

static void record_refusal(TickRefusals* refusals, RuleId rule, RefusalSide side)
{
    if (!refusals || rule == RULE_NONE || refusals->count >= TICK_REFUSALS_MAX) return;
    for (int i = 0; i < refusals->count; i++) {
        if (refusals->items[i].rule == rule && refusals->items[i].side == side) return;
    }
    refusals->items[refusals->count++] = (TickRefusal){.rule = rule, .side = side};
}

// A throw, a drop and a pitch all claim the ball-holder's hands, and each was judged against the world
// at the top of the tick — so all three can have been allowed, each on its own. Only one can happen.
// The engine's own actualization order decides — throw, then drop, then pitch, the order actualize
// has always run them in — so the outcome never depends on where the messages sat in the ring. The
// losers are refused: a drop by RULE_DROP_NOT_WHILE_THROWING, a pitch by RULE_ONE_CATCHING_ACTION_PER_TICK.
static void settle_catching_claims(IngestedCommands* out)
{
    if (out->throw.target_declared) {
        if (out->drop_ball) {
            record_refusal(&out->refusals, RULE_DROP_NOT_WHILE_THROWING, REFUSAL_SIDE_CATCHING);
        }
        if (out->pitch.power_declared) {
            record_refusal(&out->refusals, RULE_ONE_CATCHING_ACTION_PER_TICK, REFUSAL_SIDE_CATCHING);
        }
        out->drop_ball = 0;
        out->pitch.power_declared = 0;
    } else if (out->drop_ball) {
        if (out->pitch.power_declared) {
            record_refusal(&out->refusals, RULE_ONE_CATCHING_ACTION_PER_TICK, REFUSAL_SIDE_CATCHING);
        }
        out->pitch.power_declared = 0;
    }
}

static int message_is_malformed(const IntentMessage* message, int is_batting_channel)
{
    // A kindless message, an unknown enum value, and a message on the wrong team's channel are the
    // same class of thing: not a rule refusing an action, but a producer that is broken. Neither is
    // "denied" — both fail the frame through the state validator, because a rule refusing you is
    // ordinary play and a malformed message never is.
    int belongs_to_channel = is_batting_channel ? intent_belongs_to_batting_team(message->kind)
                                                : intent_belongs_to_catching_team(message->kind);
    if (!belongs_to_channel) return 1;
    // A SELECT_BATTER naming somebody who is not on the batting side is the same class again: a
    // rule can refuse a player, but it cannot refuse a number that is not a player. Flagged here
    // rather than quietly denied in permit() — the two look identical from the outside and mean
    // opposite things — and checked before permission so everything downstream, the gate's own
    // §27 lookup included, can subscript players without asking twice.
    if (message->kind == INTENT_SELECT_BATTER &&
        (message->as.select_batter.index < 0 || message->as.select_batter.index >= ROSTER_SIZE)) {
        return 1;
    }
    // A command for a base that does not exist, an order outside RunnerOrder, a non-finite lead,
    // or a throw at something that is not a base, is the same class again.
    if (message->kind == INTENT_RUNNER_ORDER &&
        (message->as.runner_order.base < BASE_HOME || message->as.runner_order.base >= BASE_COUNT ||
         message->as.runner_order.order < RUNNER_ORDER_STAY || message->as.runner_order.order > RUNNER_ORDER_RETURN)) {
        return 1;
    }
    if (message->kind == INTENT_RUNNER_LEAD &&
        (message->as.runner_lead.base < BASE_HOME || message->as.runner_lead.base >= BASE_COUNT ||
         !isfinite(message->as.runner_lead.metres))) {
        return 1;
    }
    if (message->kind == INTENT_THROW_TARGET &&
        (message->as.throw_target.base < BASE_HOME || message->as.throw_target.base >= BASE_COUNT)) {
        return 1;
    }
    if (message->kind == INTENT_SET_FORMATION && (message->as.set_formation.formation < FORMATION_AUTO ||
                                                  message->as.set_formation.formation >= FORMATION_COUNT)) {
        return 1;
    }
    return 0;
}

static void
ingest_message(MatchSession* match, const RefereeState* referee, const IntentMessage* message, IngestedCommands* out);

// Drain one channel into the command block, in two passes: everything that stands on its own or begins
// an action, then — once the channel's competing claims on the ball are settled — the values that
// contribute to an action. Same-kind duplicates are last-write-wins — a controller that changes its mind
// within a tick means the later value, and per-base commands never collide because each writes its own
// slot. Refusals are recorded into `out->refusals` for TickOutputs so clients can surface rule hints.
static void ingest_channel(
    MatchSession* match, const GameRulesState* rules, const FieldPositions* fieldPositions, IntentChannel* channel,
    int is_batting_channel, IngestedCommands* out
)
{
    const RefusalSide side = is_batting_channel ? REFUSAL_SIDE_BATTING : REFUSAL_SIDE_CATCHING;
    for (int m = 0; m < channel->count; m++) {
        const IntentMessage* message = &channel->message[m];
        if (message_is_malformed(message, is_batting_channel)) {
            channel->malformed = 1;
            continue;
        }
        if (contributes_to_an_action(message->kind)) continue;
        Permission p = permit(match, rules, fieldPositions, message);
        if (p.allowed) {
            ingest_message(match, &rules->referee, message, out);
        } else {
            record_refusal(&out->refusals, p.denied_by, side);
        }
    }
    settle_catching_claims(out);
    for (int m = 0; m < channel->count; m++) {
        const IntentMessage* message = &channel->message[m];
        if (message_is_malformed(message, is_batting_channel) || !contributes_to_an_action(message->kind)) continue;
        Permission p = permit_contribution(match, message, out);
        if (p.allowed) {
            ingest_message(match, &rules->referee, message, out);
        } else {
            record_refusal(&out->refusals, p.denied_by, side);
        }
    }
    channel->count = 0;
}

// Interpret one permitted message into engine terms.
static void
ingest_message(MatchSession* match, const RefereeState* referee, const IntentMessage* message, IngestedCommands* out)
{
    switch (message->kind) {
    case INTENT_LEAVE_BALL:
        out->leave_ball = 1;
        break;
    case INTENT_DROP_BALL:
        out->drop_ball = 1;
        break;
    case INTENT_TAKE_FREE_WALK:
        out->take_free_walk = message->as.free_walk.accept ? FREE_WALK_ACCEPT : FREE_WALK_REJECT;
        break;
    case INTENT_SWING_ANGLE:
        out->swing_angle_declared = 1;
        out->swing_angle = message->as.swing_angle.angle;
        break;
    case INTENT_SWING_POWER:
        // A held value, like a destination and unlike a command: written straight into the engine
        // state that owns it, and kept until the contact frame consumes it or the next batter
        // clears it. That is what makes re-delivering it a no-op — the property rollback needs,
        // and the reason a producer never has to learn whether its last message landed.
        match->at_bat.swing.power = message->as.swing_power.power;
        match->at_bat.swing.power_active = 1;
        break;
    case INTENT_SWING_VERTICAL:
        match->at_bat.swing.vertical = message->as.swing_vertical.vertical;
        match->at_bat.swing.vertical_active = 1;
        break;
    case INTENT_SWING_PASS:
        // A per-tick command and not held state: withdrawing is a thing that HAPPENS, and what it
        // leaves behind (swing_stopped) is the engine's own conclusion rather than the message.
        out->swing_pass = 1;
        break;
    case INTENT_SELECT_BATTER:
        // A per-tick command and not held engine state, unlike the swing's values. It can be,
        // because a producer that has chosen restates the choice every frame the decision is
        // open — so "the seat was not free this tick" needs no memory anywhere in the World to
        // survive: the same answer arrives again next tick. The producer's unfinished gesture
        // lives in the producer, which is where §27 puts it too ("Lyömään asettunutta pelaajaa
        // ei voi vaihtaa pois lyömästä" — the choice is the team's until the bat is taken).
        out->seat_batter_index = team_player_id(match->batting_team, message->as.select_batter.index);
        break;
    case INTENT_RUNNER_ORDER: {
        const BaseID base = message->as.runner_order.base;
        out->runner_order[base] = message->as.runner_order.order;
        out->runner_order_player[base] = get_base_controller(match, referee, base);
        break;
    }
    case INTENT_RUNNER_LEAD: {
        const BaseID base = message->as.runner_lead.base;
        out->runner_lead_declared[base] = 1;
        out->runner_lead_metres[base] = message->as.runner_lead.metres;
        out->runner_lead_player[base] = get_base_controller(match, referee, base);
        break;
    }
    case INTENT_MOVE_TARGET:
        out->fielder_order = (FielderOrder){.fielder = match->ball.holder, .point = message->as.move_target.point};
        break;
    case INTENT_PITCH_POWER:
        out->pitch.power_declared = 1;
        out->pitch.power = message->as.pitch_power.power;
        break;
    case INTENT_PITCH_AIM:
        out->pitch.aim_declared = 1;
        out->pitch.direction = message->as.pitch_aim.direction;
        break;
    case INTENT_THROW_TARGET:
        out->throw.target_declared = 1;
        out->throw.target = message->as.throw_target.base;
        break;
    case INTENT_THROW_POWER:
        out->throw.power_declared = 1;
        out->throw.power = message->as.throw_power.power;
        break;
    case INTENT_SET_FORMATION:
        out->formation_declared = 1;
        out->formation = message->as.set_formation.formation;
        break;
    case INTENT_SKIP_RETURN:
        out->skip_return = 1;
        break;
    case INTENT_NONE:
    default:
        break;
    }
}

// THE INGEST GATE. Both channels are drained here and nowhere else, and they are left empty — which
// is what makes the channel a parameter of the tick rather than a place intent can accumulate. The
// state validator checks that emptiness at the end of every frame.
IngestedCommands ingest_intents(
    MatchSession* match, const GameRulesState* rules, const FieldPositions* fieldPositions, IntentChannels* channels
)
{
    IngestedCommands commands = {0};
    commands.seat_batter_index = -1; // "nobody was named" is not player 0
    commands.fielder_order = NO_FIELDER_ORDER;

    ingest_channel(match, rules, fieldPositions, &channels->batting, 1, &commands);
    ingest_channel(match, rules, fieldPositions, &channels->catching, 0, &commands);

    return commands;
}
