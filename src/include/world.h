#ifndef WORLD_H
#define WORLD_H

// The physical World — MatchSession and everything it holds: the players, the ball, the catching team's
// control and posts, the actions in progress, the at-bat, the frame's events. Blittable: no pointers (a test
// holds that). It includes nothing of the legal world (rules_state.h) and nothing of a controller's memory,
// so code holding only this header can name neither.

#include "foundation.h"
#include "player_events.h"

typedef enum {
    PLAYER_STATE_IDLE = 0,
    PLAYER_STATE_AT_BAT,
    PLAYER_STATE_ON_BASE, // Replaces isOnBase=1
    PLAYER_STATE_RUNNING, // Replaces isOnBase=0, out=0, wounded=0
    PLAYER_STATE_ADVANCING_FREELY, // Replaces takingFreeWalk=1
    PLAYER_STATE_LEADING, // Replaces leading=1
    PLAYER_STATE_OUT, // Replaces out=1
    PLAYER_STATE_WOUNDED, // Replaces wounded=1
    PLAYER_STATE_SCORED // Explicit state for having scored
} PlayerUnitState;

// ball related information
typedef struct _BallInfo {
    Vector3D velocity;
    Vector3D location;
    Vector3D previous_location;
    int visible; // is ball visible. ball is not visible when some player has it
    int moving; // is ball moving, only update player orientations and ball's position if ball is moving
    int flight_has_hit_ground; // has the ball hit ground
    int on_ground; // is ball rolling on ground
    int hit_ground_to_unwound; // set to 1 on ground contact to cancel an active wounding evaluation (tactical drop);
                               // cleared on pitch/bat launch and reset, never on catch (so a same-frame drop bounce
                               // still cancels wounding in ADJUDICATE).
    int needs_move_update; // when ball having players' velocity changes, ball's velocity must change too
    int sync_previous_location; // when ball stops, we must sync previous_location and location.

    // What the loose ball's current flight IS, beside what it is doing. Both are set when the ball leaves
    // a hand and gone by the time a hand has it again, which is the same lifetime as
    // flight_has_hit_ground's — so they live with it, on the ball, rather than in a grab-bag of
    // "action info" beside it.
    //
    // A pitched ball in the air, not yet judged: set at the release, and over when the bat meets it or
    // the referee pronounces the pitch (the first time it touches the ground). Exactly that question and
    // no other — the windup is the catching action's, and pitch_is_being_delivered asks both.
    int pitch_in_flight;
    // The base a thrown ball was thrown toward, BASE_NONE for any other flight: set at the release and
    // cleared by the catch that ends it. Basemen read it so the one being thrown to stays on his base.
    BaseID thrown_to;
    // 1 while a ball deliberately dropped via launch_dropped_ball (§30 tactical drop) is loose;
    // cleared by every other launch (pitch, hit, throw) and on catch. Only a dropped flight may
    // set hit_ground_to_unwound on ground contact or extend the tactical-drop fall margin.
    int dropped_in_flight;
    // 1 while a batted ball is loose (set by launch_batted_ball, cleared on any other launch, catch,
    // or reset). Distinguishes an unbounced batted fly ball (which may clear the arena fence height
    // with a simultaneous laiton) from throws, pitches, drops, and the initial reset toss.
    int batted_in_flight;
    // 1 once an unbounced batted fly ball has cleared the arena perimeter above the fence height;
    // cleared on any launch, catch, or reset. While set, the ball ignores the interior fence, cannot
    // be caught, and bounces off coarse outer stadium obstacles, splashes in the lake, or rolls on
    // outer grass until the foul reset runs.
    int left_arena;

    // Who has the ball: the player holding it, -1 while it is loose. And who let go of it last — set by
    // every release from a fielder's hand (a pitch, a throw, a drop) so a fielder cannot catch what he
    // has just released before it touches the ground; cleared to -1 on bat contact so a batted ball
    // never inherits the pitcher's self-catch guard.
    int holder;
    int released_by;
    // Physical reaction-time lock on a newly batted ball: set on bat contact, decremented at the end of
    // SIMULATE, cleared on catch or any new launch. Keeps the lukkari's catch sphere from snatching hard
    // hits 20–180 ms off the bat while letting any fielder (including the lukkari on a kotipesäkoppi)
    // catch genuine pop-ups and fly balls.
    int catch_delay_ticks;
} BallInfo;
// The catching team's own engine state — facts about fielding, owned by the engine, written by
// ingestion and by the engine's own behaviours, read by both.
//
// `controlled_move_target` is what an INTENT_MOVE_TARGET becomes: nothing intent-shaped survives the
// gate, so the message is gone by the end of ingestion and only this destination remains. The
// `_active` flag is load-bearing rather than tidiness — a zeroed Vector3D is a real point on the
// field (the middle of the home area), so "nobody has said where yet" has to be representable as
// something other than the origin, or every reset would quietly send the fielder home.
typedef struct _CatchingTeamState {
    Vector3D controlled_move_target;
    int controlled_move_target_active; // 0 = no destination declared (fresh match, or after a reset)

    // WHO the destination was given to. A message says "the fielder I am steering goes here", and
    // the gate binds that to whoever is controlled at the top of the tick — the interpretation step
    // doing its job, turning a producer's sentence into engine terms.
    //
    // Without it a destination outlives the fielder it was meant for: control passes at the catch,
    // and the newcomer inherits a point that meant something for somebody standing somewhere else.
    // One frame, and small — but a destination that belongs to nobody in particular is an invalid
    // state left representable, and the producer re-declares on the very next frame anyway, so the
    // cost of being exact is a single frame of standing still.
    int controlled_move_target_for;

    // Where the engine reckons the ball can next be met: the prediction it ranks fielders against
    // and walks the auto-chasers to, and the point a catching controller aims its fielder at.
    // Computed from the ball's flight by the fielders' chase ranking (fielder_behaviours.c), whenever a
    // chase re-plan is asked for — not every frame.
    //
    // It lived in CameraState until the movement slice, which was simply the wrong drawer — a
    // fielding fact filed with the view vectors. Nothing about the camera ever read it; the comment
    // that said so was false, and the compiler had no way to notice.
    Vector3D ball_target_point;

    // CONTROL — which fielder the catching team's controller steers, and the fielders it can hand control
    // to. Control follows the ball: whoever catches it is controlled, a throw lets go of control, and the
    // ranking re-plans who chases (rank_players_and_move_them).
    int controlled_fielder; // -1 when nobody is controlled
    int chase_ranking[RANKED_FIELDERS_COUNT]; // the fielders best placed to meet the ball, best first
    int ranking_cursor; // which entry of chase_ranking control was last handed to; -1 when none was
} CatchingTeamState;
typedef struct _PlayerBody {
    Vector3D location;
    Vector3D previous_location;
    Vector3D home_location;
    Vector3D target_location;
    Vector3D velocity;
    Vector3D orientation;
} PlayerBody;

