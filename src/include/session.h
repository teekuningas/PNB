#ifndef SESSION_H
#define SESSION_H

// The session — StateInfo, the assembly point the program runs on: the screen it is on, the two worlds, the
// tick's channels and outputs, and the controllers' memories, which it holds only by pointer and names only
// by forward declaration: whoever needs to see inside one includes that controller's own header. A stage
// is never handed this struct; update_game_frame destructures it into each stage's honest arguments.

#include "field.h"
#include "world.h"
#include "rules_state.h"
#include "intents.h"
#include "tick_outputs.h"
#include "key_states.h"
#include "team_data.h"

// Held by pointer and defined by their owners: the season (src/season), and the two controllers' memories.
typedef struct _Season Season;
typedef struct _ClientInputState ClientInputState;
typedef struct _AIControllerState AIControllerState;

// The Season fixture the match being set up or played is, so its result is recorded there when it ends.
// Session state, never the World's: the engine does not know a season exists. `active` is 0 for a quick
// match or a contest, and between matches.
typedef struct {
    int active;
    int recorded; // 1 once the finished match has been recorded and auto-saved into the Season
    int is_playoff; // 0 = regular match, 1 = playoff series game
    int match_index; // flat regular match index or playoff series slot (0..7)
    int club_a; // club index in Season.clubs for the home side
    int club_b; // club index in Season.clubs for the away side
    int crowns_champions[2]; // 1 for a side whose win here wins the final series: its champions' trophy is on the field
} SeasonFixture;

typedef struct _StateInfo {
    // Main menu or game screen active
    ScreenState screen;
    int change_screen;
    int updated;
    int play_sound_effect;
    int stop_sound_effect;
    int sound_enabled;
    EntranceFormation entrance; // starting formation requested for the next field entry
    SeasonFixture season_fixture;
    // Whether the match is paused: SESSION control, which decides whether a tick runs at all, so it is not
    // game state and lives with whoever runs the session rather than in the World. The player pauses it
    // from the screen, and starting the game screen clears it.
    int paused;
    // Whether the state validator has found this match broken: reported once, never shown, and what a headless run
    // fails on. Starting the game screen clears it.
    int state_fault;
    // addresses to important information structures
    KeyStates* key_states;
    TeamCatalog catalog; // the clubs on this machine (see TeamCatalog)
    // The rosters of the match being set up or played: the catalog's clubs for a quick match or a contest,
    // the season's snapshot for a season match, so editing a club never changes a season under way. Set
    // where a match's setup begins (match_rosters_from_catalog / begin_season_fixture); the
    // engine reads it, nothing edits through it.
    TeamData* match_rosters;
    int match_roster_count;
    FieldPositions* field_positions;
    MatchSession* match;
    ClientInputState* client_input; // client-local input memory — NOT synced (see ClientInputState)
    AIControllerState* ai_controller; // controller-private AI memory — NOT synced (see AIControllerState)
    // The per-team intent channels — held BY VALUE, because they are neither a world nor a memory:
    // they are the tick's input, alive only between the CONTROL stage and the INGEST gate of the same
    // frame. Storing them here just gives that per-tick value a place to sit on this machine; the
    // state validator holds them to being empty at every frame boundary.
    IntentChannels channels;
    // What the referee pronounced this tick — OUT, STRIKE, RUN — for the screen to show. An OUTPUT of the
    // tick, beside the channels that are its input and for the same reason held by value: the referee
    // empties it at the top of every tick and the screen consumes it, and it is in no snapshot, so whether
    // anybody displayed an announcement can never reach a future frame.
    GameEventType announcement;
    TickFacts tick_facts; // complete tick observations, read-only to their client consumers
    TickRefusals tick_refusals; // gate refusals from the latest tick, read-only to client hints
    GameRulesState* rules;
    Season* season; // Active unified Season / Playoffs competition state
    GameConclusion* game_conclusion;
} StateInfo;

#endif /* SESSION_H */
