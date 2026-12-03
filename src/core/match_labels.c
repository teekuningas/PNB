#include "match_labels.h"
#include <stdio.h>

const char* match_phase_name(MatchPhaseKind kind, Language lang)
{
    switch (kind) {
    case MATCH_PHASE_FIRST_PERIOD:
        return i18n_get_for(lang, STR_PHASE_FIRST_PERIOD);
    case MATCH_PHASE_SECOND_PERIOD:
        return i18n_get_for(lang, STR_PHASE_SECOND_PERIOD);
    case MATCH_PHASE_SUPER_INNING:
        return i18n_get_for(lang, STR_PHASE_SUPER_INNING);
    case MATCH_PHASE_HOMERUN_CONTEST:
        return i18n_get_for(lang, STR_PHASE_HOMERUN_CONTEST);
    }
    return "";
}

void format_team_label(const MatchTeams* teams, int slot, Language lang, char* out, size_t out_size)
{
    if (out == NULL || out_size == 0) return;
    const int side = (slot == 1) ? 1 : 0;
    const int team_id = (teams != NULL) ? teams->team_ids[side] : -1;

    if (teams == NULL || teams->team_data == NULL || team_id < 0 || team_id >= teams->num_teams ||
        teams->team_data[team_id].name == NULL) {
        snprintf(out, out_size, "%s", i18n_get_for(lang, side == 0 ? STR_TEAM_1 : STR_TEAM_2));
        return;
    }
    if (team_id == teams->team_ids[1 - side]) {
        snprintf(out, out_size, i18n_get_for(lang, STR_TEAM_MIRROR_FMT), teams->team_data[team_id].name, side + 1);
        return;
    }
    snprintf(out, out_size, "%s", teams->team_data[team_id].name);
}