typedef struct _PlayerPathState {
    int arrived_at_base; // Raised by the body step, consumed within the same SIMULATE.
    int waypoint; // 0..2 for the third-home route and for terminal exit choreography.
    int going_forward;
} PlayerPathState;

// Loaded from the club roster at match start for all 24 players.
typedef struct _PlayerAttributes {
    int speed;
    int power;
} PlayerAttributes;

typedef enum { JOKER_REGULAR = 0, JOKER_AVAILABLE = 1, JOKER_USED = 2 } JokerStatus;

// Physical participation and base progress; legal safety/status stay with the referee.
typedef struct _BattingPresence {
    PlayerUnitState state;
    BaseID base_id;
} BattingPresence;

// No display number lives here: the HUD derives a batter's number from the batting order, or from the
// contest pair, each frame (game_screen.c, hud_figures), so it can never disagree with either.
typedef struct _BattingPlayerState {
    JokerStatus joker;
    BattingPresence presence;
} BattingPlayerState;

typedef enum { TEAM_BATTING = 0, TEAM_CATCHING = 1 } TeamSide;

typedef enum { REPLACEMENT_IDLE = 0, REPLACEMENT_ACTIVE = 1 } ReplacementState;

typedef struct _PlayerMotion {
    int moving;
    int running; // Also locks automatic facing, even when stationary.
    int following_target;
    int sync_previous_location; // One body-step request to catch interpolation up after a stop.
} PlayerMotion;

