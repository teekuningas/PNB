#include "test_helpers.h"
#include "text_layout.h"
#include "i18n.h"
#include "match_labels.h"
#include "key_config.h"
#include "display.h"
#include "fill_player_data.h"
#include "session.h"
#include "version.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TEST_FONT_PATH "data/fonts/LiberationSerif-Regular.ttf"

static int load_test_atlas(FontAtlas* atlas)
{
    return font_atlas_load(atlas, TEST_FONT_PATH, NULL);
}

int test_utf8_decoding_and_validation(void)
{
    // ASCII + Nordic 2-byte + middle dot + section sign + 3-byte Euro
    const char* sample = "A\xC3\x84\xC3\x96\xC3\x85\xC3\xA4\xC3\xB6\xC3\xA5\xC2\xB7\xC2\xA7\xE2\x82\xAC";
    unsigned int len = (unsigned int)strlen(sample);
    unsigned int pos = 0;

    const uint32_t expected[] = {'A', 0x00C4u, 0x00D6u, 0x00C5u, 0x00E4u, 0x00F6u, 0x00E5u, 0x00B7u, 0x00A7u, 0x20ACu};
    const int expected_count = (int)(sizeof(expected) / sizeof(expected[0]));

    for (int i = 0; i < expected_count; i++) {
        uint32_t cp = utf8_next_codepoint(sample, len, &pos);
        ASSERT_EQ((int)expected[i], (int)cp, "UTF-8 decoded codepoint should match expected value");
    }
    ASSERT_EQ((int)len, (int)pos, "UTF-8 decoder should consume exact byte length");
    ASSERT_EQ(1, utf8_is_valid(sample), "valid UTF-8 sample should pass validation");

    // Truncated 2-byte sequence at end of buffer must not over-read and must yield U+FFFD
    const char truncated[] = {'X', (char)0xC3};
    pos = 0;
    ASSERT_EQ('X', (int)utf8_next_codepoint(truncated, 2, &pos), "first ASCII byte decodes");
    ASSERT_EQ(0xFFFD, (int)utf8_next_codepoint(truncated, 2, &pos), "truncated multi-byte sequence yields U+FFFD");
    ASSERT_EQ(2, (int)pos, "position stops cleanly at len");

    // Invalid lead byte fails utf8_is_valid
    const char bad[] = {'O', 'K', (char)0xFF, '\0'};
    ASSERT_EQ(0, utf8_is_valid(bad), "invalid UTF-8 byte should fail validation");

    return TEST_PASSED;
}

int test_font_atlas_loads_and_covers_nordic_glyphs(void)
{
    FontAtlas atlas;
    unsigned char* rgba = NULL;
    ASSERT_EQ(0, font_atlas_load(&atlas, TEST_FONT_PATH, &rgba), "LiberationSerif-Regular.ttf should bake cleanly");
    ASSERT_EQ(1, atlas.loaded, "atlas.loaded should be 1");
    ASSERT_EQ(FONT_ATLAS_WIDTH, atlas.width, "atlas width should be power-of-two 1024");
    ASSERT_EQ(FONT_ATLAS_HEIGHT, atlas.height, "atlas height should be power-of-two 1024");
    ASSERT(rgba != NULL, "RGBA buffer should be allocated when requested");

    int non_zero_alpha = 0;
    for (int i = 0; i < atlas.width * atlas.height; i++) {
        if (rgba[i * 4 + 3] > 0) non_zero_alpha++;
    }
    free(rgba);
    ASSERT(non_zero_alpha > 10000, "baked atlas should contain substantial rasterized glyph coverage");

    const uint32_t required[] = {'A', 'Z', 'a', 'z',     '0',     '9',     '-',     '.',     ',',     ':',     '?',
                                 '!', '(', ')', 0x00C4u, 0x00D6u, 0x00C5u, 0x00E4u, 0x00F6u, 0x00E5u, 0x00B7u, 0x00A7u};
    for (size_t i = 0; i < sizeof(required) / sizeof(required[0]); i++) {
        ASSERT_EQ(1, font_atlas_has_codepoint(&atlas, required[i]), "required glyph must exist in atlas");
    }

    // Corrupt non-TTF file must fail cleanly (font_offset < 0 guard) instead of crashing.
    const char* bad_font_path = "/tmp/pnb_test_corrupt.ttf";
    FILE* bad_fp = fopen(bad_font_path, "wb");
    ASSERT_NOT_NULL(bad_fp, "temp corrupt font file opened");
    fwrite("NOT_A_TTF_FILE_0123456789", 1, 25, bad_fp);
    fclose(bad_fp);
    FontAtlas bad_atlas;
    ASSERT_EQ(-1, font_atlas_load(&bad_atlas, bad_font_path, NULL), "corrupt TTF rejected cleanly");
    remove(bad_font_path);

    return TEST_PASSED;
}

