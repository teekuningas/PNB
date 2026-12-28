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
#include "ball_race.h"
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
    for (int i = 0; i < BASE_COUNT; i++) {
        const int cover = match->fielding_posts.cover[i];
        const int baseman = match->fielding_posts.baseman[i];
        if (cover == match->catching.controlled_fielder) continue;

        PlayerInfo* replacer = &match->players[cover];
        if (baseman_needs_cover(match, i)) {
            if (replacer->fielding.replacement != REPLACEMENT_IDLE) continue;
            run_to_target(match->players, cover, &match->players[baseman].body.home_location);
            replacer->fielding.replacement = REPLACEMENT_ACTIVE;
            replacer->fielding.replacement_base = (BaseID)i;
            replacer->fielding.busy_catching = 0;
        } else if (match->players[baseman].fielding.near_home == 1 &&
                   replacer->fielding.replacement != REPLACEMENT_IDLE &&
                   replacer->fielding.replacement_base == (BaseID)i) {
            run_to_target(match->players, cover, &replacer->body.home_location);
            replacer->fielding.replacement = REPLACEMENT_IDLE;
            replacer->fielding.replacement_base = BASE_NONE;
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
    for (int i = catch_begin; i < catch_end; i++) {
        if (!player_is_fielding(match, i)) continue;
        // §25(4): keep the lukkari at their evaded spot while the pitch is still in flight.
        if (i == match->fielding_posts.baseman[BASE_HOME] && match->ball.pitch_in_flight) continue;

        const PlayerInfo* p = &match->players[i];
        if (p->motion.moving != 0 || i == match->catching.controlled_fielder || p->fielding.near_home != 0 ||
            p->fielding.replacement != REPLACEMENT_IDLE || p->fielding.busy_catching != 0) {
            continue;
        }
        const Vector3D* post = &p->body.home_location;
        // A base may be needed at any moment; a place in the field can wait.
        if (guards_a_base(match, i)) {
            run_to_target(match->players, i, post);
        } else {
            move_to_target(match->players, i, post);
        }
    }
}

// Every active fielder's first chance at the ball, via the pure ball_race solver. A throw in the air is for
// the base it was thrown to, so it is met there and nowhere sooner.
static void find_meetings(const MatchSession* match, const ArenaGeometry* arena, BallMeeting meetings[ROSTER_SIZE])
{
    const int begin = team_player_begin((match->batting_team + 1) % 2);
    BallInfo ball = match->ball;
    if (ball.thrown_to != BASE_NONE && ball.flight_has_hit_ground == 0) {
        ball.location = match->players[match->fielding_posts.baseman[ball.thrown_to]].body.home_location;
        ball.moving = 0;
    }

    BallRaceBody bodies[ROSTER_SIZE];
    for (int s = 0; s < ROSTER_SIZE; s++) {
        const int pid = begin + s;
        bodies[s] = (BallRaceBody){
            .location = match->players[pid].body.location,
            .speed = player_run_speed(&match->players[pid]),
            .eligible = player_is_fielding(match, pid),
        };
    }
    ball_race_find_meetings(ball, arena, CATCH_TOP_HEIGHT, FENCE_OFFSET, bodies, ROSTER_SIZE, meetings);
}

// Calm fielder coordination: at most one primary chaser and one nearby backup (varmistaja) within this extra run
// distance of the primary responder move for a loose ball. Everyone else holds their post and watches the play.
#define BACKUP_CHASE_EXTRA_METRES 12.0f

// Send at most the primary chaser and one genuinely nearby backup to meet the ball, releasing any previously busy
// chaser who is no longer part of the play so they walk calmly back to their post. Basemen, coverers, and the
// controlled fielder (steered by their controller) are left alone; a throw in the air is left to its target base.
static void move_ranked_to_catch(MatchSession* match)
{
    if (match->ball.thrown_to != BASE_NONE && match->ball.flight_has_hit_ground == 0) return;

    const int catch_begin = team_player_begin((match->batting_team + 1) % 2);
    const int catch_end = team_player_end((match->batting_team + 1) % 2);
    int chosen[TOTAL_PLAYERS] = {0};

    const int best = match->catching.chase_ranking[0];
    const float best_dist =
        (best >= 0) ? vec3_distance_xz(&match->players[best].body.location, &match->catching.meeting_point[0]) : 0.0f;
    // If the #1 responder is already the controlled fielder, the controller owns the primary chase and the engine
    // supplies at most one nearby backup; otherwise the engine sends the primary non-baseman plus at most one backup.
    const int primary_is_controlled = (best >= 0 && best == match->catching.controlled_fielder);
    const int max_auto_chasers = primary_is_controlled ? 1 : 2;
    int sent = 0;

    for (int i = 0; i < RANKED_FIELDERS_COUNT && sent < max_auto_chasers; i++) {
        const int index = match->catching.chase_ranking[i];
        if (index < 0 || index == match->catching.controlled_fielder || guards_a_base(match, index)) continue;
        if (match->players[index].fielding.replacement != REPLACEMENT_IDLE) continue;

        const float dist = vec3_distance_xz(&match->players[index].body.location, &match->catching.meeting_point[i]);
        // Always allow one primary auto-chaser when the #1 responder isn't controlled; any backup must be close enough
        // to the play to matter rather than sprinting across the whole outfield.
        const int is_backup = primary_is_controlled || (sent > 0);
        if (is_backup && dist > best_dist + BACKUP_CHASE_EXTRA_METRES) continue;

        chosen[index] = 1;
        sent++;
        match->players[index].fielding.busy_catching = 1;
        run_to_target(match->players, index, &match->catching.meeting_point[i]);
    }

    // Release any fielder who was chasing an earlier plan and is no longer needed on this play.
    for (int pid = catch_begin; pid < catch_end; pid++) {
        if (!player_is_fielding(match, pid) || chosen[pid]) continue;
        if (match->players[pid].fielding.busy_catching == 1) {
            match->players[pid].fielding.busy_catching = 0;
            stop_movement(match->players, pid);
        }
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

// Sort active fielders stably by earliest meeting time and store the top RANKED_FIELDERS_COUNT.
static void rank_fielders_by_meeting(MatchSession* match, const BallMeeting meetings[ROSTER_SIZE])
{
    const int catch_begin = team_player_begin((match->batting_team + 1) % 2);
    int order[ROSTER_SIZE];
    int count = 0;
    for (int s = 0; s < ROSTER_SIZE; s++) {
        if (player_is_fielding(match, catch_begin + s)) order[count++] = s;
    }
    // Stable insertion sort on <= 9 active fielders (preserves slot tie-break order).
    for (int i = 1; i < count; i++) {
        const int key = order[i];
        int j = i - 1;
        while (j >= 0 && meetings[key].ticks < meetings[order[j]].ticks) {
            order[j + 1] = order[j];
            j--;
        }
        order[j + 1] = key;
    }
    for (int j = 0; j < RANKED_FIELDERS_COUNT; j++) {
        if (j < count) {
            match->catching.chase_ranking[j] = catch_begin + order[j];
            match->catching.meeting_point[j] = meetings[order[j]].point;
        } else {
            match->catching.chase_ranking[j] = -1;
        }
    }
}

void rank_players_and_move_them(MatchSession* match, const ArenaGeometry* arena)
{
    // A new hit is first read: until the moment that takes has passed nobody sets off, and then everybody does.
    if (match->ball.reaction_ticks > 0) {
        match->ball.reaction_ticks--;
        match->chase_replan = CHASE_REPLAN_NONE;
        if (match->ball.reaction_ticks > 0) return;
        request_chase_replan(match, CHASE_REPLAN_AND_HAND_OVER);
    }
    if (ball_got_past(match)) request_chase_replan(match, CHASE_REPLAN);
    if (match->chase_replan != CHASE_REPLAN_NONE && match->ball.holder == -1) {
        BallMeeting meetings[ROSTER_SIZE];
        find_meetings(match, arena, meetings);
        rank_fielders_by_meeting(match, meetings);

        if (match->chase_replan == CHASE_REPLAN_AND_HAND_OVER) {
            match->catching.ranking_cursor = 0;
            change_player(match);
        } else {
            match->catching.ranking_cursor = -1;
        }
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
