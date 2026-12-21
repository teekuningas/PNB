#include "hud.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "action_invocations.h" // swing_widget_view — the batter's bar is a client widget, never engine state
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

#define EVENT_TIMER_THRESHOLD (1.5 * (1 / (UPDATE_INTERVAL * 1.0f / 1000)))
#define HINT_DURATION_TICKS 95
#define HINT_COOLDOWN_TICKS 100

typedef struct {
    RenderTexture ground;
    RenderTexture meter;
} HudAssets;

static HudAssets hud_assets;

void hud_load_assets(ResourceManager* rm)
{
    hud_assets.ground = resource_manager_get_texture(rm, "data/textures/empty_background.png");
    hud_assets.meter = resource_manager_get_texture(rm, "data/textures/meter.png");
}

// Put what the referee pronounced this tick on the info line, and consume it. Called once per tick, after
// it — never from the draw code, which runs at its own rate and used to clear the referee's copy.
static void hud_take_announcement(HudState* hud, GameEventType* announcement)
{
    if (*announcement == EVENT_NONE) return;
    hud->info_event = *announcement;
    hud->info_event_timer = 0;
    *announcement = EVENT_NONE;
}

// The screen's side of one tick that ran. The info line's clock counts TICKS — game time — so a message
// stays up while the game is paused rather than running out underneath the pause; it is advanced here,
// once per tick, and not in the draw code, which does not run in step with the tick. Then whatever the
// referee announced this tick goes up on the line, starting the clock at 0, and is consumed.
void hud_after_tick(HudState* hud, GameEventType* announcement)
{
    if (hud->info_event_timer != -1) {
        hud->info_event_timer += 1;
        if (hud->info_event_timer > (int)EVENT_TIMER_THRESHOLD) {
            hud->info_event_timer = -1;
        }
    }
    hud_take_announcement(hud, announcement);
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
    // otherwise the player actually at the plate.
    if (scene->match->offers.batter_seat == 1) {
        int candidates[BATTER_CANDIDATE_MAX];
        int count = list_batter_candidates(scene->match, scoreboard, half_inning, candidates);
        int cursor = scene->input->batter_widget.highlight;
        if (count > 0) f.batter_index = candidates[(cursor >= 0 && cursor < count) ? cursor : 0];
    } else {
        int active = get_active_batter_index(scene->match);
        f.batter_index = (active >= 0) ? player_slot(active) : -1;
    }
    if (f.batter_index >= 0) {
        const int pid = team_player_id(batting_team_index, f.batter_index);
        f.batter_is_joker = (scene->match->players[pid].batting.joker != JOKER_REGULAR);
        f.batter_number = f.batter_is_joker ? 0 : batting_order_number(batting_team, f.batter_index);
    }
    return f;
}

static const char* hud_info_event_text(GameEventType event, Language lang)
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
    float w = get_text_width_2d(text, len, fitted);
    float draw_y = y + (size.units - fitted.units) * 0.5f;
    print_text_2d_rgba(text, len, center_x - w * 0.5f, draw_y, fitted, r, g, b, a);
}

