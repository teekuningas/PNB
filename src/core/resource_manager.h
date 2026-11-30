#ifndef RESOURCE_MANAGER_H
#define RESOURCE_MANAGER_H

#include "render.h"

#define MAX_RESOURCES 1024

typedef struct ResourceManager ResourceManager;

ResourceManager* resource_manager_init(void);
void resource_manager_shutdown(ResourceManager* rm);

// Eager-loads all menu resources.
int resource_manager_load_all_menu_assets(ResourceManager* rm);

// Eager-loads all game resources.
int resource_manager_load_all_game_assets(ResourceManager* rm);

// Look up already-loaded GPU handles by asset path.
RenderTexture resource_manager_get_texture(ResourceManager* rm, const char* path);
RenderMesh resource_manager_get_model(ResourceManager* rm, const char* path);

#endif /* RESOURCE_MANAGER_H */
