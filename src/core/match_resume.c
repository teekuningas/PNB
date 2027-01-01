#include "match_resume.h"

#include <stdio.h>
#include <string.h>

#include "ai/ai_memory.h"
#include "log.h"
#include "menu_helpers.h"
#include "platform.h"
#include "rules_pure/player_utils.h"
#include "season.h"
#include "version.h"

#define MATCH_RESUME_MAGIC 0x504E4252u // "PNBR"
#define MATCH_RESUME_SCHEMA 2u

typedef struct {
    unsigned int magic;
    unsigned int schema;
    unsigned int sizes_tag;
    char version[16];
    MenuMode menu_mode;
    MatchSession match;
    GameRulesState rules;
    AIControllerState ai_controller;
    SeasonFixture season_fixture;
    char season_id[SEASON_ID_MAX];
    char team_ids[2][RECORD_ID_MAX];
    int pad_source[HUMAN_PAD_COUNT];
    int routing_active;
    unsigned int app_rng_seed;
} MatchResumeSnapshot;

static int is_break_entry_mode(MenuMode mode)
{
    return mode == MENU_ENTRY_INTER_PERIOD || mode == MENU_ENTRY_SUPER_INNING || mode == MENU_ENTRY_HOMERUN_CONTEST;
}

static unsigned int expected_sizes_tag(void)
{
    unsigned int h = 2166136261u;
    const size_t sizes[] = {
        sizeof(MatchResumeSnapshot), sizeof(MatchSession),  sizeof(GameRulesState),
        sizeof(AIControllerState),   sizeof(SeasonFixture),
    };
    for (size_t i = 0; i < sizeof(sizes) / sizeof(sizes[0]); i++) {
        h ^= (unsigned int)sizes[i];
        h *= 16777619u;
    }
    return h;
}

static int find_club_by_id(const TeamCatalog* catalog, const char* id)
{
    if (catalog == NULL || catalog->teams == NULL || id == NULL || id[0] == '\0') return -1;
    for (int i = 0; i < catalog->count; i++) {
        if (strcmp(catalog->teams[i].id, id) == 0) return i;
    }
    return -1;
}

int match_resume_save(const StateInfo* state, const InputRouter* router, unsigned int app_rng_seed, MenuMode menu_mode)
{
    if (state == NULL || state->match == NULL || state->rules == NULL || state->ai_controller == NULL) return -1;
    if (menu_mode != MENU_ENTRY_NORMAL && !is_break_entry_mode(menu_mode)) return -1;
    const Scoreboard* sb = &state->rules->scoreboard;
    if (team_is_ai(sb->teams[0].control) && team_is_ai(sb->teams[1].control)) return -1;
    if (state->match->return_play.kind == RETURN_MATCH_END) return -1;

    char dir[PATH_MAX], path[PATH_MAX], staged[PATH_MAX];
    if (platform_get_device_dir(dir, sizeof(dir)) != 0 || platform_ensure_dir(dir) != 0 ||
        platform_get_resume_path(path, sizeof(path)) != 0 ||
        platform_get_staging_path(staged, sizeof(staged), path) != 0) {
        return -1;
    }

    MatchResumeSnapshot snap;
    memset(&snap, 0, sizeof(snap));
    snap.magic = MATCH_RESUME_MAGIC;
    snap.schema = MATCH_RESUME_SCHEMA;
    snap.sizes_tag = expected_sizes_tag();
    snprintf(snap.version, sizeof(snap.version), "%s", PNB_VERSION);
    snap.menu_mode = menu_mode;
    snap.match = *state->match;
    snap.rules = *state->rules;
    snap.ai_controller = *state->ai_controller;
    snap.season_fixture = state->season_fixture;
    if (state->season_fixture.active && state->season != NULL) {
        snprintf(snap.season_id, sizeof(snap.season_id), "%s", state->season->id);
    }
    for (int t = 0; t < 2; t++) {
        const int idx = sb->teams[t].value - 1;
        if (state->match_rosters != NULL && idx >= 0 && idx < state->match_roster_count) {
            snprintf(snap.team_ids[t], sizeof(snap.team_ids[t]), "%s", state->match_rosters[idx].id);
        }
    }
    if (router != NULL) {
        snap.routing_active = router->routing_active;
        for (int p = 0; p < HUMAN_PAD_COUNT; p++) {
            snap.pad_source[p] = (int)router->pad_source[p];
        }
    }
    snap.app_rng_seed = app_rng_seed;

    FILE* fp = fopen(staged, "wb");
    if (!fp) return -1;
    const int ok = (fwrite(&snap, sizeof(snap), 1, fp) == 1);
    if (fclose(fp) != 0 || !ok) {
        remove(staged);
        return -1;
    }
    if (platform_commit_file(path, staged) == WRITE_FAILED) {
        remove(staged);
        return -1;
    }
    return 0;
}

