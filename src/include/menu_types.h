#ifndef MENU_TYPES_H
#define MENU_TYPES_H

#include "crowd.h"
#include "foundation.h"
#include "game_setup.h"
#include "i18n.h"
#include "input_router.h"
#include "platform.h"
#include "hall_of_fame.h"
#include "season.h"
#include "ui_keyboard.h"
#include "ui_layout.h"

// Describes the reason the menu is being entered, usually from the game screen.
// This determines the menu's starting screen.
typedef enum {
    MENU_ENTRY_NORMAL = 0, // Normal startup, show the main front page.
    MENU_ENTRY_INTER_PERIOD = 1, // Between periods, go to batting order.
    MENU_ENTRY_SUPER_INNING = 2, // Game tied, go to batting order for super inning.
    MENU_ENTRY_HOMERUN_CONTEST = 3, // Super inning tied, go to homerun contest setup.
    MENU_ENTRY_GAME_OVER = 4 // Game is over, show the summary screen.
} MenuMode;

typedef struct _MenuInfo {
    MenuMode mode;
    bool period_break_skipped;
} MenuInfo;

// The menu screens. A screen that serves a team (a line-up) takes the team from the step of the match setup
// flow it is shown for, so one screen serves both teams.
typedef enum {
    MENU_STAGE_FRONT,
    MENU_STAGE_MATCHUP,
    MENU_STAGE_SIDE_SELECT,
    MENU_STAGE_BATTING_ORDER,
    MENU_STAGE_CONTEST_LINE_UP,
    MENU_STAGE_HUTUNKEITTO,
    MENU_STAGE_PERIOD_SUMMARY,
    MENU_STAGE_GAME_OVER,
    MENU_STAGE_SEASON,
    MENU_STAGE_CLUBS,
    MENU_STAGE_CONTROLS,
    MENU_STAGE_HELP,
} MenuStage;

// What a screen's update asks of the router this tick.
typedef enum {
    SCREEN_STAY, // still at work
    SCREEN_DONE, // its work is finished: the router moves on
    SCREEN_BACK, // Back went past the screen's own layers: the router steps back to what came before it
} ScreenResult;

// Why a match is being set up, which decides the screens it passes through (match_flow.c has the table).
typedef enum {
    MATCH_FLOW_QUICK_MATCH,
    MATCH_FLOW_CONTEST,
    MATCH_FLOW_SEASON_FIXTURE,
    MATCH_FLOW_BETWEEN_PERIODS,
    MATCH_FLOW_SUPER_INNING,
    MATCH_FLOW_CONTEST_ROUND,
    MATCH_FLOW_COUNT,
} MatchFlow;

typedef enum {
    SIDE_SELECT_LEFT = -1,
    SIDE_SELECT_CENTER = 0,
    SIDE_SELECT_RIGHT = 1,
} SideSelectSide;

// Matchup: the two clubs and how long the match is.
typedef struct {
    int focus; // index into the Matchup focus table (the two lists, Random, the rule pills, Side Select)
    int contest; // 1 when setting up a home-run contest: the rule is pairs per round, not innings per period
    int clubs[2]; // the club chosen in each team's list
    int innings; // 1, 2 or 4 full innings per period (a match)
    int contest_pairs; // 3 or 5 pairs per round (a contest)
    int num_clubs;
    int in_view[2]; // the club each list last scrolled to, or -1: a new choice is brought into view once
    UiScrollState scroll[2];
} MatchupState;

// Side Select: every physical controller slides itself onto a team, or stays in the middle for the AI.
typedef struct {
    SideSelectSide source_side[INPUT_SRC_COUNT];
    SideSelectSide fixed_side; // Season keeps the player's club; only its controller is chosen.
    int seated;
} SideSelectState;

typedef struct {
    char name[ROSTER_NAME_UTF8_BYTES];
    int speed;
    int power;
} BattingOrderPlayer;

// A team's batting order: twelve rows and Continue. Choosing a row marks it; choosing another swaps the two.
typedef struct {
    int focus; // a row 0..11, or LINE_UP_FOCUS_CONTINUE
    int mark; // the row marked to swap, or -1
    int team; // the team slot (0 or 1) this order is for
    TeamControlMode control;
    int batting_order[PLAYERS_IN_TEAM + JOKER_COUNT];
    BattingOrderPlayer players[PLAYERS_IN_TEAM + JOKER_COUNT];
    UiScrollState scroll; // only where the rows are taller than the screen
} BattingOrderState;

// Hutunkeitto (§11): at the start of the match the referee tosses the bat, the two captains take it hand
// over hand, and the one whose hand ends on top chooses who bats first. The same captain chooses again
// before a super inning, without a new toss; the second period needs no choice (the sides swap).
typedef enum {
    HUTUNKEITTO_TOSS, // the drop length is drawn
    HUTUNKEITTO_BAT_FALLING, // the bat falls from the referee's hand
    HUTUNKEITTO_CATCH, // both captains take the bat
    HUTUNKEITTO_GRIP, // each human captain adjusts the grip and declares ready
    HUTUNKEITTO_CLIMB, // the hands climb the bat in turn
    HUTUNKEITTO_LIFT, // the winner lifts the bat away
    HUTUNKEITTO_CHOICE, // the winner chooses who bats first
} HutunkeittoPhase;

