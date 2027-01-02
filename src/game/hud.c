#include "hud.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "action_invocations.h" // swing_widget_view — the batter's bar is a client widget, never engine state
#include "ball_catch.h"
#include "base_control.h"
#include "field.h"
#include "font.h"
#include "game_record.h"
#include "kit_atlas.h"
#include "match_labels.h"
#include "render.h"
#include "rules_pure/player_utils.h"
#include "rules_pure/rules_situation.h"
#include "text_layout.h"
#include "ui_draw.h"

#define EVENT_TIMER_THRESHOLD 75
#define HINT_DURATION_TICKS 95
#define HINT_COOLDOWN_TICKS 100

static void hud_push_verdict(HudState* hud, GameEventType event)
{
    if (event == EVENT_NONE) return;
    // A fresh pitch verdict (strike/ball) replaces any older play verdicts so it stands cleanly alone.
    if (event == EVENT_STRIKE || event == EVENT_BALL) {
        hud->verdict_count = 0;
    }
    for (int i = 0; i < hud->verdict_count; i++) {
        if (hud->verdict_stack[i].event == event) {
            for (int j = i; j > 0; j--) {
                hud->verdict_stack[j] = hud->verdict_stack[j - 1];
            }
            hud->verdict_stack[0] = (HudVerdictEntry){.event = event, .timer = 0};
            return;
        }
    }
    const int keep = (hud->verdict_count < HUD_VERDICT_SLOTS) ? hud->verdict_count : (HUD_VERDICT_SLOTS - 1);
    for (int i = keep; i > 0; i--) {
        hud->verdict_stack[i] = hud->verdict_stack[i - 1];
    }
    hud->verdict_stack[0] = (HudVerdictEntry){.event = event, .timer = 0};
    hud->verdict_count = keep + 1;
}

static void hud_sync_info_event(HudState* hud)
{
    if (hud->verdict_count > 0) {
        hud->info_event = hud->verdict_stack[0].event;
        hud->info_event_timer = hud->verdict_stack[0].timer;
    } else {
        hud->info_event = EVENT_NONE;
        hud->info_event_timer = -1;
    }
}

// The screen's side of one tick that ran. Verdict clocks count TICKS — game time — so messages stay up
// while paused rather than running out underneath the pause. Every simultaneous verdict reached in
// `verdicts` is pushed onto the stack so e.g. haava + palo or laiton + palo never overwrite each other.
void hud_after_tick(HudState* hud, const RefereeVerdicts* verdicts, GameEventType* announcement)
{
    // Sync from legacy single-field init in tests that zero-init HudState without hud_init().
    if (hud->verdict_count == 0 && hud->info_event != EVENT_NONE && hud->info_event_timer >= 0) {
        hud->verdict_stack[0] = (HudVerdictEntry){.event = hud->info_event, .timer = hud->info_event_timer};
        hud->verdict_count = 1;
    }

    int kept = 0;
    for (int i = 0; i < hud->verdict_count; i++) {
        hud->verdict_stack[i].timer += 1;
        if (hud->verdict_stack[i].timer <= (int)EVENT_TIMER_THRESHOLD) {
            hud->verdict_stack[kept++] = hud->verdict_stack[i];
        }
    }
    hud->verdict_count = kept;

    if (verdicts != NULL) {
        // Push lower-priority play rulings before higher-priority end rulings so the newest/headline
        // verdict sits at slot 0 (newest first) while simultaneous rulings stay visible beneath it.
        if (verdicts->strike) hud_push_verdict(hud, EVENT_STRIKE);
        if (verdicts->ball) hud_push_verdict(hud, EVENT_BALL);
        if (verdicts->delay_warning) hud_push_verdict(hud, EVENT_DELAY_WARNING);
        if (verdicts->illegal_hit) hud_push_verdict(hud, EVENT_OUT_OF_BOUNDS);
        if (verdicts->wound) hud_push_verdict(hud, EVENT_WOUNDED);
        if (verdicts->burn) hud_push_verdict(hud, EVENT_OUT);
        if (verdicts->two_runs_scored) {
            hud_push_verdict(hud, EVENT_TWO_RUNS_SCORED);
        } else if (verdicts->run_scored && !verdicts->decisive_run) {
            hud_push_verdict(hud, EVENT_RUN_SCORED);
        }
        if (verdicts->decisive_run) {
            hud_push_verdict(hud, EVENT_DECISIVE_RUN);
        }
        if (verdicts->next_pair && !verdicts->half_inning_over && !verdicts->run_scored && !verdicts->two_runs_scored) {
            hud_push_verdict(hud, EVENT_NEXT_PAIR);
        }
        if (verdicts->match_over && !verdicts->decisive_run && !verdicts->run_scored && !verdicts->two_runs_scored) {
            hud_push_verdict(hud, EVENT_MATCH_ENDING);
        } else if (verdicts->half_inning_over && !verdicts->decisive_run && !verdicts->run_scored &&
                   !verdicts->two_runs_scored) {
            hud_push_verdict(hud, EVENT_INNING_ENDING);
        }
        if (announcement != NULL) *announcement = EVENT_NONE;
    } else if (announcement != NULL && *announcement != EVENT_NONE) {
        hud_push_verdict(hud, *announcement);
        *announcement = EVENT_NONE;
    }

    hud_sync_info_event(hud);
}

static StringId pitch_hint_string_for_rule(RuleId rule)
{
    switch (rule) {
    case RULE_PITCH_NEEDS_PITCH_RIGHTS:
        return STR_HINT_PITCH_RIGHTS;
    case RULE_PITCHER_OFF_THE_PLATE:
        return STR_HINT_PITCHER_OFF_PLATE;
    case RULE_PITCH_NOT_DURING_FREE_WALK_OFFER:
        return STR_HINT_WAIT_FREE_WALK;
    case RULE_PITCH_NEEDS_A_READY_BATTER:
        return STR_HINT_WAIT_BATTER;
    default:
        return STR_COUNT;
    }
}

StringId hud_hint_string_for_rule(RuleId rule)
{
    const StringId pitch_hint = pitch_hint_string_for_rule(rule);
    if (pitch_hint != STR_COUNT) return pitch_hint;

    switch (rule) {
    case RULE_BASE_RUN_BATTER_NEEDS_FIRST_PITCH:
        return STR_HINT_BATTER_FIRST_PITCH;
    case RULE_THROW_TARGET_TOO_CLOSE:
        return STR_HINT_THROW_TOO_CLOSE;
    default:
        return STR_COUNT;
    }
}

void hud_cancel_pitch_hint(HudState* hud)
{
    if (pitch_hint_string_for_rule(hud->hint_rule) == STR_COUNT) return;
    hud->hint_rule = RULE_NONE;
    hud->hint_timer = -1;
    hud->last_hint_rule = RULE_NONE;
    hud->hint_cooldown = 0;
}

static void hud_offer_hint_rule(HudState* hud, RuleId rule)
{
    if (hud_hint_string_for_rule(rule) == STR_COUNT) return;
    if (rule == hud->last_hint_rule && hud->hint_cooldown > 0) return;
    hud->hint_rule = rule;
    hud->hint_timer = 0;
    hud->last_hint_rule = rule;
    hud->hint_cooldown = HINT_COOLDOWN_TICKS;
}

void hud_ingest_refusals(
    HudState* hud, const TickRefusals* refusals, RuleId pitch_denied_rule, const Scoreboard* scoreboard
)
{
    if (!hud) return;
    if (hud->hint_cooldown > 0) {
        hud->hint_cooldown--;
    }
    if (hud->hint_timer != -1) {
        hud->hint_timer++;
        if (hud->hint_timer > HINT_DURATION_TICKS) {
            hud->hint_timer = -1;
            hud->hint_rule = RULE_NONE;
        }
    }

    if (pitch_denied_rule != RULE_NONE) {
        hud_offer_hint_rule(hud, pitch_denied_rule);
    }

    if (!refusals || !scoreboard) return;
    const int bat_idx = get_batting_team_index(scoreboard);
    const int catch_idx = (bat_idx + 1) % 2;
    const int bat_human = !team_is_ai(scoreboard->teams[bat_idx].control);
    const int catch_human = !team_is_ai(scoreboard->teams[catch_idx].control);

    for (int i = 0; i < refusals->count; i++) {
        const TickRefusal r = refusals->items[i];
        if ((r.side == REFUSAL_SIDE_BATTING && bat_human) || (r.side == REFUSAL_SIDE_CATCHING && catch_human)) {
            hud_offer_hint_rule(hud, r.rule);
        }
    }
}

