#include "ui_draw.h"

#include <math.h>
#include <stdio.h>
#include <string.h>
#include "season.h"
#include "display.h"
#include "foundation.h"
#include "font.h"
#include "i18n.h"
#include "render.h"
#include "text_layout.h"

static void draw_rect_border(UiRect r, float thickness, float cr, float cg, float cb, float ca)
{
    render_draw_rect_2d(r.x, r.y, r.w, thickness, cr, cg, cb, ca);
    render_draw_rect_2d(r.x, r.y + r.h - thickness, r.w, thickness, cr, cg, cb, ca);
    render_draw_rect_2d(r.x, r.y + thickness, thickness, r.h - thickness * 2.0f, cr, cg, cb, ca);
    render_draw_rect_2d(r.x + r.w - thickness, r.y + thickness, thickness, r.h - thickness * 2.0f, cr, cg, cb, ca);
}

static void draw_centered_fit_rgba(
    const char* text, float cx, float cy, float max_w, float size, float r, float g, float b, float a
)
{
    if (!text || text[0] == '\0') return;
    unsigned int len = (unsigned int)strlen(text);
    float fitted = font_atlas_fit_size(get_font_atlas(), text, len, max_w, size, 16.0f);
    float w = get_text_width_2d(text, len, fitted);
    print_text_2d_rgba(text, len, cx - w * 0.5f, cy - fitted * 0.5f, fitted, r, g, b, a);
}

static void
draw_left_fit_rgba(const char* text, float x, float cy, float max_w, float size, float r, float g, float b, float a)
{
    if (!text || text[0] == '\0') return;
    unsigned int len = (unsigned int)strlen(text);
    float fitted = font_atlas_fit_size(get_font_atlas(), text, len, max_w, size, 16.0f);
    print_text_2d_rgba(text, len, x, cy - fitted * 0.5f, fitted, r, g, b, a);
}

void ui_draw_panel(UiRect r)
{
    render_draw_rect_2d(r.x + 6.0f, r.y + 6.0f, r.w, r.h, 0.04f, 0.07f, 0.02f, 0.16f);
    render_draw_rect_2d(r.x, r.y, r.w, r.h, 0.94f, 0.98f, 0.84f, 0.62f);
    draw_rect_border(r, 2.5f, 0.08f, 0.12f, 0.05f, 0.62f);
}

void ui_draw_translucent_panel(UiRect r)
{
    render_draw_rect_2d(r.x + 8.0f, r.y + 8.0f, r.w, r.h, 0.04f, 0.07f, 0.02f, 0.24f);
    render_draw_rect_2d(r.x, r.y, r.w, r.h, 0.95f, 0.98f, 0.86f, 0.86f);
    draw_rect_border(r, 2.5f, 0.08f, 0.12f, 0.05f, 0.78f);
}

void ui_draw_focus_ring(UiRect r)
{
    // Deep forest ink outside, a sunlit line inside: legible on cream panels and on any kit colour.
    UiRect outer = {r.x - 5.0f, r.y - 5.0f, r.w + 10.0f, r.h + 10.0f};
    UiRect inner = {r.x - 2.0f, r.y - 2.0f, r.w + 4.0f, r.h + 4.0f};
    draw_rect_border(outer, 3.0f, 0.07f, 0.11f, 0.04f, 0.92f);
    draw_rect_border(inner, 2.0f, 0.98f, 0.90f, 0.42f, 0.96f);
}

