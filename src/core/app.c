#include "app.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "action_invocations.h"
#include "ball_catch.h"
#include "body_load.h"
#include "clubs_menu.h"
#include "controls_menu.h"
#include "fill_player_data.h"
#include "font.h"
#include "game_setup.h"
#include "game_record.h"
#include "help_menu.h"
#include "i18n.h"
#include "input.h"
#include "intent_channel.h"
#include "key_config.h"
#include "loading_screen_menu.h"
#include "log.h"
#include "main_menu.h"
#include "match_resume.h"
#include "menu_helpers.h"
#include "platform.h"
#include "pointer.h"
#include "profile_migrate.h"
#include "rng.h"
#include "rules_pure/base_control.h"
#include "rules_pure/player_utils.h"
#include "season.h"
#include "season_ceremony_menu.h"
#include "season_menu.h"
#include "settings.h"
#include "sound.h"
#include "state_validator.h"
#include "ui_draw.h"
#include "version.h"

static int app_update_tick(AppContext* app, AppInputPollFn poll_input, void* user_data);
static void app_draw(AppContext* app, double alpha);
static int apply_fixture(const FixtureRequest* request, AppContext* app);

void app_parse_args(int argc, char* argv[], AppConfig* config)
{
    memset(config, 0, sizeof(*config));
    config->seed = (unsigned int)time(NULL);
    config->fullscreen = 1;
    config->sound_enabled = 1;
    // Invariant checking is ON by default on every platform (microseconds per tick, one 5 KB
    // snapshot per pitch). Default desktop dumps go to the user-writable profile dir (~/.pnb or
    // %USERPROFILE%\AppData\Local\PNB), never the game install directory; WebAssembly checks
    // invariants and logs to console without writing a dump file.
    config->debug_state_enabled = 1;
    config->debug_state_path = NULL;

    fixture_parse_args(argc, argv, &config->fixture);

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--windowed") == 0) {
            config->fullscreen = 0;
        } else if (strcmp(argv[i], "--seed") == 0 && i + 1 < argc) {
            config->seed = (unsigned int)strtoul(argv[++i], NULL, 10);
        } else if (strcmp(argv[i], "--no-sound") == 0) {
            config->sound_enabled = 0;
        } else if (strcmp(argv[i], "--no-debug-state") == 0) {
            config->debug_state_enabled = 0;
            config->debug_state_path = NULL;
        } else if (strcmp(argv[i], "--debug-state") == 0 && i + 1 < argc) {
            config->debug_state_enabled = 1;
            config->debug_state_path = argv[++i];
        } else if (strcmp(argv[i], "--lang") == 0 && i + 1 < argc) {
            Language parsed_lang;
            if (i18n_parse_language(argv[i + 1], &parsed_lang)) {
                config->has_language = 1;
                config->language = parsed_lang;
            } else {
                pnb_log(LOG_WARN, "Unknown language '%s' (expected 'fi' or 'en').", argv[i + 1]);
            }
            i++;
        }
    }
}

int app_init_core(AppContext* app, const AppConfig* config, ScreenSurface surface)
{
    memset(app, 0, sizeof(*app));
    app->screen = screen_geometry(surface);
    app->deck_use = config->deck_use;
    app->touch_in_use = config->deck_use == DECK_FROM_THE_START || config->deck_use == DECK_ALWAYS;

    // App-level RNG stream: menus, hutunkeitto, and season simulation draw from it directly, and
    // starting a match splits independent children off it for the engine and AI controller.
    app->rng_seed = config->seed;
    soundscape_init(&app->soundscape, rng_split(&app->rng_seed));

    {
        char diag_dir[PATH_MAX], log_path[PATH_MAX];
        if (platform_get_diagnostics_dir(diag_dir, sizeof(diag_dir)) == 0 && platform_ensure_dir(diag_dir) == 0 &&
            platform_get_diagnostics_log_path(log_path, sizeof(log_path)) == 0) {
            pnb_log_open(log_path);
        } else {
            pnb_log_open(NULL);
        }
    }

    // One-time idempotent migration from legacy storage layouts before reading device/ or profile/.
    profile_migrate_if_needed("data/teams.xml");

    if (!config->debug_state_enabled) {
        state_validator_init(NULL);
    } else if (config->debug_state_path != NULL) {
        state_validator_init(config->debug_state_path);
    } else {
        char diag_dir[PATH_MAX], default_debug_path[PATH_MAX];
        if (platform_get_diagnostics_dir(diag_dir, sizeof(diag_dir)) == 0 && platform_ensure_dir(diag_dir) == 0 &&
            platform_get_invariant_dump_path(default_debug_path, sizeof(default_debug_path)) == 0) {
            state_validator_init(default_debug_path);
        } else {
            // Unwritable user dir: keep invariant checks active with console diagnostics only.
            state_validator_init(NULL);
            state_validator_set_active(1);
        }
    }
    pnb_log(
        LOG_INFO, "PNB %s (%s) %dx%d @%.2f", PNB_VERSION, pnb_platform_name(), surface.width_px, surface.height_px,
        (double)surface.px_per_reference
    );
    DeviceSettings device_settings = {0};
    char settings_path[PATH_MAX];
    if (platform_get_settings_path(settings_path, sizeof(settings_path)) == 0) {
        settings_load_file(settings_path, &device_settings);
    }
    app->language = config->has_language           ? config->language
                    : device_settings.has_language ? device_settings.language
                                                   : LANG_FI;
    input_profile_set_defaults(&app->input_profile);
    char user_controls_path[PATH_MAX];
    const char* controls_override =
        (platform_get_controls_path(user_controls_path, sizeof(user_controls_path)) == 0) ? user_controls_path : NULL;
    key_config_load_with_user_file("data/controls.cfg", controls_override, &app->key_bindings);

    app->state_info.match = &app->match;
    app->state_info.client_input = &app->client_input;
    app->state_info.ai_controller = &app->ai_controller;
    app->state_info.rules = &app->rules;
    app->state_info.game_conclusion = &app->game_conclusion;
    app->state_info.key_states = &app->key_states;
    app->state_info.field_positions = &app->field_positions;
    app->state_info.catalog = (TeamCatalog){NULL, 0};
    app->state_info.match_rosters = NULL;
    app->state_info.match_roster_count = 0;
    app->state_info.play_sound_effect = 0;
    app->state_info.announcement = EVENT_NONE;
    app->state_info.stop_sound_effect = 0;
    app->state_info.sound_enabled = config->sound_enabled;
    app->state_info.season = NULL;
    app->state_info.season_fixture = (SeasonFixture){0};

    app->resource_manager = resource_manager_init();
    if (app->resource_manager == NULL) {
        pnb_log(LOG_ERROR, "Could not init resource manager. Exiting.");
        return -1;
    }

    char profile_clubs_dir[PATH_MAX];
    const char* clubs_dir =
        (platform_get_profile_clubs_dir(profile_clubs_dir, sizeof(profile_clubs_dir)) == 0) ? profile_clubs_dir : NULL;
    if (fill_player_data_from_profile(&app->state_info.catalog, "data/teams.xml", clubs_dir) != 0) {
        pnb_log(LOG_ERROR, "Could not init team data. Exiting.");
        return -1;
    }
    match_rosters_from_catalog(&app->state_info);
    if (init_main_menu(&app->menu_data, &app->menu_info, app->resource_manager) != 0) {
        pnb_log(LOG_ERROR, "Could not init main menu. Exiting.");
        return -1;
    }
    if (init_input(&app->key_states) != 0) {
        pnb_log(LOG_ERROR, "Could not init input. Exiting.");
        return -1;
    }
    input_router_init(&app->input_router);
    pointer_reset(&app->pointer_state);
    raw_input_clear(&app->raw_input);
    if (init_sound(app->state_info.sound_enabled) != 0) {
        pnb_log(LOG_WARN, "Sound system unavailable; continuing without audio.");
        app->state_info.sound_enabled = 0;
    }
    if (init_font() != 0) {
        pnb_log(LOG_ERROR, "Could not init font. Exiting.");
        return -1;
    }

    app->state_info.screen = SCREEN_LOADING;
    return 0;
}