static int should_show_pitch_rights_cue(const SceneView* scene)
{
    const Scoreboard* sb = &scene->rules->scoreboard;
    const int catchingTeam = (get_batting_team_index(sb) + 1) % 2;
    if (team_is_ai(sb->teams[catchingTeam].control)) return 0;
    if (scene->rules->half_inning.pitch_rights != PITCH_RIGHTS_NEED_FIELD_BASE) return 0;
    if (scene->match->offers.batter_seat != 0) return 0;
    if (scene->rules->referee.foul_state != FOUL_STATE_NONE ||
        scene->rules->referee.end_of_inning_state != END_INNING_STATE_NONE) {
        return 0;
    }
    return ball_is_home(scene->match, scene->field);
}

// A regular batter's number is his place in the batting order; 0 if the player is not among the regulars.
static int batting_order_number(const TeamInfo* team, int player_index)
{
    for (int place = 0; place < PLAYERS_IN_TEAM; place++) {
        if (team->batter_order[place] == player_index) return place + 1;
    }
    return 0;
}

HudFigures hud_figures(const SceneView* scene)
{
    const Scoreboard* scoreboard = &scene->rules->scoreboard;
    const HalfInningState* half_inning = &scene->rules->half_inning;
    const int batting_team_index = get_batting_team_index(scoreboard);
    const TeamInfo* batting_team = &scoreboard->teams[batting_team_index];

    HudFigures f;
    f.phase = match_phase_of(scoreboard->period, scoreboard->inning, scoreboard->half_innings_in_period);
    const int contest = (f.phase.kind == MATCH_PHASE_HOMERUN_CONTEST);
    f.outs = contest ? -1 : half_inning->outs;
    f.balls = half_inning->balls;
    f.strikes = half_inning->strikes;
    f.runs[0] = game_record_current_runs(&scene->rules->record, scoreboard, 0);
    f.runs[1] = game_record_current_runs(&scene->rules->record, scoreboard, 1);
    f.pair_count = contest ? scoreboard->pair_count : 0;
    f.pair_number = 0;
    f.batter_index = -1;
    f.batter_is_joker = 0;
    f.batter_number = 0;

    if (contest) {
        // The pair being played, or — from the moment the referee calls it — the next one. The batter
        // panel names that same pair, so the two can never disagree.
        const int pair_index = scene->rules->homerun_contest.pair_index;
        if (pair_index >= 0 && pair_index < scoreboard->pair_count) {
            f.pair_number = pair_index + 1;
            f.batter_index = batting_team->batter_runner_indices[0][pair_index];
            f.batter_number = f.pair_number;
        } else {
            f.pair_number = scoreboard->pair_count; // the last pair has been called; hold on it
        }
        return f;
    }

    // Who the panel is about: the candidate the human is looking at while a decision is open, and
    // otherwise the turn's batter: whoever is at the plate, or has left it but holds home still and may be called back.
    // Once he is a runner for good (§18) nobody does, until the next is seated.
    if (scene->match->offers.batter_seat == 1) {
        int candidates[BATTER_CANDIDATE_MAX];
        int count = list_batter_candidates(scene->match, scoreboard, half_inning, candidates);
        int cursor = scene->input->batter_widget.highlight;
        if (count > 0) f.batter_index = candidates[(cursor >= 0 && cursor < count) ? cursor : 0];
    } else {
        int batter = get_active_batter_index(scene->match);
        if (batter < 0) batter = get_base_controller(scene->match, &scene->rules->referee, BASE_HOME);
        f.batter_index = (batter >= 0) ? player_slot(batter) : -1;
    }
    if (f.batter_index >= 0) {
        const int pid = team_player_id(batting_team_index, f.batter_index);
        f.batter_is_joker = (scene->match->players[pid].batting.joker != JOKER_REGULAR);
        f.batter_number = f.batter_is_joker ? 0 : batting_order_number(batting_team, f.batter_index);
    }
    return f;
}

const char* hud_info_event_text(GameEventType event, Language lang)
{
    switch (event) {
    case EVENT_OUT:
        return i18n_get(lang, STR_HUD_OUT);
    case EVENT_WOUNDED:
        return i18n_get(lang, STR_HUD_WOUNDED);
    case EVENT_RUN_SCORED:
        return i18n_get(lang, STR_HUD_RUN);
    case EVENT_OUT_OF_BOUNDS:
        return i18n_get(lang, STR_HUD_FOUL);
    case EVENT_STRIKE:
        return i18n_get(lang, STR_HUD_STRIKE);
    case EVENT_BALL:
        return i18n_get(lang, STR_HUD_BALL);
    case EVENT_DELAY_WARNING:
        return i18n_get(lang, STR_HUD_DELAY_WARNING);
    case EVENT_INNING_ENDING:
        return i18n_get(lang, STR_HUD_INNING_ENDING);
    case EVENT_NEXT_PAIR:
        return i18n_get(lang, STR_HUD_NEXT_PAIR);
    case EVENT_TWO_RUNS_SCORED:
        return i18n_get(lang, STR_HUD_TWO_RUNS);
    case EVENT_DECISIVE_RUN:
        return i18n_get(lang, STR_HUD_DECISIVE_RUN);
    case EVENT_MATCH_ENDING:
        return i18n_get(lang, STR_HUD_MATCH_ENDING);
    case EVENT_NONE:
    default:
        return "";
    }
}

static void draw_hud_text_fit_rgba(
    const char* text, float x, float y, float max_width, UiTextSize size, float r, float g, float b, float a
)
{
    if (!text || text[0] == '\0') return;
    unsigned int len = (unsigned int)strlen(text);
    const UiTextSize fitted = ui_text_fitted(
        size, font_atlas_fit_size(get_font_atlas(), text, len, max_width, size.units, ui_text_least(size, 16.0f))
    );
    float draw_y = y + (size.units - fitted.units) * 0.5f;
    print_text_2d_ellipsized_rgba(text, len, x, draw_y, max_width, fitted, r, g, b, a);
}

static void draw_hud_text_center_rgba(
    const char* text, float center_x, float y, float max_width, UiTextSize size, float r, float g, float b, float a
)
{
    if (!text || text[0] == '\0') return;
    unsigned int len = (unsigned int)strlen(text);
    const UiTextSize fitted = ui_text_fitted(
        size, font_atlas_fit_size(get_font_atlas(), text, len, max_width, size.units, ui_text_least(size, 16.0f))
    );
    const float w = get_text_width_2d(text, len, fitted);
    const float shown_w = w < max_width ? w : max_width;
    const float draw_y = y + (size.units - fitted.units) * 0.5f;
    print_text_2d_ellipsized_rgba(text, len, center_x - shown_w * 0.5f, draw_y, max_width, fitted, r, g, b, a);
}

static void format_hud_batter_labels(
    const SceneView* scene, const HudFigures* figures, char* name_out, size_t name_size, int* out_speed, int* out_power
)
{
    name_out[0] = '\0';
    if (out_speed) *out_speed = 0;
    if (out_power) *out_power = 0;
    const int index = figures->batter_index;
    if (index < 0) return;

    const int batting_team_index = get_batting_team_index(&scene->rules->scoreboard);
    const char* batter_name =
        scene->teams[scene->rules->scoreboard.teams[batting_team_index].value - 1].players[index].name;
    if (figures->batter_is_joker && figures->phase.kind != MATCH_PHASE_HOMERUN_CONTEST) {
        snprintf(name_out, name_size, "%s %s", i18n_get(scene->language, STR_JOKER_SHORT), batter_name);
    } else if (figures->batter_number > 0) {
        snprintf(name_out, name_size, "%d. %s", figures->batter_number, batter_name);
    } else {
        snprintf(name_out, name_size, "%s", batter_name);
    }

    const int pid = team_player_id(batting_team_index, index);
    if (out_speed) *out_speed = scene->match->players[pid].attributes.speed;
    if (out_power) *out_power = scene->match->players[pid].attributes.power;
}

float hud_measure_score_team_need(
    const Scoreboard* scoreboard, const TeamData* teams, int num_teams, Language lang, const UiMetrics* metrics
)
{
    if (!scoreboard || !metrics) return 0.0f;
    MatchTeams mt = {
        .team_data = teams,
        .num_teams = (num_teams > 0) ? num_teams : 16,
        .team_ids = {scoreboard->teams[0].value - 1, scoreboard->teams[1].value - 1},
    };
    const int has_kits = (teams != NULL && num_teams > 0);
    const UiTextSize name_sz = ui_text_size(metrics, UI_TEXT_LABEL, HUD_TEAM_NAME_SIZE);
    const FontAtlas* atlas = get_font_atlas();

    float widest = 0.0f;
    for (int t = 0; t < 2; t++) {
        char label[64];
        format_team_label(&mt, t, lang, label, sizeof(label));
        const unsigned int len = (unsigned int)strlen(label);
        const float name_w =
            (atlas != NULL) ? get_text_width_2d(label, len, name_sz) : ((float)len * 0.62f * name_sz.units);
        const float kit_w = has_kits ? 16.0f : 0.0f;
        const float badge_w = team_is_ai(scoreboard->teams[t].control) ? 0.0f : 33.0f;
        const float cell_w = 10.0f + kit_w + badge_w + name_w + 8.0f + 34.0f + 4.0f;
        if (cell_w > widest) widest = cell_w;
    }
    return widest;
}