int ui_draw_row_bg(UiRect r, int focused, int marked, int hovered, int pressed, int disabled)
{
    if (disabled) {
        render_draw_rect_2d(r.x, r.y, r.w, r.h, 0.08f, 0.12f, 0.05f, 0.05f);
        draw_rect_border(r, 1.5f, 0.08f, 0.12f, 0.05f, 0.14f);
        return 0;
    }

    // The body shows what the row is (pressed, marked, under the pointer); focus is the shared ring on top,
    // so a marked row that holds focus still shows where the arrows are.
    int light_ink = 0;
    if (pressed) {
        render_draw_rect_2d(r.x, r.y, r.w, r.h, 0.11f, 0.16f, 0.08f, 0.94f);
        draw_rect_border(r, 2.5f, 0.06f, 0.09f, 0.04f, 0.98f);
        light_ink = 1;
    } else if (marked) {
        render_draw_rect_2d(r.x + 2.0f, r.y + 2.0f, r.w, r.h, 0.04f, 0.07f, 0.02f, 0.14f);
        // Focus deepens the amber: the ring's sunlit line alone would vanish into a marked row.
        if (focused) {
            render_draw_rect_2d(r.x, r.y, r.w, r.h, 0.96f, 0.76f, 0.22f, 0.96f);
        } else {
            render_draw_rect_2d(r.x, r.y, r.w, r.h, 1.0f, 0.91f, 0.42f, 0.94f);
        }
        draw_rect_border(r, hovered ? 3.0f : 2.5f, 0.08f, 0.11f, 0.05f, hovered ? 1.0f : 0.90f);
    } else if (focused) {
        render_draw_rect_2d(r.x + 3.0f, r.y + 3.0f, r.w, r.h, 0.04f, 0.07f, 0.02f, 0.14f);
        render_draw_rect_2d(r.x, r.y, r.w, r.h, 1.0f, 0.98f, 0.72f, 0.92f);
        draw_rect_border(r, 2.5f, 0.07f, 0.11f, 0.04f, 0.88f);
    } else if (hovered) {
        render_draw_rect_2d(r.x, r.y, r.w, r.h, 0.98f, 1.0f, 0.88f, 0.76f);
        draw_rect_border(r, 2.0f, 0.08f, 0.12f, 0.05f, 0.56f);
    } else {
        render_draw_rect_2d(r.x, r.y, r.w, r.h, 0.97f, 1.0f, 0.88f, 0.36f);
        draw_rect_border(r, 1.5f, 0.08f, 0.12f, 0.05f, 0.24f);
    }
    if (focused) ui_draw_focus_ring(r);
    return light_ink;
}

void ui_draw_button(
    UiRect r, const char* label, float font_size, UiButtonStyle style, int focused, int enabled, const PointerState* ptr
)
{
    UiButtonResult st = ui_button_interact(r, ptr, enabled);
    float tr = 0.0f;
    float tg = 0.0f;
    float tb = 0.0f;
    float ta = enabled ? 1.0f : 0.38f;

    if (style == UI_BTN_PRIMARY) {
        if (!enabled) {
            render_draw_rect_2d(r.x, r.y, r.w, r.h, 0.12f, 0.17f, 0.09f, 0.34f);
            draw_rect_border(r, 2.0f, 0.08f, 0.11f, 0.05f, 0.34f);
            tr = 0.94f;
            tg = 0.98f;
            tb = 0.86f;
            ta = 0.55f;
        } else if (st.pressed) {
            render_draw_rect_2d(r.x, r.y, r.w, r.h, 0.06f, 0.09f, 0.04f, 0.98f);
            draw_rect_border(r, 3.0f, 1.0f, 0.95f, 0.54f, 0.98f);
            tr = 0.98f;
            tg = 0.98f;
            tb = 0.84f;
        } else if (focused || st.hovered) {
            render_draw_rect_2d(r.x + 4.0f, r.y + 4.0f, r.w, r.h, 0.04f, 0.06f, 0.02f, 0.26f);
            render_draw_rect_2d(r.x, r.y, r.w, r.h, 0.14f, 0.22f, 0.10f, 0.96f);
            draw_rect_border(r, 3.0f, 0.98f, 0.94f, 0.52f, 0.96f);
            tr = 0.95f;
            tg = 1.0f;
            tb = 0.78f;
        } else {
            render_draw_rect_2d(r.x + 4.0f, r.y + 4.0f, r.w, r.h, 0.04f, 0.06f, 0.02f, 0.22f);
            render_draw_rect_2d(r.x, r.y, r.w, r.h, 0.11f, 0.17f, 0.08f, 0.94f);
            draw_rect_border(r, 2.5f, 0.05f, 0.08f, 0.03f, 0.95f);
            tr = 0.92f;
            tg = 0.98f;
            tb = 0.78f;
        }
    } else if (style == UI_BTN_SUBTLE) {
        if (st.pressed) {
            render_draw_rect_2d(r.x, r.y, r.w, r.h, 0.11f, 0.16f, 0.08f, 0.92f);
            draw_rect_border(r, 2.0f, 0.06f, 0.09f, 0.04f, 0.96f);
            tr = 0.94f;
            tg = 0.98f;
            tb = 0.86f;
        } else if (st.hovered || focused) {
            render_draw_rect_2d(r.x, r.y, r.w, r.h, 0.98f, 1.0f, 0.88f, 0.84f);
            draw_rect_border(r, 2.5f, 0.08f, 0.12f, 0.05f, 0.82f);
        } else {
            render_draw_rect_2d(r.x, r.y, r.w, r.h, 0.96f, 1.0f, 0.88f, 0.46f);
            draw_rect_border(r, 2.0f, 0.08f, 0.12f, 0.05f, 0.48f);
        }
    } else {
        int light_ink = ui_draw_row_bg(r, focused, 0, st.hovered, st.pressed, !enabled);
        if (light_ink) {
            tr = 0.95f;
            tg = 0.99f;
            tb = 0.86f;
        }
    }

    draw_centered_fit_rgba(label, r.x + r.w * 0.5f, r.y + r.h * 0.5f, r.w - 32.0f, font_size, tr, tg, tb, ta);
    // Focus wears one mark on every control, whatever its style, so the arrows' position is never a guess.
    if (focused && enabled) ui_draw_focus_ring(r);
}