int test_font_atlas_measure_and_chunked_quad_layout(void)
{
    FontAtlas atlas;
    ASSERT_EQ(0, load_test_atlas(&atlas), "atlas loads for measurement");

    ASSERT_FLOAT_EQ(0.0f, font_atlas_measure_width(&atlas, "", 0, 40.0f), 1e-4f, "empty string width is 0");

    float w_wide = font_atlas_measure_width(&atlas, "MMM", 3, 40.0f);
    float w_narrow = font_atlas_measure_width(&atlas, "iii", 3, 40.0f);
    ASSERT(w_wide > w_narrow * 1.8f, "proportional font should measure MMM substantially wider than iii");

    const char* word = "Pes\xC3\xA4pallo"; // Pesäpallo
    unsigned int word_len = (unsigned int)strlen(word);
    float w30 = font_atlas_measure_width(&atlas, word, word_len, 30.0f);
    float w60 = font_atlas_measure_width(&atlas, word, word_len, 60.0f);
    ASSERT_FLOAT_EQ(w30 * 2.0f, w60, 0.05f, "measured width should scale linearly with font size");

    // Auto-fit keeps strings that already fit and shrinks strings that overflow
    ASSERT_FLOAT_EQ(
        40.0f, font_atlas_fit_size(&atlas, word, word_len, w60 * 2.0f, 40.0f, 16.0f), 1e-4f,
        "fitting string keeps desired size"
    );
    float target_max = w60 * 0.5f;
    float fitted = font_atlas_fit_size(&atlas, word, word_len, target_max, 60.0f, 16.0f);
    ASSERT(fitted < 60.0f && fitted >= 16.0f, "overflowing string shrinks within [min_size, desired_size)");
    ASSERT(
        font_atlas_measure_width(&atlas, word, word_len, fitted) <= target_max + 0.5f,
        "fitted size must satisfy max_width"
    );

    // Chunked quad emission (max_quads=3) must match single-pass emission identically
    const char* phrase = "Hyv\xC3\xA4 ly\xC3\xB6nti!"; // Hyvä lyönti!
    unsigned int phrase_len = (unsigned int)strlen(phrase);
    FontQuad single_quads[64];
    unsigned int pos1 = 0;
    float cx1 = 100.0f;
    int n1 = font_atlas_layout_chunk(&atlas, phrase, phrase_len, 200.0f, 40.0f, &pos1, &cx1, single_quads, 64);
    ASSERT_EQ((int)phrase_len, (int)pos1, "single pass consumes full string");
    ASSERT_EQ(11, n1, "11 visible glyphs emitted (1 space skipped)");

    FontQuad chunked_quads[64];
    unsigned int pos2 = 0;
    float cx2 = 100.0f;
    int n2 = 0;
    while (pos2 < phrase_len) {
        int c = font_atlas_layout_chunk(&atlas, phrase, phrase_len, 200.0f, 40.0f, &pos2, &cx2, chunked_quads + n2, 3);
        n2 += c;
    }
    ASSERT_EQ(n1, n2, "chunked layout emits identical quad count");
    ASSERT_FLOAT_EQ(cx1, cx2, 1e-4f, "chunked layout finishes at identical cursor_x");
    for (int i = 0; i < n1; i++) {
        ASSERT_FLOAT_EQ(single_quads[i].x0, chunked_quads[i].x0, 1e-4f, "quad x0 matches across chunking");
        ASSERT_FLOAT_EQ(single_quads[i].y0, chunked_quads[i].y0, 1e-4f, "quad y0 matches across chunking");
        ASSERT_FLOAT_EQ(single_quads[i].u0, chunked_quads[i].u0, 1e-4f, "quad u0 matches across chunking");
    }

    // Vertical cap-height centering: uppercase 'H' visual midpoint must sit at y + 0.5 * size
    {
        FontQuad h_quads[4];
        unsigned int hpos = 0;
        float hcx = 50.0f;
        int hn = font_atlas_layout_chunk(&atlas, "H", 1, 200.0f, 40.0f, &hpos, &hcx, h_quads, 4);
        ASSERT_EQ(1, hn, "'H' emits a single quad");
        float h_mid_y = (h_quads[0].y0 + h_quads[0].y1) * 0.5f;
        ASSERT_FLOAT_EQ(220.0f, h_mid_y, 0.5f, "uppercase 'H' visual midpoint must align to y + 0.5 * size");
    }

    return TEST_PASSED;
}