typedef struct _FieldingPlayerState {
    int post; // 0..PLAYERS_IN_TEAM-1 for active defensive posts; FIELDING_POST_BENCH (-1) for bench jokers and batting
              // team.
    int near_home; // Cached proximity to the formation post.
    ReplacementState replacement;
    BaseID replacement_base;
    int busy_catching;
    int throw_recovery_ticks; // Physical movement lock; decremented at the end of SIMULATE.
} FieldingPlayerState;

typedef struct _PlayerInfo {
    PlayerBody body;
    TeamSide side; // TEAM_BATTING or TEAM_CATCHING for the current half-inning.
    PlayerMotion motion;
    FieldingPlayerState fielding;
    PlayerAttributes attributes;
    BattingPlayerState batting;
    PlayerPathState path;
    PlayerActivityEvents events; // Drained at the SIMULATE boundary and again by CLEAR.

} PlayerInfo;

// Which fielder keeps which base: the baseman of each base, and the fielder who covers it while its
// baseman is away. Set when a half-inning is set up and unchanged through it — the catching team's
// formation, not something a play moves.
typedef struct _FieldingPosts {
    int baseman[BASE_COUNT];
    int cover[BASE_COUNT];
} FieldingPosts;

// One-tick physical facts, drained by CLEAR. Read by the referee and the tick's output assembly, never by
// controllers.
typedef struct _GameEvents {
    // Event flags (cleared each frame)
    int catch_made; // Fly ball was caught
    int player_arrived_at_base; // Runner arrived at base

    int pitch_released; // Ball left pitcher's hand
    int ball_hit_by_bat; // Bat made contact
    int ball_missed_by_bat; // Bat swung and missed
    int ball_hit_ground; // Ball touched the ground for the first time this flight
    int ball_bounced_ground; // Ball bounced on the ground this frame (first or subsequent bounce)
    int ball_bounced_wall; // Ball bounced off an arena board, kick-wall, or outer stand/scoreboard obstacle
    int ball_left_arena; // Unbounced batted fly ball cleared the arena fence height this frame
    int ball_splashed_lake; // Over-the-fence ball hit the lake this frame
    int free_walk_accepted; // Player accepted free walk
    int batter_entered; // New: Signal that new batter is ready
} GameEvents;

// The two questions the engine puts to the batting side and waits on: who takes the bat next (§27), and
// whether the lead runner takes the free walk (§26). Consolidation raises each; its answer, a reset, or
// the situation that raised it going away closes it. Only that a question is OPEN lives here — what a
// free walk would give, and to whom, is the entitlement below, which has a lifetime of its own.
typedef struct _BattingOffers {
    int batter_seat; // a batter is wanted: somebody may be named to take the bat
    int free_walk; // the entitled runner may take the free walk, or decline it
} BattingOffers;

// §26: what the latest BALL entitles the batting side to — the lead runner, and the base he would walk
// from — worked out on the tick the BALL resolves.
typedef struct _FreeWalkEntitlement {
    int runner; // the lead runner it entitles; -1 when nobody is
    BaseID from; // the base he would walk from; BASE_NONE when nobody is
} FreeWalkEntitlement;

// What the catching team's ball-holder is doing with the ball, if anything. One at a time, which is
// why it is one tag: a pitch and a throw both claim the same hands, and two independent flags would
// leave "both at once" representable.
typedef enum { CATCHING_ACTION_NONE = 0, CATCHING_ACTION_THROWING, CATCHING_ACTION_PITCHING } CatchingActionKind;