void ui_draw_back_button(const PointerState* ptr)
{
    ui_draw_button(ui_back_button_rect(), i18n_get(STR_UI_BACK), 30.0f, UI_BTN_SUBTLE, 0, 1, ptr);
}

void ui_draw_kit_swatch(UiRect r, const TeamKit* kit)
{
    if (!kit || r.w <= 2.0f || r.h <= 2.0f) return;
    const float jr = (float)kit->jersey.r / 255.0f;
    const float jg = (float)kit->jersey.g / 255.0f;
    const float jb = (float)kit->jersey.b / 255.0f;
    const KitColor accent = (kit->pattern != KIT_PATTERN_SOLID) ? kit->jersey_stripe : kit->sleeves;
    const float ar = (float)accent.r / 255.0f;
    const float ag = (float)accent.g / 255.0f;
    const float ab = (float)accent.b / 255.0f;

    render_draw_rect_2d(r.x, r.y, r.w, r.h, jr, jg, jb, 1.0f);
    if (kit->pattern == KIT_PATTERN_HOOPS) {
        float hh = r.h * 0.28f;
        render_draw_rect_2d(r.x, r.y + (r.h - hh) * 0.5f, r.w, hh, ar, ag, ab, 1.0f);
    } else if (kit->pattern == KIT_PATTERN_PINSTRIPE) {
        float sw = (r.w >= 20.0f) ? 3.0f : 2.0f;
        render_draw_rect_2d(r.x + r.w * 0.28f, r.y, sw, r.h, ar, ag, ab, 1.0f);
        render_draw_rect_2d(r.x + r.w * 0.64f, r.y, sw, r.h, ar, ag, ab, 1.0f);
    } else {
        float right_w = r.w * 0.34f;
        render_draw_rect_2d(r.x + r.w - right_w, r.y, right_w, r.h, ar, ag, ab, 1.0f);
    }
    draw_rect_border(r, 1.5f, 0.06f, 0.10f, 0.04f, 0.90f);
}

void ui_draw_rating_bar(float x, float y, float w, float h, float value, float max_value, int is_power)
{
    if (w <= 0.0f || h <= 0.0f || max_value <= 0.0f) return;
    float frac = value / max_value;
    if (frac < 0.0f) frac = 0.0f;
    if (frac > 1.0f) frac = 1.0f;

    render_draw_rect_2d(x, y, w, h, 0.08f, 0.12f, 0.05f, 0.18f);
    float inner_w = (w - 4.0f) * frac;
    if (inner_w > 0.0f) {
        if (is_power) {
            render_draw_rect_2d(x + 2.0f, y + 2.0f, inner_w, h - 4.0f, 0.78f, 0.23f, 0.14f, 0.94f);
        } else {
            render_draw_rect_2d(x + 2.0f, y + 2.0f, inner_w, h - 4.0f, 0.12f, 0.50f, 0.28f, 0.94f);
        }
    }
    draw_rect_border((UiRect){x, y, w, h}, 1.5f, 0.07f, 0.11f, 0.05f, 0.65f);
}

