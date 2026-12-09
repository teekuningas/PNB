#ifndef FILL_PLAYER_DATA_H
#define FILL_PLAYER_DATA_H

#include "session.h"

// Load and validate 1..MAX_LOADED_TEAMS clubs (with optional <kit> colors) from a single XML file.
int fill_player_data(StateInfo* stateInfo, const char* filename);

// Load shipped `base_filename`, then apply user overrides/additions from `user_teams_dir` (if present):
//   - `<user_teams_dir>/teams.xml`: replaces the default list (or merges if `<teams mode="merge">` with
//     optional `<remove id="..." />` elements).
//   - `<user_teams_dir>/*.xml`: drop-in club files (`<team>` or `<teams>`) merged on top by club id.
// Always falls back safely to `base_filename` if user files are invalid or remove every club.
int fill_player_data_with_user_dir(StateInfo* stateInfo, const char* base_filename, const char* user_teams_dir);

int clean_player_data(StateInfo* stateInfo);

#endif /* FILL_PLAYER_DATA_H */
