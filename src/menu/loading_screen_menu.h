#ifndef LOADING_SCREEN_MENU_H
#define LOADING_SCREEN_MENU_H

#include "i18n.h"
#include "resource_manager.h"
#include "render.h"

// Draw the initial loading screen before main menu startup.
void draw_loading_screen(ResourceManager* rm, const ScreenGeometry* screen, Language lang);

#endif // LOADING_SCREEN_MENU_H
