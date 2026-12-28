#include "test_helpers.h"
#include "all_unit.h"
#include "fill_player_data.h"
#include "hall_of_fame.h"
#include "rng.h"
#include "season.h"
#include "session.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void load_default_catalog(TeamCatalog* state)
{
    memset(state, 0, sizeof(*state));
    int rc = fill_player_data(state, "data/teams.xml");
    if (rc != 0) {
        fprintf(stderr, "Failed to load data/teams.xml in test_season_logic.c\n");
        exit(1);
    }
}

static SeasonMatchResult make_reg_result(int p0_a, int p0_b, int p1_a, int p1_b)
{
    SeasonMatchResult r;
    memset(&r, 0, sizeof(r));
    r.p0_runs[0] = p0_a;
    r.p0_runs[1] = p0_b;
    r.p1_runs[0] = p1_a;
    r.p1_runs[1] = p1_b;
    int pa = (p0_a > p0_b ? 1 : 0) + (p1_a > p1_b ? 1 : 0);
    int pb = (p0_b > p0_a ? 1 : 0) + (p1_b > p1_a ? 1 : 0);
    r.decided_in = SEASON_DECIDED_REGULATION;
    r.winner = (pa > pb) ? 0 : 1;
    return r;
}

static SeasonMatchResult make_super_result(int p0_a, int p0_b, int p1_a, int p1_b, int sup_a, int sup_b)
{
    SeasonMatchResult r;
    memset(&r, 0, sizeof(r));
    r.p0_runs[0] = p0_a;
    r.p0_runs[1] = p0_b;
    r.p1_runs[0] = p1_a;
    r.p1_runs[1] = p1_b;
    r.super_runs[0] = sup_a;
    r.super_runs[1] = sup_b;
    r.decided_in = SEASON_DECIDED_SUPER;
    r.winner = (sup_a > sup_b) ? 0 : 1;
    return r;
}

static void record_result(GameRecord* record, const SeasonMatchResult* result)
{
    test_record_completed_score(record, 0, result->p0_runs[0], result->p0_runs[1]);
    test_record_completed_score(record, 1, result->p1_runs[0], result->p1_runs[1]);
    if (result->decided_in != SEASON_DECIDED_REGULATION)
        test_record_completed_score(record, 2, result->super_runs[0], result->super_runs[1]);
}

static void play_result(Season* season, const SeasonScheduledSlot* slot, const SeasonMatchResult* result)
{
    GameRecord record = {0};
    record_result(&record, result);
    season_record_match(season, slot, result->winner, &record);
}
int test_season_presets_and_schedule_even_and_odd(void)
{
    TeamCatalog state;
    load_default_catalog(&state);
    ASSERT_EQ(12, state.count, "default catalog has 12 curated clubs");

    SeasonConfig once = season_config_for_preset(SEASON_PRESET_SHORT, 5);
    ASSERT_EQ(SEASON_REGULAR_ONCE, once.regular_format, "Short plays everyone when too few teams enter");
    ASSERT_EQ(4, once.playoff_teams, "Short has four playoff clubs from five");
    ASSERT_EQ(1, once.wins_to_advance, "one win advances in Short");
    ASSERT_EQ(1, once.innings_per_period, "Short has one inning pair per period");

    SeasonConfig long_config = season_config_for_preset(SEASON_PRESET_LONG, 12);
    ASSERT_EQ(SEASON_REGULAR_TWICE, long_config.regular_format, "Long plays each opponent home and away");
    ASSERT_EQ(8, long_config.playoff_teams, "Long has eight playoff clubs from twelve");
    ASSERT_EQ(3, long_config.wins_to_advance, "three wins advance in Long");
    ASSERT_EQ(4, long_config.innings_per_period, "Long has four inning pairs per period");

    // Borrow catalog entries for fields larger than the default league. The draw uses slot identities.
    TeamData clubs[SEASON_MAX_CLUBS];
    for (int i = 0; i < SEASON_MAX_CLUBS; i++)
        clubs[i] = state.teams[i % state.count];
    unsigned int seed = 101;
    for (int n = 2; n <= SEASON_MAX_CLUBS; n++) {
        const int rounds = n - 1 + n % 2;
        for (int legs = 1; legs <= 2; legs++) {
            Season* s = season_create(legs == 1 ? &once : &long_config, clubs, n, NULL, 0, n - 1, &seed);
            ASSERT_NOT_NULL(s, "regular season created");
            ASSERT_EQ(n, s->num_clubs, "whole field snapshotted");
            ASSERT_EQ(n - 1, s->user_club, "draw preserves the selected club");
            ASSERT_EQ(rounds * legs, s->num_regular_rounds, "one full rotation per leg");
            ASSERT_EQ((n + 1) / 2, s->games_per_round, "one slot per pair including the bye");
            int pairs[SEASON_MAX_CLUBS][SEASON_MAX_CLUBS] = {0};
            int home[SEASON_MAX_CLUBS] = {0};
            for (int r = 0; r < rounds; r++) {
                int used[SEASON_MAX_CLUBS] = {0};
                int byes = 0;
                for (int g = 0; g < s->games_per_round; g++) {
                    const SeasonMatch* m = &s->regular_matches[r * s->games_per_round + g];
                    int a = m->club_a, b = m->club_b;
                    if (legs == 2) {
                        const SeasonMatch* back = m + rounds * s->games_per_round;
                        ASSERT_EQ(b, back->club_a, "the visitor hosts the return fixture");
                        ASSERT_EQ(a, back->club_b, "the host travels for the return fixture");
                    }
                    if (a == -1 && b == -1) {
                        byes++;
                        continue;
                    }
                    ASSERT(a >= 0 && a < n && b >= 0 && b < n && a != b, "two distinct clubs");
                    ASSERT(!used[a] && !used[b], "a club plays at most once per round");
                    used[a] = used[b] = 1;
                    pairs[a][b]++;
                    home[a]++;
                }
                ASSERT_EQ(n % 2, byes, "one bye per odd round, none otherwise");
            }
            for (int a = 0; a < n; a++) {
                for (int b = a + 1; b < n; b++) {
                    ASSERT_EQ(1, pairs[a][b] + pairs[b][a], "each pair meets once per leg");
                }
                int away = n - 1 - home[a];
                ASSERT(abs(home[a] - away) <= 1, "every club has balanced home and away dates in each leg");
            }
            season_destroy(s);
        }
    }
    clean_player_data(&state);
    return TEST_PASSED;
}

