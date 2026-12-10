#ifndef FILL_PLAYER_DATA_H
#define FILL_PLAYER_DATA_H

#include <stdio.h>
#include "session.h"
#include "tiny_xml.h"

// Load and validate 1..MAX_LOADED_TEAMS clubs (with optional <kit> colors) from a single XML file.
int fill_player_data(StateInfo* stateInfo, const char* filename);

// Load shipped `base_filename`, then apply user overrides/additions from `user_teams_dir` (if present):
//   - `<user_teams_dir>/teams.xml`: replaces the default list (or merges if `<teams mode="merge">` with
//     optional `<remove id="..." />` elements).
//   - `<user_teams_dir>/*.xml`: drop-in club files (`<team>` or `<teams>`) merged on top by club id.
// Always falls back safely to `base_filename` if user files are invalid or remove every club.
int fill_player_data_with_user_dir(StateInfo* stateInfo, const char* base_filename, const char* user_teams_dir);

int clean_player_data(StateInfo* stateInfo);

// Single-club lifetime & XML serialization helpers (shared by Clubs Editor and Season snapshots).
void team_data_free_single(TeamData* team);
int team_data_clone(const TeamData* src, TeamData* dst);
int team_data_parse_xml_node(const XmlNode* team_node, int fallback_index, int is_custom, TeamData* out_team);
int team_data_write_xml(FILE* fp, const TeamData* team, int indent_spaces);
int save_teams_to_xml(const TeamData* teams, int num_teams, const char* filename);

// Dynamic catalog mutation helpers for the in-game Clubs Editor.
int team_catalog_add_clone(StateInfo* stateInfo, int source_index);
int team_catalog_remove_at(StateInfo* stateInfo, int index);
int team_catalog_set_club_name(TeamData* team, const char* name);
int team_catalog_set_player_name(PlayerData* player, const char* name);
int team_catalog_reset_defaults(StateInfo* stateInfo, const char* base_filename, const char* user_teams_dir);

#endif /* FILL_PLAYER_DATA_H */
