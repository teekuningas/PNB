#include "intent_channel.h"
#include <string.h>
#include "intents.h"

// A full channel raises `overflowed` rather than growing or wrapping. Dropping the oldest message
// would be the same bug with better manners: an intent silently lost is a divergence between two
// machines that agreed on everything else.
//
// Each pushed message is canonicalized into a zero-cleared slot so unused union tail bytes and
// struct padding never carry stack garbage across `memcmp` proofs or future wire serialization.
void intent_push(IntentChannel* channel, IntentMessage message)
{
    if (channel->count >= INTENT_CHANNEL_CAPACITY) {
        channel->overflowed = 1;
        return;
    }

    IntentMessage* dst = &channel->message[channel->count];
    memset(dst, 0, sizeof(*dst));
    dst->kind = message.kind;
    switch (message.kind) {
    case INTENT_RUNNER_ORDER:
        dst->as.runner_order = message.as.runner_order;
        break;
    case INTENT_RUNNER_LEAD:
        dst->as.runner_lead = message.as.runner_lead;
        break;
    case INTENT_TAKE_FREE_WALK:
        dst->as.free_walk = message.as.free_walk;
        break;
    case INTENT_SELECT_BATTER:
        dst->as.select_batter = message.as.select_batter;
        break;
    case INTENT_SWING_ANGLE:
        dst->as.swing_angle = message.as.swing_angle;
        break;
    case INTENT_SWING_POWER:
        dst->as.swing_power = message.as.swing_power;
        break;
    case INTENT_SWING_VERTICAL:
        dst->as.swing_vertical = message.as.swing_vertical;
        break;
    case INTENT_MOVE_TARGET:
        dst->as.move_target = message.as.move_target;
        break;
    case INTENT_PITCH_POWER:
        dst->as.pitch_power = message.as.pitch_power;
        break;
    case INTENT_PITCH_AIM:
        dst->as.pitch_aim = message.as.pitch_aim;
        break;
    case INTENT_THROW_TARGET:
        dst->as.throw_target = message.as.throw_target;
        break;
    case INTENT_THROW_POWER:
        dst->as.throw_power = message.as.throw_power;
        break;
    case INTENT_SET_FORMATION:
        dst->as.set_formation = message.as.set_formation;
        break;
    case INTENT_NONE:
    case INTENT_SWING_PASS:
    case INTENT_DROP_BALL:
    case INTENT_LEAVE_BALL:
    default:
        break;
    }
    channel->count++;
}