typedef struct {
    float fill[3];
    float bg[3];
    float ring[3];
} PipColors;

static void draw_diamond_pips(float first_cx, float cy, float step, float r, int filled, const PipColors* c)
{
    for (int i = 0; i < 3; i++) {
        const float cx = first_cx + (float)i * step;
        if (i < filled) {
            ui_draw_diamond_2d(cx, cy, r + 1.5f, 0.98f, 0.96f, 0.84f, 0.94f);
            ui_draw_diamond_2d(cx, cy, r, c->fill[0], c->fill[1], c->fill[2], 0.98f);
        } else {
            ui_draw_diamond_2d(cx, cy, r, c->ring[0], c->ring[1], c->ring[2], 0.68f);
            ui_draw_diamond_2d(cx, cy, r - 2.0f, c->bg[0], c->bg[1], c->bg[2], 0.92f);
        }
    }
}

static void draw_round_pips(float first_cx, float cy, float step, float r, int filled, const PipColors* c)
{
    for (int i = 0; i < 3; i++) {
        const float cx = first_cx + (float)i * step;
        if (i < filled) {
            ui_draw_ring_2d(cx, cy, 0.0f, r + 1.3f, 0.98f, 0.96f, 0.84f, 0.94f);
            ui_draw_ring_2d(cx, cy, 0.0f, r, c->fill[0], c->fill[1], c->fill[2], 0.98f);
        } else {
            ui_draw_ring_2d(cx, cy, r - 1.8f, r, c->ring[0], c->ring[1], c->ring[2], 0.72f);
        }
    }
}

static void draw_score_team_cell(
    UiRect cell, const MatchTeams* mt, const Scoreboard* sb, const TeamKit* kits, int has_kits, int team_idx,
    int is_batting, int runs_value, Language lang, const UiMetrics* m
)
{
    if (is_batting) {
        // Consistent batting-side marker in both 2-row and 3-row modes: crisp left lime bar + soft lime wash.
        render_draw_rect_2d(cell.x + 2.0f, cell.y + 3.0f, 3.0f, cell.h - 6.0f, 0.72f, 0.93f, 0.32f, 0.96f);
        render_draw_rect_2d(cell.x + 5.0f, cell.y + 2.0f, cell.w - 7.0f, cell.h - 4.0f, 0.72f, 0.93f, 0.32f, 0.11f);
    }

    char label[64];
    char runs[16];
    format_team_label(mt, team_idx, lang, label, sizeof(label));
    snprintf(runs, sizeof(runs), "%d", runs_value);

    const UiTextSize name_sz = ui_text_size(m, UI_TEXT_LABEL, HUD_TEAM_NAME_SIZE);
    const float run_w = 34.0f;
    float nx = cell.x + 11.0f;
    if (has_kits) {
        ui_draw_kit_swatch((UiRect){nx, cell.y + 0.5f * (cell.h - 20.0f), 11.0f, 20.0f}, &kits[team_idx]);
        nx += 16.0f;
    }
    const TeamControlMode ctrl = sb->teams[team_idx].control;
    if (!team_is_ai(ctrl)) {
        ui_draw_player_badge(
            (UiRect){nx, cell.y + 0.5f * (cell.h - 19.0f), 28.0f, 19.0f}, ctrl, ui_text_size(m, UI_TEXT_CAPTION, 14.0f),
            lang
        );
        nx += 33.0f;
    }
    draw_hud_text_fit_rgba(
        label, nx, cell.y + 0.5f * (cell.h - name_sz.units), (cell.x + cell.w - run_w - 6.0f) - nx, name_sz, 0.95f,
        0.98f, 0.88f, is_batting ? 1.0f : 0.74f
    );
    draw_hud_text_center_rgba(
        runs, cell.x + cell.w - 0.5f * run_w - 2.0f, cell.y + 0.5f * (cell.h - name_sz.units), run_w, name_sz, 0.96f,
        0.99f, 0.86f, 1.0f
    );
}

static void
draw_scorebug(const SceneView* scene, const HudFigures* figures, UiRect card, int stacked, const UiMetrics* m)
{
    const Scoreboard* sb = &scene->rules->scoreboard;
    const int bat_idx = get_batting_team_index(sb);
    const Language lang = scene->language;
    MatchTeams mt = {
        .team_data = scene->teams,
        .num_teams = (scene->num_teams > 0) ? scene->num_teams : 16,
        .team_ids = {sb->teams[0].value - 1, sb->teams[1].value - 1},
    };
    TeamKit kits[2];
    const int has_kits = (scene->teams != NULL && scene->num_teams > 0);
    if (has_kits) kit_resolve_matchup(scene->teams, scene->num_teams, mt.team_ids[0], mt.team_ids[1], kits);

    // Unified evening-forest glass base (outer rim drawn last so interior washes never bleed over it).
    render_draw_rect_2d(card.x, card.y, card.w, card.h, 0.07f, 0.10f, 0.05f, 0.76f);

    const float meta_h = (card.h <= 66.0f || (stacked && card.h <= 94.0f)) ? 26.0f : 34.0f;
    const float teams_h = card.h - meta_h;
    if (stacked) {
        const float row_h = teams_h * 0.5f;
        for (int t = 0; t < 2; t++) {
            const UiRect row = {card.x, card.y + (float)t * row_h, card.w, row_h};
            if (t == 1) {
                render_draw_rect_2d(card.x + 8.0f, row.y, card.w - 16.0f, 1.0f, 0.94f, 0.98f, 0.84f, 0.18f);
            }
            draw_score_team_cell(row, &mt, sb, kits, has_kits, t, t == bat_idx, figures->runs[t], lang, m);
        }
    } else {
        const float half_w = card.w * 0.5f;
        for (int t = 0; t < 2; t++) {
            const UiRect cell = {card.x + (float)t * half_w, card.y, half_w, teams_h};
            draw_score_team_cell(cell, &mt, sb, kits, has_kits, t, t == bat_idx, figures->runs[t], lang, m);
        }
        render_draw_rect_2d(card.x + half_w, card.y + 7.0f, 1.0f, teams_h - 14.0f, 0.94f, 0.98f, 0.84f, 0.22f);
    }

    // Bottom meta strip: subtle dark glass shelf + uniform inner hairline; Phase · P ○○○ · L ◇◇◇ · V 0.
    const UiRect meta = {card.x, card.y + teams_h, card.w, meta_h};
    render_draw_rect_2d(meta.x + 1.5f, meta.y, meta.w - 3.0f, meta.h - 1.5f, 0.02f, 0.04f, 0.01f, 0.22f);
    render_draw_rect_2d(meta.x + 8.0f, meta.y, meta.w - 16.0f, 1.0f, 0.94f, 0.98f, 0.84f, 0.20f);

    char phase_short[24];
    if (figures->phase.kind == MATCH_PHASE_HOMERUN_CONTEST) {
        snprintf(phase_short, sizeof(phase_short), "%d/%d", figures->pair_number, figures->pair_count);
    } else if (figures->phase.kind == MATCH_PHASE_SUPER_INNING) {
        snprintf(phase_short, sizeof(phase_short), "S%d", figures->phase.inning);
    } else {
        const int per = (figures->phase.kind == MATCH_PHASE_SECOND_PERIOD) ? 2 : 1;
        if (lang == LANG_EN) {
            snprintf(phase_short, sizeof(phase_short), "P%d·I%d", per, figures->phase.inning);
        } else {
            snprintf(phase_short, sizeof(phase_short), "J%d·V%d", per, figures->phase.inning);
        }
    }

    const UiTextSize meta_sz = ui_text_size(m, UI_TEXT_CAPTION, 16.0f);
    const float my = meta.y + 0.5f * meta.h;
    float mx = meta.x + 12.0f;
    const float pw =
        (figures->phase.kind == MATCH_PHASE_FIRST_PERIOD || figures->phase.kind == MATCH_PHASE_SECOND_PERIOD) ? 76.0f
                                                                                                              : 40.0f;
    draw_hud_text_fit_rgba(phase_short, mx, my - 0.5f * meta_sz.units, pw, meta_sz, 0.94f, 0.99f, 0.80f, 0.96f);
    mx += pw + 8.0f;

    if (figures->outs >= 0) {
        const char* o_tag = (lang == LANG_EN) ? "O" : "P";
        static const PipColors out_pips = {.fill = {0.90f, 0.26f, 0.16f}, .ring = {0.80f, 0.58f, 0.52f}};
        draw_hud_text_fit_rgba(o_tag, mx, my - 0.5f * meta_sz.units, 18.0f, meta_sz, 0.94f, 0.72f, 0.64f, 0.92f);
        draw_round_pips(mx + 22.0f, my, 15.5f, 5.2f, figures->outs, &out_pips);
        mx += 78.0f;
    }

    const char* s_tag = (lang == LANG_EN) ? "S" : "L";
    static const PipColors strike_pips = {
        .fill = {0.96f, 0.76f, 0.18f}, .bg = {0.06f, 0.09f, 0.04f}, .ring = {0.72f, 0.82f, 0.52f}
    };
    draw_hud_text_fit_rgba(s_tag, mx, my - 0.5f * meta_sz.units, 18.0f, meta_sz, 0.96f, 0.92f, 0.62f, 0.92f);
    draw_diamond_pips(mx + 22.0f, my, 15.5f, 5.2f, figures->strikes, &strike_pips);

    char bb[16];
    snprintf(bb, sizeof(bb), "%c %d", (lang == LANG_EN) ? 'B' : 'V', figures->balls);
    const UiRect bp = {meta.x + meta.w - 54.0f, my - 11.0f, 44.0f, 22.0f};
    if (figures->balls > 0) {
        render_draw_rect_2d(bp.x, bp.y, bp.w, bp.h, 0.98f, 0.78f, 0.22f, 0.94f);
        draw_hud_text_center_rgba(
            bb, bp.x + 0.5f * bp.w, my - 0.5f * meta_sz.units, bp.w - 4.0f, meta_sz, 0.06f, 0.10f, 0.04f, 1.0f
        );
    } else {
        draw_hud_text_center_rgba(
            bb, bp.x + 0.5f * bp.w, my - 0.5f * meta_sz.units, bp.w - 4.0f, meta_sz, 0.94f, 0.98f, 0.86f, 0.66f
        );
    }

    ui_draw_border_2d(card, 1.6f, 0.72f, 0.93f, 0.32f, 0.56f);
}