// A pitch being delivered. The power is known from the first frame, because it is what sizes the
// windup; the aim may arrive at any point before release. A windup that runs out unaimed is a
// valesyöttö, which needs no value of its own: it is simply a pitch that was never aimed.
typedef struct _PitchWindup {
    float power; // [0,1]
    int aimed; // 0 until a direction has been declared — 0.0 is a real direction, straight over the plate
    float direction;
} PitchWindup;

// A throw being gathered. The target is known from the first frame, because it is what the thrower
// turns to face; the power may arrive later, and the ball leaves once it has and the windup for it has
// elapsed. `distance` and `direction` are the line to the target, latched when the gather began.
typedef struct _ThrowWindup {
    BaseID target;
    int powered; // 0 until a power has been declared
    float power;
    float distance;
    Vector3D direction;
} ThrowWindup;

// The catching action in progress — the values a producer declared and the clock the engine runs them
// on, in ONE record because they are one fact: "is the ball-holder pitching or throwing, with what, and
// for how long". They used to be two halves, a declaration the producer drove through phases and a
// clock the engine kept beside it, and the producer had to read the declaration back to know which
// phase it was in. Now the engine owns the whole answer and producers contribute values to it.
//
// `timer` counts frames since the windup began and is the master of the cadence: it decides the
// release, and the animation follows it, never the reverse — it runs identically headless. The record
// is zeroed when the action resolves, which is the engine's "this one is done", and is nobody's
// message. Which half of the union means anything is said by `kind`, as with IntentMessage.
typedef struct _CatchingAction {
    CatchingActionKind kind;
    int timer;
    union {
        PitchWindup pitch;
        ThrowWindup throw;
    } as;
} CatchingAction;

// The swing, as the engine owns it — the values a producer has declared and the clock that consumes
// them, in ONE struct because they are one fact: "is a swing being assembled, with what, and how long
// until it is used". The catching side's CatchingAction is the same shape.
//
// The `_active` flags are load-bearing, not tidiness — the same argument `controlled_move_target_active`
// carries on the fielding side. Zero is a real power (the softest bunt) and a real vertical (the
// bottom of the sweep), so "nobody has declared one yet" cannot be represented by the value alone.
// Reading a value nobody set is not hypothetical here: the count the old code read at contact was
// reset by neither the per-at-bat init nor the power selection, so a batter who never clicked could
// swing on the PREVIOUS at-bat's number.
//
// There is no `phase` and no "window open" flag. How far along a swing is, is not a thing a producer
// tells the engine; and whether one may be declared at all is derived from durable world state at the
// gate (swing_may_be_declared), so there is no second copy of it to keep true.
typedef struct _SwingActualization {
    int contact_frame; // the at-bat's flight_frame on which the bat meets the ball; from the ball, at release
    int power_active;
    float power;
    int vertical_active;
    float vertical;
    // The bat has already met this ball — set the moment the swing resolves, hit or miss. It is the
    // one fact behind two questions that used to be asked of two different things: the INGEST gate's
    // "is this swing still open?" and the actualizer's "have I already fired?". The actualizer used
    // to ask the referee's sticky bat_outcome, which is legal state with a longer life than the play
    // it describes — the same reading that, tried at the gate, refused every power committed during
    // a windup. Here it lives with the swing and dies with it.
    int consumed;
} SwingActualization;

// Where the batting cycle has got to — one pitch faced, from the ready spot to the end of the follow-through.
// One value where there used to be three flags (ready, setup-pending, going-on) written at six sites, whose
// eight combinations held four meanings; measured over every golden run before the merge, those four were
// the only ones that ever occurred, so nothing was lost by making the other four unsayable.
typedef enum {
    BATTING_CYCLE_CLOSED = 0, // nobody at the ready spot: no batter yet, walking up, or set off for first
    BATTING_CYCLE_ARRIVED, // at the ready spot; the cycle opens, and the body is set up, once no pitch is in the air
    BATTING_CYCLE_AWAITING_PITCH, // open, standing ready, no ball released to him yet
    BATTING_CYCLE_FACING_PITCH // the ball was released to him; open until the follow-through has played out
} BattingCycle;