int test_text_layout_wrap_paragraphs_and_utf8_breaks(void)
{
    FontAtlas atlas;
    ASSERT_EQ(0, load_test_atlas(&atlas), "atlas loads for wrapping");

    const char* multi = "Ensimm\xC3\xA4inen kappale jatkuu.\n\nToinen kappale.";
    TextLine lines[16];
    int count = text_layout_wrap(&atlas, multi, 1200.0f, 28.0f, lines, 16);
    ASSERT_EQ(3, count, "two short paragraphs separated by \\n\\n should produce 3 lines (middle empty)");
    ASSERT_EQ(0, (int)lines[1].length, "paragraph break should emit an empty line");

    // Force mid-word UTF-8-safe breaks on a long Nordic word
    const char* long_word = "Kotiutuskilpailuj\xC3\xA4rjestys\xC3\xA4\xC3\xA4\xC3\xB6\xC3\xB6";
    TextLine broken[32];
    int bcount = text_layout_wrap(&atlas, long_word, 160.0f, 28.0f, broken, 32);
    ASSERT(bcount >= 3, "long word should wrap into multiple lines");

    char reconstructed[256] = {0};
    size_t out_pos = 0;
    for (int i = 0; i < bcount; i++) {
        ASSERT(broken[i].length > 0, "broken line must be non-empty");
        ASSERT(broken[i].width <= 160.5f, "broken line must fit within max_width");

        char slice[128];
        ASSERT(broken[i].length < sizeof(slice), "slice fits buffer");
        memcpy(slice, long_word + broken[i].start, broken[i].length);
        slice[broken[i].length] = '\0';
        ASSERT_EQ(1, utf8_is_valid(slice), "mid-word break must never split a multi-byte UTF-8 character");

        memcpy(reconstructed + out_pos, slice, broken[i].length);
        out_pos += broken[i].length;
    }
    reconstructed[out_pos] = '\0';
    ASSERT_STR_EQ(long_word, reconstructed, "wrapped chunks must reconstruct original word verbatim");

    return TEST_PASSED;
}