void app_draw_loading(AppContext* app)
{
    const UiPointerPrecision precision = app->touch_in_use ? UI_POINTER_COARSE : UI_POINTER_FINE;
    const ScreenGeometry readable = screen_readable(&app->screen, ui_least_unit(precision));
    const UiFrame ui = ui_frame(&readable, precision);
    render_begin_frame(&readable);
    draw_loading_screen(app->resource_manager, &ui, &readable, app->language);
    render_end_frame();
}

int app_init_game(AppContext* app, const AppConfig* config)
{
    if (body_data_load(&app->bodies, BODY_DATA_DIRECTORY) != 0) {
        pnb_log(LOG_ERROR, "Could not read the players' bodies. Exiting.");
        return -1;
    }
    if (init_game_screen(
            &app->state_info, &app->hud, &app->match_scene, &app->stadium, &app->bodies, app->resource_manager
        ) != 0) {
        pnb_log(LOG_ERROR, "Could not init game screen. Exiting.");
        return -1;
    }

    app->state_info.screen = SCREEN_MAIN_MENU;
    app->state_info.change_screen = 1;
    app->state_info.updated = 0;
    app->resume_enabled = (!config->fixture.enabled && !config->disable_resume) ? 1 : 0;
    app->resume_settled_saved = 0;

    MenuMode resume_mode = MENU_ENTRY_NORMAL;
    if (config->fixture.enabled) {
        if (apply_fixture(&config->fixture, app) != 0) {
            return -1;
        }
    } else if (app->resume_enabled &&
               match_resume_load(&app->state_info, &app->input_router, &app->rng_seed, &resume_mode)) {
        game_screen_sync_views(&app->state_info, &app->hud, &app->match_scene);
        if (resume_mode == MENU_ENTRY_NORMAL) {
            app->state_info.screen = SCREEN_GAME;
            app->state_info.change_screen = 0;
            app->state_info.updated = 1;
            app->state_info.paused = 1;
            app->hud.pause_focus = 0;
        } else {
            app->menu_info.mode = resume_mode;
            app->menu_info.period_break_skipped = false;
            app->state_info.screen = SCREEN_MAIN_MENU;
            app->state_info.change_screen = 1;
            app->state_info.updated = 0;
            app->state_info.paused = 0;
        }
    }
    return 0;
}

static int app_match_is_resumable(const AppContext* app)
{
    if (app == NULL || !app->resume_enabled || app->state_info.screen != SCREEN_GAME) return 0;
    if (app->state_info.change_screen == 1) return 0;
    const Scoreboard* sb = &app->rules.scoreboard;
    if (team_is_ai(sb->teams[0].control) && team_is_ai(sb->teams[1].control)) return 0;
    if (app->match.return_play.kind == RETURN_MATCH_END) return 0;
    return 1;
}

void app_on_suspend(AppContext* app)
{
    if (!app_match_is_resumable(app)) return;
    if (!app->state_info.paused) {
        app->state_info.paused = 1;
        app->hud.pause_focus = 0;
        app->match_scene.crowd_mood.applause = (CrowdApplause){0};
    }
    match_resume_save(&app->state_info, &app->input_router, app->rng_seed, MENU_ENTRY_NORMAL);
    app->resume_settled_saved = 1;
}

void app_on_resize(AppContext* app, ScreenSurface surface)
{
    if (surface.width_px > 0 && surface.height_px > 0) {
        app->screen = screen_geometry(surface);
    }
}

void app_on_focus_lost(AppContext* app)
{
    app->client_input.fielding_press = FIELDING_PRESS_UNCLAIMED;
    reset_input_state(&app->key_states);
    input_router_reset_input(&app->input_router);
    pointer_reset(&app->pointer_state);
    app->deck = (TouchDeck){0};
    app->fullscreen_held = 0;
    raw_input_clear(&app->raw_input);
}

AppUiContext app_get_ui_context(const AppContext* app)
{
    if (!app || app->state_info.screen == SCREEN_LOADING) {
        return APP_UI_CTX_MENU;
    }

    if (app->state_info.screen == SCREEN_MAIN_MENU) {
        if (app->menu_data.stage == MENU_STAGE_HUTUNKEITTO) {
            if (app->menu_data.hutunkeitto.paused) {
                return APP_UI_CTX_PAUSED;
            }
            if (app->menu_data.hutunkeitto.phase == HUTUNKEITTO_GRIP) {
                return APP_UI_CTX_HUTUNKEITTO_GRIP;
            }
            if (app->menu_data.hutunkeitto.phase == HUTUNKEITTO_CHOICE) {
                return APP_UI_CTX_HUTUNKEITTO_CHOICE;
            }
            return APP_UI_CTX_MENU;
        }
        return APP_UI_CTX_MENU;
    }

    if (app->state_info.screen == SCREEN_GAME) {
        if (app->state_info.paused) {
            return APP_UI_CTX_PAUSED;
        }
        const Scoreboard* sb = &app->rules.scoreboard;
        const int bat_idx = get_batting_team_index(sb);
        const int catch_idx = (bat_idx + 1) % 2;
        const int bat_human = !team_is_ai(sb->teams[bat_idx].control);
        const int catch_human = !team_is_ai(sb->teams[catch_idx].control);

        if (app->match.return_play.kind != RETURN_NONE) {
            return APP_UI_CTX_RETURN;
        }
        if (!bat_human && !catch_human) {
            return APP_UI_CTX_WATCHING;
        }
        const InputRouter* router = &app->input_router;
        const int touch_fields = catch_human && router->routing_active &&
                                 router->pad_source[sb->teams[catch_idx].control] == INPUT_SRC_TOUCH;
        if (bat_human && !touch_fields) {
            if (app->match.offers.free_walk == 1) {
                return APP_UI_CTX_BATTING_WALK;
            }
            if (app->match.offers.batter_seat == 1) {
                return APP_UI_CTX_BATTING_SELECT;
            }
            return APP_UI_CTX_BATTING;
        }
        if (app->match.ball.holder == -1) {
            return ball_may_be_left(&app->match) ? APP_UI_CTX_FIELDING_LEAVE : APP_UI_CTX_FIELDING_CHASE;
        }
        if (app->rules.referee.wounding_evaluation_active == 1) {
            return APP_UI_CTX_FIELDING_DROP;
        }
        if (fielding_primary_pitches(&app->match, &app->rules.referee)) {
            return APP_UI_CTX_FIELDING_PITCH;
        }
        return APP_UI_CTX_FIELDING_THROW;
    }

    return APP_UI_CTX_MENU;
}

