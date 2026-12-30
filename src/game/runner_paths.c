/*
    runner_paths.c — a batting player runs the bases.

    Each base is a path point; a runner is sent toward the next or the previous one at his own running
    speed, or leads off the base he holds. Pure movement mechanics: the §32 permission to leave home is
    judged at the INGEST gate (ingest.c).
*/

#include "runner_paths.h"
#include "player_motion.h"
#include <math.h>
#include "field.h"
#include "world.h"
#include "rules_pure/base_control.h"
#include "vector_math.h"

void run_to_next_base(MatchSession* match, const FieldPositions* field_positions, int index, BaseID base)
{
    if (index != -1) {
        Vector3D target;
        // first we select the target corresponding to base argument
        if (base == BASE_HOME) {
            target.x = field_positions->first_base_run.x;
            target.z = field_positions->first_base_run.z;
            // here as it is the batter, we'll also stop any batting to be able to run freely.
            match->at_bat.cycle = BATTING_CYCLE_CLOSED;
        } else if (base == BASE_FIRST) {
            target.x = field_positions->second_base_run.x;
            target.z = field_positions->second_base_run.z;
        } else if (base == BASE_SECOND) {
            target.x = field_positions->third_base_run.x;
            target.z = field_positions->third_base_run.z;
        } else if (base == BASE_THIRD) {
            // if we are running home, there is the "flag" point, and we must change the direction there.
            // how it matters here is that if we have already passed the flag, we must run towards homebase,
            // if not, we must run towards flag.
            if (match->players[index].path.waypoint == 0) {
                target.x = field_positions->run_left_point.x;
                target.z = field_positions->run_left_point.z;
            } else if (match->players[index].path.waypoint == 1) {
                target.x = field_positions->home_run_point.x;
                target.z = field_positions->home_run_point.z;
            } else {
                return;
            }

        } else {
            return;
        }
        // and set it so that next player has to have a will of his own to run
        match->runner_commitments.armed[base] = 0;
        // set state to running, BUT only if we aren't already WOUNDED, OUT, or ADVANCING_FREELY
        // (which are terminal/override states that must not be downgraded)
        if (match->players[index].batting.presence.state != PLAYER_STATE_WOUNDED &&
            match->players[index].batting.presence.state != PLAYER_STATE_OUT &&
            match->players[index].batting.presence.state != PLAYER_STATE_ADVANCING_FREELY) {
            match->players[index].batting.presence.state = PLAYER_STATE_RUNNING;
        }
        // and we are moving forward
        match->players[index].path.going_forward = 1;
        // and run_to_target can continue the job with index and the already set target.
        run_to_target(match->players, index, &target);
    }
}

void run_to_previous_base(MatchSession* match, const FieldPositions* field_positions, int index, BaseID base)
{
    if (index != -1) {
        Vector3D target;
        // run to previous base works similarly to run to next base.
        // starting point here is that we arent on any base, and the base variable is telling us
        // the previous base
        if (base == BASE_HOME) {
            // so when batter returns, he will go to his ready position again.
            target.x = (float)(field_positions->pitch_plate.x + cos(ZERO_BATTING_ANGLE) * BATTING_RADIUS);
            target.z = (float)(field_positions->pitch_plate.z - sin(ZERO_BATTING_ANGLE) * BATTING_RADIUS);
        } else if (base == BASE_FIRST) {
            target.x = field_positions->first_base_run.x;
            target.z = field_positions->first_base_run.z;
        } else if (base == BASE_SECOND) {
            target.x = field_positions->second_base_run.x;
            target.z = field_positions->second_base_run.z;
        } else if (base == BASE_THIRD) {
            // here we again select the target by our current location relative to flag
            if (match->players[index].path.waypoint == 0) {
                target.x = field_positions->third_base_run.x;
                target.z = field_positions->third_base_run.z;
            } else if (match->players[index].path.waypoint == 1) {
                target.x = field_positions->run_left_point.x;
                target.z = field_positions->run_left_point.z;
            } else {
                return;
            }

        } else {
            return;
        }

        // and set it so that next player has to have a will of his own to run
        match->runner_commitments.armed[base] = 0;
        // we arent going forward
        match->players[index].path.going_forward = 0;
        // set state to running, BUT only if we aren't already WOUNDED, OUT, or ADVANCING_FREELY
        // (which are terminal/override states that must not be downgraded)
        if (match->players[index].batting.presence.state != PLAYER_STATE_WOUNDED &&
            match->players[index].batting.presence.state != PLAYER_STATE_OUT &&
            match->players[index].batting.presence.state != PLAYER_STATE_ADVANCING_FREELY) {
            match->players[index].batting.presence.state = PLAYER_STATE_RUNNING;
        }
        // and run_to_target can handle the rest

        run_to_target(match->players, index, &target);
    }
}

