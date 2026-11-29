#include "test_helpers.h"
#include "sim_harness.h"
#include "sim_observers.h"
#include "fixtures.h"
#include "engine_tick.h"
#include "action_invocations.h"
#include "ai/ai_controller.h"
#include "rng.h"
#include "state_validator.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// World-only replay proof — the executable proof of the tick equation:
//
//     World(T) = engine_tick( World(T-1), messages_batting(T), messages_catching(T), match_config )
//
// Unlike test_world_retick.c (which captures controller memory alongside the World and reruns the
// controllers), this test records ONLY the per-frame IntentChannels produced during live play,
// throws away every controller (no AIControllerState, no ClientInputState, no KeyStates, no
// StateInfo), and replays those recorded messages into a bare {MatchSession, GameRulesState}
// through engine_tick() alone.
//
// If anything outside {MatchSession, GameRulesState, IntentChannels} influenced a future frame,
// replay diverges and fails loudly.

typedef struct {
    long frame;
    MenuMode mode;
    int super_plays_first;
} PeriodBoundaryRecord;

typedef struct {
    IntentChannels* channels;
    TickOutputs* outputs;
    long count;
    long capacity;
    PeriodBoundaryRecord boundaries[16];
    int boundary_count;
} ReplayLog;

static void replay_log_init(ReplayLog* log)
{
    memset(log, 0, sizeof(*log));
    log->capacity = 8192;
    log->channels = (IntentChannels*)malloc((size_t)log->capacity * sizeof(IntentChannels));
    log->outputs = (TickOutputs*)malloc((size_t)log->capacity * sizeof(TickOutputs));
}

static void replay_log_push(ReplayLog* log, const IntentChannels* ch, const TickOutputs* out)
{
    if (log->count >= log->capacity) {
        log->capacity *= 2;
        log->channels = (IntentChannels*)realloc(log->channels, (size_t)log->capacity * sizeof(IntentChannels));
        log->outputs = (TickOutputs*)realloc(log->outputs, (size_t)log->capacity * sizeof(TickOutputs));
    }
    log->channels[log->count] = *ch;
    log->outputs[log->count] = *out;
    log->count++;
}

static void replay_log_free(ReplayLog* log)
{
    free(log->channels);
    free(log->outputs);
    memset(log, 0, sizeof(*log));
}

static unsigned long long fnv_mix(unsigned long long h, const void* data, size_t n)
{
    const unsigned char* p = (const unsigned char*)data;
    for (size_t i = 0; i < n; i++) {
        h ^= (unsigned long long)p[i];
        h *= 1099511628211ULL;
    }
    return h;
}

static MenuMode transition_to_menu_mode(PeriodTransitionType t)
{
    switch (t) {
    case PERIOD_TRANSITION_INTER_PERIOD:
        return MENU_ENTRY_INTER_PERIOD;
    case PERIOD_TRANSITION_SUPER_INNING:
        return MENU_ENTRY_SUPER_INNING;
    case PERIOD_TRANSITION_HOMERUN_CONTEST:
        return MENU_ENTRY_HOMERUN_CONTEST;
    case PERIOD_TRANSITION_GAME_OVER:
        return MENU_ENTRY_GAME_OVER;
    default:
        return MENU_ENTRY_NORMAL;
    }
}

// Step live game by one frame via Stage 1 CONTROL -> record IntentChannels -> engine_tick -> validate.
static void live_record_one_frame(SimGame* live, ReplayLog* log, TickOutputs* out_tick)
{
    StateInfo* st = live->state;
    MatchSession* game = st->match;
    GameRulesState* rules = st->rules;

    action_invocations(
        game, st->client_input, st->key_states, &rules->scoreboard, &rules->referee, &rules->half_inning, &st->channels
    );
    ai_update(game, rules, st->field_positions, st->ai_controller, &st->channels);

    IntentChannels recorded = st->channels;
    TickOutputs outputs;
    engine_tick(game, rules, st->field_positions, st->team_data, &st->channels, st->game_conclusion, &outputs);

    st->announcement = outputs.announcement;
    if (outputs.play_sound_effect != 0) {
        st->play_sound_effect = outputs.play_sound_effect;
    }
    st->tick_facts = outputs.facts;
    if (outputs.consolidation.request_screen_change) {
        live->menu.mode = transition_to_menu_mode(outputs.consolidation.period_transition);
        st->screen = outputs.consolidation.target_screen;
        st->change_screen = 1;
        st->updated = 0;
    }

    if (outputs.facts.pitch_released) {
        state_validator_capture_snapshot(st, "PITCH_START");
    }
    if (!state_validator_check(st)) {
        st->paused = 1;
        sim_fail(live, "state validator tripped during replay recording");
    }

    replay_log_push(log, &recorded, &outputs);
    live->frame++;
    if (out_tick) *out_tick = outputs;
}

