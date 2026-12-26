#include "season.h"
#include "game_record.h"

#include <math.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "fill_player_data.h"
#include "log.h"
#include "platform.h"
#include "rng.h"
#include "tiny_xml.h"
#include "version.h"

enum { SEASON_SAVE_SCHEMA = 5, SEASON_SCHEMA_V4 = 4, SEASON_LEGACY_SCHEMA = 3 };

static float season_team_win_probability(const TeamData* team_a, const TeamData* team_b);

static int largest_bracket_size(int available_clubs, int desired)
{
    int cap = (available_clubs >= 8) ? 8 : ((available_clubs >= 4) ? 4 : 2);
    if (desired >= 8 && cap >= 8) return 8;
    if (desired >= 4 && cap >= 4) return 4;
    return 2;
}

int season_field_size(const SeasonConfig* config, int available_clubs)
{
    if (config->regular_format == SEASON_REGULAR_NONE) {
        return largest_bracket_size(available_clubs, config->playoff_teams);
    }
    return available_clubs < SEASON_NEW_CLUB_LIMIT ? available_clubs : SEASON_NEW_CLUB_LIMIT;
}

int season_regular_games_per_club(SeasonRegularFormat format, int num_clubs)
{
    if (num_clubs < 2) return 0;
    switch (format) {
    case SEASON_REGULAR_ONCE:
        return num_clubs - 1;
    case SEASON_REGULAR_TWICE:
        return 2 * (num_clubs - 1);
    case SEASON_REGULAR_SHORTENED: {
        if (num_clubs < 6) return 0;
        const int half = (num_clubs - 1) / 2;
        return half - (num_clubs % 2) * (half % 2);
    }
    case SEASON_REGULAR_NONE:
    default:
        return 0;
    }
}

static SeasonConfig sanitize_config(const SeasonConfig* in, int num_clubs)
{
    SeasonConfig cfg;
    if (in) {
        cfg = *in;
    } else {
        cfg = season_config_for_preset(SEASON_PRESET_SHORT, num_clubs);
    }
    if (cfg.regular_format != SEASON_REGULAR_NONE && !season_regular_games_per_club(cfg.regular_format, num_clubs)) {
        cfg.regular_format = SEASON_REGULAR_ONCE;
    }
    cfg.playoff_teams = largest_bracket_size(num_clubs, cfg.playoff_teams);
    if (cfg.wins_to_advance < 1) cfg.wins_to_advance = 1;
    if (cfg.wins_to_advance > 3) cfg.wins_to_advance = 3;
    if (cfg.innings_per_period != 1 && cfg.innings_per_period != 2 && cfg.innings_per_period != 4) {
        cfg.innings_per_period = 2;
    }
    return cfg;
}

SeasonConfig season_config_for_preset(SeasonPreset preset, int available_clubs)
{
    SeasonConfig cfg = {SEASON_REGULAR_ONCE, 2, 1, 1};
    switch (preset) {
    case SEASON_PRESET_LONG:
        cfg.regular_format = SEASON_REGULAR_TWICE;
        cfg.playoff_teams = available_clubs >= 12 ? 8 : (available_clubs >= 5 ? 4 : 2);
        cfg.wins_to_advance = 3;
        cfg.innings_per_period = 4;
        break;
    case SEASON_PRESET_PLAYOFFS:
        cfg.regular_format = SEASON_REGULAR_NONE;
        cfg.playoff_teams = largest_bracket_size(available_clubs, 4);
        cfg.innings_per_period = 2;
        break;
    case SEASON_PRESET_SHORT:
    case SEASON_PRESET_CUSTOM:
    default:
        if (season_regular_games_per_club(SEASON_REGULAR_SHORTENED, available_clubs)) {
            cfg.regular_format = SEASON_REGULAR_SHORTENED;
        }
        cfg.playoff_teams = available_clubs >= 5 ? 4 : 2;
        break;
    }
    return cfg;
}

static void init_empty_match(SeasonMatch* m, int club_a, int club_b)
{
    memset(m, 0, sizeof(*m));
    m->club_a = club_a;
    m->club_b = club_b;
    m->winner = -1;
}

static void init_empty_series(PlayoffSeries* s, int active, int wins_needed)
{
    memset(s, 0, sizeof(*s));
    s->active = active;
    s->club_a = -1;
    s->club_b = -1;
    s->wins_needed = wins_needed;
    s->winner_club = -1;
    s->loser_club = -1;
    for (int g = 0; g < SEASON_MAX_SERIES_GAMES; g++) {
        init_empty_match(&s->games[g], -1, -1);
    }
}

static void setup_playoff_structure(Season* season)
{
    const int n = season->config.playoff_teams;
    const int w = season->config.wins_to_advance;
    for (int i = 0; i < 8; i++) {
        season->playoff_seeds[i] = -1;
    }
    for (int i = 0; i < 4; i++) {
        init_empty_series(&season->series[SEASON_SERIES_QF0 + i], (n == 8) ? 1 : 0, w);
    }
    for (int i = 0; i < 2; i++) {
        init_empty_series(&season->series[SEASON_SERIES_SF0 + i], (n >= 4) ? 1 : 0, w);
    }
    init_empty_series(&season->series[SEASON_SERIES_BRONZE], (n >= 4) ? 1 : 0, 1);
    init_empty_series(&season->series[SEASON_SERIES_FINAL], 1, w);
    season->playoff_round_step = (n == 8) ? 0 : ((n == 4) ? 1 : 2);
}

static void seed_opening_playoff_round(Season* season, const int seeds[8])
{
    const int n = season->config.playoff_teams;
    for (int i = 0; i < 8; i++) {
        season->playoff_seeds[i] = (i < n) ? seeds[i] : -1;
    }

    if (n == 8) {
        const int pairs[4][2] = {{0, 7}, {1, 6}, {2, 5}, {3, 4}};
        for (int i = 0; i < 4; i++) {
            PlayoffSeries* s = &season->series[SEASON_SERIES_QF0 + i];
            s->club_a = seeds[pairs[i][0]];
            s->club_b = seeds[pairs[i][1]];
            s->seed_a = pairs[i][0] + 1;
            s->seed_b = pairs[i][1] + 1;
        }
        season->playoff_round_step = 0;
    } else if (n == 4) {
        season->series[SEASON_SERIES_SF0].club_a = seeds[0];
        season->series[SEASON_SERIES_SF0].club_b = seeds[3];
        season->series[SEASON_SERIES_SF0].seed_a = 1;
        season->series[SEASON_SERIES_SF0].seed_b = 4;

        season->series[SEASON_SERIES_SF1].club_a = seeds[1];
        season->series[SEASON_SERIES_SF1].club_b = seeds[2];
        season->series[SEASON_SERIES_SF1].seed_a = 2;
        season->series[SEASON_SERIES_SF1].seed_b = 3;
        season->playoff_round_step = 1;
    } else {
        season->series[SEASON_SERIES_FINAL].club_a = seeds[0];
        season->series[SEASON_SERIES_FINAL].club_b = seeds[1];
        season->series[SEASON_SERIES_FINAL].seed_a = 1;
        season->series[SEASON_SERIES_FINAL].seed_b = 2;
        season->playoff_round_step = 2;
    }
}

static void draw_clubs(int* indices, int count, unsigned int* rng_seed)
{
    for (int i = 0; i < count; i++)
        indices[i] = i;
    rng_shuffle(rng_seed, indices, count);
}

static unsigned int hash_season_id(const char* id)
{
    unsigned int h = 2166136261u;
    for (const unsigned char* p = (const unsigned char*)id; p && *p; p++) {
        h ^= *p;
        h *= 16777619u;
    }
    return h ? h : 1u;
}

static void generate_season_id(char out[SEASON_ID_MAX], unsigned int fallback_seed)
{
    unsigned char entropy[16];
    if (platform_random_bytes(entropy, sizeof(entropy)) != 0) {
        unsigned int s = fallback_seed ? fallback_seed : 1u;
        for (size_t i = 0; i < sizeof(entropy); i++) {
            entropy[i] = (unsigned char)seeded_rand(&s, 256);
        }
    }
    static const char digits[] = "0123456789abcdef";
    out[0] = 's';
    for (size_t i = 0; i < sizeof(entropy); i++) {
        out[1u + 2u * i] = digits[entropy[i] >> 4];
        out[2u + 2u * i] = digits[entropy[i] & 15u];
    }
    out[1u + 2u * sizeof(entropy)] = '\0';
}

static void set_season_identity(Season* season, const char* id, unsigned int draw_seed)
{
    snprintf(season->id, sizeof(season->id), "%s", id ? id : "");
    season->draw_seed = draw_seed ? draw_seed : hash_season_id(season->id);
    // A separate draw: neither hosting the opener nor the catalog position should win a tie.
    unsigned int seed = rng_derive(season->draw_seed);
    draw_clubs(season->draw_rank, season->num_clubs, &seed);
}

static int allocate_regular_schedule(Season* season, int rounds, int games_per_round)
{
    season->num_regular_rounds = rounds;
    season->games_per_round = games_per_round;
    season->regular_matches = calloc((size_t)(rounds * games_per_round), sizeof(SeasonMatch));
    return season->regular_matches != NULL;
}

