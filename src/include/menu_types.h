#ifndef MENU_TYPES_H
#define MENU_TYPES_H

#include "foundation.h"
#include "game_setup.h"
#include "cup.h"
#include "input_router.h"
#include "ui_layout.h"

// The menus' layout slots.
#define SLOT_COUNT 14

#define DEFAULT_TEAM_1 0
#define DEFAULT_TEAM_2 1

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
} MenuInfo;

typedef enum {
    MENU_STAGE_FRONT,
    MENU_STAGE_TEAM_SELECTION,
    MENU_STAGE_CONTEST_SELECTION, // Front-menu trigger for standalone home-run contest setup
    MENU_STAGE_BATTING_ORDER_1,
    MENU_STAGE_BATTING_ORDER_2,
    MENU_STAGE_HUTUNKEITTO,
    MENU_STAGE_PERIOD_SUMMARY,
    MENU_STAGE_GAME_OVER,
    MENU_STAGE_HOMERUN_CONTEST_1,
    MENU_STAGE_HOMERUN_CONTEST_2,
    MENU_STAGE_CUP,
    MENU_STAGE_HELP,
    MENU_STAGE_GO_TO_GAME,
    // Special stage for quitting the application
    MENU_STAGE_QUIT
} MenuStage;

typedef enum {
    QUICK_MATCH_NORMAL = 0,
    QUICK_MATCH_HOMERUN_CONTEST = 1,
} QuickMatchKind;

typedef enum {
    TEAM_SELECTION_STAGE_MATCHUP = 0,
    TEAM_SELECTION_STAGE_SIDE_SELECT = 1,
} TeamSelectionStage;

typedef enum {
    MATCHUP_FOCUS_TEAM_1 = 0,
    MATCHUP_FOCUS_TEAM_2 = 1,
    MATCHUP_FOCUS_RULES = 2,
} MatchupFocus;

typedef enum {
    SIDE_SELECT_LEFT = -1,
    SIDE_SELECT_CENTER = 0,
    SIDE_SELECT_RIGHT = 1,
} SideSelectSide;

typedef struct {
    char name[32];
    int speed;
    int power;
} BattingOrderPlayer;

// State for batting order screen
typedef struct {
    int pointer;
    int rem;
    int mark;
    int can_go_back;
    int batting_order[PLAYERS_IN_TEAM + JOKER_COUNT];
    int team_index;
    TeamControlMode player_control;
    BattingOrderPlayer players[PLAYERS_IN_TEAM + JOKER_COUNT];
} BattingOrderState;

// State specific to the 2-screen Quick Match / Home-Run Contest setup flow (Matchup & Side Select)
typedef struct {
    QuickMatchKind match_kind;
    TeamSelectionStage state;
    MatchupFocus focus;
    int team1;
    int team2;
    int innings; // 1, 2, or 4 full innings per period (normal match)
    int contest_pairs; // 3 or 5 pairs per round (standalone home-run contest)
    int num_teams;
    UiScrollState scroll1;
    UiScrollState scroll2;
    SideSelectSide source_side[INPUT_SRC_COUNT];
    int side_initialized;
} TeamSelectionState;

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
    int pointer;
    int rem;
} HutunkeittoState;

// State for the main menu screen
typedef struct {
    int pointer;
    int rem;
} FrontMenuState;

// State for the help screen
typedef struct {
    int page;
    UiScrollState scroll;
} HelpMenuState;

// Snapshot shown between periods / tiebreakers before batting-order or contest-pair selection.
typedef struct {
    MenuMode entry_mode; // MENU_ENTRY_INTER_PERIOD, MENU_ENTRY_SUPER_INNING, or MENU_ENTRY_HOMERUN_CONTEST
    int period; // Next period about to begin (1, 2, 4, 6, ...)
    int standalone_contest; // 1 when match started directly as a standalone home-run contest
    int team_ids[2]; // Roster indices into StateInfo.team_data (value - 1)
    int period0_runs[2];
    int period1_runs[2];
    int period2_runs[2];
    int period3_runs[2];
} PeriodSummaryState;

// State for the home-run contest stages (one per team)
typedef struct {
    int team_index; // index into StateInfo.team_data
    TeamControlMode player_control;
    int pointer; // current menu cursor (0=Continue, 1+ = player slots)
    int rem; // total cursor positions = players+1
    int can_go_back; // 1 when fresh standalone contest allows backing out before any picks
    int choice_count; // total picks per team (batters+runners)
    int choice_counter; // how many picks made so far
    int choices[2][MAX_HOMERUN_PAIRS]; // [0]=batters, [1]=runners
} HomerunContestState;

typedef enum {
    CUP_MENU_SCREEN_INITIAL,
    CUP_MENU_SCREEN_ONGOING,
    CUP_MENU_SCREEN_NEW_CUP,
    CUP_MENU_SCREEN_LOAD_CUP,
    CUP_MENU_SCREEN_VIEW_SCHEDULE,
    CUP_MENU_SCREEN_VIEW_TREE,
    CUP_MENU_SCREEN_SAVE_CUP,
    CUP_MENU_SCREEN_END_CREDITS
} CupMenuScreen;

typedef enum { NEW_CUP_STAGE_TEAM_SELECTION, NEW_CUP_STAGE_WINS_TO_ADVANCE, NEW_CUP_STAGE_INNINGS } NewCupStage;

typedef struct {
    float x;
    float y;
} TreeCoordinates;

typedef struct {
    float credits_scroll_x;
} CreditsMenuState;

typedef struct {
    int pointer;
    int rem;
} CupInitialState;

typedef struct {
    int pointer;
    int rem;
} CupOngoingState;

typedef struct {
    int pointer;
    int rem;
    NewCupStage new_cup_stage;
    TeamID team_selection;
    int wins_to_advance;
    UiScrollState scroll;
} CupNewState;

typedef struct {
    int pointer;
    int rem;
    int save_failed;
} CupLoadSaveState;

typedef struct {
    int exists;
    TeamID user_team_id;
    TeamID opponent_team_id;
    int is_finished;
    int current_day;
} SaveSlotInfo;

typedef struct {
    TreeCoordinates tree_coordinates[SLOT_COUNT];
} CupViewTreeState;

typedef struct {
    CupMenuScreen screen;

    CupInitialState initial;
    CupOngoingState ongoing;
    CupNewState new_cup;
    CupLoadSaveState load_save;
    CupViewTreeState view_tree;
    CreditsMenuState credits_menu;

    SaveSlotInfo save_slots[5]; // Cached information about save files
} CupMenuState;

typedef struct MenuData {
    // Game Setup Data
    GameSetup pending_game_setup;

    // Menu State
    MenuStage stage;
    FrontMenuState front_menu;
    TeamSelectionState team_selection;
    BattingOrderState batting_order;
    HutunkeittoState hutunkeitto;
    HomerunContestState homerun1;
    HomerunContestState homerun2;
    CupMenuState cup_menu;
    HelpMenuState help_menu;
    PeriodSummaryState period_summary;
} MenuData;

#endif /* MENU_TYPES_H */