void ui_draw_team_scout_card(UiRect r, const TeamData* team)
{
    if (!team) return;

    ui_draw_panel(r);

    const float pad_x = 32.0f;
    const float inner_w = r.w - pad_x * 2.0f;
    const float left = r.x + pad_x;
    const float cx = r.x + r.w * 0.5f;

    draw_centered_fit_rgba(team->name, cx, r.y + 52.0f, inner_w - 76.0f, 44.0f, 0.0f, 0.0f, 0.0f, 1.0f);
    ui_draw_kit_swatch((UiRect){left, r.y + 34.0f, 34.0f, 34.0f}, &team->kit);
    render_draw_rect_2d(left, r.y + 92.0f, inner_w, 2.0f, 0.08f, 0.12f, 0.05f, 0.24f);

    float avg_speed = 0.0f;
    float avg_power = 0.0f;
    season_team_stat_averages(team, &avg_speed, &avg_power);

    const float bar_w = inner_w - 84.0f;
    const float bar_h = 26.0f;
    char val_buf[24];

    // Speed bar
    float y_speed = r.y + 132.0f;
    draw_left_fit_rgba(i18n_get(STR_COL_SPEED), left, y_speed, inner_w * 0.6f, 28.0f, 0.0f, 0.0f, 0.0f, 0.90f);
    snprintf(val_buf, sizeof(val_buf), "%.1f", avg_speed);
    draw_left_fit_rgba(val_buf, left + bar_w + 18.0f, y_speed + 36.0f, 68.0f, 30.0f, 0.0f, 0.0f, 0.0f, 1.0f);
    ui_draw_rating_bar(left, y_speed + 23.0f, bar_w, bar_h, avg_speed, 5.0f, 0);

    // Power bar
    float y_power = r.y + 224.0f;
    draw_left_fit_rgba(i18n_get(STR_COL_POWER), left, y_power, inner_w * 0.6f, 28.0f, 0.0f, 0.0f, 0.0f, 0.90f);
    snprintf(val_buf, sizeof(val_buf), "%.1f", avg_power);
    draw_left_fit_rgba(val_buf, left + bar_w + 18.0f, y_power + 36.0f, 68.0f, 30.0f, 0.0f, 0.0f, 0.0f, 1.0f);
    ui_draw_rating_bar(left, y_power + 23.0f, bar_w, bar_h, avg_power, 5.0f, 1);

    // Standout players preview if roster is loaded and card is tall enough
    if (team->players != NULL && team->num_players > 0 && r.h >= 360.0f) {
        int fast_idx = 0;
        int pow_idx = 0;
        for (int i = 1; i < team->num_players; i++) {
            if (team->players[i].speed > team->players[fast_idx].speed) fast_idx = i;
            if (team->players[i].power > team->players[pow_idx].power) pow_idx = i;
        }
        render_draw_rect_2d(left, r.y + 296.0f, inner_w, 2.0f, 0.08f, 0.12f, 0.05f, 0.18f);

        char line[96];
        snprintf(
            line, sizeof(line), i18n_get(STR_UI_SCOUT_FASTEST_FMT), team->players[fast_idx].name,
            team->players[fast_idx].speed
        );
        draw_left_fit_rgba(line, left, r.y + 332.0f, inner_w, 24.0f, 0.0f, 0.0f, 0.0f, 0.85f);

        snprintf(
            line, sizeof(line), i18n_get(STR_UI_SCOUT_STRONGEST_FMT), team->players[pow_idx].name,
            team->players[pow_idx].power
        );
        draw_left_fit_rgba(line, left, r.y + 372.0f, inner_w, 24.0f, 0.0f, 0.0f, 0.0f, 0.85f);
    }
}

