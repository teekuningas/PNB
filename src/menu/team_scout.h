#ifndef TEAM_SCOUT_H
#define TEAM_SCOUT_H

// What a club brings to a match: its speed and power, its fastest player and its strongest. Two lines across where the
// room is wide, four beneath each other where it is not.

#include "i18n.h"
#include "team_data.h"
#include "ui_layout.h"

float team_scout_height(float w);
void draw_team_scout(UiRect r, const TeamData* team, const UiMetrics* metrics, Language lang);

#endif /* TEAM_SCOUT_H */