// The batter at the plate, as the engine runs him: one struct because it is one physical lifetime
// — the pitch/swing cycle at the plate, cleared whole on every reset. The batter's legal §32 right
// to leave home lives with the at-bat counts in HalfInningState, owned by the referee.
typedef struct _AtBat {
    BattingCycle cycle;

    SwingActualization swing; // the batter's declared values and the frame they are consumed on

    // The body through the cycle. Set up when the cycle opens; the engine walks it, never a producer.
    int flight_frame; // frames of the pitch's flight the batter has watched; contact_frame is counted on it
    int flight_clock_running; // the release has been seen and flight_frame is counting
    float arc_angle; // where on the arc round the pitching plate he stands; walked toward the declared aim
    float step_in; // how far he has stepped in toward the plate, a fraction of the batting radius
    float step_in_speed;
    float step_in_limit; // how far the body's shape lets him step in — a swing, a bunt or spread hands
    int swing_stopped; // withdrawn, or never begun: the bat is not coming
    int swing_started; // the swing's step-in and animation have begun
    int pose_dirty; // location and orientation are to be recomputed from arc_angle and step_in this frame
} AtBat;

// Re-plan the chase. Something has just changed the ball's flight — a throw, a hit or a drop sent it off,
// or it bounced, came to rest or met the fence — so the fielders' ranking and the point the ball can next
// be met are out of date. Whatever changed the flight raises the request; the ranking
// (rank_players_and_move_them) answers it later in the same tick and is the one thing that clears it, so
// nothing is ever pending at a frame boundary, and the state validator holds that.
//
// A throw, a hit and a drop also hand control to the best-placed fielder; a bounce or the fence only
// re-plans. One value and not two flags: "hand control over" without "re-plan" was representable as two
// flags and meant nothing. Raising never lowers (request_chase_replan), so a bounce in the tick of a hit
// keeps the hit's hand-over.
typedef enum { CHASE_REPLAN_NONE = 0, CHASE_REPLAN, CHASE_REPLAN_AND_HAND_OVER } ChaseReplan;

// The runners told to go, per base. A RUN_FORWARD on a settled runner arms him, and the engine fires the order
// at the next moment he can go on: a base runner told before the pitch sets off as it leaves the hand, one told
// while it is in the air sets off when the bat meets it, and the batter always waits for the bat. The release
// fires every base runner's order, so one still standing during a flight was given in it, and nothing needs to
// say so. An order outlives a valesyöttö, and the batter's a missed swing too; a base runner's given in the
// flight lapses when the pitch comes down unhit. A RUN_BACK disarms it, and it is taken off the base the moment
// its runner leaves it by any run. Keyed by base and not by player because the order is "whoever is on this base",
// as the controller who gave it saw it.
typedef struct _RunnerCommitments {
    int armed[BASE_COUNT];
} RunnerCommitments;

// Which dead-ball return choreography is underway, if any. Physical state owned by MatchSession:
// every peer runs the same walk/jog toward destinations derived from the reset recipe, and either
// team may finish it early with INTENT_SKIP_RETURN, reaching the exact same post-reset World.
typedef enum {
    RETURN_NONE = 0,
    RETURN_FOUL = 1,
    RETURN_CONTEST_PAIR = 2,
    RETURN_SIDE_CHANGE = 3,
    RETURN_BREAK_EXIT = 4,
    RETURN_ENTRANCE = 5, // both teams walk out of their dugouts onto a fresh half-inning
    RETURN_MATCH_END = 6 // the match is won: the winners gather in their voittorinki, the others go to their dugout
} ReturnKind;

// Whether this walk is a phase's last: a period or a contest round breaks, or the match is over. No reset follows it.
// Its end is where the World rests, the walk still named and everyone arrived, until the next phase sets out its own.
static inline int return_closes_phase(ReturnKind kind)
{
    return kind == RETURN_BREAK_EXIT || kind == RETURN_MATCH_END;
}