int app_pad_prefers_cardinal(const AppContext* app, int pad_index)
{
    if (app == NULL || pad_index < 0 || pad_index >= HUMAN_PAD_COUNT) return 1;
    if (app->state_info.screen != SCREEN_GAME || app->state_info.paused) return 1;

    const Scoreboard* sb = &app->rules.scoreboard;
    const int catch_idx = (get_batting_team_index(sb) + 1) % 2;
    return (sb->teams[catch_idx].control == (TeamControlMode)pad_index) ? 0 : 1;
}

static int app_is_capturing_raw_input(const AppContext* app)
{
    if (!app || app->state_info.screen != SCREEN_MAIN_MENU) return 0;
    if (app->menu_data.stage == MENU_STAGE_CONTROLS) {
        return controls_menu_is_capturing(&app->menu_data.controls_menu);
    }
    if (app->menu_data.stage == MENU_STAGE_CLUBS) {
        return clubs_menu_is_capturing(&app->menu_data.clubs_menu);
    }
    return 0;
}

static const char* app_screen_title(const AppContext* app)
{
    if (!app) return PNB_WINDOW_TITLE;
    if (app->state_info.screen == SCREEN_GAME) return app->state_info.paused ? "PNB: pause" : "PNB: match";
    if (app->state_info.screen != SCREEN_MAIN_MENU) return PNB_WINDOW_TITLE;

    const MenuData* menu = &app->menu_data;
    switch (menu->stage) {
    case MENU_STAGE_FRONT:
        return "PNB: front";
    case MENU_STAGE_MATCHUP:
        return menu->matchup.contest ? "PNB: contest-matchup" : "PNB: matchup";
    case MENU_STAGE_SIDE_SELECT:
        return "PNB: side-select";
    case MENU_STAGE_BATTING_ORDER:
        return "PNB: batting-order";
    case MENU_STAGE_CONTEST_LINE_UP:
        return "PNB: contest-line-up";
    case MENU_STAGE_HUTUNKEITTO:
        return menu->hutunkeitto.paused ? "PNB: toss-pause" : "PNB: toss";
    case MENU_STAGE_PERIOD_SUMMARY:
        return "PNB: period-summary";
    case MENU_STAGE_GAME_OVER:
        return "PNB: game-over";
    case MENU_STAGE_SEASON:
        switch (menu->season_menu.screen) {
        case SEASON_SCREEN_ENTRY:
            return "PNB: season-entry";
        case SEASON_SCREEN_SETUP:
            return "PNB: season-setup";
        case SEASON_SCREEN_PICK_CLUBS:
            return "PNB: season-pick-clubs";
        case SEASON_SCREEN_HUB:
            return "PNB: season-hub";
        case SEASON_SCREEN_CEREMONY:
            return "PNB: season-ceremony";
        case SEASON_SCREEN_LOAD:
            return "PNB: season-load";
        case SEASON_SCREEN_CHAMPIONS:
            return "PNB: season-champions";
        }
        break;
    case MENU_STAGE_CLUBS:
        return "PNB: clubs";
    case MENU_STAGE_CONTROLS:
        return "PNB: controls";
    case MENU_STAGE_HELP:
        return "PNB: help";
    }
    return PNB_WINDOW_TITLE;
}

static int touch_is_seated(const AppContext* app)
{
    const InputRouter* router = &app->input_router;
    return router->routing_active &&
           (router->pad_source[0] == INPUT_SRC_TOUCH || router->pad_source[1] == INPUT_SRC_TOUCH);
}

// What the picture shown now is laid out in: its geometry, the frame its screen uses, the deck over it,
// and the host fullscreen button. Every screen lays out in the readable frame.
typedef struct {
    ScreenGeometry screen;
    UiFrame ui;
    int deck_shown;
    DeckPicture deck;
    int fullscreen_shown;
    DeckLayout fullscreen_layout;
} AppLayout;

static DeckOffer app_deck_offer(const AppContext* app)
{
    AppUiContext context = app_get_ui_context(app);
    const int in_hutunkeitto =
        app->state_info.screen == SCREEN_MAIN_MENU && app->menu_data.stage == MENU_STAGE_HUTUNKEITTO;
    // In a match the deck may be nobody's: a gamepad plays, and the hand on the screen only watches.
    // During a dead-ball return, any watcher may still tap Skip.
    const int nobodys = app->state_info.screen == SCREEN_GAME && context != APP_UI_CTX_PAUSED &&
                        context != APP_UI_CTX_RETURN && app->input_router.routing_active && !touch_is_seated(app);
    if (nobodys || (in_hutunkeitto && context != APP_UI_CTX_PAUSED)) context = APP_UI_CTX_WATCHING;
    DeckOffer offer = touch_deck_offer(context, app->fullscreen != FULLSCREEN_NONE);
    if ((app->state_info.screen == SCREEN_GAME || in_hutunkeitto) && context == APP_UI_CTX_PAUSED &&
        app->fullscreen != FULLSCREEN_NONE) {
        offer.shown[DECK_FULLSCREEN] = 1;
    }
    if (context == APP_UI_CTX_RETURN && return_resumes_play(app->match.return_play.kind)) offer.pad_rests = 1;
    return offer;
}

// A phase's card floats over the match it closed: the period card and the match's last.
static int menu_stage_shows_match(MenuStage stage)
{
    return stage == MENU_STAGE_PERIOD_SUMMARY || stage == MENU_STAGE_GAME_OVER;
}

// The match's picture is one from the hutunkeitto, whose camera hands over to the walk-out's without a cut, to the card
// its last walk leads to. So it is composed in one view all the way, above the room the thumbs have in play.
static int app_pictures_match(const AppContext* app)
{
    if (app->state_info.screen == SCREEN_GAME) return 1;
    return app->state_info.screen == SCREEN_MAIN_MENU &&
           (app->menu_data.stage == MENU_STAGE_HUTUNKEITTO || menu_stage_shows_match(app->menu_data.stage));
}

// A match's card stands over the field: after a phase, and at the champions' ceremony. It keeps the corner the match
// had, though Pause has gone from it, so nothing shifts as the walk under the card ends.
static int app_card_over_field(const AppContext* app)
{
    if (app->state_info.screen != SCREEN_MAIN_MENU) return 0;
    const MenuData* menu = &app->menu_data;
    return menu_stage_shows_match(menu->stage) ||
           (menu->stage == MENU_STAGE_SEASON && menu->season_menu.screen == SEASON_SCREEN_CEREMONY);
}