static int generate_full_schedule(Season* season, unsigned int* rng_seed)
{
    int n = season->num_clubs;
    int has_bye = (n & 1) ? 1 : 0;
    int ring_size = n + has_bye;
    int base_rounds = ring_size - 1;
    int games_per_round = ring_size / 2;
    const int double_leg = season->config.regular_format == SEASON_REGULAR_TWICE;
    if (!allocate_regular_schedule(season, base_rounds * (1 + double_leg), games_per_round)) return -1;

    // Pin the bye in an odd field so every club visits every moving position.
    int slots[SEASON_MAX_CLUBS];
    if (has_bye) slots[0] = -1;
    draw_clubs(slots + has_bye, n, rng_seed);

    // Berger circle method for base_rounds.
    for (int r = 0; r < base_rounds; r++) {
        for (int g = 0; g < games_per_round; g++) {
            int a = slots[g];
            int b = slots[ring_size - 1 - g];
            // Moving clubs alternate by position. Only the pinned club alternates by round.
            if ((g == 0 ? r : g) & 1) {
                int tmp = a;
                a = b;
                b = tmp;
            }
            SeasonMatch* m = &season->regular_matches[r * games_per_round + g];
            if (a < 0 || b < 0) {
                init_empty_match(m, -1, -1);
            } else {
                init_empty_match(m, a, b);
            }
        }

        // Rotate slots[1..ring_size-1] clockwise by one step (pinning slots[0]).
        int last = slots[ring_size - 1];
        for (int i = ring_size - 1; i > 1; i--) {
            slots[i] = slots[i - 1];
        }
        slots[1] = last;
    }

    // Double round-robin return leg: mirror home and away.
    if (double_leg) {
        for (int r = 0; r < base_rounds; r++) {
            for (int g = 0; g < games_per_round; g++) {
                const SeasonMatch* first_leg = &season->regular_matches[r * games_per_round + g];
                SeasonMatch* second_leg = &season->regular_matches[(base_rounds + r) * games_per_round + g];
                init_empty_match(second_leg, first_leg->club_b, first_leg->club_a);
            }
        }
    }
    return 0;
}

static int offset_cycle_length(int count, int offset)
{
    int length = 1;
    for (int position = offset; position != 0; position = (position + offset) % count)
        length++;
    return length;
}

static int generate_shortened_schedule(Season* season, unsigned int* rng_seed)
{
    const int n = season->num_clubs;
    const int games = season_regular_games_per_club(SEASON_REGULAR_SHORTENED, n);
    const int width = n / 2;
    int lengths[SEASON_MAX_CLUBS / 2];
    int rounds = games % 2;
    for (int offset = 1; offset <= games / 2; offset++) {
        lengths[offset - 1] = offset_cycle_length(n, offset);
        rounds += 2 + lengths[offset - 1] % 2;
    }
    if (!allocate_regular_schedule(season, rounds, width)) return -1;
    for (int i = 0; i < rounds * width; i++)
        init_empty_match(&season->regular_matches[i], -1, -1);

    int clubs[SEASON_MAX_CLUBS];
    draw_clubs(clubs, n, rng_seed);
    SeasonMatch* block = season->regular_matches;
    // At each distance around the draw, the directed fixtures form disjoint cycles.
    // Alternate matchdays along each cycle, reserving a third day for an odd cycle's closing fixture.
    for (int offset = 1; offset <= games / 2; offset++) {
        const int length = lengths[offset - 1];
        int next_slot[3] = {0, width, 2 * width};
        for (int start = 0; start < n / length; start++) {
            int position = start;
            for (int edge = 0; edge < length; edge++) {
                const int next = (position + offset) % n;
                const int day = (length % 2 && edge == length - 1) ? 2 : edge % 2;
                init_empty_match(&block[next_slot[day]++], clubs[position], clubs[next]);
                position = next;
            }
        }
        block += (2 + length % 2) * width;
    }
    // Only an even field can have one extra game per club: pair opposite slots in the draw.
    if (games % 2) {
        for (int i = 0; i < width; i++)
            init_empty_match(&block[i], clubs[i], clubs[i + width]);
    }
    return 0;
}

Season* season_create(
    const SeasonConfig* config, const TeamData* catalog, int catalog_count, const int* selected_indices,
    int num_selected, int user_selected_pos, unsigned int* rng_seed
)
{
    if (!catalog || catalog_count < 2) return NULL;

    int indices[SEASON_MAX_CLUBS];
    int count = 0;
    if (selected_indices != NULL && num_selected >= 2) {
        count = (num_selected > SEASON_MAX_CLUBS) ? SEASON_MAX_CLUBS : num_selected;
        for (int i = 0; i < count; i++) {
            if (selected_indices[i] < 0 || selected_indices[i] >= catalog_count) return NULL;
            for (int j = 0; j < i; j++) {
                if (selected_indices[j] == selected_indices[i]) return NULL;
            }
            indices[i] = selected_indices[i];
        }
    } else {
        count = (catalog_count > SEASON_MAX_CLUBS) ? SEASON_MAX_CLUBS : catalog_count;
        for (int i = 0; i < count; i++) {
            indices[i] = i;
        }
    }

    if (user_selected_pos < 0 || user_selected_pos >= count) {
        user_selected_pos = 0;
    }

    SeasonConfig cfg = sanitize_config(config, count);
    if (cfg.regular_format == SEASON_REGULAR_NONE && count > cfg.playoff_teams) {
        // Trim to bracket size while guaranteeing the user's club is retained.
        if (user_selected_pos >= cfg.playoff_teams) {
            int tmp = indices[0];
            indices[0] = indices[user_selected_pos];
            indices[user_selected_pos] = tmp;
            user_selected_pos = 0;
        }
        count = cfg.playoff_teams;
    }

    Season* season = (Season*)calloc(1, sizeof(Season));
    if (!season) return NULL;

    season->config = cfg;
    season->num_clubs = count;
    season->user_club = user_selected_pos;
    season->gold_club = -1;
    season->silver_club = -1;
    season->bronze_club = -1;

    season->clubs = (TeamData*)calloc((size_t)count, sizeof(TeamData));
    if (!season->clubs) {
        season_destroy(season);
        return NULL;
    }
    for (int i = 0; i < count; i++) {
        if (team_data_clone(&catalog[indices[i]], &season->clubs[i]) != 0) {
            season_destroy(season);
            return NULL;
        }
    }

    unsigned int local_seed = rng_seed ? *rng_seed : 12345u;
    setup_playoff_structure(season);

    if (cfg.regular_format != SEASON_REGULAR_NONE) {
        season->phase = SEASON_PHASE_REGULAR;
        season->current_round = 0;
        int failed = cfg.regular_format == SEASON_REGULAR_SHORTENED ? generate_shortened_schedule(season, &local_seed)
                                                                    : generate_full_schedule(season, &local_seed);
        if (failed != 0) {
            season_destroy(season);
            return NULL;
        }
    } else {
        season->phase = SEASON_PHASE_PLAYOFFS;
        int seeds[8];
        draw_clubs(seeds, cfg.playoff_teams, &local_seed);
        seed_opening_playoff_round(season, seeds);
    }

    // Draw seed derives from the stream's state without consuming it; the file identity is 128-bit random.
    const unsigned int draw_seed = (local_seed ^ 0x9E3779B9u) | 1u;
    char new_id[SEASON_ID_MAX];
    generate_season_id(new_id, draw_seed);
    set_season_identity(season, new_id, draw_seed);
    season->updated_at = (long long)time(NULL);
    if (rng_seed) *rng_seed = local_seed;
    return season;
}

Season* season_clone_copy(const Season* src)
{
    if (!src || !src->clubs || src->num_clubs < 2) return NULL;
    Season* copy = (Season*)calloc(1, sizeof(Season));
    if (!copy) return NULL;

    *copy = *src;
    copy->clubs = (TeamData*)calloc((size_t)src->num_clubs, sizeof(TeamData));
    copy->regular_matches = NULL;
    if (!copy->clubs) {
        season_destroy(copy);
        return NULL;
    }
    for (int i = 0; i < src->num_clubs; i++) {
        if (team_data_clone(&src->clubs[i], &copy->clubs[i]) != 0) {
            season_destroy(copy);
            return NULL;
        }
    }
    const int total_reg = src->num_regular_rounds * src->games_per_round;
    if (total_reg > 0 && src->regular_matches != NULL) {
        copy->regular_matches = (SeasonMatch*)calloc((size_t)total_reg, sizeof(SeasonMatch));
        if (!copy->regular_matches) {
            season_destroy(copy);
            return NULL;
        }
        memcpy(copy->regular_matches, src->regular_matches, sizeof(SeasonMatch) * (size_t)total_reg);
    }

    char new_id[SEASON_ID_MAX];
    generate_season_id(new_id, src->draw_seed ^ 0x5A5A5A5Au);
    set_season_identity(copy, new_id, src->draw_seed);
    copy->updated_at = (long long)time(NULL);
    return copy;
}

int season_record_path(char* out, size_t max_len, const char* season_id)
{
    char dir[PATH_MAX];
    if (platform_get_profile_seasons_dir(dir, sizeof(dir)) != 0) return 1;
    return platform_record_path(out, max_len, dir, season_id);
}

int season_write_record(const void* season, const char* filename)
{
    return season_save(season, filename);
}

FileWriteStatus season_autosave(Season* season)
{
    if (!season) return WRITE_FAILED;
    long long now = (long long)time(NULL);
    season->updated_at = (now > season->updated_at) ? now : (season->updated_at + 1);

    char dir[PATH_MAX];
    season->save_status = (platform_get_profile_seasons_dir(dir, sizeof(dir)) != 0)
                              ? WRITE_FAILED
                              : platform_write_record(dir, season->id, season_write_record, season);
    if (season->save_status == WRITE_FAILED) pnb_log(LOG_WARN, "Season: could not save");
    return season->save_status;
}

FileWriteStatus season_save_status(const Season* season)
{
    if (season->save_status != WRITE_PENDING) return season->save_status;
    char path[PATH_MAX];
    return season_record_path(path, sizeof(path), season->id) == 0 ? platform_file_status(path) : WRITE_FAILED;
}

void season_destroy(Season* season)
{
    if (!season) return;
    if (season->clubs) {
        for (int i = 0; i < season->num_clubs; i++) {
            team_data_free_single(&season->clubs[i]);
        }
        free(season->clubs);
    }
    free(season->regular_matches);
    free(season);
}

int season_is_finished(const Season* season)
{
    return (season != NULL && season->phase == SEASON_PHASE_FINISHED) ? 1 : 0;
}

