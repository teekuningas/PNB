#ifndef THROWING_SYSTEM_H
#define THROWING_SYSTEM_H

#include "actions_pure/throwing_physics.h"
#include "field.h"
#include "intents.h"
#include "world.h"

// The throw windup is an engine-owned, deterministic clock (CatchingAction.timer) — the shared "central
// authority" both networked peers agree on, and the throw's counterpart of the pitch windup.
//
// Hold-release feel (owner, 2026-07-01): "hold longer = throw harder." The throw is two values, a target
// and a power. The AI declares both in one tick; the human declares the target when it starts holding
// and the power when it lets go, purely so the windup can run WHILE it picks power on its meter — no
// double-wait. The power is a client value (AI strategy, or a client-local CHARGE widget — the input never
// reads this clock). Once the power is known, the ENGINE owns the release instant: it fires when this
// clock reaches throw_windup_total_frames(power) — for BOTH producers.
//
// Default declared throw power [0,1]. The AI declares it with the target, in the same tick; the engine
// sizes the windup to it. The human never uses it (power comes from the hold duration).
#define THROW_POWER_DEFAULT (3.0f / 4.0f)

// Physical recovery after release, including the release tick's SIMULATE step.
#define THROW_RECOVERY_TICKS 42

// The point a throw to `base` is aimed at. One definition, used by the throw itself and by any
// controller reasoning about where a throw could go from where.
Vector3D throw_target_point(const FieldPositions* fieldPositions, BaseID base);

// May a throw to `base` begin in the world as it stands? The INGEST gate asks it of a declared target.
Permission throw_may_begin(const MatchSession* match, const FieldPositions* fieldPositions, BaseID base);

// This tick's throw values, as the INGEST gate let them through — a per-tick command block, like the
// pitch's. What a throw IS once it has begun lives in the CatchingAction.
typedef struct _ThrowValues {
    int target_declared;
    BaseID target;
    int power_declared;
    float power;
} ThrowValues;

// The throw actualizer: a target begins the gather, a power is held on it, and the ball leaves once the
// power is known and its windup has elapsed. Called once per frame from actualize. Timing is the
// master; the animation only follows.
void update_throw_actualization(MatchSession* match, const FieldPositions* fieldPositions, const ThrowValues* declared);
void advance_throw_recovery(FieldingPlayerState* fielding);

void drop_ball(MatchSession* match);

#endif
