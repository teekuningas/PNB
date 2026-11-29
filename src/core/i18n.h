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
    STR_MENU_KEY_HINT,

    // Game setup (team selection)
    STR_SETUP_TITLE,
    STR_TEAM_1,
    STR_TEAM_2,
    STR_CONTROLLED_BY,
    STR_PAD_1,
    STR_PAD_2,
    STR_AI,
    STR_INNINGS,

    // Batting order & homerun contest setup
    STR_BATTING_ORDER_TITLE,
    STR_BATTING_ORDER_HINT,
    STR_HOMERUN_CONTEST_TITLE,
    STR_HOMERUN_CONTEST_HINT,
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

    // Game over
    STR_GAME_OVER_VICTORY_FMT,
    STR_GAME_OVER_CONGRATS_FMT,
    STR_GAME_OVER_MATCHUP_FMT,
    STR_GAME_OVER_CONTINUE_HINT,
    STR_PERIOD_1_FMT,
    STR_PERIOD_2_FMT,
    STR_SUPER_INNING_FMT,
    STR_HOMERUN_CONTEST_FMT,

    // Period summary (between periods / tiebreakers)
    STR_PERIOD_SUMMARY_P1_TITLE,
    STR_PERIOD_SUMMARY_SUPER_TITLE,
    STR_PERIOD_SUMMARY_CONTEST_TITLE,
    STR_PERIOD_SUMMARY_CONTEST_EXTRA_TITLE,
    STR_PERIOD_SUMMARY_LEADS_FMT,
    STR_PERIOD_SUMMARY_P1_TIED,
    STR_PERIOD_SUMMARY_SUPER_SITUATION,
    STR_PERIOD_SUMMARY_CONTEST_SITUATION,
    STR_PERIOD_SUMMARY_CONTEST_EXTRA_SITUATION,

    // Cup menu
    STR_CUP_RESUME,
    STR_CUP_NEW,
    STR_CUP_LOAD,
    STR_CUP_MENU_TITLE,
    STR_CUP_NEXT_DAY,
    STR_CUP_SCHEDULE,
    STR_CUP_TREE,
    STR_CUP_SAVE,
    STR_CUP_WON_FMT,
    STR_CUP_SELECT_TEAM,
    STR_CUP_WINS_TO_ADVANCE,
    STR_NUM_ONE,
    STR_NUM_TWO,
    STR_NUM_THREE,
    STR_CUP_INNINGS_IN_PERIOD,
    STR_CUP_NO_CUP,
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
    STR_HELP_P1_DIR,
    STR_HELP_P1_ACT1,
    STR_HELP_P1_ACT2,
    STR_HELP_P1_STRAFE_L,
    STR_HELP_P1_STRAFE_R,
    STR_HELP_P1_PAUSE,
    STR_HELP_P2_DIR,
    STR_HELP_P2_ACT1,
    STR_HELP_P2_ACT2,
    STR_HELP_P2_STRAFE_L,
    STR_HELP_P2_STRAFE_R,
    STR_HELP_P2_PAUSE,
    STR_HELP_BATTING_TITLE,
    STR_HELP_BATTING_BODY,
    STR_HELP_RUNNING_TITLE,
    STR_HELP_RUNNING_BODY,
    STR_HELP_PITCHING_TITLE,
    STR_HELP_PITCHING_BODY,
    STR_HELP_FIELDING_TITLE,
    STR_HELP_FIELDING_BODY,

    // In-game HUD
    STR_HUD_PAUSED,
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
    STR_HUD_THROW_TO_BASE,
    STR_HUD_PLAYER_STATS_FMT,
    STR_HUD_INNING_FMT,
    STR_HUD_PAIR_FMT,
    STR_HUD_BALLS_FMT,
    STR_HUD_STRIKES_FMT,
    STR_HUD_RUNS_FMT,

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