void season_result_periods_won(const SeasonMatchResult* r, int out_periods[2])
{
    int p0 = 0;
    int p1 = 0;
    if (r->p0_runs[0] > r->p0_runs[1]) {
        p0++;
    } else if (r->p0_runs[1] > r->p0_runs[0]) {
        p1++;
    }
    if (r->p1_runs[0] > r->p1_runs[1]) {
        p0++;
    } else if (r->p1_runs[1] > r->p1_runs[0]) {
        p1++;
    }
    if (r->decided_in != SEASON_DECIDED_REGULATION) {
        if (r->winner == 0) {
            p0++;
        } else {
            p1++;
        }
    }
    out_periods[0] = p0;
    out_periods[1] = p1;
}

static SeasonDecidedIn record_decision(const GameRecord* record)
{
    const int last = record->phase_count > 0 ? record->phases[record->phase_count - 1].period : 0;
    return last >= 4 ? SEASON_DECIDED_CONTEST : last == 2 ? SEASON_DECIDED_SUPER : SEASON_DECIDED_REGULATION;
}

SeasonMatchResult season_match_result(const SeasonMatch* match)
{
    SeasonMatchResult result = {.winner = match->winner, .decided_in = record_decision(&match->record)};
    for (int side = 0; side < 2; side++) {
        result.p0_runs[side] = game_record_completed_runs(&match->record, 0, side);
        result.p1_runs[side] = game_record_completed_runs(&match->record, 1, side);
        result.super_runs[side] = game_record_completed_runs(&match->record, 2, side);
        result.contest_runs[side] = game_record_completed_runs(&match->record, 3, side);
    }
    return result;
}

static int compare_totals(const SeasonStandingRow* a, const SeasonStandingRow* b)
{
    if (a->points != b->points) return a->points - b->points;
    if (a->wins_3p != b->wins_3p) return a->wins_3p - b->wins_3p;
    int pd_a = a->periods_for - a->periods_against;
    int pd_b = b->periods_for - b->periods_against;
    if (pd_a != pd_b) return pd_a - pd_b;
    int rd_a = a->runs_for - a->runs_against;
    int rd_b = b->runs_for - b->runs_against;
    if (rd_a != rd_b) return rd_a - rd_b;
    return a->runs_for - b->runs_for;
}

static int standing_row_better(
    const Season* season, const int* mutual_points, const SeasonStandingRow* a, const SeasonStandingRow* b
)
{
    int diff = compare_totals(a, b);
    if (diff != 0) return diff > 0;
    int ca = a->club_index, cb = b->club_index;
    if (mutual_points[ca] != mutual_points[cb]) return mutual_points[ca] > mutual_points[cb];
    return season->draw_rank[ca] < season->draw_rank[cb];
}

static int counts_in_table(const Season* season, const SeasonMatch* m)
{
    return m->played && m->club_a >= 0 && m->club_b >= 0 && m->club_a < season->num_clubs &&
           m->club_b < season->num_clubs;
}

static void clear_incomplete_mutual_points(
    int num_clubs, const SeasonStandingRow* rows, int met[SEASON_MAX_CLUBS][SEASON_MAX_CLUBS], int* mutual_points
)
{
    for (int a = 0; a < num_clubs; a++) {
        for (int b = a + 1; b < num_clubs; b++) {
            if (met[a][b] || compare_totals(&rows[a], &rows[b]) != 0) continue;
            // A missing pairing disqualifies head-to-head for the whole tied group, not just this pair.
            for (int c = 0; c < num_clubs; c++) {
                if (compare_totals(&rows[a], &rows[c]) == 0) mutual_points[c] = 0;
            }
            break;
        }
    }
}

void season_compute_standings(const Season* season, SeasonStandingRow* out_rows)
{
    if (!season || !out_rows || season->num_clubs <= 0) return;

    for (int c = 0; c < season->num_clubs; c++) {
        memset(&out_rows[c], 0, sizeof(out_rows[c]));
        out_rows[c].club_index = c;
    }

    int mutual_points[SEASON_MAX_CLUBS] = {0};
    if (season->regular_matches != NULL) {
        int total = season->num_regular_rounds * season->games_per_round;
        for (int i = 0; i < total; i++) {
            const SeasonMatch* m = &season->regular_matches[i];
            if (!counts_in_table(season, m)) continue;

            SeasonStandingRow* ra = &out_rows[m->club_a];
            SeasonStandingRow* rb = &out_rows[m->club_b];
            ra->played++;
            rb->played++;
            const SeasonMatchResult scores = season_match_result(m);

            // Regulation runs (periods 1 & 2)
            ra->runs_for += scores.p0_runs[0] + scores.p1_runs[0];
            ra->runs_against += scores.p0_runs[1] + scores.p1_runs[1];
            rb->runs_for += scores.p0_runs[1] + scores.p1_runs[1];
            rb->runs_against += scores.p0_runs[0] + scores.p1_runs[0];

            // Regulation periods won/lost
            if (scores.p0_runs[0] > scores.p0_runs[1]) {
                ra->periods_for++;
                rb->periods_against++;
            } else if (scores.p0_runs[1] > scores.p0_runs[0]) {
                rb->periods_for++;
                ra->periods_against++;
            }
            if (scores.p1_runs[0] > scores.p1_runs[1]) {
                ra->periods_for++;
                rb->periods_against++;
            } else if (scores.p1_runs[1] > scores.p1_runs[0]) {
                rb->periods_for++;
                ra->periods_against++;
            }

            int is_reg = (scores.decided_in == SEASON_DECIDED_REGULATION);
            SeasonStandingRow* win_row = (m->winner == 0) ? ra : rb;
            SeasonStandingRow* lose_row = (m->winner == 0) ? rb : ra;
            win_row->wins++;
            lose_row->losses++;
            if (is_reg) {
                win_row->wins_3p++;
                win_row->points += 3;
                lose_row->losses_0p++;
            } else {
                win_row->wins_2p++;
                win_row->points += 2;
                lose_row->losses_1p++;
                lose_row->points += 1;
            }
        }

        // A beats B beats C beats A cannot be sorted pairwise. Count points within each tied group.
        int met[SEASON_MAX_CLUBS][SEASON_MAX_CLUBS] = {{0}};
        for (int i = 0; i < total; i++) {
            const SeasonMatch* m = &season->regular_matches[i];
            if (!counts_in_table(season, m)) continue;
            if (compare_totals(&out_rows[m->club_a], &out_rows[m->club_b]) != 0) continue;
            met[m->club_a][m->club_b] = met[m->club_b][m->club_a] = 1;
            int win_points = record_decision(&m->record) == SEASON_DECIDED_REGULATION ? 3 : 2;
            mutual_points[m->winner == 0 ? m->club_a : m->club_b] += win_points;
            mutual_points[m->winner == 0 ? m->club_b : m->club_a] += 3 - win_points;
        }
        if (season->config.regular_format == SEASON_REGULAR_SHORTENED) {
            clear_incomplete_mutual_points(season->num_clubs, out_rows, met, mutual_points);
        }
    }

    // Insertion sort (small N <= 32, deterministic, clean tie-breaking).
    for (int i = 1; i < season->num_clubs; i++) {
        SeasonStandingRow key = out_rows[i];
        int j = i - 1;
        while (j >= 0 && standing_row_better(season, mutual_points, &key, &out_rows[j])) {
            out_rows[j + 1] = out_rows[j];
            j--;
        }
        out_rows[j + 1] = key;
    }
}

static void playoff_stage_range(int step, int* out_first, int* out_last)
{
    if (step == 0) {
        *out_first = SEASON_SERIES_QF0;
        *out_last = SEASON_SERIES_QF3;
    } else if (step == 1) {
        *out_first = SEASON_SERIES_SF0;
        *out_last = SEASON_SERIES_SF1;
    } else {
        *out_first = SEASON_SERIES_BRONZE;
        *out_last = SEASON_SERIES_FINAL;
    }
}

// A series' next game. The higher seed hosts the odd games (1, 3, 5).
static SeasonScheduledSlot series_next_game(const Season* season, int index)
{
    const PlayoffSeries* ser = &season->series[index];
    const int flip_home = ser->num_games & 1;
    return (SeasonScheduledSlot){
        .is_playoff = 1,
        .index = index,
        .club_a = flip_home ? ser->club_b : ser->club_a,
        .club_b = flip_home ? ser->club_a : ser->club_b,
        .seed_a = flip_home ? ser->seed_b : ser->seed_a,
        .seed_b = flip_home ? ser->seed_a : ser->seed_b,
        .wins_a = flip_home ? ser->wins_b : ser->wins_a,
        .wins_b = flip_home ? ser->wins_a : ser->wins_b,
        .wins_needed = ser->wins_needed,
    };
}

static int series_has_a_game_to_come(const PlayoffSeries* ser)
{
    return ser->active && ser->club_a >= 0 && ser->club_b >= 0 && ser->winner_club < 0;
}

int season_get_todays_matches(const Season* season, SeasonScheduledSlot* out_slots, int max_out)
{
    if (!season || !out_slots || max_out <= 0 || season->phase == SEASON_PHASE_FINISHED) return 0;

    int count = 0;
    if (season->phase == SEASON_PHASE_REGULAR) {
        if (season->current_round < 0 || season->current_round >= season->num_regular_rounds) return 0;
        int base = season->current_round * season->games_per_round;
        for (int g = 0; g < season->games_per_round && count < max_out; g++) {
            const SeasonMatch* m = &season->regular_matches[base + g];
            if (m->club_a < 0 || m->club_b < 0 || m->played) continue;
            SeasonScheduledSlot slot = {0};
            slot.is_playoff = 0;
            slot.index = base + g;
            slot.club_a = m->club_a;
            slot.club_b = m->club_b;
            slot.wins_needed = 1;
            out_slots[count++] = slot;
        }
        return count;
    }

    // Playoff phase: emit all undecided active series in the current stage.
    int first = 0;
    int last = 0;
    playoff_stage_range(season->playoff_round_step, &first, &last);
    for (int s = first; s <= last && count < max_out; s++) {
        if (series_has_a_game_to_come(&season->series[s])) out_slots[count++] = series_next_game(season, s);
    }
    return count;
}

