#include "test_helpers.h"
#include "all_unit.h"
#include "key_config.h"
#include "text_layout.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int load_font_atlas_for_keys(FontAtlas* atlas)
{
    return font_atlas_load(atlas, "data/fonts/LiberationSerif-Regular.ttf", NULL);
}

int test_key_config_defaults_and_file_match(void)
{
    KeyBindings defaults;
    key_config_set_defaults(&defaults);

    ASSERT_EQ(PHYS_KEY_UP, defaults.pads[0].up, "P1 default up is Up");
    ASSERT_EQ(PHYS_KEY_DOWN, defaults.pads[0].down, "P1 default down is Down");
    ASSERT_EQ(PHYS_KEY_LEFT, defaults.pads[0].left, "P1 default left is Left");
    ASSERT_EQ(PHYS_KEY_RIGHT, defaults.pads[0].right, "P1 default right is Right");
    ASSERT_EQ(PHYS_KEY_ENTER, defaults.pads[0].action, "P1 default action is Enter");
    ASSERT_EQ(PHYS_KEY_RIGHT_SHIFT, defaults.pads[0].second_action, "P1 default second_action is RightShift");
    ASSERT_EQ(PHYS_KEY_COMMA, defaults.pads[0].strafe_left, "P1 default strafe_left is Comma");
    ASSERT_EQ(PHYS_KEY_PERIOD, defaults.pads[0].strafe_right, "P1 default strafe_right is Period");

    ASSERT_EQ(PHYS_KEY_W, defaults.pads[1].up, "P2 default up is W");
    ASSERT_EQ(PHYS_KEY_S, defaults.pads[1].down, "P2 default down is S");
    ASSERT_EQ(PHYS_KEY_A, defaults.pads[1].left, "P2 default left is A");
    ASSERT_EQ(PHYS_KEY_D, defaults.pads[1].right, "P2 default right is D");
    ASSERT_EQ(PHYS_KEY_SPACE, defaults.pads[1].action, "P2 default action is Space");
    ASSERT_EQ(PHYS_KEY_LEFT_SHIFT, defaults.pads[1].second_action, "P2 default second_action is LeftShift");
    ASSERT_EQ(PHYS_KEY_Q, defaults.pads[1].strafe_left, "P2 default strafe_left is Q");
    ASSERT_EQ(PHYS_KEY_E, defaults.pads[1].strafe_right, "P2 default strafe_right is E");
    ASSERT_EQ(PHYS_KEY_ESCAPE, defaults.pause, "shared pause default is Escape");

    // The shipped data/controls.cfg must parse cleanly with zero ignored lines and match built-in defaults.
    KeyBindings from_file;
    int bad = key_config_load_file("data/controls.cfg", &from_file);
    ASSERT_EQ(0, bad, "shipped data/controls.cfg parses with 0 invalid lines");
    ASSERT_EQ(0, memcmp(&defaults, &from_file, sizeof(KeyBindings)), "data/controls.cfg matches built-in defaults");

    return TEST_PASSED;
}

