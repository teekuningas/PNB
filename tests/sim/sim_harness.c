#include "sim_harness.h"
#include "tick_outputs.h"
#include "rules_state.h"
#include "world.h"
#include "client_input.h"
#include "ai/ai_memory.h"

// The test-state allocator lives in tests/integration/. Reference it by relative
// path so the quoted include resolves there and not to src/include/fixtures.h
// (a different header, GameSetup factories, that shares the file name).
#include "../integration/fixtures.h"

#include "game_frame.h"
#include "game_setup.h"
#include "game_reset.h"
#include "referee.h"
#include "state_validator.h"
#include "fill_player_data.h"
#include "rng.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

SimGame* sim_create(const GameSetup* setup, unsigned int seed)
{
    SimGame* g = malloc(sizeof(SimGame));
    memset(g, 0, sizeof(SimGame));
    g->seed = seed;

    // Allocate the world (match, rules, team_data, field_positions, key_states, game_conclusion).
    // key_states and game_conclusion used to be allocated HERE, because setup_test_state left them
    // NULL and the real pipeline dereferences both (action_invocations reads key_states;
    // consolidation writes game_conclusion at period/game end). The fixture owns them now, so this
    // harness no longer allocates its own — one fact, one home. sim_destroy still frees them,
    // exactly as it frees every other setup_test_state allocation.
    g->state = setup_test_state();

    // Replace the dummy rosters with the real teams (data/teams.xml — team 0 is
    // vankkurit, team 1 huti, ...). setup_test_state only fills player names and
    // leaves speed/power uninitialized, which both breaks the batting AI's strategy
    // and makes the run nondeterministic. Real rosters give realistic, stable stats
    // — the same data the graphical client plays with. Free the dummy first (it was
    // allocated by setup_test_state), then load the real data over it.
    for (int t = 0; t < 2; t++) {
        for (int j = 0; j < PLAYERS_IN_TEAM + JOKER_COUNT; j++) {
            free(g->state->match_rosters[t].players[j].name);
        }
        free(g->state->match_rosters[t].players);
    }
    free(g->state->match_rosters);
    g->state->match_rosters = NULL;
    g->state->catalog = (TeamCatalog){NULL, 0};
    if (fill_player_data(&g->state->catalog, "data/teams.xml") != 0) {
        printf("[sim] FATAL: could not load data/teams.xml (run from the PNB dir)\n");
    }
    g->state->match_rosters = g->state->catalog.teams;
    g->state->match_roster_count = g->state->catalog.count;

    // Render-free engine init (mirrors init_game_screen -> init_game_frame at startup;
    // init_player/init_ball are no-ops under -DNO_RENDER, so the ResourceManager is unused).
    if (init_game_frame(g->state, NULL) != 0) {
        printf("[sim] init_game_frame failed\n");
    }

    // Launch the game from the setup (mirrors a menu launch).
    initialize_game_from_menu(g->state, setup, &g->seed);

    // Mirror main.c::applyFixture period seeding for non-normal modes, so the
    // half-inning reset below builds the right phase (super inning / homerun contest).
    {
        Scoreboard* sb = &g->state->rules->scoreboard;
        if (setup->game_mode == GAME_MODE_SUPER_INNING) {
            sb->period = 2;
            sb->inning = sb->half_innings_in_period * 2;
        } else if (setup->game_mode == GAME_MODE_HOMERUN_CONTEST) {
            sb->period = 4;
            sb->inning = sb->half_innings_in_period * 2 + 2;
        }
    }

    // Perform the half-inning setup that load_game_screen_settings does on entering
    // SCREEN_GAME (initialize_game_from_menu set change_screen=1 to request it).
    reset_for_new_half_inning(g->state->match, g->state->field_positions, g->state->match_rosters, g->state->rules);
    referee_reset_for_new_inning(
        &g->state->rules->referee, &g->state->rules->half_inning, &g->state->rules->between_pitch
    );
    initialize_referee(g->state->match, &g->state->rules->scoreboard, &g->state->rules->referee);

    g->state->change_screen = 0; // consumed
    g->state->updated = 1;
    g->state->screen = SCREEN_GAME;

    g->start_inning = g->state->rules->scoreboard.inning;
    g->start_period = g->state->rules->scoreboard.period;

    // Activate the production state validator so its invariants guard every frame.
    // init(NULL) clears the snapshot ring buffer and leaves no dump path (so dumps
    // are no-ops); set_active(1) turns the per-frame check on.
    state_validator_init(NULL);
    state_validator_set_active(1);

    return g;
}