int test_shortened_season_has_balanced_fixtures_and_saves_them(void)
{
    TeamCatalog catalog;
    load_default_catalog(&catalog);
    const int games_by_field[] = {2, 2, 3, 4, 4, 4, 5};
    for (int n = 6; n <= 12; n++) {
        unsigned int seed = 193;
        const int games = games_by_field[n - 6];
        SeasonConfig config = season_config_for_preset(SEASON_PRESET_SHORT, n);
        Season* season = season_create(&config, catalog.teams, n, NULL, 0, n - 1, &seed);
        ASSERT_NOT_NULL(season, "create a shortened season");
        ASSERT_EQ(SEASON_REGULAR_SHORTENED, season->config.regular_format, "Short selects the shortened schedule");
        int pairs[12][12] = {{0}};
        int home[12] = {0}, away[12] = {0};
        for (int round = 0; round < season->num_regular_rounds; round++) {
            int seen[12] = {0};
            int fixtures = 0;
            for (int g = 0; g < season->games_per_round; g++) {
                const SeasonMatch* m = &season->regular_matches[round * season->games_per_round + g];
                const int a = m->club_a, b = m->club_b;
                if (a == -1 && b == -1) continue;
                ASSERT(a >= 0 && a < n && b >= 0 && b < n && a != b, "two different clubs enter a fixture");
                ASSERT(!seen[a] && !seen[b], "no club is double-booked");
                ASSERT(!pairs[a][b] && !pairs[b][a], "no club plays the same opponent twice");
                seen[a] = seen[b] = pairs[a][b] = 1;
                home[a]++;
                away[b]++;
                fixtures++;
            }
            ASSERT(fixtures > 0, "no empty matchday");
        }
        for (int club = 0; club < n; club++) {
            ASSERT_EQ(games, home[club] + away[club], "every club plays the advertised number of matches");
            ASSERT(abs(home[club] - away[club]) <= 1, "home and away differ by at most one");
        }
        if (n == 12) {
            const char* path = "/tmp/pnb-test-shortened-season.xml";
            season_finish_day(season, NULL, &seed);
            ASSERT_EQ(0, season_save(season, path), "save after a shortened matchday");
            SeasonLoadStatus status;
            Season* loaded = season_load(path, &status);
            remove(path);
            ASSERT_EQ(SEASON_LOAD_OK, status, "shortened season reloads");
            ASSERT_NOT_NULL(loaded, "the saved season is playable");
            ASSERT_EQ(SEASON_REGULAR_SHORTENED, loaded->config.regular_format, "save keeps the format");
            ASSERT_EQ(season->current_round, loaded->current_round, "save keeps the current matchday");
            ASSERT_EQ(season->num_regular_rounds, loaded->num_regular_rounds, "save keeps the full fixture calendar");
            ASSERT_EQ(season->games_per_round, loaded->games_per_round, "save keeps the matchday slots");
            for (int i = 0; i < season->num_regular_rounds * season->games_per_round; i++) {
                const SeasonMatch* m = &season->regular_matches[i];
                const SeasonMatch* copy = &loaded->regular_matches[i];
                ASSERT_EQ(m->club_a, copy->club_a, "save keeps the home club");
                ASSERT_EQ(m->club_b, copy->club_b, "save keeps the away club");
                ASSERT_EQ(m->played, copy->played, "save keeps played fixtures");
                ASSERT_EQ(m->winner, copy->winner, "save keeps match winners");
            }
            while (loaded->phase == SEASON_PHASE_REGULAR)
                season_finish_day(loaded, NULL, &seed);
            ASSERT_EQ(SEASON_PHASE_PLAYOFFS, loaded->phase, "the shortened calendar feeds the playoffs");
            season_destroy(loaded);
        }
        season_destroy(season);
    }
    clean_player_data(&catalog);
    return TEST_PASSED;
}

int test_season_schema_three_keeps_its_fixtures_and_results(void)
{
    SeasonLoadStatus status;
    Season* season = season_load("tests/unit/season_v3.xml", &status);
    ASSERT_EQ(SEASON_LOAD_OK, status, "schema 3 is still supported");
    ASSERT_NOT_NULL(season, "load the schema 3 fixture");
    ASSERT_EQ(SEASON_REGULAR_TWICE, season->config.regular_format, "migrate the old return leg");
    ASSERT_EQ(1, season->current_round, "keep progress");
    SeasonStandingRow rows[2];
    season_compute_standings(season, rows);
    ASSERT_EQ(1, rows[0].club_index, "the saved winner leads");
    ASSERT_EQ(3, rows[0].points, "the played fixture still counts");
    SeasonScheduledSlot next;
    ASSERT(season_find_user_match_today(season, &next), "the next fixture remains playable");
    ASSERT_EQ(0, next.club_a, "retain the scheduled return host");
    ASSERT_EQ(1, next.club_b, "retain the scheduled visitor");
    season_destroy(season);
    return TEST_PASSED;
}

int test_shortened_season_uses_no_head_to_head_for_an_incomplete_tied_group(void)
{
    Season season = {
        .config = {.regular_format = SEASON_REGULAR_SHORTENED},
        .num_clubs = 6,
        .num_regular_rounds = 2,
        .games_per_round = 2,
        .draw_rank = {1, 2, 0, 3, 4, 5},
    };
    // Clubs 0, 1 and 2 have matching totals. Club 1 played both rivals, but clubs 0 and 2 never met.
    SeasonMatch fixtures[] = {
        {.club_a = 0, .club_b = 1, .played = 1, .winner = 0},
        {.club_a = 2, .club_b = 4, .played = 1, .winner = 0},
        {.club_a = 1, .club_b = 2, .played = 1, .winner = 0},
        {.club_a = 3, .club_b = 0, .played = 1, .winner = 0},
    };
    const SeasonMatchResult win = make_reg_result(1, 0, 1, 0);
    for (int i = 0; i < 4; i++)
        record_result(&fixtures[i].record, &win);
    season.regular_matches = fixtures;
    SeasonStandingRow rows[6];
    season_compute_standings(&season, rows);
    ASSERT_EQ(2, rows[1].club_index, "the draw ranks club 2 first among the tied clubs");
    ASSERT_EQ(0, rows[2].club_index, "a partial head-to-head win does not move club 0 ahead");
    ASSERT_EQ(1, rows[3].club_index, "the whole tied group uses the same tiebreaker");
    return TEST_PASSED;
}

int test_season_draw_breaks_complete_ties(void)
{
    TeamCatalog state;
    load_default_catalog(&state);
    SeasonConfig cfg = season_config_for_preset(SEASON_PRESET_SHORT, 3);
    SeasonStandingRow first[3];
    int varied = 0;
    for (int draw = 0; draw < 4; draw++) {
        unsigned int seed = draw == 0 ? 101u : 100u + draw;
        Season* s = season_create(&cfg, state.teams, 3, NULL, 0, draw % 3, &seed);
        ASSERT_NOT_NULL(s, "three-club season created");
        SeasonStandingRow opening[3], final[3];
        season_compute_standings(s, opening);
        for (int i = 0; i < 3; i++) {
            if (draw == 0) first[i] = opening[i];
            if (draw == 1) ASSERT_EQ(first[i].club_index, opening[i].club_index, "same seed, even for another club");
            if (first[i].club_index != opening[i].club_index) varied = 1;
        }
        // Rock-paper-scissors: each club beats one rival and loses to the other by the same score.
        for (int day = 0; day < 3; day++) {
            SeasonScheduledSlot slot;
            ASSERT_EQ(1, season_get_todays_matches(s, &slot, 1), "one match today");
            SeasonMatchResult win =
                (slot.club_a + 1) % 3 == slot.club_b ? make_reg_result(1, 0, 1, 0) : make_reg_result(0, 1, 0, 1);
            play_result(s, &slot, &win);
            season_finish_day(s, NULL, &seed);
        }
        season_compute_standings(s, final);
        for (int i = 0; i < 3; i++) {
            ASSERT_EQ(opening[i].club_index, final[i].club_index, "a circular tie returns to the opening draw");
            if (i < 2) ASSERT_EQ(final[i].club_index, s->playoff_seeds[i], "playoffs use the same draw");
        }
        season_destroy(s);
    }
    ASSERT(varied, "different seeds vary the opening table");
    clean_player_data(&state);
    return TEST_PASSED;
}