typedef struct {
    HutunkeittoPhase phase;
    int bat_timer;
    int bat_timer_limit;
    int bat_timer_count;
    int left_ready;
    int right_ready;
    int turn_count;
    float bat_height;
    float bat_position;
    float left_hand_height;
    float left_hand_position;
    float right_hand_height;
    float right_hand_position;
    float temp_left_height;
    float hands_z;
    float referee_hand_height;
    int left_scale_count;
    int right_scale_count;
    int plays_first;
    int chooser; // team slot (0 or 1) whose captain chooses the batting side
    int toss_held; // 1: the opening toss is played out; 0: the super inning's choice, made without a toss
    int focus; // the choice card focus rests on: 0 bats first, 1 fields first
    int paused; // 1: Pause card is open over hutunkeitto (point of no return on the field)
    int pause_focus; // 0: Resume, 1: Exit to Main Menu / Season
    CrowdMood crowd; // the stands behind the hutunkeitto, who greet its winner
} HutunkeittoState;

// State for the main menu screen
typedef struct {
    int focus;
} FrontMenuState;

// State for the help screen: a tab per page over a scrolling page, Previous and Next.
typedef struct {
    int page;
    int focus; // index into the Help focus table (the tabs, the page, Previous, Next)
    UiScrollState scroll;
} HelpMenuState;

// State for the Controls screen: one tab per kind of controller (keyboard rebindable), plus Diagnostics.
typedef enum {
    CONTROLS_TAB_KEYBOARD = 0,
    CONTROLS_TAB_GAMEPAD = 1,
    CONTROLS_TAB_TOUCH = 2,
    CONTROLS_TAB_DIAGNOSTICS = 3,
    CONTROLS_TAB_COUNT = 4,
} ControlsTab;

typedef struct {
    ControlsTab tab;
    int focus; // index into the screen's focus table (tabs, the binding rows, Reset, Diagnostics export)
    int rebinding_slot; // -1 when navigating, or 0..KEY_BIND_SLOT_COUNT-1 while listening for a key
    FileWriteStatus write_status;
    int saved_flash;
    int diag_requested;
    StringId diag_status_id;
    char diag_status_arg[160];
    int diag_flash;
    UiScrollState scroll;
} ControlsMenuState;

#define CLUBS_IMPORT_MAX 32

typedef struct {
    char filename[128];
    char club_name[ROSTER_NAME_UTF8_BYTES];
    TeamKit kit;
} ClubsImportItem;

// State for the minimal in-game Clubs & Kit Editor
typedef struct {
    int selected_club;
    int active_tab; // 0 = Club & Kit, 1 = Roster (12)
    int focus; // index into the editor's focus table (club list, buttons, tabs, the active tab's controls)
    int active_kit; // 0 = home, 1 = away
    int kit_part; // 0=jersey, 1=stripe, 2=sleeves, 3=pants, 4=panel, 5=helmet
    unsigned int colors_seed;
    int selected_player; // 0..11 on Roster tab
    int editing_target; // 0=none, 1=club name, 2=player name
    int edit_changed;
    char edit_buf[ROSTER_NAME_UTF8_BYTES];
    UiKeyboard keyboard;
    int confirm_delete;
    int confirm_reset;
    FileWriteStatus write_status;
    char last_saved_path[PATH_MAX];
    int pending_club_index;
    char deleted_club_id[RECORD_ID_MAX];
    int resetting;
    int saved_flash;
    StringId status_id;
    char status_arg[160];
    int status_flash;
    int awaiting_import;
    int import_open;
    int import_focus; // 0 = file list, 1 = Import, 2 = Refresh, 3 = Close
    int import_selected;
    int import_count;
    char import_dir[PATH_MAX];
    ClubsImportItem import_items[CLUBS_IMPORT_MAX];
    UiScrollState import_scroll;
    UiScrollState club_scroll;
    UiScrollState work_scroll;
    int narrow_editing; // 1 when narrow screen stepped from the club list into the chosen club's editor
} ClubsMenuState;

// Snapshot shown between periods / tiebreakers before batting-order or contest-pair selection.
typedef struct {
    MatchFlow flow; // what comes next: the second period, the super inning, or a home-run contest round
    int last_period; // The period the teams have just played
    int standalone_contest; // 1 when match started directly as a standalone home-run contest
    int team_ids[2]; // Roster indices into StateInfo.match_rosters (value - 1)
    int phase_runs[4][2];
} PeriodSummaryState;

// A team's home-run contest line-up: who bats and who runs in each pair.
typedef struct {
    int focus; // a player row 0..11, or LINE_UP_FOCUS_CONTINUE
    int team; // the team slot (0 or 1) this line-up is for
    int club; // index into StateInfo.match_rosters
    TeamControlMode control;
    int pairs; // batter-runner pairs to fill
    int choices[2][MAX_HOMERUN_PAIRS]; // [0]=batters, [1]=runners; -1 is a free slot
    UiScrollState scroll;
} ContestLineUpState;