static AppLayout app_layout(const AppContext* app)
{
    const UiPointerPrecision precision = app->touch_in_use ? UI_POINTER_COARSE : UI_POINTER_FINE;
    const ScreenGeometry readable = screen_readable(&app->screen, ui_least_unit(precision));
    const UiFrame readable_ui = ui_frame(&readable, precision);
    const int card_over_field = app_card_over_field(app);
    const int on_the_field = app_pictures_match(app) || card_over_field;
    AppLayout layout = {.screen = readable, .ui = readable_ui};
    if (app->fullscreen != FULLSCREEN_NONE && app->state_info.screen != SCREEN_LOADING) {
        layout.fullscreen_shown = 1;
        layout.fullscreen_layout = touch_deck_layout(&readable_ui, 1);
        if (!on_the_field) {
            // On menu screens the host fullscreen button joins the top bar beside Back and the tabs.
            const UiRect back = ui_back_button_rect(&readable_ui);
            const float margin = ui_margin(&readable_ui);
            layout.fullscreen_layout.control[DECK_FULLSCREEN] =
                (UiRect){readable_ui.safe.x + readable_ui.safe.w - margin - back.h, back.y, back.h, back.h};
        }
        layout.ui.corner = layout.fullscreen_layout.control[DECK_FULLSCREEN];
    }
    if (!app->touch_in_use || app->state_info.screen == SCREEN_LOADING) return layout;
    layout.deck.offer = app_deck_offer(app);
    layout.deck.layout = touch_deck_layout(&layout.ui, app->fullscreen != FULLSCREEN_NONE);
    layout.deck.held = app->deck;
    // In a match the deck keeps its room while it offers nothing, so a pause moves no figure behind its card.
    layout.deck_shown = app->state_info.screen == SCREEN_GAME || !touch_deck_is_empty(&layout.deck.offer);
    if (layout.deck_shown || card_over_field) layout.ui.corner = layout.deck.layout.corner;
    if (app_pictures_match(app)) layout.screen.view = touch_deck_view(&layout.ui, &layout.deck.layout);
    return layout;
}

static float app_nudge(const AppContext* app)
{
    return app->fullscreen == FULLSCREEN_OFF ? touch_deck_nudge((double)app->current_time_ms / 1000.0) : 0.0f;
}

static HudSpace app_hud_space(const AppContext* app, const AppLayout* layout)
{
    float team_need = 0.0f;
    if (app->state_info.screen == SCREEN_GAME && app->state_info.rules != NULL) {
        team_need = hud_measure_score_team_need(
            &app->state_info.rules->scoreboard, app->state_info.match_rosters, app->state_info.match_roster_count,
            app->language, &layout->ui.metrics
        );
    }
    return (HudSpace){
        .frame = layout->ui,
        .deck = layout->deck_shown ? &layout->deck : NULL,
        .fullscreen_available = layout->fullscreen_shown,
        .fullscreen_on = app->fullscreen == FULLSCREEN_ON,
        .fullscreen_held = app->fullscreen_held,
        .nudge = app_nudge(app),
        .score_team_need = team_need,
    };
}

AppHostView app_host_view(const AppContext* app)
{
    if (app == NULL) {
        return (AppHostView){.ui_context = APP_UI_CTX_MENU, .screen_title = PNB_WINDOW_TITLE};
    }
    AppHostView view = {
        .ui_context = app_get_ui_context(app),
        .capturing_raw_input = app_is_capturing_raw_input(app),
        .gamepad_active = app->gamepad_active,
        .screen_title = app_screen_title(app),
    };
    const AppLayout layout = app_layout(app);
    view.reference_per_unit = layout.screen.reference_per_unit;
    view.frame = layout.ui.rect;
    view.safe = layout.ui.safe;
    if (layout.fullscreen_shown) {
        const DeckOffer* offer = layout.deck_shown ? &layout.deck.offer : NULL;
        const DeckLayout* dl = layout.deck_shown ? &layout.deck.layout : &layout.fullscreen_layout;
        const UiRect button = touch_deck_control_hit_rect(offer, dl, DECK_FULLSCREEN, app->touch_in_use);
        const ScreenRect all = layout.screen.frame;
        view.fullscreen_button =
            (ScreenRect){(button.x - all.x) / all.w, (button.y - all.y) / all.h, button.w / all.w, button.h / all.h};
    }
    return view;
}

int app_is_bound_game_key(const AppContext* app, PhysicalKey key)
{
    if (app == NULL) return 0;
    return key_config_is_bound(&app->key_bindings, key);
}

void app_frame_to_point(const AppContext* app, float x, float y, float* out_norm_x, float* out_norm_y)
{
    if (app == NULL) {
        if (out_norm_x) *out_norm_x = 0.0f;
        if (out_norm_y) *out_norm_y = 0.0f;
        return;
    }
    const AppLayout layout = app_layout(app);
    screen_frame_to_point(&layout.screen, x, y, out_norm_x, out_norm_y);
}

static unsigned int app_tick_interval_ms(const AppContext* app)
{
    return (app->state_info.screen == SCREEN_GAME && !app->state_info.paused) ? (unsigned int)MATCH_TICK_MS
                                                                              : (unsigned int)UPDATE_INTERVAL;
}

int app_step_frame(AppContext* app, unsigned int now_ms, AppInputPollFn poll_input, void* user_data, int* out_rendered)
{
    if (out_rendered != NULL) {
        *out_rendered = 0;
    }

    if (!app->time_initialized) {
        app->current_time_ms = now_ms;
        app->time_initialized = 1;
        // Run one initial tick on the very first frame so menus/screens initialize immediately.
        app->accumulator_ms = app_tick_interval_ms(app);
    } else {
        unsigned int frame_time = (now_ms >= app->current_time_ms) ? (now_ms - app->current_time_ms) : 0u;
        if (frame_time > APP_MAX_FRAME_TIME_MS) {
            frame_time = APP_MAX_FRAME_TIME_MS;
        }
        app->current_time_ms = now_ms;
        app->accumulator_ms += frame_time;
    }

    int running = 1;
    while (app->accumulator_ms >= app_tick_interval_ms(app)) {
        const unsigned int step_ms = app_tick_interval_ms(app);
        if (app_update_tick(app, poll_input, user_data) != 0) {
            running = 0;
            break;
        }
        app->accumulator_ms -= step_ms;
    }

    if (running && app->state_info.updated == 1) {
        double alpha = (double)app->accumulator_ms / (double)app_tick_interval_ms(app);
        app_draw(app, alpha);
        if (out_rendered != NULL) {
            *out_rendered = 1;
        }
    }

    return running;
}

int app_shutdown(AppContext* app)
{
    int retvalue = 0;
    season_destroy(app->state_info.season);
    app->state_info.season = NULL;
    app->state_info.match_rosters = NULL;
    app->state_info.match_roster_count = 0;
    if (clean_player_data(&app->state_info.catalog) != 0) {
        pnb_log(LOG_WARN, "Could not clean player data completely.");
        retvalue = -1;
    }
    if (clean_game_screen(&app->stadium) != 0) {
        pnb_log(LOG_WARN, "Could not clean game screen completely.");
        retvalue = -1;
    }
    body_data_free(&app->bodies);
    if (clean_main_menu() != 0) {
        pnb_log(LOG_WARN, "Could not clean main menu completely.");
        retvalue = -1;
    }
    clean_font();
    if (clean_sound() != 0) {
        pnb_log(LOG_WARN, "Could not clean sound completely.");
        retvalue = -1;
    }
    resource_manager_shutdown(app->resource_manager);
    app->resource_manager = NULL;
    pnb_log_flush();
    return retvalue;
}

// Whether the hand was the last thing used: a finger that lifts brings the deck, a key or a gamepad sends it away,
// except while touch holds a seat in the match or Side Select waits for a device to claim one. A finger counts as it
typedef struct {
    int touch_released;
    int other_device;
} HandSignal;

