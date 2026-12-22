#include "all_contracts.h"
#include "test_bodies.h"
#include "test_frames.h"
#include "batting_order_menu.h"
#include "clubs_menu.h"
#include "contest_line_up_menu.h"
#include "font.h"
#include "controls_menu.h"
#include "fill_player_data.h"
#include "front_menu.h"
#include "game_over_menu.h"
#include "game_screen.h"
#include "help_menu.h"
#include "hutunkeitto_menu.h"
#include "display.h"
#include "i18n.h"
#include "input_profile.h"
#include "input_router.h"
#include "key_config.h"
#include "kit_atlas.h"
#include "matchup_menu.h"
#include "menu_inputs.h"
#include "menu_types.h"
#include "period_summary_menu.h"
#include "season_hub_menu.h"
#include "raw_input.h"
#include "scenario_builder.h"
#include "season.h"
#include "season_ceremony_menu.h"
#include "season_menu.h"
#include "season_slots_menu.h"
#include "state_validator.h"
#include "season_entry_menu.h"
#include "season_pick_menu.h"
#include "season_setup_menu.h"
#include "side_select_menu.h"
#include "test_helpers.h"
#include "ui_keyboard.h"
#include "version.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

// Every menu screen, one at a time: what its controls do under each device, and the grammar they share. How the
// screens chain into flows is test_menu_flows.c's.

// A new match's setup, as the router opens one: the first two clubs, roster orders, two innings a period.
static GameSetup new_match_setup(GameMode mode, TeamControlMode c1, TeamControlMode c2)
{
    GameSetup setup;
    memset(&setup, 0, sizeof(setup));
    setup.game_mode = mode;
    setup.teams[0].club = 0;
    setup.teams[1].club = 1;
    setup.teams[0].control = c1;
    setup.teams[1].control = c2;
    for (int t = 0; t < 2; t++) {
        for (int i = 0; i < PLAYERS_IN_TEAM + JOKER_COUNT; i++)
            setup.teams[t].batting_order[i] = i;
        memset(setup.teams[t].contest_line_up, -1, sizeof(setup.teams[t].contest_line_up));
    }
    setup.half_innings_in_period = 4;
    setup.contest_pairs = 5;
    return setup;
}

// =============================================================================
// Front
// =============================================================================

static int rects_overlap(UiRect a, UiRect b)
{
    return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
}

// On a phone in the hand, sideways or upright and in either language, every front-menu item is a finger's size, holds
// its words no smaller than their floor, lies inside the frame clear of the others, and takes a tap at its centre. On
// a 1080p desktop, in either language, the items are where they have always been.
int test_front_menu_lays_out_for_the_screen(void)
{
    init_font(); // the glyph metrics; headless, the texture is a stub
    static const StringId LABELS[FRONT_ITEM_COUNT] = {
        STR_MENU_PLAY,     STR_MENU_SEASON, STR_MENU_HOMERUN_CONTEST, STR_MENU_CLUBS,
        STR_MENU_CONTROLS, STR_MENU_HELP,   STR_MENU_LANGUAGE,        STR_MENU_QUIT,
    };
    const UiFrame phones[] = {
        test_frame(2424, 1080, 2.625f, UI_POINTER_COARSE), // a Pixel 9a held sideways
        test_frame(1080, 2424, 2.625f, UI_POINTER_COARSE), // and upright
    };
    KeyStates ks;
    memset(&ks, 0, sizeof(ks));
    for (int lang = 0; lang < LANG_COUNT; lang++) {
        const Language L = (Language)lang;
        for (size_t p = 0; p < sizeof(phones) / sizeof(phones[0]); p++) {
            const UiFrame* ui = &phones[p];
            for (int i = 0; i < FRONT_ITEM_COUNT; i++) {
                const UiRect r = front_menu_item_rect(ui, L, (FrontItem)i);
                const float side = r.w < r.h ? r.w : r.h;
                ASSERT(side >= ui->metrics.target_floor - 1e-3f, "every item is a finger's size");
                ASSERT(
                    r.x >= ui->rect.x && r.x + r.w <= ui->rect.x + ui->rect.w && r.y >= ui->rect.y &&
                        r.y + r.h <= ui->rect.y + ui->rect.h,
                    "every item lies inside the frame"
                );
                const UiTextSize size = i < 4 ? ui_text_size(&ui->metrics, UI_TEXT_BODY, 40.0f)
                                              : ui_text_size(&ui->metrics, UI_TEXT_LABEL, 30.0f);
                const char* label = i18n_get(L, LABELS[i]);
                ASSERT(
                    get_text_width_2d(label, (unsigned int)strlen(label), ui_text_fitted(size, size.least)) +
                            UI_BUTTON_TEXT_INSET <=
                        r.w + 1e-3f,
                    "every item holds its words, shrunk no further than their floor"
                );
                for (int j = i + 1; j < FRONT_ITEM_COUNT; j++) {
                    ASSERT(!rects_overlap(r, front_menu_item_rect(ui, L, (FrontItem)j)), "no item covers another");
                }
                FrontMenuState st;
                init_front_menu_state(&st);
                const float cx = r.x + r.w * 0.5f;
                const float cy = r.y + r.h * 0.5f;
                const PointerState tap = {
                    .active = 1,
                    .clicked = 1,
                    .kind = POINTER_KIND_TOUCH,
                    .x = cx,
                    .y = cy,
                    .start_x = cx,
                    .start_y = cy,
                };
                Language tap_lang = L;
                update_front_menu(&st, &ks, &tap, ui, &tap_lang);
                ASSERT_EQ(i, (int)front_menu_chosen(&st), "a tap at an item's centre chooses it");
            }
        }
    }

    // Rows of utilities are full: as many share the first row as divide the four evenly.
    for (size_t p = 0; p < sizeof(phones) / sizeof(phones[0]); p++) {
        const float first_row = front_menu_item_rect(&phones[p], LANG_FI, FRONT_ITEM_CONTROLS).y;
        int per_row = 0;
        for (int i = FRONT_ITEM_CONTROLS; i < FRONT_ITEM_COUNT; i++) {
            per_row += front_menu_item_rect(&phones[p], LANG_FI, (FrontItem)i).y == first_row;
        }
        ASSERT(4 % per_row == 0, "utilities fill their rows");
    }

    // The desktop's places, as drawn since 1.6rc1, in either language.
    const UiFrame* desk = test_desktop_frame();
    for (int lang = 0; lang < LANG_COUNT; lang++) {
        const Language L = (Language)lang;
        const UiRect play = front_menu_item_rect(desk, L, FRONT_ITEM_PLAY);
        const UiRect clubs = front_menu_item_rect(desk, L, FRONT_ITEM_CLUBS);
        const UiRect help = front_menu_item_rect(desk, L, FRONT_ITEM_HELP);
        const UiRect quit = front_menu_item_rect(desk, L, FRONT_ITEM_QUIT);
        ASSERT(play.x == 700.0f && play.y == 286.0f && play.w == 520.0f && play.h == 66.0f, "desktop Quick Match");
        ASSERT(clubs.x == 700.0f && clubs.y == 526.0f && clubs.w == 520.0f && clubs.h == 66.0f, "desktop Clubs");
        ASSERT(help.x == 968.0f && help.y == 634.0f && help.w == 252.0f && help.h == 60.0f, "desktop Help");
        ASSERT(quit.x == 968.0f && quit.y == 710.0f && quit.w == 252.0f && quit.h == 60.0f, "desktop Quit");
    }
    // A half-size desktop window, where "Language: English" needs a little more than its cell: the menu widens for it,
    // and the utilities stay two to a row.
    const UiFrame half = test_frame(960, 540, 1.0f, UI_POINTER_FINE);
    const UiRect controls = front_menu_item_rect(&half, LANG_EN, FRONT_ITEM_CONTROLS);
    const UiRect help = front_menu_item_rect(&half, LANG_EN, FRONT_ITEM_HELP);
    ASSERT(help.y == controls.y && help.x > controls.x, "a little more room widens the menu, it does not stack it");

    // A Pixel 9a held sideways in a browser's bars, from roomy down to its lowest (250 CSS px): every item stays inside
    // the safe area. Lower still, where the risen stack cannot fit, the version line still stands whole inside the safe
    // area and clear of every item.
    const char* version_label = "v" PNB_VERSION;
    ResourceManager* rm = resource_manager_init();
    ASSERT_NOT_NULL(rm, "a resource manager for the headless draw");
    for (int css_h = 200; css_h <= 340; css_h += 10) {
        for (int ratio = 0; ratio < 2; ratio++) {
            const float px_per_css = ratio ? 3.0f : 2.625f;
            const ScreenSurface surface = {2424, (int)((float)css_h * px_per_css + 0.5f), px_per_css, {40.0f, 0, 0, 0}};
            const ScreenGeometry design = screen_geometry(surface);
            const ScreenGeometry readable = screen_readable(&design, ui_least_unit(UI_POINTER_COARSE));
            const UiFrame low = ui_frame(&readable, UI_POINTER_COARSE);
            const UiRect safe = low.safe;
            for (int i = 0; i < FRONT_ITEM_COUNT && css_h >= 250; i++) {
                const UiRect r = front_menu_item_rect(&low, LANG_FI, (FrontItem)i);
                ASSERT(
                    r.x >= safe.x && r.y >= safe.y && r.x + r.w <= safe.x + safe.w + 0.01f &&
                        r.y + r.h <= safe.y + safe.h + 0.01f,
                    "every item lies inside the safe area of a low phone"
                );
            }
            FrontMenuState st;
            init_front_menu_state(&st);
            font_audit_reset();
            draw_front_menu(&st, NULL, &low, &readable, LANG_FI, rm);
            const TextAudit* drawn = font_audit();
            int found = 0;
            for (int k = 0; k < drawn->listed; k++) {
                if (strcmp(drawn->boxes[k].words, version_label) != 0) continue;
                found = 1;
                const TextAuditBox* b = &drawn->boxes[k];
                const UiRect v = {b->x0, b->y0, b->x1 - b->x0, b->y1 - b->y0};
                ASSERT(
                    v.x >= safe.x - 0.5f && v.y >= safe.y - 0.5f && v.x + v.w <= safe.x + safe.w + 0.5f &&
                        v.y + v.h <= safe.y + safe.h + 0.5f,
                    "the version line stays inside the safe area of a low phone"
                );
                for (int i = 0; i < FRONT_ITEM_COUNT; i++) {
                    ASSERT(
                        !rects_overlap(v, front_menu_item_rect(&low, LANG_FI, (FrontItem)i)),
                        "the version line stands clear of every item on a low phone"
                    );
                }
            }
            ASSERT(found, "the front menu draws its version line");
        }
    }
    resource_manager_shutdown(rm);
    clean_font();
    return TEST_PASSED;
}

int test_front_menu_navigation_and_language_toggle(void)
{
    Language lang = LANG_FI;

    FrontMenuState st;
    init_front_menu_state(&st);
    ASSERT_EQ(FRONT_ITEM_PLAY, st.focus, "front menu opens on Quick Match");

    KeyStates ks = release_key(0, KEY_2);
    ASSERT_EQ(
        SCREEN_DONE, (int)update_front_menu(&st, &ks, NULL, test_desktop_frame(), &lang), "Action 1 chooses Quick Match"
    );
    ASSERT_EQ(FRONT_ITEM_PLAY, (int)front_menu_chosen(&st), "the choice is the focused item");

    ks = release_key(0, KEY_DOWN);
    update_front_menu(&st, &ks, NULL, test_desktop_frame(), &lang);
    ASSERT_EQ(FRONT_ITEM_SEASON, st.focus, "DOWN moves to Season");
    ks = release_key(0, KEY_DOWN);
    update_front_menu(&st, &ks, NULL, test_desktop_frame(), &lang);
    ASSERT_EQ(FRONT_ITEM_CONTEST, st.focus, "DOWN moves to Home-Run Contest");
    ks = release_key(0, KEY_2);
    ASSERT_EQ(
        SCREEN_DONE, (int)update_front_menu(&st, &ks, NULL, test_desktop_frame(), &lang), "Action 1 chooses the contest"
    );
    ASSERT_EQ(FRONT_ITEM_CONTEST, (int)front_menu_chosen(&st), "the contest is chosen");

    // The menu is a 4 + 2x2 grid navigated spatially, and focus never wraps: nothing lies above Quick Match.
    st.focus = FRONT_ITEM_PLAY;
    ks = release_key(0, KEY_UP);
    ASSERT_EQ(
        SCREEN_STAY, (int)update_front_menu(&st, &ks, NULL, test_desktop_frame(), &lang), "UP stays on the front menu"
    );
    ASSERT_EQ(FRONT_ITEM_PLAY, st.focus, "UP from the top item stays on Quick Match");

    // From Clubs: DOWN reaches Controls, RIGHT crosses to Help, DOWN reaches Quit, LEFT reaches Language.
    st.focus = FRONT_ITEM_CLUBS;
    ks = release_key(0, KEY_DOWN);
    update_front_menu(&st, &ks, NULL, test_desktop_frame(), &lang);
    ASSERT_EQ(FRONT_ITEM_CONTROLS, st.focus, "DOWN from Clubs lands on Controls");
    ks = release_key(0, KEY_RIGHT);
    update_front_menu(&st, &ks, NULL, test_desktop_frame(), &lang);
    ASSERT_EQ(FRONT_ITEM_HELP, st.focus, "RIGHT from Controls crosses to Help");
    ks = release_key(0, KEY_DOWN);
    update_front_menu(&st, &ks, NULL, test_desktop_frame(), &lang);
    ASSERT_EQ(FRONT_ITEM_QUIT, st.focus, "DOWN from Help lands on Quit");
    ks = release_key(0, KEY_DOWN);
    update_front_menu(&st, &ks, NULL, test_desktop_frame(), &lang);
    ASSERT_EQ(FRONT_ITEM_QUIT, st.focus, "DOWN from the bottom row stays: no wrap to the top");
    ks = release_key(0, KEY_LEFT);
    update_front_menu(&st, &ks, NULL, test_desktop_frame(), &lang);
    ASSERT_EQ(FRONT_ITEM_LANGUAGE, st.focus, "LEFT from Quit moves to Language");

    // The language changes in place, both ways.
    ks = release_key(0, KEY_2);
    ASSERT_EQ(
        SCREEN_STAY, (int)update_front_menu(&st, &ks, NULL, test_desktop_frame(), &lang), "Language changes in place"
    );
    ASSERT_EQ(LANG_EN, (int)lang, "Action 1 toggles FI -> EN");
    update_front_menu(&st, &ks, NULL, test_desktop_frame(), &lang);
    ASSERT_EQ(LANG_FI, (int)lang, "Action 1 toggles EN -> FI");

    // Shared screens answer to every human pad: Keyboard 2 or a second gamepad drives the front menu too.
    st.focus = FRONT_ITEM_PLAY;
    ks = release_key(1, KEY_DOWN);
    update_front_menu(&st, &ks, NULL, test_desktop_frame(), &lang);
    ASSERT_EQ(FRONT_ITEM_SEASON, st.focus, "pad 2's DOWN moves the shared front menu");

    // Back reaches the router, which has nowhere to go from the front menu.
    ks = release_key(0, KEY_1);
    ASSERT_EQ(
        SCREEN_BACK, (int)update_front_menu(&st, &ks, NULL, test_desktop_frame(), &lang),
        "Back is reported, the router decides"
    );

    return TEST_PASSED;
}

// =============================================================================
// Matchup and Side Select
// =============================================================================

int test_matchup_lists_choose_their_clubs_and_walk_on_to_side_select(void)
{
    GameSetup setup = new_match_setup(GAME_MODE_NORMAL, CONTROL_AI, CONTROL_AI);
    MatchupState st;
    unsigned int rng = 77u;
    enter_matchup(&st, &setup, 4);
    ASSERT_EQ(0, st.focus, "focus opens on Team 1's list");
    ASSERT_EQ(0, st.clubs[0], "Team 1's list opens on the setup's club");
    ASSERT_EQ(1, st.clubs[1], "Team 2's list opens on the setup's club");

    // A list that chooses keeps Up and Down, and never wraps.
    KeyStates ks = release_key(0, KEY_UP);
    update_matchup_menu(&st, &ks, NULL, test_desktop_frame(), &rng);
    ASSERT_EQ(0, st.clubs[0], "UP at the first club stays: no wrap to the last");
    ASSERT_EQ(0, st.focus, "and focus stays on the list");
    ks = release_key(0, KEY_DOWN);
    for (int i = 0; i < 5; i++)
        update_matchup_menu(&st, &ks, NULL, test_desktop_frame(), &rng);
    ASSERT_EQ(3, st.clubs[0], "DOWN walks the list to its last club and stops there");
    ASSERT_EQ(0, st.focus, "DOWN past the last club never leaves the list");

    // Action 1 on a list moves on to the next thing to set: Team 2's list, then Side Select.
    ks = release_key(0, KEY_2);
    update_matchup_menu(&st, &ks, NULL, test_desktop_frame(), &rng);
    ASSERT_EQ(1, st.focus, "Action 1 on Team 1's list moves to Team 2's");
    ks = release_key(0, KEY_DOWN);
    update_matchup_menu(&st, &ks, NULL, test_desktop_frame(), &rng);
    ASSERT_EQ(2, st.clubs[1], "DOWN on Team 2's list chooses its next club");
    ks = release_key(0, KEY_2);
    update_matchup_menu(&st, &ks, NULL, test_desktop_frame(), &rng);
    const int next_focus = st.focus;

    // The rule pills are ordinary controls: LEFT from Side Select reaches the longest match, Action 1 picks it.
    ks = release_key(0, KEY_LEFT);
    update_matchup_menu(&st, &ks, NULL, test_desktop_frame(), &rng);
    ks = release_key(0, KEY_2);
    update_matchup_menu(&st, &ks, NULL, test_desktop_frame(), &rng);
    ASSERT_EQ(4, st.innings, "the pill beside Side Select is four innings, and Action 1 picks it");
    KeyStates strafe = release_key(0, KEY_MINUS);
    update_matchup_menu(&st, &strafe, NULL, test_desktop_frame(), &rng);
    ASSERT_EQ(2, st.innings, "the tab keys step the rule from anywhere");
    update_matchup_menu(&st, &strafe, NULL, test_desktop_frame(), &rng);
    update_matchup_menu(&st, &strafe, NULL, test_desktop_frame(), &rng);
    ASSERT_EQ(1, st.innings, "and stop at the shortest match: the tab keys never wrap");
    KeyStates strafe_on = release_key(0, KEY_PLUS);
    update_matchup_menu(&st, &strafe_on, NULL, test_desktop_frame(), &rng);
    ASSERT_EQ(2, st.innings, "the other tab key steps back up");

    // Back leaves the screen at once; the router knows where to.
    ks = release_key(0, KEY_1);
    ASSERT_EQ(
        SCREEN_BACK, (int)update_matchup_menu(&st, &ks, NULL, test_desktop_frame(), &rng),
        "Back leaves Matchup from any control"
    );

    // Side Select is the screen's work done; the choice goes into the setup.
    st.focus = next_focus;
    ks = release_key(0, KEY_2);
    ASSERT_EQ(
        SCREEN_DONE, (int)update_matchup_menu(&st, &ks, NULL, test_desktop_frame(), &rng),
        "Action 1 on Side Select finishes"
    );
    finish_matchup(&st, &setup);
    ASSERT_EQ(3, setup.teams[0].club, "Team 1's club reaches the setup");
    ASSERT_EQ(2, setup.teams[1].club, "Team 2's club reaches the setup");
    ASSERT_EQ(4, setup.half_innings_in_period, "two innings a period are four half-innings");

    // A contest's rule is pairs per round: two pills, five pairs unless three are chosen.
    GameSetup contest = new_match_setup(GAME_MODE_HOMERUN_CONTEST, CONTROL_AI, CONTROL_AI);
    enter_matchup(&st, &contest, 4);
    ASSERT_EQ(1, st.contest, "a contest's Matchup sets pairs");
    ASSERT_EQ(5, st.contest_pairs, "five pairs by default");
    update_matchup_menu(&st, &strafe, NULL, test_desktop_frame(), &rng);
    ASSERT_EQ(3, st.contest_pairs, "the tab keys step to three pairs");
    finish_matchup(&st, &contest);
    ASSERT_EQ(3, contest.contest_pairs, "the pairs reach the setup");
    return TEST_PASSED;
}