typedef enum {
    SEASON_SCREEN_ENTRY = 0,
    SEASON_SCREEN_SETUP = 1,
    SEASON_SCREEN_PICK_CLUBS = 2,
    SEASON_SCREEN_HUB = 3,
    SEASON_SCREEN_CEREMONY = 4,
    SEASON_SCREEN_LOAD = 5,
    SEASON_SCREEN_CHAMPIONS = 6,
} SeasonMenuScreen;

typedef enum {
    SEASON_HUB_TAB_STANDINGS = 0,
    SEASON_HUB_TAB_SCHEDULE = 1,
    SEASON_HUB_TAB_PLAYOFFS = 2,
    SEASON_HUB_TAB_STATS = 3,
    SEASON_HUB_TAB_SETTINGS = 4,
    SEASON_HUB_TAB_COUNT = 5,
} SeasonHubTab;

typedef struct {
    SeasonLoadStatus status;
    char season_id[SEASON_ID_MAX];
    char filename[256];
    long long updated_at;
    int has_regular_season;
    SeasonPhase phase;
    int current_round;
    int num_regular_rounds;
    int playoff_step;
    int has_bronze;
    char user_club_name[40];
    TeamKit user_club_kit;
    char champion_name[40];
} SeasonSaveSlotInfo;

// The Season's front door: Continue (when a season is under way), New season, Load.
typedef struct {
    int focus;
} SeasonEntryState;

// A new season's settings: your club, a preset, and the rules a preset sets (each may be changed).
typedef struct {
    int focus; // index into the Setup focus table (club list/row, preset tabs, rule pills, Start)
    int user_club;
    int picking_club; // narrow screens open the club list in the body; Back closes it
    int club_in_view; // the club the list last scrolled to, or -1
    SeasonPreset preset;
    SeasonConfig config;
    UiScrollState club_scroll;
    UiScrollState rules_scroll;
} SeasonSetupState;

// A competition with more eligible clubs than places: which clubs play.
typedef struct {
    int focus; // a club card, then Random, then Start
    unsigned char picked[MAX_LOADED_TEAMS];
    UiScrollState scroll;
} SeasonPickState;

// The season under way: standings, schedule, playoffs and stats, Keep a copy, and the day's match.
typedef struct {
    int focus; // index into the Hub focus table (tabs, Keep a copy, body, day/stat toggles, main action)
    SeasonHubTab tab;
    int day_view; // the day of the season the schedule shows, as season_day counts them
    int stats_mode; // 0 = Batters (K+T), 1 = Runners (Tuodut)
    FileWriteStatus copy_status;
    char copy_path[PATH_MAX];
    int copy_flash;
    UiScrollState scroll;
} SeasonHubState;

// The finished season's champions' ceremony: its own clock, the ticks it has run. The camera, the crowd, the applause
// and the credits rolling beneath it are all derived from it.
typedef struct {
    int ticks;
    int celebration_start_tick;
    CrowdMood crowd;
} SeasonCeremonyState;

// Saved Seasons in profile/seasons/, sorted most-recent-first, with Load and Delete per entry.
#define SEASON_LIST_MAX 64

typedef struct {
    int focus; // row * 2 (load) or row * 2 + 1 (delete)
    int count;
    int confirm_delete; // row index armed for delete, or -1
    FileWriteStatus write_status;
    char pending_delete_path[PATH_MAX];
    int load_failed;
    UiScrollState scroll;
    SeasonSaveSlotInfo info[SEASON_LIST_MAX];
} SeasonSlotsState;

// The Hall of Fame, as read from this machine when the page opened: every finished season's champions, newest first.
typedef struct {
    HallOfFame hall;
    UiScrollState scroll; // Up and Down scroll it; it has no other control
    int load_failed;
} SeasonChampionsState;

// The Season area: one page at a time, each with its own state.
typedef struct {
    SeasonMenuScreen screen;
    SeasonEntryState entry;
    SeasonSetupState setup;
    SeasonPickState pick;
    SeasonHubState hub;
    SeasonCeremonyState ceremony;
    SeasonSlotsState slots;
    SeasonChampionsState champions;
} SeasonMenuState;

typedef struct MenuData {
    // The match being set up: each screen of its flow starts from it and writes its choice back into it.
    GameSetup setup;
    MatchFlow flow;
    int flow_step; // index into the flow's steps while a screen of it is shown

    MenuStage stage;
    int menu_music_active; // 1 while lobby menu music is playing; 0 on calm on-field ceremonial stages
    FrontMenuState front_menu;
    MatchupState matchup;
    SideSelectState side_select;
    BattingOrderState batting_order;
    ContestLineUpState contest_line_up;
    HutunkeittoState hutunkeitto;
    PeriodSummaryState period_summary;
    SeasonMenuState season_menu;
    ClubsMenuState clubs_menu;
    ControlsMenuState controls_menu;
    HelpMenuState help_menu;
} MenuData;

#endif /* MENU_TYPES_H */