// How many days a playoff stage has had, and is known to have next.
static int playoff_stage_days(const Season* season, int step)
{
    int first = 0;
    int last = 0;
    int days = 0;
    playoff_stage_range(step, &first, &last);
    for (int s = first; s <= last; s++) {
        const PlayoffSeries* ser = &season->series[s];
        const int games = ser->num_games + series_has_a_game_to_come(ser);
        if (games > days) days = games;
    }
    return days;
}

int season_day_count(const Season* season)
{
    int days = season->num_regular_rounds;
    for (int step = 0; step <= 2; step++)
        days += playoff_stage_days(season, step);
    return days;
}

SeasonDay season_day(const Season* season, int day)
{
    SeasonDay out = {.playoff_step = -1, .number = day};
    if (day < 0) return out;
    if (day < season->num_regular_rounds) {
        for (int g = 0; g < season->games_per_round && out.count < SEASON_MAX_DAY_MATCHES; g++) {
            const SeasonMatch* m = &season->regular_matches[day * season->games_per_round + g];
            if (m->club_a < 0 || m->club_b < 0) continue;
            out.matches[out.count++] = (SeasonDayMatch){m->club_a, m->club_b, m->played ? m : NULL};
        }
        return out;
    }
    out.number -= season->num_regular_rounds;
    for (out.playoff_step = 0; out.playoff_step <= 2; out.playoff_step++) {
        const int days = playoff_stage_days(season, out.playoff_step);
        if (out.number < days) break;
        out.number -= days;
    }
    if (out.playoff_step > 2) return out;
    int first = 0;
    int last = 0;
    playoff_stage_range(out.playoff_step, &first, &last);
    for (int i = 0; i <= last - first; i++) {
        // The final goes above the bronze game.
        const int s = (out.playoff_step == 2) ? last - i : first + i;
        const PlayoffSeries* ser = &season->series[s];
        if (out.number < ser->num_games) {
            const SeasonMatch* m = &ser->games[out.number];
            out.matches[out.count++] = (SeasonDayMatch){m->club_a, m->club_b, m};
        } else if (out.number == ser->num_games && series_has_a_game_to_come(ser)) {
            const SeasonScheduledSlot next = series_next_game(season, s);
            out.matches[out.count++] = (SeasonDayMatch){next.club_a, next.club_b, NULL};
        }
    }
    return out;
}

int season_today(const Season* season)
{
    const int days = season_day_count(season);
    for (int d = 0; d < days; d++) {
        const SeasonDay day = season_day(season, d);
        for (int i = 0; i < day.count; i++) {
            if (day.matches[i].result == NULL) return d;
        }
    }
    return days > 0 ? days - 1 : 0;
}

int season_find_user_match_today(const Season* season, SeasonScheduledSlot* out_slot)
{
    if (!season || season->phase == SEASON_PHASE_FINISHED) return 0;
    SeasonScheduledSlot slots[SEASON_MAX_DAY_MATCHES];
    int count = season_get_todays_matches(season, slots, SEASON_MAX_DAY_MATCHES);
    for (int i = 0; i < count; i++) {
        if (slots[i].club_a == season->user_club || slots[i].club_b == season->user_club) {
            if (out_slot) *out_slot = slots[i];
            return 1;
        }
    }
    return 0;
}

static void accumulate_player_stats(Season* season, int club_a, int club_b, const GameRecord* record)
{
    if (!season || club_a < 0 || club_b < 0 || club_a >= season->num_clubs || club_b >= season->num_clubs) return;
    int clubs[2] = {club_a, club_b};
    for (int side = 0; side < 2; side++) {
        int c = clubs[side];
        for (int p = 0; p < SEASON_MAX_PLAYERS; p++) {
            season->stats[c][p].matches++;
            if (record) {
                const PlayerLine* line = &record->lines[side][p];
                season->stats[c][p].kunnarit += line->kunnarit;
                season->stats[c][p].lyodyt += line->lyodyt;
                season->stats[c][p].tuodut += line->tuodut;
            }
        }
    }
}

static int find_seed_of_club(const Season* season, int club_idx)
{
    for (int i = 0; i < season->config.playoff_teams; i++) {
        if (season->playoff_seeds[i] == club_idx) return i + 1;
    }
    return 0;
}

static void advance_playoffs_if_stage_done(Season* season)
{
    if (season->phase != SEASON_PHASE_PLAYOFFS) return;

    int first = 0;
    int last = 0;
    playoff_stage_range(season->playoff_round_step, &first, &last);
    for (int s = first; s <= last; s++) {
        const PlayoffSeries* ser = &season->series[s];
        if (ser->active && ser->winner_club < 0) {
            return; // At least one series in this stage is still active.
        }
    }

    if (season->playoff_round_step == 0) {
        // All 4 Quarterfinals finished -> populate Semifinals!
        int winners[4];
        int w_seeds[4];
        for (int i = 0; i < 4; i++) {
            winners[i] = season->series[SEASON_SERIES_QF0 + i].winner_club;
            w_seeds[i] = find_seed_of_club(season, winners[i]);
        }

        if (season->config.regular_format != SEASON_REGULAR_NONE) {
            // Authentic Superpesis semifinal re-seeding: highest remaining seed vs lowest remaining seed!
            for (int i = 1; i < 4; i++) {
                int wc = winners[i];
                int ws = w_seeds[i];
                int j = i - 1;
                while (j >= 0 && w_seeds[j] > ws) {
                    winners[j + 1] = winners[j];
                    w_seeds[j + 1] = w_seeds[j];
                    j--;
                }
                winners[j + 1] = wc;
                w_seeds[j + 1] = ws;
            }
            season->series[SEASON_SERIES_SF0].club_a = winners[0];
            season->series[SEASON_SERIES_SF0].club_b = winners[3];
            season->series[SEASON_SERIES_SF0].seed_a = w_seeds[0];
            season->series[SEASON_SERIES_SF0].seed_b = w_seeds[3];

            season->series[SEASON_SERIES_SF1].club_a = winners[1];
            season->series[SEASON_SERIES_SF1].club_b = winners[2];
            season->series[SEASON_SERIES_SF1].seed_a = w_seeds[1];
            season->series[SEASON_SERIES_SF1].seed_b = w_seeds[2];
        } else {
            // Standard knockout bracket progression: QF0 vs QF3, QF1 vs QF2.
            season->series[SEASON_SERIES_SF0].club_a = winners[0];
            season->series[SEASON_SERIES_SF0].club_b = winners[3];
            season->series[SEASON_SERIES_SF0].seed_a = w_seeds[0];
            season->series[SEASON_SERIES_SF0].seed_b = w_seeds[3];

            season->series[SEASON_SERIES_SF1].club_a = winners[1];
            season->series[SEASON_SERIES_SF1].club_b = winners[2];
            season->series[SEASON_SERIES_SF1].seed_a = w_seeds[1];
            season->series[SEASON_SERIES_SF1].seed_b = w_seeds[2];
        }
        season->playoff_round_step = 1;
    } else if (season->playoff_round_step == 1) {
        // Both Semifinals finished -> populate Final & Bronze Match!
        const PlayoffSeries* sf0 = &season->series[SEASON_SERIES_SF0];
        const PlayoffSeries* sf1 = &season->series[SEASON_SERIES_SF1];

        int f_a = sf0->winner_club;
        int f_b = sf1->winner_club;
        int fs_a = find_seed_of_club(season, f_a);
        int fs_b = find_seed_of_club(season, f_b);
        if (fs_b > 0 && (fs_a == 0 || fs_b < fs_a)) {
            int tc = f_a;
            f_a = f_b;
            f_b = tc;
            int ts = fs_a;
            fs_a = fs_b;
            fs_b = ts;
        }
        season->series[SEASON_SERIES_FINAL].club_a = f_a;
        season->series[SEASON_SERIES_FINAL].club_b = f_b;
        season->series[SEASON_SERIES_FINAL].seed_a = fs_a;
        season->series[SEASON_SERIES_FINAL].seed_b = fs_b;

        int b_a = sf0->loser_club;
        int b_b = sf1->loser_club;
        int bs_a = find_seed_of_club(season, b_a);
        int bs_b = find_seed_of_club(season, b_b);
        if (bs_b > 0 && (bs_a == 0 || bs_b < bs_a)) {
            int tc = b_a;
            b_a = b_b;
            b_b = tc;
            int ts = bs_a;
            bs_a = bs_b;
            bs_b = ts;
        }
        season->series[SEASON_SERIES_BRONZE].club_a = b_a;
        season->series[SEASON_SERIES_BRONZE].club_b = b_b;
        season->series[SEASON_SERIES_BRONZE].seed_a = bs_a;
        season->series[SEASON_SERIES_BRONZE].seed_b = bs_b;

        season->playoff_round_step = 2;
    } else {
        // Finals & Bronze complete -> crown medals!
        season->gold_club = season->series[SEASON_SERIES_FINAL].winner_club;
        season->silver_club = season->series[SEASON_SERIES_FINAL].loser_club;
        season->bronze_club =
            season->series[SEASON_SERIES_BRONZE].active ? season->series[SEASON_SERIES_BRONZE].winner_club : -1;
        season->phase = SEASON_PHASE_FINISHED;
    }
}