// Follow the hand on a hybrid device (laptop with a touchscreen, tablet with a keyboard): touch stays on once a finger
// lifts or takes a seat, and yields when a keyboard or gamepad is used. The switch runs after the tick's screen update
// so a tap is hit-tested in the same readable frame that drew it.
static void apply_hand_signal(AppContext* app, const HandSignal* signal)
{
    if (app->deck_use != DECK_ALWAYS && app->deck_use != DECK_NEVER) {
        if (touch_is_seated(app) || signal->touch_released) app->touch_in_use = 1;
        const int seats_open =
            app->state_info.screen == SCREEN_MAIN_MENU && app->menu_data.stage == MENU_STAGE_SIDE_SELECT;
        if (signal->other_device && !touch_is_seated(app) && !seats_open) app->touch_in_use = 0;
    }
    const bool touch_overlay = (app->touch_in_use != 0);
    if (touch_overlay != app->input_profile.touch_overlay_active) {
        app->input_profile.touch_overlay_active = touch_overlay;
        if (!app->input_router.routing_active &&
            (touch_overlay || app->input_profile.pad_device[0] != INPUT_DEVICE_GAMEPAD)) {
            input_profile_set_pad_device(
                &app->input_profile, 0, touch_overlay ? INPUT_DEVICE_TOUCH : INPUT_DEVICE_KEYBOARD
            );
        }
    }
}

// The one place device facts become commands: keyboards through the bindings, the touch deck, gamepads snapped to
// the directions the screen wants, the seats, the pointer in the screen's frame, and typed text.
static HandSignal app_route_input(AppContext* app, HostInput* input)
{
    // A key typed into a name is text, never a command, until it lifts.
    raw_input_keep_field_keys(app->field_keys, input->keys_down, app_is_capturing_raw_input(app));
    unsigned char kb_down[HUMAN_PAD_COUNT][KEY_COUNT] = {{0}};
    input_sample_keyboard(input->keys_down, &app->key_bindings, kb_down);

    InputSourceFrame frame;
    memset(&frame, 0, sizeof(frame));
    if (input->keyboard_present) {
        frame.present[INPUT_SRC_KEYBOARD_1] = 1;
        frame.present[INPUT_SRC_KEYBOARD_2] = 1;
        memcpy(frame.down[INPUT_SRC_KEYBOARD_1], kb_down[0], KEY_COUNT);
        memcpy(frame.down[INPUT_SRC_KEYBOARD_2], kb_down[1], KEY_COUNT);
        frame.pause_down = kb_down[0][KEY_HOME];
    }
    // The fingers: the deck takes what lands on it, and the first of the others is the screen's pointer.
    const AppLayout layout = app_layout(app);
    app->fullscreen = input->fullscreen;
    DeckOffer offer = layout.deck_shown ? layout.deck.offer : (DeckOffer){0};
    const DeckLayout* deck_layout = &layout.deck.layout;
    const ScreenGeometry* deck_screen = &layout.screen;
    if (!layout.deck_shown && layout.fullscreen_shown && app->touch_in_use) {
        offer.shown[DECK_FULLSCREEN] = 1;
        deck_layout = &layout.fullscreen_layout;
        deck_screen = &layout.screen;
    }
    const DeckKeys deck_keys =
        touch_deck_step(&app->deck, &offer, deck_layout, deck_screen, &input->fingers, &input->pointer);
    // On mouse (desktop web), clicking the fullscreen chrome lights it up without leaking a click underneath.
    if (layout.fullscreen_shown && !app->touch_in_use) {
        float mx = 0.0f, my = 0.0f;
        screen_point_to_frame(&layout.screen, input->pointer.norm_x, input->pointer.norm_y, &mx, &my);
        const UiRect fs = layout.fullscreen_layout.control[DECK_FULLSCREEN];
        const int over =
            input->pointer.has_position && mx >= fs.x && mx <= fs.x + fs.w && my >= fs.y && my <= fs.y + fs.h;
        const int was_down = input->pointer.is_down;
        const int released = input->pointer.latched_release || input->pointer.cancelled || !was_down;
        if (input->pointer.latched_press && over) app->fullscreen_held = 1;
        if (app->fullscreen_held) {
            input->pointer.latched_press = 0;
            input->pointer.latched_release = 0;
            input->pointer.is_down = 0;
            if (released) app->fullscreen_held = 0;
        }
    } else {
        app->fullscreen_held = 0;
    }
    if (app->touch_in_use || touch_is_seated(app)) {
        frame.present[INPUT_SRC_TOUCH] = 1;
        memcpy(frame.down[INPUT_SRC_TOUCH], deck_keys.down, KEY_COUNT);
        memcpy(frame.cancelled[INPUT_SRC_TOUCH], deck_keys.cancelled, KEY_COUNT);
        if (deck_keys.down[KEY_HOME]) frame.pause_down = 1;
    }

    int pad_cardinal[HUMAN_PAD_COUNT];
    for (int pad = 0; pad < HUMAN_PAD_COUNT; pad++) {
        pad_cardinal[pad] = app_pad_prefers_cardinal(app, pad);
    }
    app->gamepad_active = 0;
    int ordinal = 0;
    for (int i = 0; i < GAMEPAD_MAX_SLOTS; i++) {
        if (!input->gamepads[i].connected) continue;
        const InputSource src = (InputSource)(INPUT_SRC_GAMEPAD_0 + i);
        frame.present[src] = 1;
        const int cardinal = input_router_gamepad_cardinal(
            &app->input_router, app->input_router.routing_active ? i : ordinal, pad_cardinal
        );
        ordinal++;
        if (gamepad_sample_single(&input->gamepads[i], cardinal, frame.down[src])) app->gamepad_active = 1;
        if (frame.down[src][KEY_HOME]) frame.pause_down = 1;
    }

    // A finger on the screen makes touch the most recent device, as a key or a button does for its own.
    if (input->pointer.latched_press && input->pointer.kind == POINTER_KIND_TOUCH) {
        app->input_router.last_active_source = INPUT_SRC_TOUCH;
    }
    int key_used = 0;
    for (int pad = 0; pad < HUMAN_PAD_COUNT; pad++) {
        for (int k = 0; k < KEY_COUNT; k++)
            key_used |= kb_down[pad][k];
    }
    HandSignal signal = {0, key_used || app->gamepad_active};
    for (int i = 0; i < POINTER_CONTACTS_MAX; i++) {
        if (input->fingers.contact[i].id != 0 && input->fingers.contact[i].events.latched_release) {
            signal.touch_released = 1;
        }
    }
    input_router_step(&app->input_router, &frame, &app->key_states, &app->input_profile);

    pointer_update(&app->pointer_state, &input->pointer, &layout.screen);
    app->raw_input = input->text;
    return signal;
}

static void app_export_diagnostics(AppContext* app)
{
    pnb_log_flush();
    char inv_path[PATH_MAX];
    const int has_inv = (platform_get_invariant_dump_path(inv_path, sizeof(inv_path)) == 0);
    const DiagnosticsSnapshot snap = {
        .version = PNB_VERSION,
        .platform = pnb_platform_name(),
        .surface = app->screen.surface,
        .sound_enabled = app->state_info.sound_enabled,
        .language = app->language,
        .router = &app->input_router,
        .bindings = &app->key_bindings,
        .invariant_path = has_inv ? inv_path : NULL,
    };
    enum { REPORT_CAP = 65536 };
    char* report = (char*)malloc(REPORT_CAP);
    if (!report) {
        controls_menu_set_diagnostics_result(&app->menu_data.controls_menu, 0, NULL);
        return;
    }
    const size_t len = diagnostics_build_report(&snap, report, REPORT_CAP);
    char exported_path[PATH_MAX];
    const int ok =
        (platform_export_file("pnb-diagnostics.txt", report, len, exported_path, sizeof(exported_path)) == 0);
    free(report);
    controls_menu_set_diagnostics_result(&app->menu_data.controls_menu, ok, ok ? exported_path : NULL);
}

