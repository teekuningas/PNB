#ifndef SEASON_MENU_H
#define SEASON_MENU_H

#include "key_states.h"
#include "menu_types.h"
#include "pointer_state.h"
#include "render.h"
#include "resource_manager.h"
#include "season.h"
#include "team_data.h"

typedef struct {
    int team1;
    int team2;
    TeamControlMode team1_control;
    TeamControlMode team2_control;
    int innings;
    SeasonScheduledSlot slot; // which fixture this is, so its result is recorded where it belongs
} SeasonMatchLaunch;

void init_season_menu(SeasonMenuState* state, const TeamCatalog* catalog);
void open_season_hub(SeasonMenuState* state, const Season* season);
void open_season_podium(SeasonMenuState* state);

MenuStage update_season_menu(
    SeasonMenuState* state, Season** season, const TeamCatalog* catalog, const KeyStates* keyStates,
    const PointerState* pointer, SeasonMatchLaunch* out_launch, unsigned int* rng_seed
);

void draw_season_menu(
    const SeasonMenuState* state, const Season* season, const TeamData* catalog, int catalog_count,
    const PointerState* pointer, const RenderState* rs, ResourceManager* rm
);

#endif /* SEASON_MENU_H */