void ui_draw_team_list(
    const UiScrollListSpec* spec, const UiScrollState* scroll, const TeamData* teams, int selected,
    const PointerState* ptr, const RenderState* rs
)
{
    if (!spec || !teams || spec->item_count <= 0) return;

    float content_h = ui_scroll_list_content_height(spec);
    ui_draw_panel((UiRect){spec->viewport.x - 14.0f, spec->viewport.y - 14.0f, spec->viewport.w + 28.0f,
                           spec->viewport.h + 28.0f});

    const PointerState* list_ptr =
        (ptr && ptr->active && ui_rect_contains(spec->viewport, ptr->x, ptr->y)) ? ptr : NULL;

    render_set_scissor_2d(rs, spec->viewport.x, spec->viewport.y, spec->viewport.w, spec->viewport.h);
    for (int i = 0; i < spec->item_count; i++) {
        UiRect row = ui_scroll_list_row_rect(spec, scroll, i);
        if (row.y + row.h < spec->viewport.y || row.y > spec->viewport.y + spec->viewport.h) {
            continue;
        }
        UiButtonResult st = ui_button_interact(row, list_ptr, 1);
        int light = ui_draw_row_bg(row, selected == i, 0, st.hovered, st.pressed, 0);
        float tr = light ? 0.95f : 0.0f;
        float tg = light ? 0.99f : 0.0f;
        float tb = light ? 0.86f : 0.0f;

        const float bars_w = 196.0f;
        const float swatch_sz = (row.h >= 50.0f) ? 28.0f : 22.0f;
        ui_draw_kit_swatch(
            (UiRect){row.x + 16.0f, row.y + (row.h - swatch_sz) * 0.5f, swatch_sz, swatch_sz}, &teams[i].kit
        );
        const char* name = teams[i].name;
        unsigned int len = (unsigned int)strlen(name);
        float text_x = row.x + 16.0f + swatch_sz + 14.0f;
        float fitted =
            font_atlas_fit_size(get_font_atlas(), name, len, row.w - bars_w - (text_x - row.x) - 20.0f, 36.0f, 18.0f);
        print_text_2d_rgba(name, len, text_x, row.y + (row.h - fitted) * 0.5f, fitted, tr, tg, tb, 1.0f);

        float avg_speed = 0.0f;
        float avg_power = 0.0f;
        season_team_stat_averages(&teams[i], &avg_speed, &avg_power);
        float bx = row.x + row.w - bars_w - 14.0f;
        ui_draw_rating_bar(bx, row.y + 15.0f, 88.0f, 13.0f, avg_speed, 5.0f, 0);
        ui_draw_rating_bar(bx + 100.0f, row.y + 15.0f, 88.0f, 13.0f, avg_power, 5.0f, 1);

        char mini[24];
        snprintf(mini, sizeof(mini), "%.1f", avg_speed);
        print_text_2d_rgba(mini, (unsigned int)strlen(mini), bx + 26.0f, row.y + 34.0f, 19.0f, tr, tg, tb, 0.85f);
        snprintf(mini, sizeof(mini), "%.1f", avg_power);
        print_text_2d_rgba(mini, (unsigned int)strlen(mini), bx + 126.0f, row.y + 34.0f, 19.0f, tr, tg, tb, 0.85f);
    }
    render_clear_scissor_2d();

    ui_draw_scrollbar(spec->viewport, content_h, spec->scrollbar_w, scroll, ptr);
}

void ui_draw_scrollbar(
    UiRect viewport, float content_height, float scrollbar_w, const UiScrollState* state, const PointerState* ptr
)
{
    UiRect track = {0};
    UiRect thumb = {0};
    if (!ui_scroll_thumb_rect(viewport, content_height, scrollbar_w, state, &track, &thumb)) {
        return;
    }

    render_draw_rect_2d(track.x, track.y, track.w, track.h, 0.08f, 0.12f, 0.05f, 0.14f);
    draw_rect_border(track, 1.0f, 0.08f, 0.12f, 0.05f, 0.25f);

    int active = (state && state->thumb_drag) ||
                 (ptr && ptr->active && ptr->kind == POINTER_KIND_MOUSE && ui_rect_contains(thumb, ptr->x, ptr->y));
    float alpha = active ? 0.90f : 0.62f;
    render_draw_rect_2d(thumb.x + 2.0f, thumb.y + 2.0f, thumb.w - 4.0f, thumb.h - 4.0f, 0.10f, 0.15f, 0.07f, alpha);
}