int test_season_superpesis_points_and_all_six_tiebreakers(void)
{
    TeamCatalog state;
    load_default_catalog(&state);

    SeasonConfig cfg;
    cfg.regular_format = SEASON_REGULAR_ONCE;
    cfg.playoff_teams = 2;
    cfg.wins_to_advance = 1;
    cfg.innings_per_period = 2;
    int clubs4[4] = {0, 1, 2, 3};
    unsigned int seed = 7;

    // Scenario A: Points (P), 3-point wins (3p), and Head-to-Head (H2H).
    // Club 3: 6 pts (2x 3p) -> #1
    // Club 2: 6 pts (1x 3p, 1x 2p, 1x 1p) -> #2 (loses 3p tie-breaker to Club 3)
    // Club 1: 3 pts (0x 3p, 1x 2p, 1x 1p), identical J & E to Club 0, won H2H 2-1s -> #3
    // Club 0: 3 pts (0x 3p, 1x 2p, 1x 1p), identical J & E to Club 1, lost H2H 1-2s -> #4
    Season* s = season_create(&cfg, state.teams, state.count, clubs4, 4, 0, &seed);
    ASSERT_NOT_NULL(s, "4-club season created");

    int total = s->num_regular_rounds * s->games_per_round;
    for (int i = 0; i < total; i++) {
        SeasonScheduledSlot slot;
        memset(&slot, 0, sizeof(slot));
        slot.is_playoff = 0;
        slot.index = i;
        slot.club_a = s->regular_matches[i].club_a;
        slot.club_b = s->regular_matches[i].club_b;
        int lo = (slot.club_a < slot.club_b) ? slot.club_a : slot.club_b;
        int hi = (slot.club_a < slot.club_b) ? slot.club_b : slot.club_a;
        int swapped = (slot.club_a != lo);
        SeasonMatchResult r;
        if (lo == 0 && hi == 1) {
            // Club 1 wins H2H over Club 0 (2-1s).
            r = swapped ? make_super_result(1, 3, 3, 1, 1, 0) : make_super_result(3, 1, 1, 3, 0, 1);
        } else if (lo == 0 && hi == 2) {
            // Club 0 beats Club 2 (2-1s) so Club 0 still has 3 pts (1x 2p, 1x 1p)
            r = swapped ? make_super_result(1, 3, 3, 1, 0, 1) : make_super_result(3, 1, 1, 3, 1, 0);
        } else if (lo == 0 && hi == 3) {
            r = swapped ? make_reg_result(3, 1, 3, 1) : make_reg_result(1, 3, 1, 3);
        } else if (lo == 1 && hi == 2) {
            // Club 2 beats Club 1 (2-1s) so Club 2 has 6 pts (1x 3p, 1x 2p, 1x 1p) and Club 1 has 3 pts (1x 2p, 1x 1p)
            r = swapped ? make_super_result(1, 3, 3, 1, 1, 0) : make_super_result(3, 1, 1, 3, 0, 1);
        } else if (lo == 1 && hi == 3) {
            r = swapped ? make_reg_result(3, 1, 3, 1) : make_reg_result(1, 3, 1, 3);
        } else {
            r = swapped ? make_reg_result(1, 3, 1, 3) : make_reg_result(3, 1, 3, 1);
        }
        play_result(s, &slot, &r);
    }

    SeasonStandingRow rows[4];
    season_compute_standings(s, rows);
    ASSERT_EQ(3, rows[0].club_index, "#1 is Club 3 (6 pts, 2x 3p)");
    ASSERT_EQ(6, rows[0].points, "Club 3 has 6 pts");
    ASSERT_EQ(2, rows[0].wins_3p, "Club 3 has 2 three-point wins");
    ASSERT_EQ(2, rows[1].club_index, "#2 is Club 2 (6 pts, 1x 3p — loses 3p tie-breaker)");
    ASSERT_EQ(6, rows[1].points, "Club 2 has 6 pts");
    ASSERT_EQ(1, rows[1].wins_3p, "Club 2 has 1 three-point win");
    ASSERT_EQ(1, rows[2].club_index, "#3 is Club 1 (3 pts, identical J & E to Club 0, wins H2H!)");
    ASSERT_EQ(0, rows[3].club_index, "#4 is Club 0 (3 pts, loses H2H to Club 1)");
    season_destroy(s);

    // Scenario B: Period difference (+2 from 2-0 vs +1 from 1-0 when P & 3p tied).
    s = season_create(&cfg, state.teams, state.count, clubs4, 4, 0, &seed);
    SeasonScheduledSlot m0 = {0, 0, s->regular_matches[0].club_a, s->regular_matches[0].club_b, 0, 0, 0, 0, 0};
    SeasonScheduledSlot m1 = {0, 1, s->regular_matches[1].club_a, s->regular_matches[1].club_b, 0, 0, 0, 0, 0};
    SeasonMatchResult r0 = make_reg_result(8, 2, 7, 1);
    SeasonMatchResult r1 = make_reg_result(2, 2, 5, 4);
    play_result(s, &m0, &r0);
    play_result(s, &m1, &r1);

    season_compute_standings(s, rows);
    ASSERT_EQ(m0.club_a, rows[0].club_index, "2-0 winner beats 1-0 winner on period diff (+2 vs +1)");
    ASSERT_EQ(m1.club_a, rows[1].club_index, "1-0 winner ranks #2");
    season_destroy(s);

    // Scenario C: Regulation run diff and runs scored (+E): 12-8 (diff +4, scored 12) vs 6-2 (diff +4, scored 6).
    s = season_create(&cfg, state.teams, state.count, clubs4, 4, 0, &seed);
    m0 = (SeasonScheduledSlot){0, 0, s->regular_matches[0].club_a, s->regular_matches[0].club_b, 0, 0, 0, 0, 0};
    m1 = (SeasonScheduledSlot){0, 1, s->regular_matches[1].club_a, s->regular_matches[1].club_b, 0, 0, 0, 0, 0};
    r0 = make_reg_result(3, 1, 3, 1); // 6-2, diff +4, scored 6
    r1 = make_reg_result(6, 4, 6, 4); // 12-8, diff +4, scored 12
    play_result(s, &m0, &r0);
    play_result(s, &m1, &r1);

    season_compute_standings(s, rows);
    ASSERT_EQ(m1.club_a, rows[0].club_index, "12-8 beats 6-2 on runs scored when P, 3p, J, and run diff tie");
    ASSERT_EQ(m0.club_a, rows[1].club_index, "6-2 ranks #2");
    season_destroy(s);

    clean_player_data(&state);
    return TEST_PASSED;
}