int test_side_select_seats_each_device_and_routes_the_match(void)
{
    GameSetup setup = new_match_setup(GAME_MODE_NORMAL, CONTROL_AI, CONTROL_AI);
    SideSelectState st;
    InputRouter router;
    input_router_init(&router);
    router.present[INPUT_SRC_KEYBOARD_1] = 1;
    router.present[INPUT_SRC_KEYBOARD_2] = 1;
    router.present[INPUT_SRC_GAMEPAD_0] = 1;
    router.last_active_source = INPUT_SRC_KEYBOARD_1;
    enter_side_select(&st, SIDE_SELECT_CENTER);

    // The device that opened the screen is seated on Team 1, so solo play is one confirm away.
    update_side_select_menu(&st, NULL, &router, test_desktop_frame());
    ASSERT_EQ(SIDE_SELECT_LEFT, (int)st.source_side[INPUT_SRC_KEYBOARD_1], "the navigating Keyboard 1 sits on Team 1");
    ASSERT_EQ(SIDE_SELECT_CENTER, (int)st.source_side[INPUT_SRC_GAMEPAD_0], "Gamepad 0 starts in the middle");

    // A held team cannot be taken; the other one can.
    router_release_src(&router, INPUT_SRC_GAMEPAD_0, KEY_LEFT);
    update_side_select_menu(&st, NULL, &router, test_desktop_frame());
    ASSERT_EQ(SIDE_SELECT_CENTER, (int)st.source_side[INPUT_SRC_GAMEPAD_0], "Gamepad 0 cannot take Team 1");
    router_release_src(&router, INPUT_SRC_GAMEPAD_0, KEY_RIGHT);
    update_side_select_menu(&st, NULL, &router, test_desktop_frame());
    ASSERT_EQ(SIDE_SELECT_RIGHT, (int)st.source_side[INPUT_SRC_GAMEPAD_0], "Gamepad 0 takes Team 2");

    // Any device's Action 2, or the pause key, steps back; when a device presses both, Back wins.
    router_release_src(&router, INPUT_SRC_KEYBOARD_1, KEY_HOME);
    ASSERT_EQ(
        SCREEN_BACK, (int)update_side_select_menu(&st, NULL, &router, test_desktop_frame()), "the pause key steps back"
    );
    router_release_src(&router, INPUT_SRC_GAMEPAD_0, KEY_1);
    router.released[INPUT_SRC_GAMEPAD_0][KEY_2] = 1;
    ASSERT_EQ(
        SCREEN_BACK, (int)update_side_select_menu(&st, NULL, &router, test_desktop_frame()), "Back wins over Action 1"
    );

    // Any device's Action 1 seats the match: Keyboard 1 drives pad 1 (Team 1), Gamepad 0 pad 2 (Team 2).
    router_release_src(&router, INPUT_SRC_KEYBOARD_1, KEY_2);
    ASSERT_EQ(
        SCREEN_DONE, (int)update_side_select_menu(&st, NULL, &router, test_desktop_frame()),
        "Action 1 finishes Side Select"
    );
    finish_side_select(&st, &router, &setup);
    ASSERT_EQ(CONTROL_PLAYER_1, (int)setup.teams[0].control, "Team 1 is played by P1");
    ASSERT_EQ(CONTROL_PLAYER_2, (int)setup.teams[1].control, "Team 2 is played by P2");
    ASSERT_EQ(1, router.routing_active, "the seated devices drive the match's pads");
    ASSERT_EQ(INPUT_SRC_KEYBOARD_1, (int)router.pad_source[0], "pad 1 is Keyboard 1");
    ASSERT_EQ(INPUT_SRC_GAMEPAD_0, (int)router.pad_source[1], "pad 2 is Gamepad 0");

    // A solo human on Team 2 plays as P1, the cobalt player; nobody seated is AI against AI.
    router_release_src(&router, INPUT_SRC_KEYBOARD_1, KEY_RIGHT);
    update_side_select_menu(&st, NULL, &router, test_desktop_frame());
    finish_side_select(&st, &router, &setup);
    ASSERT_EQ(CONTROL_AI, (int)setup.teams[0].control, "an empty Team 1 is the AI's");
    ASSERT_EQ(CONTROL_PLAYER_1, (int)setup.teams[1].control, "a solo human on Team 2 is P1");
    ASSERT_EQ(INPUT_SRC_GAMEPAD_0, (int)router.pad_source[0], "and drives pad 1");
    router_release_src(&router, INPUT_SRC_GAMEPAD_0, KEY_LEFT);
    update_side_select_menu(&st, NULL, &router, test_desktop_frame());
    finish_side_select(&st, &router, &setup);
    ASSERT_EQ(CONTROL_AI, (int)setup.teams[0].control, "nobody seated: AI Team 1");
    ASSERT_EQ(CONTROL_AI, (int)setup.teams[1].control, "nobody seated: AI Team 2");
    ASSERT_EQ(0, router.routing_active, "AI against AI leaves every device free to pause");

    return TEST_PASSED;
}

int test_side_select_on_a_phone_and_with_a_gamepad_plugged_in_and_out(void)
{
    InputRouter router;
    input_router_init(&router);
    router.present[INPUT_SRC_TOUCH] = 1;
    router.last_active_source = INPUT_SRC_TOUCH;
    GameSetup setup = new_match_setup(GAME_MODE_NORMAL, CONTROL_AI, CONTROL_AI);
    SideSelectState st;
    enter_side_select(&st, SIDE_SELECT_CENTER);

    update_side_select_menu(&st, NULL, &router, test_desktop_frame());
    ASSERT_EQ(SIDE_SELECT_LEFT, (int)st.source_side[INPUT_SRC_TOUCH], "a phone's touch pad sits on Team 1");

    // A gamepad connected mid-screen appears and can take Team 2; unplugged, Team 2 is the AI's again.
    router.present[INPUT_SRC_GAMEPAD_0] = 1;
    router_release_src(&router, INPUT_SRC_GAMEPAD_0, KEY_RIGHT);
    update_side_select_menu(&st, NULL, &router, test_desktop_frame());
    ASSERT_EQ(SIDE_SELECT_RIGHT, (int)st.source_side[INPUT_SRC_GAMEPAD_0], "the new gamepad takes Team 2");
    router.present[INPUT_SRC_GAMEPAD_0] = 0;
    router_release_src(&router, INPUT_SRC_TOUCH, KEY_2);
    ASSERT_EQ(
        SCREEN_DONE, (int)update_side_select_menu(&st, NULL, &router, test_desktop_frame()),
        "confirming after the unplug"
    );
    finish_side_select(&st, &router, &setup);
    ASSERT_EQ(CONTROL_PLAYER_1, (int)setup.teams[0].control, "Team 1 stays the touch player's");
    ASSERT_EQ(CONTROL_AI, (int)setup.teams[1].control, "the unplugged gamepad's team is the AI's");

    // One device alone can play Team 2: two steps right, or a tap on Team 2's card.
    router_release_src(&router, INPUT_SRC_TOUCH, KEY_RIGHT);
    update_side_select_menu(&st, NULL, &router, test_desktop_frame());
    ASSERT_EQ(SIDE_SELECT_CENTER, (int)st.source_side[INPUT_SRC_TOUCH], "the first RIGHT stands it up");
    router_release_src(&router, INPUT_SRC_TOUCH, KEY_RIGHT);
    update_side_select_menu(&st, NULL, &router, test_desktop_frame());
    ASSERT_EQ(SIDE_SELECT_RIGHT, (int)st.source_side[INPUT_SRC_TOUCH], "the second seats it on Team 2");
    memset(router.released, 0, sizeof(router.released));
    const UiFrame* desk = test_desktop_frame();
    SideSelectLayout at = side_select_layout(&st, &router, desk);
    PointerState tap_team1 = click_on(at.card[0], POINTER_KIND_TOUCH);
    update_side_select_menu(&st, &tap_team1, &router, test_desktop_frame());
    ASSERT_EQ(SIDE_SELECT_LEFT, (int)st.source_side[INPUT_SRC_TOUCH], "a tap on Team 1's card seats it there");

    input_router_clear_match_routing(&router);
    router.present[INPUT_SRC_GAMEPAD_0] = 1;
    for (int club = 0; club < 2; club++) {
        enter_side_select(&st, club == 0 ? SIDE_SELECT_LEFT : SIDE_SELECT_RIGHT);
        at = side_select_layout(&st, &router, desk);
        const PointerState tap_pad = click_on(at.device[0].row, POINTER_KIND_TOUCH);
        const PointerState tap_continue = click_on(at.at.way_on, POINTER_KIND_TOUCH);
        update_side_select_menu(&st, &tap_pad, &router, test_desktop_frame());
        PointerState opponent = click_on(at.card[1 - club], POINTER_KIND_TOUCH);
        update_side_select_menu(&st, &opponent, &router, test_desktop_frame());
        ASSERT_EQ(
            SCREEN_DONE, update_side_select_menu(&st, &tap_continue, &router, test_desktop_frame()),
            "accept the selected device"
        );
        finish_side_select(&st, &router, &setup);
        ASSERT_EQ(CONTROL_PLAYER_1, setup.teams[club].control, "Season keeps the player's club");
        ASSERT_EQ(CONTROL_AI, setup.teams[1 - club].control, "the opponent cannot be taken");
        ASSERT_EQ(INPUT_SRC_GAMEPAD_0, router.pad_source[0], "a tap can choose the gamepad");
        input_router_clear_match_routing(&router);
    }

    return TEST_PASSED;
}

// =============================================================================
// Line-ups
// =============================================================================