static int outputs_equal(const TickOutputs* a, const TickOutputs* b)
{
    return a->announcement == b->announcement && a->play_sound_effect == b->play_sound_effect &&
           a->consolidation.request_screen_change == b->consolidation.request_screen_change &&
           a->consolidation.target_screen == b->consolidation.target_screen &&
           a->consolidation.period_transition == b->consolidation.period_transition &&
           a->consolidation.world_reset == b->consolidation.world_reset &&
           a->consolidation.enforcement_completed == b->consolidation.enforcement_completed &&
           memcmp(&a->facts, &b->facts, sizeof(TickFacts)) == 0;
}

// Replay a recorded log into a bare {MatchSession, GameRulesState} with ZERO controllers.
static int verify_bare_world_replay(
    const MatchSession* initial_match, const GameRulesState* initial_rules, const MatchSession* expected_final_match,
    const GameRulesState* expected_final_rules, const GameConclusion* expected_conclusion,
    unsigned long long expected_hash, const FieldPositions* field_positions, const TeamData* team_data,
    const ReplayLog* log
)
{
    MatchSession replay_match = *initial_match;
    GameRulesState replay_rules = *initial_rules;
    GameConclusion replay_conclusion;
    memset(&replay_conclusion, 0, sizeof(replay_conclusion));

    unsigned long long hash = 1469598103934665603ULL;
    int next_boundary = 0;

    for (long f = 0; f < log->count; f++) {
        IntentChannels ch = log->channels[f];
        TickOutputs out;
        engine_tick(&replay_match, &replay_rules, field_positions, team_data, &ch, &replay_conclusion, &out);

        if (ch.batting.count != 0 || ch.catching.count != 0) {
            printf("    [FAIL] engine_tick did not drain channels on replay frame %ld\n", f);
            return 0;
        }
        if (!outputs_equal(&out, &log->outputs[f])) {
            printf("    [FAIL] TickOutputs diverged on replay frame %ld\n", f);
            return 0;
        }

        hash = fnv_mix(hash, &replay_match, sizeof(MatchSession));
        hash = fnv_mix(hash, &replay_rules, sizeof(GameRulesState));

        if (next_boundary < log->boundary_count && log->boundaries[next_boundary].frame == f) {
            sim_apply_period_transition(
                &replay_match, &replay_rules, field_positions, team_data, log->boundaries[next_boundary].mode,
                log->boundaries[next_boundary].super_plays_first
            );
            next_boundary++;
        }
    }

    if (hash != expected_hash) {
        printf("    [FAIL] bare-World replay rolling hash diverged (got %016llx, want %016llx)\n", hash, expected_hash);
        return 0;
    }
    if (memcmp(&replay_match, expected_final_match, sizeof(MatchSession)) != 0) {
        printf("    [FAIL] bare-World replay MatchSession bytes differ from live play\n");
        return 0;
    }
    if (memcmp(&replay_rules, expected_final_rules, sizeof(GameRulesState)) != 0) {
        printf("    [FAIL] bare-World replay GameRulesState bytes differ from live play\n");
        return 0;
    }
    if (expected_conclusion && memcmp(&replay_conclusion, expected_conclusion, sizeof(GameConclusion)) != 0) {
        printf("    [FAIL] bare-World replay GameConclusion differs from live play\n");
        return 0;
    }
    return 1;
}

