#include "test_helpers.h"
#include "all_unit.h"
#include "fill_player_data.h"
#include "kit_atlas.h"
#include "platform.h"
#include "season.h"
#include "session.h"
#include "tiny_xml.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

int test_tiny_xml_parses_elements_attrs_entities_and_comments(void)
{
    const char* doc = "\xEF\xBB\xBF"
                      "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                      "<!-- leading comment -->\n"
                      "<root id=\"r1\" count='42'>\n"
                      "  <!-- nested comment -->\n"
                      "  <item name=\"A &amp; B &lt;3&gt;\">  Peltom\xC3\xA4ki &quot;J&quot; &#33; &#x21;  </item>\n"
                      "  <empty flag=\"-7\" />\n"
                      "  <empty flag=\"12\"/>\n"
                      "</root>\n";

    XmlNode* root = xml_parse_string(doc);
    ASSERT_NOT_NULL(root, "valid XML document parses cleanly");
    ASSERT_STR_EQ("root", root->tag, "root tag matches");
    ASSERT_STR_EQ("r1", xml_attr(root, "id"), "double-quoted attribute matches");
    ASSERT_EQ(42, xml_attr_int(root, "count", 0), "single-quoted integer attribute parses");
    ASSERT_EQ(99, xml_attr_int(root, "missing", 99), "missing integer attribute returns default");

    // Overflowing integers (both > INT_MAX and > LONG_MAX / ERANGE) must fall back to default.
    XmlNode* ovf = xml_parse_string("<n a=\"99999999999999999999\" b=\"2147483648\" c=\"-2147483649\"/>");
    ASSERT_NOT_NULL(ovf, "overflow-test XML parses");
    ASSERT_EQ(-1, xml_attr_int(ovf, "a", -1), "ERANGE overflow returns default");
    ASSERT_EQ(-1, xml_attr_int(ovf, "b", -1), "INT_MAX+1 overflow returns default");
    ASSERT_EQ(-1, xml_attr_int(ovf, "c", -1), "INT_MIN-1 underflow returns default");
    xml_free(ovf);

    const XmlNode* item = xml_find_child(root, "item");
    ASSERT_NOT_NULL(item, "child <item> found");
    ASSERT_STR_EQ("A & B <3>", xml_attr(item, "name"), "attribute XML entities decoded");
    ASSERT_STR_EQ("Peltom\xC3\xA4ki \"J\" ! !", xml_child_text(root, "item"), "text UTF-8 and entities decoded");

    ASSERT_EQ(2, xml_count_children(root, "empty"), "counts both self-closing <empty> siblings");
    const XmlNode* e1 = xml_find_child(root, "empty");
    ASSERT_NOT_NULL(e1, "first self-closing child found");
    ASSERT_EQ(-7, xml_attr_int(e1, "flag", 0), "negative integer attribute parses");
    const XmlNode* e2 = xml_next_sibling(e1, "empty");
    ASSERT_NOT_NULL(e2, "second self-closing sibling found");
    ASSERT_EQ(12, xml_attr_int(e2, "flag", 0), "second self-closing attribute parses");
    ASSERT(xml_next_sibling(e2, "empty") == NULL, "no third sibling");

    xml_free(root);
    return TEST_PASSED;
}

int test_tiny_xml_rejects_malformed_and_corrupt_inputs(void)
{
    ASSERT(xml_parse_string(NULL) == NULL, "NULL input rejected");
    ASSERT(xml_parse_string("") == NULL, "empty input rejected");
    ASSERT(xml_parse_string("   \n\t  ") == NULL, "whitespace-only input rejected");
    ASSERT(xml_parse_string("<unclosed>") == NULL, "unclosed tag rejected");
    ASSERT(xml_parse_string("<a></b>") == NULL, "mismatched closing tag rejected");
    ASSERT(xml_parse_string("<a attr=\"unterminated/>") == NULL, "unterminated attribute quote rejected");
    ASSERT(xml_parse_string("<!-- unclosed comment <a/>") == NULL, "unclosed comment rejected");
    ASSERT(xml_parse_string("<?xml unclosed <a/>") == NULL, "unclosed processing instruction rejected");
    ASSERT(xml_parse_string("<a/><b/>") == NULL, "trailing second root element rejected");
    ASSERT(xml_parse_file("data/does_not_exist_12345.xml") == NULL, "missing file returns NULL");

    // Deeply nested input beyond XML_MAX_DEPTH must fail cleanly without stack overflow.
    char deep[512];
    size_t pos = 0;
    for (int i = 0; i < 40; i++) {
        memcpy(deep + pos, "<a>", 3);
        pos += 3;
    }
    for (int i = 0; i < 40; i++) {
        memcpy(deep + pos, "</a>", 4);
        pos += 4;
    }
    deep[pos] = '\0';
    ASSERT(xml_parse_string(deep) == NULL, "excessive nesting depth rejected safely");

    return TEST_PASSED;
}