void season_record_match(Season* season, const SeasonScheduledSlot* slot, int winner, const GameRecord* record)
{
    if (!season || !slot || !record || record->phase_count == 0 || (winner != 0 && winner != 1)) {
        fprintf(stderr, "Cannot record a Season match without a finished match report and winner.\n");
        return;
    }

    SeasonMatch recorded;
    init_empty_match(&recorded, slot->club_a, slot->club_b);
    recorded.played = 1;
    recorded.winner = winner;
    recorded.record = *record;

    if (!slot->is_playoff) {
        int total = season->num_regular_rounds * season->games_per_round;
        if (slot->index < 0 || slot->index >= total) return;
        if (season->regular_matches[slot->index].played) return;
        season->regular_matches[slot->index] = recorded;
        accumulate_player_stats(season, slot->club_a, slot->club_b, record);
        return;
    }

    if (slot->index < 0 || slot->index >= SEASON_MAX_PLAYOFF_SERIES) return;
    PlayoffSeries* ser = &season->series[slot->index];
    if (!ser->active || ser->winner_club >= 0) return;

    if (ser->num_games < SEASON_MAX_SERIES_GAMES) {
        ser->games[ser->num_games] = recorded;
    }
    ser->num_games++;

    int winner_club = (recorded.winner == 0) ? slot->club_a : slot->club_b;
    if (winner_club == ser->club_a) {
        ser->wins_a++;
    } else if (winner_club == ser->club_b) {
        ser->wins_b++;
    }

    if (ser->wins_a >= ser->wins_needed) {
        ser->winner_club = ser->club_a;
        ser->loser_club = ser->club_b;
    } else if (ser->wins_b >= ser->wins_needed) {
        ser->winner_club = ser->club_b;
        ser->loser_club = ser->club_a;
    }

    accumulate_player_stats(season, slot->club_a, slot->club_b, record);
}

// Runs a team scores when it expects `expected`: a binomial of 12 trials, close to Poisson at these rates.
static int sample_runs(float expected, unsigned int* rng_seed)
{
    const int trials = 12;
    float p = expected / (float)trials;
    if (p > 0.72f) p = 0.72f;
    const int threshold = (int)(p * 32768.0f + 0.5f);
    int runs = 0;
    for (int i = 0; i < trials; i++) {
        if (seeded_rand(rng_seed, 32768) < threshold) runs++;
    }
    return runs;
}

static int pick_weighted_player(const TeamData* club, int for_power, unsigned int* rng_seed)
{
    int weights[SEASON_MAX_PLAYERS];
    int total = 0;
    for (int i = 0; i < SEASON_MAX_PLAYERS; i++) {
        int s = (club && club->players && i < club->num_players) ? club->players[i].speed : 3;
        int p = (club && club->players && i < club->num_players) ? club->players[i].power : 3;
        int base = for_power ? (p * p) : (s * s);
        // Authentic pesäpallo lineup role bias: #1-#3/#6/speed jokers score runs; #4-#5/power jokers drive runs.
        int role_bonus = 1;
        if (for_power) {
            if (i == 3 || i == 4 || i == 9)
                role_bonus = 3;
            else if (i == 2 || i == 10 || i == 11)
                role_bonus = 2;
        } else {
            if (i == 0 || i == 1 || i == 2 || i == 5 || i == 11)
                role_bonus = 3;
            else if (i == 6 || i == 10)
                role_bonus = 2;
        }
        weights[i] = base * role_bonus;
        if (weights[i] < 1) weights[i] = 1;
        total += weights[i];
    }
    int roll = seeded_rand(rng_seed, total);
    int acc = 0;
    for (int i = 0; i < SEASON_MAX_PLAYERS; i++) {
        acc += weights[i];
        if (roll < acc) return i;
    }
    return 0;
}

static void
open_sampled_phase(GameRecord* record, Scoreboard* scoreboard, int halves, const int runs[2], unsigned int* rng_seed)
{
    game_record_open_phase(record, scoreboard);
    RecordPhase* phase = &record->phases[record->phase_count - 1];
    for (int side = 0; side < 2; side++) {
        const int offset = (side != phase->first_batting_side);
        for (int run = 0; run < runs[side]; run++) {
            const int half = offset + 2 * seeded_rand(rng_seed, halves / 2);
            phase->runs[half]++;
        }
    }
    scoreboard->inning += halves - 1;
    game_record_close_half_inning(record, scoreboard);
    game_record_finish_phase(record, scoreboard);
    scoreboard->inning++;
}

static void
sample_line_score(const Season* season, const SeasonMatchResult* result, unsigned int rng_seed, GameRecord* record)
{
    const int halves = season->config.innings_per_period * 2;
    Scoreboard scoreboard = {.half_innings_in_period = halves, .plays_first = seeded_rand(&rng_seed, 2)};
    for (int side = 0; side < 2; side++)
        for (int slot = 0; slot < ROSTER_SIZE; slot++)
            scoreboard.teams[side].batter_order[slot] = slot;

    open_sampled_phase(record, &scoreboard, halves, result->p0_runs, &rng_seed);
    scoreboard.period = 1;
    open_sampled_phase(record, &scoreboard, halves, result->p1_runs, &rng_seed);
    if (result->decided_in == SEASON_DECIDED_REGULATION) return;
    scoreboard.period = 2;
    open_sampled_phase(record, &scoreboard, 2, result->super_runs, &rng_seed);
    if (result->decided_in == SEASON_DECIDED_SUPER) return;
    scoreboard.period = 4;
    open_sampled_phase(record, &scoreboard, 2, result->contest_runs, &rng_seed);
}

static void simulate_ai_match(
    const Season* season, int club_a, int club_b, unsigned int* rng_seed, SeasonMatchResult* out_res,
    GameRecord* out_record
)
{
    memset(out_res, 0, sizeof(*out_res));
    memset(out_record, 0, sizeof(*out_record));

    const TeamData* ta = &season->clubs[club_a];
    const TeamData* tb = &season->clubs[club_b];
    float prob_a = season_team_win_probability(ta, tb);
    // Subtle home-field boost (+0.025) matching Superpesis reality.
    float eff_prob_a = prob_a + 0.025f;
    if (eff_prob_a > 0.92f) eff_prob_a = 0.92f;
    if (eff_prob_a < 0.08f) eff_prob_a = 0.08f;

    // Every phase is played at the game's own measured rates; the stronger club scores up to a quarter more, the
    // weaker as much less, so a match's runs are the game's whatever the matchup.
    const float tilt = (eff_prob_a - 0.5f) * 0.85f;
    const float strength_a = 1.0f + tilt;
    const float strength_b = 1.0f - tilt;
    const float period_runs = SEASON_RUNS_PER_TEAM_INNING * (float)season->config.innings_per_period;

    out_res->p0_runs[0] = sample_runs(period_runs * strength_a, rng_seed);
    out_res->p0_runs[1] = sample_runs(period_runs * strength_b, rng_seed);
    out_res->p1_runs[0] = sample_runs(period_runs * strength_a, rng_seed);
    out_res->p1_runs[1] = sample_runs(period_runs * strength_b, rng_seed);

    int per_a =
        (out_res->p0_runs[0] > out_res->p0_runs[1] ? 1 : 0) + (out_res->p1_runs[0] > out_res->p1_runs[1] ? 1 : 0);
    int per_b =
        (out_res->p0_runs[1] > out_res->p0_runs[0] ? 1 : 0) + (out_res->p1_runs[1] > out_res->p1_runs[0] ? 1 : 0);

    if (per_a != per_b) {
        out_res->winner = (per_a > per_b) ? 0 : 1;
        out_res->decided_in = SEASON_DECIDED_REGULATION;
    } else {
        // Tied in periods -> Super Inning!
        out_res->super_runs[0] = sample_runs(SEASON_RUNS_PER_TEAM_INNING * strength_a, rng_seed);
        out_res->super_runs[1] = sample_runs(SEASON_RUNS_PER_TEAM_INNING * strength_b, rng_seed);
        if (out_res->super_runs[0] != out_res->super_runs[1]) {
            out_res->winner = (out_res->super_runs[0] > out_res->super_runs[1]) ? 0 : 1;
            out_res->decided_in = SEASON_DECIDED_SUPER;
        } else {
            // Super Inning tied -> Kotiutuskilpailu (always decisive).
            int ca = sample_runs(SEASON_RUNS_PER_TEAM_CONTEST * strength_a, rng_seed);
            int cb = sample_runs(SEASON_RUNS_PER_TEAM_CONTEST * strength_b, rng_seed);
            if (ca == cb) {
                int roll = seeded_rand(rng_seed, 32768);
                int thr = (int)(eff_prob_a * 32768.0f + 0.5f);
                if (roll < thr) {
                    ca++;
                } else {
                    cb++;
                }
            }
            out_res->contest_runs[0] = ca;
            out_res->contest_runs[1] = cb;
            out_res->winner = (ca > cb) ? 0 : 1;
            out_res->decided_in = SEASON_DECIDED_CONTEST;
        }
    }

    // Sample the half-innings without changing the Season's stream for results or player lines.
    sample_line_score(season, out_res, rng_derive(*rng_seed), out_record);
    // Each non-contest run is a kunnari (K and T to its batter) or a run another batter batted in (L to him, T to the
    // runner).
    const TeamData* pair[2] = {ta, tb};
    int total_runs[2] = {
        out_res->p0_runs[0] + out_res->p1_runs[0] + out_res->super_runs[0],
        out_res->p0_runs[1] + out_res->p1_runs[1] + out_res->super_runs[1],
    };
    for (int side = 0; side < 2; side++) {
        for (int r = 0; r < total_runs[side]; r++) {
            int batter = pick_weighted_player(pair[side], 1, rng_seed);
            int runner = pick_weighted_player(pair[side], 0, rng_seed);
            int pwr = (pair[side]->players && batter < pair[side]->num_players) ? pair[side]->players[batter].power : 3;
            int kunnari_pct = (pwr >= 5) ? 14 : ((pwr >= 4) ? 8 : 3);
            if (seeded_rand(rng_seed, 100) < kunnari_pct) {
                out_record->lines[side][batter].kunnarit++;
                out_record->lines[side][batter].tuodut++;
            } else {
                out_record->lines[side][batter].lyodyt++;
                out_record->lines[side][runner].tuodut++;
            }
        }
    }
}