int test_season_semifinal_reseeding_and_medals(void)
{
    TeamCatalog state;
    load_default_catalog(&state);

    SeasonConfig cfg;
    cfg.regular_format = SEASON_REGULAR_ONCE;
    cfg.playoff_teams = 8;
    cfg.wins_to_advance = 1;
    cfg.innings_per_period = 2;
    int clubs8[8] = {0, 1, 2, 3, 4, 5, 6, 7};
    unsigned int seed = 42;
    Season* s = season_create(&cfg, state.teams, state.count, clubs8, 8, 0, &seed);
    ASSERT_NOT_NULL(s, "8-club season created");

    // Force exact regular season order 0 > 1 > 2 > 3 > 4 > 5 > 6 > 7 (lower club index always wins 2-0).
    int total = s->num_regular_rounds * s->games_per_round;
    for (int i = 0; i < total; i++) {
        SeasonScheduledSlot slot = {0, i, s->regular_matches[i].club_a, s->regular_matches[i].club_b, 0, 0, 0, 0, 0};
        SeasonMatchResult r = (slot.club_a < slot.club_b) ? make_reg_result(4, 1, 4, 1) : make_reg_result(1, 4, 1, 4);
        play_result(s, &slot, &r);
    }
    // Advance regular rounds until playoffs start.
    int guard = 0;
    while (s->phase == SEASON_PHASE_REGULAR && guard++ < 20) {
        season_finish_day(s, NULL, &seed);
    }
    ASSERT_EQ(SEASON_PHASE_PLAYOFFS, (int)s->phase, "advanced to playoffs after regular season");

    // Verify QF pairings: 0v7, 1v6, 2v5, 3v4.
    ASSERT_EQ(0, s->series[SEASON_SERIES_QF0].club_a, "QF1 seed #1 = club 0");
    ASSERT_EQ(7, s->series[SEASON_SERIES_QF0].club_b, "QF1 seed #8 = club 7");
    ASSERT_EQ(1, s->series[SEASON_SERIES_QF1].club_a, "QF2 seed #2 = club 1");
    ASSERT_EQ(6, s->series[SEASON_SERIES_QF1].club_b, "QF2 seed #7 = club 6");

    // Upset! Seed #8 (club 7) beats #1 (club 0). Favorites #2 (1), #3 (2), #4 (3) win.
    SeasonMatchResult b_wins = make_reg_result(1, 4, 1, 4);
    SeasonMatchResult a_wins = make_reg_result(4, 1, 4, 1);
    SeasonScheduledSlot qf0 = {1, SEASON_SERIES_QF0, 0, 7, 1, 8, 0, 0, 1};
    SeasonScheduledSlot qf1 = {1, SEASON_SERIES_QF1, 1, 6, 2, 7, 0, 0, 1};
    SeasonScheduledSlot qf2 = {1, SEASON_SERIES_QF2, 2, 5, 3, 6, 0, 0, 1};
    SeasonScheduledSlot qf3 = {1, SEASON_SERIES_QF3, 3, 4, 4, 5, 0, 0, 1};
    play_result(s, &qf0, &b_wins);
    play_result(s, &qf1, &a_wins);
    play_result(s, &qf2, &a_wins);
    play_result(s, &qf3, &a_wins);
    season_finish_day(s, NULL, &seed);

    // Authentic Superpesis re-seeding: remaining seeds are #2 (1), #3 (2), #4 (3), #8 (7).
    // Semifinal 1 MUST be #2 vs #8 (club 1 vs club 7), Semifinal 2 MUST be #3 vs #4 (club 2 vs club 3)!
    ASSERT_EQ(1, s->series[SEASON_SERIES_SF0].club_a, "SF1 re-seeded highest remaining (#2 = club 1)");
    ASSERT_EQ(7, s->series[SEASON_SERIES_SF0].club_b, "SF1 re-seeded lowest remaining (#8 = club 7)");
    ASSERT_EQ(2, s->series[SEASON_SERIES_SF1].club_a, "SF2 re-seeded #3 = club 2");
    ASSERT_EQ(3, s->series[SEASON_SERIES_SF1].club_b, "SF2 re-seeded #4 = club 3");

    // Finish Semifinals: club 7 upsets club 1 too, club 2 beats club 3.
    SeasonScheduledSlot sf0 = {1, SEASON_SERIES_SF0, 1, 7, 2, 8, 0, 0, 1};
    SeasonScheduledSlot sf1 = {1, SEASON_SERIES_SF1, 2, 3, 3, 4, 0, 0, 1};
    play_result(s, &sf0, &b_wins);
    play_result(s, &sf1, &a_wins);
    season_finish_day(s, NULL, &seed);

    // Bronze match = SF losers (club 1 vs club 3), Final = SF winners (#3 club 2 vs #8 club 7).
    ASSERT_EQ(1, s->series[SEASON_SERIES_BRONZE].club_a, "Bronze club_a is higher seed loser (club 1)");
    ASSERT_EQ(3, s->series[SEASON_SERIES_BRONZE].club_b, "Bronze club_b is lower seed loser (club 3)");
    ASSERT_EQ(2, s->series[SEASON_SERIES_FINAL].club_a, "Final club_a is higher seed winner (#3 = club 2)");
    ASSERT_EQ(7, s->series[SEASON_SERIES_FINAL].club_b, "Final club_b is lower seed winner (#8 = club 7)");

    // Finish Bronze (club 3 wins) and Final (club 7 wins Gold!).
    SeasonScheduledSlot br = {1, SEASON_SERIES_BRONZE, 1, 3, 2, 4, 0, 0, 1};
    SeasonScheduledSlot fn = {1, SEASON_SERIES_FINAL, 2, 7, 3, 8, 0, 0, 1};
    play_result(s, &br, &b_wins);
    play_result(s, &fn, &b_wins);
    season_finish_day(s, NULL, &seed);

    ASSERT_EQ(1, season_is_finished(s), "season finished after Final + Bronze");
    ASSERT_EQ(7, s->gold_club, "Gold medalist = club 7 (Cinderella #8!)");
    ASSERT_EQ(2, s->silver_club, "Silver medalist = club 2");
    ASSERT_EQ(3, s->bronze_club, "Bronze medalist = club 3");

    season_destroy(s);
    clean_player_data(&state);
    return TEST_PASSED;
}