static void
draw_glass_button(UiRect r, const char* label, int primary, int on_gold, const UiMetrics* m, const PointerState* ptr)
{
    ui_audit_control(r, label);
    const UiButtonResult st = ui_button_interact(r, ptr, 1);
    const float lift = st.pressed ? -0.06f : (st.hovered ? 0.08f : 0.0f);
    if (on_gold) {
        if (primary) {
            render_draw_rect_2d(r.x, r.y, r.w, r.h, 0.11f + lift, 0.17f + lift, 0.08f + lift, 0.92f);
            ui_draw_border_2d(r, 1.5f, 0.06f, 0.10f, 0.04f, 0.88f);
        } else if (st.pressed) {
            // Same forest-dark press inversion as UI_BTN_SUBTLE across menus.
            render_draw_rect_2d(r.x, r.y, r.w, r.h, 0.11f, 0.16f, 0.08f, 0.92f);
            ui_draw_border_2d(r, 1.5f, 0.06f, 0.09f, 0.04f, 0.96f);
        } else {
            render_draw_rect_2d(r.x, r.y, r.w, r.h, 0.98f, 0.96f, 0.82f, st.hovered ? 0.84f : 0.68f);
            ui_draw_border_2d(r, 1.5f, 0.08f, 0.13f, 0.05f, st.hovered ? 0.82f : 0.68f);
        }
    } else {
        render_draw_rect_2d(r.x, r.y, r.w, r.h, 0.07f + lift, 0.10f + lift, 0.05f + lift, 0.76f);
        ui_draw_border_2d(r, 1.6f, 0.72f, 0.93f, 0.32f, 0.56f);
    }
    const UiTextSize sz = ui_text_size(m, UI_TEXT_LABEL, 21.0f);
    const int dark_ink = on_gold && !primary && !st.pressed;
    draw_hud_text_center_rgba(
        label, r.x + 0.5f * r.w, r.y + 0.5f * (r.h - sz.units), r.w - 16.0f, sz, dark_ink ? 0.05f : 0.96f,
        dark_ink ? 0.08f : 0.99f, dark_ink ? 0.03f : 0.88f, 1.0f
    );
}

// Unified Decision Card (Choose Batter & Free Walk): warm translucent sunlit-gold glass directly beneath the scorebug
// on both desktop and mobile. On touch, the deck carries the answers; on desktop, the two glass buttons sit inside it.
static void draw_decision_card(
    const SceneView* scene, const HudFigures* figures, const HudSpace* space, const HudLayout* at, const UiMetrics* m,
    const PointerState* pointer
)
{
    const Language lang = scene->language;
    const int is_en = (lang == LANG_EN);
    const int on_deck = hud_deck_carries_choice(space);
    const UiRect card = on_deck ? at->banner_line : at->banner;

    render_draw_rect_2d(card.x, card.y, card.w, card.h, 1.0f, 0.91f, 0.48f, 0.84f);
    ui_draw_border_2d(card, 2.0f, 0.10f, 0.16f, 0.06f, 0.82f);

    const float top_h = 52.0f;
    const float cy = card.y + 0.5f * top_h;
    StringId words[2] = {STR_HUD_OFFER_SELECT, STR_HUD_OFFER_NEXT};
    if (scene->match->offers.free_walk == 1) {
        words[0] = STR_HUD_OFFER_TAKE;
        words[1] = STR_HUD_OFFER_DECLINE;
        const UiTextSize ttl = ui_text_size(m, UI_TEXT_HEADING, 24.0f);
        draw_hud_text_center_rgba(
            i18n_get(lang, STR_HUD_FREE_WALK_PROMPT), card.x + 0.5f * card.w, cy - 0.5f * ttl.units, card.w - 24.0f,
            ttl, 0.05f, 0.08f, 0.03f, 1.0f
        );
    } else {
        char name[64];
        char sb[8];
        char pb[8];
        int speed = 0;
        int power = 0;
        format_hud_batter_labels(scene, figures, name, sizeof(name), &speed, &power);
        snprintf(sb, sizeof(sb), "%c%d", is_en ? 'S' : 'N', speed);
        snprintf(pb, sizeof(pb), "%c%d", is_en ? 'P' : 'V', power);

        const UiTextSize nm = ui_text_size(m, UI_TEXT_LABEL, 22.0f);
        const UiTextSize st = ui_text_size(m, UI_TEXT_CAPTION, 16.0f);
        const float bars_total = (card.w >= 410.0f) ? 216.0f : 112.0f;
        draw_hud_text_fit_rgba(
            name, card.x + 12.0f, cy - 0.5f * nm.units, card.w - bars_total - 24.0f, nm, 0.05f, 0.08f, 0.03f, 1.0f
        );
        if (card.w >= 410.0f) {
            const float bx = card.x + card.w - bars_total - 8.0f;
            draw_hud_text_fit_rgba(sb, bx, cy - 0.5f * st.units, 36.0f, st, 0.06f, 0.26f, 0.12f, 0.98f);
            ui_draw_rating_bar(bx + 38.0f, cy - 5.0f, 60.0f, 10.0f, (float)speed, 5.0f, 0);
            const float px = bx + 110.0f;
            draw_hud_text_fit_rgba(pb, px, cy - 0.5f * st.units, 36.0f, st, 0.48f, 0.12f, 0.07f, 0.98f);
            ui_draw_rating_bar(px + 38.0f, cy - 5.0f, 60.0f, 10.0f, (float)power, 5.0f, 1);
        } else {
            render_draw_rect_2d(card.x + card.w - 98.0f, cy - 11.0f, 40.0f, 22.0f, 0.12f, 0.44f, 0.20f, 0.90f);
            draw_hud_text_center_rgba(
                sb, card.x + card.w - 78.0f, cy - 0.5f * st.units, 36.0f, st, 0.95f, 0.99f, 0.90f, 1.0f
            );
            render_draw_rect_2d(card.x + card.w - 50.0f, cy - 11.0f, 40.0f, 22.0f, 0.68f, 0.20f, 0.12f, 0.90f);
            draw_hud_text_center_rgba(
                pb, card.x + card.w - 30.0f, cy - 0.5f * st.units, 36.0f, st, 0.98f, 0.95f, 0.90f, 1.0f
            );
        }
    }

    if (!on_deck) {
        for (int i = 0; i < 2; i++) {
            draw_glass_button(hud_choice_button(space, at, i), i18n_get(lang, words[i]), i == 0, 1, m, pointer);
        }
    }
}