void season_finish_day(Season* season, const SeasonScheduledSlot* played_today, unsigned int* rng_seed)
{
    if (!season || season->phase == SEASON_PHASE_FINISHED) return;

    unsigned int local_seed = rng_seed ? *rng_seed : 42u;
    SeasonScheduledSlot slots[SEASON_MAX_DAY_MATCHES];
    int count = season_get_todays_matches(season, slots, SEASON_MAX_DAY_MATCHES);
    for (int i = 0; i < count; i++) {
        // A series still undecided after the user's game today is still on today's list: it has had its game.
        if (played_today != NULL && played_today->is_playoff && slots[i].is_playoff &&
            slots[i].index == played_today->index) {
            continue;
        }
        SeasonMatchResult res;
        GameRecord record;
        simulate_ai_match(season, slots[i].club_a, slots[i].club_b, &local_seed, &res, &record);
        season_record_match(season, &slots[i], res.winner, &record);
    }

    if (season->phase == SEASON_PHASE_REGULAR) {
        season->current_round++;
        if (season->current_round >= season->num_regular_rounds) {
            // Regular season complete -> seed playoffs from official standings!
            SeasonStandingRow rows[SEASON_MAX_CLUBS];
            season_compute_standings(season, rows);
            int seeds[8] = {-1, -1, -1, -1, -1, -1, -1, -1};
            for (int i = 0; i < season->config.playoff_teams && i < season->num_clubs; i++) {
                seeds[i] = rows[i].club_index;
            }
            season->phase = SEASON_PHASE_PLAYOFFS;
            seed_opening_playoff_round(season, seeds);
        }
    } else if (season->phase == SEASON_PHASE_PLAYOFFS) {
        advance_playoffs_if_stage_done(season);
    }

    if (rng_seed) *rng_seed = local_seed;
}

int season_match_crowns_champions(const Season* season, const SeasonScheduledSlot* slot, int winner_side)
{
    if (season == NULL || slot == NULL || !slot->is_playoff || slot->index != SEASON_SERIES_FINAL) return 0;
    if (winner_side != 0 && winner_side != 1) return 0;
    const PlayoffSeries* final = &season->series[SEASON_SERIES_FINAL];
    if (!final->active || final->winner_club >= 0) return 0;
    const int winner_club = (winner_side == 0) ? slot->club_a : slot->club_b;
    if (winner_club == final->club_a) return final->wins_a + 1 >= final->wins_needed;
    if (winner_club == final->club_b) return final->wins_b + 1 >= final->wins_needed;
    return 0;
}

static int collect_leaderboard(const Season* season, int by_runners, SeasonLeaderboardEntry* out, int max_out)
{
    if (!season || !out || max_out <= 0) return 0;

    SeasonLeaderboardEntry all[SEASON_MAX_CLUBS * SEASON_MAX_PLAYERS];
    int total = 0;
    for (int c = 0; c < season->num_clubs; c++) {
        for (int p = 0; p < SEASON_MAX_PLAYERS; p++) {
            const SeasonPlayerStat* st = &season->stats[c][p];
            int score = by_runners ? st->tuodut : (st->kunnarit + st->lyodyt);
            if (score <= 0 && st->matches <= 0) continue;
            SeasonLeaderboardEntry e = {c, p, st->kunnarit, st->lyodyt, st->tuodut, st->matches};
            all[total++] = e;
        }
    }

    for (int i = 1; i < total; i++) {
        SeasonLeaderboardEntry key = all[i];
        int j = i - 1;
        while (j >= 0) {
            const SeasonLeaderboardEntry* b = &all[j];
            int better = 0;
            if (by_runners) {
                if (key.tuodut != b->tuodut) {
                    better = key.tuodut > b->tuodut;
                } else {
                    int ka = key.kunnarit + key.lyodyt;
                    int kb = b->kunnarit + b->lyodyt;
                    if (ka != kb)
                        better = ka > kb;
                    else
                        better = (key.club_index != b->club_index) ? (key.club_index < b->club_index)
                                                                   : (key.player_index < b->player_index);
                }
            } else {
                int ka = key.kunnarit + key.lyodyt;
                int kb = b->kunnarit + b->lyodyt;
                if (ka != kb) {
                    better = ka > kb;
                } else if (key.kunnarit != b->kunnarit) {
                    better = key.kunnarit > b->kunnarit;
                } else if (key.tuodut != b->tuodut) {
                    better = key.tuodut > b->tuodut;
                } else {
                    better = (key.club_index != b->club_index) ? (key.club_index < b->club_index)
                                                               : (key.player_index < b->player_index);
                }
            }
            if (!better) break;
            all[j + 1] = all[j];
            j--;
        }
        all[j + 1] = key;
    }

    int count = (total < max_out) ? total : max_out;
    for (int i = 0; i < count; i++) {
        out[i] = all[i];
    }
    return count;
}

int season_get_top_batters(const Season* season, SeasonLeaderboardEntry* out, int max_out)
{
    return collect_leaderboard(season, 0, out, max_out);
}

int season_get_top_runners(const Season* season, SeasonLeaderboardEntry* out, int max_out)
{
    return collect_leaderboard(season, 1, out, max_out);
}

int season_best_player(const Season* season, int club)
{
    if (season == NULL || club < 0 || club >= season->num_clubs) return -1;
    const int roster = season->clubs[club].num_players;
    int best = -1;
    for (int p = 0; p < roster && p < SEASON_MAX_PLAYERS; p++) {
        const SeasonPlayerStat* s = &season->stats[club][p];
        if (best < 0) {
            best = p;
            continue;
        }
        const SeasonPlayerStat* b = &season->stats[club][best];
        const int points = s->kunnarit + s->lyodyt + s->tuodut;
        const int best_points = b->kunnarit + b->lyodyt + b->tuodut;
        if (points > best_points || (points == best_points && s->kunnarit > b->kunnarit)) best = p;
    }
    return best;
}

// =============================================================================
// Self-contained XML Persistence
// =============================================================================

static void write_record_numbers(FILE* fp, const char* name, const int* values, int count)
{
    fprintf(fp, " %s=\"", name);
    for (int i = 0; i < count; i++)
        fprintf(fp, "%s%d", i ? " " : "", values[i]);
    fputc('"', fp);
}

static int parse_record_numbers(const XmlNode* node, const char* name, int* values, int count)
{
    const char* text = xml_attr(node, name);
    if (text == NULL) return -1;
    for (int i = 0; i < count; i++) {
        char* end;
        errno = 0;
        const long value = strtol(text, &end, 10);
        if (end == text || errno == ERANGE || value < 0 || value > INT_MAX || *end != (i + 1 == count ? '\0' : ' ')) {
            return -1;
        }
        values[i] = (int)value;
        text = end + 1;
    }
    return 0;
}

static void write_match_xml(FILE* fp, const char* tag, int index, const SeasonMatch* m, int indent)
{
    fprintf(
        fp, "%*s<%s idx=\"%d\" a=\"%d\" b=\"%d\" played=\"%d\" w=\"%d\"", indent, "", tag, index, m->club_a, m->club_b,
        m->played, m->winner
    );
    if (!m->played) {
        fprintf(fp, " />\n");
        return;
    }
    const GameRecord* record = &m->record;
    fprintf(fp, " tied_runs=\"%d\">\n", record->earlier_tied_contest_runs);
    for (int i = 0; i < record->phase_count; i++) {
        const RecordPhase* phase = &record->phases[i];
        fprintf(
            fp, "%*s<phase period=\"%d\" first=\"%d\" side=\"%d\" halves=\"%d\"", indent + 2, "", phase->period,
            phase->first_inning, phase->first_batting_side, phase->half_innings
        );
        write_record_numbers(fp, "home", phase->batting_order[0], ROSTER_SIZE);
        write_record_numbers(fp, "away", phase->batting_order[1], ROSTER_SIZE);
        write_record_numbers(fp, "runs", phase->runs, phase->half_innings);
        fprintf(fp, " />\n");
    }
    for (int side = 0; side < 2; side++) {
        for (int slot = 0; slot < ROSTER_SIZE; slot++) {
            const PlayerLine* line = &record->lines[side][slot];
            if (line->kunnarit == 0 && line->lyodyt == 0 && line->tuodut == 0) continue;
            fprintf(
                fp, "%*s<line side=\"%d\" slot=\"%d\" k=\"%d\" l=\"%d\" t=\"%d\" />\n", indent + 2, "", side, slot,
                line->kunnarit, line->lyodyt, line->tuodut
            );
        }
    }
    fprintf(fp, "%*s</%s>\n", indent, "", tag);
}

// Leave room for every saved fixture's three player-line categories in a Season leaderboard total.
#define MAX_SAVED_ROUNDS (2 * SEASON_MAX_CLUBS)
#define MAX_SAVED_MATCH_VALUE                                                                                          \
    (INT_MAX / (3 * (MAX_SAVED_ROUNDS * SEASON_MAX_DAY_MATCHES + SEASON_MAX_PLAYOFF_SERIES * SEASON_MAX_SERIES_GAMES)))

