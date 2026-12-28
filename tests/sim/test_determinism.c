#include "test_helpers.h"
#include <stdio.h>
#include "foundation.h"
#include "sim_harness.h"
#include "sim_observers.h"

// Run one AI-vs-AI half-inning at a fixed seed and return the rolling MatchSession
// fingerprint. Determinism means two such runs are byte-identical every frame.
static unsigned long long run_once(unsigned int seed)
{
    GameSetup setup;
    sim_make_normal_setup(&setup, 0, 1, CONTROL_AI, CONTROL_AI);

    SimGame* g = sim_create(&setup, seed);

    ChecksumObserver cs;
    checksum_observer_init(&cs);
    sim_attach(g, checksum_observer_hook, &cs);

    sim_run_until(g, sim_pred_half_inning_ended, 60000L);

    unsigned long long h = cs.hash;
    long frames = g->frame;
    sim_destroy(g);

    // Stash frame count alongside hash via the printf for diagnostics.
    printf("    seed=%u frames=%ld hash=%016llx\n", seed, frames, h);
    return h;
}

// The recorded behaviour baseline for the AI-vs-AI half-inning at seed 0x1234ABCD. This is a
// FINGERPRINT OF BEHAVIOUR, not of the struct layout: the checksum observer folds curated
// game-meaningful fields (positions, base ids, player states, ball, the engine seed, the legal
// counters), so adding or removing an unrelated field cannot move it — only the game playing out
// differently can.
//
// What it is for: a slice that claims to be behaviour-preserving can say so as a fact instead of a
// hope. A moved hash is then a leak to investigate, never something to re-baseline over. When a
// slice changes timing or the RNG on purpose, this constant is re-recorded DELIBERATELY, in that
// slice's own commit, alongside the argument for why the new behaviour is the intended one.
// Re-recorded 2026-08-27 by the fielder-movement slice, deliberately. The catching AI stopped
// puppeteering arrow keys and now declares a destination, so every fielder path in the game is
// walked by the engine instead of quantised to eight directions and re-aimed every tenth frame.
// Timing moves everywhere as a result; the argument that the new behaviour is the intended one is
// the fielding bands in test_ai_offense_breakdown, which were recorded on the OLD behaviour before
// any of this landed and all fifteen of which hold — with the defence measurably better
// (mean recovery 102.4 -> 101.1 frames, worst case 800 -> 558).
// Moved again within the same slice, deliberately, when the destination became bound to the fielder
// it was declared for: control passing mid-walk no longer hands the newcomer a point that meant
// something for somebody standing somewhere else. One frame of standing still instead of one frame
// walking the wrong way — and the fielding bands say the exactness pays for itself twice over
// (mean recovery 101.1 -> 99.0 frames, worst case 558 -> 324).
// The batter-selection slice HELD this hash and then moved it, and both halves are worth reading.
//
// Its first step deleted the AI's click-simulation walk through the batter offer, so a selection
// that wants a candidate other than the first is made in one frame instead of two per cycle step.
// Two of the three seeds this file runs moved; this one did not, because in its single hashed
// half-inning the AI wants the FIRST candidate all three times it is asked — and the old walk also
// selected immediately in that case, having no cycle step to spend. Measured, not assumed, and worth
// keeping: a green hash across a producer-side rewrite is evidence about the seed's coverage before
// it is evidence about the change.
//
// Re-recorded here by the slice's second step, deliberately. The batter's aim stopped being a held
// key and became a declared ANGLE that an engine behaviour walks the body to — the batting-side
// mirror of the fielder's destination. Timing moves because arrival is now exact: the key-driven
// version added a step only while the result stayed strictly inside the arc, so it stopped a step
// short of the end, and the AI, holding its key toward a target, overshot it by up to a full step.
// Both errors are doubled by the launch heading (theta = -arc_angle*2), so this is aim.
//
// The argument that the new behaviour is the intended one is the twenty bands in
// test_ai_offense_breakdown, recorded before any of this landed and all twenty holding — including
// the batting-selection bands added for this slice and the direction fan, which is what an aim
// change would break first. One further piece of evidence the bands do not assert: the AI-vs-AI net
// scored a RUN, which it has never done in this configuration. One run over 24 seeds is not a
// balance claim; it is a hint that being exact paid on this side of the field too, exactly as it did
// on the fielding side.
// Re-recorded again by the SWING slice, deliberately, and this one could not have been held. Three
// things move the fingerprint at once, and each is the point of the slice rather than a side effect:
//
//   1. The checksum's own field list changed. It used to fold the shared meter's counter; there is no
//      meter, so it folds the declared power and elevation instead. A fingerprint that tracks what a
//      producer DECLARED rather than what a meter had reached is the better instrument, and it cannot
//      agree with the old one by construction.
//   2. The AI's swing is no longer timed. It declared by releasing at a meter threshold, one lock
//      cycle late; it now declares two values the frame the ball is up. Reproducing the old timing
//      exactly would mean reproducing the lock cycle the slice exists to delete.
//   3. Power and elevation are independent now. The old elevation was read off a meter whose scale
//      moved with power, so the two were accidentally correlated — which is visible in the bands as
//      out-of-bounds falling from 12% to 4%, the extreme high-power-high-loft combinations having
//      stopped happening.
//
// The argument that the new behaviour is the intended one is the bands in test_ai_offense_breakdown,
// including five recorded on UNCHANGED code before this slice moved anything. The one that matters
// most: `swing elevation |V| mean` was 1.91 of a limit of 5 before and is 1.85 after — the batter
// meets the ball as centrally as it ever did, having got there by declaring a number instead of by
// timing a keypress. `whiffs caused by timing` is still zero, and the declaration margin the sim
// leaves before contact went from a mean of 35 frames (minimum 2) to a mean of 86 (minimum 73).
// Re-recorded once more by the swing slice's FEEL pass (2026-09-02), after the first play session
// reported the elevation meter unhittable. Three deliberate changes move it, and the bands argue for
// all three:
//
//   1. VERTICAL_ANGLE_LIMIT 5 -> 8. The timing tolerance is LIMIT/(GAIN*ball_vy), so this is the one
//      knob that widens every hit window without touching the difficulty GRADIENT between low and
//      high pitches — which lengthening the sweep cannot do, because the sweep clamps to the flight
//      and the ball speed then cancels out. The hardest swing goes 154ms -> 333ms.
//   2. The power meter sweeps ONCE and is then spent, instead of looping. A meter that never runs
//      out is not a decision, and it gave no cue to press during the windup.
//   3. The batting AI commits its power as early as it legally can, which is normally during the
//      pitcher's crouch. That is the batter's beat of the four-beat dance, and the AI now takes it
//      on the same terms a human does.
//
// Two stale reads were found on the way and are fixed here, both of which had been suppressing the
// offense: the gate consulted the referee's sticky bat_outcome, which survives into the next pitch's
// windup and refused every power committed during a crouch; and the client sized its elevation sweep
// from the ball's CURRENT vertical speed, which decays as the pitch rises, so a late commitment got a
// sweep of one or two frames. Contact went 88% -> 92%, and the AI-vs-AI net scores 3 runs where it
// has scored 0 or 1 for the whole refactor.
//
// NOT re-recorded on 2026-09-03, and that is the interesting part. Two more stale reads were fixed
// that day — the batter's window and the batting controller's plan lifetime both asked
// `pitch_state`, which consolidation holds at NONE right through any windup that follows a resolved
// pitch — and claim 3 above was measurably FALSE until they were: the AI took its beat during the
// crouch on a half-inning's OPENING pitch and on no other, and the controller re-decided its whole
// plan on every frame of every later windup. Repairing both changes the game (the two seeds in
// test_different_seeds_produce_different_games both moved) and **this seed's hash did not budge**.
//
// So read a green here for exactly what it is worth. It says this ONE game replayed identically; it
// does not say behaviour is unchanged, and here it was demonstrably not. The offense breakdown's 24
// seeds are what carried the argument that the repair was neutral in quality (every band held, with
// the bands freshly cut). A single-seed fingerprint is a tripwire, never a proof.
//
// Re-recorded 2026-10-11, deliberately, when `pitch_state` lost its windup state (the windup is the
// catching action's alone now). Two things move it. The checksum folds `pitch_state` raw, and on every
// half-inning's opening windup it used to read WINDUP where it now reads NONE — a byte, not a play.
// And one real change: starting a windup with the previous BALL still standing no longer makes
// consolidation react to that BALL a second time, so the free-walk calculation is no longer re-run
// mid-windup (42 golden runs: two offers had been raised in the middle of a pitch, now none, and the
// state validator holds it at none). Same frame counts on all three seeds, every band held.
//
// HELD 2026-10-27 when the flag moved onto the ball as `pitch_in_flight`, a yes/no: the checksum folds
// it as the code the enum used to have (2 in flight, 0 not), so a representation change is not a play.
//
// Re-recorded 2026-11-22, deliberately, by the pre-merge playtest fixes:
//   1. AI basemen who field away from their post now throw to an idle cover on their own base
//      (catching_ai_strategy.c).
//   2. Scoped batting-AI lift (batting_ai_strategy.c, batting_ai.c): style-specific power/elevation
//      profiles (downward bunts, full-power line-drive normal swings, fair lofted koppi), gap-weighted
//      angles, aiming during windup, runner-on-2nd/3rd strike-2 & batter-selection blind-spot fixes,
//      and replacing the platform-dependent RAND_MAX draw with 1000.
// Measured in test_ai_offense_breakdown (24 seeds x 3 half-innings): batters reaching first 109 -> 157,
// runs 1 -> 4, power mean 21.0 -> 25.1, with all other bands holding and 120/120 half-inning and
// 120/120 homerun-contest sweep seeds clean.
//
// Re-recorded 2026-11-24, deliberately, by Road-to-1.5 Slice 1: batting_ai.c::advance_runners_on_loose_hit
// now checks `foul_state == FOUL_STATE_NONE`, so the batting AI no longer mistakes a bounced foul ball
// (*laiton*) for a fair breakthrough (*läpilyönti*) and stops sprinting during the foul grace period.
// Confirmed isolated to that single guard (without it, every referee/§21/HomeRunView change preserves
// 0x913c1366ce25cc67ULL bit-for-bit; frame count on 0x1234ABCD stays 3977, and all 24 bands in
// test_ai_offense_breakdown hold).
// Re-recorded 2026-11-25, deliberately, by Road-to-1.5 Step 1 (§23 substrate pitch floor + ENFORCE
// free-walk cleanup):
//   1. PITCH_BASE_SPEED raised 0.065 -> 0.106 (keeping PITCH_POWER_CONSTANT 0.12 -> v0 in [0.106, 0.226],
//      apex 1.06 m..6.73 m above the pitcher's head), making sub-legal matala pitches physically
//      unrepresentable (§23 🔒) and ensuring every pitch clears SWING_PREPARATION_TICKS (60).
//   2. consolidation_update now runs enforce_legal_state before update_game_flow, evaluating §26
//      free walks synchronously on the tick a BALL resolves (deleting FreeWalkEntitlement.worked_out
//      and the legacy "Ghost Runner" exclusion that silently denied running batters at BASE_HOME).
// Isolated: change (2) alone held 0x01e1e9c35f42aee4ULL bit-for-bit on seed 0x1234ABCD and cleared
// all 5 Ghost Runner hits across the 66 golden runs; change (1) raises every pitch flight by ~27 frames
// (declaration lead mean 86.1 -> 112.5, all 24 bands in test_ai_offense_breakdown hold with 181 batters
// reaching first, 8 runs, 216 outs, 120/120 half-inning and 120/120 homerun-contest sweep seeds clean).
// Re-recorded 2026-11-25, deliberately, by Road-to-1.5 Slice 1A (koppi catch guard, lukkari evasion,
// and typed ball launches):
//   1. launch_batted_ball clears ball.released_by = -1 on bat contact (enabling kotipesäkoppi and
//      close-infield fly catches within 15u of the lukkari) and arms BallInfo.catch_delay_ticks = 18
//      (0.36 s reaction lock, preventing off-the-bat clips without shrinking CATCH_DISTANCE).
//   2. fielder_behaviours.c holds the lukkari at their evaded spot during pitch_in_flight (§25(4)) and
//      keeps basemen_replacements from pulling cover[0] (bottom_right_catcher) off his post while the
//      lukkari is inside HOME_RADIUS (drift at contact 5.21u -> 0.21u).
// Measured in test_ai_offense_breakdown (24 seeds x 3 half-innings): batters reaching first 181 -> 233,
// reached third 27 -> 42, runs 8 -> 10, mean frames to recover 100.4 -> 102.7, 216 outs, 120/120
// half-inning and 120/120 homerun-contest sweep seeds clean.
// Re-recorded 2026-11-26, deliberately, by Road-to-1.5 Slice 1B (explicit offense & defense AI
// strategy, pitch height variety, and koppi-aware balance):
//   1. batting_ai_strategy: named AIBattingStyle/AIFieldOccupancy enums; eliminated suicide bunts
//      with runners on base and in the homerun contest; aimed empty-base bunts 85% down the open
//      1st-base line (pulling 1B off the bag, 35% -> 50% safe); trimmed normal-swing angle to
//      ±0.36 and vertical profile to -0.018 ± 0.042 (foul rate 7.42% -> 4.57%, koppi 10.8% with
//      infield + outfield catches); extracted koppi-safe should_advance_on_loose_ball (breakthrough
//      or fair deep outfield z < -58) and exact ground-impact is_wrong_pitch(x, y, vx, vy, g, w).
//   2. pitching_ai_strategy: replaced flat medium-only tosses with explicit situational 5-band
//      low / medium / high-tolppa height tables (including empty bases), keeping strikes inside
//      ±PLATE_WIDTH/2 at all heights and ahead-in-count väärä at ±0.25.
//   3. catching_ai_strategy: replaced indirect determine_lead_base with determine_throw_target_base
//      so defense throws directly to a retreating runner's base and prioritizes stopping runs at home.
// Measured in test_ai_offense_breakdown (24 seeds x 3 half-innings): 1st 233 -> 257, 3rd 42 -> 56,
// runs 10 -> 20, fouls 7.42% -> 4.57%, koppi 10.8%, pitch height tiers 29%/31%/40%, 216 outs,
// 120/120 half-inning and 120/120 homerun-contest sweep seeds clean (HR pair scoring 18% -> 42%).
// Re-recorded 2026-11-28, deliberately, by Road-to-1.5 Step 1 (§24 syöttöoikeus pitch rights + AI
// throw-permission guard):
//   1. Strict Home -> Field Base -> Home pitch rights (HalfInningState.pitch_rights + batter_in_turn,
//      rules_pure/rules_pitch_rights.c, owned by referee.c; exempt in homerun contest per §8; preserved
//      across 1st/2nd-strike foul resets, revoked on 3rd-strike foul burn) enforced at pitch_may_begin
//      (RULE_PITCH_NEEDS_PITCH_RIGHTS).
//   2. catching_ai tosses to 1st when NEED_FIELD_BASE (while still prioritizing live runner plays)
//      and gates pitching + batter_ready_timer on PITCH_RIGHTS_GRANTED; batting_ai waits for
//      PITCH_RIGHTS_GRANTED before leading off bases.
//   3. catching_ai::throw_ball_to_base guards on throw_may_begin (isolated before §24: bit-for-bit
//      identical hash 0x2caf306cd3882ea4ULL, dropping RULE_THROW_TARGET_TOO_CLOSE refusals 2 -> 0
//      over 120 sweep seeds).
// Measured in test_ai_offense_breakdown (24 seeds x 3 half-innings): all 28 bands hold cleanly
// (pitches 832, contact 90.6%, 1st 288, 3rd 58, runs 22, outs 216, fouls 4.9%, koppi 12.6%),
// 120/120 half-inning and 120/120 homerun-contest sweep seeds clean (0 stalls, 0 invariant failures,
// 432 completed Home -> Field Base -> Home acquisitions, 0 refused throws/pitches).
// Re-recorded 2026-11-30, deliberately, by Road-to-1.5 Slice 1 (rules defect closure pass):
//   1. §8 extra contest-round parity: period += 1 (was += 2), get_batting_team_index uses odd parity
//      for period >= 5 so Round 2+ opens with Round 1's tasoittava team; player_renderer calls it too.
//   2. §18(1)/§34 strike-3 home safety & wounded retreats: strike 3 strips BASE_HOME safety immediately,
//      update_safety_status never restores BASE_HOME safety on arrival, and enforce_legal_state redirects
//      both strike-3 and WOUND_PENDING retreating batters forward.
//   3. §26 normal-play accepted free walks preserve HalfInningState.balls (only contest resets it).
//   4. §27 batter_order_index advances when the regular's turn concludes (§18) rather than on entry
//      (HalfInningState.batter_turn enum + pitch-start snapshot restored on 1st/2nd-strike fouls;
//      frozen once play_has_ended); check_next_batter_decision waits for BASE_HOME to clear before
//      opening offers.batter_seat (mean prompt-to-seating 239.0 -> 144.9 frames).
//   5. §30/§36 koppi evaluation: BallInfo.dropped_in_flight ensures bounced throws never unwound a
//      clean koppi; WOUNDING_CATCH_THRESHOLD tightened 1.0 s -> 0.5 s (+1.0 s fall margin only while
//      dropped_in_flight == 1); human lukkari KEY_2 routes to checkDrop during wounding evaluation.
// Measured in test_ai_offense_breakdown (24 seeds x 3 half-innings): all 28 bands hold cleanly
// (contact 90.05%, 1st 277, 3rd 49, runs 17, outs 216, fouls 4.47%, koppi 13.16%, prompt->seating
// 144.89), 18 whole matches (916,810 frames, 7 homerun contests) and world-only replays pass cleanly.
//
// Re-recorded 2026-12-01 deliberately after the ageless 1.5 roster pass in data/teams.xml
// (replacing the 2013 parody rosters with 96 unique >=2-player historical club-dynasty surnames and
// role-aligned 3-tier speed/power profiles). Team 0 (Vankkurit) and Team 1 (Huti) now have tuned
// pesäpallo lineup profiles (40/41=81 and 46/42=88), which intentionally alters batter/runner stats
// in this sim; all 28 AI-quality bands hold without modification (batters reaching 1st 260, runs 29,
// joker at-bats 20.90%) alongside 18 whole matches and world-only replays.
//
// Re-recorded 2026-12-02 deliberately after Pre-1.5 Session 2 fixed catching_ai.c's canSettle guard
// (requiring ball.holder == pitcherIndex so pickoff throws and ball recoveries reset
// batter_ready_timer instead of quick-pitching on arrival). All 28 AI-quality bands (contact 91.62%,
// 1st 242, 3rd 54, runs 26, outs 216, koppi 11.43%), 120 half-inning seeds, 18 whole matches
// (957,036 frames), and world-only replays pass cleanly.
//
// Re-recorded 2026-12-14 deliberately by Road-to-1.6 Arena Boundaries & Over-the-Fence Fly Balls:
//   1. Replaced the legacy [-101.2, +98.8] x [-140, +40] invisible box with shared pure ArenaGeometry
//      matching the intimate Finnish horseshoe stadium ([-50, +50] x [-120, +20] + angled corners).
//   2. Fielders and all ground-bounced, thrown, pitched, or dropped balls stay strictly inside the
//      stadium perimeter (clamping ball_target_point inside FENCE_OFFSET), while unbounced batted fly
//      balls above fence height (1.65 boards, 1.05 stand kick-walls) sail over with a simultaneous
//      laiton, bouncing off coarse stand/roof/scoreboard boxes or splashing into the lake.
// Measured in test_ai_offense_breakdown (24 seeds x 3 half-innings): all 28 AI-quality bands hold
// cleanly (contact 91.00%, 1st 255, 3rd 55, runs 21, outs 216, fouls 5.69%, koppi 11.92%, mean
// recovery 110.80 frames, worst 639, mean chase distance 11.87 vs 13.07 baseline), 18 whole matches
// (976,628 frames), world-only replays, and camera framing (7818/7818 frames) all pass cleanly.
// Re-recorded 2026-12-14 deliberately by Road-to-1.6 Returns Instead of Resets + PI Unification:
//   1. Replaced instant foul, contest-pair, and side-change teleports with engine-owned dead-ball
//      return choreography (ReturnPlayState, return_play.c) and repeat-safe INTENT_SKIP_RETURN.
//   2. Preserved kaari home_locations across fouls and contest pairs (no musical chairs) and
//      cleaned up ordinary-play out/wounded/scored return-to-home paths around the outside of kaari.
//   3. Widened foundation.h PI from 3.141f to full single-precision (unifying STADIUM_PI onto it).
// Measured in test_ai_offense_breakdown (24 seeds x 3 half-innings): all 28 AI-quality bands hold
// cleanly (contact 90.17%, 1st 242, 3rd 49, runs 19, outs 216, fouls 4.50%, koppi 13.90%, mean
// recovery 107.75 frames, worst 639, mean chase distance 10.70, mean step 0.11), 18 whole matches
// (896,139 frames), world-only replays, and seamless camera framing (0 cuts, 7233/7233 frames) pass.
// Re-recorded 2026-12-15 deliberately by Road-to-1.6 Layer 1B (24 Persistent Player Identities):
//   1. Phase 1 (pure structural migration, fielder speed flat): replaced the 21-slot index-range
//      layout with 24 persistent identities (Team 0 in 0..11, Team 1 in 12..23), MatchSession.batting_team,
//      FieldingPlayerState.post (0..8 active, -1 bench/batting), and bench-resting jokers walking to
//      kaari wings on side changes. Verified against HEAD across all 66 golden traces (zero live-play
//      diffs; only the intended 6-column period-break bench grid and bench-joker contest walks moved).
//   2. Phase 2 (gentle fielder athletics): wired fielder attributes.speed into fielder_movement.c
//      (±4% around RUN_SPEED at speed 3) and throwing attributes.power into throwing_system.c (±4%
//      around 1.0 at power 3), both defaulting cleanly to 1.0 for unset synthetic fixtures.
// Measured in test_ai_offense_breakdown (24 seeds x 3 half-innings): all 28 AI-quality bands hold
// cleanly (contact 89.63%, 1st 227, 3rd 57, runs 30, outs 216, fouls 2.89%, koppi 12.81%, mean
// recovery 109.49 frames, worst 652, mean chase distance 10.64, mean step 0.11), 18 whole matches
// (913,780 frames), world-only replays, and seamless camera framing (0 cuts, 5991/5991 frames) pass.
// Re-recorded 2026-12-15 deliberately by Road-to-1.6 Layer 1C (Artifact-Free Transitions, Dugouts & Pallopoika):
//   1. Bench-as-equipment-exchange routing on side changes (departing fielders and batters pass through
//      their own dugout apron at (±18, +16) to drop/pick up gloves and drop held balls before walking to
//      their exact post-reset spots, converging position, orientation, glove state, and idle mesh with
//      zero visual pop while keeping walked == skipped byte-identical).
//   2. Decoupled foul ball-flight watch and snappier body return (bodies start walking after a 15-25 tick
//      reaction beat while ReturnPlayState.dead_ball_settled holds on flying/bouncing/lake-splashing foul
//      balls + 30-tick linger, then reserves a bounded closing beat for deep fouls).
//   3. Exact arrival poses (ready batter resumes in BATTER_READY without a 1-frame walk flicker; resting
//      players orient toward pallopoika's toss origin matching initialize_spatial_player_information),
//      organic kaari spacing centered on (0, HOME_LINE_Z) inside the drawn chalk corridor, and relocated
//      pallopoika toss origin at (-8.40, 1.75, -0.95) clear of kotipolku and batted balls.
// Measured in test_ai_offense_breakdown (24 seeds x 3 half-innings): all 28 AI-quality bands hold cleanly
// (contact 89.51%, 1st 236, 3rd 39, runs 17, outs 216, fouls 4.05%, koppi 13.31%, mean recovery 109.69
// frames, worst 652, mean chase 10.61, mean step 0.11), 18 whole matches (1,026,330 frames),
// world-only replays, and seamless camera framing (0 cuts, 6772/6777 frames, largest swerve 0.30,
// turn 1.5 deg) all pass cleanly.
// Re-recorded 2026-12-16 deliberately by Road-to-1.6 Step C, Slice C2 (walk-outs, voittorinki, dugout spots):
//   1. Every entry onto the field is a skippable walk out of the dugouts (RETURN_ENTRANCE, begun by
//      engine_enter_field and ended by the half-inning recipe reusing the kaari it rolled), so this seed's
//      half-inning opens 878 ticks later (11797 -> 12723 frames) while its play is unchanged.
//   2. Each player owns one dugout spot (reset_dugout_spot) used by every route there, so bench jokers rest
//      and side changes swap gloves at different coordinates.
//   3. A match that ends gathers its winners in a voittorinki (RETURN_MATCH_END), and a dead batted ball
//      may clear the boards; neither reaches this half-inning.
// Measured in test_ai_offense_breakdown (24 seeds x 3 half-innings): all 28 AI-quality bands read the SAME
// numbers as at the previous re-baseline (contact 89.51%, 1st 236, 3rd 39, runs 17, outs 216, fouls 4.05%,
// koppi 13.31%, mean recovery 109.69 frames) - the engine's random stream is untouched and play itself does
// not move. 18 whole matches (1,095,609 frames), world-only replays, and camera framing (0 cuts, 6441/6446
// frames) pass.
// Re-recorded 2026-12-16 deliberately: the pallopoika's toss leaves his raised hand. It begins two ticks earlier on the
// very same arc (gravity alone acts on it, so the path is unchanged and the ball reaches the lukkari two ticks later),
// and the ball he holds through the walk-out is out of sight as every held ball is. This seed's half-inning runs
// 12723 -> 12725 frames; all AI-quality bands read the SAME numbers as before. 18 whole matches (1,074,615 frames)
// pass, playing other games than before as the later random draws shift.
// Re-recorded 2026-12-28 deliberately by Road-to-1.7 Slice 2 Step 2.1 (metres and nothing else, x1.155):
//   Every world length, speed, and acceleration in engine and client is multiplied by 1.155 so 1.0 world unit
//   equals 1.0 metre (1st base = 23.1 m -> 20.0 m in Step 2.2) with no intended change to gameplay. This
//   seed's half-inning runs the exact same 12725 frames; the hash changes because hashed coordinates are now
//   in metres (and last-bit float rounding shifts a few trajectories). All 28 AI-quality bands hold cleanly
//   (contact 89.77%, 1st 237, 3rd 40, runs 19, outs 216, fouls 4.42%, koppi 13.96%, mean recovery 110.10
//   frames, worst 652, mean chase 12.16 m, mean step 0.1257 m/tick), 18 whole matches (1,038,526 frames),
//   world-only replays, and the 160-match balance report (3.33 -> 3.41 reg runs/match) confirm parity.
// Re-recorded 2026-12-28 deliberately by Road-to-1.7 Slice 2 Steps 2.2 + 2.3 (official men's 42 m field,
// §6/§29(1) etukaari, 1.80 m bodies, ground-level y, unified accelerated running):
//   1. Official men's 42 m x 96 m field geometry (PLATE_WIDTH 0.60 m, HOME_LINE_Z -1.30 m, SIDELINE_APEX_Z
//      +0.569 m for exact 31.8 deg sidelines, ETUKAARI_RADIUS 2.70 m enforced in is_ball_out_of_bounds and
//      drawn in stadium chalk, 5 m / 7 m home circles, 3 m field bases, 40.5 m kotipolku, authentic 9-man
//      fielding posts, intimate human-scale stadium and camera reels, narrowed batting fan ±0.33).
//   2. Ground-level body anchor y = 0.0 m with PLAYER_SCALE = 0.2034 (1.800 m tall), BALL_HEIGHT_WITH_PLAYER
//      = 1.23 m, explicit CATCH_CENTER_HEIGHT = 0.95 m retiring the 2/5 body-y hack, and unified
//      player_run_speed (7.6..9.6 m/s) + smooth 9.0 m/s^2 acceleration shared by runners and fielders.
// Measured in test_ai_offense_breakdown (24 seeds x 3 half-innings): contact 90.27%, 1st 192, 3rd 70,
// runs 33, outs 215, fouls 11.21% (42 m + etukaari ahead of Step 2.4 air drag), koppi 17.24%, mean recovery
// 87.31 frames, worst 483, mean chase 11.81 m, mean step 0.0951 m/tick. 160-match balance report: 5.47 ± 0.64
// regulation runs/match (0.342 runs/team-inning, up from 3.41). 18 whole matches (743,252 frames) and
// world-only replays pass cleanly.
#define SIM_BEHAVIOUR_BASELINE_HASH 0x06729b673a6cf31dULL

