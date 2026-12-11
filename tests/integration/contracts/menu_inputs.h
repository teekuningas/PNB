#ifndef MENU_INPUTS_H
#define MENU_INPUTS_H

// One tick of menu input, as the menu contracts press it: a key released on a pad, a click or a tap at a point,
// and the shipped clubs as the machine's catalog.

#include <string.h>
#include "fill_player_data.h"
#include "input_router.h"
#include "key_states.h"
#include "menu_helpers.h"
#include "pointer_state.h"
#include "session.h"
#include "ui_layout.h"

static inline KeyStates release_key(int pad, int key)
{
    KeyStates ks;
    memset(&ks, 0, sizeof(ks));
    ks.released[pad][key] = 1;
    return ks;
}

static inline PointerState make_click(float x, float y, PointerKind kind)
{
    PointerState p;
    memset(&p, 0, sizeof(p));
    p.active = 1;
    p.kind = kind;
    p.x = x;
    p.y = y;
    p.start_x = x;
    p.start_y = y;
    p.clicked = 1;
    p.released = 1;
    return p;
}

static inline PointerState click_on(UiRect r, PointerKind kind)
{
    return make_click(r.x + r.w * 0.5f, r.y + r.h * 0.5f, kind);
}

// One physical device's key, released this tick; every other edge cleared.
static inline void router_release_src(InputRouter* r, InputSource src, int key)
{
    memset(r->released, 0, sizeof(r->released));
    r->released[src][key] = 1;
}

// Loads the shipped clubs as this machine's catalog and plays from it, as the Front menu does; the fixture's
// synthetic clubs come back afterwards.
static inline void swap_to_real_catalog(StateInfo* st, TeamData** out_orig_td, int* out_orig_nt)
{
    *out_orig_td = st->catalog.teams;
    *out_orig_nt = st->catalog.count;
    st->catalog = (TeamCatalog){NULL, 0};
    fill_player_data(&st->catalog, "data/teams.xml");
    match_rosters_from_catalog(st);
}

static inline void restore_synth_catalog(StateInfo* st, TeamData* orig_td, int orig_nt)
{
    clean_player_data(&st->catalog);
    st->catalog = (TeamCatalog){orig_td, orig_nt};
    match_rosters_from_catalog(st);
}

#endif /* MENU_INPUTS_H */