void ui_draw_keyboard(const UiKeyboard* kb, const char* text, const PointerState* ptr)
{
    if (kb == NULL || !kb->visible) return;
    render_draw_rect_2d(0.0f, 0.0f, (float)VIRTUAL_WIDTH, (float)VIRTUAL_HEIGHT, 0.0f, 0.0f, 0.0f, 0.35f);
    // Opaque meadow under the card: the keys must read cleanly over whatever screen they cover.
    const UiRect panel = ui_keyboard_rect();
    render_draw_rect_2d(panel.x, panel.y, panel.w, panel.h, 0.72f, 0.93f, 0.32f, 1.0f);
    ui_draw_panel(panel);

    const UiRect line = ui_keyboard_text_rect();
    render_draw_rect_2d(line.x, line.y, line.w, line.h, 0.99f, 1.0f, 0.92f, 0.96f);
    draw_rect_border(line, 3.0f, 0.12f, 0.34f, 0.06f, 0.95f);
    char shown[64];
    snprintf(shown, sizeof(shown), "%s_", text ? text : "");
    draw_left_fit_rgba(shown, line.x + 18.0f, line.y + line.h * 0.5f, line.w - 36.0f, 42.0f, 0.0f, 0.0f, 0.0f, 1.0f);

    for (int k = 0; k < UI_KEYBOARD_KEY_COUNT; k++) {
        const UiButtonStyle style = ui_keyboard_key_is_ok(k) ? UI_BTN_PRIMARY : UI_BTN_NORMAL;
        ui_draw_button(ui_keyboard_key_rect(k), ui_keyboard_key_label(kb, k), 34.0f, style, kb->focus == k, 1, ptr);
    }
}

void ui_draw_tab_strip(
    const UiTabStripSpec* spec, const char* const* labels, int active_index, float font_size, int focused,
    const PointerState* ptr
)
{
    if (!spec || !labels || spec->count <= 0) return;

    for (int i = 0; i < spec->count; i++) {
        UiRect r = ui_tab_strip_item_rect(spec, i);
        int is_active = (i == active_index);
        UiButtonResult st = ui_button_interact(r, ptr, 1);

        if (is_active) {
            render_draw_rect_2d(r.x + 3.0f, r.y + 3.0f, r.w, r.h, 0.04f, 0.07f, 0.02f, 0.22f);
            render_draw_rect_2d(r.x, r.y, r.w, r.h, 0.11f, 0.17f, 0.08f, 0.95f);
            draw_rect_border(r, 2.5f, 0.05f, 0.08f, 0.03f, 0.98f);
            draw_centered_fit_rgba(
                labels[i], r.x + r.w * 0.5f, r.y + r.h * 0.5f, r.w - 18.0f, font_size, 0.94f, 0.99f, 0.80f, 1.0f
            );
            if (focused) ui_draw_focus_ring(r);
        } else if (st.pressed) {
            render_draw_rect_2d(r.x, r.y, r.w, r.h, 0.16f, 0.24f, 0.12f, 0.88f);
            draw_rect_border(r, 2.0f, 0.06f, 0.09f, 0.04f, 0.92f);
            draw_centered_fit_rgba(
                labels[i], r.x + r.w * 0.5f, r.y + r.h * 0.5f, r.w - 18.0f, font_size, 0.94f, 0.99f, 0.84f, 1.0f
            );
        } else if (st.hovered) {
            render_draw_rect_2d(r.x, r.y, r.w, r.h, 1.0f, 0.98f, 0.78f, 0.88f);
            draw_rect_border(r, 2.0f, 0.08f, 0.12f, 0.05f, 0.75f);
            draw_centered_fit_rgba(
                labels[i], r.x + r.w * 0.5f, r.y + r.h * 0.5f, r.w - 18.0f, font_size, 0.0f, 0.0f, 0.0f, 1.0f
            );
        } else {
            render_draw_rect_2d(r.x, r.y, r.w, r.h, 0.95f, 0.99f, 0.86f, 0.52f);
            draw_rect_border(r, 1.5f, 0.08f, 0.12f, 0.05f, 0.42f);
            draw_centered_fit_rgba(
                labels[i], r.x + r.w * 0.5f, r.y + r.h * 0.5f, r.w - 18.0f, font_size, 0.0f, 0.0f, 0.0f, 0.90f
            );
        }
    }
}