void send_armed_runner(
    MatchSession* match, const RefereeState* referee, const FieldPositions* field_positions, BaseID base
)
{
    if (!match->runner_commitments.armed[base]) return;
    match->runner_commitments.armed[base] = 0;
    run_to_next_base(match, field_positions, get_base_controller(match, referee, base), base);
}

// Clear, visible pre-pitch leads along the basepath from 1st and 2nd base (measured from base centre,
// well outside the 3 m base arc while remaining safely returnable against a pickoff throw from home).
#define FIRST_BASE_LEAD_CLEAR (BASE_RADIUS + 2.2f)
#define SECOND_BASE_LEAD_CLEAR (BASE_RADIUS + 4.5f)

void lead_from_base(PlayerInfo* playerInfo, const FieldPositions* field_positions, int index)
{
    if (index != -1) {
        int done = 0;
        Vector3D target;
        // now to lead off we must be either on first base or second base, as it doesnt make much sense in
        // third base nor in homebase.
        if (playerInfo[index].batting.presence.base_id == BASE_FIRST) {
            // Step clearly out along the 1st->2nd line so a leading runner looks unmistakably off the 3 m arc.
            const float dx = field_positions->second_base_run.x - field_positions->first_base_run.x;
            const float dz = field_positions->second_base_run.z - field_positions->first_base_run.z;
            const float len = fmaxf(hypotf(dx, dz), EPSILON);
            const float clear_x = field_positions->first_base.x + FIRST_BASE_LEAD_CLEAR * dx / len;
            const float clear_z = field_positions->first_base.z + FIRST_BASE_LEAD_CLEAR * dz / len;
            target.x = playerInfo[index].body.location.x + LEAD_STEP * dx;
            target.z = playerInfo[index].body.location.z + LEAD_STEP * dz;
            if (target.x < clear_x) {
                target.x = clear_x;
                target.z = clear_z;
            }
            // if we go over half way, we disallow any leading, you should just run from there.
            if (playerInfo[index].body.location.x > field_positions->first_base_run.x + 0.5f * dx) done = 1;
        } else if (playerInfo[index].batting.presence.base_id == BASE_SECOND) {
            // Step clearly out along the 2nd->3rd line.
            const float dx = field_positions->third_base_run.x - field_positions->second_base_run.x;
            const float dz = field_positions->third_base_run.z - field_positions->second_base_run.z;
            const float len = fmaxf(hypotf(dx, dz), EPSILON);
            const float clear_x = field_positions->second_base.x + SECOND_BASE_LEAD_CLEAR * dx / len;
            const float clear_z = field_positions->second_base.z + SECOND_BASE_LEAD_CLEAR * dz / len;
            target.x = playerInfo[index].body.location.x + LEAD_STEP * dx;
            target.z = playerInfo[index].body.location.z + LEAD_STEP * dz;
            if (target.x > clear_x) {
                target.x = clear_x;
                target.z = clear_z;
            }
            if (playerInfo[index].body.location.x < field_positions->second_base_run.x + 0.5f * dx) done = 1;
        } else {
            done = 1;
        }
        // if our
        if (done == 0) {
            // walk to our target
            move_to_target(playerInfo, index, &target);
            // now we in fact are leading
            playerInfo[index].batting.presence.state = PLAYER_STATE_LEADING;
            // but we dont set going forward flag.
            playerInfo[index].path.going_forward = 0;
        }
    }
}