static void write_test_kits(FILE* fp, const char* jersey)
{
    fprintf(
        fp,
        "<kit jersey=\"%s\" stripe=\"#abcdef\" sleeves=\"#445566\" pants=\"#778899\" pants_panel=\"#102030\" "
        "helmet=\"#ffffff\" collar=\"#000000\" pattern=\"hoops\" pants_pinstripe=\"1\" />"
        "<alternate_kit jersey=\"#ffffff\" stripe=\"%s\" sleeves=\"%s\" pants=\"#ffffff\" pants_panel=\"%s\" "
        "helmet=\"#ffffff\" collar=\"%s\" pattern=\"solid\" />",
        jersey, jersey, jersey, jersey, jersey
    );
}

static int test_save_teams_xml(const TeamData* teams, int num_teams, const char* filename)
{
    FILE* fp = fopen(filename, "w");
    if (!fp) return -1;
    fprintf(fp, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<teams>\n");
    for (int i = 0; i < num_teams; i++) {
        if (team_data_write_xml(fp, &teams[i], 2) != 0) {
            fclose(fp);
            return -1;
        }
    }
    fprintf(fp, "</teams>\n");
    return (fclose(fp) == 0) ? 0 : -1;
}

int test_season_save_load_and_catalog_xml_roundtrip(void)
{
    const char* path = "/tmp/pnb_test_season_roundtrip.xml";
    const char* teams_path = "/tmp/pnb_test_teams_save.xml";

    TeamCatalog catalog;
    memset(&catalog, 0, sizeof(catalog));
    ASSERT_EQ(0, fill_player_data(&catalog, "data/teams.xml"), "default 12-club catalog loads");
    ASSERT_EQ(12, catalog.count, "12 clubs in catalog");

    // Mutate club 8 ("Pataässät") with XML special chars + Nordic UTF-8, write XML, reload and verify!
    ASSERT_EQ(0, team_catalog_set_club_name(&catalog.teams[8], "Pata & Ässät <1>"), "rename club 8");
    ASSERT_EQ(0, team_catalog_set_player_name(&catalog.teams[8].players[0], "Mäki & \"K\""), "rename player 0");
    catalog.teams[8].kit.pattern = KIT_PATTERN_HOOPS;
    catalog.teams[8].kit.pants_pinstripe = 1;
    ASSERT_EQ(0, test_save_teams_xml(catalog.teams, catalog.count, teams_path), "teams XML write succeeds");

    TeamCatalog reloaded_cat;
    memset(&reloaded_cat, 0, sizeof(reloaded_cat));
    ASSERT_EQ(0, fill_player_data(&reloaded_cat, teams_path), "saved teams.xml reloads cleanly");
    ASSERT_EQ(12, reloaded_cat.count, "12 clubs round-tripped");
    ASSERT_STR_EQ("Pata & Ässät <1>", reloaded_cat.teams[8].name, "XML-escaped club name round-trips");
    ASSERT_STR_EQ("Mäki & \"K\"", reloaded_cat.teams[8].players[0].name, "XML-escaped player name round-trips");
    ASSERT_EQ(KIT_PATTERN_HOOPS, (int)reloaded_cat.teams[8].kit.pattern, "kit pattern round-trips");
    ASSERT_EQ(1, reloaded_cat.teams[8].kit.pants_pinstripe, "pants_pinstripe round-trips");
    ASSERT_EQ(
        catalog.teams[0].alternate_kit.jersey.b, reloaded_cat.teams[0].alternate_kit.jersey.b,
        "the authored away jersey survives catalog export"
    );
    for (int home = 0; home < reloaded_cat.count; home++) {
        for (int away = 0; away < reloaded_cat.count; away++) {
            TeamKit kits[2];
            kit_resolve_matchup(reloaded_cat.teams, reloaded_cat.count, home, away, kits);
            ASSERT_EQ(0, kit_colors_clash(&kits[0], &kits[1]), "every shipped matchup gets contrasting jerseys");
        }
    }
    clean_player_data(&reloaded_cat);
    remove(teams_path);

    // Create a 4-club season, play a round, save XML, destroy catalog, load Season back and verify self-contained
    // snapshot!
    SeasonConfig cfg;
    cfg.regular_format = SEASON_REGULAR_ONCE;
    cfg.playoff_teams = 4;
    cfg.wins_to_advance = 2;
    cfg.innings_per_period = 2;
    int picked[4] = {0, 8, 9, 10};
    unsigned int seed = 55;
    Season* s = season_create(&cfg, catalog.teams, catalog.count, picked, 4, 1, &seed);
    ASSERT_NOT_NULL(s, "season created for save round-trip");

    ASSERT_EQ(0, team_catalog_set_club_name(&catalog.teams[8], "Later edit"), "rename the live catalog club");
    ASSERT_EQ(0, team_catalog_set_player_name(&catalog.teams[8].players[0], "Later player"), "rename its hitter");
    catalog.teams[0].alternate_kit.jersey.b = 0;
    ASSERT_EQ(0, team_catalog_remove_at(&catalog, 8), "remove the club from the live catalog");

    ASSERT_EQ(0, season_save(s, path), "save before the opening round");
    SeasonLoadStatus status;
    Season* replay = season_load(path, &status);
    ASSERT_NOT_NULL(replay, "reopen the unplayed season");
    SeasonStandingRow before[4], after[4];
    season_compute_standings(s, before);
    season_compute_standings(replay, after);
    for (int i = 0; i < 4; i++) {
        ASSERT_EQ(before[i].club_index, after[i].club_index, "the opening draw survives a save");
    }

    unsigned int replay_seed = seed;
    season_finish_day(s, NULL, &seed);
    season_finish_day(replay, NULL, &replay_seed);
    ASSERT_EQ(seed, replay_seed, "the same day advances the app stream equally");
    for (int i = 0; i < s->games_per_round; i++) {
        ASSERT_EQ(s->regular_matches[i].club_a, replay->regular_matches[i].club_a, "same hosts");
        ASSERT_EQ(s->regular_matches[i].club_b, replay->regular_matches[i].club_b, "same visitors");
        ASSERT(
            memcmp(&s->regular_matches[i].record, &replay->regular_matches[i].record, sizeof(GameRecord)) == 0,
            "same input stream reproduces the whole sampled report"
        );
    }
    season_destroy(replay);

    ASSERT_EQ(0, season_save(s, path), "season_save writes XML cleanly");
    clean_player_data(&catalog); // Catalog gone — loaded Season must still hold full club snapshots!

    Season* loaded = season_load(path, &status);
    ASSERT_NOT_NULL(loaded, "season_load parses saved XML cleanly");
    ASSERT_EQ(SEASON_LOAD_OK, status, "current save schema loads");
    ASSERT_EQ(s->num_clubs, loaded->num_clubs, "num_clubs matches");
    ASSERT_EQ(s->user_club, loaded->user_club, "user_club matches");
    ASSERT_EQ(s->current_round, loaded->current_round, "current_round matches");
    ASSERT_EQ((int)s->phase, (int)loaded->phase, "phase matches");
    TeamKit kits[2];
    kit_resolve_matchup(
        loaded->clubs, loaded->num_clubs, 3, 0, kits
    ); // Keila's orange clashes with Vankkurit's yellow.
    char jersey[8];
    kit_format_hex_color(kits[1].jersey, jersey);
    ASSERT_STR_EQ("#16489a", jersey, "use Vankkurit's authored blue against a clashing host");
    kit_resolve_matchup(loaded->clubs, loaded->num_clubs, 1, 0, kits);
    kit_format_hex_color(kits[1].jersey, jersey);
    ASSERT_STR_EQ("#f0e222", jersey, "keep Vankkurit's primary yellow against a contrasting host");
    ASSERT_STR_EQ("Pata & Ässät <1>", loaded->clubs[1].name, "snapshotted club name survived XML round-trip");
    ASSERT_STR_EQ("Mäki & \"K\"", loaded->clubs[1].players[0].name, "snapshotted player name survived XML round-trip");
    int total_reg = s->num_regular_rounds * s->games_per_round;
    for (int i = 0; i < total_reg; i++) {
        ASSERT_EQ(s->regular_matches[i].played, loaded->regular_matches[i].played, "match played flag matches");
        ASSERT(
            memcmp(&s->regular_matches[i].record, &loaded->regular_matches[i].record, sizeof(GameRecord)) == 0,
            "match report survives, not only its totals"
        );
    }
    for (int c = 0; c < s->num_clubs; c++) {
        for (int p = 0; p < 12; p++) {
            ASSERT_EQ(s->stats[c][p].kunnarit, loaded->stats[c][p].kunnarit, "kunnarit round-trip");
            ASSERT_EQ(s->stats[c][p].lyodyt, loaded->stats[c][p].lyodyt, "lyodyt round-trip");
            ASSERT_EQ(s->stats[c][p].tuodut, loaded->stats[c][p].tuodut, "tuodut round-trip");
        }
    }
    season_destroy(s);
    season_destroy(loaded);

    FILE* fp = fopen(path, "r+b");
    ASSERT_NOT_NULL(fp, "saved Season opened for a malformed payload check");
    long line_start = 0;
    char row[1024];
    const char* match_prefix = "    <m idx=\"";
    while (fgets(row, sizeof(row), fp) != NULL && !strstr(row, "    <m idx=\"1\""))
        line_start = ftell(fp);
    ASSERT(!feof(fp), "the second regular match exists");
    ASSERT(fseek(fp, line_start + (long)strlen(match_prefix), SEEK_SET) == 0, "seek to the second index");
    ASSERT(fputc('0', fp) == '0', "make the second fixture repeat the first index");
    ASSERT(fclose(fp) == 0, "flush the malformed file");
    ASSERT(season_load(path, &status) == NULL, "duplicate match indexes are refused");
    ASSERT_EQ(SEASON_LOAD_INVALID, status, "duplicate indexes are invalid in the supported schema");

    // Corrupt Season save and corrupt teams XML must return errors without leaking.
    fp = fopen(path, "w");
    ASSERT_NOT_NULL(fp, "temp corrupt file opened");
    fputs("<season version=\"1\" user_club=\"99\"><clubs><team ", fp);
    fclose(fp);
    ASSERT(season_load(path, &status) == NULL, "corrupt/truncated season XML rejected cleanly");
    ASSERT_EQ(SEASON_LOAD_INVALID, status, "corrupt XML is distinct from an unsupported version");
    const int unsupported[] = {2, 6};
    for (size_t i = 0; i < sizeof(unsupported) / sizeof(*unsupported); i++) {
        fp = fopen(path, "w");
        ASSERT_NOT_NULL(fp, "temp incompatible file opened");
        fprintf(fp, "<season version=\"%d\" />", unsupported[i]);
        fclose(fp);
        ASSERT(season_load(path, &status) == NULL, "older development and newer schema are both refused");
        ASSERT_EQ(SEASON_LOAD_UNSUPPORTED, status, "the slots screen can name the incompatibility");
    }
    TeamCatalog state;
    memset(&state, 0, sizeof(state));
    ASSERT_EQ(-1, fill_player_data(&state, path), "wrong-schema teams XML rejected cleanly");
    ASSERT_EQ(0, state.count, "failed fill_player_data leaves num_teams == 0");
    ASSERT(state.teams == NULL, "failed fill_player_data leaves team_data == NULL");

    // User-edited teams.xml with fewer than 12 players must be rejected to prevent match-start OOB reads.
    fp = fopen(path, "w");
    ASSERT_NOT_NULL(fp, "temp short-roster XML opened");
    fputs(
        "<teams><team id=\"t1\"><team_name>Short</team_name><players>"
        "<player id=\"p1\"><name>A</name><speed>3</speed><power>3</power></player>"
        "</players></team></teams>",
        fp
    );
    fclose(fp);
    ASSERT_EQ(-1, fill_player_data(&state, path), "team with < 12 players rejected cleanly");
    ASSERT_EQ(0, state.count, "rejected short roster leaves num_teams == 0");
    ASSERT(state.teams == NULL, "rejected short roster leaves team_data == NULL");

    // Non-8 team count (e.g. 6 full 12-player teams) is dynamically accepted.
    fp = fopen(path, "w");
    ASSERT_NOT_NULL(fp, "temp 6-team XML opened");
    fputs("<teams>", fp);
    for (int t = 0; t < 6; t++) {
        fprintf(fp, "<team id=\"t%d\"><team_name>Team%d</team_name>", t, t);
        write_test_kits(fp, "#112233");
        fputs("<players>", fp);
        for (int p = 0; p < 12; p++) {
            fprintf(fp, "<player id=\"p%d\"><name>P%d</name><speed>3</speed><power>3</power></player>", p, p);
        }
        fputs("</players></team>", fp);
    }
    fputs("</teams>", fp);
    fclose(fp);
    ASSERT_EQ(0, fill_player_data(&state, path), "6-team dynamic XML loads cleanly");
    ASSERT_EQ(6, state.count, "6 teams loaded");
    ASSERT_EQ(0x11, (int)state.teams[0].kit.jersey.r, "parsed kit jersey R");
    ASSERT_EQ(0x22, (int)state.teams[0].kit.jersey.g, "parsed kit jersey G");
    ASSERT_EQ(0x33, (int)state.teams[0].kit.jersey.b, "parsed kit jersey B");
    ASSERT_EQ(KIT_PATTERN_HOOPS, (int)state.teams[0].kit.pattern, "parsed kit pattern hoops");
    ASSERT_EQ(1, state.teams[0].kit.pants_pinstripe, "parsed pants_pinstripe");
    clean_player_data(&state);

    // Duplicate team IDs and 0-team XML must both be rejected cleanly.
    fp = fopen(path, "w");
    ASSERT_NOT_NULL(fp, "temp 0-team XML opened");
    fputs("<teams></teams>", fp);
    fclose(fp);
    ASSERT_EQ(-1, fill_player_data(&state, path), "0-team XML rejected cleanly");
    ASSERT_EQ(0, state.count, "rejected 0-team XML leaves num_teams == 0");

    fp = fopen(path, "w");
    ASSERT_NOT_NULL(fp, "temp dup-id XML opened");
    fputs("<teams>", fp);
    for (int t = 0; t < 2; t++) {
        fputs("<team id=\"dup\"><team_name>Dup</team_name>", fp);
        write_test_kits(fp, "#112233");
        fputs("<players>", fp);
        for (int p = 0; p < 12; p++) {
            fprintf(fp, "<player id=\"p%d\"><name>P%d</name><speed>3</speed><power>3</power></player>", p, p);
        }
        fputs("</players></team>", fp);
    }
    fputs("</teams>", fp);
    fclose(fp);
    ASSERT_EQ(-1, fill_player_data(&state, path), "duplicate team IDs rejected cleanly");
    ASSERT_EQ(0, state.count, "rejected duplicate IDs leaves num_teams == 0");

    // Valid 8-team XML with extreme stats must clamp every player's speed/power into [1, 5].
    fp = fopen(path, "w");
    ASSERT_NOT_NULL(fp, "temp 8-team clamping XML opened");
    fputs("<teams>", fp);
    for (int t = 0; t < 8; t++) {
        fprintf(fp, "<team id=\"t%d\"><team_name>Team%d</team_name>", t, t);
        write_test_kits(fp, "#112233");
        fputs("<players>", fp);
        for (int p = 0; p < 12; p++) {
            int raw_spd = (p == 0) ? -10 : ((p == 1) ? 999 : 3);
            int raw_pwr = (p == 0) ? 0 : ((p == 1) ? 1000000 : 4);
            fprintf(
                fp, "<player id=\"p%d\"><name>P%d</name><speed>%d</speed><power>%d</power></player>", p, p, raw_spd,
                raw_pwr
            );
        }
        fputs("</players></team>", fp);
    }
    fputs("</teams>", fp);
    fclose(fp);
    ASSERT_EQ(0, fill_player_data(&state, path), "valid 8-team XML loads cleanly");
    ASSERT_EQ(8, state.count, "8 teams loaded");
    ASSERT_EQ(1, state.teams[0].players[0].speed, "negative speed clamped to 1");
    ASSERT_EQ(1, state.teams[0].players[0].power, "zero power clamped to 1");
    ASSERT_EQ(5, state.teams[0].players[1].speed, "excessive speed clamped to 5");
    ASSERT_EQ(5, state.teams[0].players[1].power, "excessive power clamped to 5");
    clean_player_data(&state);

    // Season save with < 2 clubs or out-of-range user_club must be rejected cleanly.
    fp = fopen(path, "w");
    ASSERT_NOT_NULL(fp, "temp invalid-season XML opened");
    fputs("<season version=\"3\" user_club=\"5\"><config has_regular_season=\"1\"/><clubs/></season>", fp);
    fclose(fp);
    ASSERT(season_load(path, NULL) == NULL, "Season XML with < 2 clubs rejected cleanly");

    remove(path);
    return TEST_PASSED;
}

static void write_minimal_club_xml(FILE* fp, const char* id, const char* name, const char* jersey_hex)
{
    fprintf(fp, "<team id=\"%s\"><team_name>%s</team_name>", id, name);
    if (jersey_hex != NULL) {
        write_test_kits(fp, jersey_hex);
    }
    fputs("<players>", fp);
    for (int p = 0; p < 12; p++) {
        fprintf(fp, "<player id=\"%s_p%d\"><name>P%d</name><speed>3</speed><power>3</power></player>", id, p, p);
    }
    fputs("</players></team>", fp);
}

int test_dynamic_team_catalog_user_overrides_and_fallbacks(void)
{
    const char* dir = "/tmp/pnb_test_user_teams_dir";
    const char* user_teams = "/tmp/pnb_test_user_teams_dir/teams.xml";
    const char* dropin_a = "/tmp/pnb_test_user_teams_dir/alpha.xml";
    const char* dropin_bad = "/tmp/pnb_test_user_teams_dir/broken.xml";
    char edited_path[256];
    ASSERT_EQ(0, team_catalog_editor_path(edited_path, sizeof(edited_path), dir), "locate the editor save");

    remove(user_teams);
    remove(dropin_a);
    remove(dropin_bad);
    remove(edited_path);
    rmdir(dir);
    mkdir(dir, 0755);

    TeamCatalog state;
    memset(&state, 0, sizeof(state));

    // 1. Merge mode: remove t2, override t1, add custom t99 + drop-in alpha.xml (while ignoring broken.xml)
    FILE* fp = fopen(user_teams, "w");
    ASSERT_NOT_NULL(fp, "open merge teams.xml");
    fputs("<teams mode=\"merge\"><remove id=\"t2\"/>", fp);
    write_minimal_club_xml(fp, "t1", "Vankkurit Custom", "#ff00ff");
    write_minimal_club_xml(fp, "t99", "Custom FC", "#00ff00");
    fputs("</teams>", fp);
    fclose(fp);

    fp = fopen(dropin_a, "w");
    ASSERT_NOT_NULL(fp, "open drop-in alpha.xml");
    write_minimal_club_xml(fp, "drop1", "DropIn Club", "#224488");
    fclose(fp);

    fp = fopen(dropin_bad, "w");
    ASSERT_NOT_NULL(fp, "open broken.xml");
    fputs("<team id=\"bad\"><unclosed", fp);
    fclose(fp);

    ASSERT_EQ(0, fill_player_data_with_user_dir(&state, "data/teams.xml", dir), "merge + drop-in loads cleanly");
    // 12 default - 1 removed (t2) + 1 added (t99) + 1 drop-in (drop1) = 13 clubs
    ASSERT_EQ(13, state.count, "12 - 1 + 1 + 1 = 13 clubs after merge + drop-in");
    ASSERT_STR_EQ("Vankkurit Custom", state.teams[0].name, "t1 overridden in-place");
    ASSERT_EQ(1, state.teams[0].is_custom, "overridden t1 marked is_custom");
    ASSERT_EQ(0xff, (int)state.teams[0].kit.jersey.r, "overridden t1 kit applied");
    int found_t2 = 0, found_t99 = 0, found_drop1 = 0;
    for (int i = 0; i < state.count; i++) {
        if (strcmp(state.teams[i].id, "t2") == 0) found_t2 = 1;
        if (strcmp(state.teams[i].id, "t99") == 0) found_t99 = 1;
        if (strcmp(state.teams[i].id, "drop1") == 0) found_drop1 = 1;
    }
    ASSERT_EQ(0, found_t2, "t2 removed via <remove id=\"t2\"/>");
    ASSERT_EQ(1, found_t99, "t99 added via merge");
    ASSERT_EQ(1, found_drop1, "drop1 added via drop-in alpha.xml");
    clean_player_data(&state);

    // 2. Replace mode: teams.xml without mode="merge" replaces the entire default catalog (+ drop-ins still append)
    fp = fopen(user_teams, "w");
    ASSERT_NOT_NULL(fp, "open replace teams.xml");
    fputs("<teams>", fp);
    write_minimal_club_xml(fp, "solo1", "Only Club", "#336699");
    fputs("</teams>", fp);
    fclose(fp);

    ASSERT_EQ(0, fill_player_data_with_user_dir(&state, "data/teams.xml", dir), "replace mode loads cleanly");
    ASSERT_EQ(2, state.count, "replace (1) + drop-in (1) = 2 clubs");
    ASSERT_STR_EQ("Only Club", state.teams[0].name, "replaced club 0 is Only Club");
    ASSERT_STR_EQ("DropIn Club", state.teams[1].name, "drop-in club 1 appended");

    ASSERT_EQ(2, team_catalog_add_clone(&state, 0), "copy a club for the editor save");
    ASSERT_EQ(0, team_catalog_set_club_name(&state.teams[1], "Edited DropIn"), "rename the imported club");
    ASSERT_EQ(0, team_catalog_remove_at(&state, 0), "remove the manually supplied club");
    ASSERT_EQ(0, test_save_teams_xml(state.teams, state.count, edited_path), "save the editor's complete catalog");
    ASSERT_EQ(0, fill_player_data_with_user_dir(&state, "data/teams.xml", dir), "load the editor's catalog");
    ASSERT_EQ(2, state.count, "startup does not merge back clubs removed in the editor");
    ASSERT_STR_EQ("Edited DropIn", state.teams[0].name, "a drop-in cannot undo an edit on restart");
    ASSERT_STR_EQ("Only Club II", state.teams[1].name, "the copied club survives");
    ASSERT_EQ(WRITE_COMPLETE, platform_commit_file(edited_path, NULL), "reset deletes only the editor's catalog");
    ASSERT_EQ(0, fill_player_data_with_user_dir(&state, "data/teams.xml", dir), "reset reloads the imports");
    ASSERT_STR_EQ("Only Club", state.teams[0].name, "reset preserves manually supplied teams.xml");
    ASSERT_STR_EQ("DropIn Club", state.teams[1].name, "reset restores the original drop-in");
    clean_player_data(&state);

    // 3. Fail-safe: if user removes all clubs (and no drop-ins), fall back cleanly to built-in 12 clubs
    remove(dropin_a);
    ASSERT_EQ(0, fill_player_data(&state, "data/teams.xml"), "load stock IDs for the remove-all file");
    fp = fopen(user_teams, "w");
    ASSERT_NOT_NULL(fp, "open empty-after-remove teams.xml");
    fputs("<teams mode=\"merge\">", fp);
    for (int i = 0; i < state.count; i++) {
        fprintf(fp, "<remove id=\"%s\"/>", state.teams[i].id);
    }
    fputs("</teams>", fp);
    fclose(fp);
    clean_player_data(&state);

    ASSERT_EQ(0, fill_player_data_with_user_dir(&state, "data/teams.xml", dir), "empty result falls back to built-in");
    ASSERT_EQ(12, state.count, "fail-safe restores all 12 default clubs");
    clean_player_data(&state);

    remove(user_teams);
    remove(dropin_bad);
    rmdir(dir);
    return TEST_PASSED;
}

int test_profile_clubs_overrides_tombstones_and_export_roundtrip(void)
{
    const char* dir = "/tmp/pnb_test_profile_clubs_dir";
    char p_t1[256], p_t2[256], p_custom[256], p_bad[256];
    snprintf(p_t1, sizeof(p_t1), "%s/t1.xml", dir);
    snprintf(p_t2, sizeof(p_t2), "%s/t2.xml", dir);
    snprintf(p_custom, sizeof(p_custom), "%s/custom_exp.xml", dir);
    snprintf(p_bad, sizeof(p_bad), "%s/corrupt.xml", dir);
    remove(p_t1);
    remove(p_t2);
    remove(p_custom);
    remove(p_bad);
    rmdir(dir);
    mkdir(dir, 0755);

    TeamCatalog stock = {0};
    ASSERT_EQ(0, fill_player_data(&stock, "data/teams.xml"), "load shipped stock catalog");
    ASSERT_EQ(1, team_catalog_is_stock_id("data/teams.xml", stock.teams[0].id), "t1 is a stock id");
    ASSERT_EQ(0, team_catalog_is_stock_id("data/teams.xml", "custom_exp"), "custom_exp is not a stock id");

    // 1. Override stock club t1, tombstone t2, add custom_exp, drop corrupt.xml
    TeamData edited_t1;
    ASSERT_EQ(0, team_data_clone(&stock.teams[0], &edited_t1), "clone t1");
    ASSERT_EQ(1, team_data_equal(&stock.teams[0], &edited_t1), "identical clone compares equal");
    ASSERT_EQ(0, team_catalog_set_club_name(&edited_t1, "Vankkurit Profile"), "rename clone");
    ASSERT_EQ(0, team_data_equal(&stock.teams[0], &edited_t1), "renamed club no longer equal");
    ASSERT_EQ(0, club_save_file(&edited_t1, p_t1), "save versioned club override");
    team_data_free_single(&edited_t1);

    ASSERT_EQ(0, club_save_tombstone(stock.teams[1].id, p_t2), "save tombstone for t2");

    TeamData custom;
    ASSERT_EQ(0, team_data_clone(&stock.teams[2], &custom), "clone t3 for custom");
    free(custom.id);
    custom.id = strdup("custom_exp");
    ASSERT_EQ(0, team_catalog_set_club_name(&custom, "Exported Stars"), "rename custom");
    ASSERT_EQ(0, club_save_file(&custom, p_custom), "save custom club");

    // Verify single-club file load + XML string import roundtrip
    TeamData imported;
    ASSERT_EQ(0, club_load_file(p_custom, &imported), "club_load_file reads <club version=\"1\">");
    ASSERT_EQ(1, team_data_equal(&custom, &imported), "exported/imported club matches byte-for-byte");
    ASSERT_EQ(stock.count, team_catalog_upsert(&stock, &imported), "upsert appends new custom club");
    ASSERT_EQ(0, club_load_file(p_custom, &imported), "reload for in-place upsert");
    ASSERT_EQ(0, team_catalog_set_club_name(&imported, "Exported Stars 2"), "update name");
    ASSERT_EQ(stock.count - 1, team_catalog_upsert(&stock, &imported), "upsert updates existing id in place");
    ASSERT_STR_EQ("Exported Stars 2", stock.teams[stock.count - 1].name, "in-place upsert applied new name");
    team_data_free_single(&custom);

    FILE* bad = fopen(p_bad, "wb");
    ASSERT_NOT_NULL(bad, "open corrupt club file");
    fputs("<club version=\"99\"><team/></club>", bad);
    fclose(bad);

    TeamCatalog loaded = {0};
    ASSERT_EQ(0, fill_player_data_from_profile(&loaded, "data/teams.xml", dir), "profile clubs load cleanly");
    ASSERT_EQ(12, loaded.count, "12 stock - 1 tombstoned + 1 custom = 12 clubs");
    ASSERT_STR_EQ("Vankkurit Profile", loaded.teams[0].name, "t1 override applied");
    int found_t2 = 0, found_custom = 0;
    for (int i = 0; i < loaded.count; i++) {
        if (strcmp(loaded.teams[i].id, "t2") == 0) found_t2 = 1;
        if (strcmp(loaded.teams[i].id, "custom_exp") == 0) found_custom = 1;
    }
    ASSERT_EQ(0, found_t2, "t2 removed by tombstone");
    ASSERT_EQ(1, found_custom, "custom_exp loaded from profile/clubs");

    // Verify club_parse_xml_string rejects malformed / unsupported XML cleanly
    TeamData bad_out;
    ASSERT_EQ(-1, club_parse_xml_string("<club version=\"2\"/>", &bad_out), "future club version rejected");
    ASSERT_EQ(-1, club_parse_xml_string("<not_a_club/>", &bad_out), "wrong root tag rejected");

    // A club is kept in a file named by its id, so a file that would name anything else is refused, whole.
    static const char* const UNFIT[] = {"../../escape", "a/b", "a\\b", "C:x",
                                        ".hidden",      "",    "a*b",  "0123456789012345678901234567890123456789"};
    char named[PATH_MAX];
    for (size_t i = 0; i < sizeof(UNFIT) / sizeof(UNFIT[0]); i++) {
        ASSERT_EQ(1, platform_record_path(named, sizeof(named), "/tmp", UNFIT[i]), "an unfit id names no file");
    }
    ASSERT_EQ(0, platform_record_path(named, sizeof(named), "/tmp", "Äijät 2-b_c"), "a plain name does");
    TeamCatalog crafted = {0};
    ASSERT_EQ(0, fill_player_data(&crafted, "data/teams.xml"), "stock clubs to craft from");
    free(crafted.teams[0].id);
    crafted.teams[0].id = strdup("../../escape");
    const char* crafted_path = "/tmp/pnb_test_crafted_club.xml";
    ASSERT_EQ(0, club_save_file(&crafted.teams[0], crafted_path), "write the crafted club");
    ASSERT_EQ(-1, club_load_file(crafted_path, &bad_out), "a club that names a file elsewhere is refused");
    remove(crafted_path);
    clean_player_data(&crafted);

    // Imported XML club & player names clamp cleanly to ROSTER_NAME_MAX_CHARS (18) at UTF-8 codepoint boundaries,
    // and cloning an 18-char club clamps the base before appending " II".
    TeamData overlong = {0};
    ASSERT_EQ(0, team_data_clone(&stock.teams[0], &overlong), "clone club for overlong XML round-trip");
    ASSERT_EQ(
        0, team_catalog_set_club_name(&overlong, "Kankaanpään Maila Seura"), "set 23-char UTF-8 club name before export"
    );
    ASSERT_EQ(
        0, team_catalog_set_player_name(&overlong.players[0], "ÄäkkösetÖökkösetPitkäNimi"),
        "set 25-char UTF-8 player name before export"
    );
    const char* long_path = "/tmp/pnb_test_overlong_club.xml";
    ASSERT_EQ(0, club_save_file(&overlong, long_path), "save overlong XML");
    TeamData clamped = {0};
    ASSERT_EQ(0, club_load_file(long_path, &clamped), "re-import overlong XML");
    ASSERT_STR_EQ("Kankaanpään Maila ", clamped.name, "imported club name clamps cleanly at 18 UTF-8 codepoints");
    ASSERT_STR_EQ(
        "ÄäkkösetÖökkösetPi", clamped.players[0].name, "imported player name clamps cleanly at 18 UTF-8 codepoints"
    );
    TeamCatalog clone_cat = {0};
    ASSERT_EQ(0, fill_player_data(&clone_cat, "data/teams.xml"), "stock catalog for clone cap test");
    ASSERT_EQ(0, team_catalog_set_club_name(&clone_cat.teams[0], "ÄäkkösetÖökköset18"), "set 18-char UTF-8 club name");
    const int cloned_idx = team_catalog_add_clone(&clone_cat, 0);
    ASSERT(cloned_idx >= 0, "clone 18-char club succeeds");
    ASSERT_STR_EQ(
        "ÄäkkösetÖökköse II", clone_cat.teams[cloned_idx].name, "cloned club stays within 18 UTF-8 codepoints"
    );
    remove(long_path);
    team_data_free_single(&overlong);
    team_data_free_single(&clamped);
    clean_player_data(&clone_cat);

    clean_player_data(&loaded);
    clean_player_data(&stock);
    remove(p_t1);
    remove(p_t2);
    remove(p_custom);
    remove(p_bad);
    rmdir(dir);
    return TEST_PASSED;
}