// A playoff series plays one game a day. On the user's days that game is theirs: finishing the day simulates the other
// series, never theirs again, so the user plays every game of their own series, game after game, to its end.
int test_season_user_plays_every_game_of_their_series(void)
{
    TeamCatalog state;
    load_default_catalog(&state);

    SeasonConfig cfg;
    cfg.regular_format = SEASON_REGULAR_NONE;
    cfg.playoff_teams = 4;
    cfg.wins_to_advance = 3; // Best of 5
    cfg.innings_per_period = 2;
    int picked[4] = {0, 8, 9, 10};
    unsigned int seed = 7;
    Season* s = season_create(&cfg, state.teams, state.count, picked, 4, 0, &seed);
    ASSERT_NOT_NULL(s, "4-club Playoffs-only Bo5 season created");

    int user_games = 0;
    for (int day = 0; day < 40 && !season_is_finished(s); day++) {
        SeasonScheduledSlot slot;
        if (!season_find_user_match_today(s, &slot)) {
            season_finish_day(s, NULL, &seed);
            continue;
        }
        const PlayoffSeries* series = &s->series[slot.index];
        const int games_before = series->num_games;
        const int user_is_a = (slot.club_a == s->user_club);
        SeasonMatchResult won =
            make_reg_result(user_is_a ? 1 : 3, user_is_a ? 3 : 1, user_is_a ? 1 : 3, user_is_a ? 3 : 1);
        play_result(s, &slot, &won);
        user_games++;
        season_finish_day(s, &slot, &seed);
        ASSERT_EQ(games_before + 1, series->num_games, "the user's game is the only game of their series that day");
    }
    ASSERT_EQ(1, season_is_finished(s), "the season finishes");
    ASSERT_EQ(4, user_games, "a user losing every game plays all three games of the semifinal, then the bronze match");

    season_destroy(s);
    clean_player_data(&state);
    return TEST_PASSED;
}

int test_season_playoffs_only_and_best_of_three(void)
{
    TeamCatalog state;
    load_default_catalog(&state);

    SeasonConfig cfg;
    cfg.regular_format = SEASON_REGULAR_NONE;
    cfg.playoff_teams = 4;
    cfg.wins_to_advance = 2; // Best of 3
    cfg.innings_per_period = 2;
    int picked[4] = {0, 8, 9, 10};
    unsigned int seed = 99;

    Season* s = season_create(&cfg, state.teams, state.count, picked, 4, 1, &seed);
    ASSERT_NOT_NULL(s, "4-club Playoffs-only Bo3 season created");
    ASSERT_EQ(SEASON_PHASE_PLAYOFFS, (int)s->phase, "Playoffs-only starts directly in playoffs");
    ASSERT_EQ(1, s->series[SEASON_SERIES_SF0].active, "SF0 active");
    ASSERT_EQ(1, s->series[SEASON_SERIES_SF1].active, "SF1 active");
    ASSERT_EQ(0, s->series[SEASON_SERIES_QF0].active, "QFs inactive for 4-club playoffs");

    // SF 0: 1-0, 1-1, 2-1 -> club A advances only on 2nd win.
    SeasonMatchResult a_wins = make_reg_result(3, 1, 3, 1);
    SeasonScheduledSlot sf0;
    ASSERT_EQ(1, season_get_todays_matches(s, &sf0, 1), "opening fixture");
    const int host = sf0.club_a, visitor = sf0.club_b;
    play_result(s, &sf0, &a_wins);
    ASSERT_EQ(-1, s->series[SEASON_SERIES_SF0].winner_club, "Bo3: no winner at 1-0");
    ASSERT_EQ(1, season_get_todays_matches(s, &sf0, 1), "return fixture");
    ASSERT_EQ(visitor, sf0.club_a, "the visitor now hosts");
    ASSERT_EQ(host, sf0.club_b, "the first host is away");
    ASSERT_EQ(1, sf0.wins_b, "the win follows the club, not the home slot");
    play_result(s, &sf0, &a_wins);
    ASSERT_EQ(-1, s->series[SEASON_SERIES_SF0].winner_club, "Bo3: no winner at 1-1");
    ASSERT_EQ(1, season_get_todays_matches(s, &sf0, 1), "deciding fixture");
    ASSERT_EQ(host, sf0.club_a, "the first host hosts the decider");
    play_result(s, &sf0, &a_wins);
    ASSERT_EQ(sf0.club_a, s->series[SEASON_SERIES_SF0].winner_club, "Bo3: club A wins series 2-1");

    // Simulate remaining days to completion.
    int guard = 0;
    while (!season_is_finished(s) && guard++ < 40) {
        season_finish_day(s, NULL, &seed);
    }
    ASSERT_EQ(1, season_is_finished(s), "Playoffs-only Bo3 finishes cleanly");
    ASSERT(s->gold_club >= 0 && s->silver_club >= 0 && s->bronze_club >= 0, "all 3 medals awarded");
    ASSERT(
        s->gold_club != s->silver_club && s->silver_club != s->bronze_club && s->gold_club != s->bronze_club,
        "Gold, Silver, Bronze are 3 distinct clubs"
    );

    season_destroy(s);
    clean_player_data(&state);
    return TEST_PASSED;
}

int test_season_reports_do_not_reuse_the_next_draw(void)
{
    TeamCatalog state;
    load_default_catalog(&state);
    SeasonConfig cfg = season_config_for_preset(SEASON_PRESET_SHORT, 2);
    int matches = 0, differences = 0;
    for (unsigned int i = 0; i < 1024; i++) {
        unsigned int seed = i;
        Season* s = season_create(&cfg, state.teams, 2, NULL, 0, 0, &seed);
        ASSERT_NOT_NULL(s, "two-club season created");
        season_finish_day(s, NULL, &seed);
        const SeasonMatch* game = &s->regular_matches[0];
        const SeasonMatchResult scores = season_match_result(game);
        // No runs before the contest means no player credits. A raw seed copy would always
        // make the report's opening batter predict the next draw from the app.
        if (scores.p0_runs[0] + scores.p0_runs[1] + scores.p1_runs[0] + scores.p1_runs[1] + scores.super_runs[0] +
                scores.super_runs[1] ==
            0) {
            matches++;
            differences += game->record.phases[0].first_batting_side != seeded_rand(&seed, 2);
        }
        season_destroy(s);
    }
    ASSERT(matches >= 10, "sampled enough scoreless games");
    ASSERT(differences > 0 && differences < matches, "the report cannot predict the next draw");
    clean_player_data(&state);
    return TEST_PASSED;
}

// The matches the user does not play score at the game's own measured rates (season.h): a period's runs are the
// innings' worth, at every period length the setup offers, and a super inning is one inning.
int test_season_matches_score_at_the_games_measured_rates(void)
{
    TeamCatalog state;
    load_default_catalog(&state);
    static const int lengths[3] = {1, 2, 4};
    for (int l = 0; l < 3; l++) {
        SeasonConfig cfg = season_config_for_preset(SEASON_PRESET_LONG, state.count);
        cfg.innings_per_period = lengths[l];
        unsigned int seed = 2026u + (unsigned)l;
        long period_runs = 0, team_periods = 0, super_runs = 0, super_teams = 0;
        for (int season = 0; season < 4; season++) {
            Season* s = season_create(&cfg, state.teams, state.count, NULL, 0, 8, &seed);
            ASSERT_NOT_NULL(s, "season created");
            for (int days = 0; !season_is_finished(s) && days < 200; days++) {
                season_finish_day(s, NULL, &seed);
            }
            const int total = s->num_regular_rounds * s->games_per_round;
            for (int i = 0; i < total; i++) {
                const SeasonMatch* m = &s->regular_matches[i];
                const SeasonMatchResult scores = season_match_result(m);
                period_runs += scores.p0_runs[0] + scores.p0_runs[1] + scores.p1_runs[0] + scores.p1_runs[1];
                team_periods += 4;
                if (scores.decided_in != SEASON_DECIDED_REGULATION) {
                    super_runs += scores.super_runs[0] + scores.super_runs[1];
                    super_teams += 2;
                }
            }
            season_destroy(s);
        }
        const float measured = (float)period_runs / (float)team_periods;
        const float expected = SEASON_RUNS_PER_TEAM_INNING * (float)lengths[l];
        ASSERT(fabsf(measured - expected) <= 0.12f * expected, "a period scores its innings' worth at the game's rate");
        const float super = (float)super_runs / (float)super_teams;
        ASSERT(
            fabsf(super - SEASON_RUNS_PER_TEAM_INNING) <= 0.25f * SEASON_RUNS_PER_TEAM_INNING,
            "a super inning scores one inning's worth"
        );
    }
    clean_player_data(&state);
    return TEST_PASSED;
}