int test_world_only_replay_matches_live_play_byte_for_byte(void)
{
    // --- 1. Mid-play normal stretch crossing at least one half-inning reset (engine RNG draw) ---
    {
        GameSetup setup;
        sim_make_normal_setup(&setup, 0, 1, CONTROL_AI, CONTROL_AI);
        SimGame* live = sim_create(&setup, 0x5EED1001u);
        ASSERT_NOT_NULL(live, "sim_create normal failed");

        // Warm up into mid-play so the capture is not on an empty opening frame.
        for (int i = 0; i < 400; i++) {
            ASSERT(sim_tick(live), "warm-up must stay healthy");
        }

        MatchSession init_match = *live->state->match;
        GameRulesState init_rules = *live->state->rules;
        unsigned int seed_at_capture = init_match.rng_seed;

        ReplayLog log;
        replay_log_init(&log);

        unsigned long long live_hash = 1469598103934665603ULL;
        long non_empty_frames = 0;
        int start_inning = live->state->rules->scoreboard.inning;

        for (long f = 0; f < 10000; f++) {
            live_record_one_frame(live, &log, NULL);
            ASSERT(!live->failed, "live recording must stay valid");
            const IntentChannels* ch = &log.channels[log.count - 1];
            if (ch->batting.count > 0 || ch->catching.count > 0) non_empty_frames++;
            live_hash = fnv_mix(live_hash, live->state->match, sizeof(MatchSession));
            live_hash = fnv_mix(live_hash, live->state->rules, sizeof(GameRulesState));
            if (live->state->rules->scoreboard.inning != start_inning &&
                live->state->match->rng_seed != seed_at_capture && f >= 1000) {
                break;
            }
        }

        ASSERT(non_empty_frames > 200, "recording must include substantial controller traffic");
        ASSERT(
            live->state->match->rng_seed != seed_at_capture,
            "recording must cross at least one engine RNG draw (reset recipe)"
        );

        ASSERT(
            verify_bare_world_replay(
                &init_match, &init_rules, live->state->match, live->state->rules, NULL, live_hash,
                live->state->field_positions, live->state->team_data, &log
            ),
            "mid-play normal stretch must replay byte-for-byte into a bare World with zero controllers"
        );
        printf("    normal mid-play replay: frames=%ld non_empty=%ld\n", log.count, non_empty_frames);

        replay_log_free(&log);
        sim_destroy(live);
    }

    // --- 2. Home-run contest round (pairs + side change) ---
    {
        GameSetup setup;
        fixture_create_homerun_contest(&setup, 0, 1, CONTROL_AI, CONTROL_AI);
        SimGame* live = sim_create(&setup, 0x48521002u);
        ASSERT_NOT_NULL(live, "sim_create homerun contest failed");

        MatchSession init_match = *live->state->match;
        GameRulesState init_rules = *live->state->rules;

        ReplayLog log;
        replay_log_init(&log);
        unsigned long long live_hash = 1469598103934665603ULL;

        while (live->state->screen == SCREEN_GAME && log.count < 60000L) {
            live_record_one_frame(live, &log, NULL);
            ASSERT(!live->failed, "live contest recording must stay valid");
            live_hash = fnv_mix(live_hash, live->state->match, sizeof(MatchSession));
            live_hash = fnv_mix(live_hash, live->state->rules, sizeof(GameRulesState));
        }
        ASSERT_EQ(SCREEN_MAIN_MENU, (int)live->state->screen, "contest round must finish cleanly");

        const GameConclusion* expected_c =
            (live->menu.mode == MENU_ENTRY_GAME_OVER) ? live->state->game_conclusion : NULL;
        ASSERT(
            verify_bare_world_replay(
                &init_match, &init_rules, live->state->match, live->state->rules, expected_c, live_hash,
                live->state->field_positions, live->state->team_data, &log
            ),
            "homerun contest must replay byte-for-byte into a bare World with zero controllers"
        );
        printf("    homerun contest replay: frames=%ld\n", log.count);

        replay_log_free(&log);
        sim_destroy(live);
    }

    // --- 3. Whole match across ALL period boundary types (Period 0 -> Period 1 -> Super Inning -> Contest ->
    // GAME_OVER)
    {
        GameSetup setup;
        sim_make_normal_setup(&setup, 0, 1, CONTROL_AI, CONTROL_AI);
        setup.half_innings_in_period = 2;
        // Seed 0x20260001u (from the whole-match sweep) plays through all three transitions; if AI
        // tuning ever changes its outcome, fall forward over a small seed range until we hit a
        // match that crosses at least 3 boundaries (INTER_PERIOD, SUPER_INNING, HOMERUN_CONTEST).
        int replayed_full_tiebreaker = 0;
        for (unsigned int s = 0; s < 16 && !replayed_full_tiebreaker; s++) {
            SimGame* live = sim_create(&setup, 0x20260000u + s);
            ASSERT_NOT_NULL(live, "sim_create whole match failed");

            MatchSession init_match = *live->state->match;
            GameRulesState init_rules = *live->state->rules;

            ReplayLog log;
            replay_log_init(&log);
            unsigned long long live_hash = 1469598103934665603ULL;

            for (int period_step = 0; period_step < 12; period_step++) {
                while (live->state->screen == SCREEN_GAME && log.count < 200000L) {
                    live_record_one_frame(live, &log, NULL);
                    ASSERT(!live->failed, "live whole-match recording must stay valid");
                    live_hash = fnv_mix(live_hash, live->state->match, sizeof(MatchSession));
                    live_hash = fnv_mix(live_hash, live->state->rules, sizeof(GameRulesState));
                }
                ASSERT_EQ(SCREEN_MAIN_MENU, (int)live->state->screen, "period must end into menu");
                if (live->menu.mode == MENU_ENTRY_GAME_OVER) break;

                int super_plays_first = (live->menu.mode == MENU_ENTRY_SUPER_INNING) ? seeded_rand(&live->seed, 2) : 0;
                MenuMode mode = live->menu.mode;
                log.boundaries[log.boundary_count++] = (PeriodBoundaryRecord){.frame = log.count - 1,
                                                                              .mode = mode,
                                                                              .super_plays_first = super_plays_first};

                sim_apply_period_transition(
                    live->state->match, live->state->rules, live->state->field_positions, live->state->team_data, mode,
                    super_plays_first
                );
                live->state->screen = SCREEN_GAME;
                live->state->change_screen = 0;
                live->state->updated = 1;
                live->state->paused = 0;
                live->menu.mode = MENU_ENTRY_NORMAL;
            }
            ASSERT_EQ(MENU_ENTRY_GAME_OVER, (int)live->menu.mode, "whole match must reach GAME_OVER");

            if (log.boundary_count >= 3) {
                ASSERT(
                    verify_bare_world_replay(
                        &init_match, &init_rules, live->state->match, live->state->rules, live->state->game_conclusion,
                        live_hash, live->state->field_positions, live->state->team_data, &log
                    ),
                    "whole match must replay byte-for-byte across all period boundaries into a bare World"
                );
                printf(
                    "    whole-match replay: seed=0x%08x frames=%ld boundaries=%d\n", 0x20260000u + s, log.count,
                    log.boundary_count
                );
                replayed_full_tiebreaker = 1;
            }

            replay_log_free(&log);
            sim_destroy(live);
        }
        ASSERT_EQ(
            1, replayed_full_tiebreaker,
            "whole-match replay must exercise a match crossing Period 1, Super Inning, and Home-Run Contest"
        );
    }

    return TEST_PASSED;
}

