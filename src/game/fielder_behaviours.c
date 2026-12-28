/*
    fielder_behaviours.c — the catching team's engine behaviours, part of SIMULATE.

    What every fielder does that no controller asked for, identical under every controller: knowing
    whether he is near his post, basemen covering for each other, idle fielders going home, and the chase
    ranking that sends the best-placed fielders after a loose ball and through which control is handed
    over. These are behaviours, never "AI": the controlled fielder's own walk is ACTUALIZE's, from the
    destination his controller declared.
*/

#include "fielder_behaviours.h"
#include <math.h>
#include "ball_catch.h"
#include "ball_physics.h"
#include "field.h"
#include "field_layout.h"
#include "world.h"
#include "player_motion.h"
#include "vector_math.h"

// when moving fielders automatically, we often use the knowledge of whether we are near home location or not
// so here we check if we thats the case
void check_if_near_home_location(MatchSession* match)
{
    const int catch_team = (match->batting_team + 1) % 2;
    const int catch_begin = team_player_begin(catch_team);
    const int catch_end = team_player_end(catch_team);
    for (int i = catch_begin; i < catch_end; i++) {
        if (!player_is_fielding(match, i)) continue;
        // we check it only for moving players to reduce overhead a bit.
        if (match->players[i].motion.moving == 1) {

            float dx = match->players[i].body.location.x - match->players[i].body.home_location.x;
            float dz = match->players[i].body.location.z - match->players[i].body.home_location.z;
            // if we are already close, we check if happen to have gone out.
            if (match->players[i].fielding.near_home == 1) {
                if (vec3_is_small_enough_circle_xz(dx, dz, DISTANCE_FROM_HOME_LOCATION_THRESHOLD) == 0) {
                    match->players[i].fielding.near_home = 0;
                }
            }
            // if are out we check if happened to wander in.
            else if (match->players[i].fielding.near_home == 0) {
                if (vec3_is_small_enough_circle_xz(dx, dz, DISTANCE_FROM_HOME_LOCATION_THRESHOLD) == 1) {
                    match->players[i].fielding.near_home = 1;
                }
            }
        }
    }
}

static int baseman_needs_cover(const MatchSession* match, int base_idx)
{
    const PlayerInfo* baseman = &match->players[match->fielding_posts.baseman[base_idx]];
    if (baseman->fielding.near_home != 0) return 0;
    if (base_idx == BASE_HOME) {
        // §25(4): during pitch_in_flight the lukkari is evading their own pitch, and stepping aside
        // inside HOME_RADIUS is still at home base — do not pull home's cover fielder out of position.
        if (match->ball.pitch_in_flight) return 0;
        float dx = baseman->body.location.x - baseman->body.home_location.x;
        float dz = baseman->body.location.z - baseman->body.home_location.z;
        return !vec3_is_small_enough_circle_xz(dx, dz, HOME_RADIUS);
    }
    return 1;
}

void basemen_replacements(MatchSession* match)
{
    int i;
    for (i = 0; i < BASE_COUNT; i++) {
        // if player is away from his home base
        if (baseman_needs_cover(match, i)) {
            // start moving replacer there instead if he is not moving already or if player does not control him
            if (match->fielding_posts.cover[i] != match->catching.controlled_fielder) {
                if (match->players[match->fielding_posts.cover[i]].fielding.replacement == REPLACEMENT_IDLE) {
                    run_to_target(
                        match->players, match->fielding_posts.cover[i],
                        &(match->players[match->fielding_posts.baseman[i]].body.home_location)
                    );

                    match->players[match->fielding_posts.cover[i]].fielding.replacement = REPLACEMENT_ACTIVE;
                    match->players[match->fielding_posts.cover[i]].fielding.replacement_base = (BaseID)i;
                    // can go replacing even if was busy catching before.
                    match->players[match->fielding_posts.cover[i]].fielding.busy_catching = 0;
                }
            }
        }
        // if player is on his base
        else if (match->players[match->fielding_posts.baseman[i]].fielding.near_home == 1) {
            // and there's someone there or going there, move him back ( if player doesnt control )
            if (match->fielding_posts.cover[i] != match->catching.controlled_fielder) {
                if (match->players[match->fielding_posts.cover[i]].fielding.replacement != REPLACEMENT_IDLE) {
                    if (match->players[match->fielding_posts.cover[i]].fielding.replacement_base == (BaseID)i) {
                        run_to_target(
                            match->players, match->fielding_posts.cover[i],
                            &(match->players[match->fielding_posts.cover[i]].body.home_location)
                        );

                        match->players[match->fielding_posts.cover[i]].fielding.replacement = REPLACEMENT_IDLE;
                        match->players[match->fielding_posts.cover[i]].fielding.replacement_base = BASE_NONE;
                    }
                }
            }
        }
    }
}

static bool guards_a_base(const MatchSession* match, int index)
{
    for (int base = 0; base < BASE_COUNT; base++) {
        if (match->fielding_posts.baseman[base] == index) return true;
    }
    return false;
}

