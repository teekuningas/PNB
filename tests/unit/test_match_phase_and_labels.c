#include "test_helpers.h"
#include "match_labels.h"
#include "match_phase.h"

#include <string.h>

// §8: the scoreboard's period numbering (0, 1, 2, 4+) decoded into what a player calls it, with the
// inning counted within its own period, as on a real pesäpallo scoreboard.
int test_match_phase_decodes_periods_super_inning_and_contest_rounds(void)
{
    // Two innings per period: four half-innings each.
    MatchPhase p = match_phase_of(0, 0, 4);
    ASSERT_EQ(MATCH_PHASE_FIRST_PERIOD, p.kind, "period 0 is the first period");
    ASSERT_EQ(1, p.inning, "first half-inning is inning 1");
    ASSERT_EQ(0, p.contest_round, "no contest round outside the contest");
    ASSERT_EQ(1, match_phase_of(0, 1, 4).inning, "bottom of inning 1 is still inning 1");
    ASSERT_EQ(2, match_phase_of(0, 3, 4).inning, "fourth half-inning is inning 2");

    p = match_phase_of(1, 4, 4);
    ASSERT_EQ(MATCH_PHASE_SECOND_PERIOD, p.kind, "period 1 is the second period");
    ASSERT_EQ(1, p.inning, "the second period counts its innings from 1 again");
    ASSERT_EQ(2, match_phase_of(1, 7, 4).inning, "last half-inning of the second period is its inning 2");
    ASSERT_EQ(2, match_phase_of(1, 9, 4).inning, "an inning past the period end clamps to its last inning");

    p = match_phase_of(2, 8, 4);
    ASSERT_EQ(MATCH_PHASE_SUPER_INNING, p.kind, "period 2 is the super inning");
    ASSERT_EQ(1, p.inning, "the super inning is a single inning");

    p = match_phase_of(4, 10, 4);
    ASSERT_EQ(MATCH_PHASE_HOMERUN_CONTEST, p.kind, "period 4 is the home-run contest");
    ASSERT_EQ(1, p.contest_round, "period 4 is its first round");
    ASSERT_EQ(0, p.inning, "the contest counts pairs, not innings");
    ASSERT_EQ(3, match_phase_of(6, 14, 4).contest_round, "period 6 is the contest's third round");

    // Four innings per period, eight half-innings: the second period starts at half-inning 8.
    ASSERT_EQ(4, match_phase_of(0, 7, 8).inning, "first period ends on its inning 4");
    ASSERT_EQ(1, match_phase_of(1, 8, 8).inning, "second period opens on its inning 1");
    return TEST_PASSED;
}

int test_match_phase_names_in_both_languages(void)
{
    ASSERT_STR_EQ("1. jakso", match_phase_name(MATCH_PHASE_FIRST_PERIOD, LANG_FI), "FI first period");
    ASSERT_STR_EQ("2. jakso", match_phase_name(MATCH_PHASE_SECOND_PERIOD, LANG_FI), "FI second period");
    ASSERT_STR_EQ("Supervuoropari", match_phase_name(MATCH_PHASE_SUPER_INNING, LANG_FI), "FI super inning");
    ASSERT_STR_EQ("Kotiutuskilpailu", match_phase_name(MATCH_PHASE_HOMERUN_CONTEST, LANG_FI), "FI contest");
    ASSERT_STR_EQ("First period", match_phase_name(MATCH_PHASE_FIRST_PERIOD, LANG_EN), "EN first period");
    ASSERT_STR_EQ("Home-run contest", match_phase_name(MATCH_PHASE_HOMERUN_CONTEST, LANG_EN), "EN contest");
    return TEST_PASSED;
}

int test_team_label_names_the_club_and_numbers_only_a_mirror_match(void)
{
    TeamData data[2] = {
        {.id = "t1", .name = "Vankkurit", .num_players = 0, .players = NULL},
        {.id = "t2", .name = "Huti", .num_players = 0, .players = NULL},
    };
    char buf[96];

    MatchTeams normal = {data, 2, {0, 1}};
    format_team_label(&normal, 0, LANG_FI, buf, sizeof(buf));
    ASSERT_STR_EQ("Vankkurit", buf, "a normal match names team 1 by its club alone");
    format_team_label(&normal, 1, LANG_EN, buf, sizeof(buf));
    ASSERT_STR_EQ("Huti", buf, "a normal match names team 2 by its club alone");

    MatchTeams mirror = {data, 2, {1, 1}};
    format_team_label(&mirror, 0, LANG_FI, buf, sizeof(buf));
    ASSERT_STR_EQ("Huti (Joukkue 1)", buf, "FI mirror match numbers team 1");
    format_team_label(&mirror, 1, LANG_EN, buf, sizeof(buf));
    ASSERT_STR_EQ("Huti (Team 2)", buf, "EN mirror match numbers team 2");

    MatchTeams unknown = {data, 2, {-1, 5}};
    format_team_label(&unknown, 0, LANG_FI, buf, sizeof(buf));
    ASSERT_STR_EQ("Joukkue 1", buf, "an unknown team 1 falls back to its slot");
    format_team_label(&unknown, 1, LANG_EN, buf, sizeof(buf));
    ASSERT_STR_EQ("Team 2", buf, "an out-of-range team 2 falls back to its slot");
    format_team_label(NULL, 1, LANG_EN, buf, sizeof(buf));
    ASSERT_STR_EQ("Team 2", buf, "no roster at all falls back to the slot");
    return TEST_PASSED;
}