// Quiet evening-glass batter strip: exact same width as the scorebug, steady from the batter's taking the plate until
// he is a runner for good, through every pitch, hit and throw between.
static void draw_batter_strip(const SceneView* scene, const HudFigures* figures, UiRect card, const UiMetrics* m)
{
    char name[64];
    char sb[8];
    char pb[8];
    int speed = 0;
    int power = 0;
    format_hud_batter_labels(scene, figures, name, sizeof(name), &speed, &power);
    const int is_en = (scene->language == LANG_EN);
    snprintf(sb, sizeof(sb), "%c%d", is_en ? 'S' : 'N', speed);
    snprintf(pb, sizeof(pb), "%c%d", is_en ? 'P' : 'V', power);

    render_draw_rect_2d(card.x, card.y, card.w, card.h, 0.07f, 0.10f, 0.05f, 0.74f);
    ui_draw_border_2d(card, 1.6f, 0.72f, 0.93f, 0.32f, 0.56f);
    const UiTextSize nm = ui_text_size(m, UI_TEXT_CAPTION, 19.0f);
    const UiTextSize st = ui_text_size(m, UI_TEXT_CAPTION, 16.0f);
    draw_hud_text_fit_rgba(
        name, card.x + 12.0f, card.y + 0.5f * (card.h - nm.units), card.w - 120.0f, nm, 0.94f, 0.98f, 0.88f, 0.96f
    );
    const float cy = card.y + 0.5f * card.h;
    render_draw_rect_2d(card.x + card.w - 98.0f, cy - 11.0f, 40.0f, 22.0f, 0.12f, 0.44f, 0.20f, 0.88f);
    draw_hud_text_center_rgba(sb, card.x + card.w - 78.0f, cy - 0.5f * st.units, 36.0f, st, 0.95f, 0.99f, 0.90f, 1.0f);
    render_draw_rect_2d(card.x + card.w - 50.0f, cy - 11.0f, 40.0f, 22.0f, 0.68f, 0.20f, 0.12f, 0.88f);
    draw_hud_text_center_rgba(pb, card.x + card.w - 30.0f, cy - 0.5f * st.units, 36.0f, st, 0.98f, 0.95f, 0.90f, 1.0f);
}

UiTextSize hud_word_size(const UiMetrics* metrics)
{
    return ui_text_size(metrics, UI_TEXT_TITLE, 30.0f);
}

float hud_word_room(UiRect pill)
{
    return (pill.w < HUD_WORD_W ? pill.w : HUD_WORD_W) - 28.0f;
}

static UiRect word_pill(UiRect room, float w, float h)
{
    if (w > room.w) w = room.w;
    if (h > room.h) h = room.h;
    return (UiRect){room.x + 0.5f * (room.w - w), room.y + 0.5f * (room.h - h), w, h};
}

// One word at a time, in matching translucent evening glass: drop-catch cue, then referee call, then refusal/pitch
// rights hint. Sits in the sky beside the scorebug when room allows, or in its band beneath the cards there.
static void
draw_word(const SceneView* scene, const HudState* hud, const HudLayout* at, int choice_open, const UiMetrics* m)
{
    const Scoreboard* sb = &scene->rules->scoreboard;
    const int catch_idx = (get_batting_team_index(sb) + 1) % 2;
    const Language lang = scene->language;
    const UiRect room = choice_open ? at->word_beside : at->word;
    const int stacked = (room.y > at->score.y);

    if (!team_is_ai(sb->teams[catch_idx].control) &&
        ((scene->match->ball.holder != -1 && scene->rules->referee.wounding_evaluation_active == 1) ||
         (scene->input && scene->input->leave_ball_armed && ball_may_be_left(scene->match)))) {
        const StringId prompt = (scene->match->ball.holder != -1) ? STR_HINT_DROP_KOPPI : STR_HINT_LEAVE_BALL;
        const UiRect pill = stacked ? room : word_pill(room, 460.0f, 54.0f);
        render_draw_rect_2d(pill.x, pill.y, pill.w, pill.h, 0.10f, 0.13f, 0.05f, 0.80f);
        render_draw_rect_2d(pill.x, pill.y, pill.w, 3.0f, 0.98f, 0.84f, 0.34f, 0.96f);
        ui_draw_border_2d(pill, 1.8f, 0.98f, 0.84f, 0.34f, 0.78f);
        const UiTextSize sz = ui_text_size(m, UI_TEXT_HEADING, 26.0f);
        draw_hud_text_center_rgba(
            i18n_get(lang, prompt), pill.x + 0.5f * pill.w, pill.y + 0.5f * (pill.h - sz.units), pill.w - 28.0f, sz,
            0.99f, 0.94f, 0.68f, 1.0f
        );
        return;
    }

    const int shown_count = (hud->verdict_count > 0)
                                ? hud->verdict_count
                                : ((hud->info_event != EVENT_NONE && hud->info_event_timer != -1) ? 1 : 0);
    if (shown_count > 0) {
        const float pill_h = (shown_count > 1) ? 44.0f : 56.0f;
        const float pill_gap = 4.0f;
        const UiTextSize sz = (shown_count > 1) ? ui_text_size(m, UI_TEXT_HEADING, 24.0f) : hud_word_size(m);
        int drawn = 0;
        for (int i = 0; i < shown_count; i++) {
            const GameEventType ev = (hud->verdict_count > 0) ? hud->verdict_stack[i].event : hud->info_event;
            const char* text = hud_info_event_text(ev, lang);
            if (text[0] == '\0') continue;
            UiRect pill = stacked ? (UiRect){room.x, room.y + (float)drawn * (pill_h + pill_gap), room.w, pill_h}
                                  : word_pill(room, HUD_WORD_W, pill_h);
            if (!stacked) pill.y = room.y + (float)drawn * (pill_h + pill_gap);
            float br = 0.72f, bg = 0.93f, bb = 0.32f;
            if (ev == EVENT_OUT || ev == EVENT_OUT_OF_BOUNDS || ev == EVENT_WOUNDED || ev == EVENT_DELAY_WARNING) {
                br = 0.94f;
                bg = 0.44f;
                bb = 0.32f;
            } else if (ev == EVENT_RUN_SCORED || ev == EVENT_TWO_RUNS_SCORED || ev == EVENT_DECISIVE_RUN ||
                       ev == EVENT_MATCH_ENDING) {
                br = 0.98f;
                bg = 0.84f;
                bb = 0.32f;
            }
            render_draw_rect_2d(pill.x, pill.y, pill.w, pill.h, 0.07f, 0.10f, 0.05f, 0.76f);
            ui_draw_border_2d(pill, 1.8f, br, bg, bb, 0.74f);
            draw_hud_text_center_rgba(
                text, pill.x + 0.5f * pill.w, pill.y + 0.5f * (pill.h - sz.units), hud_word_room(pill), sz, 0.96f,
                0.99f, 0.86f, 1.0f
            );
            drawn++;
        }
        if (drawn > 0) return;
    }

    StringId hint = STR_COUNT;
    if (hud->hint_timer != -1) {
        hint = hud_hint_string_for_rule(hud->hint_rule);
    } else if (should_show_pitch_rights_cue(scene)) {
        hint = STR_HINT_PITCH_RIGHTS;
    }
    if (hint != STR_COUNT) {
        const UiRect pill = stacked ? room : word_pill(room, HUD_WORD_W, 52.0f);
        render_draw_rect_2d(pill.x, pill.y, pill.w, pill.h, 0.07f, 0.10f, 0.05f, 0.76f);
        ui_draw_border_2d(pill, 1.6f, 0.72f, 0.93f, 0.32f, 0.62f);
        const UiTextSize sz = ui_text_size(m, UI_TEXT_HEADING, 22.0f);
        draw_hud_text_center_rgba(
            i18n_get(lang, hint), pill.x + 0.5f * pill.w, pill.y + 0.5f * (pill.h - sz.units), pill.w - 24.0f, sz,
            0.95f, 0.98f, 0.86f, 1.0f
        );
    }
}