static void format_hud_phase(
    const HudFigures* figures, Language lang, char* caption, size_t caption_size, char* detail, size_t detail_size
)
{
    const MatchPhase phase = figures->phase;
    caption[0] = '\0';
    detail[0] = '\0';
    switch (phase.kind) {
    case MATCH_PHASE_FIRST_PERIOD:
    case MATCH_PHASE_SECOND_PERIOD:
    case MATCH_PHASE_SUPER_INNING:
        snprintf(caption, caption_size, "%s", match_phase_name(phase.kind, lang));
        snprintf(detail, detail_size, i18n_get(lang, STR_HUD_INNING_FMT), phase.inning);
        break;
    case MATCH_PHASE_HOMERUN_CONTEST:
        if (phase.contest_round > 1) {
            snprintf(caption, caption_size, i18n_get(lang, STR_PHASE_CONTEST_ROUND_FMT), phase.contest_round);
        } else {
            snprintf(caption, caption_size, "%s", match_phase_name(phase.kind, lang));
        }
        snprintf(detail, detail_size, i18n_get(lang, STR_HUD_PAIR_FMT), figures->pair_number, figures->pair_count);
        break;
    }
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

static void draw_score(const SceneView* scene, const HudFigures* figures, UiRect card, const UiMetrics* m)
{
    const Scoreboard* sb = &scene->rules->scoreboard;
    const int bat_idx = get_batting_team_index(sb);
    const Language lang = scene->language;

    const float header_h = 36.0f;
    const float row_h = (card.h - header_h) * 0.5f;

    // Soft broadcast drop shadow + nostalgic sunlit meadow-parchment body + crisp forest-ink border.
    render_draw_rect_2d(card.x + 5.0f, card.y + 5.0f, card.w, card.h, 0.04f, 0.07f, 0.02f, 0.24f);
    render_draw_rect_2d(card.x, card.y, card.w, card.h, 0.91f, 0.97f, 0.78f, 0.94f);

    // Deep forest-ink header bar with Phase/Inning and 3 tactile Out diamonds.
    render_draw_rect_2d(card.x, card.y, card.w, header_h, 0.11f, 0.17f, 0.08f, 0.97f);

    char phase_caption[64];
    char phase_detail[64];
    char header_text[140];
    format_hud_phase(figures, lang, phase_caption, sizeof(phase_caption), phase_detail, sizeof(phase_detail));
    snprintf(header_text, sizeof(header_text), "%s  ·  %s", phase_caption, phase_detail);

    const float outs_area_w = (figures->outs >= 0) ? 90.0f : 12.0f;
    const float hdr_font = 21.0f;
    draw_hud_text_fit_rgba(
        header_text, card.x + 14.0f, card.y + (header_h - hdr_font) * 0.5f, card.w - outs_area_w - 22.0f,
        ui_text_size(m, UI_TEXT_CAPTION, hdr_font), 0.94f, 0.99f, 0.80f, 1.0f
    );

    if (figures->outs >= 0) {
        const float pip_r = 8.5f;
        const float pip_step = 24.0f;
        const float pip_cy = card.y + header_h * 0.5f;
        const float first_cx = card.x + card.w - 68.0f;
        for (int o = 0; o < 3; o++) {
            float cx = first_cx + (float)o * pip_step;
            if (o < figures->outs) {
                ui_draw_diamond_2d(cx, pip_cy, pip_r + 2.0f, 0.98f, 0.96f, 0.84f, 0.96f);
                ui_draw_diamond_2d(cx, pip_cy, pip_r, 0.86f, 0.24f, 0.14f, 0.98f);
            } else {
                ui_draw_diamond_2d(cx, pip_cy, pip_r, 0.56f, 0.68f, 0.46f, 0.72f);
                ui_draw_diamond_2d(cx, pip_cy, pip_r - 2.2f, 0.11f, 0.17f, 0.08f, 0.96f);
            }
        }
    }

    // Two team rows: club names (mirror-safe), P1/P2 color identity badges, active-batting highlight, bold runs.
    MatchTeams mt = {
        .team_data = scene->teams,
        .num_teams = (scene->num_teams > 0) ? scene->num_teams : 16,
        .team_ids = {sb->teams[0].value - 1, sb->teams[1].value - 1},
    };
    const float team_font = 27.0f;
    const float score_col_w = 68.0f;
    const float badge_w = 40.0f;
    const float badge_h = 25.0f;
    const float badge_font = 18.0f;

    TeamKit active_kits[2];
    int has_kits = (scene->teams != NULL && scene->num_teams > 0);
    if (has_kits) {
        kit_resolve_matchup(scene->teams, scene->num_teams, mt.team_ids[0], mt.team_ids[1], active_kits);
    }

    for (int t = 0; t < 2; t++) {
        float ry = card.y + header_h + (float)t * row_h;
        int is_batting = (t == bat_idx);
        if (is_batting) {
            render_draw_rect_2d(card.x + 2.0f, ry, card.w - 4.0f, row_h, 1.0f, 0.98f, 0.74f, 0.96f);
        }
        if (t == 1) {
            render_draw_rect_2d(card.x + 8.0f, ry, card.w - 16.0f, 1.5f, 0.08f, 0.13f, 0.05f, 0.22f);
        }

        float name_x = card.x + 14.0f;
        if (has_kits) {
            const float sw_w = 14.0f;
            const float sw_h = 24.0f;
            ui_draw_kit_swatch((UiRect){name_x, ry + (row_h - sw_h) * 0.5f, sw_w, sw_h}, &active_kits[t]);
            name_x += sw_w + 8.0f;
        }
        TeamControlMode ctrl = sb->teams[t].control;
        if (!team_is_ai(ctrl)) {
            UiRect badge = {name_x, ry + (row_h - badge_h) * 0.5f, badge_w, badge_h};
            ui_draw_player_badge(badge, ctrl, ui_text_size(m, UI_TEXT_LABEL, badge_font), lang);
            name_x += badge_w + 10.0f;
        }

        char team_label[64];
        format_team_label(&mt, t, lang, team_label, sizeof(team_label));
        draw_hud_text_fit_rgba(
            team_label, name_x, ry + (row_h - team_font) * 0.5f, (card.x + card.w - score_col_w - 12.0f) - name_x,
            ui_text_size(m, UI_TEXT_LABEL, team_font), 0.05f, 0.08f, 0.03f, is_batting ? 1.0f : 0.78f
        );

        // Subtle score well on the right edge.
        render_draw_rect_2d(
            card.x + card.w - score_col_w, ry + 3.0f, score_col_w - 4.0f, row_h - 6.0f, 0.08f, 0.13f, 0.05f,
            is_batting ? 0.14f : 0.06f
        );
        char runs_buf[16];
        snprintf(runs_buf, sizeof(runs_buf), "%d", figures->runs[t]);
        draw_hud_text_center_rgba(
            runs_buf, card.x + card.w - score_col_w * 0.5f - 2.0f, ry + (row_h - team_font) * 0.5f, score_col_w - 8.0f,
            ui_text_size(m, UI_TEXT_LABEL, team_font), 0.04f, 0.07f, 0.02f, 1.0f
        );
    }

    ui_draw_border_2d(card, 2.5f, 0.08f, 0.13f, 0.05f, 0.92f);
}

static void draw_hud_feedback_pill(
    UiRect pill, const char* text, UiTextSize size, float bg_r, float bg_g, float bg_b, float bg_a, float bd_r,
    float bd_g, float bd_b, float bd_a, float fg_r, float fg_g, float fg_b, float bd_w
)
{
    render_draw_rect_2d(pill.x + 4.0f, pill.y + 4.0f, pill.w, pill.h, 0.03f, 0.05f, 0.02f, 0.24f);
    render_draw_rect_2d(pill.x, pill.y, pill.w, pill.h, bg_r, bg_g, bg_b, bg_a);
    ui_draw_border_2d(pill, bd_w, bd_r, bd_g, bd_b, bd_a);
    draw_hud_text_center_rgba(
        text, pill.x + pill.w * 0.5f, pill.y + (pill.h - size.units) * 0.5f, pill.w - 32.0f, size, fg_r, fg_g, fg_b,
        1.0f
    );
}

// The referee's word, a hint or a cue: a pill in the middle of `room`, `w` wide and `h` tall if there is room for it.
static UiRect word_pill(UiRect room, float w, float h, float down)
{
    if (w > room.w) w = room.w;
    if (h > room.h) h = room.h;
    return (UiRect){room.x + 0.5f * (room.w - w), room.y + down, w, h};
}

// An open choice, always shown at once, so a word like "VÄÄRÄ" or "PALO" never hides what a player must answer. The
// first is Action 1's and the other Action 2's, as on every menu: the card names no key. With a deck shown its
// buttons say the same two words, and the card is their question alone.
static void draw_choice(
    const SceneView* scene, const HudFigures* figures, const HudSpace* space, const HudLayout* at,
    const PointerState* pointer
)
{
    const Language lang = scene->language;
    const UiMetrics* m = &space->frame.metrics;
    const int on_deck = hud_deck_carries_choice(space);
    const UiRect card = on_deck ? at->banner_line : at->banner;
    render_draw_rect_2d(card.x + 5.0f, card.y + 5.0f, card.w, card.h, 0.04f, 0.07f, 0.02f, 0.24f);
    render_draw_rect_2d(card.x, card.y, card.w, card.h, 0.93f, 0.98f, 0.80f, 0.95f);
    ui_draw_border_2d(card, 2.5f, 0.08f, 0.13f, 0.05f, 0.92f);

    char title[96];
    StringId words[2] = {STR_HUD_OFFER_SELECT, STR_HUD_OFFER_NEXT};
    if (scene->match->offers.free_walk == 1) {
        snprintf(title, sizeof(title), "%s", i18n_get(lang, STR_HUD_FREE_WALK_PROMPT));
        words[0] = STR_HUD_OFFER_TAKE;
        words[1] = STR_HUD_OFFER_DECLINE;
    } else {
        int spd = 0, pow = 0;
        format_hud_batter_labels(scene, figures, title, sizeof(title), &spd, &pow);
    }
    const UiTextSize title_text = ui_text_size(m, UI_TEXT_HEADING, 30.0f);
    const float title_y = on_deck ? card.y + 0.5f * (card.h - title_text.units) : card.y + 12.0f;
    draw_hud_text_center_rgba(
        title, card.x + card.w * 0.5f, title_y, card.w - 40.0f, title_text, 0.05f, 0.08f, 0.03f, 1.0f
    );
    for (int i = 0; i < 2 && !on_deck; i++) {
        ui_draw_button(
            hud_choice_button(space, at, i), i18n_get(lang, words[i]), ui_text_size(m, UI_TEXT_BODY, 24.0f),
            i == 0 ? UI_BTN_PRIMARY : UI_BTN_NORMAL, 0, 1, pointer
        );
    }
}

// One word at a time, never a stack: the half second in which a catch may be dropped, then what the referee called,
// then why something was refused. Beside an open choice, or under it, so neither hides the other.
static void
draw_word(const SceneView* scene, const HudState* hud, const HudLayout* at, int choice_open, const UiMetrics* m)
{
    const Scoreboard* sb = &scene->rules->scoreboard;
    const int catch_idx = (get_batting_team_index(sb) + 1) % 2;
    const Language lang = scene->language;
    const UiRect room = choice_open ? at->word_beside : at->word;

    if (!team_is_ai(sb->teams[catch_idx].control) && scene->match->ball.holder != -1 &&
        scene->rules->referee.wounding_evaluation_active == 1) {
        const UiRect pill = choice_open ? room : word_pill(room, 560.0f, 56.0f, 6.0f);
        draw_hud_feedback_pill(
            pill, i18n_get(lang, STR_HINT_DROP_KOPPI), ui_text_size(m, UI_TEXT_HEADING, 28.0f), 1.0f, 0.91f, 0.42f,
            0.96f, 0.08f, 0.13f, 0.05f, 0.94f, 0.05f, 0.08f, 0.03f, 2.5f
        );
        return;
    }

    if (hud->info_event_timer != -1 && hud->info_event != EVENT_NONE) {
        float br = 0.72f, bg = 0.93f, bb = 0.32f; // default meadow-lime accent
        if (hud->info_event == EVENT_RUN_SCORED || hud->info_event == EVENT_TWO_RUNS_SCORED ||
            hud->info_event == EVENT_DECISIVE_RUN || hud->info_event == EVENT_MATCH_ENDING) {
            br = 0.96f;
            bg = 0.74f;
            bb = 0.16f;
        } else if (hud->info_event == EVENT_OUT || hud->info_event == EVENT_WOUNDED ||
                   hud->info_event == EVENT_OUT_OF_BOUNDS) {
            br = 0.84f;
            bg = 0.25f;
            bb = 0.15f;
        }
        const UiRect pill = choice_open ? room : word_pill(room, 560.0f, 68.0f, 4.0f);
        draw_hud_feedback_pill(
            pill, hud_info_event_text(hud->info_event, lang),
            ui_text_size(m, UI_TEXT_HEADING, choice_open ? 34.0f : 38.0f), 0.11f, 0.17f, 0.08f, 0.95f, br, bg, bb,
            0.96f, 0.97f, 0.99f, 0.84f, 3.0f
        );
        return;
    }

    StringId hint = STR_COUNT;
    if (hud->hint_timer != -1) {
        hint = hud_hint_string_for_rule(hud->hint_rule);
    } else if (should_show_pitch_rights_cue(scene)) {
        hint = STR_HINT_PITCH_RIGHTS;
    }
    if (hint == STR_COUNT) return;
    const int tall = room.h > 76.0f;
    const UiRect pill =
        choice_open ? word_pill(room, room.w, 76.0f, tall ? 16.0f : 0.0f) : word_pill(room, 680.0f, 54.0f, 6.0f);
    draw_hud_feedback_pill(
        pill, i18n_get(lang, hint), ui_text_size(m, UI_TEXT_BODY, choice_open ? 24.0f : 26.0f), 0.96f, 0.99f, 0.84f,
        0.94f, 0.08f, 0.13f, 0.05f, 0.88f, 0.06f, 0.10f, 0.04f, 2.5f
    );
}

// High-contrast player-colored meter needle so P1 (Cobalt Blue) and P2 (Amber-Gold) markers stay
// unmistakable against every part of meter.png (green, bright yellow sweet-spot, and red right half).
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

static void draw_hud_player_meter_card(
    const SceneView* scene, const HudState* hud, double alpha, UiRect card, TeamControlMode control, int is_batting,
    const UiMetrics* m
)
{
    render_draw_rect_2d(card.x, card.y, card.w, card.h, 0.94f, 0.98f, 0.84f, 0.78f);
    ui_draw_border_2d(card, 2.0f, 0.08f, 0.13f, 0.05f, 0.72f);

    const float pad_x = 12.0f;
    const float badge_w = 42.0f;
    const float badge_h = 28.0f;
    const float badge_font = 18.0f;
    UiRect badge = {card.x + pad_x, card.y + (card.h - badge_h) * 0.5f, badge_w, badge_h};
    ui_draw_player_badge(badge, control, ui_text_size(m, UI_TEXT_LABEL, badge_font), scene->language);

    // Concise contextual gesture label beside the badge (bright when live, calm muted cue when idle).
    const char* role_lbl = NULL;
    int role_live = 0;
    if (is_batting) {
        role_lbl = i18n_get(scene->language, STR_HUD_METER_SWING);
        role_live =
            (hud->curr_swing_meter >= 0.0f || scene->input->swing_widget.beat == SWING_BEAT_LOADED ||
             scene->input->swing_widget.beat == SWING_BEAT_COMMITTED);
    } else {
        if (scene->input->pitch_widget.meter.mode != WIDGET_IDLE) {
            role_lbl = i18n_get(scene->language, STR_HUD_METER_PITCH);
            role_live = 1;
        } else if (scene->input->throw_widget.meter.mode != WIDGET_IDLE || scene->input->throw_widget.power_committed) {
            role_lbl = i18n_get(scene->language, STR_HUD_METER_THROW);
            role_live = 1;
        } else if (fielding_primary_pitches(scene->match, &scene->rules->referee)) {
            role_lbl = i18n_get(scene->language, STR_HUD_METER_PITCH);
        } else {
            role_lbl = i18n_get(scene->language, STR_HUD_METER_THROW);
        }
    }

    const float lbl_w = 82.0f;
    const float lbl_font = 21.0f;
    if (role_lbl) {
        draw_hud_text_fit_rgba(
            role_lbl, badge.x + badge.w + 10.0f, card.y + (card.h - lbl_font) * 0.5f, lbl_w - 6.0f,
            ui_text_size(m, UI_TEXT_LABEL, lbl_font), 0.06f, 0.10f, 0.04f, role_live ? 0.98f : 0.54f
        );
    }

    const float meter_x = badge.x + badge.w + lbl_w + 8.0f;
    const float meter_w = (card.x + card.w - pad_x) - meter_x;
    const float meter_h = 36.0f;
    const float meter_y = card.y + (card.h - meter_h) * 0.5f;
    const float marker_w = 8.0f;
    const float border = 3.0f;
    const float overhang = 7.0f;
    const float frame = 2.5f;

    render_draw_rect_2d(
        meter_x - frame, meter_y - frame, meter_w + frame * 2.0f, meter_h + frame * 2.0f, 0.08f, 0.11f, 0.05f, 0.92f
    );
    draw_texture_2d(hud_assets.meter, meter_x, meter_y, meter_w, meter_h);

    float marker_travel = meter_w - marker_w;
    if (is_batting) {
        SwingMeterView swing = swing_widget_view(&scene->input->swing_widget);
        if (swing.power_committed) {
            float pin_x = meter_x + swing.power * marker_travel;
            draw_meter_needle_colored(control, pin_x, meter_y, marker_w, meter_h, border, overhang, 0);
        }
        if (hud->curr_swing_meter >= 0.0f) {
            float prev = (hud->prev_swing_meter < 0.0f) ? hud->curr_swing_meter : hud->prev_swing_meter;
            float pos = (float)(alpha * hud->curr_swing_meter + (1.0 - alpha) * prev);
            draw_meter_needle_colored(
                control, meter_x + pos * marker_travel, meter_y, marker_w, meter_h, border, overhang, 1
            );
        }
    } else {
        if (scene->input->pitch_widget.meter.mode == WIDGET_DESCENT) {
            float pin_x = meter_x + scene->input->pitch_widget.power * marker_travel;
            draw_meter_needle_colored(control, pin_x, meter_y, marker_w, meter_h, border, overhang, 0);
        }
        const int catching_live = (scene->input->pitch_widget.meter.mode != WIDGET_IDLE) ||
                                  (scene->input->throw_widget.meter.mode != WIDGET_IDLE) ||
                                  scene->input->throw_widget.power_committed;
        if (catching_live) {
            float pos = (float)(alpha * hud->curr_catching_meter + (1.0 - alpha) * hud->prev_catching_meter);
            int is_live =
                (scene->input->pitch_widget.meter.mode != WIDGET_IDLE ||
                 scene->input->throw_widget.meter.mode != WIDGET_IDLE);
            draw_meter_needle_colored(
                control, meter_x + pos * marker_travel, meter_y, marker_w, meter_h, border, overhang, is_live
            );
        }
    }
}

static void
draw_hud_meters_zone(const SceneView* scene, const HudState* hud, double alpha, UiRect zone, const UiMetrics* m)
{
    const Scoreboard* sb = &scene->rules->scoreboard;
    const int bat_idx = get_batting_team_index(sb);
    const int catch_idx = (bat_idx + 1) % 2;
    const TeamControlMode bat_ctrl = sb->teams[bat_idx].control;
    const TeamControlMode catch_ctrl = sb->teams[catch_idx].control;

    const int p1_bat = (bat_ctrl == CONTROL_PLAYER_1);
    const int p1_catch = (catch_ctrl == CONTROL_PLAYER_1);
    const int p2_bat = (bat_ctrl == CONTROL_PLAYER_2);
    const int p2_catch = (catch_ctrl == CONTROL_PLAYER_2);
    const int has_p1 = p1_bat || p1_catch;
    const int has_p2 = p2_bat || p2_catch;

    // 0 humans (AI-vs-AI spectating): draw no timing meter at all.
    if (!has_p1 && !has_p2) {
        return;
    }

    // 1 human: single generous centered meter.
    if (has_p1 != has_p2) {
        TeamControlMode ctrl = has_p1 ? CONTROL_PLAYER_1 : CONTROL_PLAYER_2;
        int is_batting = has_p1 ? p1_bat : p2_bat;
        float w = (zone.w > 640.0f) ? 640.0f : zone.w;
        UiRect card = {zone.x + (zone.w - w) * 0.5f, zone.y, w, zone.h};
        draw_hud_player_meter_card(scene, hud, alpha, card, ctrl, is_batting, m);
        return;
    }

    // 2 humans: two dedicated meters side-by-side (P1 left, P2 right) — never overlapping.
    const float gap = 16.0f;
    const float half_w = (zone.w - gap) * 0.5f;
    UiRect left_card = {zone.x, zone.y, half_w, zone.h};
    UiRect right_card = {zone.x + half_w + gap, zone.y, half_w, zone.h};
    draw_hud_player_meter_card(scene, hud, alpha, left_card, CONTROL_PLAYER_1, p1_bat, m);
    draw_hud_player_meter_card(scene, hud, alpha, right_card, CONTROL_PLAYER_2, p2_bat, m);
}

static float clamp01(float v)
{
    if (v < 0.0f) return 0.0f;
    if (v > 1.0f) return 1.0f;
    return v;
}

// How the base map is drawn: on a card of light paper, or on the deck's dark pad.
typedef struct {
    float node_x; // the side bases stand this far in from the area's sides
    float node_y; // home and third this far in from its bottom and top
    float lean; // first a little nearer home and second a little further, by this share of the height
    float size; // of the nodes and lines, 1 on the card
    int tucked; // the side bases' labels stand over first and under second, clear of the rim
    float ink[3]; // the path, the labels
} BaseMapStyle;

static void draw_base_card(UiRect card)
{
    render_draw_rect_2d(card.x + 4.0f, card.y + 4.0f, card.w, card.h, 0.04f, 0.07f, 0.02f, 0.22f);
    render_draw_rect_2d(card.x, card.y, card.w, card.h, 0.92f, 0.98f, 0.80f, 0.94f);
    ui_draw_border_2d(card, 2.5f, 0.08f, 0.13f, 0.05f, 0.90f);
}

// The bases as directions (home down, first left, second right, third up), the path between them, and the runners on
// it. A direction chosen on any device means the base drawn there.
static void draw_base_map(const SceneView* scene, UiRect area, const BaseMapStyle* style, const UiMetrics* m)
{
    const float cx = area.x + area.w * 0.5f;
    const float cy = area.y + area.h * 0.5f;
    const float* ink = style->ink;

    // Base node coordinates indexed by BaseID (0=Home/Down, 1=First/Left, 2=Second/Right, 3=Third/Up).
    const float bx[4] = {cx, area.x + style->node_x, area.x + area.w - style->node_x, cx};
    const float by[4] = {
        area.y + area.h - style->node_y, cy + area.h * style->lean, cy - area.h * style->lean, area.y + style->node_y
    };

    // Authentic pesäpallo running path: K -> 1 -> 2 -> 3 -> K.
    const float line_w = 3.4f * style->size;
    ui_draw_line_2d(bx[0], by[0], bx[1], by[1], line_w, ink[0], ink[1], ink[2], 0.68f);
    ui_draw_line_2d(bx[1], by[1], bx[2], by[2], line_w, ink[0], ink[1], ink[2], 0.68f);
    ui_draw_line_2d(bx[2], by[2], bx[3], by[3], line_w, ink[0], ink[1], ink[2], 0.68f);
    ui_draw_line_2d(bx[3], by[3], bx[0], by[0], line_w, ink[0], ink[1], ink[2], 0.45f);

    const Scoreboard* sb = &scene->rules->scoreboard;
    const int bat_idx = get_batting_team_index(sb);
    const TeamControlMode bat_ctrl = sb->teams[bat_idx].control;
    const bool live_markers = scene->match->return_play.kind != RETURN_SIDE_CHANGE;

    const float pad_r = 10.5f * style->size;
    const UiTextSize lbl_text = ui_text_size(m, UI_TEXT_LABEL, 18.0f * style->size);
    const float lbl_sz = lbl_text.units;
    const float lbl_off = pad_r + 14.0f * style->size;
    const float lbl_w = 28.0f * style->size;
    const char* base_lbls[4] = {i18n_get(scene->language, STR_HUD_HOME_SHORT), "1", "2", "3"};

    // Draw base pads + amber-gold armed/leading rings.
    for (int b = 0; b < 4; b++) {
        int runner = live_markers ? get_base_controller(scene->match, &scene->rules->referee, (BaseID)b) : -1;
        int armed_or_leading = 0;
        if (runner != -1) {
            if (scene->match->players[runner].batting.presence.state == PLAYER_STATE_LEADING) {
                armed_or_leading = 1;
            } else if (!team_is_ai(bat_ctrl) && scene->match->runner_commitments.armed[b] == 1) {
                armed_or_leading = 1;
            }
        }
        if (armed_or_leading) {
            ui_draw_diamond_2d(bx[b], by[b], pad_r + 7.0f * style->size, 0.96f, 0.68f, 0.08f, 0.92f);
            ui_draw_diamond_2d(bx[b], by[b], pad_r + 4.0f * style->size, 1.0f, 0.96f, 0.72f, 0.96f);
        }
        ui_draw_diamond_2d(bx[b], by[b], pad_r + 2.0f, 0.08f, 0.13f, 0.05f, 0.92f);
        ui_draw_diamond_2d(bx[b], by[b], pad_r, 0.96f, 0.99f, 0.88f, 0.98f);
    }

    // Base labels outside each node, so they never collide with the runners' dots.
    const float label_x[4] = {
        bx[0] + lbl_off, bx[1] - (style->tucked ? 0.0f : lbl_off), bx[2] + (style->tucked ? 0.0f : lbl_off),
        bx[3] + lbl_off
    };
    const float label_y[4] = {
        by[0], by[1] - (style->tucked ? lbl_off : 0.0f), by[2] + (style->tucked ? lbl_off : 0.0f), by[3]
    };
    for (int b = 0; b < 4; b++) {
        draw_hud_text_center_rgba(
            base_lbls[b], label_x[b], label_y[b] - lbl_sz * 0.5f, lbl_w, lbl_text, ink[0], ink[1], ink[2], 0.85f
        );
    }

    if (!live_markers) return;

    // Draw live runners in batting team's player-identity color (or forest ink when AI is batting).
    float runner_col[4];
    ui_player_identity_rgba(bat_ctrl, runner_col);
    const float dot_r = 7.8f * style->size;

    const int bat_begin = team_player_begin(scene->match->batting_team);
    const int bat_end = team_player_end(scene->match->batting_team);
    for (int i = bat_begin; i < bat_end; i++) {
        BaseID bid = scene->match->players[i].batting.presence.base_id;
        if (bid == BASE_NONE) continue;

        float phase = 0.0f;
        int from_b = 0;
        int to_b = 1;
        if (bid == BASE_HOME) {
            if (scene->match->players[i].body.location.z - HOME_LINE_Z <= 0.0f) {
                float distance = scene->field->first_base_run.z - HOME_LINE_Z;
                if (fabsf(distance) > 1e-4f) {
                    phase = clamp01((scene->match->players[i].body.location.z - HOME_LINE_Z) / distance);
                }
            }
            from_b = 0;
            to_b = 1;
        } else if (bid == BASE_FIRST) {
            float distance = scene->field->second_base_run.x - scene->field->first_base_run.x;
            if (fabsf(distance) > 1e-4f) {
                phase = clamp01((scene->match->players[i].body.location.x - scene->field->first_base_run.x) / distance);
            }
            from_b = 1;
            to_b = 2;
        } else if (bid == BASE_SECOND) {
            float distance = scene->field->third_base_run.x - scene->field->second_base_run.x;
            if (fabsf(distance) > 1e-4f) {
                phase =
                    clamp01((scene->match->players[i].body.location.x - scene->field->second_base_run.x) / distance);
            }
            from_b = 2;
            to_b = 3;
        } else if (bid == BASE_THIRD) {
            float distance = HOME_LINE_Z - scene->field->third_base_run.z;
            if (fabsf(distance) > 1e-4f) {
                phase = clamp01((scene->match->players[i].body.location.z - scene->field->third_base_run.z) / distance);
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
        ui_draw_diamond_2d(rx, ry, dot_r + 3.0f, 0.05f, 0.08f, 0.03f, 0.96f);
        ui_draw_diamond_2d(rx, ry, dot_r + 1.2f, 1.0f, 1.0f, 1.0f, 0.96f);
        ui_draw_diamond_2d(rx, ry, dot_r - 0.5f, runner_col[0], runner_col[1], runner_col[2], 1.0f);
    }
}

static void draw_hud_batter_and_count_card(
    const SceneView* scene, const HudFigures* figures, UiRect card, int asks, const UiMetrics* m
)
{
    if (asks) {
        render_draw_rect_2d(card.x, card.y, card.w, card.h, 1.0f, 0.93f, 0.52f, 0.96f);
    } else {
        render_draw_rect_2d(card.x, card.y, card.w, card.h, 0.94f, 0.98f, 0.84f, 0.82f);
    }
    ui_draw_border_2d(card, 2.0f, 0.08f, 0.13f, 0.05f, 0.72f);

    const float pad_x = 14.0f;
    const float count_col_w = 228.0f;
    const float divider_x = card.x + card.w - count_col_w;

    // Left section: active batter name + emerald Speed & clay-red Power mini bars.
    if (figures->batter_index >= 0) {
        char batter_label[64];
        int speed = 0;
        int power = 0;
        format_hud_batter_labels(scene, figures, batter_label, sizeof(batter_label), &speed, &power);

        const float name_font = 28.0f;
        // The name comes first: on a narrow card the bars give it their room, down to half their length.
        const float name_room = 178.0f;
        const float bars_room = (divider_x - 22.0f) - (card.x + pad_x) - name_room;
        const float bars_w = bars_room > 168.0f ? 168.0f : (bars_room < 92.0f ? 92.0f : bars_room);
        const float name_max_w = (divider_x - bars_w - 22.0f) - (card.x + pad_x);
        draw_hud_text_fit_rgba(
            batter_label, card.x + pad_x, card.y + (card.h - name_font) * 0.5f, name_max_w,
            ui_text_size(m, UI_TEXT_BODY, name_font), 0.04f, 0.07f, 0.02f, 1.0f
        );

        const float bx = divider_x - bars_w - 14.0f;
        const float bar_h = 12.0f;
        const float stat_font = 17.0f;
        const float lbl_w = 34.0f;
        const float bar_w = bars_w - lbl_w - 6.0f;

        char s_buf[16];
        char p_buf[16];
        const int is_en = (scene->language == LANG_EN);
        snprintf(s_buf, sizeof(s_buf), "%c%d", is_en ? 'S' : 'N', speed);
        snprintf(p_buf, sizeof(p_buf), "%c%d", is_en ? 'P' : 'V', power);

        float row1_y = card.y + 12.0f;
        float row2_y = card.y + card.h - 26.0f;
        draw_hud_text_fit_rgba(
            s_buf, bx, row1_y - 2.0f, lbl_w, ui_text_size(m, UI_TEXT_CAPTION, stat_font), 0.06f, 0.24f, 0.12f, 0.96f
        );
        ui_draw_rating_bar(bx + lbl_w, row1_y + 1.0f, bar_w, bar_h, (float)speed, 5.0f, 0);

        draw_hud_text_fit_rgba(
            p_buf, bx, row2_y - 2.0f, lbl_w, ui_text_size(m, UI_TEXT_CAPTION, stat_font), 0.48f, 0.12f, 0.07f, 0.96f
        );
        ui_draw_rating_bar(bx + lbl_w, row2_y + 1.0f, bar_w, bar_h, (float)power, 5.0f, 1);
    } else {
        // Between batters or ball in flight: show the batting club + remaining jokers so the card is never empty.
        const Scoreboard* sb = &scene->rules->scoreboard;
        const int bat_idx = get_batting_team_index(sb);
        const Language lang = scene->language;
        MatchTeams mt = {
            .team_data = scene->teams,
            .num_teams = (scene->num_teams > 0) ? scene->num_teams : 16,
            .team_ids = {sb->teams[0].value - 1, sb->teams[1].value - 1},
        };
        char club_label[64];
        format_team_label(&mt, bat_idx, lang, club_label, sizeof(club_label));

        const float name_font = 26.0f;
        const int jokers =
            (figures->phase.kind == MATCH_PHASE_HOMERUN_CONTEST) ? 0 : scene->rules->half_inning.jokers_left;
        const float joker_w = (jokers > 0) ? 96.0f : 0.0f;
        draw_hud_text_fit_rgba(
            club_label, card.x + pad_x, card.y + (card.h - name_font) * 0.5f,
            (divider_x - joker_w - 22.0f) - (card.x + pad_x), ui_text_size(m, UI_TEXT_BODY, name_font), 0.08f, 0.14f,
            0.05f, 0.78f
        );
        if (jokers > 0) {
            char j_buf[24];
            snprintf(j_buf, sizeof(j_buf), "%s ×%d", i18n_get(lang, STR_JOKER_SHORT), jokers);
            const float j_font = 22.0f;
            draw_hud_text_center_rgba(
                j_buf, divider_x - joker_w * 0.5f - 8.0f, card.y + (card.h - j_font) * 0.5f, joker_w - 8.0f,
                ui_text_size(m, UI_TEXT_LABEL, j_font), 0.11f, 0.36f, 0.16f, 0.88f
            );
        }
    }

    // Subtle divider between batter and Balls/Strikes count.
    render_draw_rect_2d(divider_x, card.y + 10.0f, 2.0f, card.h - 20.0f, 0.08f, 0.13f, 0.05f, 0.22f);

    // Right section: Wrong pitches (Väärät — unbounded in pesäpallo, highlighted in warm amber at 1+/2+)
    // and Strikes (Lyönnit — strictly 0..3, with 3 authentic crimson strike diamonds).
    char ball_str[32];
    char strike_str[32];
    snprintf(ball_str, sizeof(ball_str), i18n_get(scene->language, STR_HUD_BALLS_FMT), figures->balls);
    snprintf(strike_str, sizeof(strike_str), i18n_get(scene->language, STR_HUD_STRIKES_FMT), figures->strikes);

    const float font_sz = 23.0f;
    const float edge = card.h < 80.0f ? 10.0f : 14.0f; // the two lines keep apart on a lower card
    if (figures->balls > 0) {
        UiRect bp = {divider_x + 8.0f, card.y + edge - 6.0f, count_col_w - 16.0f, 34.0f};
        float alpha_tint = (figures->balls >= 2) ? 0.88f : 0.48f;
        render_draw_rect_2d(bp.x, bp.y, bp.w, bp.h, 0.98f, 0.78f, 0.22f, alpha_tint);
        ui_draw_border_2d(bp, 1.5f, 0.08f, 0.13f, 0.05f, 0.62f);
    }
    draw_hud_text_fit_rgba(
        ball_str, divider_x + 14.0f, card.y + edge, count_col_w - 28.0f, ui_text_size(m, UI_TEXT_LABEL, font_sz), 0.06f,
        0.10f, 0.04f, 0.96f
    );
    draw_hud_text_fit_rgba(
        strike_str, divider_x + 14.0f, card.y + card.h - edge - 23.0f, count_col_w - 78.0f,
        ui_text_size(m, UI_TEXT_LABEL, font_sz), 0.06f, 0.10f, 0.04f, 0.96f
    );

    // 3 authentic strike diamonds (0..3 strikes per batter).
    const float pip_r = 6.2f;
    const float pip_step = 16.5f;
    const float pip_right = card.x + card.w - 18.0f;
    for (int s = 0; s < 3; s++) {
        float cx = pip_right - (float)(2 - s) * pip_step;
        float cy = card.y + card.h - edge - 12.0f;
        if (s < figures->strikes) {
            ui_draw_diamond_2d(cx, cy, pip_r + 1.2f, 0.06f, 0.10f, 0.04f, 0.90f);
            ui_draw_diamond_2d(cx, cy, pip_r, 0.82f, 0.24f, 0.14f, 0.98f);
        } else {
            ui_draw_diamond_2d(cx, cy, pip_r, 0.08f, 0.13f, 0.05f, 0.42f);
            ui_draw_diamond_2d(cx, cy, pip_r - 1.8f, 0.94f, 0.98f, 0.84f, 0.96f);
        }
    }
}

static void draw_centered_text_fit(const char* text, float center_x, float y, float max_width, UiTextSize size)
{
    unsigned int len = (unsigned int)strlen(text);
    const UiTextSize fitted = ui_text_fitted(
        size, font_atlas_fit_size(get_font_atlas(), text, len, max_width, size.units, ui_text_least(size, 18.0f))
    );
    float w = get_text_width_2d(text, len, fitted);
    float draw_y = y + (size.units - fitted.units) * 0.5f;
    print_text_2d(text, len, center_x - w * 0.5f, draw_y, fitted);
}

void hud_init(HudState* hud)
{
    hud->prev_catching_meter = 0.0f;
    hud->curr_catching_meter = 0.0f;
    hud->prev_swing_meter = -1.0f;
    hud->curr_swing_meter = -1.0f;
    hud->info_event = EVENT_NONE;
    hud->info_event_timer = -1;
    hud->hint_rule = RULE_NONE;
    hud->hint_timer = -1;
    hud->last_hint_rule = RULE_NONE;
    hud->hint_cooldown = 0;
    hud->pause_focus = 0;
}

void hud_sample_meters(HudState* hud, const ClientInputState* input)
{
    hud->prev_catching_meter = hud->curr_catching_meter;
    hud->curr_catching_meter = catching_widget_view(input);

    SwingMeterView swing = swing_widget_view(&input->swing_widget);
    if (swing.cursor_live) {
        hud->prev_swing_meter = (hud->curr_swing_meter < 0.0f) ? swing.cursor : hud->curr_swing_meter;
        hud->curr_swing_meter = swing.cursor;
    } else {
        hud->prev_swing_meter = -1.0f;
        hud->curr_swing_meter = -1.0f;
    }
}

void draw_hud(
    const SceneView* scene, const HudState* hud, double alpha, const HudSpace* space, const PointerState* pointer
)
{
    static const BaseMapStyle ON_CARD = {38.0f, 18.0f, 0.06f, 1.0f, 0, {0.08f, 0.13f, 0.05f}};
    const HudFigures figures = hud_figures(scene);
    const HudLayout at = hud_layout(space);
    const UiMetrics* m = &space->frame.metrics;
    const Scoreboard* sb = &scene->rules->scoreboard;

    draw_score(scene, &figures, at.score, m);

    const int walk = scene->match->return_play.kind != RETURN_NONE;
    if (walk && !hud_deck_carries_skip(space) && !team_is_ai(hud_skip_control(sb))) {
        ui_draw_button(
            at.skip, i18n_get(scene->language, STR_HUD_SKIP_RETURN), ui_text_size(m, UI_TEXT_BODY, 24.0f),
            UI_BTN_NORMAL, 0, 1, pointer
        );
    }
    const int choice_open = !team_is_ai(sb->teams[get_batting_team_index(sb)].control) &&
                            (scene->match->offers.free_walk == 1 || scene->match->offers.batter_seat == 1);
    // Choosing a batter, the batter's card is the question already: with the answers on the deck, it only lights up.
    const int card_asks = choice_open && hud_deck_carries_choice(space) && scene->match->offers.free_walk != 1;
    if (choice_open && !card_asks) draw_choice(scene, &figures, space, &at, pointer);
    draw_word(scene, hud, &at, choice_open && !card_asks, m);

    if (at.dock.h > 0.0f) {
        draw_texture_2d(hud_assets.ground, at.dock.x, at.dock.y, at.dock.w, at.dock.h);
        render_draw_rect_2d(at.dock.x, at.dock.y, at.dock.w, 3.0f, 0.08f, 0.13f, 0.05f, 0.88f);
    }
    draw_hud_batter_and_count_card(scene, &figures, at.batter, card_asks, m);
    if (at.meters.h > 0.0f) draw_hud_meters_zone(scene, hud, alpha, at.meters, m);
    if (at.bases_on_pad) {
        // Inside the pad's rim, light on dark.
        const float inset = 0.19f * at.bases.w;
        const BaseMapStyle on_pad = {inset, inset, 0.0f, 1.35f, 1, {0.93f, 0.96f, 0.86f}};
        draw_base_map(scene, at.bases, &on_pad, m);
    } else if (at.bases.h > 0.0f) {
        draw_base_card(at.bases);
        draw_base_map(scene, at.bases, &ON_CARD, m);
    }
}

void draw_pause_card(
    const UiFrame* ui, int focus, StringId way_out, const ScreenGeometry* screen, const PointerState* pointer,
    Language lang
)
{
    // Calm dim over the frozen field and HUD, then the title and the two ways out. The controls have their own screen
    // in the main menu.
    ui_draw_veil(screen, 0.50f);
    const UiRect card = hud_pause_card(ui);
    render_draw_rect_2d(card.x + 8.0f, card.y + 8.0f, card.w, card.h, 0.0f, 0.0f, 0.0f, 0.35f);
    render_draw_rect_2d(card.x - 3.0f, card.y - 3.0f, card.w + 6.0f, card.h + 6.0f, 0.0f, 0.0f, 0.0f, 0.85f);
    draw_texture_2d(hud_assets.ground, card.x, card.y, card.w, card.h);
    draw_centered_text_fit(
        i18n_get(lang, STR_PAUSE_TITLE), card.x + 0.5f * card.w, card.y + 40.0f, card.w - 80.0f,
        ui_text_size(&ui->metrics, UI_TEXT_TITLE, 66.0f)
    );
    const StringId items[2] = {STR_PAUSE_RESUME, way_out};
    for (int i = 0; i < 2; i++) {
        const int focused = (focus == 1) == i;
        ui_draw_button(
            hud_pause_item(ui, i), i18n_get(lang, items[i]), ui_text_size(&ui->metrics, UI_TEXT_BODY, 42.0f),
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