void move_idling_players_to_home_location(MatchSession* match)
{
    const int catch_team = (match->batting_team + 1) % 2;
    const int catch_begin = team_player_begin(catch_team);
    const int catch_end = team_player_end(catch_team);
    // if not catching ball or replacing or in home location, move to home location.
    for (int i = catch_begin; i < catch_end; i++) {
        if (!player_is_fielding(match, i)) continue;
        // §25(4): keep the lukkari at their evaded spot while the pitch is still in flight.
        if (i == match->fielding_posts.baseman[BASE_HOME] && match->ball.pitch_in_flight) {
            continue;
        }
        if (match->players[i].motion.moving == 0) {
            if (i != match->catching.controlled_fielder) {
                if (match->players[i].fielding.near_home == 0) {
                    if (match->players[i].fielding.replacement == REPLACEMENT_IDLE) {
                        if (match->players[i].fielding.busy_catching == 0) {
                            const Vector3D* post = &match->players[i].body.home_location;
                            // A base may be needed at any moment; a place in the field can wait.
                            if (guards_a_base(match, i)) {
                                run_to_target(match->players, i, post);
                            } else {
                                move_to_target(match->players, i, post);
                            }
                        }
                    }
                }
            }
        }
    }
}

// Where and how soon one fielder can meet the loose ball.
typedef struct {
    Vector3D point;
    float ticks;
} Meeting;

// How far a body starting from a standstill has run after `ticks`: it gains speed at first, then holds its own.
static float distance_run(float speed, float ticks)
{
    const float starting = speed / RUN_ACCEL_PER_TICK;
    if (ticks < starting) return 0.5f * RUN_ACCEL_PER_TICK * ticks * ticks;
    return speed * (ticks - 0.5f * starting);
}

// Every fielder's first chance at the ball, found by flying it: the first tick on which it is low enough to take at a
// spot the fielder has had time to run to. Whoever never gets there meets it where it lies. A throw on its way is for
// the base it was thrown to, so it is met there and nowhere sooner.
static void find_meetings(const MatchSession* match, const ArenaGeometry* arena, Meeting meetings[TOTAL_PLAYERS])
{
    const int begin = team_player_begin((match->batting_team + 1) % 2);
    BallInfo ball = match->ball;
    bool met[TOTAL_PLAYERS] = {false};
    int unmet = ROSTER_SIZE;
    int ticks = 0;

    if (ball.thrown_to != BASE_NONE && ball.flight_has_hit_ground == 0) {
        ball.location = match->players[match->fielding_posts.baseman[ball.thrown_to]].body.home_location;
        ball.moving = 0;
    }
    while (ball.moving && unmet > 0) {
        ball_step(&ball, arena, false);
        ticks++;
        if (ball.location.y > CATCH_TOP_HEIGHT) continue;
        for (int i = begin; i < begin + ROSTER_SIZE; i++) {
            const PlayerInfo* player = &match->players[i];
            if (met[i]) continue;
            if (vec3_distance_xz(&player->body.location, &ball.location) >
                distance_run(player_run_speed(player), (float)ticks))
                continue;
            met[i] = true;
            unmet--;
            meetings[i] = (Meeting){ball.location, (float)ticks};
        }
    }
    for (int i = begin; i < begin + ROSTER_SIZE; i++) {
        if (met[i]) continue;
        const float way = vec3_distance_xz(&match->players[i].body.location, &ball.location);
        meetings[i] = (Meeting){ball.location, (float)ticks + way / player_run_speed(&match->players[i])};
    }
    // Kept off the boards by the room a body needs, so fielders run up to them and stop cleanly.
    for (int i = begin; i < begin + ROSTER_SIZE; i++) {
        meetings[i].point = arena_clamp_point(arena, meetings[i].point, FENCE_OFFSET);
    }
}

// Send the ranked fielders to where they meet the ball. The controlled one goes where his controller says, a baseman
// or a man covering a base keeps to it, and a throw in the air is left to the base it was thrown to.
static void move_ranked_to_catch(MatchSession* match)
{
    if (match->ball.thrown_to != BASE_NONE && match->ball.flight_has_hit_ground == 0) return;
    for (int i = 0; i < RANKED_FIELDERS_COUNT; i++) {
        const int index = match->catching.chase_ranking[i];
        if (index < 0 || index == match->catching.controlled_fielder || guards_a_base(match, index)) continue;
        if (match->players[index].fielding.replacement != REPLACEMENT_IDLE) continue;
        match->players[index].fielding.busy_catching = 1;
        run_to_target(match->players, index, &match->catching.meeting_point[i]);
    }
}

// The soonest fielder stands where they meant to meet the ball, and it is going away from them: it got past.
static int ball_got_past(const MatchSession* match)
{
    const int soonest = match->catching.chase_ranking[0];
    const BallInfo* ball = &match->ball;
    if (soonest == -1 || ball->holder != -1 || !ball->moving || ball->pitch_in_flight || ball->left_arena) return 0;
    const Vector3D* body = &match->players[soonest].body.location;
    const float dx = ball->location.x - body->x;
    const float dz = ball->location.z - body->z;
    return vec3_distance_xz(body, &match->catching.meeting_point[0]) < CATCH_DISTANCE &&
           dx * dx + dz * dz > CATCH_DISTANCE * CATCH_DISTANCE && dx * ball->velocity.x + dz * ball->velocity.z > 0.0f;
}