void match_resume_clear(void)
{
    char path[PATH_MAX];
    if (platform_get_resume_path(path, sizeof(path)) != 0) return;
    platform_commit_file(path, NULL);
}

static int fixture_still_unplayed(const Season* season, const SeasonFixture* fix)
{
    if (season == NULL || fix == NULL || !fix->active || season_is_finished(season)) return 0;
    SeasonScheduledSlot today;
    if (!season_find_user_match_today(season, &today)) return 0;
    return today.is_playoff == fix->is_playoff && today.index == fix->match_index && today.club_a == fix->club_a &&
           today.club_b == fix->club_b;
}

int match_resume_load(StateInfo* state, InputRouter* router, unsigned int* app_rng_seed, MenuMode* out_menu_mode)
{
    if (state == NULL || state->match == NULL || state->rules == NULL || state->ai_controller == NULL) return 0;
    char path[PATH_MAX];
    if (platform_get_resume_path(path, sizeof(path)) != 0) return 0;

    FILE* fp = fopen(path, "rb");
    if (!fp) return 0;
    MatchResumeSnapshot snap;
    const int read_ok = (fread(&snap, sizeof(snap), 1, fp) == 1);
    const int extra = (fgetc(fp) != EOF);
    fclose(fp);

    if (!read_ok || extra || snap.magic != MATCH_RESUME_MAGIC || snap.schema != MATCH_RESUME_SCHEMA ||
        snap.sizes_tag != expected_sizes_tag() || strcmp(snap.version, PNB_VERSION) != 0 ||
        (snap.menu_mode != MENU_ENTRY_NORMAL && !is_break_entry_mode(snap.menu_mode))) {
        match_resume_clear();
        return 0;
    }

    if (snap.season_fixture.active) {
        char season_path[PATH_MAX];
        SeasonLoadStatus status = SEASON_LOAD_MISSING;
        Season* loaded = NULL;
        if (season_record_path(season_path, sizeof(season_path), snap.season_id) == 0) {
            loaded = season_load(season_path, &status);
        }
        if (loaded == NULL || status != SEASON_LOAD_OK || !fixture_still_unplayed(loaded, &snap.season_fixture)) {
            season_destroy(loaded);
            match_resume_clear();
            return 0;
        }
        season_destroy(state->season);
        state->season = loaded;
        state->match_rosters = loaded->clubs;
        state->match_roster_count = loaded->num_clubs;
        state->season_fixture = snap.season_fixture;
    } else {
        match_rosters_from_catalog(state);
        state->season_fixture = (SeasonFixture){0};
        for (int t = 0; t < 2; t++) {
            const int by_id = find_club_by_id(&state->catalog, snap.team_ids[t]);
            if (by_id >= 0) {
                snap.rules.scoreboard.teams[t].value = by_id + 1;
            }
        }
    }

    for (int t = 0; t < 2; t++) {
        const int idx = snap.rules.scoreboard.teams[t].value - 1;
        if (idx < 0 || idx >= state->match_roster_count) {
            match_resume_clear();
            return 0;
        }
    }

    *state->match = snap.match;
    *state->rules = snap.rules;
    *state->ai_controller = snap.ai_controller;
    state->announcement = EVENT_NONE;
    state->tick_facts = (TickFacts){0};
    state->tick_refusals = (TickRefusals){0};
    state->channels = (IntentChannels){0};
    state->state_fault = 0;
    state->paused = is_break_entry_mode(snap.menu_mode) ? 0 : 1;
    if (out_menu_mode != NULL) *out_menu_mode = snap.menu_mode;

    if (router != NULL) {
        input_router_clear_match_routing(router);
        if (snap.routing_active) {
            InputSource sources[HUMAN_PAD_COUNT];
            for (int p = 0; p < HUMAN_PAD_COUNT; p++) {
                const int s = snap.pad_source[p];
                sources[p] = (s >= 0 && s < INPUT_SRC_COUNT) ? (InputSource)s : INPUT_SRC_NONE;
            }
            input_router_set_match_routing(router, sources[0], sources[1]);
        }
    }
    if (app_rng_seed != NULL && snap.app_rng_seed != 0u) {
        *app_rng_seed = snap.app_rng_seed;
    }
    pnb_log(
        LOG_INFO, is_break_entry_mode(snap.menu_mode) ? "Restored period break from local resume snapshot."
                                                      : "Restored paused match from local resume snapshot."
    );
    return 1;
}