int test_i18n_completeness_and_glyph_coverage(void)
{
    FontAtlas atlas;
    ASSERT_EQ(0, load_test_atlas(&atlas), "atlas loads for i18n check");

    // Default language is Finnish; toggle and CLI parsing work cleanly
    i18n_set_language(LANG_FI);
    ASSERT_EQ((int)LANG_FI, (int)i18n_get_language(), "default language is Finnish");
    i18n_toggle_language();
    ASSERT_EQ((int)LANG_EN, (int)i18n_get_language(), "toggle switches to English");
    i18n_toggle_language();
    ASSERT_EQ((int)LANG_FI, (int)i18n_get_language(), "second toggle returns to Finnish");

    Language parsed = LANG_EN;
    ASSERT_EQ(1, i18n_parse_language("fi", &parsed), "parses lowercase fi");
    ASSERT_EQ((int)LANG_FI, (int)parsed, "fi maps to LANG_FI");
    ASSERT_EQ(1, i18n_parse_language("EN", &parsed), "parses uppercase EN");
    ASSERT_EQ((int)LANG_EN, (int)parsed, "EN maps to LANG_EN");
    ASSERT_EQ(0, i18n_parse_language("sv", &parsed), "rejects unsupported language");
    ASSERT_EQ(0, i18n_parse_language("", &parsed), "rejects empty string");

    // Every string in every language must be non-empty, valid UTF-8, and 100% covered by the font atlas
    for (int lang = 0; lang < LANG_COUNT; lang++) {
        for (int id = 0; id < STR_COUNT; id++) {
            const char* s = i18n_get_for((Language)lang, (StringId)id);
            ASSERT(s != NULL && s[0] != '\0', "every StringId must be non-empty in every language");
            ASSERT_EQ(1, utf8_is_valid(s), "every localized string must be valid UTF-8");

            unsigned int len = (unsigned int)strlen(s);
            unsigned int pos = 0;
            while (pos < len) {
                uint32_t cp = utf8_next_codepoint(s, len, &pos);
                if (cp == '\n') continue;
                if (!font_atlas_has_codepoint(&atlas, cp)) {
                    printf("    MISSING GLYPH U+%04X in lang=%d string_id=%d: %s\n", cp, lang, id, s);
                    return TEST_FAILED;
                }
            }
        }
    }

    // Verify all team and player names in data/teams.xml are valid UTF-8 and 100% covered by the font atlas
    StateInfo state;
    memset(&state, 0, sizeof(state));
    ASSERT_EQ(0, fill_player_data(&state, "data/teams.xml"), "data/teams.xml should parse cleanly with UTF-8");
    ASSERT(state.num_teams >= 8, "expected at least 8 teams in data/teams.xml");

    for (int t = 0; t < state.num_teams; t++) {
        const char* tname = state.team_data[t].name;
        ASSERT_EQ(1, utf8_is_valid(tname), "team name must be valid UTF-8");
        unsigned int tlen = (unsigned int)strlen(tname);
        unsigned int tpos = 0;
        while (tpos < tlen) {
            uint32_t cp = utf8_next_codepoint(tname, tlen, &tpos);
            ASSERT_EQ(1, font_atlas_has_codepoint(&atlas, cp), "every team name glyph must exist in atlas");
        }
        for (int p = 0; p < state.team_data[t].num_players; p++) {
            const char* pname = state.team_data[t].players[p].name;
            ASSERT_EQ(1, utf8_is_valid(pname), "player name must be valid UTF-8");
            unsigned int plen = (unsigned int)strlen(pname);
            unsigned int ppos = 0;
            while (ppos < plen) {
                uint32_t cp = utf8_next_codepoint(pname, plen, &ppos);
                ASSERT_EQ(1, font_atlas_has_codepoint(&atlas, cp), "every player name glyph must exist in atlas");
            }
        }
    }
    clean_player_data(&state);

    return TEST_PASSED;
}