int test_season_full_12_club_simulation_and_leaderboards(void)
{
    TeamCatalog state;
    load_default_catalog(&state);

    SeasonConfig cfg = season_config_for_preset(SEASON_PRESET_LONG, state.count);
    unsigned int seed = 2026;
    Season* s = season_create(&cfg, state.teams, state.count, NULL, 0, 8, &seed);
    ASSERT_NOT_NULL(s, "12-club Superpesis season created");

    int days = 0;
    while (!season_is_finished(s) && days < 200) {
        season_finish_day(s, NULL, &seed);
        days++;
    }

    ASSERT_EQ(1, season_is_finished(s), "12-club Superpesis season simulated to completion");
    ASSERT(days < 200, "completed well within bounded day budget");
    int total = s->num_regular_rounds * s->games_per_round;
    for (int i = 0; i < total; i++) {
        ASSERT_EQ(1, s->regular_matches[i].played, "every regular season match played");
    }

    // Verify standings sum to 22 games played per club.
    SeasonStandingRow rows[12];
    season_compute_standings(s, rows);
    for (int i = 0; i < 12; i++) {
        ASSERT_EQ(22, rows[i].played, "every club played 22 regular season matches");
        ASSERT_EQ(
            rows[i].wins_3p * 3 + rows[i].wins_2p * 2 + rows[i].losses_1p, rows[i].points,
            "3-2-1-0 points arithmetic exact"
        );
    }

    // Verify lyödyt & tuodut leaderboards are populated and sorted descending.
    SeasonLeaderboardEntry rbi[20];
    int n_rbi = season_get_top_batters(s, rbi, 20);
    ASSERT_EQ(20, n_rbi, "top-20 RBI leaders returned");
    ASSERT(rbi[0].kunnarit + rbi[0].lyodyt > 0, "top RBI leader has non-zero runs batted in");
    for (int i = 1; i < n_rbi; i++) {
        int prev = rbi[i - 1].kunnarit + rbi[i - 1].lyodyt;
        int cur = rbi[i].kunnarit + rbi[i].lyodyt;
        ASSERT(prev >= cur, "RBI leaderboard sorted descending");
    }

    SeasonLeaderboardEntry runs[20];
    int n_runs = season_get_top_runners(s, runs, 20);
    ASSERT_EQ(20, n_runs, "top-20 runs scored leaders returned");
    ASSERT(runs[0].tuodut > 0, "top runner has non-zero runs scored");
    for (int i = 1; i < n_runs; i++) {
        ASSERT(runs[i - 1].tuodut >= runs[i].tuodut, "runs scored leaderboard sorted descending");
    }

    ASSERT(s->gold_club >= 0 && s->silver_club >= 0 && s->bronze_club >= 0, "all medals awarded");

    season_destroy(s);
    clean_player_data(&state);
    return TEST_PASSED;
}

int test_season_match_result_all_outcomes(void)
{
    SeasonMatch c;

    // 1. Regulation 2-0 (team 0 wins both periods, final_period = 1)
    memset(&c, 0, sizeof(c));
    c.winner = 0;
    test_record_completed_score(&c.record, 0, 5, 2);
    test_record_completed_score(&c.record, 1, 3, 1);
    SeasonMatchResult r = season_match_result(&c);
    ASSERT_EQ(0, r.winner, "2-0 winner is 0");
    ASSERT_EQ(5, r.p0_runs[0], "2-0 p0_runs[0]");
    ASSERT_EQ(1, r.p1_runs[1], "2-0 p1_runs[1]");
    ASSERT_EQ(SEASON_DECIDED_REGULATION, (int)r.decided_in, "2-0 decided in regulation");

    // 2. Super inning 2-1s (team 1 wins super inning, final_period = 2)
    memset(&c, 0, sizeof(c));
    c.winner = 1;
    test_record_completed_score(&c.record, 0, 4, 2);
    test_record_completed_score(&c.record, 1, 1, 3);
    test_record_completed_score(&c.record, 2, 0, 2);
    r = season_match_result(&c);
    ASSERT_EQ(1, r.winner, "2-1s winner is 1");
    ASSERT_EQ(2, r.super_runs[1], "2-1s super_runs[1]");
    ASSERT_EQ(SEASON_DECIDED_SUPER, (int)r.decided_in, "2-1s decided in super inning");

    // 3. Home-run contest 2-1k (final period = 4)
    memset(&c, 0, sizeof(c));
    c.winner = 0;
    test_record_completed_score(&c.record, 0, 2, 2);
    test_record_completed_score(&c.record, 1, 1, 1);
    test_record_completed_score(&c.record, 2, 1, 1);
    test_record_completed_score(&c.record, 4, 3, 2);
    r = season_match_result(&c);
    ASSERT_EQ(0, r.winner, "2-1k winner is home");
    ASSERT_EQ(3, r.contest_runs[0], "home contest score");
    ASSERT_EQ(2, r.contest_runs[1], "away contest score");
    ASSERT_EQ(SEASON_DECIDED_CONTEST, (int)r.decided_in, "decided in contest");

    return TEST_PASSED;
}