void rank_players_and_move_them(MatchSession* match, const ArenaGeometry* arena)
{
    // The one consumer of a chase re-plan (see ChaseReplan), and the one thing that clears it — at the end,
    // whether or not it was acted on. Ranking only means something with nobody holding the ball; a
    // request is never raised with the ball in a hand, and the catch check does not run while one is
    // pending, so the hand cannot fill between the raise and here.
    //
    // A new hit is first read: until the moment that takes has passed nobody sets off, and then everybody does.
    if (match->ball.reaction_ticks > 0) {
        match->ball.reaction_ticks--;
        match->chase_replan = CHASE_REPLAN_NONE;
        if (match->ball.reaction_ticks > 0) return;
        request_chase_replan(match, CHASE_REPLAN_AND_HAND_OVER);
    }
    if (ball_got_past(match)) request_chase_replan(match, CHASE_REPLAN);
    if (match->chase_replan != CHASE_REPLAN_NONE && match->ball.holder == -1) {
        int i, j;
        int rankedIndices[RANKED_FIELDERS_COUNT];
        for (i = 0; i < RANKED_FIELDERS_COUNT; i++) {
            rankedIndices[i] = -1;
        }
        Meeting meetings[TOTAL_PLAYERS];
        find_meetings(match, arena, meetings);

        // check only active fielding players (bench jokers never chase)
        const int catch_team = (match->batting_team + 1) % 2;
        const int catch_begin = team_player_begin(catch_team);
        const int catch_end = team_player_end(catch_team);
        for (i = catch_begin; i < catch_end; i++) {
            if (!player_is_fielding(match, i)) continue;
            for (j = 0; j < RANKED_FIELDERS_COUNT; j++) {
                if (rankedIndices[j] == -1 || meetings[i].ticks < meetings[rankedIndices[j]].ticks) {
                    int k;
                    for (k = RANKED_FIELDERS_COUNT - 1; k > j; k--) {
                        rankedIndices[k] = rankedIndices[k - 1];
                    }
                    rankedIndices[j] = i;
                    break;
                }
            }
        }
        // so now we have ranked indices -array
        for (j = 0; j < RANKED_FIELDERS_COUNT; j++) {
            match->catching.chase_ranking[j] = rankedIndices[j];
            if (rankedIndices[j] != -1) match->catching.meeting_point[j] = meetings[rankedIndices[j]].point;
        }

        // then change cursor to best choice of players if flags says so
        // set for example when ball is first bat/thrown etc or when change player key is pressed.
        if (match->chase_replan == CHASE_REPLAN_AND_HAND_OVER) {
            match->catching.ranking_cursor = 0;
            change_player(match);
        } else {
            match->catching.ranking_cursor = -1;
        }

        // move these critical players to ball's final position
        move_ranked_to_catch(match);
    }
    match->chase_replan = CHASE_REPLAN_NONE;
}

void request_chase_replan(MatchSession* match, ChaseReplan request)
{
    if (request > match->chase_replan) match->chase_replan = request;
}

void change_player(MatchSession* match)
{
    // this is called by user explicitly and sometimes after updating change_player lists — both only
    // with nobody holding the ball, so never during a windup. Not while a pitched ball is in the air.
    if (!match->ball.pitch_in_flight) {
        // player will start randomly floating after control changes to next player.
        if (match->catching.controlled_fielder != -1) {
            stop_movement(match->players, match->catching.controlled_fielder);
        }

        if (match->catching.ranking_cursor >= 0 && match->catching.ranking_cursor < RANKED_FIELDERS_COUNT &&
            match->catching.chase_ranking[match->catching.ranking_cursor] !=
                -1) { // set control to new index from the array
            match->catching.controlled_fielder = match->catching.chase_ranking[match->catching.ranking_cursor];
            // and set him to run
            match->players[match->catching.controlled_fielder].motion.running = 1;
            // logic about coming back from replacement if controlled
            if (match->players[match->catching.controlled_fielder].fielding.replacement == REPLACEMENT_ACTIVE) {
                match->players[match->catching.controlled_fielder].fielding.replacement = REPLACEMENT_IDLE;
                match->players[match->catching.controlled_fielder].fielding.replacement_base = BASE_NONE;
            }
            // same for busy_catching.
            if (match->players[match->catching.controlled_fielder].fielding.busy_catching == 1) {
                match->players[match->catching.controlled_fielder].fielding.busy_catching = 0;
            }
            // move others to catch( so that the previous one for example doesnt just stop if its near the ball )
            move_ranked_to_catch(match);
            // stop player who has the selection now
            stop_movement(match->players, match->catching.controlled_fielder);
        }
    }
}
