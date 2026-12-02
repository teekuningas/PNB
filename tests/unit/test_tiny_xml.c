#include "test_helpers.h"
#include "all_unit.h"
#include "cup.h"
#include "fill_player_data.h"
#include "session.h"
#include "tiny_xml.h"

#include <stdio.h>
#include <string.h>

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

int test_cup_save_load_roundtrip_and_corrupt_xml_hardening(void)
{
    const char* path = "/tmp/pnb_test_cup_roundtrip.xml";
    TeamID ids[8] = {0, 1, 2, 3, 4, 5, 6, 7};
    Cup* cup = cup_create(8, 2, 3, 4, ids);
    ASSERT_NOT_NULL(cup, "cup created for save round-trip");

    cup_update_match_result(cup, 3, 0);
    cup_update_match_result(cup, 3, 0);
    cup->current_day = 2;

    ASSERT_EQ(0, cup_save(cup, path), "cup_save writes XML cleanly");
    Cup* loaded = cup_load(path);
    ASSERT_NOT_NULL(loaded, "cup_load parses saved XML cleanly");
    ASSERT_EQ(cup->num_teams, loaded->num_teams, "num_teams matches");
    ASSERT_EQ(cup->wins_to_advance, loaded->wins_to_advance, "wins_to_advance matches");
    ASSERT_EQ(cup->user_team_id, loaded->user_team_id, "user_team_id matches");
    ASSERT_EQ(cup->innings_per_period, loaded->innings_per_period, "innings_per_period matches");
    ASSERT_EQ(cup->current_day, loaded->current_day, "current_day matches");
    for (int i = 0; i < cup->num_matches; i++) {
        ASSERT_EQ(cup->matches[i].team_a_id, loaded->matches[i].team_a_id, "match team_a_id matches");
        ASSERT_EQ(cup->matches[i].team_b_id, loaded->matches[i].team_b_id, "match team_b_id matches");
        ASSERT_EQ(cup->matches[i].wins_a, loaded->matches[i].wins_a, "match wins_a matches");
        ASSERT_EQ(cup->matches[i].wins_b, loaded->matches[i].wins_b, "match wins_b matches");
        ASSERT_EQ(cup->matches[i].winner_id, loaded->matches[i].winner_id, "match winner_id matches");
    }
    cup_destroy(cup);
    cup_destroy(loaded);

    // Corrupt Cup save and corrupt teams XML must return errors without leaking.
    FILE* fp = fopen(path, "w");
    ASSERT_NOT_NULL(fp, "temp corrupt file opened");
    fputs("<tournament num_teams=\"8\" wins_to_advance=\"-1\"><matches><match ", fp);
    fclose(fp);
    ASSERT(cup_load(path) == NULL, "corrupt/truncated cup XML rejected cleanly");

    StateInfo state;
    memset(&state, 0, sizeof(state));
    ASSERT_EQ(-1, fill_player_data(&state, path), "wrong-schema teams XML rejected cleanly");
    ASSERT_EQ(0, state.num_teams, "failed fill_player_data leaves num_teams == 0");
    ASSERT(state.team_data == NULL, "failed fill_player_data leaves team_data == NULL");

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
    ASSERT_EQ(-1, fill_player_data(&state, path), "team with < 12 players / != 8 teams rejected cleanly");
    ASSERT_EQ(0, state.num_teams, "rejected short roster leaves num_teams == 0");
    ASSERT(state.team_data == NULL, "rejected short roster leaves team_data == NULL");

    // Non-8 team count (e.g. 6 full 12-player teams) must be rejected at startup in 1.5 LTS.
    fp = fopen(path, "w");
    ASSERT_NOT_NULL(fp, "temp 6-team XML opened");
    fputs("<teams>", fp);
    for (int t = 0; t < 6; t++) {
        fprintf(fp, "<team id=\"t%d\"><team_name>Team%d</team_name><players>", t, t);
        for (int p = 0; p < 12; p++) {
            fprintf(fp, "<player id=\"p%d\"><name>P%d</name><speed>3</speed><power>3</power></player>", p, p);
        }
        fputs("</players></team>", fp);
    }
    fputs("</teams>", fp);
    fclose(fp);
    ASSERT_EQ(-1, fill_player_data(&state, path), "6-team XML rejected cleanly");
    ASSERT_EQ(0, state.num_teams, "rejected 6-team XML leaves num_teams == 0");

    // Valid 8-team XML with extreme stats must clamp every player's speed/power into [1, 5].
    fp = fopen(path, "w");
    ASSERT_NOT_NULL(fp, "temp 8-team clamping XML opened");
    fputs("<teams>", fp);
    for (int t = 0; t < 8; t++) {
        fprintf(fp, "<team id=\"t%d\"><team_name>Team%d</team_name><players>", t, t);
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
    ASSERT_EQ(8, state.num_teams, "8 teams loaded");
    ASSERT_EQ(1, state.team_data[0].players[0].speed, "negative speed clamped to 1");
    ASSERT_EQ(1, state.team_data[0].players[0].power, "zero power clamped to 1");
    ASSERT_EQ(5, state.team_data[0].players[1].speed, "excessive speed clamped to 5");
    ASSERT_EQ(5, state.team_data[0].players[1].power, "excessive power clamped to 5");
    clean_player_data(&state);

    // Truncated Cup save missing <match> entries must be rejected (prevents Next-day soft-lock).
    fp = fopen(path, "w");
    ASSERT_NOT_NULL(fp, "temp truncated-matches Cup XML opened");
    fputs(
        "<tournament num_teams=\"4\" wins_to_advance=\"2\" user_team_id=\"0\" innings_per_period=\"2\" "
        "current_day=\"0\"><matches>"
        "<match index=\"0\" team_a_id=\"-1\" team_b_id=\"-1\" wins_a=\"0\" wins_b=\"0\" winner_id=\"-1\"/>"
        "</matches></tournament>",
        fp
    );
    fclose(fp);
    ASSERT(cup_load(path) == NULL, "Cup XML missing matches rejected cleanly");

    // Cup save with current_day == max_days (off-by-one) must be rejected.
    fp = fopen(path, "w");
    ASSERT_NOT_NULL(fp, "temp bad-day Cup XML opened");
    fputs(
        "<tournament num_teams=\"2\" wins_to_advance=\"1\" user_team_id=\"0\" innings_per_period=\"2\" "
        "current_day=\"1\"><matches>"
        "<match index=\"0\" team_a_id=\"0\" team_b_id=\"1\" wins_a=\"0\" wins_b=\"0\" winner_id=\"-1\"/>"
        "</matches></tournament>",
        fp
    );
    fclose(fp);
    ASSERT(cup_load(path) == NULL, "Cup XML with current_day == max_days rejected cleanly");

    // Cup save with winning score but winner_id == -1 must be rejected.
    fp = fopen(path, "w");
    ASSERT_NOT_NULL(fp, "temp inconsistent-winner Cup XML opened");
    fputs(
        "<tournament num_teams=\"2\" wins_to_advance=\"1\" user_team_id=\"0\" innings_per_period=\"2\" "
        "current_day=\"0\"><matches>"
        "<match index=\"0\" team_a_id=\"0\" team_b_id=\"1\" wins_a=\"1\" wins_b=\"0\" winner_id=\"-1\"/>"
        "</matches></tournament>",
        fp
    );
    fclose(fp);
    ASSERT(cup_load(path) == NULL, "Cup XML with winning score and no winner_id rejected cleanly");

    remove(path);
    return TEST_PASSED;
}