// A walk that leads back to the same play with the same hands: after an illegal hit, and between a contest's pairs.
static inline int return_resumes_play(ReturnKind kind)
{
    return kind == RETURN_FOUL || kind == RETURN_CONTEST_PAIR;
}

typedef enum {
    RETURN_BENCH_NONE = 0, // direct route (no dugout equipment exchange)
    RETURN_BENCH_PENDING = 1, // heading to own team bench to swap glove / drop ball
    RETURN_BENCH_DONE = 2 // exchanged equipment at bench, heading to final destination
} ReturnBenchStage;

typedef enum { ENTRANCE_DUGOUTS = 0, ENTRANCE_TOSS } EntranceFormation;

typedef enum {
    RETURN_ARRIVAL_DEFAULT = 0, // idle stance facing pallopoika (BALL_INIT_LOCATION)
    RETURN_ARRIVAL_BATTER_READY = 1, // batter-ready stance at the plate
    RETURN_ARRIVAL_CONTEST_RUNNER = 2, // 3rd-base / waiting-queue runner facing pitch plate
    RETURN_ARRIVAL_VOITTORINKI = 3 // a winner in the ring round home plate, facing its centre
} ReturnArrivalPose;

#define RETURN_SWING_FOLLOWTHROUGH_CAP_TICKS 95

typedef struct _ReturnPlayState {
    ReturnKind kind;
    EntranceFormation entrance; // starting formation for RETURN_ENTRANCE
    int phase_ticks; // ticks elapsed since the return began
    int hold_ticks; // brief reaction beat before bodies start returning
    int ball_settle_ticks; // consecutive ticks the dead ball has been settled (held or stopped/slow)
    int settled_ticks; // ticks elapsed since dead_ball_settled became 1
    int min_settled_ticks; // minimum post-settle beat before completing a deep dead-ball return
    int deadline_ticks; // bounded safety ceiling so no return can ever stall
    int walking; // 0 during brief reaction beat, 1 once bodies are walking/jogging back
    int dead_ball_settled; // 0 while dead foul ball is still flying/bouncing/splashing + linger; 1 once settled
    int finished; // 1 when all settled (+ closing beat), deadline elapsed, or skip requested (read by referee)
    int closing_beat_ticks; // how long everyone stays where they arrived before the return ends (a celebration)
    int arrived_ticks; // ticks since every body arrived
    int skip_requested; // 1 when INTENT_SKIP_RETURN was accepted
    int has_next_home_locations; // 1 when the kaari spots were rolled ahead (a side change or a walk-out)
    Vector3D target_location[TOTAL_PLAYERS];
    Vector3D bench_location[TOTAL_PLAYERS];
    Vector3D waypoint_location[TOTAL_PLAYERS];
    int has_waypoint[TOTAL_PLAYERS];
    ReturnBenchStage bench_stage[TOTAL_PLAYERS];
    ReturnArrivalPose arrival_pose[TOTAL_PLAYERS];
    int arrived[TOTAL_PLAYERS];
    int move_mode[TOTAL_PLAYERS]; // -1 = force refresh, 0 = stopped, 1 = walking, 2 = jogging
    Vector3D next_home_location[ROSTER_SIZE];
} ReturnPlayState;