void ui_player_identity_rgba(TeamControlMode control, float out_rgba[4])
{
    if (!out_rgba) return;
    if (control == CONTROL_PLAYER_2) {
        // Warm amber-gold (high contrast against meadow lime, clay dirt, grass, and meter).
        out_rgba[0] = 0.94f;
        out_rgba[1] = 0.63f;
        out_rgba[2] = 0.09f;
        out_rgba[3] = 1.0f;
    } else if (control == CONTROL_PLAYER_1) {
        // Crisp cobalt-sky blue for Player 1.
        out_rgba[0] = 0.14f;
        out_rgba[1] = 0.52f;
        out_rgba[2] = 0.90f;
        out_rgba[3] = 1.0f;
    } else {
        out_rgba[0] = 0.11f;
        out_rgba[1] = 0.17f;
        out_rgba[2] = 0.08f;
        out_rgba[3] = 1.0f;
    }
}

void ui_draw_player_badge(UiRect r, TeamControlMode control, float font_size)
{
    if (control != CONTROL_PLAYER_1 && control != CONTROL_PLAYER_2) return;
    float c[4];
    ui_player_identity_rgba(control, c);
    render_draw_rect_2d(r.x, r.y, r.w, r.h, c[0], c[1], c[2], 0.98f);
    draw_rect_border(r, 2.0f, 0.06f, 0.10f, 0.04f, 0.92f);

    const char* label = i18n_get((control == CONTROL_PLAYER_1) ? STR_HUD_P1_SHORT : STR_HUD_P2_SHORT);
    if (control == CONTROL_PLAYER_1) {
        draw_centered_fit_rgba(
            label, r.x + r.w * 0.5f, r.y + r.h * 0.5f, r.w - 6.0f, font_size, 1.0f, 1.0f, 1.0f, 1.0f
        );
    } else {
        draw_centered_fit_rgba(
            label, r.x + r.w * 0.5f, r.y + r.h * 0.5f, r.w - 6.0f, font_size, 0.07f, 0.10f, 0.04f, 1.0f
        );
    }
}

void ui_draw_border_2d(UiRect r, float thickness, float r_col, float g_col, float b_col, float a_col)
{
    draw_rect_border(r, thickness, r_col, g_col, b_col, a_col);
}

void ui_draw_line_2d(float x0, float y0, float x1, float y1, float thickness, float r, float g, float b, float a)
{
    float dx = x1 - x0;
    float dy = y1 - y0;
    float len = sqrtf(dx * dx + dy * dy);
    if (len <= 1e-4f || thickness <= 0.0f) return;
    float nx = (-dy / len) * (thickness * 0.5f);
    float ny = (dx / len) * (thickness * 0.5f);
    render_draw_quad_2d(x0 + nx, y0 + ny, x1 + nx, y1 + ny, x1 - nx, y1 - ny, x0 - nx, y0 - ny, r, g, b, a);
}

void ui_draw_diamond_2d(float cx, float cy, float radius, float r, float g, float b, float a)
{
    if (radius <= 0.0f) return;
    render_draw_quad_2d(cx, cy - radius, cx - radius, cy, cx, cy + radius, cx + radius, cy, r, g, b, a);
}

// Five kites round the centre, each from the centre through the inner corner, the point and the next inner corner.
static void draw_star_shape(float cx, float cy, float outer, float r, float g, float b, float a)
{
    const float inner = outer * 0.42f;
    for (int i = 0; i < 5; i++) {
        const float tip = -0.5f * (float)PI + (float)i * 0.4f * (float)PI;
        const float left = tip - 0.2f * (float)PI;
        const float right = tip + 0.2f * (float)PI;
        render_draw_quad_2d(
            cx, cy, cx + inner * cosf(left), cy + inner * sinf(left), cx + outer * cosf(tip), cy + outer * sinf(tip),
            cx + inner * cosf(right), cy + inner * sinf(right), r, g, b, a
        );
    }
}

void ui_draw_star_2d(float cx, float cy, float radius)
{
    if (radius <= 0.0f) return;
    draw_star_shape(cx, cy + 1.0f, radius * 1.18f, 0.08f, 0.12f, 0.05f, 0.85f);
    draw_star_shape(cx, cy, radius, 0.98f, 0.80f, 0.22f, 1.0f);
}

float ui_draw_title_stars(float x, float cy, float radius, int titles)
{
    const int shown = (titles > 5) ? 5 : titles;
    const float step = radius * 2.3f;
    for (int i = 0; i < shown; i++) {
        ui_draw_star_2d(x + radius * 1.2f + (float)i * step, cy, radius);
    }
    return (shown > 0) ? (float)(shown - 1) * step + radius * 2.4f : 0.0f;
}
