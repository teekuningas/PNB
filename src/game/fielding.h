#ifndef FIELDING_H
#define FIELDING_H

#include <stdbool.h>
#include "ball_race.h"
#include "field.h"
#include "world.h"

// The catching team's instinct, part of SIMULATE: what each fielder does when nobody tells him otherwise, identical
// under every controller. Every tick it asks the world afresh where each man goes, so there is no plan to keep and
// none to go stale; a controller's order replaces the instinct of the one man it names, for the tick it is given.

// Where the catching team's controller sends one man this tick.
typedef struct {
    int fielder; // -1 when nobody is sent anywhere
    Vector3D point;
} FielderOrder;

#define NO_FIELDER_ORDER ((FielderOrder){.fielder = -1})

// Whether he stands where his post is, near enough to play from it.
bool fielder_at_post(const MatchSession* match, int fielder);
// Whether he stands at his place in the active fielding formation.
bool fielder_in_formation(const MatchSession* match, const FieldPositions* field, int fielder);
// Whether he stands on this base, by its drawn shape: where he can burn a runner, and where nobody need stand in for
// him.
bool fielder_guards_base(const MatchSession* match, const FieldPositions* field, int fielder, BaseID base);

typedef struct {
    int fielder; // -1 when nobody
    float ticks;
} BaseArrival;

// Who can soonest stand on a base to take a throw there: any active fielder other than the thrower.
BaseArrival soonest_to_base(const MatchSession* match, const FieldPositions* field, BaseID base, int thrower);
// Who takes the throw now in the air, and in how many ticks: the man who will be on its base before it. When nobody
// will, or no throw is up, there is none, and a throw is a loose ball like a hit.
BaseArrival throw_receiver(const MatchSession* match, const FieldPositions* field);

// When and where each man of the catching team, by roster slot, can first catch the loose ball.
void fielding_meetings(const MatchSession* match, const ArenaGeometry* arena, BallMeeting meetings[ROSTER_SIZE]);

// Every fielder sets off to where he belongs now: the soonest man to the loose ball (skipped while
// `leave_ball` holds free fielders still under an airborne hit), a man to every empty base (kept covered
// while `needs_field_base` waits for a §24 base visit), and the rest to their posts.
void move_fielders(
    MatchSession* match, const FieldPositions* field, FielderOrder order, bool leave_ball, bool needs_field_base
);

#endif /* FIELDING_H */