int test_ui_layout_bounds_finnish_and_english(void)
{
    FontAtlas atlas;
    ASSERT_EQ(0, load_test_atlas(&atlas), "atlas loads for layout proof");

    StateInfo state;
    memset(&state, 0, sizeof(state));
    ASSERT_EQ(0, fill_player_data(&state, "data/teams.xml"), "teams.xml loads for worst-case name measurements");

    // Find widest team name and widest player name across the real roster
    const char* widest_team = state.team_data[0].name;
    float widest_team_w = 0.0f;
    const char* widest_player = state.team_data[0].players[0].name;
    float widest_player_w = 0.0f;
    for (int t = 0; t < state.num_teams; t++) {
        float tw = font_atlas_measure_width(
            &atlas, state.team_data[t].name, (unsigned int)strlen(state.team_data[t].name), 40.0f
        );
        if (tw > widest_team_w) {
            widest_team_w = tw;
            widest_team = state.team_data[t].name;
        }
        for (int p = 0; p < state.team_data[t].num_players; p++) {
            const char* pn = state.team_data[t].players[p].name;
            float pw = font_atlas_measure_width(&atlas, pn, (unsigned int)strlen(pn), 40.0f);
            if (pw > widest_player_w) {
                widest_player_w = pw;
                widest_player = pn;
            }
        }
    }

    for (int lang = 0; lang < LANG_COUNT; lang++) {
        Language L = (Language)lang;

        // 1. Front menu: all 5 items + dynamic arrow must stay clear of the Batter (x<=624) and Catcher (x>=1324.8) art
        const StringId front_ids[5] = {STR_MENU_PLAY, STR_MENU_CUP, STR_MENU_HELP, STR_MENU_LANGUAGE, STR_MENU_QUIT};
        const float front_size = 52.0f;
        const float center_x = VIRTUAL_WIDTH * 0.5f;
        float max_front_w = 0.0f;
        for (int i = 0; i < 5; i++) {
            const char* s = i18n_get_for(L, front_ids[i]);
            float w = font_atlas_measure_width(&atlas, s, (unsigned int)strlen(s), front_size);
            if (w > max_front_w) max_front_w = w;
        }
        float front_left = center_x - max_front_w * 0.5f;
        float front_arrow_right = center_x + max_front_w * 0.5f + 30.0f + 70.0f;
        ASSERT(front_left >= 624.0f, "front menu text must clear left batter artwork");
        ASSERT(front_arrow_right <= 1324.8f, "front menu arrow must clear right catcher artwork");

        KeyBindings defaults;
        key_config_set_defaults(&defaults);
        char dir_buf[64];
        char hint_buf[192];
        key_config_format_directions(&defaults.pads[0], L, 1, dir_buf, sizeof(dir_buf));
        snprintf(
            hint_buf, sizeof(hint_buf), i18n_get_for(L, STR_MENU_KEY_HINT_FMT), dir_buf,
            key_config_key_label(defaults.pads[0].action, L), key_config_key_label(defaults.pads[0].second_action, L)
        );
        float hint_w = font_atlas_measure_width(&atlas, hint_buf, (unsigned int)strlen(hint_buf), 24.0f);
        const char* ver_label = "v" PNB_VERSION;
        float ver_w = font_atlas_measure_width(&atlas, ver_label, (unsigned int)strlen(ver_label), 24.0f);
        ASSERT(
            center_x + hint_w * 0.5f + 40.0f <= VIRTUAL_WIDTH - 40.0f - ver_w,
            "front menu key hint clears bottom-right version badge"
        );

        // 2. Help menu: controls page (page 0) and all 5 prose pages fit above footer (y < 970)
        float ctrl_y = VIRTUAL_HEIGHT * 0.08f + 48.0f + 55.0f;
        for (int pad = 0; pad < HUMAN_PAD_COUNT; pad++) {
            ctrl_y += 36.0f + 14.0f + 5.0f * 40.0f + 36.0f;
        }
        ctrl_y += 40.0f; // shared pause row
        ASSERT(ctrl_y <= VIRTUAL_HEIGHT * 0.90f, "help controls page fits above footer");

        const StringId help_bodies[5] = {
            STR_HELP_BATTING_BODY, STR_HELP_RUNNING_BODY, STR_HELP_PITCHING_BODY, STR_HELP_FIELDING_BODY,
            STR_HELP_ABOUT_BODY
        };
        const float help_block_w = VIRTUAL_WIDTH * 0.84f;
        const float help_start_y = VIRTUAL_HEIGHT * 0.08f + 48.0f + 55.0f;
        const float help_line_spacing = 40.0f;
        for (int p = 0; p < 5; p++) {
            TextLine lines[64];
            int n = text_layout_wrap(&atlas, i18n_get_for(L, help_bodies[p]), help_block_w, 28.0f, lines, 64);
            ASSERT(n > 0 && n < 64, "help page wraps cleanly");
            float bottom_y = help_start_y + (float)n * help_line_spacing;
            if (bottom_y > VIRTUAL_HEIGHT * 0.90f) {
                printf(
                    "    HELP OVERFLOW lang=%d page=%d bottom_y=%.1f (limit %.1f)\n", lang, p + 1, bottom_y,
                    VIRTUAL_HEIGHT * 0.90f
                );
                return TEST_FAILED;
            }
        }

        // 3. HUD: announcements, prompts, pause cue, batter info, and worst-case 2-digit stats must never collide
        const float info_x = 152.0f;
        const float batter_stats_x = 505.0f;
        const float batter_name_max_w = batter_stats_x - info_x - 20.0f;
        const float inning_x = 630.0f;
        const float info_max_w = inning_x - info_x - 24.0f;
        const float balls_x = 840.0f;
        const float strikes_x = 1020.0f;
        const float runs_x = 1200.0f;
        const float meter_x = 1465.0f;
        const float info_font = 36.0f;
        const float stats_font = 32.0f;

        ASSERT(info_x + info_max_w + 20.0f <= inning_x, "HUD info column must strictly clear inning column");

        const StringId hud_msgs[] = {STR_HUD_OUT,           STR_HUD_WOUNDED,          STR_HUD_RUN,
                                     STR_HUD_FOUL,          STR_HUD_STRIKE,           STR_HUD_BALL,
                                     STR_HUD_INNING_ENDING, STR_HUD_NEXT_PAIR,        STR_HUD_TWO_RUNS,
                                     STR_HUD_DECISIVE_RUN,  STR_HUD_FREE_WALK_PROMPT, STR_HUD_THROW_TO_BASE};
        for (size_t i = 0; i < sizeof(hud_msgs) / sizeof(hud_msgs[0]); i++) {
            const char* m = i18n_get_for(L, hud_msgs[i]);
            float w = font_atlas_measure_width(&atlas, m, (unsigned int)strlen(m), info_font);
            ASSERT(w <= info_max_w, "every HUD announcement and prompt must fit info zone without shrinking");
        }

        // Stacked wide-HUD cues (free-walk key line and batter-choice caption) must clear their next column
        // under draw_hud_text_fit's [18..22] px range even for the widest keyboard pad (Player 2).
        for (int pad = 0; pad < HUMAN_PAD_COUNT; pad++) {
            char cue_buf[96];
            snprintf(
                cue_buf, sizeof(cue_buf), "(%s / %s)", key_config_key_label(defaults.pads[pad].action, L),
                key_config_key_label(defaults.pads[pad].second_action, L)
            );
            float walk_fit =
                font_atlas_fit_size(&atlas, cue_buf, (unsigned int)strlen(cue_buf), info_max_w, 22.0f, 18.0f);
            ASSERT(
                font_atlas_measure_width(&atlas, cue_buf, (unsigned int)strlen(cue_buf), walk_fit) <= info_max_w,
                "wide HUD free-walk key caption clears inning column"
            );
            snprintf(
                cue_buf, sizeof(cue_buf), i18n_get_for(L, STR_HUD_CHOOSE_BATTER_FMT),
                key_config_key_label(defaults.pads[pad].action, L),
                key_config_key_label(defaults.pads[pad].second_action, L)
            );
            float bat_fit =
                font_atlas_fit_size(&atlas, cue_buf, (unsigned int)strlen(cue_buf), batter_name_max_w, 22.0f, 18.0f);
            ASSERT(
                font_atlas_measure_width(&atlas, cue_buf, (unsigned int)strlen(cue_buf), bat_fit) <= batter_name_max_w,
                "wide HUD batter-choice caption clears batter stats column"
            );
        }

        char buf[192];
        snprintf(buf, sizeof(buf), "9. %s", widest_player);
        float pname_w = font_atlas_measure_width(&atlas, buf, (unsigned int)strlen(buf), info_font);
        ASSERT(pname_w <= batter_name_max_w, "widest numbered roster player name clears batter stats column");

        snprintf(buf, sizeof(buf), i18n_get_for(L, STR_HUD_PLAYER_STATS_FMT), 5, 5);
        float pstats_end =
            batter_stats_x + font_atlas_measure_width(&atlas, buf, (unsigned int)strlen(buf), stats_font);
        ASSERT(pstats_end + 16.0f <= inning_x, "HUD player stats S5 P5 / N5 V5 must clear inning column");

        // Stats cluster: phase over Inning/Pair (630) -> Balls (840) -> Strikes (1020) -> Runs (1200) -> Meter
        // (1465). The phase caption (22 px) and the inning or pair under it (30 px) fit without shrinking.
        const float phase_col_w = (balls_x - 20.0f) - inning_x;
        const float phase_caption_font = 22.0f;
        const float phase_detail_font = 30.0f;
        for (int kind = MATCH_PHASE_FIRST_PERIOD; kind <= MATCH_PHASE_HOMERUN_CONTEST; kind++) {
            const char* name = match_phase_name((MatchPhaseKind)kind, L);
            ASSERT(
                font_atlas_measure_width(&atlas, name, (unsigned int)strlen(name), phase_caption_font) <= phase_col_w,
                "HUD phase caption fits its column"
            );
        }
        snprintf(buf, sizeof(buf), i18n_get_for(L, STR_PHASE_CONTEST_ROUND_FMT), 12);
        ASSERT(
            font_atlas_measure_width(&atlas, buf, (unsigned int)strlen(buf), phase_caption_font) <= phase_col_w,
            "HUD contest round caption fits its column"
        );
        snprintf(buf, sizeof(buf), i18n_get_for(L, STR_HUD_INNING_FMT), 9);
        ASSERT(
            font_atlas_measure_width(&atlas, buf, (unsigned int)strlen(buf), phase_detail_font) <= phase_col_w,
            "HUD inning label fits under the phase caption"
        );
        snprintf(buf, sizeof(buf), i18n_get_for(L, STR_HUD_PAIR_FMT), 5, 5);
        ASSERT(
            font_atlas_measure_width(&atlas, buf, (unsigned int)strlen(buf), phase_detail_font) <= phase_col_w,
            "HUD homerun contest pair label fits under the phase caption"
        );

        snprintf(buf, sizeof(buf), i18n_get_for(L, STR_HUD_BALLS_FMT), 12);
        float ball_end = balls_x + font_atlas_measure_width(&atlas, buf, (unsigned int)strlen(buf), stats_font);
        ASSERT(ball_end + 16.0f <= strikes_x, "HUD balls label (even 2-digit) must clear strikes label");

        snprintf(buf, sizeof(buf), i18n_get_for(L, STR_HUD_STRIKES_FMT), 3);
        float str_end = strikes_x + font_atlas_measure_width(&atlas, buf, (unsigned int)strlen(buf), stats_font);
        ASSERT(str_end + 16.0f <= runs_x, "HUD strikes label must clear runs label");

        snprintf(buf, sizeof(buf), i18n_get_for(L, STR_HUD_RUNS_FMT), 19, 18);
        float runs_end = runs_x + font_atlas_measure_width(&atlas, buf, (unsigned int)strlen(buf), stats_font);
        ASSERT(runs_end + 16.0f <= meter_x, "HUD 2-digit runs score must clear meter");

        // 4. Cup bracket slot & save slot details fit without overflow
        float bracket_slot_name_max = (VIRTUAL_WIDTH * 0.22f) * 0.65f;
        float widest_team_bracket_w =
            font_atlas_measure_width(&atlas, widest_team, (unsigned int)strlen(widest_team), 24.0f);
        ASSERT(widest_team_bracket_w <= bracket_slot_name_max, "widest team name fits inside cup bracket slot");

        snprintf(buf, sizeof(buf), i18n_get_for(L, STR_CUP_SLOT_NEXT_FMT), 9, widest_team);
        float slot_detail_w = font_atlas_measure_width(&atlas, buf, (unsigned int)strlen(buf), 28.0f);
        ASSERT(
            center_x + slot_detail_w * 0.5f + 40.0f + 58.0f < VIRTUAL_WIDTH - 40.0f,
            "cup save slot detail + dynamic arrow stay inside screen bounds"
        );

        // 5. Homerun contest role column clears right-hand selection arrow at 0.87 * VIRTUAL_WIDTH
        snprintf(buf, sizeof(buf), "5. %s", i18n_get_for(L, STR_ROLE_RUNNER));
        float role_end = VIRTUAL_WIDTH * 0.70f +
                         font_atlas_measure_width(&atlas, buf, (unsigned int)strlen(buf), VIRTUAL_HEIGHT * 0.035f);
        ASSERT(
            role_end + 20.0f <= VIRTUAL_WIDTH * 0.87f,
            "homerun contest role label must clear selection arrow on the right"
        );

        // 6. Batting order subtitle & game-over matchup fit comfortably
        char mirror_label[96];
        snprintf(mirror_label, sizeof(mirror_label), i18n_get_for(L, STR_TEAM_MIRROR_FMT), widest_team, 2);
        ASSERT(
            font_atlas_measure_width(&atlas, mirror_label, (unsigned int)strlen(mirror_label), 52.0f) <
                VIRTUAL_WIDTH - 120.0f,
            "batting order and contest team subtitle fits screen width, even in a mirror match"
        );
        ASSERT(
            font_atlas_measure_width(&atlas, mirror_label, (unsigned int)strlen(mirror_label), 38.0f) <=
                VIRTUAL_WIDTH * 0.36f,
            "hutunkeitto team label fits over its arm without shrinking, even in a mirror match"
        );
        snprintf(buf, sizeof(buf), i18n_get_for(L, STR_GAME_OVER_MATCHUP_FMT), mirror_label, mirror_label);
        ASSERT(
            font_atlas_measure_width(&atlas, buf, (unsigned int)strlen(buf), 36.0f) < VIRTUAL_WIDTH - 120.0f,
            "game over matchup line fits screen width"
        );

        // 7. Period summary titles fit within VIRTUAL_WIDTH - 120 without shrinking
        const StringId summary_titles[] = {
            STR_PERIOD_SUMMARY_P1_TITLE, STR_PERIOD_SUMMARY_SUPER_TITLE, STR_PERIOD_SUMMARY_CONTEST_TITLE
        };
        snprintf(buf, sizeof(buf), i18n_get_for(L, STR_PERIOD_SUMMARY_CONTEST_ROUND_TITLE_FMT), 12);
        ASSERT(
            font_atlas_measure_width(&atlas, buf, (unsigned int)strlen(buf), 60.0f) < VIRTUAL_WIDTH - 120.0f,
            "contest round summary title fits screen width"
        );
        for (size_t i = 0; i < sizeof(summary_titles) / sizeof(summary_titles[0]); i++) {
            const char* s = i18n_get_for(L, summary_titles[i]);
            ASSERT(
                font_atlas_measure_width(&atlas, s, (unsigned int)strlen(s), 60.0f) < VIRTUAL_WIDTH - 120.0f,
                "period summary title fits screen width"
            );
        }

        // 8. Pause overlay, Game Over headlines, and Cup champion banners fit cleanly without overflow
        const float pause_col_w = 1340.0f * 0.45f;
        for (int pad = 0; pad < HUMAN_PAD_COUNT; pad++) {
            key_config_format_directions(&defaults.pads[pad], L, 1, dir_buf, sizeof(dir_buf));
            snprintf(buf, sizeof(buf), i18n_get_for(L, STR_PAUSE_CTRL_MOVE_FMT), dir_buf);
            ASSERT(
                font_atlas_measure_width(&atlas, buf, (unsigned int)strlen(buf), 25.0f) <= pause_col_w,
                "pause overlay move reminder fits 2-pad column"
            );
            snprintf(
                buf, sizeof(buf), i18n_get_for(L, STR_PAUSE_CTRL_ACTIONS_FMT),
                key_config_key_label(defaults.pads[pad].action, L),
                key_config_key_label(defaults.pads[pad].second_action, L)
            );
            ASSERT(
                font_atlas_measure_width(&atlas, buf, (unsigned int)strlen(buf), 25.0f) <= pause_col_w,
                "pause overlay actions reminder fits 2-pad column"
            );
            snprintf(
                buf, sizeof(buf), i18n_get_for(L, STR_PAUSE_CTRL_STRAFE_FMT),
                key_config_key_label(defaults.pads[pad].strafe_left, L),
                key_config_key_label(defaults.pads[pad].strafe_right, L)
            );
            ASSERT(
                font_atlas_measure_width(&atlas, buf, (unsigned int)strlen(buf), 25.0f) <= pause_col_w,
                "pause overlay strafe reminder fits 2-pad column"
            );
        }

        snprintf(buf, sizeof(buf), i18n_get_for(L, STR_GAME_OVER_TEAM_WINS_FMT), mirror_label);
        ASSERT(
            font_atlas_measure_width(&atlas, buf, (unsigned int)strlen(buf), 64.0f) < VIRTUAL_WIDTH - 120.0f,
            "game over mirror headline fits screen width"
        );
        snprintf(buf, sizeof(buf), i18n_get_for(L, STR_CUP_CHAMPION_BANNER_FMT), widest_team);
        ASSERT(
            font_atlas_measure_width(&atlas, buf, (unsigned int)strlen(buf), 40.0f) <= 520.0f,
            "cup bracket champion banner fits inside banner width"
        );
        // Verify champion banner (y=847.8..935.8, x=680..1240) clears lower SF slots (bottom 826.8) and QF slots
        // (553..1367)
        float sf_bottom_with_frame = (1.0f - (-0.4f)) / 2.0f * VIRTUAL_HEIGHT + (VIRTUAL_HEIGHT * 0.12f) * 0.5f + 6.0f;
        float banner_top_with_frame = VIRTUAL_HEIGHT * 0.785f - 3.0f;
        ASSERT(banner_top_with_frame > sf_bottom_with_frame, "cup champion banner clears semi-final slots vertically");
        ASSERT(VIRTUAL_HEIGHT * 0.785f + 88.0f + 3.0f < VIRTUAL_HEIGHT * 0.93f, "cup champion banner clears footer");
    }

    clean_player_data(&state);
    return TEST_PASSED;
}