static int app_update_tick(AppContext* app, AppInputPollFn poll_input, void* user_data)
{
    raw_input_clear(&app->raw_input);
    HandSignal hand = {0, 0};
    if (poll_input != NULL) {
        HostInput input;
        memset(&input, 0, sizeof(input));
        const HostInputRequest request = {input_router_reserved_gamepad_slots(&app->input_router)};
        poll_input(&input, &request, user_data);
        hand = app_route_input(app, &input);
    }
    update_sound(app->state_info.sound_enabled, &app->state_info.play_sound_effect, &app->state_info.stop_sound_effect);

    const int entering_match = (app->state_info.screen == SCREEN_GAME && app->state_info.change_screen == 1);
    const int was_in_game = (app->state_info.screen == SCREEN_GAME);
    const int was_paused = (app->state_info.paused != 0);
    const int in_hutunkeitto =
        (app->state_info.screen == SCREEN_MAIN_MENU && app->menu_data.stage == MENU_STAGE_HUTUNKEITTO);
    const int prev_hutunkeitto_turns = in_hutunkeitto ? app->menu_data.hutunkeitto.turn_count : -1;
    const SeasonFixture* fixture = &app->state_info.season_fixture;
    const bool was_on_final_card = app->state_info.screen == SCREEN_MAIN_MENU &&
                                   app->menu_info.mode == MENU_ENTRY_GAME_OVER && fixture->active &&
                                   fixture->is_playoff && fixture->match_index == SEASON_SERIES_FINAL;

    const AppLayout layout = app_layout(app);
    const HudSpace space = app_hud_space(app, &layout);
    switch (app->state_info.screen) {
    case SCREEN_GAME:
        update_game_screen(
            &app->state_info, &app->hud, &app->match_scene, &app->bodies, &app->menu_info, &space, &app->pointer_state
        );
        break;
    case SCREEN_MAIN_MENU: {
        app->menu_backdrop_seconds += 0.02f;
        update_main_menu(
            &app->state_info, &app->menu_data, &app->menu_info, &app->key_states, &app->pointer_state, &layout.ui,
            &app->input_router, &app->raw_input, &app->key_bindings, &app->language, &app->rng_seed
        );
        // After the menu's own tick, so the scene goes on from the match's last tick without missing one.
        if (menu_stage_shows_match(app->menu_data.stage)) {
            update_closed_phase_scene(&app->match_scene, &app->bodies, &app->match);
        }
        if (app->state_info.screen == SCREEN_MAIN_MENU && app->menu_data.stage == MENU_STAGE_CONTROLS &&
            controls_menu_take_diagnostics_request(&app->menu_data.controls_menu)) {
            app_export_diagnostics(app);
        }
        break;
    }
    default:
        return 1;
    }
    if (poll_input != NULL) apply_hand_signal(app, &hand);

    if (entering_match) {
        soundscape_reset_match(&app->soundscape);
        app->resume_settled_saved = 0;
        if (app->resume_enabled) match_resume_clear();
    }
    if (app->resume_enabled) {
        if (app->state_info.screen == SCREEN_GAME) {
            if (app->match.return_play.kind == RETURN_MATCH_END) {
                match_resume_clear();
                app->resume_settled_saved = 0;
            } else if (app_match_is_resumable(app)) {
                const int just_paused = (!was_paused && app->state_info.paused != 0);
                const int quiet_home =
                    (app->match.return_play.kind == RETURN_NONE && !app->match.ball.pitch_in_flight &&
                     app->match.catching_action.kind == CATCHING_ACTION_NONE &&
                     app->rules.between_pitch.bat_outcome == BAT_OUTCOME_NONE &&
                     ball_is_home(&app->match, &app->field_positions));
                if (just_paused || (quiet_home && !app->resume_settled_saved)) {
                    match_resume_save(&app->state_info, &app->input_router, app->rng_seed, MENU_ENTRY_NORMAL);
                    app->resume_settled_saved = 1;
                } else if (!quiet_home) {
                    app->resume_settled_saved = 0;
                }
            }
        } else if (was_in_game) {
            if (app->menu_info.mode == MENU_ENTRY_INTER_PERIOD || app->menu_info.mode == MENU_ENTRY_SUPER_INNING ||
                app->menu_info.mode == MENU_ENTRY_HOMERUN_CONTEST) {
                match_resume_save(&app->state_info, &app->input_router, app->rng_seed, app->menu_info.mode);
                app->resume_settled_saved = 1;
            } else if (app->menu_info.mode == MENU_ENTRY_GAME_OVER || app->menu_info.mode == MENU_ENTRY_NORMAL) {
                match_resume_clear();
                app->resume_settled_saved = 0;
            }
        }
    }
    const bool in_match = (app->state_info.screen == SCREEN_GAME);
    const bool paused = (app->state_info.paused != 0);
    const bool hutunkeitto_step =
        (!in_match && app->menu_data.stage == MENU_STAGE_HUTUNKEITTO && prev_hutunkeitto_turns >= 0 &&
         app->menu_data.hutunkeitto.turn_count > prev_hutunkeitto_turns);
    const bool in_ceremony =
        (!in_match && app->menu_data.stage == MENU_STAGE_SEASON &&
         app->menu_data.season_menu.screen == SEASON_SCREEN_CEREMONY);
    if (in_ceremony && was_on_final_card) {
        SeasonCeremonyState* ceremony = &app->menu_data.season_menu.ceremony;
        ceremony->celebration_start_tick = app->match_scene.celebration.ticks;
        ceremony->crowd = app->match_scene.crowd_mood;
    }
    // A won match is celebrated from its deciding tick, in the ring and on through its last card, until the menus move
    // on: the menus' own record that they were entered at a match's end.
    const bool match_won = (in_match && app->match_scene.celebration.ticks > 0) ||
                           (!in_match && app->menu_info.mode == MENU_ENTRY_GAME_OVER);
    const bool on_hutunkeitto = (!in_match && app->menu_data.stage == MENU_STAGE_HUTUNKEITTO);
    const SoundscapeInput sound_in = {
        .facts = in_match ? &app->state_info.tick_facts : NULL,
        .match = in_match ? app->state_info.match : NULL,
        .in_match = in_match,
        .paused = paused,
        .hutunkeitto_step = hutunkeitto_step,
        .crowd_on_stage = in_ceremony || match_won || on_hutunkeitto,
        .audience = app->stadium.audience,
        .applause = in_ceremony               ? app->menu_data.season_menu.ceremony.crowd.applause
                    : (in_match || match_won) ? app->match_scene.crowd_mood.applause
                    : on_hutunkeitto          ? app->menu_data.hutunkeitto.crowd.applause
                                              : (CrowdApplause){0},
    };
    const SoundscapeFrame sound_frame = soundscape_step(&app->soundscape, &sound_in);
    sound_apply_frame(app->state_info.sound_enabled, &sound_frame);

    raw_input_clear(&app->raw_input);
    return 0;
}

// What the match's scene is drawn from: the two worlds, the field, the rosters and this machine's presentation of them.
static SceneView app_scene_view(const AppContext* app)
{
    return (SceneView){
        .match = app->state_info.match,
        .rules = app->state_info.rules,
        .field = app->state_info.field_positions,
        .teams = app->state_info.match_rosters,
        .num_teams = app->state_info.match_roster_count,
        .input = app->state_info.client_input,
        .paused = app->state_info.paused,
        .season_fixture = app->state_info.season_fixture.active,
        .language = app->language,
    };
}

