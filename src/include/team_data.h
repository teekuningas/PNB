#ifndef TEAM_DATA_H
#define TEAM_DATA_H

// The rosters as loaded from data/teams.xml: who is in each team, and each player's speed and power.
// Read-only once loaded; the World copies what it needs into the players at a half-inning's setup.

#define MAX_LOADED_TEAMS 256

// The editor limits club and player names, not the XML catalog.
#define ROSTER_NAME_MAX_CHARS 18
#define ROSTER_NAME_UTF8_BYTES (4 * ROSTER_NAME_MAX_CHARS + 1)

typedef int TeamID;

typedef enum {
    KIT_PATTERN_SOLID = 0,
    KIT_PATTERN_PINSTRIPE = 1,
    KIT_PATTERN_HOOPS = 2,
    KIT_PATTERN_WIDE_STRIPE = 3,
} KitPattern;

typedef struct _KitColor {
    unsigned char r;
    unsigned char g;
    unsigned char b;
} KitColor;

// Data-driven uniform palette for a club, rendered into the player UV atlas (core/kit_atlas.c)
// and shown as club color swatches in menus and the broadcast HUD. Ignored by the simulation engine.
typedef struct _TeamKit {
    KitColor jersey;
    KitColor jersey_stripe;
    KitColor sleeves;
    KitColor pants;
    KitColor pants_panel;
    KitColor helmet;
    KitColor collar;
    KitPattern pattern;
    int pants_pinstripe;
} TeamKit;

// struct to keep player data
typedef struct _PlayerData {
    char* id;
    char* name;
    int speed;
    int power;
} PlayerData;

// struct keeps information about teams
typedef struct _TeamData {
    char* id;
    char* name;
    TeamKit kit;
    TeamKit alternate_kit;
    int is_custom;
    int num_players;
    PlayerData* players;
} TeamData;

// The clubs on this machine: the shipped catalog with the player's edits. Matchup, Season setup and the
// Clubs editor list it, and only the Clubs editor changes it. A match plays from a view of it, or from a
// season's own snapshot, never from a catalog swapped in and out.
typedef struct {
    TeamData* teams;
    int count;
} TeamCatalog;

#endif /* TEAM_DATA_H */