int test_ai_vs_ai_determinism(void)
{
    unsigned long long a = run_once(0x1234ABCDu);
    unsigned long long b = run_once(0x1234ABCDu);
    ASSERT(a == b, "same-seed AI-vs-AI runs diverged (nondeterminism)");
    return TEST_PASSED;
}

// The necessary complement to the test above. "Same seed → same game" is satisfied just as well
// by a game with no randomness left in it at all: if a seed were zeroed on every reset, or a
// stream were never actually advanced, the determinism test would still pass while the game
// quietly played the identical inning forever.
//
// This matters directly for the engine/AI stream split: both streams are now seeded once at
// match start and owned by different structs, so a reset recipe clearing the wrong field is a
// real and silent hazard. Requiring different seeds to produce different games pins it.
int test_different_seeds_produce_different_games(void)
{
    unsigned long long a = run_once(0x0000AAAAu);
    unsigned long long b = run_once(0xBBBB0000u);
    ASSERT(a != b, "two different seeds produced an identical game — randomness is not reaching the sim");
    return TEST_PASSED;
}

// Determinism (above) proves the machine repeats ITSELF; this proves the machine still plays the
// SAME GAME it played before. The two are independent: a refactor that quietly changes when a
// fielder starts moving keeps every determinism property intact and still fails here.
//
// If this goes red, the question is never "what is the new number" — it is "what did I change about
// the game". The tests/sim box-score and offense-breakdown tests are the tools for answering it.
int test_sim_hash_matches_recorded_baseline(void)
{
    unsigned long long h = run_once(0x1234ABCDu);
    ASSERT(
        h == SIM_BEHAVIOUR_BASELINE_HASH,
        "the AI-vs-AI half-inning no longer plays out the same game (see the baseline constant above)"
    );
    return TEST_PASSED;
}