// High-contrast player-colored meter needle so P1 (Cobalt Blue) and P2 (Amber-Gold) markers stay
// unmistakable against every part of the procedural bar (evening track, emerald zone, gold core, clay-red).
static void draw_meter_needle_colored(
    TeamControlMode control, float x, float y, float w, float h, float border, float overhang, int is_moving
)
{
    float c[4];
    ui_player_identity_rgba(control, c);
    const float ink_x = x - border;
    const float ink_w = w + border * 2.0f;
    if (is_moving) {
        const float rim = (border >= 4.0f) ? 2.5f : 1.5f;
        const float rim_overhang = overhang * 0.5f;
        render_draw_rect_2d(ink_x, y - overhang, ink_w, h + overhang * 2.0f, 0.06f, 0.09f, 0.04f, 0.96f);
        render_draw_rect_2d(
            x - rim, y - rim_overhang, w + rim * 2.0f, h + rim_overhang * 2.0f, 1.0f, 1.0f, 1.0f, 0.98f
        );
    } else {
        const float pin_border = (border >= 4.0f) ? 3.5f : 2.0f;
        render_draw_rect_2d(x - pin_border, y - 1.0f, w + pin_border * 2.0f, h + 2.0f, 0.06f, 0.09f, 0.04f, 0.94f);
    }
    render_draw_rect_2d(x, y, w, h, c[0], c[1], c[2], 1.0f);
}

static float clamp01(float v)
{
    return (v < 0.0f) ? 0.0f : (v > 1.0f ? 1.0f : v);
}

static void draw_meter_bar_face(UiRect bar, const MeterView* view)
{
    const float frame = 2.0f;
    render_draw_rect_2d(
        bar.x - frame, bar.y - frame, bar.w + 2.0f * frame, bar.h + 2.0f * frame, 0.06f, 0.09f, 0.04f, 0.94f
    );

    if (view->face == METER_FACE_IDLE) {
        render_draw_rect_2d(bar.x, bar.y, bar.w, bar.h, 0.09f, 0.13f, 0.07f, 0.90f);
        render_draw_rect_2d(bar.x, bar.y, bar.w, 2.5f, 0.03f, 0.05f, 0.02f, 0.48f);
        render_draw_rect_2d(bar.x, bar.y + bar.h - 1.5f, bar.w, 1.5f, 0.72f, 0.93f, 0.32f, 0.14f);
        return;
    }

    if (view->face == METER_FACE_POWER) {
        // Smooth calm emerald -> warm ochre -> clay crimson gradient, with no misleading sweet-spot stripe.
        enum { STEPS = 24 };
        for (int i = 0; i < STEPS; i++) {
            const float x0 = bar.x + bar.w * (float)i / (float)STEPS;
            const float x1 = bar.x + bar.w * (float)(i + 1) / (float)STEPS;
            const float t = ((float)i + 0.5f) / (float)STEPS;
            float r, g, b;
            if (t < 0.5f) {
                const float u = t * 2.0f;
                r = 0.24f + (0.80f - 0.24f) * u;
                g = 0.58f + (0.65f - 0.58f) * u;
                b = 0.27f + (0.22f - 0.27f) * u;
            } else {
                const float u = (t - 0.5f) * 2.0f;
                r = 0.80f + (0.76f - 0.80f) * u;
                g = 0.65f + (0.24f - 0.65f) * u;
                b = 0.22f + (0.17f - 0.22f) * u;
            }
            render_draw_rect_2d(x0, bar.y, x1 - x0, bar.h, r, g, b, 0.94f);
        }
        if (view->mark > 0.0f && view->mark < 1.0f) {
            const float mx = bar.x + view->mark * bar.w;
            render_draw_rect_2d(mx - 1.0f, bar.y, 2.0f, bar.h, 0.06f, 0.09f, 0.04f, 0.52f);
        }
    } else {
        // METER_FACE_TARGET: muted clay-red outside the zone, truthful meadow-emerald inside, sunlit center line.
        render_draw_rect_2d(bar.x, bar.y, bar.w, bar.h, 0.52f, 0.18f, 0.14f, 0.92f);
        const float lo = clamp01(view->target_center - view->target_half);
        const float hi = clamp01(view->target_center + view->target_half);
        if (hi > lo) {
            const float zx = bar.x + lo * bar.w;
            const float zw = (hi - lo) * bar.w;
            render_draw_rect_2d(zx, bar.y, zw, bar.h, 0.23f, 0.58f, 0.25f, 0.96f);
            const float core_lo = clamp01(view->target_center - 0.28f * view->target_half);
            const float core_hi = clamp01(view->target_center + 0.28f * view->target_half);
            render_draw_rect_2d(
                bar.x + core_lo * bar.w, bar.y, (core_hi - core_lo) * bar.w, bar.h, 0.62f, 0.78f, 0.26f, 0.55f
            );
            render_draw_rect_2d(zx - 0.75f, bar.y, 1.5f, bar.h, 0.06f, 0.09f, 0.04f, 0.72f);
            render_draw_rect_2d(zx + zw - 0.75f, bar.y, 1.5f, bar.h, 0.06f, 0.09f, 0.04f, 0.72f);
        }
        const float cx = bar.x + clamp01(view->target_center) * bar.w;
        render_draw_rect_2d(cx - 1.25f, bar.y, 2.5f, bar.h, 0.99f, 0.97f, 0.84f, 0.96f);
    }

    // Subtle top sheen and bottom grounding shade across active bars.
    render_draw_rect_2d(bar.x, bar.y, bar.w, bar.h * 0.24f, 1.0f, 1.0f, 0.94f, 0.12f);
    render_draw_rect_2d(bar.x, bar.y + bar.h * 0.74f, bar.w, bar.h * 0.26f, 0.04f, 0.06f, 0.02f, 0.20f);
}

static void draw_meter_ribbon(
    const SceneView* scene, const HudState* hud, double alpha, UiRect card, TeamControlMode control, int is_batting,
    const UiMetrics* m
)
{
    render_draw_rect_2d(card.x, card.y, card.w, card.h, 0.07f, 0.10f, 0.05f, 0.74f);
    ui_draw_border_2d(card, 1.6f, 0.72f, 0.93f, 0.32f, 0.56f);

    const float pad_x = 10.0f;
    const float badge_w = 34.0f;
    const float badge_h = 22.0f;
    const UiRect badge = {card.x + pad_x, card.y + 0.5f * (card.h - badge_h), badge_w, badge_h};
    ui_draw_player_badge(badge, control, ui_text_size(m, UI_TEXT_CAPTION, 15.0f), scene->language);

    const MeterView view =
        is_batting ? swing_widget_view(&scene->input->swing_widget) : catching_widget_view(scene->input);
    const char* role_lbl = NULL;
    const int role_live = (view.face != METER_FACE_IDLE);
    if (is_batting) {
        role_lbl = i18n_get(scene->language, STR_HUD_METER_SWING);
    } else if (scene->input->pitch_widget.meter.mode != WIDGET_IDLE) {
        role_lbl = i18n_get(scene->language, STR_HUD_METER_PITCH);
    } else if (scene->input->throw_widget.meter.mode != WIDGET_IDLE || scene->input->throw_widget.power_committed) {
        role_lbl = i18n_get(scene->language, STR_HUD_METER_THROW);
    } else if (fielding_primary_pitches(scene->match, &scene->rules->referee)) {
        role_lbl = i18n_get(scene->language, STR_HUD_METER_PITCH);
    } else {
        role_lbl = i18n_get(scene->language, STR_HUD_METER_THROW);
    }

    const float lbl_w = 68.0f;
    const UiTextSize lbl_sz = ui_text_size(m, UI_TEXT_CAPTION, 18.0f);
    if (role_lbl) {
        draw_hud_text_fit_rgba(
            role_lbl, badge.x + badge.w + 8.0f, card.y + 0.5f * (card.h - lbl_sz.units), lbl_w - 4.0f, lbl_sz, 0.94f,
            0.98f, 0.86f, role_live ? 0.98f : 0.62f
        );
    }

    const float meter_x = badge.x + badge.w + lbl_w + 10.0f;
    StringId formation_tag = STR_COUNT;
    if (!is_batting) {
        switch (scene->match->fielding_posts.formation) {
        case FORMATION_EDGES:
            formation_tag = STR_HUD_FORMATION_EDGES;
            break;
        case FORMATION_SHIFT_LEFT:
            formation_tag = STR_HUD_FORMATION_LEFT;
            break;
        case FORMATION_SHIFT_RIGHT:
            formation_tag = STR_HUD_FORMATION_RIGHT;
            break;
        case FORMATION_SHIFT_SHORT:
            formation_tag = STR_HUD_FORMATION_SHORT;
            break;
        case FORMATION_SHIFT_DEEP:
            formation_tag = STR_HUD_FORMATION_DEEP;
            break;
        default:
            break;
        }
    }
    float right_edge = card.x + card.w - pad_x;
    const float tag_w = 84.0f;
    const float tag_gap = 8.0f;
    if (formation_tag != STR_COUNT && (right_edge - meter_x) >= 160.0f + tag_w + tag_gap) {
        const float tag_h = card.h - 12.0f;
        const UiRect tag = {right_edge - tag_w, card.y + 0.5f * (card.h - tag_h), tag_w, tag_h};
        render_draw_rect_2d(tag.x, tag.y, tag.w, tag.h, 0.14f, 0.12f, 0.04f, 0.88f);
        ui_draw_border_2d(tag, 1.4f, 0.96f, 0.78f, 0.28f, 0.84f);
        const UiTextSize tag_sz = ui_text_size(m, UI_TEXT_CAPTION, 17.0f);
        draw_hud_text_center_rgba(
            i18n_get(scene->language, formation_tag), tag.x + 0.5f * tag.w, tag.y + 0.5f * (tag.h - tag_sz.units),
            tag.w - 10.0f, tag_sz, 0.99f, 0.92f, 0.62f, 1.0f
        );
        right_edge = tag.x - tag_gap;
    }
    const float meter_w = right_edge - meter_x;
    if (meter_w < 60.0f) return;
    const float meter_h = card.h - 14.0f;
    const float meter_y = card.y + 0.5f * (card.h - meter_h);
    const float marker_w = 8.0f;
    draw_meter_bar_face((UiRect){meter_x, meter_y, meter_w, meter_h}, &view);

    const float travel = meter_w - marker_w;
    if (view.power_committed) {
        draw_meter_needle_colored(control, meter_x + view.power * travel, meter_y, marker_w, meter_h, 2.5f, 5.0f, 0);
    }
    const float curr = is_batting ? hud->curr_swing_meter : hud->curr_catching_meter;
    const float prev_raw = is_batting ? hud->prev_swing_meter : hud->prev_catching_meter;
    if (view.cursor_live && curr >= 0.0f) {
        const float prev = (prev_raw < 0.0f) ? curr : prev_raw;
        const float pos = (float)(alpha * curr + (1.0 - alpha) * prev);
        draw_meter_needle_colored(control, meter_x + pos * travel, meter_y, marker_w, meter_h, 2.5f, 5.0f, 1);
    }
}