static void app_draw(AppContext* app, double alpha)
{
    // Each picture's audit, its texts and the controls it offers, describes that picture alone.
    font_audit_reset();
    ui_target_audit_reset();
    const AppLayout layout = app_layout(app);
    render_begin_frame(&layout.screen);

    MatchSceneState* view = &app->match_scene;
    switch (app->state_info.screen) {
    case SCREEN_GAME: {
        const SceneView scene = app_scene_view(app);
        if (!scene.paused) view->presented_camera = camera_director_pose_at(&view->director, &view->camera, alpha);
        const HudSpace space = app_hud_space(app, &layout);
        draw_game_screen(&scene, &app->hud, view, &app->stadium, alpha, &app->pointer_state, &layout.screen, &space);
        break;
    }
    case SCREEN_MAIN_MENU: {
        if (menu_stage_shows_match(app->menu_data.stage)) {
            SceneView scene = app_scene_view(app);
            if (app->menu_data.stage == MENU_STAGE_GAME_OVER) scene.ended = app->state_info.game_conclusion;
            view->presented_camera = camera_director_pose_at(&view->director, &view->camera, alpha);
            draw_match_scene(&scene, view, &app->stadium, alpha, &layout.screen);
        }
        draw_main_menu(
            &app->menu_data, &app->state_info.catalog, app->state_info.match_rosters,
            app->state_info.match_roster_count, app->state_info.season, app->state_info.game_conclusion,
            app->state_info.season_fixture.active, &app->stadium, app->menu_backdrop_seconds, alpha,
            &app->pointer_state, &app->input_router, &app->key_bindings, app->language, app->resource_manager,
            &layout.ui, &layout.screen
        );
        if (layout.deck_shown) {
            touch_deck_draw(&layout.deck, &layout.ui, app->fullscreen == FULLSCREEN_ON, app_nudge(app), app->language);
        } else if (layout.fullscreen_shown) {
            begin_2d_render(&layout.screen);
            const UiRect fs = layout.fullscreen_layout.control[DECK_FULLSCREEN];
            const int over =
                app->pointer_state.active && ui_rect_contains(fs, app->pointer_state.x, app->pointer_state.y);
            const int held = (app->fullscreen_held && over) || touch_deck_holds(&app->deck, DECK_FULLSCREEN);
            touch_deck_draw_fullscreen_button(fs, held, app->fullscreen == FULLSCREEN_ON, app_nudge(app));
        }
        break;
    }
    case SCREEN_LOADING:
        break;
    }

    render_end_frame();
}

// A playoffs-only season of the two fixture clubs, its one-game final the user's match today. Returns -1 on failure.
static int create_two_club_final(
    const FixtureRequest* request, StateInfo* state_info, unsigned int* rng_seed, SeasonScheduledSlot* out_slot
)
{
    SeasonConfig cfg;
    cfg.regular_format = SEASON_REGULAR_NONE;
    cfg.playoff_teams = 2;
    cfg.wins_to_advance = 1;
    cfg.innings_per_period = 4;
    int picked[2] = {request->team1, request->team2};

    if (state_info->season != NULL) {
        season_destroy(state_info->season);
    }
    state_info->season =
        season_create(&cfg, state_info->catalog.teams, state_info->catalog.count, picked, 2, 0, rng_seed);
    if (state_info->season == NULL) {
        fprintf(stderr, "Error: Failed to create season for fixture.\n");
        return -1;
    }
    if (!season_find_user_match_today(state_info->season, out_slot)) {
        fprintf(stderr, "Error: the fixture's season has no match for the user today.\n");
        return -1;
    }
    return 0;
}

// Enter the field as the from-menu entry does, skip the walk-out as a player would, then give the real referee its
// three outs, so the genuine end of the match plays out: the announcement, the whistle, the voittorinki and after it.
static void play_out_the_last_three_outs(AppContext* app)
{
    StateInfo* state_info = &app->state_info;
    state_info->screen = SCREEN_GAME;
    state_info->change_screen = 1;
    update_game_screen(
        state_info, &app->hud, &app->match_scene, &app->bodies, &app->menu_info, NULL, &app->pointer_state
    );
    intent_push(&state_info->channels.batting, (IntentMessage){.kind = INTENT_SKIP_RETURN});
    update_game_screen(
        state_info, &app->hud, &app->match_scene, &app->bodies, &app->menu_info, NULL, &app->pointer_state
    );
    state_info->rules->half_inning.outs = 3;
}

static void
fixture_complete_phase(GameRulesState* rules, int period, int first_inning, int halves, int runs0, int runs1)
{
    Scoreboard at = rules->scoreboard;
    at.period = period;
    at.inning = first_inning;
    game_record_open_phase(&rules->record, &at);
    RecordPhase* phase = &rules->record.phases[rules->record.phase_count - 1];
    phase->runs[0] = phase->first_batting_side == 0 ? runs0 : runs1;
    phase->runs[1] = phase->first_batting_side == 0 ? runs1 : runs0;
    at.inning += halves - 1;
    game_record_close_half_inning(&rules->record, &at);
    game_record_finish_phase(&rules->record, &at);
}

static void set_up_the_last_half_inning(StateInfo* state_info, int period, int leader)
{
    GameRulesState* rules = state_info->rules;
    Scoreboard* sb = &rules->scoreboard;
    const int halves = sb->half_innings_in_period;
    if (period == 1) {
        fixture_complete_phase(rules, 0, 0, halves, leader == 0 ? 2 : 1, leader == 0 ? 1 : 2);
    }
    sb->period = period;
    sb->inning = period * halves;
    game_record_open_phase(&rules->record, sb);
    RecordPhase* phase = &rules->record.phases[rules->record.phase_count - 1];
    phase->runs[0] = phase->first_batting_side == leader ? 2 + period : 1;
    phase->runs[1] = phase->first_batting_side == leader ? 1 : 2 + period;
    phase->half_innings = halves - 1;
    sb->inning += halves - 1;
}

