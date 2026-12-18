#ifndef FILL_PLAYER_DATA_H
#define FILL_PLAYER_DATA_H

#include <stdio.h>
#include "team_data.h"
#include "tiny_xml.h"

// Load and validate 1..MAX_LOADED_TEAMS clubs with two kits from a single XML file.
int fill_player_data(TeamCatalog* cat, const char* filename);

// Load the editor's saved catalog if present and valid. Otherwise load shipped `base_filename`,
// then apply user overrides/additions from `user_teams_dir`:
//   - `<user_teams_dir>/teams.xml`: replaces the default list (or merges if `<teams mode="merge">` with
//     optional `<remove id="..." />` elements).
//   - `<user_teams_dir>/*.xml`: drop-in club files (`<team>` or `<teams>`) merged on top by club id.
// Always falls back safely to `base_filename` if user files are invalid or remove every club.
int fill_player_data_with_user_dir(TeamCatalog* cat, const char* base_filename, const char* user_teams_dir);
int team_catalog_editor_path(char* path, size_t size, const char* user_teams_dir);

int clean_player_data(TeamCatalog* cat);

// Single-club lifetime & XML serialization helpers (shared by Clubs Editor and Season snapshots).
void team_data_free_single(TeamData* team);
int team_data_clone(const TeamData* src, TeamData* dst);
int team_data_parse_xml_node(const XmlNode* team_node, int is_custom, TeamData* out_team);
int team_data_write_xml(FILE* fp, const TeamData* team, int indent_spaces);
int save_teams_to_xml(const TeamData* teams, int num_teams, const char* filename);

// Dynamic catalog mutation helpers for the in-game Clubs Editor.
int team_catalog_add_clone(TeamCatalog* cat, int source_index);
int team_catalog_remove_at(TeamCatalog* cat, int index);
int team_catalog_set_club_name(TeamData* team, const char* name);
int team_catalog_set_player_name(PlayerData* player, const char* name);
// Reload the shipped clubs and imports without the editor's saved catalog.
int team_catalog_restore_imports(TeamCatalog* cat, const char* base_filename, const char* user_teams_dir);

#endif /* FILL_PLAYER_DATA_H */
