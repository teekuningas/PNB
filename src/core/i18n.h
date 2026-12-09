#ifndef I18N_H
#define I18N_H

// Client-side localization table. Finnish (LANG_FI) is the default; English (LANG_EN) is selectable
// from the front menu or via --lang en. Strictly client/UI-only — never read by the simulation
// engine or stored in the World.

typedef enum { LANG_FI = 0, LANG_EN = 1, LANG_COUNT } Language;

typedef enum {
    // Loading screen
    STR_LOADING_TITLE = 0,
    STR_LOADING_SUBTITLE,
    STR_LOADING_CREDIT,

    // Front menu & shared navigation
    STR_GAME_TITLE,
    STR_MENU_PLAY,
    STR_MENU_CUP,
    STR_MENU_HELP,
    STR_MENU_LANGUAGE,
    STR_MENU_QUIT,
    STR_MENU_KEY_HINT_FMT,
    STR_FRONT_MENU_KEY_HINT_FMT,

    // Game setup (team selection)
    STR_SETUP_TITLE,
    STR_TEAM_1,
    STR_TEAM_2,
    STR_CONTROLLED_BY,
    STR_PAD_1,
    STR_PAD_2,
    STR_TOUCH_CONTROLS,
    STR_AI,
    STR_INNINGS_PER_PERIOD,
    STR_TEAM_RATING_FMT,

    // Batting order & homerun contest setup
    STR_BATTING_ORDER_TITLE,
    STR_BATTING_ORDER_HINT_FMT,
    STR_BATTING_ORDER_BACK_HINT_FMT,
    STR_HOMERUN_CONTEST_TITLE,
    STR_HOMERUN_CONTEST_HINT_FMT,
    STR_COL_NAME,
    STR_COL_SPEED,
    STR_COL_POWER,
    STR_COL_ROLE,
    STR_ROLE_BATTER,
    STR_ROLE_RUNNER,
    STR_CONTINUE,
    STR_JOKER_SHORT,

    // Hutunkeitto
    STR_HUTUNKEITTO_WHO_BATS_FIRST,
    STR_HUTUNKEITTO_GRIP_HINT_FMT,
    STR_HUTUNKEITTO_CHOOSE_HINT_FMT,
    STR_HUTUNKEITTO_WINNER_CHOOSES_FMT,

    // Game over
    STR_GAME_OVER_TEAM_WINS_FMT,
    STR_GAME_OVER_MATCHUP_FMT,
    STR_GAME_OVER_CONTINUE_HINT_FMT,

    // A team named on screen: its name, plus its slot when both sides are the same club
    STR_TEAM_MIRROR_FMT,

    // Match phases: one name for each, shared by the HUD, the period summary and the game over screen
    STR_PHASE_FIRST_PERIOD,
    STR_PHASE_SECOND_PERIOD,
    STR_PHASE_SUPER_INNING,
    STR_PHASE_HOMERUN_CONTEST,
    STR_PHASE_CONTEST_ROUND_FMT,
    STR_PHASE_SCORE_FMT,

    // Period summary (between periods / tiebreakers)
    STR_PERIOD_SUMMARY_P1_TITLE,
    STR_PERIOD_SUMMARY_SUPER_TITLE,
    STR_PERIOD_SUMMARY_CONTEST_TITLE,
    STR_PERIOD_SUMMARY_CONTEST_ROUND_TITLE_FMT,

    // Cup menu
    STR_CUP_RESUME,
    STR_CUP_NEW,
    STR_CUP_LOAD,
    STR_CUP_MENU_TITLE,
    STR_CUP_NEXT_DAY,
    STR_CUP_SCHEDULE,
    STR_CUP_TREE,
    STR_CUP_TREE_TITLE,
    STR_CUP_SAVE,
    STR_CUP_WON_FMT,
    STR_CUP_CHAMPION_BANNER_FMT,
    STR_CUP_YOUR_TEAM_TAG,
    STR_CUP_SELECT_TEAM,
    STR_CUP_WINS_TO_ADVANCE,
    STR_NUM_ONE,
    STR_NUM_TWO,
    STR_NUM_THREE,
    STR_CUP_NO_CUP,
    STR_CUP_FINISHED,
    STR_CUP_SAVE_FAILED,
    STR_CUP_DAY_FMT,
    STR_CUP_LOAD_TITLE,
    STR_CUP_SAVE_TITLE,
    STR_CUP_SLOT_FINISHED_FMT,
    STR_CUP_SLOT_NEXT_FMT,
    STR_CUP_SLOT_IN_PROGRESS_FMT,
    STR_CUP_EMPTY_SLOT,
    STR_CUP_CHAMPION_TITLE,
    STR_CUP_CREDITS,

    // Help menu
    STR_HELP_PAGE_HINT_FMT,
    STR_HELP_CONTROLS_TITLE,
    STR_HELP_CTRL_DIR_FMT,
    STR_HELP_CTRL_ACT1_FMT,
    STR_HELP_CTRL_ACT2_FMT,
    STR_HELP_CTRL_STRAFE_L_FMT,
    STR_HELP_CTRL_STRAFE_R_FMT,
    STR_HELP_CTRL_PAUSE_FMT,
    STR_HELP_BATTING_TITLE,
    STR_HELP_BATTING_BODY,
    STR_HELP_RUNNING_TITLE,
    STR_HELP_RUNNING_BODY,
    STR_HELP_PITCHING_TITLE,
    STR_HELP_PITCHING_BODY,
    STR_HELP_FIELDING_TITLE,
    STR_HELP_FIELDING_BODY,
    STR_HELP_ABOUT_TITLE,
    STR_HELP_ABOUT_BODY,

    // In-game pause overlay & shared back-to-menu label
    STR_PAUSE_TITLE,
    STR_PAUSE_RESUME,
    STR_MAIN_MENU,
    STR_PAUSE_HINT_FMT,
    STR_PAUSE_CTRL_MOVE_FMT,
    STR_PAUSE_CTRL_ACTIONS_FMT,
    STR_PAUSE_CTRL_STRAFE_FMT,

    // Unified UI chrome & touch hints
    STR_UI_BACK,
    STR_UI_PREV,
    STR_UI_NEXT,
    STR_UI_UNDO,
    STR_UI_READY,
    STR_UI_SWAPPING,
    STR_UI_SCOUT_FASTEST_FMT,
    STR_UI_SCOUT_STRONGEST_FMT,
    STR_UI_TOUCH_TAP_HINT,
    STR_UI_TOUCH_SWAP_HINT,
    STR_UI_TOUCH_CONTEST_HINT,
    STR_UI_TOUCH_GRIP_HINT,
    STR_UI_TOUCH_CHOOSE_HINT,

    // In-game HUD
    STR_HUD_OUT,
    STR_HUD_WOUNDED,
    STR_HUD_RUN,
    STR_HUD_FOUL,
    STR_HUD_STRIKE,
    STR_HUD_BALL,
    STR_HUD_INNING_ENDING,
    STR_HUD_NEXT_PAIR,
    STR_HUD_TWO_RUNS,
    STR_HUD_DECISIVE_RUN,
    STR_HUD_FREE_WALK_PROMPT,
    STR_HUD_FREE_WALK_HINT_FMT,
    STR_HUD_CHOOSE_BATTER_FMT,
    STR_HUD_THROW_TO_BASE,
    STR_HUD_PLAYER_STATS_FMT,
    STR_HUD_INNING_FMT,
    STR_HUD_PAIR_FMT,
    STR_HUD_BALLS_FMT,
    STR_HUD_STRIKES_FMT,
    STR_HUD_RUNS_FMT,
    STR_HUD_HOME_SHORT,
    STR_HUD_P1_SHORT,
    STR_HUD_P2_SHORT,
    STR_HUD_METER_SWING,
    STR_HUD_METER_PITCH,
    STR_HUD_METER_THROW,
    STR_HUD_OFFER_TAKE,
    STR_HUD_OFFER_DECLINE,
    STR_HUD_OFFER_SELECT,
    STR_HUD_OFFER_NEXT,
    STR_HINT_PITCH_RIGHTS,
    STR_HINT_PITCHER_OFF_PLATE,
    STR_HINT_WAIT_FREE_WALK,
    STR_HINT_WAIT_BATTER,
    STR_HINT_BATTER_FIRST_PITCH,
    STR_HINT_THROW_TOO_CLOSE,
    STR_HINT_DROP_KOPPI_FMT,

    STR_COUNT
} StringId;

void i18n_set_language(Language lang);
Language i18n_get_language(void);
void i18n_toggle_language(void);

// Parse a CLI language code ("fi" or "en", case-insensitive). Returns 1 on success, 0 otherwise.
int i18n_parse_language(const char* code, Language* out_lang);

// Pure lookup for a specific language (used directly by unit tests to validate all locales).
const char* i18n_get_for(Language lang, StringId id);

// Convenience lookup using the currently active UI language.
const char* i18n_get(StringId id);

#endif /* I18N_H */