// A finished season enters the Hall of Fame once, however often its ceremony opens: its champions, its final and its
// runners-up, and the squad's best player by the tehotilasto (K+L+T). Titles are counted by catalog id, the oldest
// row makes way past the Hall's size, and the file keeps every name intact.
int test_hall_of_fame_records_each_season_once_and_round_trips(void)
{
    TeamCatalog state;
    load_default_catalog(&state);
    const int copy = team_catalog_add_clone(&state, 0);
    ASSERT(copy >= 0, "copy a club for the final");

    SeasonConfig cfg;
    cfg.regular_format = SEASON_REGULAR_NONE;
    cfg.playoff_teams = 2;
    cfg.wins_to_advance = 1;
    cfg.innings_per_period = 2;
    int picked[2] = {copy, 8};
    unsigned int seed = 21;
    Season* s = season_create(&cfg, state.teams, state.count, picked, 2, 0, &seed);
    ASSERT_NOT_NULL(s, "a two-club final");
    ASSERT(s->id[0] != '\0', "a season has an identity");

    HallOfFameEntry e = {0};
    ASSERT_EQ(0, hall_of_fame_entry_from_season(s, &e), "a season under way has no champions to record");

    SeasonScheduledSlot slot;
    ASSERT_EQ(1, season_find_user_match_today(s, &slot), "the user's final");
    const int us = (slot.club_a == s->user_club) ? 0 : 1; // the user's side wins
    SeasonMatchResult won = (us == 0) ? make_reg_result(4, 1, 3, 2) : make_reg_result(1, 4, 2, 3);
    GameRecord record = {0};
    record_result(&record, &won);
    RecordPhase* deciding = &record.phases[1];
    deciding->batting_order[us][0] = PLAYERS_IN_TEAM;
    deciding->batting_order[us][PLAYERS_IN_TEAM] = 0;
    deciding->first_batting_side = us;
    // Keep the same totals with the champions fielding the last half.
    deciding->runs[0] = won.p1_runs[us];
    deciding->runs[1] = won.p1_runs[1 - us];
    record.lines[us][5] = (PlayerLine){.kunnarit = 2, .lyodyt = 1, .tuodut = 3}; // slot 5: 2 + 1 + 3 = 6 points
    record.lines[us][2] = (PlayerLine){.lyodyt = 4, .tuodut = 2}; // slot 2: 0 + 4 + 2 = 6 points, but fewer kunnarit
    season_record_match(s, &slot, won.winner, &record);
    season_finish_day(s, &slot, &seed);
    ASSERT_EQ(1, season_is_finished(s), "the final finished the season");
    ASSERT_EQ(5, season_best_player(s, s->gold_club), "level on points, more kunnarit is the better player");

    const char* season_path = "/tmp/pnb_test_deciding_final.xml";
    ASSERT_EQ(0, season_save(s, season_path), "the deciding match is saved");
    Season* restored = season_load(season_path, NULL);
    remove(season_path);
    ASSERT_NOT_NULL(restored, "the finished Season loads");
    const SeasonMatch* final = &restored->series[SEASON_SERIES_FINAL].games[0];
    const SeasonMatchResult scores = season_match_result(final);
    ASSERT_EQ(won.p1_runs[us], scores.p1_runs[us], "the deciding period score comes from the saved report");
    ASSERT_EQ(RECORD_ROLE_JOKER, game_record_final_role(&final->record, us, 0), "the reordered joker stays a joker");
    ASSERT_EQ(
        RECORD_ROLE_FIELDING, game_record_final_role(&final->record, us, PLAYERS_IN_TEAM),
        "the former joker finished at a fielding post"
    );
    ASSERT_EQ(RECORD_ROLE_BATTING, game_record_final_role(&final->record, 1 - us, 0), "the other side batted last");
    ASSERT_EQ(5, season_best_player(restored, restored->gold_club), "the leaderboard is rebuilt from the match");
    season_destroy(restored);

    ASSERT_EQ(1, hall_of_fame_entry_from_season(s, &e), "the champions entry is built from the finished season");
    ASSERT(strcmp(e.club_name, s->clubs[s->gold_club].name) == 0, "the champions' name");
    ASSERT(strcmp(e.runner_up_name, s->clubs[s->silver_club].name) == 0, "the runners-up's name");
    ASSERT_EQ(1, e.final_wins, "the final, the champions' games first");
    ASSERT_EQ(0, e.final_losses, "a one-game final");
    ASSERT_EQ(1, e.user_club, "the user's club won it");
    ASSERT(strcmp(e.best_player, s->clubs[s->gold_club].players[5].name) == 0, "the best player's name");
    ASSERT_EQ(2, e.best_kunnarit, "his kunnarit");
    ASSERT_EQ(1, e.best_lyodyt, "his other runs batted in");
    ASSERT_EQ(3, e.best_tuodut, "his runs brought home");

    // Another season, the same club: a second title. A name that needs escaping survives the per-title file.
    HallOfFameEntry second = e;
    snprintf(second.season_id, sizeof(second.season_id), "s_second_title");
    second.crowned_at = e.crowned_at + 10;
    snprintf(second.club_name, sizeof(second.club_name), "%s", "Ä & \"Ö\" <yhtiö>");

    // Per-title directory store (`profile/champions/<season-id>.xml`): oldest-first ordering + idempotent save.
    const char* champs_dir = "/tmp/pnb_test_champions_dir";
    char f1[256], f2[256];
    snprintf(f1, sizeof(f1), "%s/%s.xml", champs_dir, e.season_id);
    snprintf(f2, sizeof(f2), "%s/%s.xml", champs_dir, second.season_id);
    remove(f1);
    remove(f2);
    ASSERT_EQ(WRITE_COMPLETE, hall_of_fame_save_entry_to_dir(&second, champs_dir), "save second title first");
    ASSERT_EQ(WRITE_COMPLETE, hall_of_fame_save_entry_to_dir(&e, champs_dir), "save earlier title");
    ASSERT_EQ(
        WRITE_COMPLETE, hall_of_fame_save_entry_to_dir(&e, champs_dir), "saving the same season overwrites cleanly"
    );
    HallOfFame dir_hall;
    ASSERT_EQ(0, hall_of_fame_load_dir(&dir_hall, champs_dir), "load per-title directory");
    ASSERT_EQ(2, dir_hall.count, "both titles loaded once");
    ASSERT_STR_EQ(e.season_id, dir_hall.entries[0].season_id, "sorted oldest-first by crowned_at");
    ASSERT_STR_EQ(second.season_id, dir_hall.entries[1].season_id, "newer title is second");
    ASSERT_STR_EQ("Ä & \"Ö\" <yhtiö>", dir_hall.entries[1].club_name, "an escaped name intact");
    remove(f1);
    remove(f2);

    // Legacy single-file Hall reader (`hall_of_fame.xml`) for migration.
    const char* path = "/tmp/pnb_test_hall_of_fame.xml";
    FILE* leg = fopen(path, "w");
    ASSERT_NOT_NULL(leg, "open legacy hall_of_fame.xml");
    fprintf(
        leg,
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        "<hall_of_fame version=\"1\">\n"
        "  <champions season=\"%s\" crowned_at=\"%lld\" club_id=\"%s\" club=\"%s\" runner_up=\"%s\" won=\"1\" "
        "lost=\"0\" user=\"1\" best=\"%s\" k=\"2\" l=\"1\" t=\"3\" />\n"
        "</hall_of_fame>\n",
        e.season_id, e.crowned_at, e.club_id, e.club_name, e.runner_up_name, e.best_player
    );
    fclose(leg);
    HallOfFame loaded;
    ASSERT_EQ(0, hall_of_fame_load(&loaded, path), "legacy Hall reads back");
    ASSERT_EQ(1, loaded.count, "legacy row loaded");
    ASSERT_STR_EQ(e.season_id, loaded.entries[0].season_id, "legacy season_id intact");
    remove(path);
    ASSERT_EQ(0, hall_of_fame_load(&loaded, path), "a missing file is an empty Hall");
    ASSERT_EQ(0, loaded.count, "with nobody in it");

    ASSERT_EQ(0, team_catalog_remove_at(&state, copy), "delete the champions from the live catalog");
    ASSERT_EQ(copy, team_catalog_add_clone(&state, 0), "copy the same club again into the empty slot");
    ASSERT(strcmp(state.teams[copy].id, e.club_id) != 0, "a new copy gets a fresh identity");
    ASSERT_STR_EQ(e.club_id, s->clubs[s->gold_club].id, "the Season still holds the old copy's identity");

    season_destroy(s);
    clean_player_data(&state);
    return TEST_PASSED;
}

