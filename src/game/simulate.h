#ifndef SIMULATE_H
#define SIMULATE_H

#include <stdbool.h>
#include "field.h"
#include "fielding.h"
#include "world.h"

// SIMULATE — stage 4 of the tick. Pure physical step (cannot see GameRulesState): the ball flies and
// meets the ground, a fielder may meet the ball, the fielders' behaviours, every body moves and runners
// arrive, the held ball follows its holder, and a thrower's recovery clock runs down. Three of the
// frame's events are born here (ball_hit_ground, catch_made, player_arrived_at_base), each inside the
// step that makes it.
// `order` is where the catching team's controller sends its ball-holder this tick; every other fielder follows his
// instinct. `leave_ball` suppresses catching and chasing an unbounced batted fly ball so it can land laiton.
// `needs_field_base` keeps open bases covered while §24 pitch rights still await a field-base visit.
void simulate(
    MatchSession* match, const FieldPositions* field_positions, FielderOrder order, bool leave_ball,
    bool needs_field_base
);

#endif /* SIMULATE_H */