static void draw_meters(const SceneView* scene, const HudState* hud, double alpha, UiRect zone, const UiMetrics* m)
{
    if (scene->match->return_play.kind != RETURN_NONE) return;
    const Scoreboard* sb = &scene->rules->scoreboard;
    const int bat_idx = get_batting_team_index(sb);
    const int catch_idx = (bat_idx + 1) % 2;
    // Choosing the next batter hides the batting side's swing bar, never the catching side's throw/pitch bar.
    const int hide_bat = (scene->match->offers.batter_seat == 1);
    const int p1_bat = !hide_bat && (sb->teams[bat_idx].control == CONTROL_PLAYER_1);
    const int p1_catch = (sb->teams[catch_idx].control == CONTROL_PLAYER_1);
    const int p2_bat = !hide_bat && (sb->teams[bat_idx].control == CONTROL_PLAYER_2);
    const int p2_catch = (sb->teams[catch_idx].control == CONTROL_PLAYER_2);
    const int has_p1 = p1_bat || p1_catch;
    const int has_p2 = p2_bat || p2_catch;
    if (!has_p1 && !has_p2) return;

    if (has_p1 != has_p2) {
        const float h = 38.0f;
        const UiRect card = {zone.x, zone.y + zone.h - h, zone.w, h};
        draw_meter_ribbon(
            scene, hud, alpha, card, has_p1 ? CONTROL_PLAYER_1 : CONTROL_PLAYER_2, has_p1 ? p1_bat : p2_bat, m
        );
        return;
    }

    // Two humans: stack two full-width horizontal ribbons vertically so both always have wide timing travel.
    const float gap = 6.0f;
    const float h = (zone.h - gap) * 0.5f;
    const UiRect top = {zone.x, zone.y, zone.w, h};
    const UiRect bot = {zone.x, zone.y + h + gap, zone.w, h};
    draw_meter_ribbon(scene, hud, alpha, top, CONTROL_PLAYER_1, p1_bat, m);
    draw_meter_ribbon(scene, hud, alpha, bot, CONTROL_PLAYER_2, p2_bat, m);
}

static void draw_base_card(const SceneView* scene, double alpha, UiRect area, const UiMetrics* m)
{
    render_draw_rect_2d(area.x, area.y, area.w, area.h, 0.07f, 0.10f, 0.05f, 0.74f);
    ui_draw_border_2d(area, 1.6f, 0.72f, 0.93f, 0.32f, 0.56f);

    const float cx = area.x + area.w * 0.5f;
    const float cy = area.y + area.h * 0.5f;
    const float scale = area.h / 96.0f;
    const float node_x = 36.0f * (area.w / 152.0f);
    const float node_y = 18.0f * scale;
    const float size = 0.86f * scale;
    const float ink[3] = {0.93f, 0.97f, 0.86f};

    // Base node coordinates indexed by BaseID (0=Home/Down, 1=First/Left, 2=Second/Right, 3=Third/Up).
    const float bx[4] = {cx, area.x + node_x, area.x + area.w - node_x, cx};
    const float by[4] = {area.y + area.h - node_y, cy + area.h * 0.05f, cy - area.h * 0.05f, area.y + node_y};

    // Authentic pesäpallo running path: K -> 1 -> 2 -> 3 -> K.
    const float line_w = 3.4f * size;
    ui_draw_line_2d(bx[0], by[0], bx[1], by[1], line_w, ink[0], ink[1], ink[2], 0.68f);
    ui_draw_line_2d(bx[1], by[1], bx[2], by[2], line_w, ink[0], ink[1], ink[2], 0.68f);
    ui_draw_line_2d(bx[2], by[2], bx[3], by[3], line_w, ink[0], ink[1], ink[2], 0.68f);
    ui_draw_line_2d(bx[3], by[3], bx[0], by[0], line_w, ink[0], ink[1], ink[2], 0.45f);

    const Scoreboard* sb = &scene->rules->scoreboard;
    const int bat_idx = get_batting_team_index(sb);
    const TeamControlMode bat_ctrl = sb->teams[bat_idx].control;
    const bool live_markers = scene->match->return_play.kind != RETURN_SIDE_CHANGE;

    const float pad_r = 10.5f * size;
    const UiTextSize lbl_text = ui_text_size(m, UI_TEXT_LABEL, 18.0f * size);
    const float lbl_sz = lbl_text.units;
    const float lbl_off = pad_r + 14.0f * size;
    const float lbl_w = 28.0f * size;
    const char* base_lbls[4] = {i18n_get(scene->language, STR_HUD_HOME_SHORT), "1", "2", "3"};

    for (int b = 0; b < 4; b++) {
        ui_draw_diamond_2d(bx[b], by[b], pad_r + 2.0f, 0.08f, 0.13f, 0.05f, 0.92f);
        ui_draw_diamond_2d(bx[b], by[b], pad_r, 0.96f, 0.99f, 0.88f, 0.98f);
    }

    const float label_x[4] = {bx[0] + lbl_off, bx[1] - lbl_off, bx[2] + lbl_off, bx[3] + lbl_off};
    const float label_y[4] = {by[0], by[1], by[2], by[3]};
    for (int b = 0; b < 4; b++) {
        draw_hud_text_center_rgba(
            base_lbls[b], label_x[b], label_y[b] - lbl_sz * 0.5f, lbl_w, lbl_text, ink[0], ink[1], ink[2], 0.88f
        );
    }

    if (!live_markers) return;

    float runner_col[4];
    ui_player_identity_rgba(bat_ctrl, runner_col);
    const float dot_r = 7.8f * size;

    const int bat_begin = team_player_begin(scene->match->batting_team);
    const int bat_end = team_player_end(scene->match->batting_team);
    const float a = clamp01((float)alpha);
    for (int i = bat_begin; i < bat_end; i++) {
        BaseID bid = scene->match->players[i].batting.presence.base_id;
        if (bid == BASE_NONE || bid == BASE_HOME_SCORED) continue;

        const PlayerBody* body = &scene->match->players[i].body;
        const float px = body->previous_location.x + (body->location.x - body->previous_location.x) * a;
        const float pz = body->previous_location.z + (body->location.z - body->previous_location.z) * a;

        float phase = 0.0f;
        int from_b = 0;
        int to_b = 1;
        if (bid == BASE_HOME) {
            if (pz - HOME_LINE_Z <= 0.0f) {
                float distance = scene->field->first_base_run.z - HOME_LINE_Z;
                if (fabsf(distance) > 1e-4f) {
                    phase = clamp01((pz - HOME_LINE_Z) / distance);
                }
            }
            from_b = 0;
            to_b = 1;
        } else if (bid == BASE_FIRST) {
            float distance = scene->field->second_base_run.x - scene->field->first_base_run.x;
            if (fabsf(distance) > 1e-4f) {
                phase = clamp01((px - scene->field->first_base_run.x) / distance);
            }
            from_b = 1;
            to_b = 2;
        } else if (bid == BASE_SECOND) {
            float distance = scene->field->third_base_run.x - scene->field->second_base_run.x;
            if (fabsf(distance) > 1e-4f) {
                phase = clamp01((px - scene->field->second_base_run.x) / distance);
            }
            from_b = 2;
            to_b = 3;
        } else if (bid == BASE_THIRD) {
            float distance = HOME_LINE_Z - scene->field->third_base_run.z;
            if (fabsf(distance) > 1e-4f) {
                phase = clamp01((pz - scene->field->third_base_run.z) / distance);
            }
            from_b = 3;
            to_b = 0;
        } else {
            from_b = 0;
            to_b = 0;
            phase = 0.0f;
        }

        float rx = bx[from_b] + (bx[to_b] - bx[from_b]) * phase;
        float ry = by[from_b] + (by[to_b] - by[from_b]) * phase;
        const bool armed = !team_is_ai(bat_ctrl) && bid >= BASE_HOME && bid < BASE_COUNT &&
                           scene->match->runner_commitments.armed[bid] == 1 &&
                           get_base_controller(scene->match, &scene->rules->referee, bid) == i;
        if (armed) {
            // Bold the runner dot itself (at his physical location) when armed to leave on the next cue;
            // leading distance on 1st/2nd is already shown neutrally by the runner dot's position alone.
            ui_draw_diamond_2d(rx, ry, dot_r + 6.0f * size, 0.05f, 0.08f, 0.03f, 0.98f);
            ui_draw_diamond_2d(rx, ry, dot_r + 4.0f * size, 0.98f, 0.76f, 0.14f, 0.98f);
            ui_draw_diamond_2d(rx, ry, dot_r + 1.8f * size, 1.0f, 1.0f, 1.0f, 0.98f);
            ui_draw_diamond_2d(rx, ry, dot_r + 0.3f * size, runner_col[0], runner_col[1], runner_col[2], 1.0f);
        } else {
            ui_draw_diamond_2d(rx, ry, dot_r + 3.0f, 0.05f, 0.08f, 0.03f, 0.96f);
            ui_draw_diamond_2d(rx, ry, dot_r + 1.2f, 1.0f, 1.0f, 1.0f, 0.96f);
            ui_draw_diamond_2d(rx, ry, dot_r - 0.5f, runner_col[0], runner_col[1], runner_col[2], 1.0f);
        }
    }
}