// Ablation proof: the bare-World replay genuinely depends on BOTH recorded channels.
// Perturb a single catching-channel frame and a single batting-channel frame separately;
// each perturbation must cause the replayed World to diverge.
int test_world_only_replay_diverges_when_an_intent_is_perturbed(void)
{
    GameSetup setup;
    sim_make_normal_setup(&setup, 0, 1, CONTROL_AI, CONTROL_AI);
    SimGame* live = sim_create(&setup, 0x5EED1003u);
    ASSERT_NOT_NULL(live, "sim_create failed");

    for (int i = 0; i < 400; i++) {
        ASSERT(sim_tick(live), "warm-up must stay healthy");
    }

    MatchSession init_match = *live->state->match;
    GameRulesState init_rules = *live->state->rules;

    ReplayLog log;
    replay_log_init(&log);
    for (int f = 0; f < 1500; f++) {
        live_record_one_frame(live, &log, NULL);
        ASSERT(!live->failed, "recording must stay healthy");
    }

    // Find a frame where catching declares an action (e.g., pitch/throw) and one where batting
    // declares a swing power/vertical, and perturb its value so a later frame cannot simply restate it.
    long catch_frame = -1;
    long bat_frame = -1;
    for (long f = 0; f < log.count; f++) {
        if (catch_frame == -1) {
            for (int m = 0; m < log.channels[f].catching.count; m++) {
                if (log.channels[f].catching.message[m].kind == INTENT_PITCH_POWER ||
                    log.channels[f].catching.message[m].kind == INTENT_THROW_POWER) {
                    catch_frame = f;
                    break;
                }
            }
        }
        if (bat_frame == -1) {
            for (int m = 0; m < log.channels[f].batting.count; m++) {
                if (log.channels[f].batting.message[m].kind == INTENT_SWING_POWER) {
                    bat_frame = f;
                    break;
                }
            }
        }
    }
    ASSERT(catch_frame != -1, "recording must contain a catching power declaration");
    ASSERT(bat_frame != -1, "recording must contain a batting swing-power declaration");

    // 1. Perturb catching power value on one frame -> World must diverge.
    {
        MatchSession rm = init_match;
        GameRulesState rr = init_rules;
        GameConclusion rc;
        memset(&rc, 0, sizeof(rc));
        for (long f = 0; f < log.count; f++) {
            IntentChannels ch = log.channels[f];
            if (f == catch_frame) {
                for (int m = 0; m < ch.catching.count; m++) {
                    if (ch.catching.message[m].kind == INTENT_PITCH_POWER) {
                        float p = ch.catching.message[m].as.pitch_power.power;
                        ch.catching.message[m].as.pitch_power.power = (p > 0.5f) ? 0.1f : 0.9f;
                    } else if (ch.catching.message[m].kind == INTENT_THROW_POWER) {
                        float p = ch.catching.message[m].as.throw_power.power;
                        ch.catching.message[m].as.throw_power.power = (p > 0.5f) ? 0.1f : 0.9f;
                    }
                }
            }
            TickOutputs out;
            engine_tick(&rm, &rr, live->state->field_positions, live->state->team_data, &ch, &rc, &out);
        }
        int diverged = (memcmp(&rm, live->state->match, sizeof(MatchSession)) != 0) ||
                       (memcmp(&rr, live->state->rules, sizeof(GameRulesState)) != 0);
        ASSERT(diverged, "perturbing one recorded catching intent must cause bare-World replay to diverge");
    }

    // 2. Replace batting swing with INTENT_SWING_PASS on every frame after bat_frame -> World must diverge.
    {
        MatchSession rm = init_match;
        GameRulesState rr = init_rules;
        GameConclusion rc;
        memset(&rc, 0, sizeof(rc));
        for (long f = 0; f < log.count; f++) {
            IntentChannels ch = log.channels[f];
            if (f == bat_frame) {
                ch.batting.count = 1;
                ch.batting.message[0] = (IntentMessage){.kind = INTENT_SWING_PASS};
            }
            TickOutputs out;
            engine_tick(&rm, &rr, live->state->field_positions, live->state->team_data, &ch, &rc, &out);
        }
        int diverged = (memcmp(&rm, live->state->match, sizeof(MatchSession)) != 0) ||
                       (memcmp(&rr, live->state->rules, sizeof(GameRulesState)) != 0);
        ASSERT(diverged, "perturbing one recorded batting intent must cause bare-World replay to diverge");
    }

    replay_log_free(&log);
    sim_destroy(live);
    return TEST_PASSED;
}