int test_batting_order_marks_swaps_and_steps_back_one_layer_at_a_time(void)
{
    ScenarioContext* ctx = create_scenario();
    GameSetup setup = new_match_setup(GAME_MODE_NORMAL, CONTROL_PLAYER_1, CONTROL_PLAYER_2);
    BattingOrderState bo;
    enter_batting_order(&bo, 0, &setup, ctx->state->match_rosters);
    ASSERT_EQ(LINE_UP_FOCUS_CONTINUE, bo.focus, "focus opens on Continue: the order is ready to play");
    ASSERT_EQ(-1, bo.mark, "nothing is marked");

    // Up from Continue reaches the last row; from the first row nothing lies above, and focus never wraps.
    KeyStates ks = release_key(0, KEY_UP);
    update_batting_order_menu(&bo, &ks, NULL, test_desktop_frame());
    ASSERT_EQ(PLAYERS_IN_TEAM + JOKER_COUNT - 1, bo.focus, "UP from Continue reaches the last row");
    bo.focus = 0;
    update_batting_order_menu(&bo, &ks, NULL, test_desktop_frame());
    ASSERT_EQ(0, bo.focus, "UP from the first row stays: no wrap to Continue");

    // Choose marks a row; Back closes the mark before it leaves the screen.
    ks = release_key(0, KEY_2);
    update_batting_order_menu(&bo, &ks, NULL, test_desktop_frame());
    ASSERT_EQ(0, bo.mark, "Action 1 marks the first row");
    ks = release_key(0, KEY_1);
    ASSERT_EQ(
        SCREEN_STAY, (int)update_batting_order_menu(&bo, &ks, NULL, test_desktop_frame()),
        "Back with a mark stays on the screen"
    );
    ASSERT_EQ(-1, bo.mark, "and clears the mark");

    // Mark, move, choose: the two players swap.
    ks = release_key(0, KEY_2);
    update_batting_order_menu(&bo, &ks, NULL, test_desktop_frame());
    ks = release_key(0, KEY_DOWN);
    update_batting_order_menu(&bo, &ks, NULL, test_desktop_frame());
    ks = release_key(0, KEY_2);
    update_batting_order_menu(&bo, &ks, NULL, test_desktop_frame());
    ASSERT_EQ(-1, bo.mark, "the second choice completes the swap");
    ASSERT_EQ(1, bo.batting_order[0], "the first place holds player 1");
    ASSERT_EQ(0, bo.batting_order[1], "the second place holds player 0");

    // With nothing marked, Back leaves the screen.
    ks = release_key(0, KEY_1);
    ASSERT_EQ(
        SCREEN_BACK, (int)update_batting_order_menu(&bo, &ks, NULL, test_desktop_frame()), "Back without a mark leaves"
    );

    // Continue is the screen's work done; the order goes into the setup.
    bo.focus = LINE_UP_FOCUS_CONTINUE;
    ks = release_key(0, KEY_2);
    ASSERT_EQ(SCREEN_DONE, (int)update_batting_order_menu(&bo, &ks, NULL, test_desktop_frame()), "Continue finishes");
    finish_batting_order(&bo, &setup);
    ASSERT_EQ(1, setup.teams[0].batting_order[0], "the swapped order reaches the setup");
    enter_batting_order(&bo, 0, &setup, ctx->state->match_rosters);
    ASSERT_EQ(1, bo.batting_order[0], "and opens again as it was left");

    // Team 2's order answers to Team 2's own pad, and to the shared pause key.
    enter_batting_order(&bo, 1, &setup, ctx->state->match_rosters);
    ks = release_key(0, KEY_UP);
    update_batting_order_menu(&bo, &ks, NULL, test_desktop_frame());
    ASSERT_EQ(LINE_UP_FOCUS_CONTINUE, bo.focus, "pad 1 cannot move Team 2's order");
    ks = release_key(1, KEY_UP);
    update_batting_order_menu(&bo, &ks, NULL, test_desktop_frame());
    ASSERT_EQ(PLAYERS_IN_TEAM + JOKER_COUNT - 1, bo.focus, "pad 2 moves it");
    ks = release_key(0, KEY_HOME);
    ASSERT_EQ(
        SCREEN_BACK, (int)update_batting_order_menu(&bo, &ks, NULL, test_desktop_frame()),
        "the pause key steps back from pad 2's screen"
    );

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

int test_contest_line_up_opens_suggested_and_changes_by_toggling(void)
{
    ScenarioContext* ctx = create_scenario();
    TeamData* team = &ctx->state->match_rosters[0];
    for (int p = 0; p < PLAYERS_IN_TEAM + JOKER_COUNT; p++) {
        team->players[p].power = 1;
        team->players[p].speed = 1;
    }
    team->players[7].power = 5; // the strongest hitter
    team->players[2].speed = 5; // the fastest runner

    GameSetup setup = new_match_setup(GAME_MODE_HOMERUN_CONTEST, CONTROL_PLAYER_1, CONTROL_AI);
    setup.contest_pairs = 3;
    ContestLineUpState hr;
    enter_contest_line_up(&hr, 0, &setup, ctx->state->match_rosters);
    ASSERT_EQ(LINE_UP_FOCUS_CONTINUE, hr.focus, "focus opens on Continue");
    ASSERT_EQ(7, hr.choices[0][0], "the strongest hitter bats first");
    ASSERT_EQ(2, hr.choices[1][0], "the fastest runner runs first");
    for (int r = 0; r < 2; r++) {
        for (int c = 0; c < 3; c++)
            ASSERT(hr.choices[r][c] >= 0, "every slot is filled");
    }

    // One confirm plays the suggestion.
    KeyStates confirm = release_key(0, KEY_2);
    ContestLineUpState quick = hr;
    ASSERT_EQ(
        SCREEN_DONE, (int)update_contest_line_up_menu(&quick, &confirm, NULL, test_desktop_frame()), "Continue plays it"
    );
    finish_contest_line_up(&quick, &setup);
    ASSERT_EQ(7, setup.teams[0].contest_line_up[0][0], "the suggestion reaches the setup");

    // Picking the strongest hitter frees his slot and holds Continue back; picking another player fills it.
    hr.focus = 7;
    ASSERT_EQ(
        SCREEN_STAY, (int)update_contest_line_up_menu(&hr, &confirm, NULL, test_desktop_frame()), "freeing a slot stays"
    );
    ASSERT_EQ(-1, hr.choices[0][0], "picking a chosen player frees his slot");
    ASSERT_EQ(2, hr.choices[1][0], "the other picks stay where they were");
    hr.focus = LINE_UP_FOCUS_CONTINUE;
    ASSERT_EQ(
        SCREEN_STAY, (int)update_contest_line_up_menu(&hr, &confirm, NULL, test_desktop_frame()),
        "Continue waits for a full line-up"
    );
    hr.focus = 11;
    update_contest_line_up_menu(&hr, &confirm, NULL, test_desktop_frame());
    ASSERT_EQ(11, hr.choices[0][0], "the next pick fills the free slot");
    ASSERT_EQ(LINE_UP_FOCUS_CONTINUE, hr.focus, "a complete line-up hands focus to Continue");

    // A line-up the setup holds opens as it was left.
    finish_contest_line_up(&hr, &setup);
    enter_contest_line_up(&hr, 0, &setup, ctx->state->match_rosters);
    ASSERT_EQ(11, hr.choices[0][0], "the setup's complete line-up is kept");

    // Action 2 steps back.
    KeyStates back = release_key(0, KEY_1);
    ASSERT_EQ(
        SCREEN_BACK, (int)update_contest_line_up_menu(&hr, &back, NULL, test_desktop_frame()), "Action 2 steps back"
    );

    // A roster of the weakest players still fills every slot, batters and runners apart.
    for (int p = 0; p < PLAYERS_IN_TEAM + JOKER_COUNT; p++) {
        ctx->state->match_rosters[1].players[p].power = 1;
        ctx->state->match_rosters[1].players[p].speed = 0;
    }
    enter_contest_line_up(&hr, 1, &setup, ctx->state->match_rosters);
    for (int i = 0; i < 3; i++) {
        ASSERT(hr.choices[0][i] >= 0 && hr.choices[1][i] >= 0, "every slot is filled even with the lowest stats");
        for (int j = 0; j < 3; j++)
            ASSERT_NE(hr.choices[0][i], hr.choices[1][j], "nobody both bats and runs");
    }

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

// =============================================================================
// Hutunkeitto
// =============================================================================

int test_hutunkeitto_menu_1p_2p_grip_freeze_and_choice(void)
{
    HutunkeittoState st;
    GameSetup setup = new_match_setup(GAME_MODE_NORMAL, CONTROL_PLAYER_1, CONTROL_PLAYER_2);
    setup.hutunkeitto_winner = -1; // the toss must write its winner
    unsigned int rng = 777u;
    KeyStates empty = {0};

    enter_hutunkeitto(&st, 1, &setup);
    for (int f = 0; f < 100 && st.phase < HUTUNKEITTO_GRIP; f++)
        update_hutunkeitto_menu(&st, &empty, NULL, test_desktop_frame(), &setup, &rng);
    ASSERT_EQ(HUTUNKEITTO_GRIP, st.phase, "the toss reaches the grip");

    // Pad 1 adjusts its grip, then locks it; a locked grip no longer moves.
    KeyStates hold_up = {0};
    hold_up.down[0][KEY_UP] = 1;
    update_hutunkeitto_menu(&st, &hold_up, NULL, test_desktop_frame(), &setup, &rng);
    const int locked_scale = st.left_scale_count;
    ASSERT(locked_scale > 0, "pad 1 adjusts the grip before Ready");
    KeyStates p1_ready = release_key(0, KEY_2);
    update_hutunkeitto_menu(&st, &p1_ready, NULL, test_desktop_frame(), &setup, &rng);
    ASSERT_EQ(1, st.left_ready, "pad 1's Action 1 locks its grip");
    ASSERT_EQ(HUTUNKEITTO_GRIP, st.phase, "still waiting for pad 2");
    update_hutunkeitto_menu(&st, &hold_up, NULL, test_desktop_frame(), &setup, &rng);
    ASSERT_EQ(locked_scale, st.left_scale_count, "a locked grip does not change");

    // Hutunkeitto is on the field (point of no return): Back opens the Pause card instead of rewinding.
    HutunkeittoState mid = st;
    KeyStates p2_back = release_key(1, KEY_1);
    ASSERT_EQ(
        SCREEN_STAY, (int)update_hutunkeitto_menu(&mid, &p2_back, NULL, test_desktop_frame(), &setup, &rng),
        "Back during hutunkeitto opens the Pause card"
    );
    ASSERT_EQ(1, mid.paused, "hutunkeitto enters paused state");
    ASSERT_EQ(0, mid.pause_focus, "Pause card opens focused on Resume");
    ASSERT_EQ(
        SCREEN_STAY, (int)update_hutunkeitto_menu(&mid, &p2_back, NULL, test_desktop_frame(), &setup, &rng),
        "Back again resumes the toss"
    );
    ASSERT_EQ(0, mid.paused, "hutunkeitto resumes cleanly");
    update_hutunkeitto_menu(&mid, &p2_back, NULL, test_desktop_frame(), &setup, &rng);
    KeyStates pause_down = release_key(0, KEY_DOWN);
    update_hutunkeitto_menu(&mid, &pause_down, NULL, test_desktop_frame(), &setup, &rng);
    ASSERT_EQ(1, mid.pause_focus, "Down moves Pause focus to Exit");
    ASSERT_EQ(
        SCREEN_BACK, (int)update_hutunkeitto_menu(&mid, &p1_ready, NULL, test_desktop_frame(), &setup, &rng),
        "Confirming Exit on Pause card leaves hutunkeitto"
    );

    KeyStates p2_ready = release_key(1, KEY_2);
    update_hutunkeitto_menu(&st, &p2_ready, NULL, test_desktop_frame(), &setup, &rng);
    ASSERT_EQ(HUTUNKEITTO_CLIMB, st.phase, "both ready: the hands climb the bat");
    for (int f = 0; f < 2000 && st.phase < HUTUNKEITTO_CHOICE; f++)
        update_hutunkeitto_menu(&st, &empty, NULL, test_desktop_frame(), &setup, &rng);
    ASSERT_EQ(HUTUNKEITTO_CHOICE, st.phase, "the climb ends at the winner's choice");

    // The winner's pad moves between the two cards, without wrapping, and chooses.
    const int winner_pad = (st.turn_count % 2 == 0) ? CONTROL_PLAYER_1 : CONTROL_PLAYER_2;
    KeyStates right = release_key(winner_pad, KEY_RIGHT);
    update_hutunkeitto_menu(&st, &right, NULL, test_desktop_frame(), &setup, &rng);
    ASSERT_EQ(1, st.focus, "the winner moves to Team 2's card");
    update_hutunkeitto_menu(&st, &right, NULL, test_desktop_frame(), &setup, &rng);
    ASSERT_EQ(1, st.focus, "RIGHT again stays: no wrap");
    KeyStates confirm = release_key(winner_pad, KEY_2);
    ASSERT_EQ(
        SCREEN_DONE, (int)update_hutunkeitto_menu(&st, &confirm, NULL, test_desktop_frame(), &setup, &rng),
        "the choice is made"
    );
    finish_hutunkeitto(&st, &setup);
    ASSERT_EQ(1, setup.plays_first, "Team 2 bats first");
    ASSERT_EQ(winner_pad == CONTROL_PLAYER_1 ? 0 : 1, setup.hutunkeitto_winner, "the toss's winner is remembered");

    // An AI winner fields first, at once.
    GameSetup ai_setup = new_match_setup(GAME_MODE_SUPER_INNING, CONTROL_AI, CONTROL_PLAYER_1);
    ai_setup.hutunkeitto_winner = 0;
    enter_hutunkeitto(&st, 0, &ai_setup);
    ASSERT_EQ(HUTUNKEITTO_CHOICE, st.phase, "without a toss the screen opens at the choice");
    ASSERT_EQ(
        SCREEN_DONE, (int)update_hutunkeitto_menu(&st, &empty, NULL, test_desktop_frame(), &ai_setup, &rng),
        "an AI decides at once"
    );
    finish_hutunkeitto(&st, &ai_setup);
    ASSERT_EQ(1, ai_setup.plays_first, "an AI winner (Team 1) fields first, so Team 2 bats first");
    return TEST_PASSED;
}

// =============================================================================
// Summaries, the pause card, Help
// =============================================================================

int test_pause_overlay_navigation_and_safe_escape(void)
{
    int focus = 0;
    KeyStates ks = release_key(0, KEY_DOWN);
    ASSERT_EQ(
        PAUSE_ACTION_NONE, (int)update_pause_menu(&focus, &ks, NULL, test_desktop_frame()),
        "DOWN stays on the pause card"
    );
    ASSERT_EQ(1, focus, "DOWN moves from Resume to Main menu");
    update_pause_menu(&focus, &ks, NULL, test_desktop_frame());
    ASSERT_EQ(1, focus, "DOWN again stays: no wrap");

    // Esc and Action 2 always resume, even with Main menu focused.
    ks = release_key(0, KEY_HOME);
    ASSERT_EQ(PAUSE_ACTION_RESUME, (int)update_pause_menu(&focus, &ks, NULL, test_desktop_frame()), "Esc resumes");
    ks = release_key(1, KEY_1);
    ASSERT_EQ(
        PAUSE_ACTION_RESUME, (int)update_pause_menu(&focus, &ks, NULL, test_desktop_frame()), "pad 2's Action 2 resumes"
    );

    ks = release_key(1, KEY_UP);
    update_pause_menu(&focus, &ks, NULL, test_desktop_frame());
    ASSERT_EQ(0, focus, "UP returns to Resume");
    ks = release_key(0, KEY_2);
    ASSERT_EQ(
        PAUSE_ACTION_RESUME, (int)update_pause_menu(&focus, &ks, NULL, test_desktop_frame()),
        "Action 1 on Resume resumes"
    );
    focus = 1;
    ASSERT_EQ(
        PAUSE_ACTION_MAIN_MENU, (int)update_pause_menu(&focus, &ks, NULL, test_desktop_frame()),
        "Action 1 on Main menu leaves"
    );

    // The game screen opens the card on Resume, and a second Esc never leaves the match.
    ScenarioContext* ctx = create_scenario();
    HudState hud = {.info_event = EVENT_NONE, .info_event_timer = -1, .pause_focus = 1};
    MatchSceneState view = {0};
    player_view_init(&view.players, ctx->state->match);
    MenuInfo menu_info = {.mode = MENU_ENTRY_INTER_PERIOD};
    ctx->state->screen = SCREEN_GAME;
    ctx->state->change_screen = 0;
    ctx->state->updated = 1;
    ctx->state->paused = 0;

    // Pausing during play must NEVER overwrite an earlier real invariant dump.
    const char* sentinel_path = "/tmp/pnb_test_pause_keeps_invariant.json";
    const char* sentinel_body = "{\"failure_reason\": \"earlier_real_failure\"}\n";
    FILE* sf = fopen(sentinel_path, "wb");
    ASSERT_NOT_NULL(sf, "write sentinel invariant file");
    fputs(sentinel_body, sf);
    fclose(sf);
    state_validator_init(sentinel_path);

    *ctx->state->key_states = release_key(0, KEY_HOME);
    update_game_screen(ctx->state, &hud, &view, test_bodies(), &menu_info, NULL, NULL);
    ASSERT_EQ(1, ctx->state->paused, "Esc pauses the match");
    ASSERT_EQ(0, hud.pause_focus, "the card opens on Resume");

    sf = fopen(sentinel_path, "rb");
    ASSERT_NOT_NULL(sf, "sentinel invariant file still exists after pause");
    char check_buf[128] = {0};
    ASSERT(fgets(check_buf, (int)sizeof(check_buf), sf) != NULL, "read sentinel back");
    fclose(sf);
    ASSERT_STR_EQ(sentinel_body, check_buf, "manual pause did not overwrite the earlier invariant dump");
    state_validator_init(NULL);
    remove(sentinel_path);
    *ctx->state->key_states = release_key(0, KEY_HOME);
    update_game_screen(ctx->state, &hud, &view, test_bodies(), &menu_info, NULL, NULL);
    ASSERT_EQ(0, ctx->state->paused, "a second Esc resumes");
    ASSERT_EQ(SCREEN_GAME, (int)ctx->state->screen, "and never leaves the match");

    *ctx->state->key_states = release_key(0, KEY_HOME);
    update_game_screen(ctx->state, &hud, &view, test_bodies(), &menu_info, NULL, NULL);
    *ctx->state->key_states = release_key(0, KEY_DOWN);
    update_game_screen(ctx->state, &hud, &view, test_bodies(), &menu_info, NULL, NULL);
    *ctx->state->key_states = release_key(0, KEY_2);
    update_game_screen(ctx->state, &hud, &view, test_bodies(), &menu_info, NULL, NULL);
    ASSERT_EQ(0, ctx->state->paused, "leaving clears the pause");
    ASSERT_EQ(SCREEN_MAIN_MENU, (int)ctx->state->screen, "Main menu leaves the match");
    ASSERT_EQ(MENU_ENTRY_NORMAL, (int)menu_info.mode, "for the front menu");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

int test_game_over_headline_normal_and_mirror(void)
{
    TeamData teams[2] = {
        {.id = "t1", .name = "Vankkurit", .num_players = 0, .players = NULL},
        {.id = "t2", .name = "Huti", .num_players = 0, .players = NULL},
    };
    GameConclusion conclusion;
    memset(&conclusion, 0, sizeof(conclusion));
    char buf[128];

    // A normal match leads with the winner's name.
    conclusion.team_ids[0] = 0;
    conclusion.team_ids[1] = 1;
    conclusion.winner = 1;
    game_over_format_headline(&conclusion, teams, 2, LANG_FI, buf, sizeof(buf));
    ASSERT_STR_EQ("Huti voitti!", buf, "FI normal match leads with team name only");
    game_over_format_headline(&conclusion, teams, 2, LANG_EN, buf, sizeof(buf));
    ASSERT_STR_EQ("Huti wins!", buf, "EN normal match leads with team name only");

    // A mirror match adds the team number.
    conclusion.team_ids[0] = 1;
    conclusion.team_ids[1] = 1;
    game_over_format_headline(&conclusion, teams, 2, LANG_FI, buf, sizeof(buf));
    ASSERT_STR_EQ("Huti (Joukkue 2) voitti!", buf, "FI mirror match includes team number");
    game_over_format_headline(&conclusion, teams, 2, LANG_EN, buf, sizeof(buf));
    ASSERT_STR_EQ("Huti (Team 2) wins!", buf, "EN mirror match includes team number");

    // Out of range falls back to the number.
    conclusion.team_ids[0] = -1;
    conclusion.team_ids[1] = -1;
    conclusion.winner = 0;
    game_over_format_headline(&conclusion, teams, 2, LANG_FI, buf, sizeof(buf));
    ASSERT_STR_EQ("Joukkue 1 voitti!", buf, "FI out-of-range falls back to team number");
    game_over_format_headline(&conclusion, teams, 2, LANG_EN, buf, sizeof(buf));
    ASSERT_STR_EQ("Team 1 wins!", buf, "EN out-of-range falls back to team number");

    // Either pad continues; Back has nowhere to go but is reported for the router to decide.
    KeyStates ks = release_key(1, KEY_2);
    ASSERT_EQ(
        SCREEN_DONE, (int)update_game_over_menu(&ks, NULL, test_desktop_frame()), "pad 2 continues from game over"
    );
    ks = release_key(0, KEY_1);
    ASSERT_EQ(SCREEN_BACK, (int)update_game_over_menu(&ks, NULL, test_desktop_frame()), "Back is reported");
    ks = release_key(0, KEY_2);
    ASSERT_EQ(
        SCREEN_DONE, (int)update_period_summary_menu(&ks, NULL, test_desktop_frame()),
        "the period summary continues too"
    );
    return TEST_PASSED;
}

int test_help_reads_on_from_next_and_turns_pages_by_tabs(void)
{
    HelpMenuState help;
    init_help_menu(&help);
    ASSERT_EQ(0, help.page, "help opens on its first page");

    // Action 1 reads on: focus opens on Next.
    KeyStates ks = release_key(0, KEY_2);
    ASSERT_EQ(
        SCREEN_STAY, (int)update_help_menu(&help, &ks, NULL, test_desktop_frame(), LANG_FI), "Next turns the page"
    );
    ASSERT_EQ(1, help.page, "to the second page");

    // The tab keys turn pages from anywhere; Previous turns back.
    KeyStates strafe = release_key(0, KEY_PLUS);
    update_help_menu(&help, &strafe, NULL, test_desktop_frame(), LANG_FI);
    ASSERT_EQ(2, help.page, "the tab key turns forward");
    strafe = release_key(0, KEY_MINUS);
    update_help_menu(&help, &strafe, NULL, test_desktop_frame(), LANG_FI);
    ASSERT_EQ(1, help.page, "and back");
    ks = release_key(0, KEY_LEFT);
    update_help_menu(&help, &ks, NULL, test_desktop_frame(), LANG_FI);
    ks = release_key(0, KEY_2);
    update_help_menu(&help, &ks, NULL, test_desktop_frame(), LANG_FI);
    ASSERT_EQ(0, help.page, "LEFT from Next is Previous, and Action 1 turns back");
    update_help_menu(&help, &strafe, NULL, test_desktop_frame(), LANG_FI);
    ASSERT_EQ(0, help.page, "the tab keys stop at the first page");

    // Up from Next passes through the body if it scrolls; Left and Right on the strip turn the page.
    init_help_menu(&help);
    ks = release_key(0, KEY_UP);
    update_help_menu(&help, &ks, NULL, test_desktop_frame(), LANG_FI);
    update_help_menu(&help, &ks, NULL, test_desktop_frame(), LANG_FI);
    ASSERT_EQ(0, help.page, "reaching the strip does not turn the page");
    ks = release_key(0, KEY_RIGHT);
    update_help_menu(&help, &ks, NULL, test_desktop_frame(), LANG_FI);
    ASSERT_EQ(1, help.page, "RIGHT on the strip turns to the next page");
    ks = release_key(0, KEY_LEFT);
    update_help_menu(&help, &ks, NULL, test_desktop_frame(), LANG_FI);
    update_help_menu(&help, &ks, NULL, test_desktop_frame(), LANG_FI);
    ASSERT_EQ(0, help.page, "LEFT turns back and stops at the first page");

    // A phone held sideways shows less of a page than it has: the page scrolls, by either controller.
    init_font();
    const UiFrame phone = test_frame(2424, 1080, 2.625f, UI_POINTER_COARSE);
    init_help_menu(&help);
    ks = release_key(1, KEY_2);
    update_help_menu(&help, &ks, NULL, &phone, LANG_FI);
    ks = release_key(1, KEY_UP);
    update_help_menu(&help, &ks, NULL, &phone, LANG_FI);
    ks = release_key(1, KEY_DOWN);
    update_help_menu(&help, &ks, NULL, &phone, LANG_FI);
    ASSERT(help.scroll.scroll_y > 0.0f, "a second controller can focus and scroll the longer batting page");
    ks = release_key(1, KEY_PLUS);
    update_help_menu(&help, &ks, NULL, &phone, LANG_FI);
    ASSERT_EQ(2, help.page, "a tab shortcut still works from the scrolled body");
    ASSERT_FLOAT_EQ(0.0f, help.scroll.scroll_y, 0.001f, "a new page begins at the top");
    clean_font();

    // Reading on past the last page is done; Back leaves at any time.
    init_help_menu(&help);
    help.page = HELP_PAGE_COUNT - 1;
    ks = release_key(0, KEY_2);
    ASSERT_EQ(
        SCREEN_DONE, (int)update_help_menu(&help, &ks, NULL, test_desktop_frame(), LANG_FI),
        "Next on the last page is done"
    );
    ks = release_key(1, KEY_1);
    ASSERT_EQ(
        SCREEN_BACK, (int)update_help_menu(&help, &ks, NULL, test_desktop_frame(), LANG_FI), "pad 2's Back leaves Help"
    );

    // A click on a tab shows its page.
    KeyStates empty = {0};
    const UiTabStripSpec tabs = help_layout(help.page, test_desktop_frame(), LANG_FI).tabs;
    PointerState click_tab3 = click_on(ui_tab_strip_item_rect(&tabs, 3), POINTER_KIND_MOUSE);
    ASSERT_EQ(
        SCREEN_STAY, (int)update_help_menu(&help, &empty, &click_tab3, test_desktop_frame(), LANG_FI),
        "a tab click stays on Help"
    );
    ASSERT_EQ(3, help.page, "and shows that page");
    return TEST_PASSED;
}

// =============================================================================
// The Season area
// =============================================================================

// The ceremony records the champions once, and Mestarit shows them. An unfinished season enshrines nobody,
// and a Hall that cannot be read is never written over.
int test_season_champions_are_enshrined_once_and_shown(void)
{
    ScenarioContext* ctx = create_scenario();
    TeamData* orig_td = NULL;
    int orig_nt = 0;
    swap_to_real_catalog(ctx->state, &orig_td, &orig_nt);
    const char* prev_home = getenv("HOME");
    mkdir("/tmp/pnb_test_hall_home", 0755);
    setenv("HOME", "/tmp/pnb_test_hall_home", 1);
    char champs_dir[PATH_MAX];
    ASSERT_EQ(0, platform_get_profile_champions_dir(champs_dir, sizeof(champs_dir)), "locate profile champions dir");
    char old_files[16][256];
    int old_count = platform_list_dir_xml_files(champs_dir, old_files, 16);
    for (int i = 0; i < old_count; i++) {
        char p[2 * PATH_MAX];
        snprintf(p, sizeof(p), "%s/%s", champs_dir, old_files[i]);
        remove(p);
    }

    SeasonConfig cfg = {
        .regular_format = SEASON_REGULAR_NONE, .playoff_teams = 2, .wins_to_advance = 1, .innings_per_period = 2
    };
    int picked[2] = {0, 8};
    unsigned int seed = 0x51u;
    Season* season = season_create(&cfg, ctx->state->catalog.teams, ctx->state->catalog.count, picked, 2, 0, &seed);
    ASSERT_NOT_NULL(season, "a two-club final");

    SeasonMenuState sm;
    init_season_menu(&sm, season);
    open_season_ceremony(&sm, season);
    HallOfFame before_finish;
    ASSERT_EQ(0, hall_of_fame_load_dir(&before_finish, champs_dir), "empty champions dir loads cleanly");
    ASSERT_EQ(0, before_finish.count, "a season under way enshrines nobody");

    SeasonScheduledSlot slot;
    ASSERT_EQ(1, season_find_user_match_today(season, &slot), "the user's final");
    GameRecord report = {0};
    test_record_completed_score(&report, 0, 3, 1);
    test_record_completed_score(&report, 1, 2, 0);
    season_record_match(season, &slot, 0, &report);
    season_finish_day(season, &slot, &seed);
    ASSERT_EQ(1, season_is_finished(season), "the final is won");
    open_season_ceremony(&sm, season);
    open_season_ceremony(&sm, season);
    ASSERT_EQ(SEASON_SCREEN_CEREMONY, (int)sm.screen, "the ceremony opens");
    KeyStates idle = {0};
    SeasonMatch* deciding = &season->series[SEASON_SERIES_FINAL].games[0];
    for (int winner = 0; winner < 2; winner++) {
        deciding->winner = winner;
        enter_season_ceremony(&sm.ceremony);
        update_season_ceremony(&sm.ceremony, season, &idle, NULL, test_desktop_frame());
        ASSERT_EQ(APPLAUSE_CHEER, sm.ceremony.crowd.applause.kind, "the stands begin cheering");
        ASSERT_EQ(winner == 0 ? 1 : -1, sm.ceremony.crowd.applause.side, "only the winning side leads the cheer");
        sm.ceremony.celebration_start_tick = 30;
        sm.ceremony.crowd.applause.ticks = 30;
        update_season_ceremony(&sm.ceremony, season, &idle, NULL, test_desktop_frame());
        ASSERT_EQ(31, sm.ceremony.crowd.applause.ticks, "the live cheer keeps its envelope");
        ASSERT_EQ(2, sm.ceremony.ticks, "the camera reel still starts from the beginning");
    }
    deciding->winner = 0;

    // The front door's last button is Mestarit, and it shows the one season, once.
    Season* none_under_way = NULL;
    init_season_menu(&sm, none_under_way);
    sm.entry.focus = SEASON_ENTRY_CHAMPIONS;
    KeyStates confirm = release_key(0, KEY_2);
    KeyStates back = release_key(0, KEY_1);
    SeasonMatchLaunch out;
    update_season_menu(
        &sm, &none_under_way, &ctx->state->catalog, &confirm, NULL, test_desktop_frame(), LANG_FI, &out, &seed
    );
    ASSERT_EQ(SEASON_SCREEN_CHAMPIONS, (int)sm.screen, "Mestarit opens the Hall of Fame");
    ASSERT_EQ(0, sm.champions.load_failed, "a readable Hall is not an error");
    ASSERT_EQ(1, sm.champions.hall.count, "with the season's champions in it, once");
    ASSERT(
        strcmp(sm.champions.hall.entries[0].club_name, season->clubs[season->gold_club].name) == 0,
        "the champions are the season's gold"
    );
    update_season_menu(
        &sm, &none_under_way, &ctx->state->catalog, &back, NULL, test_desktop_frame(), LANG_FI, &out, &seed
    );
    ASSERT_EQ(SEASON_SCREEN_ENTRY, (int)sm.screen, "Back returns to the front door");

    // An unreadable or future-version champion file is left untouched and surfaces load_failed when no valid titles
    // load.
    old_count = platform_list_dir_xml_files(champs_dir, old_files, 16);
    for (int i = 0; i < old_count; i++) {
        char p[2 * PATH_MAX];
        snprintf(p, sizeof(p), "%s/%s", champs_dir, old_files[i]);
        remove(p);
    }
    char broken_path[2 * PATH_MAX];
    snprintf(broken_path, sizeof(broken_path), "%s/broken.xml", champs_dir);
    FILE* broken = fopen(broken_path, "w");
    ASSERT_NOT_NULL(broken, "a broken file can be placed in champions/");
    fputs("<not_a_champion/>\n", broken);
    fclose(broken);
    HallOfFame after;
    ASSERT_EQ(-1, hall_of_fame_load_dir(&after, champs_dir), "an unreadable title dir fails cleanly");
    init_season_menu(&sm, none_under_way);
    sm.entry.focus = SEASON_ENTRY_CHAMPIONS;
    update_season_menu(
        &sm, &none_under_way, &ctx->state->catalog, &confirm, NULL, test_desktop_frame(), LANG_FI, &out, &seed
    );
    ASSERT_EQ(SEASON_SCREEN_CHAMPIONS, (int)sm.screen, "an unreadable Hall still opens its page");
    ASSERT_EQ(1, sm.champions.load_failed, "an unreadable Hall displays an error, not the empty state");
    broken = fopen(broken_path, "w");
    ASSERT_NOT_NULL(broken, "a title from a newer release can be placed here");
    const char* future = "<champion version=\"2\" />\n";
    fputs(future, broken);
    fclose(broken);
    snprintf(season->id, sizeof(season->id), "s_another_title");
    open_season_ceremony(&sm, season);
    broken = fopen(broken_path, "r");
    ASSERT_NOT_NULL(broken, "the newer title was not removed");
    char content[64];
    const int preserved = fgets(content, sizeof(content), broken) != NULL && strcmp(future, content) == 0;
    fclose(broken);
    ASSERT(preserved, "a newer title is never overwritten by the ceremony");

    old_count = platform_list_dir_xml_files(champs_dir, old_files, 16);
    for (int i = 0; i < old_count; i++) {
        char p[2 * PATH_MAX];
        snprintf(p, sizeof(p), "%s/%s", champs_dir, old_files[i]);
        remove(p);
    }
    init_season_menu(&sm, none_under_way);
    sm.entry.focus = SEASON_ENTRY_CHAMPIONS;
    update_season_menu(
        &sm, &none_under_way, &ctx->state->catalog, &confirm, NULL, test_desktop_frame(), LANG_FI, &out, &seed
    );
    ASSERT_EQ(0, sm.champions.load_failed, "a missing Hall is not an error");
    ASSERT_EQ(0, sm.champions.hall.count, "a missing Hall displays the empty state");
    season_destroy(season);
    if (prev_home) setenv("HOME", prev_home, 1);
    restore_synth_catalog(ctx->state, orig_td, orig_nt);
    cleanup_scenario(ctx);
    return TEST_PASSED;
}

int test_season_schedule_choices_follow_visual_order(void)
{
    init_font();
    const UiFrame* ui = test_desktop_frame();
    const KeyStates idle = {0};
    const KeyStates right = release_key(0, KEY_RIGHT);
    const KeyStates confirm = release_key(0, KEY_2);
    SeasonSetupState setup;
    enter_season_setup(&setup, 12);
    const SeasonSetupLayout layout12 = season_setup_layout(&setup, 12, ui, LANG_FI);
    const PointerState leftmost12 = click_on(layout12.rounds.choice[0], POINTER_KIND_MOUSE);
    update_season_setup(&setup, 12, &idle, &leftmost12, ui, LANG_FI);
    ASSERT_EQ(SEASON_REGULAR_SHORTENED, setup.config.regular_format, "Shortened is the leftmost option");
    update_season_setup(&setup, 12, &right, NULL, ui, LANG_FI);
    update_season_setup(&setup, 12, &confirm, NULL, ui, LANG_FI);
    ASSERT_EQ(SEASON_REGULAR_ONCE, setup.config.regular_format, "right from Shortened reaches Once");
    update_season_setup(&setup, 12, &right, NULL, ui, LANG_FI);
    update_season_setup(&setup, 12, &confirm, NULL, ui, LANG_FI);
    ASSERT_EQ(SEASON_REGULAR_TWICE, setup.config.regular_format, "right from Once reaches Twice");

    enter_season_setup(&setup, 5);
    setup.config.regular_format = SEASON_REGULAR_TWICE;
    const SeasonSetupLayout layout5 = season_setup_layout(&setup, 5, ui, LANG_FI);
    const PointerState leftmost5 = click_on(layout5.rounds.choice[0], POINTER_KIND_MOUSE);
    update_season_setup(&setup, 5, &idle, &leftmost5, ui, LANG_FI);
    ASSERT_EQ(SEASON_REGULAR_ONCE, setup.config.regular_format, "Once moves left when Shortened is unavailable");
    clean_font();
    return TEST_PASSED;
}

int test_regular_season_picks_twelve_only_when_the_catalog_is_larger(void)
{
    ScenarioContext* ctx = create_scenario();
    TeamData* orig_teams = NULL;
    int orig_count = 0;
    swap_to_real_catalog(ctx->state, &orig_teams, &orig_count);
    const TeamCatalog* stock = &ctx->state->catalog;
    TeamData teams[29];
    for (int i = 0; i < 29; i++)
        teams[i] = stock->teams[i % stock->count];
    teams[28].id = "test-extra-club";
    TeamCatalog catalog = {.teams = teams};
    const int sizes[] = {2, 5, 12, 29};
    const KeyStates confirm = release_key(0, KEY_2);
    unsigned int seed = 193;
    for (size_t i = 0; i < sizeof(sizes) / sizeof(*sizes); i++) {
        catalog.count = sizes[i];
        Season* season = NULL;
        SeasonMenuState state;
        SeasonMatchLaunch out;
        init_season_menu(&state, season);
        update_season_menu(&state, &season, &catalog, &confirm, NULL, test_desktop_frame(), LANG_FI, &out, &seed);
        ASSERT_EQ(SEASON_SCREEN_SETUP, state.screen, "start from the same setup for every catalog");
        state.setup.user_club = catalog.count - 1;
        update_season_menu(&state, &season, &catalog, &confirm, NULL, test_desktop_frame(), LANG_FI, &out, &seed);
        update_season_menu(&state, &season, &catalog, &confirm, NULL, test_desktop_frame(), LANG_FI, &out, &seed);
        if (catalog.count > 12) {
            ASSERT_EQ(SEASON_SCREEN_PICK_CLUBS, state.screen, "a larger catalog must confirm the chosen field");
            ASSERT_EQ(1, state.pick.picked[28], "the player's club outside the first twelve is locked in");
            int count = 0, other = -1;
            for (int c = 0; c < catalog.count; c++) {
                if (!state.pick.picked[c]) continue;
                count++;
                if (c != state.setup.user_club) other = c;
            }
            ASSERT_EQ(12, count, "the picker is prefilled to exactly twelve");
            state.pick.picked[other] = 0;
            update_season_menu(&state, &season, &catalog, &confirm, NULL, test_desktop_frame(), LANG_FI, &out, &seed);
            ASSERT_EQ(SEASON_SCREEN_PICK_CLUBS, state.screen, "an incomplete field cannot start");
            state.pick.picked[other] = 1;
            update_season_menu(&state, &season, &catalog, &confirm, NULL, test_desktop_frame(), LANG_FI, &out, &seed);
        }
        ASSERT_EQ(SEASON_SCREEN_HUB, state.screen, "the chosen field starts a regular season");
        ASSERT_NOT_NULL(season, "create the selected competition");
        ASSERT_EQ(catalog.count > 12 ? 12 : catalog.count, season->num_clubs, "snapshot only the participating clubs");
        ASSERT_STR_EQ(teams[catalog.count - 1].id, season->clubs[season->user_club].id, "retain the player's club");
        season_destroy(season);
    }
    restore_synth_catalog(ctx->state, orig_teams, orig_count);
    cleanup_scenario(ctx);
    return TEST_PASSED;
}

int test_season_pages_open_from_their_choices_and_step_back_to_their_parents(void)
{
    ScenarioContext* ctx = create_scenario();
    TeamData* orig_td = NULL;
    int orig_nt = 0;
    swap_to_real_catalog(ctx->state, &orig_td, &orig_nt);
    const char* prev_home = getenv("HOME");
    mkdir("/tmp/pnb_test_season_menu_home", 0755);
    setenv("HOME", "/tmp/pnb_test_season_menu_home", 1);

    SeasonMenuState sm;
    SeasonMatchLaunch out;
    memset(&out, 0, sizeof(out));
    unsigned int seed = 0x123456u;
    KeyStates empty = {0};
    KeyStates confirm = release_key(0, KEY_2);
    KeyStates back = release_key(0, KEY_1);
    Season** season = &ctx->state->season;
    const TeamCatalog* catalog = &ctx->state->catalog;

    // A page that needs the season under way falls back to the front door without one.
    *season = NULL;
    init_season_menu(&sm, *season);
    sm.screen = SEASON_SCREEN_HUB;
    update_season_menu(&sm, season, catalog, &empty, NULL, test_desktop_frame(), LANG_FI, &out, &seed);
    ASSERT_EQ(SEASON_SCREEN_ENTRY, (int)sm.screen, "the Hub without a season falls back to the front door");

    // Without a season under way, focus opens on New season; it opens Setup.
    init_season_menu(&sm, *season);
    update_season_menu(&sm, season, catalog, &confirm, NULL, test_desktop_frame(), LANG_FI, &out, &seed);
    ASSERT_EQ(SEASON_SCREEN_SETUP, (int)sm.screen, "New season opens Setup");
    ASSERT_EQ(SEASON_PRESET_SHORT, (int)sm.setup.preset, "Short is the default preset");
    update_season_menu(&sm, season, catalog, &back, NULL, test_desktop_frame(), LANG_FI, &out, &seed);
    ASSERT_EQ(SEASON_SCREEN_ENTRY, (int)sm.screen, "Back from Setup is the front door");
    update_season_menu(&sm, season, catalog, &confirm, NULL, test_desktop_frame(), LANG_FI, &out, &seed);

    // A playoffs-only season of four clubs from twelve asks which clubs play, around yours.
    sm.setup.preset = SEASON_PRESET_PLAYOFFS;
    sm.setup.config = season_config_for_preset(SEASON_PRESET_PLAYOFFS, catalog->count);
    sm.setup.config.playoff_teams = 4;
    sm.setup.config.wins_to_advance = 1;
    sm.setup.config.innings_per_period = 4;
    sm.setup.user_club = 8; // Pataässät
    update_season_menu(&sm, season, catalog, &confirm, NULL, test_desktop_frame(), LANG_FI, &out, &seed);
    ASSERT_EQ(SEASON_SCREEN_SETUP, (int)sm.screen, "Action 1 on the club list moves on to Start");
    update_season_menu(&sm, season, catalog, &confirm, NULL, test_desktop_frame(), LANG_FI, &out, &seed);
    ASSERT_EQ(SEASON_SCREEN_PICK_CLUBS, (int)sm.screen, "Start asks which clubs play");
    ASSERT_EQ(1, sm.pick.picked[8], "your club is in the field");
    update_season_menu(&sm, season, catalog, &back, NULL, test_desktop_frame(), LANG_FI, &out, &seed);
    ASSERT_EQ(SEASON_SCREEN_SETUP, (int)sm.screen, "Back from the field is Setup");
    update_season_menu(&sm, season, catalog, &confirm, NULL, test_desktop_frame(), LANG_FI, &out, &seed);
    ASSERT_EQ(SEASON_SCREEN_PICK_CLUBS, (int)sm.screen, "Start asks again");

    // The field opens full with Start focused: one confirm starts the season, its Hub on the playoffs.
    update_season_menu(&sm, season, catalog, &confirm, NULL, test_desktop_frame(), LANG_FI, &out, &seed);
    ASSERT_NOT_NULL(*season, "the season is created");
    ASSERT_EQ(4, (*season)->num_clubs, "four clubs play it");
    ASSERT_EQ(SEASON_SCREEN_HUB, (int)sm.screen, "Start opens the Hub");
    ASSERT_EQ(SEASON_HUB_TAB_PLAYOFFS, (int)sm.hub.tab, "a playoffs-only Hub opens on the playoffs");
    init_font();
    const SeasonHubLayout hub_layout = season_hub_layout(&sm.hub, *season, test_desktop_frame(), LANG_FI);
    const PointerState settings = click_on(ui_tab_strip_item_rect(&hub_layout.tabs, 3), POINTER_KIND_TOUCH);
    update_season_menu(&sm, season, catalog, &empty, &settings, test_desktop_frame(), LANG_FI, &out, &seed);
    ASSERT_EQ(SEASON_HUB_TAB_SETTINGS, sm.hub.tab, "the settings tab is reachable in a playoffs-only season");
    enter_season_hub(&sm.hub, *season);

    // The Hub opens on the day's match: Action 1 is SCREEN_DONE, with the fixture for the router.
    SeasonMenuState play = sm;
    ASSERT_EQ(
        SCREEN_DONE,
        (int)update_season_menu(&play, season, catalog, &confirm, NULL, test_desktop_frame(), LANG_FI, &out, &seed),
        "the day's match starts"
    );
    ASSERT(out.control[0] == CONTROL_PLAYER_1 || out.control[1] == CONTROL_PLAYER_1, "the user plays it");

    // Auto-save already wrote this season on creation; "Keep a copy" clones it under a new identity;
    // Load lists both and supports loading and 2-press Delete.
    char seasons_dir[PATH_MAX];
    ASSERT_EQ(0, platform_get_profile_seasons_dir(seasons_dir, sizeof(seasons_dir)), "locate profile seasons dir");
    char orig_id[SEASON_ID_MAX];
    snprintf(orig_id, sizeof(orig_id), "%s", (*season)->id);
    // Keep a copy from the Hub: focus Save (Keep a copy) and confirm.
    const PointerState click_copy = click_on(hub_layout.save, POINTER_KIND_MOUSE);
    update_season_menu(&sm, season, catalog, &empty, &click_copy, test_desktop_frame(), LANG_FI, &out, &seed);
    ASSERT_EQ(SEASON_SCREEN_HUB, (int)sm.screen, "Keep a copy stays on the Hub");
    ASSERT_EQ(WRITE_COMPLETE, sm.hub.copy_status, "the copy was written");
    ASSERT(sm.hub.copy_flash > 0, "the Hub flashes Saved feedback");
    season_destroy(*season);
    *season = NULL;
    init_season_menu(&sm, *season);
    sm.screen = SEASON_SCREEN_LOAD;
    enter_season_slots(&sm.slots);
    ASSERT(sm.slots.count >= 2, "both the auto-saved season and its copy appear in Load");
    // Delete the newest entry (2-press confirm), then load the next one.
    const int before_delete = sm.slots.count;
    sm.slots.focus = 1; // row 0 Delete button
    update_season_menu(&sm, season, catalog, &confirm, NULL, test_desktop_frame(), LANG_FI, &out, &seed);
    ASSERT_EQ(0, sm.slots.confirm_delete, "first press arms Delete");
    update_season_menu(&sm, season, catalog, &confirm, NULL, test_desktop_frame(), LANG_FI, &out, &seed);
    ASSERT_EQ(before_delete - 1, sm.slots.count, "second press deletes the saved season");
    sm.slots.focus = 0; // row 0 Load card
    update_season_menu(&sm, season, catalog, &confirm, NULL, test_desktop_frame(), LANG_FI, &out, &seed);
    ASSERT_NOT_NULL(*season, "loading the entry restores the season");
    ASSERT_EQ(SEASON_SCREEN_HUB, (int)sm.screen, "and opens its Hub");
    update_season_menu(&sm, season, catalog, &empty, &settings, test_desktop_frame(), LANG_FI, &out, &seed);
    ASSERT_EQ(SEASON_HUB_TAB_SETTINGS, sm.hub.tab, "settings remain reachable after load");
    ASSERT_EQ(4, (*season)->config.innings_per_period, "visiting the read-only tab preserves the saved custom innings");

    // Back steps up the pages: ceremony to the Hub, the Hub to the front door, the front door out.
    open_season_ceremony(&sm, *season);
    update_season_menu(&sm, season, catalog, &back, NULL, test_desktop_frame(), LANG_FI, &out, &seed);
    ASSERT_EQ(SEASON_SCREEN_HUB, (int)sm.screen, "Back from the ceremony is the Hub");
    ASSERT_EQ(
        SCREEN_STAY,
        (int)update_season_menu(&sm, season, catalog, &back, NULL, test_desktop_frame(), LANG_FI, &out, &seed),
        "Back from the Hub"
    );
    ASSERT_EQ(SEASON_SCREEN_ENTRY, (int)sm.screen, "is the front door");
    ASSERT_EQ(SEASON_ENTRY_NEW, sm.entry.focus, "as it was left");
    ASSERT_EQ(
        SCREEN_BACK,
        (int)update_season_menu(&sm, season, catalog, &back, NULL, test_desktop_frame(), LANG_FI, &out, &seed),
        "and the front door leaves the Season"
    );

    if (prev_home) setenv("HOME", prev_home, 1);
    clean_font();
    season_destroy(*season);
    *season = NULL;
    restore_synth_catalog(ctx->state, orig_td, orig_nt);
    cleanup_scenario(ctx);
    return TEST_PASSED;
}

// =============================================================================
// Controls and Clubs
// =============================================================================

int test_controls_menu_rebinding_conflict_swap_and_reset(void)
{
    const char* prev_home = getenv("HOME");
    mkdir("/tmp/pnb_test_controls_menu_home", 0755);
    setenv("HOME", "/tmp/pnb_test_controls_menu_home", 1);

    init_font();
    KeyBindings defaults;
    key_config_set_defaults(&defaults);
    KeyBindings bindings = defaults;

    ControlsMenuState cm;
    init_controls_menu(&cm);
    ASSERT_EQ(0, controls_menu_is_capturing(&cm), "not capturing initially");

    KeyStates empty = {0};
    KeyStates confirm = release_key(0, KEY_2);
    RawInputState raw;
    raw_input_clear(&raw);

    // Walk focus from Keyboard 1's Up row down to its Action row, and start rebinding.
    KeyStates down = release_key(0, KEY_DOWN);
    for (int i = 0; i < KEY_BIND_P1_ACTION; i++)
        update_controls_menu(&cm, &bindings, &down, NULL, test_desktop_frame(), LANG_FI, &raw);
    update_controls_menu(&cm, &bindings, &confirm, NULL, test_desktop_frame(), LANG_FI, &raw);
    ASSERT_EQ(1, controls_menu_is_capturing(&cm), "Action 1 on a row listens for its key");
    ASSERT_EQ(KEY_BIND_P1_ACTION, cm.rebinding_slot, "listening on P1 action");

    // A gamepad cannot type a key, so its Action 2 closes a listening row: Back closes the open layer first.
    KeyStates pad_back = release_key(1, KEY_1);
    ASSERT_EQ(
        SCREEN_STAY, (int)update_controls_menu(&cm, &bindings, &pad_back, NULL, test_desktop_frame(), LANG_FI, &raw),
        "Back closes the listening row"
    );
    ASSERT_EQ(0, controls_menu_is_capturing(&cm), "and stops listening");
    update_controls_menu(&cm, &bindings, &confirm, NULL, test_desktop_frame(), LANG_FI, &raw);
    ASSERT_EQ(KEY_BIND_P1_ACTION, cm.rebinding_slot, "focus stayed on P1 action, listening again");

    // Escape on a non-pause row cancels without changing a binding.
    raw_input_push_key(&raw, PHYS_KEY_ESCAPE);
    update_controls_menu(&cm, &bindings, &empty, NULL, test_desktop_frame(), LANG_FI, &raw);
    ASSERT_EQ(0, controls_menu_is_capturing(&cm), "Escape cancels listening");
    ASSERT_EQ(PHYS_KEY_ENTER, bindings.pads[0].action, "P1 action unchanged after cancel");

    // A key another role holds swaps with it.
    raw_input_clear(&raw);
    update_controls_menu(&cm, &bindings, &confirm, NULL, test_desktop_frame(), LANG_FI, &raw);
    raw_input_push_key(&raw, PHYS_KEY_SPACE);
    update_controls_menu(&cm, &bindings, &empty, NULL, test_desktop_frame(), LANG_FI, &raw);
    ASSERT_EQ(0, controls_menu_is_capturing(&cm), "key capture finishes listening");
    ASSERT_EQ(PHYS_KEY_SPACE, bindings.pads[0].action, "P1 action rebound to Space");
    ASSERT_EQ(PHYS_KEY_ENTER, bindings.pads[1].action, "P2 action auto-swapped to Enter");

    // Reset in the keyboard tab's dock restores the built-in keys.
    const ControlsLayout kb_layout = controls_layout(&cm, test_desktop_frame(), LANG_FI);
    PointerState click_reset = click_on(kb_layout.reset, POINTER_KIND_MOUSE);
    raw_input_clear(&raw);
    update_controls_menu(&cm, &bindings, &empty, &click_reset, test_desktop_frame(), LANG_FI, &raw);
    ASSERT_EQ(0, memcmp(&defaults, &bindings, sizeof(KeyBindings)), "Reset restores the built-in keys");

    // Diagnostics tab offers "Export diagnostics", queuing an export request without touching I/O directly.
    PointerState click_diag_tab =
        click_on(ui_tab_strip_item_rect(&kb_layout.tabs, CONTROLS_TAB_DIAGNOSTICS), POINTER_KIND_MOUSE);
    ASSERT_EQ(
        SCREEN_STAY,
        (int)update_controls_menu(&cm, &bindings, &empty, &click_diag_tab, test_desktop_frame(), LANG_FI, &raw),
        "Diagnostics tab click stays on Controls"
    );
    ASSERT_EQ(CONTROLS_TAB_DIAGNOSTICS, (int)cm.tab, "Diagnostics tab selected");
    const ControlsLayout diag_layout = controls_layout(&cm, test_desktop_frame(), LANG_FI);
    PointerState click_export_diag = click_on(diag_layout.diag_export, POINTER_KIND_MOUSE);
    ASSERT_EQ(
        SCREEN_STAY,
        (int)update_controls_menu(&cm, &bindings, &empty, &click_export_diag, test_desktop_frame(), LANG_FI, &raw),
        "Export diagnostics stays on Controls"
    );
    ASSERT_EQ(1, controls_menu_take_diagnostics_request(&cm), "Export diagnostics queues an export request");
    ASSERT_EQ(0, controls_menu_take_diagnostics_request(&cm), "taking the request clears it");
    controls_menu_set_diagnostics_result(&cm, 1, "pnb-diagnostics.txt");
    ASSERT_EQ(STR_DIAGNOSTICS_SAVED_FMT, cm.diag_status_id, "diagnostics feedback stored");
    ASSERT_STR_EQ("pnb-diagnostics.txt", cm.diag_status_arg, "exported path stored");
    ASSERT(cm.diag_flash > 0, "feedback flash armed");

    // With nothing open, Back leaves the screen.
    ASSERT_EQ(
        SCREEN_BACK, (int)update_controls_menu(&cm, &bindings, &pad_back, NULL, test_desktop_frame(), LANG_FI, &raw),
        "Back leaves Controls"
    );
    clean_font();

    if (prev_home) setenv("HOME", prev_home, 1);
    return TEST_PASSED;
}

int test_clubs_editor_rename_kit_roster_clone_delete_reset(void)
{
    const char* prev_home = getenv("HOME");
    mkdir("/tmp/pnb_test_clubs_editor_home", 0755);
    setenv("HOME", "/tmp/pnb_test_clubs_editor_home", 1);

    ScenarioContext* ctx = create_scenario();
    TeamData* orig_td = NULL;
    int orig_nt = 0;
    swap_to_real_catalog(ctx->state, &orig_td, &orig_nt);
    TeamCatalog* catalog = &ctx->state->catalog;
    ASSERT_EQ(12, catalog->count, "starts with 12 default clubs");

    init_font();
    const UiFrame* ui = test_desktop_frame();
    ClubsMenuState cm;
    init_clubs_menu(&cm, catalog->count);
    KeyStates empty = {0};
    RawInputState raw;
    raw_input_clear(&raw);

    // 1. Club 8 (Pataässät): click its name, type Nordic text, commit with Enter.
    cm.selected_club = 8;
    ClubsLayout lay = clubs_layout(&cm, catalog->count, catalog->teams[8].num_players, ui, LANG_FI);
    PointerState click_name = click_on(lay.kit_name, POINTER_KIND_MOUSE);
    update_clubs_menu(&cm, catalog, &empty, &click_name, ui, LANG_FI, &raw);
    ASSERT_EQ(1, clubs_menu_is_capturing(&cm), "clicking the club name opens it");
    raw_input_push_codepoint(&raw, '!');
    update_clubs_menu(&cm, catalog, &empty, NULL, ui, LANG_FI, &raw);
    raw_input_clear(&raw);
    raw_input_push_key(&raw, PHYS_KEY_ENTER);
    update_clubs_menu(&cm, catalog, &empty, NULL, ui, LANG_FI, &raw);
    ASSERT_EQ(0, clubs_menu_is_capturing(&cm), "Enter commits the name");
    ASSERT_STR_EQ("Pataässät!", catalog->teams[8].name, "the new name keeps its Nordic letters");

    // A gamepad cannot type, so its Action 2 closes a name field it opened, leaving the name as it was.
    KeyStates confirm = release_key(0, KEY_2);
    KeyStates pad_back = release_key(1, KEY_1);
    raw_input_clear(&raw);
    update_clubs_menu(&cm, catalog, &confirm, NULL, ui, LANG_FI, &raw);
    ASSERT_EQ(1, clubs_menu_is_capturing(&cm), "the click left focus on the name; Action 1 reopens it");
    update_clubs_menu(&cm, catalog, &pad_back, NULL, ui, LANG_FI, &raw);
    ASSERT_EQ(0, clubs_menu_is_capturing(&cm), "a pad's Action 2 closes the name field");
    ASSERT_STR_EQ("Pataässät!", catalog->teams[8].name, "cancelling keeps the name");

    // 2. The Wide Stripe pattern pill, and swatch 4 (Crimson Red) for the jersey.
    PointerState click_pat = click_on(lay.kit_pattern[3], POINTER_KIND_MOUSE);
    update_clubs_menu(&cm, catalog, &empty, &click_pat, ui, LANG_FI, &raw);
    ASSERT_EQ(KIT_PATTERN_WIDE_STRIPE, (int)catalog->teams[8].kit.pattern, "the pattern pill sets the pattern");
    PointerState click_swatch = click_on(lay.kit_swatch[4], POINTER_KIND_MOUSE);
    update_clubs_menu(&cm, catalog, &empty, &click_swatch, ui, LANG_FI, &raw);
    ASSERT_EQ(212, (int)catalog->teams[8].kit.jersey.r, "the swatch colours the jersey Crimson");

    PointerState click_away = click_on(lay.kit_choice[1], POINTER_KIND_TOUCH);
    update_clubs_menu(&cm, catalog, &empty, &click_away, ui, LANG_FI, &raw);
    ASSERT_EQ(1, cm.active_kit, "tapping the away preview switches the editor");
    KeyStates pad_up = release_key(1, KEY_UP);
    KeyStates pad_down = release_key(1, KEY_DOWN);
    KeyStates pad_confirm = release_key(1, KEY_2);
    update_clubs_menu(&cm, catalog, &pad_up, NULL, ui, LANG_FI, &raw);
    update_clubs_menu(&cm, catalog, &pad_confirm, NULL, ui, LANG_FI, &raw);
    ASSERT_EQ(0, cm.active_kit, "a gamepad can confirm the home preview");
    update_clubs_menu(&cm, catalog, &pad_down, NULL, ui, LANG_FI, &raw);
    update_clubs_menu(&cm, catalog, &pad_confirm, NULL, ui, LANG_FI, &raw);
    ASSERT_EQ(1, cm.active_kit, "a gamepad can confirm the away preview");
    PointerState click_blue = click_on(lay.kit_swatch[13], POINTER_KIND_MOUSE);
    update_clubs_menu(&cm, catalog, &empty, &click_blue, ui, LANG_FI, &raw);
    ASSERT_EQ(216, catalog->teams[8].alternate_kit.jersey.b, "the away jersey gets the selected blue");
    ASSERT_EQ(212, catalog->teams[8].kit.jersey.r, "editing away leaves the home jersey alone");
    PointerState click_random = click_on(lay.kit_random_colors, POINTER_KIND_MOUSE);
    update_clubs_menu(&cm, catalog, &empty, &click_random, ui, LANG_FI, &raw);
    ASSERT_EQ(212, catalog->teams[8].kit.jersey.r, "random colors only affect the active kit");
    ASSERT_EQ(0, kit_colors_clash(&catalog->teams[8].kit, &catalog->teams[8].alternate_kit), "random colors contrast");

    // 3. The Roster tab: step player 0's speed up to 5 with +, then player 0 down to the second place.
    PointerState click_roster = click_on(ui_tab_strip_item_rect(&lay.tabs, 1), POINTER_KIND_MOUSE);
    update_clubs_menu(&cm, catalog, &empty, &click_roster, ui, LANG_FI, &raw);
    ASSERT_EQ(1, cm.active_tab, "the Roster tab is open");
    ClubsLayout rlay = clubs_layout(&cm, catalog->count, catalog->teams[8].num_players, ui, LANG_FI);
    PointerState click_spd_inc = click_on(rlay.roster_spd_inc[0], POINTER_KIND_MOUSE);
    for (int step = 0; step < 5; step++)
        update_clubs_menu(&cm, catalog, &empty, &click_spd_inc, ui, LANG_FI, &raw);
    ASSERT_EQ(5, catalog->teams[8].players[0].speed, "the speed + stepper reaches speed 5");
    char p0_before[64];
    snprintf(p0_before, sizeof(p0_before), "%s", catalog->teams[8].players[0].name);
    PointerState click_down = click_on(rlay.roster_down[0], POINTER_KIND_MOUSE);
    update_clubs_menu(&cm, catalog, &empty, &click_down, ui, LANG_FI, &raw);
    ASSERT_STR_EQ(p0_before, catalog->teams[8].players[1].name, "Move Down swaps player 0 into the second place");

    // 4. Copy and Delete sit beside the club's name: Copy makes a 13th club, the copy chosen.
    PointerState click_kit = click_on(ui_tab_strip_item_rect(&rlay.tabs, 0), POINTER_KIND_MOUSE);
    update_clubs_menu(&cm, catalog, &empty, &click_kit, ui, LANG_FI, &raw);
    ASSERT_EQ(0, cm.active_tab, "back on the Club & kit tab");
    PointerState click_copy = click_on(lay.kit_copy, POINTER_KIND_MOUSE);
    update_clubs_menu(&cm, catalog, &empty, &click_copy, ui, LANG_FI, &raw);
    ASSERT_EQ(13, catalog->count, "Copy clones the chosen club");
    ASSERT_EQ(12, cm.selected_club, "the copy is the chosen club");
    char source_jersey[8], copied_jersey[8];
    kit_format_hex_color(catalog->teams[8].kit.jersey, source_jersey);
    kit_format_hex_color(catalog->teams[12].kit.jersey, copied_jersey);
    ASSERT_STR_EQ(source_jersey, copied_jersey, "copy keeps the home jersey");
    kit_format_hex_color(catalog->teams[8].alternate_kit.jersey, source_jersey);
    kit_format_hex_color(catalog->teams[12].alternate_kit.jersey, copied_jersey);
    ASSERT_STR_EQ(source_jersey, copied_jersey, "copy keeps the away jersey");

    // 5. Delete is two clicks; Back disarms an armed Delete before anything else.
    PointerState click_del = click_on(lay.kit_delete, POINTER_KIND_MOUSE);
    update_clubs_menu(&cm, catalog, &empty, &click_del, ui, LANG_FI, &raw);
    ASSERT_EQ(1, cm.confirm_delete, "the first click arms Delete");
    KeyStates back = release_key(0, KEY_1);
    ASSERT_EQ(SCREEN_STAY, (int)update_clubs_menu(&cm, catalog, &back, NULL, ui, LANG_FI, &raw), "Back disarms it");
    ASSERT_EQ(0, cm.confirm_delete, "Delete is disarmed");
    update_clubs_menu(&cm, catalog, &empty, &click_del, ui, LANG_FI, &raw);
    update_clubs_menu(&cm, catalog, &empty, &click_del, ui, LANG_FI, &raw);
    ASSERT_EQ(12, catalog->count, "the second click deletes the copy");

    // 6. Back steps out of the club's workspace to its list, and from the list out of the screen.
    cm.focus = 6; // a control in the workspace
    ASSERT_EQ(
        SCREEN_STAY, (int)update_clubs_menu(&cm, catalog, &back, NULL, ui, LANG_FI, &raw), "Back from the workspace"
    );
    ASSERT_EQ(0, cm.focus, "returns to the club list");
    ASSERT_EQ(
        SCREEN_BACK, (int)update_clubs_menu(&cm, catalog, &back, NULL, ui, LANG_FI, &raw), "Back from the list leaves"
    );

    // 7. Export writes a readable slug in <root>/export/, Reset restores stock, and Import opens the file picker modal.
    cm.selected_club = 8;
    lay = clubs_layout(&cm, catalog->count, catalog->teams[8].num_players, ui, LANG_FI);
    PointerState click_export = click_on(lay.btn_export, POINTER_KIND_MOUSE);
    update_clubs_menu(&cm, catalog, &empty, &click_export, ui, LANG_FI, &raw);
    ASSERT_EQ(STR_CLUBS_EXPORTED_FMT, cm.status_id, "Export writes the club file and reports its path");
    ASSERT(strstr(cm.status_arg, "pataassat.xml") != NULL, "Export uses a human-readable ASCII slug filename");
    ASSERT(cm.status_flash > 0, "Export flashes feedback");

    PointerState click_reset = click_on(lay.btn_reset, POINTER_KIND_MOUSE);
    update_clubs_menu(&cm, catalog, &empty, &click_reset, ui, LANG_FI, &raw);
    ASSERT_EQ(1, cm.confirm_reset, "the first click arms Reset");
    update_clubs_menu(&cm, catalog, &empty, &click_reset, ui, LANG_FI, &raw);
    ASSERT_EQ(0, cm.confirm_reset, "the second restores");
    ASSERT_STR_EQ("Pataässät", catalog->teams[8].name, "the shipped name is back");

    PointerState click_import = click_on(lay.btn_import, POINTER_KIND_MOUSE);
    update_clubs_menu(&cm, catalog, &empty, &click_import, ui, LANG_FI, &raw);
    ASSERT_EQ(1, cm.import_open, "Import opens the desktop file picker modal");
    ASSERT(cm.import_count >= 1, "picker finds the exported club XML");
    ASSERT(strstr(cm.import_dir, "export") != NULL, "picker shows the export folder path");
    int found_exported = -1;
    for (int i = 0; i < cm.import_count; i++) {
        if (strcmp(cm.import_items[i].filename, "pataassat.xml") == 0) found_exported = i;
    }
    ASSERT(found_exported >= 0, "exported club is listed with its filename");
    ASSERT_STR_EQ("Pataässät!", cm.import_items[found_exported].club_name, "picker previews the club name from XML");
    cm.import_selected = found_exported;
    ClubsImportLayout il = clubs_import_layout(cm.import_count, ui);
    PointerState click_modal_import = click_on(il.btn_import, POINTER_KIND_MOUSE);
    update_clubs_menu(&cm, catalog, &empty, &click_modal_import, ui, LANG_FI, &raw);
    ASSERT_EQ(0, cm.import_open, "confirming Import closes the modal");
    ASSERT_EQ(STR_CLUBS_IMPORTED_FMT, cm.status_id, "Import loads the chosen exported club back");
    ASSERT_STR_EQ("Pataässät!", catalog->teams[8].name, "Import restored the edited club name");

    // Re-open Import modal and verify Close/Back dismisses it cleanly without modifying clubs.
    update_clubs_menu(&cm, catalog, &empty, &click_import, ui, LANG_FI, &raw);
    ASSERT_EQ(1, cm.import_open, "Import modal opens again");
    ASSERT_EQ(
        SCREEN_STAY, (int)update_clubs_menu(&cm, catalog, &back, NULL, ui, LANG_FI, &raw),
        "Back closes the Import modal"
    );
    ASSERT_EQ(0, cm.import_open, "Import modal is closed");

    clean_font();
    restore_synth_catalog(ctx->state, orig_td, orig_nt);
    cleanup_scenario(ctx);
    if (prev_home) setenv("HOME", prev_home, 1);
    return TEST_PASSED;
}

// --- A name can be typed without a keyboard: touch and gamepads get the on-screen one ---

static PointerState tap_key(int key)
{
    return click_on(ui_keyboard_layout(test_desktop_frame()).key[key], POINTER_KIND_TOUCH);
}

static int key_labelled(const UiKeyboard* kb, const char* label)
{
    for (int k = 0; k < UI_KEYBOARD_KEY_COUNT; k++) {
        if (strcmp(ui_keyboard_key_label(kb, k, LANG_FI), label) == 0) return k;
    }
    return -1;
}

int test_clubs_names_type_by_touch_and_gamepad_on_the_on_screen_keyboard(void)
{
    const char* prev_home = getenv("HOME");
    mkdir("/tmp/pnb_test_keyboard_home", 0755);
    setenv("HOME", "/tmp/pnb_test_keyboard_home", 1);
    init_font();
    const UiFrame* ui = test_desktop_frame();
    ScenarioContext* ctx = create_scenario();
    TeamData* orig_td = NULL;
    int orig_nt = 0;
    swap_to_real_catalog(ctx->state, &orig_td, &orig_nt);
    TeamCatalog* catalog = &ctx->state->catalog;
    KeyStates empty = {0};
    RawInputState raw;
    raw_input_clear(&raw);

    ClubsMenuState cm;
    init_clubs_menu(&cm, catalog->count);
    cm.selected_club = 3;
    const ClubsLayout lay = clubs_layout(&cm, catalog->count, catalog->teams[3].num_players, ui, LANG_FI);

    // A mouse opens and cancels an edit without a physical keyboard.
    PointerState mouse = click_on(lay.kit_name, POINTER_KIND_MOUSE);
    update_clubs_menu(&cm, catalog, &empty, &mouse, ui, LANG_FI, &raw);
    ASSERT_EQ(1, clubs_menu_is_capturing(&cm), "a click opens the club name");
    PointerState mouse_cancel = click_on(
        ui_keyboard_layout(ui).key[key_labelled(&cm.keyboard, i18n_get(LANG_FI, STR_KEYBOARD_CANCEL))],
        POINTER_KIND_MOUSE
    );
    update_clubs_menu(&cm, catalog, &empty, &mouse_cancel, ui, LANG_FI, &raw);
    ASSERT_EQ(0, clubs_menu_is_capturing(&cm), "clicking Cancel closes the field");

    // A tap opens it with the on-screen keyboard; Erase, a letter and Done rename the club.
    PointerState tap = click_on(lay.kit_name, POINTER_KIND_TOUCH);
    update_clubs_menu(&cm, catalog, &empty, &tap, ui, LANG_FI, &raw);
    PointerState erase = tap_key(key_labelled(&cm.keyboard, i18n_get(LANG_FI, STR_KEYBOARD_ERASE)));
    update_clubs_menu(&cm, catalog, &empty, &erase, ui, LANG_FI, &raw);
    PointerState letter = tap_key(key_labelled(&cm.keyboard, "x"));
    update_clubs_menu(&cm, catalog, &empty, &letter, ui, LANG_FI, &raw);
    ASSERT_EQ(1, clubs_menu_is_capturing(&cm), "tapping keys keeps the field open");
    PointerState done = tap_key(key_labelled(&cm.keyboard, i18n_get(LANG_FI, STR_KEYBOARD_DONE)));
    update_clubs_menu(&cm, catalog, &empty, &done, ui, LANG_FI, &raw);
    ASSERT_EQ(0, clubs_menu_is_capturing(&cm), "Done commits the name");
    ASSERT_STR_EQ("Jypx", catalog->teams[3].name, "touch typed the new name");

    // A gamepad's Action 1 on the field brings the keyboard up with focus on Done; the arrows walk the keys.
    KeyStates confirm = release_key(0, KEY_2);
    update_clubs_menu(&cm, catalog, &confirm, NULL, ui, LANG_FI, &raw);
    KeyStates left = release_key(0, KEY_LEFT);
    update_clubs_menu(&cm, catalog, &left, NULL, ui, LANG_FI, &raw);
    update_clubs_menu(&cm, catalog, &left, NULL, ui, LANG_FI, &raw);
    ASSERT_STR_EQ(".", ui_keyboard_key_label(&cm.keyboard, cm.keyboard.focus, LANG_FI), "period is left of Cancel");
    update_clubs_menu(&cm, catalog, &confirm, NULL, ui, LANG_FI, &raw);
    update_clubs_menu(&cm, catalog, &left, NULL, ui, LANG_FI, &raw);
    ASSERT_STR_EQ(
        i18n_get(LANG_FI, STR_KEYBOARD_SPACE), ui_keyboard_key_label(&cm.keyboard, cm.keyboard.focus, LANG_FI),
        "Space is left of period"
    );
    update_clubs_menu(&cm, catalog, &confirm, NULL, ui, LANG_FI, &raw);
    ASSERT_STR_EQ("Jypx. ", cm.edit_buf, "Action 1 types the focused key");

    KeyStates pad_back = release_key(0, KEY_1);
    update_clubs_menu(&cm, catalog, &pad_back, NULL, ui, LANG_FI, &raw);
    ASSERT_EQ(0, clubs_menu_is_capturing(&cm), "Action 2 cancels");
    ASSERT_STR_EQ("Jypx", catalog->teams[3].name, "a cancelled edit keeps the name");

    update_clubs_menu(&cm, catalog, &confirm, NULL, ui, LANG_FI, &raw);
    raw_input_push_key(&raw, PHYS_KEY_UP);
    update_clubs_menu(&cm, catalog, &empty, NULL, ui, LANG_FI, &raw);
    raw_input_clear(&raw);
    raw_input_push_key(&raw, PHYS_KEY_ENTER);
    update_clubs_menu(&cm, catalog, &empty, NULL, ui, LANG_FI, &raw);
    ASSERT_EQ(1, clubs_menu_is_capturing(&cm), "Enter at the focused Erase key does not close the dialog");
    ASSERT_STR_EQ("Jyp", cm.edit_buf, "physical arrows and Enter can select an on-screen key");

    raw_input_clear(&raw);
    raw_input_push_key(&raw, PHYS_KEY_W);
    raw_input_push_codepoint(&raw, 'w');
    update_clubs_menu(&cm, catalog, &empty, NULL, ui, LANG_FI, &raw);
    ASSERT_STR_EQ("Jypw", cm.edit_buf, "a printable direction binding types in the dialog");
    raw_input_clear(&raw);
    raw_input_push_key(&raw, PHYS_KEY_ENTER);
    update_clubs_menu(&cm, catalog, &empty, NULL, ui, LANG_FI, &raw);
    ASSERT_EQ(0, clubs_menu_is_capturing(&cm), "after typing, Enter saves and closes the dialog");
    ASSERT_STR_EQ("Jypw", catalog->teams[3].name, "keyboard editing saves the name");

    char max_name[2 * ROSTER_NAME_MAX_CHARS + 1];
    for (size_t i = 0; i + 1u < sizeof(max_name); i += 2u)
        memcpy(max_name + i, "\xC3\xA4", 2);
    max_name[sizeof(max_name) - 1u] = '\0';
    char imported[sizeof(max_name) + 2u];
    snprintf(imported, sizeof(imported), "%s\xC3\xA4", max_name);
    TeamData* club = &catalog->teams[3];
    ASSERT_EQ(0, team_catalog_set_club_name(club, imported), "load a name longer than the editor permits");
    ASSERT_EQ(0, team_catalog_set_player_name(&club->players[0], imported), "load a long roster name");

    for (int player = 0; player <= 1; player++) {
        raw_input_clear(&raw);
        PointerState field = mouse;
        if (player) {
            PointerState roster_tab = click_on(ui_tab_strip_item_rect(&lay.tabs, 1), POINTER_KIND_MOUSE);
            update_clubs_menu(&cm, catalog, &empty, &roster_tab, ui, LANG_FI, &raw);
            ClubsLayout rlay = clubs_layout(&cm, catalog->count, club->num_players, ui, LANG_FI);
            field = click_on(rlay.roster_name[0], POINTER_KIND_MOUSE);
        }
        update_clubs_menu(&cm, catalog, &empty, &field, ui, LANG_FI, &raw);
        ASSERT_STR_EQ(max_name, cm.edit_buf, "long names open at a complete character boundary");
        update_clubs_menu(&cm, catalog, &empty, &done, ui, LANG_FI, &raw);
        ASSERT_STR_EQ(
            imported, player ? club->players[0].name : club->name, "Done without typing preserves the original"
        );

        update_clubs_menu(&cm, catalog, &empty, &field, ui, LANG_FI, &raw);
        raw_input_push_key(&raw, PHYS_KEY_BACKSPACE);
        for (int i = 0; i < ROSTER_NAME_MAX_CHARS; i++)
            update_clubs_menu(&cm, catalog, &empty, NULL, ui, LANG_FI, &raw);
        ASSERT_STR_EQ("", cm.edit_buf, "backspace erases one complete letter at a time");
        raw_input_clear(&raw);
        raw_input_push_codepoint(&raw, 0xE4u);
        for (int i = 0; i <= ROSTER_NAME_MAX_CHARS; i++)
            update_clubs_menu(&cm, catalog, &empty, NULL, ui, LANG_FI, &raw);
        ASSERT_STR_EQ(max_name, cm.edit_buf, "the character cap accepts all 18 two-byte letters and rejects the 19th");
        raw_input_clear(&raw);
        update_clubs_menu(&cm, catalog, &empty, &done, ui, LANG_FI, &raw);
        ASSERT_EQ(WRITE_COMPLETE, cm.write_status, "a maximum-length name saves successfully");
    }
    clean_font();

    char clubs_dir[PATH_MAX];
    TeamCatalog reloaded = {0};
    ASSERT_EQ(0, platform_get_profile_clubs_dir(clubs_dir, sizeof(clubs_dir)), "test profile clubs directory");
    ASSERT_EQ(0, fill_player_data_from_profile(&reloaded, "data/teams.xml", clubs_dir), "the edited profile reloads");
    ASSERT_STR_EQ(max_name, reloaded.teams[3].name, "the full club name survives XML");
    ASSERT_STR_EQ(max_name, reloaded.teams[3].players[0].name, "the full player name survives XML");
    GameSetup setup = new_match_setup(GAME_MODE_NORMAL, CONTROL_PLAYER_1, CONTROL_AI);
    setup.teams[0].club = 3;
    BattingOrderState order = {0};
    enter_batting_order(&order, 0, &setup, reloaded.teams);
    ASSERT_STR_EQ(max_name, order.players[0].name, "the batting-order snapshot keeps the whole name");
    clean_player_data(&reloaded);

    restore_synth_catalog(ctx->state, orig_td, orig_nt);
    cleanup_scenario(ctx);
    if (prev_home) setenv("HOME", prev_home, 1);
    return TEST_PASSED;
}

// =============================================================================
// The pointer on every kind of control
// =============================================================================

int test_menus_pointer_click_hover_scroll_and_pause_overlay(void)
{
    ScenarioContext* ctx = create_scenario();
    KeyStates empty = {0};

    // 1. Front: a stationary mouse never takes focus; a moving one does; a click chooses.
    {
        Language lang = LANG_FI;
        FrontMenuState fm;
        init_front_menu_state(&fm);
        PointerState hover_idle = {.active = 1, .kind = POINTER_KIND_MOUSE, .x = 960.0f, .y = 399.0f, .moved = 0};
        update_front_menu(&fm, &empty, &hover_idle, test_desktop_frame(), &lang);
        ASSERT_EQ(FRONT_ITEM_PLAY, fm.focus, "a stationary mouse does not take focus");
        PointerState hover_move = {.active = 1, .kind = POINTER_KIND_MOUSE, .x = 960.0f, .y = 399.0f, .moved = 1};
        update_front_menu(&fm, &empty, &hover_move, test_desktop_frame(), &lang);
        ASSERT_EQ(FRONT_ITEM_SEASON, fm.focus, "a moving mouse takes focus to Season");
        PointerState click_lang = make_click(820.0f, 740.0f, POINTER_KIND_TOUCH);
        ASSERT_EQ(
            SCREEN_STAY, (int)update_front_menu(&fm, &empty, &click_lang, test_desktop_frame(), &lang),
            "Language changes in place"
        );
        ASSERT_EQ(LANG_EN, (int)lang, "clicking Language toggles the locale");
        PointerState click_play = make_click(960.0f, 319.0f, POINTER_KIND_TOUCH);
        ASSERT_EQ(
            SCREEN_DONE, (int)update_front_menu(&fm, &empty, &click_play, test_desktop_frame(), &lang),
            "a click on Quick Match chooses it"
        );
        ASSERT_EQ(FRONT_ITEM_PLAY, (int)front_menu_chosen(&fm), "Quick Match is chosen");
    }

    // 2. Matchup with twelve clubs: the wheel reveals the last, a click chooses it, Side Select goes on.
    {
        GameSetup setup = new_match_setup(GAME_MODE_NORMAL, CONTROL_AI, CONTROL_AI);
        MatchupState ms;
        unsigned int rng = 11u;
        enter_matchup(&ms, &setup, 12);
        const UiFrame short_window = test_frame(1200, 500, 1.0f, UI_POINTER_FINE); // too short for twelve rows
        const MatchupLayout at = matchup_layout(&ms, &short_window);
        const UiRect list = at.list[0].viewport;
        PointerState wheel = {
            .active = 1, .kind = POINTER_KIND_MOUSE, .x = list.x + 60.0f, .y = list.y + 60.0f, .scroll_y = 900.0f
        };
        update_matchup_menu(&ms, &empty, &wheel, &short_window, &rng);
        ASSERT(ms.scroll[0].scroll_y > 100.0f, "the wheel scrolls Team 1's list");
        PointerState click_last = make_click(list.x + 60.0f, list.y + list.h - 20.0f, POINTER_KIND_TOUCH);
        ASSERT_EQ(
            SCREEN_STAY, (int)update_matchup_menu(&ms, &empty, &click_last, &short_window, &rng), "a row click stays"
        );
        ASSERT_EQ(11, ms.clubs[0], "and chooses the club scrolled into view");
        PointerState click_next = click_on(at.at.way_on, POINTER_KIND_TOUCH);
        ASSERT_EQ(
            SCREEN_DONE, (int)update_matchup_menu(&ms, &empty, &click_next, &short_window, &rng), "Side Select goes on"
        );
    }

    // 3. Batting order: a tap marks, the same tap unmarks, another swaps, Continue finishes.
    {
        GameSetup setup = new_match_setup(GAME_MODE_NORMAL, CONTROL_PLAYER_1, CONTROL_AI);
        BattingOrderState bo;
        enter_batting_order(&bo, 0, &setup, ctx->state->match_rosters);
        const LineUpLayout at = batting_order_layout(test_desktop_frame());
        PointerState tap0 = click_on(ui_grid_item(&at.table.rows, &bo.scroll, 0), POINTER_KIND_TOUCH);
        update_batting_order_menu(&bo, &empty, &tap0, test_desktop_frame());
        ASSERT_EQ(0, bo.mark, "tapping the first row marks it");
        update_batting_order_menu(&bo, &empty, &tap0, test_desktop_frame());
        ASSERT_EQ(-1, bo.mark, "tapping it again unmarks it");
        update_batting_order_menu(&bo, &empty, &tap0, test_desktop_frame());
        PointerState tap2 = click_on(ui_grid_item(&at.table.rows, &bo.scroll, 2), POINTER_KIND_TOUCH);
        update_batting_order_menu(&bo, &empty, &tap2, test_desktop_frame());
        ASSERT_EQ(2, bo.batting_order[0], "the first place holds player 2");
        ASSERT_EQ(0, bo.batting_order[2], "the third place holds player 0");
        PointerState tap_cont = click_on(at.at.way_on, POINTER_KIND_TOUCH);
        ASSERT_EQ(
            SCREEN_DONE, (int)update_batting_order_menu(&bo, &empty, &tap_cont, test_desktop_frame()),
            "Continue finishes"
        );
    }

    // 4. Hutunkeitto: holding + widens the grip, Ready locks it, a click on a card chooses.
    {
        GameSetup setup = new_match_setup(GAME_MODE_NORMAL, CONTROL_PLAYER_1, CONTROL_AI);
        HutunkeittoState hk;
        unsigned int rng = 55u;
        enter_hutunkeitto(&hk, 1, &setup);
        for (int f = 0; f < 100 && hk.phase < HUTUNKEITTO_GRIP; f++)
            update_hutunkeitto_menu(&hk, &empty, NULL, test_desktop_frame(), &setup, &rng);
        ASSERT_EQ(HUTUNKEITTO_GRIP, (int)hk.phase, "the grip");
        const HutunkeittoLayout at = hutunkeitto_layout(test_desktop_frame());
        PointerState hold_plus = click_on(at.wider[0], POINTER_KIND_TOUCH);
        hold_plus.clicked = hold_plus.released = 0;
        hold_plus.down = 1;
        update_hutunkeitto_menu(&hk, &empty, &hold_plus, test_desktop_frame(), &setup, &rng);
        ASSERT(hk.left_scale_count > 0, "holding + widens the grip");
        PointerState click_ready = click_on(at.ready[0], POINTER_KIND_TOUCH);
        update_hutunkeitto_menu(&hk, &empty, &click_ready, test_desktop_frame(), &setup, &rng);
        ASSERT_EQ(1, hk.left_ready, "Ready locks the grip");
        setup.hutunkeitto_winner = 0;
        enter_hutunkeitto(&hk, 0, &setup);
        PointerState click_t2 = click_on(at.choice[1], POINTER_KIND_TOUCH);
        ASSERT_EQ(
            SCREEN_DONE, (int)update_hutunkeitto_menu(&hk, &empty, &click_t2, test_desktop_frame(), &setup, &rng),
            "a card click chooses"
        );
        finish_hutunkeitto(&hk, &setup);
        ASSERT_EQ(1, setup.plays_first, "Team 2 bats first");
    }

    // 5. The pause card's buttons.
    {
        int focus = 0;
        PointerState click_exit = click_on(hud_pause_item(test_desktop_frame(), 1), POINTER_KIND_MOUSE);
        ASSERT_EQ(
            PAUSE_ACTION_MAIN_MENU, (int)update_pause_menu(&focus, &empty, &click_exit, test_desktop_frame()),
            "Main menu leaves"
        );
        PointerState click_resume = click_on(hud_pause_item(test_desktop_frame(), 0), POINTER_KIND_TOUCH);
        ASSERT_EQ(
            PAUSE_ACTION_RESUME, (int)update_pause_menu(&focus, &empty, &click_resume, test_desktop_frame()),
            "Resume resumes"
        );
    }

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

// =============================================================================
// Every screen speaks one grammar
// =============================================================================
//
// Each probe opens a screen and drives it through one tick, returning what the screen asked of the router and
// where its focus rests. The table holds what every screen shares: Action 2 and the pause key lead back, from
// the opening focus, and Action 1 on a control does exactly what a click on it does.

typedef struct {
    ScenarioContext* ctx;
    GameSetup setup;
    KeyBindings bindings;
    Language language;
} ProbeWorld;

typedef struct {
    const char* name;
    size_t size; // the screen state's size, so a probe can be copied and replayed
    int back_pad; // the pad whose Action 2 is the screen's own (a team's screen hears only its team's pad)
    void (*open)(void* state, ProbeWorld* world);
    ScreenResult (*step)(void* state, ProbeWorld* world, const KeyStates* keys, const PointerState* pointer);
    UiRect (*opening_control)(const void* state); // the rect of the control focus opens on
} ScreenProbe;

static UiRect rect_at(float x, float y, float w, float h)
{
    return (UiRect){x, y, w, h};
}

static void open_front(void* s, ProbeWorld* w)
{
    (void)w;
    init_front_menu_state(s);
}
static ScreenResult step_front(void* s, ProbeWorld* w, const KeyStates* k, const PointerState* p)
{
    return update_front_menu(s, k, p, test_desktop_frame(), &w->language);
}
static UiRect front_opening(const void* s)
{
    (void)s;
    return rect_at(700.0f, 286.0f, 520.0f, 66.0f); // Quick Match
}

static void open_matchup(void* s, ProbeWorld* w)
{
    MatchupState* m = s;
    enter_matchup(m, &w->setup, w->ctx->state->match_roster_count);
    m->focus = MATCHUP_FOCUS_NEXT; // Side Select, the screen's main action
}
static ScreenResult step_matchup(void* s, ProbeWorld* w, const KeyStates* k, const PointerState* p)
{
    unsigned int seed = 5u;
    return update_matchup_menu(s, k, p, test_desktop_frame(), &seed);
}
static UiRect matchup_opening(const void* s)
{
    return matchup_layout(s, test_desktop_frame()).at.way_on;
}

static void open_batting_order(void* s, ProbeWorld* w)
{
    enter_batting_order(s, 1, &w->setup, w->ctx->state->match_rosters);
}
static ScreenResult step_batting_order(void* s, ProbeWorld* w, const KeyStates* k, const PointerState* p)
{
    return update_batting_order_menu(s, k, p, test_desktop_frame());
}
static UiRect line_up_opening(const void* s)
{
    (void)s;
    return batting_order_layout(test_desktop_frame()).at.way_on; // the contest's stands in the same place
}

static void open_contest_line_up(void* s, ProbeWorld* w)
{
    enter_contest_line_up(s, 1, &w->setup, w->ctx->state->match_rosters);
}
static ScreenResult step_contest_line_up(void* s, ProbeWorld* w, const KeyStates* k, const PointerState* p)
{
    return update_contest_line_up_menu(s, k, p, test_desktop_frame());
}

static void open_hutunkeitto_choice(void* s, ProbeWorld* w)
{
    w->setup.hutunkeitto_winner = 1;
    enter_hutunkeitto(s, 0, &w->setup);
}
static ScreenResult step_hutunkeitto(void* s, ProbeWorld* w, const KeyStates* k, const PointerState* p)
{
    unsigned int seed = 5u;
    return update_hutunkeitto_menu(s, k, p, test_desktop_frame(), &w->setup, &seed);
}
static UiRect hutunkeitto_opening(const void* s)
{
    (void)s;
    return hutunkeitto_layout(test_desktop_frame()).choice[0]; // Team 1 bats first
}

static void open_help(void* s, ProbeWorld* w)
{
    (void)w;
    init_help_menu(s);
}
static ScreenResult step_help(void* s, ProbeWorld* w, const KeyStates* k, const PointerState* p)
{
    return update_help_menu(s, k, p, test_desktop_frame(), w->language);
}
static UiRect help_opening(const void* s)
{
    (void)s;
    return help_layout(0, test_desktop_frame(), LANG_FI).at.way_on;
}

static void open_controls(void* s, ProbeWorld* w)
{
    (void)w;
    init_controls_menu(s);
}
static ScreenResult step_controls(void* s, ProbeWorld* w, const KeyStates* k, const PointerState* p)
{
    RawInputState raw;
    raw_input_clear(&raw);
    return update_controls_menu(s, &w->bindings, k, p, test_desktop_frame(), w->language, &raw);
}

static void open_clubs(void* s, ProbeWorld* w)
{
    ClubsMenuState* c = s;
    init_clubs_menu(c, w->ctx->state->catalog.count);
    c->focus = 3; // Reset Edits
}
static ScreenResult step_clubs(void* s, ProbeWorld* w, const KeyStates* k, const PointerState* p)
{
    RawInputState raw;
    raw_input_clear(&raw);
    return update_clubs_menu(s, &w->ctx->state->catalog, k, p, test_desktop_frame(), w->language, &raw);
}
static UiRect clubs_opening(const void* s)
{
    return clubs_layout(s, 12, 12, test_desktop_frame(), LANG_FI).btn_reset;
}

static void open_period_summary(void* s, ProbeWorld* w)
{
    enter_period_summary(s, MATCH_FLOW_BETWEEN_PERIODS, w->ctx->state->rules);
}
static ScreenResult step_period_summary(void* s, ProbeWorld* w, const KeyStates* k, const PointerState* p)
{
    (void)s;
    (void)w;
    return update_period_summary_menu(k, p, test_desktop_frame());
}
static UiRect summary_opening(const void* s)
{
    (void)s;
    return ui_way_on_rect(test_desktop_frame()); // Continue
}

static void open_season(void* s, ProbeWorld* w)
{
    init_season_menu(s, w->ctx->state->season);
}
static ScreenResult step_season(void* s, ProbeWorld* w, const KeyStates* k, const PointerState* p)
{
    SeasonMatchLaunch launch;
    unsigned int seed = 5u;
    return update_season_menu(
        s, &w->ctx->state->season, &w->ctx->state->catalog, k, p, test_desktop_frame(), w->language, &launch, &seed
    );
}
static UiRect season_opening(const void* s)
{
    (void)s;
    // New season, the first button without a season
    return season_entry_layout(NULL, test_desktop_frame()).item[SEASON_ENTRY_NEW];
}

int test_every_screen_speaks_one_grammar(void)
{
    const char* prev_home = getenv("HOME");
    mkdir("/tmp/pnb_test_grammar_home", 0755);
    setenv("HOME", "/tmp/pnb_test_grammar_home", 1);
    ProbeWorld world = {
        .ctx = create_scenario(),
        .setup = new_match_setup(GAME_MODE_NORMAL, CONTROL_PLAYER_1, CONTROL_PLAYER_2),
        .language = LANG_FI,
    };
    key_config_set_defaults(&world.bindings);
    TeamData* orig_td = NULL;
    int orig_nt = 0;
    swap_to_real_catalog(world.ctx->state, &orig_td, &orig_nt);

    init_font();
    const ScreenProbe probes[] = {
        {"front", sizeof(FrontMenuState), 0, open_front, step_front, front_opening},
        {"matchup", sizeof(MatchupState), 0, open_matchup, step_matchup, matchup_opening},
        {"batting order (team 2)", sizeof(BattingOrderState), 1, open_batting_order, step_batting_order,
         line_up_opening},
        {"contest line-up (team 2)", sizeof(ContestLineUpState), 1, open_contest_line_up, step_contest_line_up,
         line_up_opening},
        {"hutunkeitto choice", sizeof(HutunkeittoState), 1, open_hutunkeitto_choice, step_hutunkeitto,
         hutunkeitto_opening},
        {"help", sizeof(HelpMenuState), 0, open_help, step_help, help_opening},
        {"controls", sizeof(ControlsMenuState), 0, open_controls, step_controls, NULL},
        {"clubs", sizeof(ClubsMenuState), 0, open_clubs, step_clubs, clubs_opening},
        {"period summary", sizeof(PeriodSummaryState), 0, open_period_summary, step_period_summary, summary_opening},
        {"season", sizeof(SeasonMenuState), 0, open_season, step_season, season_opening},
    };

    // Any screen's state, aligned for every one of them.
    typedef union {
        FrontMenuState front;
        MatchupState matchup;
        BattingOrderState batting_order;
        ContestLineUpState contest_line_up;
        HutunkeittoState hutunkeitto;
        HelpMenuState help;
        ControlsMenuState controls;
        ClubsMenuState clubs;
        PeriodSummaryState period_summary;
        SeasonMenuState season;
    } AnyScreenState;
    AnyScreenState state_buf;
    AnyScreenState other_buf;
    void* state = &state_buf;
    void* other = &other_buf;
    char msg[160];
    for (size_t i = 0; i < sizeof(probes) / sizeof(probes[0]); i++) {
        const ScreenProbe* pr = &probes[i];
        ASSERT(pr->size <= sizeof(AnyScreenState), "the probe buffer holds every screen state");

        // Action 2 on the screen's own pad leads back: out of the screen, or out of its innermost layer.
        memset(state, 0, sizeof(AnyScreenState));
        pr->open(state, &world);
        KeyStates back = release_key(pr->back_pad, KEY_1);
        ScreenResult r = pr->step(state, &world, &back, NULL);
        snprintf(msg, sizeof(msg), "%s: Action 2 leads back", pr->name);
        if (i == 4) { // Hutunkeitto is on the field: Back opens the Pause card rather than rewinding
            ASSERT_EQ(SCREEN_STAY, (int)r, msg);
            ASSERT_EQ(1, state_buf.hutunkeitto.paused, "hutunkeitto choice: Back opens Pause card");
            r = pr->step(state, &world, &back, NULL);
            ASSERT_EQ(SCREEN_STAY, (int)r, "hutunkeitto choice: Back again closes Pause card");
            ASSERT_EQ(0, state_buf.hutunkeitto.paused, "hutunkeitto choice: Pause card closed");
        } else {
            if (i == 7) { // Clubs opens in its workspace: Back first returns to the club list, then leaves
                ASSERT_EQ(SCREEN_STAY, (int)r, msg);
                r = pr->step(state, &world, &back, NULL);
            }
            ASSERT_EQ(SCREEN_BACK, (int)r, msg);
        }

        // The shared pause key does what Action 2 does, on every screen.
        memset(state, 0, sizeof(AnyScreenState));
        memset(other, 0, sizeof(AnyScreenState));
        pr->open(state, &world);
        pr->open(other, &world);
        KeyStates pause = release_key(0, KEY_HOME);
        snprintf(msg, sizeof(msg), "%s: the pause key is Back", pr->name);
        ASSERT_EQ((int)pr->step(other, &world, &back, NULL), (int)pr->step(state, &world, &pause, NULL), msg);
        ASSERT_EQ(0, memcmp(state, other, pr->size), msg);

        // Action 1 on the focused control does exactly what a click on it does.
        if (pr->opening_control == NULL) continue;
        memset(state, 0, sizeof(AnyScreenState));
        memset(other, 0, sizeof(AnyScreenState));
        pr->open(state, &world);
        pr->open(other, &world);
        KeyStates confirm = release_key(pr->back_pad, KEY_2);
        const PointerState click = click_on(pr->opening_control(state), POINTER_KIND_MOUSE);
        KeyStates none = {0};
        world.language = LANG_FI;
        const ScreenResult by_key = pr->step(state, &world, &confirm, NULL);
        world.language = LANG_FI;
        const ScreenResult by_click = pr->step(other, &world, &none, &click);
        world.language = LANG_FI;
        snprintf(msg, sizeof(msg), "%s: Action 1 does what a click does", pr->name);
        ASSERT_EQ((int)by_key, (int)by_click, msg);
        ASSERT_EQ(0, memcmp(state, other, pr->size), msg);
    }

    clean_font();
    restore_synth_catalog(world.ctx->state, orig_td, orig_nt);
    cleanup_scenario(world.ctx);
    if (prev_home) setenv("HOME", prev_home, 1);
    return TEST_PASSED;
}

// =============================================================================
// Every control a pointer can press is reachable with the arrows
// =============================================================================
//
// A breadth-first walk over the four arrows from a screen's opening focus, counting the distinct focus values
// reached. A screen's tab strip changes the controls on offer without moving focus, so the walk tells states apart
// by focus and by the tab or page shown. Each count is the number of controls the screen draws for the pointer, so
// a control the arrows cannot reach (a dead end in the layout) turns the count short.

// One arrow on a copy of a screen: returns where focus rests, and writes the tab or page shown (0 on a screen
// without tabs) to `*view`.
typedef int (*MenuArrowStep)(void* menu_state, void* ctx, int arrow_key, int* view);

static int reachable_focus_count_bfs(
    const void* start, size_t size, int start_focus, int fixed_view, void* ctx, MenuArrowStep step
)
{
    enum { MAX_FOCUS = 256, MAX_VIEWS = 8, MAX_STATES = MAX_FOCUS * MAX_VIEWS };
    const int arrows[4] = {KEY_UP, KEY_DOWN, KEY_LEFT, KEY_RIGHT};
    unsigned char seen_state[MAX_STATES] = {0};
    unsigned char seen_focus[MAX_FOCUS] = {0};
    char* queue = malloc(size * MAX_STATES);
    char* scratch = malloc(size);
    int head = 0;
    int tail = 1;
    int count = 1;
    memcpy(queue, start, size);
    seen_focus[start_focus] = 1; // the opening state itself may be met again once, under its own view
    while (head < tail) {
        for (int a = 0; a < 4; a++) {
            memcpy(scratch, queue + (size_t)head * size, size);
            int view = 0;
            const int focus = step(scratch, ctx, arrows[a], &view);
            if (focus < 0 || focus >= MAX_FOCUS || view < 0 || view >= MAX_VIEWS) continue;
            if (fixed_view >= 0 && view != fixed_view) continue;
            const int key = view * MAX_FOCUS + focus;
            if (seen_state[key]) continue;
            seen_state[key] = 1;
            if (!seen_focus[focus]) {
                seen_focus[focus] = 1;
                count++;
            }
            memcpy(queue + (size_t)tail * size, scratch, size);
            tail++;
        }
        head++;
    }
    free(scratch);
    free(queue);
    return count;
}

static int reachable_focus_count(const void* start, size_t size, int start_focus, void* ctx, MenuArrowStep step)
{
    return reachable_focus_count_bfs(start, size, start_focus, -1, ctx, step);
}

static int reachable_focus_count_in_view(
    const void* start, size_t size, int start_focus, int fixed_view, void* ctx, MenuArrowStep step
)
{
    return reachable_focus_count_bfs(start, size, start_focus, fixed_view, ctx, step);
}

typedef struct {
    StateInfo* state;
    const UiFrame* frame;
} ArrowCtx;

static const UiFrame* arrow_frame(const void* ctx)
{
    return ctx ? (const UiFrame*)ctx : test_desktop_frame();
}

static int front_arrow(void* s, void* ctx, int key, int* view)
{
    *view = 0;
    KeyStates ks = release_key(0, key);
    Language lang = LANG_FI;
    update_front_menu(s, &ks, NULL, arrow_frame(ctx), &lang);
    return ((FrontMenuState*)s)->focus;
}

static int controls_arrow(void* s, void* ctx, int key, int* view)
{
    ControlsMenuState* c = s;
    const UiFrame* frame = arrow_frame(ctx);
    KeyStates ks = release_key(0, key);
    KeyBindings bindings;
    key_config_set_defaults(&bindings);
    RawInputState raw;
    raw_input_clear(&raw);
    const int tab = (int)c->tab;
    const int focus = c->focus;
    float scroll;
    do {
        scroll = c->scroll.scroll_y;
        update_controls_menu(c, &bindings, &ks, NULL, frame, LANG_FI, &raw);
    } while ((int)c->tab == tab && c->focus == focus && c->scroll.scroll_y != scroll);
    *view = (int)c->tab;
    return c->focus;
}

static int clubs_arrow_ctx(void* s, void* ctx, int key, int* view)
{
    ClubsMenuState* cl = s;
    const ArrowCtx* ac = ctx;
    KeyStates ks = release_key(0, key);
    RawInputState raw;
    raw_input_clear(&raw);
    const int tab = cl->active_tab;
    const int focus = cl->focus;
    int sel;
    do {
        sel = cl->selected_club;
        update_clubs_menu(cl, &ac->state->catalog, &ks, NULL, ac->frame, LANG_FI, &raw);
    } while (cl->active_tab == tab && cl->focus == focus && cl->selected_club != sel);
    *view = cl->active_tab;
    return cl->focus;
}

static int clubs_arrow(void* s, void* ctx, int key, int* view)
{
    ArrowCtx ac = {.state = ctx, .frame = test_desktop_frame()};
    return clubs_arrow_ctx(s, &ac, key, view);
}

static int season_arrow_ctx(void* s, void* ctx, int key, int* view)
{
    *view = 0;
    const ArrowCtx* ac = ctx;
    KeyStates ks = release_key(0, key);
    SeasonMatchLaunch out;
    unsigned int seed = 1u;
    SeasonMenuState* sm = s;
    const int hub_tab = (int)sm->hub.tab;
    const int hub_focus = sm->hub.focus;
    const int setup_focus = sm->setup.focus;
    float scroll;
    do {
        scroll = (sm->screen == SEASON_SCREEN_HUB) ? sm->hub.scroll.scroll_y : sm->setup.rules_scroll.scroll_y;
        update_season_menu(sm, &ac->state->season, &ac->state->catalog, &ks, NULL, ac->frame, LANG_FI, &out, &seed);
    } while ((sm->screen == SEASON_SCREEN_HUB && (int)sm->hub.tab == hub_tab && sm->hub.focus == hub_focus &&
              sm->hub.scroll.scroll_y != scroll) ||
             (sm->screen == SEASON_SCREEN_SETUP && sm->setup.focus == setup_focus &&
              sm->setup.rules_scroll.scroll_y != scroll));
    switch (sm->screen) {
    case SEASON_SCREEN_ENTRY:
        return sm->entry.focus;
    case SEASON_SCREEN_SETUP:
        return sm->setup.focus;
    case SEASON_SCREEN_PICK_CLUBS:
        return sm->pick.focus;
    case SEASON_SCREEN_HUB:
        *view = (int)sm->hub.tab;
        return sm->hub.focus;
    case SEASON_SCREEN_LOAD:
        return sm->slots.focus;
    case SEASON_SCREEN_CEREMONY:
        return 0;
    case SEASON_SCREEN_CHAMPIONS:
        return 0;
    }
    return -1;
}

static int season_arrow(void* s, void* ctx, int key, int* view)
{
    ArrowCtx ac = {.state = ctx, .frame = test_desktop_frame()};
    return season_arrow_ctx(s, &ac, key, view);
}

static int matchup_arrow(void* s, void* ctx, int key, int* view)
{
    *view = 0;
    KeyStates ks = release_key(0, key);
    unsigned int seed = 1u;
    update_matchup_menu(s, &ks, NULL, arrow_frame(ctx), &seed);
    return ((MatchupState*)s)->focus;
}

static int batting_order_arrow(void* s, void* ctx, int key, int* view)
{
    *view = 0;
    (void)ctx;
    KeyStates ks = release_key(0, key);
    update_batting_order_menu(s, &ks, NULL, test_desktop_frame());
    return ((BattingOrderState*)s)->focus;
}

static int contest_arrow(void* s, void* ctx, int key, int* view)
{
    *view = 0;
    (void)ctx;
    KeyStates ks = release_key(0, key);
    update_contest_line_up_menu(s, &ks, NULL, test_desktop_frame());
    return ((ContestLineUpState*)s)->focus;
}

static int hutunkeitto_arrow(void* s, void* ctx, int key, int* view)
{
    *view = 0;
    KeyStates ks = release_key(0, key);
    unsigned int seed = 1u;
    update_hutunkeitto_menu(s, &ks, NULL, test_desktop_frame(), ctx, &seed);
    return ((HutunkeittoState*)s)->focus;
}

static int help_arrow(void* s, void* ctx, int key, int* view)
{
    HelpMenuState* help = s;
    const KeyStates ks = release_key(0, key);
    const int page = help->page;
    const int focus = help->focus;
    float scroll;
    // The reachability walk keys states by page and focus, not by scroll offset.
    do {
        scroll = help->scroll.scroll_y;
        update_help_menu(help, &ks, NULL, ctx, LANG_FI);
    } while (help->page == page && help->focus == focus && help->scroll.scroll_y != scroll);
    *view = help->page;
    return help->focus;
}

static int pause_arrow(void* s, void* ctx, int key, int* view)
{
    *view = 0;
    (void)ctx;
    KeyStates ks = release_key(0, key);
    update_pause_menu(s, &ks, NULL, test_desktop_frame());
    return *(int*)s;
}

int test_every_pointer_control_is_reachable_with_arrows(void)
{
    const char* prev_home = getenv("HOME");
    mkdir("/tmp/pnb_test_reachability_home", 0755);
    setenv("HOME", "/tmp/pnb_test_reachability_home", 1);

    ScenarioContext* ctx = create_scenario();
    TeamData* orig_td = NULL;
    int orig_nt = 0;
    swap_to_real_catalog(ctx->state, &orig_td, &orig_nt);
    ASSERT_EQ(12, ctx->state->match_roster_count, "the shipped catalog has 12 clubs");
    GameSetup setup = new_match_setup(GAME_MODE_NORMAL, CONTROL_PLAYER_1, CONTROL_PLAYER_2);

    FrontMenuState front;
    init_front_menu_state(&front);
    ASSERT_EQ(8, reachable_focus_count(&front, sizeof(front), front.focus, NULL, front_arrow), "front: 4 + 2x2");

    // Matchup: two lists, Random, three rule pills, Side Select; a contest has two pills.
    MatchupState matchup;
    enter_matchup(&matchup, &setup, ctx->state->match_roster_count);
    ASSERT_EQ(7, reachable_focus_count(&matchup, sizeof(matchup), matchup.focus, NULL, matchup_arrow), "matchup");
    GameSetup contest = new_match_setup(GAME_MODE_HOMERUN_CONTEST, CONTROL_PLAYER_1, CONTROL_PLAYER_2);
    enter_matchup(&matchup, &contest, ctx->state->match_roster_count);
    ASSERT_EQ(
        6, reachable_focus_count(&matchup, sizeof(matchup), matchup.focus, NULL, matchup_arrow), "contest matchup"
    );

    // Line-ups: twelve rows and Continue.
    BattingOrderState bo;
    enter_batting_order(&bo, 0, &setup, ctx->state->match_rosters);
    ASSERT_EQ(13, reachable_focus_count(&bo, sizeof(bo), bo.focus, NULL, batting_order_arrow), "batting order");
    ContestLineUpState hr;
    contest.contest_pairs = 5;
    enter_contest_line_up(&hr, 0, &contest, ctx->state->match_rosters);
    ASSERT_EQ(13, reachable_focus_count(&hr, sizeof(hr), hr.focus, NULL, contest_arrow), "contest line-up");

    // The hutunkeitto choice: two cards. The pause card: Resume and Main menu.
    HutunkeittoState hk;
    setup.hutunkeitto_winner = 0;
    enter_hutunkeitto(&hk, 0, &setup);
    ASSERT_EQ(2, reachable_focus_count(&hk, sizeof(hk), hk.focus, &setup, hutunkeitto_arrow), "hutunkeitto choice");
    int pause_focus = 0;
    ASSERT_EQ(2, reachable_focus_count(&pause_focus, sizeof(pause_focus), 0, NULL, pause_arrow), "pause card");

    // Help: the tab strip, Previous and Next, and the reading pane on pages that scroll.
    init_font(); // the glyph metrics; headless, the texture is a stub
    HelpMenuState help;
    init_help_menu(&help);
    UiFrame phone = test_frame(2424, 1080, 2.625f, UI_POINTER_COARSE);
    const int help_count = reachable_focus_count(&help, sizeof(help), help.focus, &phone, help_arrow);
    // On a short wide screen where the dock moves into the top bar beside the tabs, Right past the last tab reaches it.
    UiFrame short_wide = test_frame(2700, 760, 2.625f, UI_POINTER_COARSE);
    ASSERT_EQ(1, help_layout(HELP_PAGE_COUNT - 1, &short_wide, LANG_EN).at.dock_in_bar, "short wide docks in bar");
    init_help_menu(&help);
    help.page = HELP_PAGE_COUNT - 1;
    help.focus = 0;
    {
        const KeyStates right = release_key(0, KEY_RIGHT);
        update_help_menu(&help, &right, NULL, &short_wide, LANG_EN);
    }
    ASSERT(help.focus != 0, "dock_in_bar: Right past the last Help tab reaches the bar's dock button");
    int controls_visible = 1;
    for (Language lang = LANG_FI; lang <= LANG_EN; lang++) {
        init_help_menu(&help);
        KeyStates ks = release_key(0, KEY_UP);
        update_help_menu(&help, &ks, NULL, test_desktop_frame(), lang);
        ks = release_key(0, KEY_RIGHT);
        update_help_menu(&help, &ks, NULL, test_desktop_frame(), lang);
        controls_visible &= help.page == 1;
    }
    clean_font();
    ASSERT(controls_visible, "the Controls overview fits without a scroll stop in either language");
    ASSERT_EQ(4, help_count, "help: tabs, body, Previous, Next");

    // Controls: the tab strip, sixteen pad rows and Pause, Reset, and Diagnostics export.
    init_font();
    ControlsMenuState controls;
    init_controls_menu(&controls);
    ASSERT_EQ(20, reachable_focus_count(&controls, sizeof(controls), controls.focus, NULL, controls_arrow), "controls");
    clean_font();

    // Clubs: the list, Export, Import, Reset, the tab strip; the kit tab's 35 controls; the roster's 12 rows of 7
    // controls (name, speed -/+, power -/+, up/down), less the first row's Up and the last row's Down.
    init_font();
    ClubsMenuState clubs;
    init_clubs_menu(&clubs, ctx->state->match_roster_count);
    ASSERT_EQ(
        5 + 35 + 12 * 7 - 2, reachable_focus_count(&clubs, sizeof(clubs), clubs.focus, ctx->state, clubs_arrow),
        "clubs editor"
    );
    // Up/Down on the club list choose the club: past the last club, Down stays on the list.
    init_clubs_menu(&clubs, ctx->state->match_roster_count);
    for (int i = 0; i < ctx->state->match_roster_count; i++)
        clubs_arrow(&clubs, ctx->state, KEY_DOWN, &(int){0});
    ASSERT_EQ(ctx->state->match_roster_count - 1, clubs.selected_club, "Down walks the club list to its last club");
    ASSERT_EQ(0, clubs_arrow(&clubs, ctx->state, KEY_DOWN, &(int){0}), "Down past the last club stays on the list");
    // Import modal: Down at the bottom of the file list escapes onto the action buttons below.
    init_clubs_menu(&clubs, ctx->state->match_roster_count);
    clubs.import_open = 1;
    clubs.import_count = 2;
    clubs.import_selected = 0;
    clubs.import_focus = 0;
    {
        const KeyStates down = release_key(0, KEY_DOWN);
        update_clubs_menu(&clubs, &ctx->state->catalog, &down, NULL, test_desktop_frame(), LANG_EN, NULL);
        ASSERT_EQ(1, clubs.import_selected, "first Down advances within the import file list");
        ASSERT_EQ(0, clubs.import_focus, "while focus stays on the list");
        update_clubs_menu(&clubs, &ctx->state->catalog, &down, NULL, test_desktop_frame(), LANG_EN, NULL);
        ASSERT(clubs.import_focus != 0, "Down past the last import row reaches the modal buttons below");
    }
    clean_font();

    // The Season's pages: the front door (New, Load and Champions without a season), Setup, the field, the Hub, the
    // slots.
    SeasonMenuState season;
    init_season_menu(&season, NULL);
    ASSERT_EQ(
        3, reachable_focus_count(&season, sizeof(season), season.entry.focus, ctx->state, season_arrow), "season entry"
    );
    KeyStates confirm = release_key(0, KEY_2);
    SeasonMatchLaunch out;
    unsigned int seed = 7u;
    update_season_menu(
        &season, &ctx->state->season, &ctx->state->catalog, &confirm, NULL, test_desktop_frame(), LANG_FI, &out, &seed
    );
    ASSERT_EQ(SEASON_SCREEN_SETUP, (int)season.screen, "New Season opens Setup");
    ASSERT_EQ(
        17, reachable_focus_count(&season, sizeof(season), season.setup.focus, ctx->state, season_arrow),
        "season setup: club list, preset tabs, every rule pill, Start"
    );
    season.setup.preset = SEASON_PRESET_PLAYOFFS;
    season.setup.config = season_config_for_preset(SEASON_PRESET_PLAYOFFS, ctx->state->match_roster_count);
    season.setup.config.playoff_teams = 4;
    season.screen = SEASON_SCREEN_PICK_CLUBS;
    enter_season_pick(&season.pick, &season.setup, ctx->state->match_roster_count, &seed);
    ASSERT_EQ(
        12 + 2, reachable_focus_count(&season, sizeof(season), season.pick.focus, ctx->state, season_arrow),
        "the field: every club card, Random, Start"
    );
    SeasonConfig cfg = season_config_for_preset(SEASON_PRESET_SHORT, ctx->state->match_roster_count);
    ctx->state->season =
        season_create(&cfg, ctx->state->match_rosters, ctx->state->match_roster_count, NULL, 0, 0, &seed);
    ASSERT_NOT_NULL(ctx->state->season, "season created");
    open_season_hub(&season, ctx->state->season);
    season.hub.round_view = 1;
    ASSERT_EQ(
        7, reachable_focus_count(&season, sizeof(season), season.hub.focus, ctx->state, season_arrow),
        "season hub: the tab strip, Save, round and stat toggles, main action"
    );
    // Every tab must reach all of its own controls (including Save) without having to switch tabs first.
    const int hub_tab_expected[5] = {3, 5, 3, 5, 3}; // Standings, Schedule (R2), Playoffs, Stats, Settings
    for (int t = 0; t < 5; t++) {
        SeasonMenuState tab_probe = season;
        tab_probe.hub.tab = (SeasonHubTab)t;
        tab_probe.hub.scroll = (UiScrollState){0};
        ASSERT_EQ(
            hub_tab_expected[t],
            reachable_focus_count_in_view(
                &tab_probe, sizeof(tab_probe), tab_probe.hub.focus, t, ctx->state, season_arrow
            ),
            "season hub: every control on the active tab (including Save) is reachable within that tab"
        );
    }
    // Switching tabs with strafe resets focus away from tab-only controls.
    {
        SeasonMenuState strafe_probe = season;
        strafe_probe.hub.tab = SEASON_HUB_TAB_STATS;
        strafe_probe.hub.focus = 5; // STATS_BATTERS
        const KeyStates prev_tab = release_key(0, KEY_MINUS);
        update_season_hub(&strafe_probe.hub, ctx->state->season, &prev_tab, NULL, test_desktop_frame(), LANG_EN);
        ASSERT_EQ(0, strafe_probe.hub.focus, "switching tabs moves stale tab-specific focus back to the tab strip");
    }
    season_autosave(ctx->state->season);
    season.screen = SEASON_SCREEN_LOAD;
    enter_season_slots(&season.slots);
    ASSERT(season.slots.count >= 1, "load screen has at least one saved season");
    ASSERT_EQ(
        season.slots.count * 2,
        reachable_focus_count(&season, sizeof(season), season.slots.focus, ctx->state, season_arrow),
        "load: every saved season's Load and Delete controls are reachable"
    );

    // Tight & folded surfaces (portrait desktop, square, narrow portrait phone, short landscape phone): every
    // screen stays fully reachable with arrows when tabs wrap, docks move into the bar, or workspaces split.
    init_font();
    const UiFrame tight_frames[4] = {
        test_frame(540, 960, 1.0f, UI_POINTER_FINE),
        test_frame(720, 720, 1.0f, UI_POINTER_FINE),
        test_frame(640, 1280, 2.0f, UI_POINTER_COARSE),
        test_frame(1600, 720, 2.25f, UI_POINTER_COARSE),
    };
    for (int tf = 0; tf < 4; tf++) {
        UiFrame f = tight_frames[tf];
        ArrowCtx ac = {.state = ctx->state, .frame = &f};

        init_front_menu_state(&front);
        ASSERT_EQ(8, reachable_focus_count(&front, sizeof(front), front.focus, &f, front_arrow), "tight front");

        enter_matchup(&matchup, &setup, ctx->state->match_roster_count);
        ASSERT_EQ(
            7, reachable_focus_count(&matchup, sizeof(matchup), matchup.focus, &f, matchup_arrow), "tight matchup"
        );

        init_controls_menu(&controls);
        ASSERT_EQ(
            20, reachable_focus_count(&controls, sizeof(controls), controls.focus, &f, controls_arrow), "tight controls"
        );

        // Narrow Clubs: Step 1 (club list + Export/Import/Reset) and Step 2 (tabs + Kit + Roster).
        init_clubs_menu(&clubs, ctx->state->match_roster_count);
        ASSERT_EQ(
            4, reachable_focus_count(&clubs, sizeof(clubs), clubs.focus, &ac, clubs_arrow_ctx), "tight clubs list"
        );
        clubs.narrow_editing = 1;
        clubs.focus = 6; // CLUBS_FOCUS_NAME
        ASSERT_EQ(
            1 + 35 + 12 * 7 - 2, reachable_focus_count(&clubs, sizeof(clubs), clubs.focus, &ac, clubs_arrow_ctx),
            "tight clubs editor"
        );

        season.screen = SEASON_SCREEN_SETUP;
        enter_season_setup(&season.setup, ctx->state->match_roster_count);
        ASSERT_EQ(
            17, reachable_focus_count(&season, sizeof(season), season.setup.focus, &ac, season_arrow_ctx),
            "tight season setup"
        );

        open_season_hub(&season, ctx->state->season);
        season.hub.round_view = 1;
        const int hub_reached = reachable_focus_count(&season, sizeof(season), season.hub.focus, &ac, season_arrow_ctx);
        ASSERT(hub_reached == 7 || hub_reached == 8, "tight season hub reaches every control (plus body if scrolling)");
    }
    clean_font();

    season_destroy(ctx->state->season);
    ctx->state->season = NULL;

    restore_synth_catalog(ctx->state, orig_td, orig_nt);
    cleanup_scenario(ctx);
    if (prev_home) setenv("HOME", prev_home, 1);
    return TEST_PASSED;
}