int test_season_v5_random_id_and_clone_copy(void)
{
    TeamCatalog state;
    load_default_catalog(&state);
    SeasonConfig cfg = season_config_for_preset(SEASON_PRESET_SHORT, 4);
    unsigned int seed = 55u;
    Season* s = season_create(&cfg, state.teams, 4, NULL, 0, 0, &seed);
    ASSERT_NOT_NULL(s, "season created");
    ASSERT_EQ('s', s->id[0], "new season id starts with 's'");
    ASSERT_EQ(33, (int)strlen(s->id), "128-bit hex season id has 33 chars");
    ASSERT(s->draw_seed != 0u, "draw_seed is non-zero");
    ASSERT(s->updated_at > 0, "updated_at populated");

    season_finish_day(s, NULL, &seed);

    Season* copy = season_clone_copy(s);
    ASSERT_NOT_NULL(copy, "season_clone_copy succeeds");
    ASSERT(strcmp(s->id, copy->id) != 0, "copy receives a fresh distinct 128-bit identity");
    ASSERT_EQ(s->current_round, copy->current_round, "copy preserves current_round");
    ASSERT_EQ(s->num_clubs, copy->num_clubs, "copy preserves num_clubs");
    ASSERT_EQ(s->draw_seed, copy->draw_seed, "copy preserves draw_seed");

    const char* path = "/tmp/pnb_test_season_v5_copy.xml";
    ASSERT_EQ(0, season_save(copy, path), "v5 copy saves");
    Season* loaded = season_load(path, NULL);
    remove(path);
    ASSERT_NOT_NULL(loaded, "v5 copy loads");
    ASSERT_STR_EQ(copy->id, loaded->id, "v5 string id roundtrips");
    ASSERT_EQ(copy->draw_seed, loaded->draw_seed, "v5 draw_seed roundtrips");
    ASSERT_EQ(copy->updated_at, loaded->updated_at, "v5 updated_at roundtrips");

    // A save that fails is remembered until one succeeds, so the Hub can say so whoever saved.
    char home[PATH_MAX];
    snprintf(home, sizeof(home), "%s", getenv("HOME") ? getenv("HOME") : "");
    setenv("HOME", "/dev/null", 1);
    ASSERT_EQ(WRITE_FAILED, (int)season_autosave(copy), "a home that cannot be written fails the save");
    ASSERT_EQ(WRITE_FAILED, (int)season_save_status(copy), "and the season remembers it");
    setenv("HOME", "/tmp/pnb_test_season_home", 1);
    ASSERT_EQ(WRITE_COMPLETE, (int)season_autosave(copy), "the next save succeeds");
    ASSERT_EQ(WRITE_COMPLETE, (int)season_save_status(copy), "and that is what it remembers");
    char record[PATH_MAX];
    ASSERT_EQ(0, season_record_path(record, sizeof(record), copy->id), "its record's path");
    ASSERT_EQ(0, remove(record), "its record is where its id says");
    setenv("HOME", home, 1);

    season_destroy(loaded);
    season_destroy(copy);
    season_destroy(s);
    clean_player_data(&state);
    return TEST_PASSED;
}

// Every kind of season lists its days by one rule: today's list is the matches to play, each keeps its place once
// played, and by the end every match of the season stands on one day, whether a regular round or a playoff game.
int test_season_days_hold_every_match_of_every_kind_of_season(void)
{
    TeamCatalog cat = {0};
    ASSERT_EQ(0, fill_player_data(&cat, "data/teams.xml"), "load shipped clubs");
    const SeasonConfig kinds[] = {
        {.regular_format = SEASON_REGULAR_SHORTENED, .playoff_teams = 8, .wins_to_advance = 2, .innings_per_period = 2},
        {.regular_format = SEASON_REGULAR_ONCE, .playoff_teams = 2, .wins_to_advance = 1, .innings_per_period = 2},
        {.regular_format = SEASON_REGULAR_NONE, .playoff_teams = 8, .wins_to_advance = 3, .innings_per_period = 2},
        {.regular_format = SEASON_REGULAR_NONE, .playoff_teams = 4, .wins_to_advance = 1, .innings_per_period = 2},
    };
    for (int k = 0; k < 4; k++) {
        unsigned int seed = 7u + (unsigned int)k;
        Season* s = season_create(&kinds[k], cat.teams, cat.count, NULL, 0, 0, &seed);
        ASSERT_NOT_NULL(s, "season created");
        int days_played = 0;
        int matches_played = 0;
        while (!season_is_finished(s)) {
            ASSERT_EQ(days_played, season_today(s), "today follows the last day played");
            ASSERT_EQ(
                days_played + 1 > s->num_regular_rounds ? days_played + 1 : s->num_regular_rounds, season_day_count(s),
                "the regular rounds are all known, a playoff day once it is reached"
            );
            SeasonScheduledSlot slots[SEASON_MAX_DAY_MATCHES];
            const int to_play = season_get_todays_matches(s, slots, SEASON_MAX_DAY_MATCHES);
            const SeasonDay before = season_day(s, days_played);
            ASSERT_EQ(to_play, before.count, "today lists every match to play");
            for (int i = 0; i < before.count; i++) {
                int listed = 0;
                for (int j = 0; j < to_play; j++)
                    listed +=
                        slots[j].club_a == before.matches[i].club_a && slots[j].club_b == before.matches[i].club_b;
                ASSERT_EQ(1, listed, "with its home and its away club");
                ASSERT(before.matches[i].result == NULL, "and no result yet");
            }
            season_finish_day(s, NULL, &seed);
            const SeasonDay after = season_day(s, days_played);
            ASSERT_EQ(before.count, after.count, "a day played keeps its matches");
            ASSERT_EQ(before.playoff_step, after.playoff_step, "and its stage");
            ASSERT_EQ(before.number, after.number, "and its number");
            for (int i = 0; i < after.count; i++) {
                ASSERT_EQ(before.matches[i].club_a, after.matches[i].club_a, "the home club stays");
                ASSERT_EQ(before.matches[i].club_b, after.matches[i].club_b, "the away club stays");
                ASSERT(after.matches[i].result != NULL && after.matches[i].result->played, "and has its result");
            }
            matches_played += after.count;
            days_played++;
        }
        ASSERT_EQ(days_played, season_day_count(s), "no day is left over");
        ASSERT_EQ(days_played - 1, season_today(s), "a finished season rests on its last day");
        int total = 0;
        for (int g = 0; g < s->num_regular_rounds * s->games_per_round; g++)
            total += s->regular_matches[g].played;
        for (int i = 0; i < SEASON_MAX_PLAYOFF_SERIES; i++)
            total += s->series[i].num_games;
        ASSERT_EQ(total, matches_played, "every match of the season stands on one day");
        ASSERT_EQ(0, season_day(s, days_played).count, "there is no day after the last");
        season_destroy(s);
    }
    clean_player_data(&cat);
    return TEST_PASSED;
}