static void draw_pad_direction_hints(const SceneView* scene, UiRect pad, const UiMetrics* m)
{
    const float cx = pad.x + 0.5f * pad.w;
    const float cy = pad.y + 0.5f * pad.h;
    const float off = 0.27f * pad.w;
    const UiTextSize sz = ui_text_size(m, UI_TEXT_CAPTION, 17.0f);
    const char* lbl[4] = {i18n_get(scene->language, STR_HUD_HOME_SHORT), "1", "2", "3"};
    const float lx[4] = {cx, cx - off, cx + off, cx};
    const float ly[4] = {cy + off, cy, cy, cy - off};
    for (int i = 0; i < 4; i++) {
        draw_hud_text_center_rgba(lbl[i], lx[i], ly[i] - 0.5f * sz.units, 26.0f, sz, 0.94f, 0.97f, 0.86f, 0.44f);
    }
}

void hud_init(HudState* hud)
{
    hud->prev_catching_meter = -1.0f;
    hud->curr_catching_meter = -1.0f;
    hud->catching_meter_face = METER_FACE_IDLE;
    hud->prev_swing_meter = -1.0f;
    hud->curr_swing_meter = -1.0f;
    hud->swing_meter_face = METER_FACE_IDLE;
    hud->info_event = EVENT_NONE;
    hud->info_event_timer = -1;
    memset(hud->verdict_stack, 0, sizeof(hud->verdict_stack));
    hud->verdict_count = 0;
    hud->hint_rule = RULE_NONE;
    hud->hint_timer = -1;
    hud->last_hint_rule = RULE_NONE;
    hud->hint_cooldown = 0;
    hud->pause_focus = 0;
}

static void sample_meter_cursor(float* prev, float* curr, MeterFaceKind* prev_face, const MeterView* view)
{
    if (view->cursor_live) {
        const int snap = (*curr < 0.0f) || (*prev_face != view->face);
        *prev = snap ? view->cursor : *curr;
        *curr = view->cursor;
    } else {
        *prev = -1.0f;
        *curr = -1.0f;
    }
    *prev_face = view->face;
}

void hud_sample_meters(HudState* hud, const ClientInputState* input)
{
    const MeterView catching = catching_widget_view(input);
    sample_meter_cursor(&hud->prev_catching_meter, &hud->curr_catching_meter, &hud->catching_meter_face, &catching);

    const MeterView swing = swing_widget_view(&input->swing_widget);
    sample_meter_cursor(&hud->prev_swing_meter, &hud->curr_swing_meter, &hud->swing_meter_face, &swing);
}

void draw_hud(
    const SceneView* scene, const HudState* hud, double alpha, const HudSpace* space, const PointerState* pointer
)
{
    const HudFigures figures = hud_figures(scene);
    const HudLayout at = hud_layout(space);
    const UiMetrics* m = &space->frame.metrics;
    const Scoreboard* sb = &scene->rules->scoreboard;

    draw_scorebug(scene, &figures, at.score, at.score_stacked, m);

    const int walk = scene->match->return_play.kind != RETURN_NONE;
    if (walk && !hud_deck_carries_skip(space) && !team_is_ai(hud_skip_control(sb))) {
        draw_glass_button(at.skip, i18n_get(scene->language, STR_HUD_SKIP_RETURN), 0, 0, m, pointer);
    }

    const int choice_open = !team_is_ai(sb->teams[get_batting_team_index(sb)].control) &&
                            (scene->match->offers.free_walk == 1 || scene->match->offers.batter_seat == 1);
    const int batter_shown = !choice_open && !walk && figures.batter_index >= 0;

    if (choice_open) {
        draw_decision_card(scene, &figures, space, &at, m, pointer);
    } else if (batter_shown) {
        draw_batter_strip(scene, &figures, at.batter, m);
    }

    draw_word(scene, hud, &at, choice_open, m);

    if (at.meters.h > 0.0f) draw_meters(scene, hud, alpha, at.meters, m);
    if (at.bases.h > 0.0f && !walk) draw_base_card(scene, alpha, at.bases, m);
    if (space->deck != NULL && space->deck->offer.shown[DECK_PAD]) {
        draw_pad_direction_hints(scene, space->deck->layout.control[DECK_PAD], m);
    }
}

void draw_pause_card(
    const UiFrame* ui, int focus, StringId way_out, const ScreenGeometry* screen, const PointerState* pointer,
    Language lang
)
{
    // Calm dim over the frozen field and HUD, then the frosted card, title and two ways out. The controls have their
    // own screen in the main menu.
    ui_draw_veil(screen, 0.50f);
    const UiRect card = hud_pause_card(ui);
    ui_draw_translucent_panel(card);
    const UiTextSize title = ui_text(&ui->metrics, UI_TEXT_TITLE);
    const UiCut top = ui_cut_top(ui_inset(card, 28.0f), title.units, 24.0f);
    ui_draw_words_fitted(
        i18n_get(lang, STR_PAUSE_TITLE), top.strip.x + 0.5f * top.strip.w, top.strip.y + 0.5f * top.strip.h,
        top.strip.w, title, 0.0f, 0.0f, 0.0f, 1.0f
    );
    const StringId items[2] = {STR_PAUSE_RESUME, way_out};
    for (int i = 0; i < 2; i++) {
        const int focused = (focus == 1) == i;
        ui_draw_button(
            hud_pause_item(ui, i), i18n_get(lang, items[i]), ui_text(&ui->metrics, UI_TEXT_BODY),
            focused ? UI_BTN_PRIMARY : UI_BTN_NORMAL, focused, 1, pointer
        );
    }
}

TeamControlMode hud_skip_control(const Scoreboard* scoreboard)
{
    for (int team = 0; team < 2; team++) {
        if (!team_is_ai(scoreboard->teams[team].control)) return scoreboard->teams[team].control;
    }
    return CONTROL_AI;
}