int test_key_config_parse_overrides_and_fallbacks(void)
{
    KeyBindings cfg;
    key_config_set_defaults(&cfg);

    const char* custom_cfg = "# Comment line\n"
                             "  ; Semicolon comment\n"
                             "[player1]\n"
                             "action = return # inline comment\n"
                             "second_action = rshift\n"
                             "strafe_left = ,\n"
                             "strafe_right = .\n"
                             "up = I\n"
                             "down = K\n"
                             "left = J\n"
                             "right = L\n"
                             "unknown_field = X\n"
                             "[player2]\n"
                             "action = Tab\n"
                             "strafe_left = NotAKey\n"
                             "[global]\n"
                             "pause = P\n"
                             "malformed line without equals\n";

    int bad = key_config_parse_string(custom_cfg, &cfg);
    ASSERT_EQ(3, bad, "counts unknown field, unknown key value, and malformed line");

    ASSERT_EQ(PHYS_KEY_I, cfg.pads[0].up, "P1 up overridden to I");
    ASSERT_EQ(PHYS_KEY_K, cfg.pads[0].down, "P1 down overridden to K");
    ASSERT_EQ(PHYS_KEY_J, cfg.pads[0].left, "P1 left overridden to J");
    ASSERT_EQ(PHYS_KEY_L, cfg.pads[0].right, "P1 right overridden to L");
    ASSERT_EQ(PHYS_KEY_ENTER, cfg.pads[0].action, "Return alias resolves to Enter");
    ASSERT_EQ(PHYS_KEY_RIGHT_SHIFT, cfg.pads[0].second_action, "rshift alias resolves to RightShift");
    ASSERT_EQ(PHYS_KEY_COMMA, cfg.pads[0].strafe_left, "',' symbol resolves to Comma");
    ASSERT_EQ(PHYS_KEY_PERIOD, cfg.pads[0].strafe_right, "'.' symbol resolves to Period");

    ASSERT_EQ(PHYS_KEY_TAB, cfg.pads[1].action, "P2 action overridden to Tab");
    ASSERT_EQ(PHYS_KEY_Q, cfg.pads[1].strafe_left, "invalid key value preserves previous default Q");
    ASSERT_EQ(PHYS_KEY_P, cfg.pause, "global pause overridden to P");

    // Missing file cleanly falls back to built-in defaults.
    KeyBindings defaults;
    key_config_set_defaults(&defaults);
    KeyBindings missing;
    int missing_bad = key_config_load_file("data/does_not_exist_controls.cfg", &missing);
    ASSERT_EQ(0, missing_bad, "missing controls.cfg falls back quietly");
    ASSERT_EQ(0, memcmp(&defaults, &missing, sizeof(KeyBindings)), "missing file yields built-in defaults");

    return TEST_PASSED;
}

int test_key_config_labels_and_directions_format(void)
{
    FontAtlas atlas;
    ASSERT_EQ(0, load_font_atlas_for_keys(&atlas), "font atlas loads for key label glyph check");

    for (int lang = 0; lang < LANG_COUNT; lang++) {
        for (int k = 0; k < PHYS_KEY_COUNT; k++) {
            const char* label = key_config_key_label((PhysicalKey)k, (Language)lang);
            ASSERT_NOT_NULL(label, "key label is never NULL");
            ASSERT(label[0] != '\0', "key label is never empty");

            ASSERT(utf8_is_valid(label), "key label is valid UTF-8");
            unsigned int pos = 0;
            unsigned int len = (unsigned int)strlen(label);
            while (pos < len) {
                uint32_t cp = utf8_next_codepoint(label, len, &pos);
                ASSERT(font_atlas_has_codepoint(&atlas, cp), "key label glyph is baked in font atlas");
            }
        }
    }

    KeyBindings defaults;
    key_config_set_defaults(&defaults);
    char buf[64];

    key_config_format_directions(&defaults.pads[0], LANG_FI, 0, buf, sizeof(buf));
    ASSERT_STR_EQ("Nuolinäppäimet", buf, "FI full arrow directions");
    key_config_format_directions(&defaults.pads[0], LANG_FI, 1, buf, sizeof(buf));
    ASSERT_STR_EQ("Nuolet", buf, "FI compact arrow directions");
    key_config_format_directions(&defaults.pads[0], LANG_EN, 0, buf, sizeof(buf));
    ASSERT_STR_EQ("Arrow keys", buf, "EN full arrow directions");
    key_config_format_directions(&defaults.pads[0], LANG_EN, 1, buf, sizeof(buf));
    ASSERT_STR_EQ("Arrows", buf, "EN compact arrow directions");

    key_config_format_directions(&defaults.pads[1], LANG_FI, 0, buf, sizeof(buf));
    ASSERT_STR_EQ("W, A, S, D", buf, "custom/WASD directions format as W, A, S, D");
    key_config_format_directions(&defaults.pads[1], LANG_EN, 1, buf, sizeof(buf));
    ASSERT_STR_EQ("W, A, S, D", buf, "compact WASD directions format as W, A, S, D");

    return TEST_PASSED;
}