void sim_make_normal_setup(GameSetup* setup, TeamID team1, TeamID team2, TeamControlMode c1, TeamControlMode c2)
{
    memset(setup, 0, sizeof(*setup));
    setup->launch_type = GAME_LAUNCH_NEW;
    setup->game_mode = GAME_MODE_NORMAL;
    setup->teams[0].club = team1;
    setup->teams[1].club = team2;
    setup->teams[0].control = c1;
    setup->teams[1].control = c2;
    setup->half_innings_in_period = 4;
    setup->plays_first = 0;
    for (int i = 0; i < PLAYERS_IN_TEAM + JOKER_COUNT; i++) {
        setup->teams[0].batting_order[i] = i;
        setup->teams[1].batting_order[i] = i;
    }
}

void sim_attach(SimGame* g, SimFrameHook fn, void* ctx)
{
    if (!g || !fn || g->hook_count >= SIM_MAX_HOOKS) return;
    g->hooks[g->hook_count].fn = fn;
    g->hooks[g->hook_count].ctx = ctx;
    g->hook_count++;
}

void sim_fail(SimGame* g, const char* reason)
{
    if (!g || g->failed) return; // first failure wins
    g->failed = 1;
    snprintf(g->fail_reason, SIM_FAIL_REASON_LEN, "%s", reason ? reason : "(unknown)");
}

int sim_tick(SimGame* g)
{
    if (!g || g->failed) return 0;
    if (g->state->screen != SCREEN_GAME) return 0;

    update_game_frame(g->state, &g->menu);
    g->frame++;

    // The production validator pauses the game on an invariant violation. Headless
    // there is no other pause source (no HOME key), so a set pause means a violation.
    if (g->state->paused) {
        sim_fail(g, "state validator tripped (the session was paused)");
    }

    for (int i = 0; i < g->hook_count; i++) {
        g->hooks[i].fn(g, g->hooks[i].ctx);
    }

    if (g->failed) return 0;
    if (g->state->screen != SCREEN_GAME) return 0; // left to menu (period end / game over)
    return 1;
}

long sim_run_until(SimGame* g, SimPredicate pred, long max_frames)
{
    long start = g->frame;
    for (;;) {
        if (pred && pred(g)) return g->frame - start;
        if (g->frame - start >= max_frames) return -1;
        int alive = sim_tick(g);
        if (!alive && !(pred && pred(g))) return -1;
    }
}

// Mirror homerun_contest_menu.c's deterministic AI pair selection (top power batters,
// top speed disjoint runners).
static void pick_ai_homerun_pairs(const TeamData* team, int pair_count, int out_indices[2][MAX_HOMERUN_PAIRS])
{
    for (int r = 0; r < 2; r++) {
        for (int j = 0; j < MAX_HOMERUN_PAIRS; j++) {
            out_indices[r][j] = -1;
        }
    }

    int counter = 0;
    int current_index = 0;
    while (counter < pair_count && current_index < pair_count) {
        for (int p = 0; p < PLAYERS_IN_TEAM + JOKER_COUNT && current_index < pair_count; p++) {
            if (team->players[p].power == 5 - counter) {
                out_indices[0][current_index++] = p;
            }
        }
        counter++;
    }

    counter = 0;
    current_index = 0;
    while (counter < pair_count && current_index < pair_count) {
        for (int p = 0; p < PLAYERS_IN_TEAM + JOKER_COUNT && current_index < pair_count; p++) {
            if (team->players[p].speed == 5 - counter) {
                int valid = 1;
                for (int k = 0; k < pair_count; k++) {
                    if (out_indices[0][k] == p) {
                        valid = 0;
                        break;
                    }
                }
                if (valid) out_indices[1][current_index++] = p;
            }
        }
        counter++;
    }
}