static int apply_fixture(const FixtureRequest* request, AppContext* app)
{
    StateInfo* state_info = &app->state_info;
    MenuData* menu_data = &app->menu_data;
    unsigned int* rng_seed = &app->rng_seed;
    printf("Applying fixture: %s\n", request->name);
    GameSetup game_setup;

    if (request->team1 < 0 || request->team1 >= state_info->match_roster_count || request->team2 < 0 ||
        request->team2 >= state_info->match_roster_count) {
        printf(
            "Invalid fixture team index (team1=%d, team2=%d, available=0..%d)\n", request->team1, request->team2,
            state_info->match_roster_count - 1
        );
        return -1;
    }
    if (request->team1_control < CONTROL_PLAYER_1 || request->team1_control > CONTROL_AI ||
        request->team2_control < CONTROL_PLAYER_1 || request->team2_control > CONTROL_AI) {
        printf(
            "Invalid fixture control mode (control1=%d, control2=%d, expected 0..2)\n", request->team1_control,
            request->team2_control
        );
        return -1;
    }

    if (strcmp(request->name, "super-inning") == 0) {
        fixture_create_super_inning(
            &game_setup, request->team1, request->team2, request->team1_control, request->team2_control
        );
        initialize_game_from_menu(state_info, &game_setup, rng_seed);

        state_info->season_fixture = (SeasonFixture){0};
        state_info->rules->scoreboard.period = 2;
        state_info->rules->scoreboard.inning = state_info->rules->scoreboard.half_innings_in_period * 2;
        const int halves = state_info->rules->scoreboard.half_innings_in_period;
        fixture_complete_phase(state_info->rules, 0, 0, halves, 0, 0);
        fixture_complete_phase(state_info->rules, 1, halves, halves, 0, 0);
    } else if (strcmp(request->name, "homerun-contest") == 0) {
        fixture_create_homerun_contest(
            &game_setup, request->team1, request->team2, request->team1_control, request->team2_control
        );
        initialize_game_from_menu(state_info, &game_setup, rng_seed);

        state_info->season_fixture = (SeasonFixture){0};
        state_info->rules->scoreboard.period = 4;
        state_info->rules->scoreboard.inning = state_info->rules->scoreboard.half_innings_in_period * 2 + 2;
    } else if (strcmp(request->name, "season-final-super-inning") == 0) {
        SeasonScheduledSlot slot;
        if (create_two_club_final(request, state_info, rng_seed, &slot) != 0) return -1;
        begin_season_fixture(state_info, &slot);

        fixture_create_season_final_super_inning(
            &game_setup, slot.club_a, slot.club_b, request->team1_control, request->team2_control
        );
        initialize_game_from_menu(state_info, &game_setup, rng_seed);

        state_info->rules->scoreboard.period = 2;
        state_info->rules->scoreboard.inning = state_info->rules->scoreboard.half_innings_in_period * 2;
        const int halves = state_info->rules->scoreboard.half_innings_in_period;
        fixture_complete_phase(state_info->rules, 0, 0, halves, 0, 0);
        fixture_complete_phase(state_info->rules, 1, halves, halves, 0, 0);
    } else if (strcmp(request->name, "period-end") == 0 || strcmp(request->name, "match-end") == 0) {
        fixture_create_super_inning(
            &game_setup, request->team1, request->team2, request->team1_control, request->team2_control
        );
        game_setup.game_mode = GAME_MODE_NORMAL;
        initialize_game_from_menu(state_info, &game_setup, rng_seed);

        state_info->season_fixture = (SeasonFixture){0};
        set_up_the_last_half_inning(state_info, strcmp(request->name, "match-end") == 0, 0);
        play_out_the_last_three_outs(app);
        return 0;
    } else if (strcmp(request->name, "season-final-end") == 0) {
        // The season's one-game final in its last half-inning, the user's club leading: its win crowns them.
        SeasonScheduledSlot slot;
        if (create_two_club_final(request, state_info, rng_seed, &slot) != 0) return -1;
        begin_season_fixture(state_info, &slot);
        fixture_create_season_final_super_inning(
            &game_setup, slot.club_a, slot.club_b, request->team1_control, request->team2_control
        );
        game_setup.game_mode = GAME_MODE_NORMAL;
        initialize_game_from_menu(state_info, &game_setup, rng_seed);
        set_up_the_last_half_inning(state_info, 1, (slot.club_a == state_info->season->user_club) ? 0 : 1);
        play_out_the_last_three_outs(app);
        return 0;
    } else if (strcmp(request->name, "season-trophy") == 0) {
        if (request->team1 == request->team2) {
            fprintf(
                stderr, "Error: season-trophy requires two distinct numeric club indices (e.g. --team1 0 --team2 1).\n"
            );
            return -1;
        }
        SeasonScheduledSlot slot;
        if (create_two_club_final(request, state_info, rng_seed, &slot) != 0) return -1;
        const int user_side = (slot.club_a == 0) ? 0 : 1;
        SeasonMatchResult res = {
            .p0_runs = {user_side == 0 ? 4 : 2, user_side == 0 ? 2 : 4},
            .p1_runs = {user_side == 0 ? 3 : 1, user_side == 0 ? 1 : 3},
            .winner = user_side,
            .decided_in = SEASON_DECIDED_REGULATION,
        };
        GameRulesState final = {.scoreboard.half_innings_in_period = 8};
        for (int side = 0; side < 2; side++)
            for (int place = 0; place < ROSTER_SIZE; place++)
                final.scoreboard.teams[side].batter_order[place] = place;
        // The winners fielded last, with the lead-off player moved to a joker's place.
        final.scoreboard.plays_first = 1 - user_side;
        final.scoreboard.teams[user_side].batter_order[0] = 9;
        final.scoreboard.teams[user_side].batter_order[9] = 0;
        fixture_complete_phase(&final, 0, 0, 8, res.p0_runs[0], res.p0_runs[1]);
        fixture_complete_phase(&final, 1, 8, 8, res.p1_runs[0], res.p1_runs[1]);
        final.record.lines[user_side][3] = (PlayerLine){.kunnarit = 1, .lyodyt = 4, .tuodut = 1};
        final.record.lines[user_side][0].tuodut = 6;
        final.record.lines[1 - user_side][3].lyodyt = 2;
        final.record.lines[1 - user_side][0].tuodut = 3;
        season_record_match(state_info->season, &slot, res.winner, &final.record);
        season_finish_day(state_info->season, &slot, rng_seed);

        state_info->season_fixture = (SeasonFixture){0};
        init_season_menu(&menu_data->season_menu, state_info->season);
        open_season_ceremony(&menu_data->season_menu, state_info->season);
        menu_data->stage = MENU_STAGE_SEASON;
        menu_data->menu_music_active = 0;
        state_info->screen = SCREEN_MAIN_MENU;
        state_info->change_screen = 0;
        state_info->updated = 1;
        return 0;
    } else if (strcmp(request->name, "season-playoffs") == 0) {
        // A twelve-club Season whose every game the AI has played, through the regular season and the semifinals: the
        // Hub with every table, list and bracket full, and the final still to come.
        const SeasonConfig cfg = season_config_for_preset(SEASON_PRESET_SHORT, state_info->catalog.count);
        if (state_info->season != NULL) season_destroy(state_info->season);
        state_info->season =
            season_create(&cfg, state_info->catalog.teams, state_info->catalog.count, NULL, 0, 0, rng_seed);
        if (state_info->season == NULL) {
            fprintf(stderr, "Error: Failed to create season for fixture.\n");
            return -1;
        }
        Season* season = state_info->season;
        // The final and the bronze game are the playoffs' last stage, step 2.
        int days = 0;
        while (days++ < 64 && (season->phase == SEASON_PHASE_REGULAR ||
                               (season->phase == SEASON_PHASE_PLAYOFFS && season->playoff_round_step < 2))) {
            season_finish_day(season, NULL, rng_seed);
        }
        state_info->season_fixture = (SeasonFixture){0};
        init_season_menu(&menu_data->season_menu, season);
        open_season_hub(&menu_data->season_menu, season);
        menu_data->stage = MENU_STAGE_SEASON;
        state_info->screen = SCREEN_MAIN_MENU;
        state_info->change_screen = 0;
        state_info->updated = 1;
        return 0;
    } else {
        printf("Unknown fixture: %s\n", request->name);
        printf(
            "Available fixtures: super-inning, homerun-contest, season-final-super-inning, period-end, match-end, "
            "season-final-end, season-trophy, season-playoffs\n"
        );
        return -1;
    }

    state_info->screen = SCREEN_GAME;
    state_info->change_screen = 1;
    return 0;
}