static int parse_match_record(const XmlNode* node, GameRecord* record)
{
    record->earlier_tied_contest_runs = xml_attr_int(node, "tied_runs", -1);
    if (record->earlier_tied_contest_runs < 0) return -1;
    long long total_runs = record->earlier_tied_contest_runs;
    int last_period = -1;
    for (const XmlNode* pn = xml_find_child(node, "phase"); pn != NULL; pn = xml_next_sibling(pn, "phase")) {
        if (record->phase_count == GAME_RECORD_MAX_PHASES) return -1;
        RecordPhase* phase = &record->phases[record->phase_count++];
        phase->period = xml_attr_int(pn, "period", -1);
        phase->first_inning = xml_attr_int(pn, "first", -1);
        phase->first_batting_side = xml_attr_int(pn, "side", -1);
        phase->half_innings = xml_attr_int(pn, "halves", -1);
        if (phase->period <= last_period || phase->period == 3 || phase->first_inning < 0 ||
            phase->first_batting_side < 0 || phase->first_batting_side > 1 || phase->half_innings < 1 ||
            phase->half_innings > (phase->period < 2 ? GAME_RECORD_MAX_HALF_INNINGS : 2))
            return -1;
        last_period = phase->period;
        phase->complete = 1;
        if (parse_record_numbers(pn, "home", phase->batting_order[0], ROSTER_SIZE) != 0 ||
            parse_record_numbers(pn, "away", phase->batting_order[1], ROSTER_SIZE) != 0 ||
            parse_record_numbers(pn, "runs", phase->runs, phase->half_innings) != 0)
            return -1;
        for (int half = 0; half < phase->half_innings; half++)
            total_runs += phase->runs[half];
        if (total_runs > MAX_SAVED_MATCH_VALUE) return -1;
        for (int side = 0; side < 2; side++) {
            unsigned int seen = 0;
            for (int i = 0; i < ROSTER_SIZE; i++) {
                const int slot = phase->batting_order[side][i];
                if (slot >= ROSTER_SIZE || (seen & (1u << slot))) return -1;
                seen |= 1u << slot;
            }
        }
    }
    unsigned int seen[2] = {0, 0};
    for (const XmlNode* ln = xml_find_child(node, "line"); ln != NULL; ln = xml_next_sibling(ln, "line")) {
        const int side = xml_attr_int(ln, "side", -1), slot = xml_attr_int(ln, "slot", -1);
        if (side < 0 || side > 1 || slot < 0 || slot >= ROSTER_SIZE || (seen[side] & (1u << slot))) return -1;
        seen[side] |= 1u << slot;
        PlayerLine* line = &record->lines[side][slot];
        line->kunnarit = xml_attr_int(ln, "k", -1);
        line->lyodyt = xml_attr_int(ln, "l", -1);
        line->tuodut = xml_attr_int(ln, "t", -1);
        if (line->kunnarit < 0 || line->kunnarit > MAX_SAVED_MATCH_VALUE || line->lyodyt < 0 ||
            line->lyodyt > MAX_SAVED_MATCH_VALUE || line->tuodut < 0 || line->tuodut > MAX_SAVED_MATCH_VALUE)
            return -1;
    }
    return record->phase_count > 0 ? 0 : -1;
}

static int parse_match_xml(const XmlNode* node, int num_clubs, SeasonMatch* out)
{
    int a = xml_attr_int(node, "a", -1);
    int b = xml_attr_int(node, "b", -1);
    int played = xml_attr_int(node, "played", 0);
    int w = xml_attr_int(node, "w", -1);

    if (a < -1 || a >= num_clubs || b < -1 || b >= num_clubs) return -1;
    if (played != 0 && played != 1) return -1;
    if (played && (a < 0 || b < 0 || a == b || (w != 0 && w != 1))) return -1;

    init_empty_match(out, a, b);
    out->played = played;
    out->winner = w;
    return played ? parse_match_record(node, &out->record) : 0;
}