void sim_apply_period_transition(
    MatchSession* match, GameRulesState* rules, const FieldPositions* field_positions, const TeamData* team_data,
    MenuMode mode, int super_plays_first
)
{
    Scoreboard* sb = &rules->scoreboard;
    if (mode == MENU_ENTRY_INTER_PERIOD) {
        sb->teams[0].batter_order_index = 0;
        sb->teams[1].batter_order_index = 0;
    } else if (mode == MENU_ENTRY_SUPER_INNING) {
        sb->teams[0].batter_order_index = 0;
        sb->teams[1].batter_order_index = 0;
        sb->plays_first = super_plays_first;
    } else if (mode == MENU_ENTRY_HOMERUN_CONTEST) {
        int pair_count = (sb->period == 4) ? 5 : 3;
        for (int t = 0; t < 2; t++) {
            int roster_idx = sb->teams[t].value - 1;
            pick_ai_homerun_pairs(&team_data[roster_idx], pair_count, sb->teams[t].batter_runner_indices);
        }
        sb->pair_count = pair_count;
        rules->homerun_contest.pair_index = 0;
    }

    reset_for_new_half_inning(match, field_positions, team_data, rules);
    referee_reset_for_new_inning(&rules->referee, &rules->half_inning, &rules->between_pitch);
    initialize_referee(match, &rules->scoreboard, &rules->referee);
}

int sim_advance_period(SimGame* g)
{
    if (!g || g->failed) return 0;
    if (g->state->screen != SCREEN_MAIN_MENU) return 0;
    if (g->menu.mode != MENU_ENTRY_INTER_PERIOD && g->menu.mode != MENU_ENTRY_SUPER_INNING &&
        g->menu.mode != MENU_ENTRY_HOMERUN_CONTEST) {
        return 0;
    }

    int super_plays_first = (g->menu.mode == MENU_ENTRY_SUPER_INNING) ? seeded_rand(&g->seed, 2) : 0;
    sim_apply_period_transition(
        g->state->match, g->state->rules, g->state->field_positions, g->state->match_rosters, g->menu.mode,
        super_plays_first
    );

    g->state->screen = SCREEN_GAME;
    g->state->change_screen = 0;
    g->state->updated = 1;
    g->state->paused = 0;
    g->menu.mode = MENU_ENTRY_NORMAL;
    g->start_inning = g->state->rules->scoreboard.inning;
    g->start_period = g->state->rules->scoreboard.period;
    return 1;
}

void sim_destroy(SimGame* g)
{
    if (!g) return;
    if (g->state) {
        // team_data came from fill_player_data (not setup_test_state), so it must be freed
        // with clean_player_data — cleanup_test_state assumes the dummy layout. Free the
        // remaining setup_test_state allocations explicitly here.
        free(g->state->key_states);
        free(g->state->game_conclusion);
        clean_player_data(&g->state->catalog); // frees the real rosters team_data points into
        free(g->state->rules);
        free(g->state->client_input);
        free(g->state->ai_controller);
        free(g->state->match);
        free(g->state->field_positions);
        free(g->state);
    }
    free(g);
}

void sim_capture_world(SimWorldCapture* cap, const SimGame* g)
{
    memcpy(&cap->match, g->state->match, sizeof(MatchSession));
    memcpy(&cap->rules, g->state->rules, sizeof(GameRulesState));
    memcpy(&cap->clientInput, g->state->client_input, sizeof(ClientInputState));
    memcpy(&cap->aiController, g->state->ai_controller, sizeof(AIControllerState));
    cap->menu = g->menu;
    cap->frame = g->frame;
}

void sim_restore_world(const SimWorldCapture* cap, SimGame* g)
{
    memcpy(g->state->match, &cap->match, sizeof(MatchSession));
    memcpy(g->state->rules, &cap->rules, sizeof(GameRulesState));
    memcpy(g->state->client_input, &cap->clientInput, sizeof(ClientInputState));
    memcpy(g->state->ai_controller, &cap->aiController, sizeof(AIControllerState));
    g->menu = cap->menu;
    g->frame = cap->frame;
}

int sim_pred_half_inning_ended(const SimGame* g)
{
    return g->state->rules->scoreboard.inning != g->start_inning;
}

int sim_pred_left_game_screen(const SimGame* g)
{
    return g->state->screen != SCREEN_GAME;
}