typedef struct _MatchSession {
    // 24 persistent player identities: Team 0 occupies 0..ROSTER_SIZE-1, Team 1 occupies ROSTER_SIZE..TOTAL_PLAYERS-1.
    // Every physical player reference (ball.holder, controlled_fielder, chase_ranking, fielding_posts,
    // free_walk.runner) is a permanent PlayerId in 0..TOTAL_PLAYERS-1 (-1 for none). Side changes flip `batting_team`,
    // `side`, and `fielding.post` in place without swapping array slots.
    PlayerInfo players[TOTAL_PLAYERS];
    int batting_team; // 0 or 1 — which team currently bats (synced with get_batting_team_index on init/side change)
    CatchingTeamState catching;
    FieldingPosts fielding_posts;
    GameEvents events; // MILESTONE 16 - Event notifications (Phase 1)
    BattingOffers offers;
    FreeWalkEntitlement free_walk;
    CatchingAction catching_action; // the pitch or throw in progress, if any
    AtBat at_bat;
    ChaseReplan chase_replan; // one tick long: raised by a change of flight, answered by the ranking
    RunnerCommitments runner_commitments;
    ReturnPlayState return_play; // the walk underway, if any: a dead-ball return, a walk-out, or the match end
    BallInfo ball;

    // The engine's random stream. This is World state, not an ambient service: under the tick
    // equation World(T) = tick(World(T-1), messages), a snapshot that omits the seed cannot
    // re-tick to the same world. It therefore lives in the struct whose lifetime it matches (the
    // match) and rides every snapshot — including state_validator's memcpy of this struct, which
    // was silently incomplete while the seed was a main.c local.
    //
    // Set once at match start (initialize_game_from_menu) and then advanced only by engine draws.
    // No reset recipe clears it: it is one continuous stream for the whole match, not per-play state.
    unsigned int rng_seed;
} MatchSession;

static inline int team_player_begin(int team)
{
    return team * ROSTER_SIZE;
}

static inline int team_player_end(int team)
{
    return (team + 1) * ROSTER_SIZE;
}

static inline int team_player_id(int team, int slot)
{
    return team * ROSTER_SIZE + slot;
}

static inline int player_team(int id)
{
    return id / ROSTER_SIZE;
}

static inline int player_slot(int id)
{
    return id % ROSTER_SIZE;
}

static inline int player_is_batting(const MatchSession* m, int id)
{
    return id >= team_player_begin(m->batting_team) && id < team_player_end(m->batting_team);
}

static inline int player_is_fielding(const MatchSession* m, int id)
{
    return id >= 0 && id < TOTAL_PLAYERS && !player_is_batting(m, id) &&
           m->players[id].fielding.post != FIELDING_POST_BENCH;
}

static inline int player_is_bench_joker(const MatchSession* m, int id)
{
    return id >= 0 && id < TOTAL_PLAYERS && !player_is_batting(m, id) &&
           m->players[id].fielding.post == FIELDING_POST_BENCH;
}

// Whether player `id` is currently wearing a fielding glove: active fielders during live play,
// switching individually at each player's team dugout bench during entrances, side changes and breaks.
static inline int player_wears_glove(const MatchSession* m, int id)
{
    if (id < 0 || id >= TOTAL_PLAYERS) return 0;
    const int base = player_is_fielding(m, id);
    if (m->return_play.kind == RETURN_SIDE_CHANGE && m->return_play.bench_stage[id] == RETURN_BENCH_DONE) {
        return !base;
    }
    if (m->return_play.kind == RETURN_ENTRANCE && m->return_play.bench_stage[id] == RETURN_BENCH_PENDING) {
        return 0;
    }
    if (return_closes_phase(m->return_play.kind) && m->return_play.bench_stage[id] == RETURN_BENCH_DONE) {
        return 0;
    }
    return base;
}

// Whether player `id` holds the bat: the batter at the plate, from taking it until he sets off, walking back after a
// strike included. A dead-ball return hands it back when the batter reaches his ready spot.
static inline int player_holds_bat(const MatchSession* m, int id)
{
    if (id < 0 || id >= TOTAL_PLAYERS) return 0;
    const ReturnPlayState* rp = &m->return_play;
    if (rp->kind == RETURN_ENTRANCE && rp->entrance == ENTRANCE_TOSS && !rp->arrived[id]) return 0;
    if (rp->arrived[id]) {
        if (rp->arrival_pose[id] == RETURN_ARRIVAL_BATTER_READY) return 1;
        if (return_closes_phase(rp->kind)) return 0;
    }
    return m->players[id].batting.presence.state == PLAYER_STATE_AT_BAT;
}

#endif /* WORLD_H */