int season_save(const Season* season, const char* filename)
{
    if (!season || !filename || filename[0] == '\0') return -1;

    const int total_reg = season->num_regular_rounds * season->games_per_round;
    for (int i = 0; i < total_reg; i++)
        if (season->regular_matches[i].played && season->regular_matches[i].record.phase_count == 0) return -1;
    for (int i = 0; i < SEASON_MAX_PLAYOFF_SERIES; i++)
        for (int j = 0; j < season->series[i].num_games; j++)
            if (season->series[i].games[j].record.phase_count == 0) return -1;

    FILE* fp = fopen(filename, "w");
    if (!fp) return -1;

    fprintf(fp, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n");
    fprintf(fp, "<season version=\"%d\" game_version=\"%s\" id=\"", SEASON_SAVE_SCHEMA, PNB_VERSION);
    xml_write_escaped(fp, season->id);
    fprintf(
        fp,
        "\" draw_seed=\"%u\" updated_at=\"%lld\" regular_format=\"%d\" "
        "playoff_teams=\"%d\" "
        "wins_to_advance=\"%d\" innings=\"%d\" num_clubs=\"%d\" user_club=\"%d\" phase=\"%d\" current_round=\"%d\" "
        "num_regular_rounds=\"%d\" games_per_round=\"%d\" playoff_step=\"%d\" gold=\"%d\" silver=\"%d\" "
        "bronze=\"%d\">\n",
        season->draw_seed, season->updated_at, season->config.regular_format, season->config.playoff_teams,
        season->config.wins_to_advance, season->config.innings_per_period, season->num_clubs, season->user_club,
        (int)season->phase, season->current_round, season->num_regular_rounds, season->games_per_round,
        season->playoff_round_step, season->gold_club, season->silver_club, season->bronze_club
    );

    // 1. Snapshotted clubs (rosters and both kit palettes)
    fprintf(fp, "  <clubs>\n");
    for (int i = 0; i < season->num_clubs; i++) {
        if (team_data_write_xml(fp, &season->clubs[i], 4) != 0) {
            fclose(fp);
            return -1;
        }
    }
    fprintf(fp, "  </clubs>\n");

    // 2. Regular season schedule & results
    fprintf(fp, "  <regular_matches>\n");
    for (int i = 0; i < total_reg; i++) {
        write_match_xml(fp, "m", i, &season->regular_matches[i], 4);
    }
    fprintf(fp, "  </regular_matches>\n");

    // 3. Playoffs seeds & 8 series
    fprintf(
        fp, "  <playoffs s0=\"%d\" s1=\"%d\" s2=\"%d\" s3=\"%d\" s4=\"%d\" s5=\"%d\" s6=\"%d\" s7=\"%d\">\n",
        season->playoff_seeds[0], season->playoff_seeds[1], season->playoff_seeds[2], season->playoff_seeds[3],
        season->playoff_seeds[4], season->playoff_seeds[5], season->playoff_seeds[6], season->playoff_seeds[7]
    );
    for (int s = 0; s < SEASON_MAX_PLAYOFF_SERIES; s++) {
        const PlayoffSeries* ser = &season->series[s];
        fprintf(
            fp,
            "    <series idx=\"%d\" active=\"%d\" a=\"%d\" b=\"%d\" sa=\"%d\" sb=\"%d\" wn=\"%d\" wa=\"%d\" "
            "wb=\"%d\" wc=\"%d\" lc=\"%d\" ng=\"%d\">\n",
            s, ser->active, ser->club_a, ser->club_b, ser->seed_a, ser->seed_b, ser->wins_needed, ser->wins_a,
            ser->wins_b, ser->winner_club, ser->loser_club, ser->num_games
        );
        int ng = (ser->num_games <= SEASON_MAX_SERIES_GAMES) ? ser->num_games : SEASON_MAX_SERIES_GAMES;
        for (int g = 0; g < ng; g++) {
            write_match_xml(fp, "g", g, &ser->games[g], 6);
        }
        fprintf(fp, "    </series>\n");
    }
    fprintf(fp, "  </playoffs>\n");

    fprintf(fp, "</season>\n");

    int had_err = ferror(fp);
    if (fclose(fp) != 0 || had_err) return -1;
    return 0;
}

Season* season_load(const char* filename, SeasonLoadStatus* status)
{
    if (status != NULL) *status = SEASON_LOAD_INVALID;
    if (!filename || filename[0] == '\0') return NULL;
    FILE* probe = fopen(filename, "rb");
    if (!probe) {
        if (status != NULL && errno == ENOENT) *status = SEASON_LOAD_MISSING;
        return NULL;
    }
    fclose(probe);

    XmlNode* root = xml_parse_file(filename);
    if (!root) return NULL;
    if (strcmp(root->tag, "season") != 0) {
        xml_free(root);
        return NULL;
    }
    const int version = xml_attr_int(root, "version", 0);
    if (version != SEASON_SAVE_SCHEMA && version != SEASON_SCHEMA_V4 && version != SEASON_LEGACY_SCHEMA) {
        if (status != NULL && version > 0) *status = SEASON_LOAD_UNSUPPORTED;
        xml_free(root);
        return NULL;
    }

    int num_clubs = xml_attr_int(root, "num_clubs", 0);
    int user_club = xml_attr_int(root, "user_club", -1);
    int phase = xml_attr_int(root, "phase", -1);
    int format = xml_attr_int(root, "regular_format", -1);
    if (version == SEASON_LEGACY_SCHEMA) {
        format = !xml_attr_int(root, "has_regular", 1)       ? SEASON_REGULAR_NONE
                 : xml_attr_int(root, "rounds_mult", 1) == 2 ? SEASON_REGULAR_TWICE
                                                             : SEASON_REGULAR_ONCE;
    }
    int playoff_teams = xml_attr_int(root, "playoff_teams", 4);
    int wins_to_advance = xml_attr_int(root, "wins_to_advance", 2);
    int innings = xml_attr_int(root, "innings", 2);
    int current_round = xml_attr_int(root, "current_round", 0);
    int num_reg_rounds = xml_attr_int(root, "num_regular_rounds", 0);
    int games_per_round = xml_attr_int(root, "games_per_round", 0);
    int playoff_step = xml_attr_int(root, "playoff_step", 0);

    if (num_clubs < 2 || num_clubs > SEASON_MAX_CLUBS || user_club < 0 || user_club >= num_clubs || phase < 0 ||
        phase > (int)SEASON_PHASE_FINISHED || (playoff_teams != 2 && playoff_teams != 4 && playoff_teams != 8) ||
        wins_to_advance < 1 || wins_to_advance > 3 || innings < 1 || innings > 4 || playoff_step < 0 ||
        playoff_step > 2 || num_reg_rounds < 0 || num_reg_rounds > MAX_SAVED_ROUNDS || games_per_round < 0 ||
        games_per_round > SEASON_MAX_DAY_MATCHES || current_round < 0 || format < SEASON_REGULAR_NONE ||
        format > SEASON_REGULAR_SHORTENED ||
        (format == SEASON_REGULAR_SHORTENED && !season_regular_games_per_club(SEASON_REGULAR_SHORTENED, num_clubs)) ||
        (format != SEASON_REGULAR_NONE && current_round > num_reg_rounds)) {
        xml_free(root);
        return NULL;
    }

    const XmlNode* clubs_node = xml_find_child(root, "clubs");
    const XmlNode* reg_node = xml_find_child(root, "regular_matches");
    const XmlNode* po_node = xml_find_child(root, "playoffs");
    if (!clubs_node || !reg_node || !po_node) {
        xml_free(root);
        return NULL;
    }

    Season* season = (Season*)calloc(1, sizeof(Season));
    if (!season) {
        xml_free(root);
        return NULL;
    }

    season->config.regular_format = (SeasonRegularFormat)format;
    season->config.playoff_teams = playoff_teams;
    season->config.wins_to_advance = wins_to_advance;
    season->config.innings_per_period = innings;
    season->num_clubs = num_clubs;
    season->user_club = user_club;
    season->phase = (SeasonPhase)phase;
    season->current_round = current_round;
    season->num_regular_rounds = num_reg_rounds;
    season->games_per_round = games_per_round;
    season->playoff_round_step = playoff_step;
    const char* id_text = xml_attr(root, "id");
    if (version == SEASON_SAVE_SCHEMA) {
        if (!platform_record_id_is_valid(id_text)) {
            season_destroy(season);
            xml_free(root);
            return NULL;
        }
        const char* seed_text = xml_attr(root, "draw_seed");
        unsigned int draw_seed = 0u;
        if (seed_text != NULL && seed_text[0] != '\0') {
            char* seed_end = NULL;
            errno = 0;
            unsigned long sv = strtoul(seed_text, &seed_end, 10);
            if (sv == 0 || sv > UINT_MAX || errno == ERANGE || seed_end == NULL || *seed_end != '\0' ||
                seed_text[0] < '0' || seed_text[0] > '9') {
                season_destroy(season);
                xml_free(root);
                return NULL;
            }
            draw_seed = (unsigned int)sv;
        }
        set_season_identity(season, id_text, draw_seed);
        const char* upd_text = xml_attr(root, "updated_at");
        if (upd_text != NULL && upd_text[0] != '\0') {
            season->updated_at = strtoll(upd_text, NULL, 10);
        }
        if (season->updated_at <= 0) season->updated_at = platform_file_mtime(filename);
    } else {
        char* id_end = NULL;
        errno = 0;
        const unsigned long id = id_text != NULL ? strtoul(id_text, &id_end, 10) : 0;
        if (!id || id > UINT_MAX || errno == ERANGE || id_end == NULL || *id_end != '\0' || id_text[0] < '0' ||
            id_text[0] > '9') {
            season_destroy(season);
            xml_free(root);
            return NULL;
        }
        char legacy_id[SEASON_ID_MAX];
        snprintf(legacy_id, sizeof(legacy_id), "%u", (unsigned int)id);
        set_season_identity(season, legacy_id, (unsigned int)id);
        season->updated_at = platform_file_mtime(filename);
    }
    season->gold_club = xml_attr_int(root, "gold", -1);
    season->silver_club = xml_attr_int(root, "silver", -1);
    season->bronze_club = xml_attr_int(root, "bronze", -1);

    season->clubs = (TeamData*)calloc((size_t)num_clubs, sizeof(TeamData));
    if (!season->clubs) {
        season_destroy(season);
        xml_free(root);
        return NULL;
    }

    int loaded_clubs = 0;
    for (const XmlNode* tn = xml_find_child(clubs_node, "team"); tn != NULL; tn = xml_next_sibling(tn, "team")) {
        if (loaded_clubs >= num_clubs || team_data_parse_xml_node(tn, 0, &season->clubs[loaded_clubs]) != 0) {
            season_destroy(season);
            xml_free(root);
            return NULL;
        }
        loaded_clubs++;
    }
    if (loaded_clubs != num_clubs) {
        season_destroy(season);
        xml_free(root);
        return NULL;
    }

    int total_reg = num_reg_rounds * games_per_round;
    const XmlNode* mn = xml_find_child(reg_node, "m");
    if (total_reg > 0) {
        season->regular_matches = (SeasonMatch*)calloc((size_t)total_reg, sizeof(SeasonMatch));
        if (!season->regular_matches) {
            season_destroy(season);
            xml_free(root);
            return NULL;
        }
        for (int i = 0; i < total_reg; i++, mn = xml_next_sibling(mn, "m")) {
            if (mn == NULL || xml_attr_int(mn, "idx", -1) != i ||
                parse_match_xml(mn, num_clubs, &season->regular_matches[i]) != 0) {
                season_destroy(season);
                xml_free(root);
                return NULL;
            }
        }
    }
    if (mn != NULL) {
        season_destroy(season);
        xml_free(root);
        return NULL;
    }

    setup_playoff_structure(season);
    season->playoff_round_step = playoff_step;
    const char* seed_attrs[8] = {"s0", "s1", "s2", "s3", "s4", "s5", "s6", "s7"};
    for (int i = 0; i < 8; i++) {
        int s = xml_attr_int(po_node, seed_attrs[i], -1);
        if (s < -1 || s >= num_clubs) {
            season_destroy(season);
            xml_free(root);
            return NULL;
        }
        season->playoff_seeds[i] = s;
    }

    const XmlNode* sn = xml_find_child(po_node, "series");
    for (int idx = 0; idx < SEASON_MAX_PLAYOFF_SERIES; idx++, sn = xml_next_sibling(sn, "series")) {
        if (sn == NULL || xml_attr_int(sn, "idx", -1) != idx) {
            season_destroy(season);
            xml_free(root);
            return NULL;
        }
        PlayoffSeries* ser = &season->series[idx];
        ser->active = xml_attr_int(sn, "active", 0) ? 1 : 0;
        ser->club_a = xml_attr_int(sn, "a", -1);
        ser->club_b = xml_attr_int(sn, "b", -1);
        ser->seed_a = xml_attr_int(sn, "sa", 0);
        ser->seed_b = xml_attr_int(sn, "sb", 0);
        ser->wins_needed = xml_attr_int(sn, "wn", 1);
        ser->wins_a = xml_attr_int(sn, "wa", 0);
        ser->wins_b = xml_attr_int(sn, "wb", 0);
        ser->winner_club = xml_attr_int(sn, "wc", -1);
        ser->loser_club = xml_attr_int(sn, "lc", -1);
        ser->num_games = xml_attr_int(sn, "ng", 0);

        if (ser->club_a < -1 || ser->club_a >= num_clubs || ser->club_b < -1 || ser->club_b >= num_clubs ||
            ser->winner_club < -1 || ser->winner_club >= num_clubs || ser->loser_club < -1 ||
            ser->loser_club >= num_clubs || ser->wins_needed < 1 || ser->wins_needed > 3 || ser->num_games < 0 ||
            ser->num_games > SEASON_MAX_SERIES_GAMES) {
            season_destroy(season);
            xml_free(root);
            return NULL;
        }

        const XmlNode* gn = xml_find_child(sn, "g");
        for (int gidx = 0; gidx < ser->num_games; gidx++, gn = xml_next_sibling(gn, "g")) {
            if (gn == NULL || xml_attr_int(gn, "idx", -1) != gidx ||
                parse_match_xml(gn, num_clubs, &ser->games[gidx]) != 0 || !ser->games[gidx].played) {
                season_destroy(season);
                xml_free(root);
                return NULL;
            }
        }
        if (gn != NULL) {
            season_destroy(season);
            xml_free(root);
            return NULL;
        }
    }
    if (sn != NULL) {
        season_destroy(season);
        xml_free(root);
        return NULL;
    }

    for (int i = 0; i < total_reg; i++) {
        const SeasonMatch* m = &season->regular_matches[i];
        if (m->played) accumulate_player_stats(season, m->club_a, m->club_b, &m->record);
    }
    for (int i = 0; i < SEASON_MAX_PLAYOFF_SERIES; i++) {
        const PlayoffSeries* ser = &season->series[i];
        for (int j = 0; j < ser->num_games; j++) {
            const SeasonMatch* m = &ser->games[j];
            accumulate_player_stats(season, m->club_a, m->club_b, &m->record);
        }
    }

    if (status != NULL) *status = SEASON_LOAD_OK;
    xml_free(root);
    return season;
}

void season_team_stat_averages(const TeamData* team, float* out_avg_speed, float* out_avg_power)
{
    float avg_speed = 0.0f;
    float avg_power = 0.0f;
    if (team != NULL && team->players != NULL && team->num_players > 0) {
        int speed_sum = 0;
        int power_sum = 0;
        for (int i = 0; i < team->num_players; i++) {
            speed_sum += team->players[i].speed;
            power_sum += team->players[i].power;
        }
        avg_speed = (float)speed_sum / (float)team->num_players;
        avg_power = (float)power_sum / (float)team->num_players;
    }
    if (out_avg_speed != NULL) *out_avg_speed = avg_speed;
    if (out_avg_power != NULL) *out_avg_power = avg_power;
}

static float season_team_win_probability(const TeamData* team_a, const TeamData* team_b)
{
    if (team_a == NULL || team_b == NULL || team_a->players == NULL || team_b->players == NULL ||
        team_a->num_players <= 0 || team_b->num_players <= 0) {
        return 0.5f;
    }

    float speed_a = 0.0f, power_a = 0.0f;
    float speed_b = 0.0f, power_b = 0.0f;
    season_team_stat_averages(team_a, &speed_a, &power_a);
    season_team_stat_averages(team_b, &speed_b, &power_b);

    double diff = (double)((speed_a + power_a) - (speed_b + power_b)) * 12.0;
    double prob = 1.0 / (1.0 + exp(-0.15 * diff));
    if (prob < 0.05) prob = 0.05;
    if (prob > 0.95) prob = 0.95;
    return (float)prob;
}
