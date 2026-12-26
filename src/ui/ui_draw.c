#include "ui_draw.h"

#include <math.h>
#include <stdio.h>
#include <string.h>
#include "season.h"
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

static UiTargetAudit target_audit;
// While the on-screen keyboard draws its keys: a key keeps a finger's height, and eleven share a row's width as on a
// phone's own keyboard, so the audit measures a key by its height.
static int auditing_keys;

void ui_target_audit_reset(void)
{
    target_audit.drawn = 0;
    target_audit.smallest = 0.0f;
    target_audit.listed = 0;
}

const UiTargetAudit* ui_target_audit(void)
{
    return &target_audit;
}

int ui_target_find(const char* label, UiRect* out)
{
    for (int i = 0; i < target_audit.listed; i++) {
        if (strcmp(target_audit.controls[i].label, label) == 0) {
            *out = target_audit.controls[i].rect;
            return 1;
        }
    }
    return 0;
}

// A control in a scrolling pane is drawn under the pane's clip: the audit lists only what shows of it, where a finger
// can press it, and only one wholly in view is measured, as a part scrolled away is no smaller a target.
void ui_audit_control(UiRect r, const char* label)
{
    UiRect shown = r;
    ScreenRect clip;
    if (render_scissor_2d(&clip)) {
        const float x0 = fmaxf(r.x, clip.x), y0 = fmaxf(r.y, clip.y);
        const float x1 = fminf(r.x + r.w, clip.x + clip.w), y1 = fminf(r.y + r.h, clip.y + clip.h);
        if (x1 - x0 < 1.0f || y1 - y0 < 1.0f) return;
        shown = (UiRect){x0, y0, x1 - x0, y1 - y0};
    }
    if (shown.w >= r.w - 0.01f && shown.h >= r.h - 0.01f) {
        const float side = auditing_keys ? r.h : (r.w < r.h ? r.w : r.h);
        if (target_audit.drawn == 0 || side < target_audit.smallest) target_audit.smallest = side;
        target_audit.drawn++;
    }
    if (target_audit.listed < UI_AUDIT_CONTROLS_MAX) {
        UiAuditedControl* control = &target_audit.controls[target_audit.listed++];
        control->rect = shown;
        snprintf(control->label, sizeof(control->label), "%s", label ? label : "");
    }
}

// Text too wide for `max_w` shrinks to fit, down to its floor (or 16 units fallback).
UiTextSize ui_words_size(const char* text, float max_w, UiTextSize size)
{
    const unsigned int len = (unsigned int)strlen(text);
    return ui_text_fitted(
        size, font_atlas_fit_size(get_font_atlas(), text, len, max_w, size.units, ui_text_least(size, 16.0f))
    );
}

// And what still does not fit is cut short with dots.
void ui_draw_words_fitted(
    const char* text, float cx, float cy, float max_w, UiTextSize size, float r, float g, float b, float a
)
{
    if (!text || text[0] == '\0') return;
    unsigned int len = (unsigned int)strlen(text);
    const UiTextSize fitted = ui_words_size(text, max_w, size);
    const float w = get_text_width_2d(text, len, fitted);
    const float x = cx - 0.5f * (w < max_w ? w : max_w);
    print_text_2d_ellipsized_rgba(text, len, x, cy - fitted.units * 0.5f, max_w, fitted, r, g, b, a);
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

void ui_draw_veil(const ScreenGeometry* screen, float alpha)
{
    const UiRect all = screen->frame;
    render_draw_rect_2d(all.x, all.y, all.w, all.h, 0.0f, 0.0f, 0.0f, alpha);
    font_audit_reset();
    ui_target_audit_reset();
}

void ui_draw_focus_ring(UiRect r)
{
    // Deep forest ink outside, a sunlit line inside: legible on cream panels and on any kit colour.
    UiRect outer = {r.x - 5.0f, r.y - 5.0f, r.w + 10.0f, r.h + 10.0f};
    UiRect inner = {r.x - 2.0f, r.y - 2.0f, r.w + 4.0f, r.h + 4.0f};
    draw_rect_border(outer, 3.0f, 0.07f, 0.11f, 0.04f, 0.92f);
    draw_rect_border(inner, 2.0f, 0.98f, 0.90f, 0.42f, 0.96f);
}

int ui_draw_row_bg(UiRect r, const char* label, int focused, int marked, int hovered, int pressed, int disabled)
{
    if (!disabled) ui_audit_control(r, label);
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
    UiRect r, const char* label, UiTextSize font_size, UiButtonStyle style, int focused, int enabled,
    const PointerState* ptr
)
{
    if (enabled && style != UI_BTN_NORMAL) ui_audit_control(r, label); // a normal button's row audits itself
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
        int light_ink = ui_draw_row_bg(r, label, focused, 0, st.hovered, st.pressed, !enabled);
        if (light_ink) {
            tr = 0.95f;
            tg = 0.99f;
            tb = 0.86f;
        }
    }

    const float inset = (r.w >= 110.0f) ? UI_BUTTON_TEXT_INSET : (r.w > 24.0f ? 10.0f : 4.0f);
    ui_draw_words_fitted(label, r.x + r.w * 0.5f, r.y + r.h * 0.5f, r.w - inset, font_size, tr, tg, tb, ta);
    // Focus wears one mark on every control, whatever its style, so the arrows' position is never a guess.
    if (focused && enabled) ui_draw_focus_ring(r);
}

void ui_draw_back_button(const PointerState* ptr, const UiFrame* ui, Language lang)
{
    ui_draw_button(
        ui_back_button_rect(ui), i18n_get(lang, STR_UI_BACK), ui_text(&ui->metrics, UI_TEXT_BODY), UI_BTN_SUBTLE, 0, 1,
        ptr
    );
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

void ui_draw_words_left(const char* text, float x, float cy, float max_w, UiTextSize size, int light)
{
    if (!text || text[0] == '\0' || max_w <= 0.0f) return;
    const unsigned int len = (unsigned int)strlen(text);
    const UiTextSize fitted = ui_text_fitted(
        size, font_atlas_fit_size(get_font_atlas(), text, len, max_w, size.units, ui_text_least(size, 16.0f))
    );
    const float y = cy - 0.5f * fitted.units;
    if (light) {
        print_text_2d_ellipsized_rgba(text, len, x, y, max_w, fitted, 0.95f, 0.99f, 0.86f, 1.0f);
    } else {
        print_text_2d_ellipsized_rgba(text, len, x, y, max_w, fitted, 0.0f, 0.0f, 0.0f, 1.0f);
    }
}

void ui_draw_words_right(const char* text, float right_x, float cy, float max_w, UiTextSize size, int light)
{
    if (!text || text[0] == '\0' || max_w <= 0.0f) return;
    const unsigned int len = (unsigned int)strlen(text);
    const UiTextSize fitted = ui_text_fitted(
        size, font_atlas_fit_size(get_font_atlas(), text, len, max_w, size.units, ui_text_least(size, 16.0f))
    );
    float w = font_atlas_measure_width(get_font_atlas(), text, len, fitted.units);
    if (w > max_w) w = max_w;
    const float y = cy - 0.5f * fitted.units;
    if (light) {
        print_text_2d_ellipsized_rgba(text, len, right_x - w, y, max_w, fitted, 0.95f, 0.99f, 0.86f, 1.0f);
    } else {
        print_text_2d_ellipsized_rgba(text, len, right_x - w, y, max_w, fitted, 0.0f, 0.0f, 0.0f, 1.0f);
    }
}

void ui_draw_club_pairing(
    UiRect r, const TeamData* club_a, const TeamData* club_b, const char* middle, const UiMetrics* metrics,
    int highlight
)
{
    if (r.w <= 8.0f || r.h <= 8.0f) return;
    render_draw_rect_2d(
        r.x, r.y, r.w, r.h, highlight ? 0.99f : 0.93f, highlight ? 0.97f : 0.97f, highlight ? 0.78f : 0.85f, 0.92f
    );
    draw_rect_border(r, highlight ? 2.5f : 1.5f, 0.08f, 0.12f, 0.05f, highlight ? 0.78f : 0.42f);

    const UiTextSize name_sz = ui_text(metrics, UI_TEXT_LABEL);
    const UiTextSize mid_sz = ui_text(metrics, UI_TEXT_LABEL);
    const UiRect inner = ui_inset(r, 12.0f);
    const char* name_a = club_a ? club_a->name : "";
    const char* name_b = club_b ? club_b->name : "";
    const char* mid = middle ? middle : "";
    const float mid_need =
        mid[0] != '\0'
            ? (font_atlas_measure_width(get_font_atlas(), mid, (unsigned int)strlen(mid), mid_sz.units) + 20.0f)
            : 0.0f;

    const float swatch_w = 24.0f;
    const float swatch_gap = 10.0f;
    // Stay on one line when both clubs keep comfortable room on either side of the middle scoreline.
    const int one_line = (inner.w - mid_need >= 2.0f * (swatch_w + swatch_gap + 150.0f));

    if (one_line) {
        const float cy = inner.y + 0.5f * inner.h;
        const float swatch_h = inner.h < 38.0f ? inner.h : 38.0f;
        const float mid_w = mid_need > 60.0f ? mid_need : 60.0f;
        const float side_w = 0.5f * (inner.w - mid_w) - 8.0f;
        const float text_w = side_w - swatch_w - swatch_gap;

        if (club_a) {
            ui_draw_kit_swatch((UiRect){inner.x, cy - 0.5f * swatch_h, swatch_w, swatch_h}, &club_a->kit);
            ui_draw_words_left(name_a, inner.x + swatch_w + swatch_gap, cy, text_w, name_sz, 0);
        }
        if (mid[0] != '\0') {
            ui_draw_words_fitted(mid, inner.x + 0.5f * inner.w, cy, mid_w, mid_sz, 0.06f, 0.10f, 0.04f, 1.0f);
        }
        if (club_b) {
            const float sb_x = inner.x + inner.w - swatch_w;
            ui_draw_kit_swatch((UiRect){sb_x, cy - 0.5f * swatch_h, swatch_w, swatch_h}, &club_b->kit);
            ui_draw_words_right(name_b, sb_x - swatch_gap, cy, text_w, name_sz, 0);
        }
        return;
    }

    // Two lines: clubs across the top, scoreline centred underneath.
    const float top_cy = inner.y + 0.5f * name_sz.units + 2.0f;
    const float bot_cy = inner.y + inner.h - 0.5f * mid_sz.units - 2.0f;
    const float swatch_h = name_sz.units < 30.0f ? name_sz.units : 30.0f;
    const float dash_w = 24.0f;
    const float side_w = 0.5f * (inner.w - dash_w) - 4.0f;
    const float text_w = side_w - swatch_w - swatch_gap;

    if (club_a) {
        ui_draw_kit_swatch((UiRect){inner.x, top_cy - 0.5f * swatch_h, swatch_w, swatch_h}, &club_a->kit);
        ui_draw_words_left(name_a, inner.x + swatch_w + swatch_gap, top_cy, text_w, name_sz, 0);
    }
    ui_draw_words_fitted("-", inner.x + 0.5f * inner.w, top_cy, dash_w, name_sz, 0.08f, 0.12f, 0.05f, 0.65f);
    if (club_b) {
        const float sb_x = inner.x + inner.w - swatch_w;
        ui_draw_kit_swatch((UiRect){sb_x, top_cy - 0.5f * swatch_h, swatch_w, swatch_h}, &club_b->kit);
        ui_draw_words_right(name_b, sb_x - swatch_gap, top_cy, text_w, name_sz, 0);
    }
    if (mid[0] != '\0') {
        ui_draw_words_fitted(
            mid, inner.x + 0.5f * inner.w, bot_cy, inner.w, ui_text(metrics, UI_TEXT_CAPTION), 0.06f, 0.10f, 0.04f,
            0.90f
        );
    }
}

float ui_rating_number_width(UiTextSize size, int decimals)
{
    return size.units * (decimals > 0 ? 1.7f : 0.95f);
}

void ui_draw_rating(UiRect cell, float value, int decimals, int is_power, UiTextSize size, int light)
{
    const float bar_h = 14.0f;
    char number[16];
    snprintf(number, sizeof(number), "%.*f", decimals, (double)value);
    const float number_w = ui_rating_number_width(size, decimals);
    const float cy = cell.y + 0.5f * cell.h;
    ui_draw_words_left(number, cell.x, cy, number_w, size, light);
    if (cell.w - number_w < 0.5f * size.units) return;
    ui_draw_rating_bar(cell.x + number_w, cy - 0.5f * bar_h, cell.w - number_w, bar_h, value, 5.0f, is_power);
}

// A row this wide has room for the club's two ratings beside its name.
#define TEAM_ROW_WITH_RATINGS 430.0f

void ui_draw_team_list(
    const UiScrollListSpec* spec, const UiScrollState* scroll, const TeamData* teams, int selected,
    const UiMetrics* metrics, const PointerState* ptr, const ScreenGeometry* screen
)
{
    if (!spec || !teams || spec->item_count <= 0) return;

    const PointerState* list_ptr =
        (ptr && ptr->active && ui_rect_contains(spec->viewport, ptr->x, ptr->y)) ? ptr : NULL;
    const UiTextSize name_size = ui_text(metrics, UI_TEXT_LABEL);
    const UiTextSize number_size = ui_text(metrics, UI_TEXT_CAPTION);
    const float pad = 14.0f;
    const float swatch = 26.0f;

    render_set_scissor_2d(screen, spec->viewport.x, spec->viewport.y, spec->viewport.w, spec->viewport.h);
    for (int i = 0; i < spec->item_count; i++) {
        const UiRect row = ui_scroll_list_row_rect(spec, scroll, i);
        if (row.y + row.h < spec->viewport.y || row.y > spec->viewport.y + spec->viewport.h) continue;
        const UiButtonResult st = ui_button_interact(row, list_ptr, 1);
        const int light = ui_draw_row_bg(row, teams[i].name, 0, selected == i, st.hovered, st.pressed, 0);

        UiRect rest = {row.x + pad, row.y, row.w - 2.0f * pad, row.h};
        if (row.w >= TEAM_ROW_WITH_RATINGS) {
            float avg_speed = 0.0f;
            float avg_power = 0.0f;
            season_team_stat_averages(&teams[i], &avg_speed, &avg_power);
            const float cell_w = 0.17f * row.w;
            const UiCut power = ui_cut_right(rest, cell_w, pad);
            const UiCut speed = ui_cut_right(power.rest, cell_w, pad);
            ui_draw_rating(speed.strip, avg_speed, 1, 0, number_size, light);
            ui_draw_rating(power.strip, avg_power, 1, 1, number_size, light);
            rest = speed.rest;
        }
        const UiCut kit = ui_cut_left(rest, swatch, 0.8f * pad);
        ui_draw_kit_swatch((UiRect){kit.strip.x, row.y + 0.5f * (row.h - swatch), swatch, swatch}, &teams[i].kit);
        ui_draw_words_left(teams[i].name, kit.rest.x, row.y + 0.5f * row.h, kit.rest.w, name_size, light);
    }
    render_clear_scissor_2d();

    ui_draw_scrollbar(spec->viewport, ui_scroll_list_content_height(spec), spec->scrollbar_w, scroll, ptr);
}

void ui_draw_heading(UiRect r, const char* title, const char* subtitle, const UiMetrics* metrics)
{
    // A heading's size, let down as far as a label's before it is cut: one long title is no reason to move them all.
    const UiTextSize title_size = ui_text_size(metrics, UI_TEXT_LABEL, ui_text(metrics, UI_TEXT_HEADING).units);
    const UiTextSize subtitle_size = ui_text(metrics, UI_TEXT_CAPTION);
    const float between = subtitle ? 5.0f : 0.0f;
    const float h = title_size.units + between + (subtitle ? subtitle_size.units : 0.0f);
    const float top = r.y + 0.5f * (r.h - h);
    ui_draw_words_left(title, r.x, top + 0.5f * title_size.units, r.w, title_size, 0);
    if (subtitle) ui_draw_words_left(subtitle, r.x, top + h - 0.5f * subtitle_size.units, r.w, subtitle_size, 0);
}

void ui_draw_choice_label(UiRect r, const char* label, const char* note, const UiMetrics* metrics)
{
    const UiTextSize label_size = ui_text(metrics, UI_TEXT_LABEL);
    if (!note || note[0] == '\0') {
        ui_draw_words_left(label, r.x, r.y + 0.5f * r.h, r.w, label_size, 0);
        return;
    }
    const UiTextSize note_size = ui_text(metrics, UI_TEXT_CAPTION);
    const float between = 4.0f;
    const float h = label_size.units + between + note_size.units;
    const float top = r.y + 0.5f * (r.h - h);
    ui_draw_words_left(label, r.x, top + 0.5f * label_size.units, r.w, label_size, 0);
    ui_draw_words_left(note, r.x, top + h - 0.5f * note_size.units, r.w, note_size, 0);
}

#define HINT_LINE_STEP 1.12f

void ui_draw_hint(UiRect r, const char* text, const UiMetrics* metrics)
{
    enum { MOST_LINES = 4 };
    if (!text || r.w <= 0.0f || r.h <= 0.0f) return;
    // At its size, or let down to its floor where that is what it takes.
    UiTextSize size = ui_text(metrics, UI_TEXT_CAPTION);
    TextLine lines[MOST_LINES];
    int count = text_layout_wrap(get_font_atlas(), text, r.w, size.units, lines, MOST_LINES);
    if ((float)count * HINT_LINE_STEP * size.units > r.h) {
        size = ui_text_fitted(size, size.least);
        count = text_layout_wrap(get_font_atlas(), text, r.w, size.units, lines, MOST_LINES);
    }
    const float step = HINT_LINE_STEP * size.units;
    if ((float)count * step > r.h) return;
    const float y = r.y + 0.5f * (r.h - (float)count * step);
    for (int i = 0; i < count; i++) {
        print_text_2d_rgba(
            text + lines[i].start, lines[i].length, r.x, y + (float)i * step, size, 0.0f, 0.0f, 0.0f, 0.86f
        );
    }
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

void ui_draw_keyboard(
    const UiKeyboard* kb, const char* text, const PointerState* ptr, const UiFrame* ui, const ScreenGeometry* screen,
    Language lang
)
{
    if (kb == NULL || ui == NULL) return;
    ui_draw_veil(screen, 0.35f);
    const UiKeyboardLayout layout = ui_keyboard_layout(ui);
    // Opaque meadow under the card: the keys must read cleanly over whatever screen they cover.
    const UiRect panel = layout.panel;
    render_draw_rect_2d(panel.x, panel.y, panel.w, panel.h, 0.72f, 0.93f, 0.32f, 1.0f);
    ui_draw_panel(panel);

    const UiRect line = layout.text;
    render_draw_rect_2d(line.x, line.y, line.w, line.h, 0.99f, 1.0f, 0.92f, 0.96f);
    draw_rect_border(line, 3.0f, 0.12f, 0.34f, 0.06f, 0.95f);
    char shown[ROSTER_NAME_UTF8_BYTES + 1];
    snprintf(shown, sizeof(shown), "%s_", text ? text : "");
    const float cy = line.y + line.h * 0.5f;
    ui_draw_words_left(shown, line.x + 14.0f, cy, line.w - 28.0f, ui_text(&ui->metrics, UI_TEXT_BODY), 0);

    const UiTextSize key_text = ui_text(&ui->metrics, UI_TEXT_LABEL);
    auditing_keys = 1;
    for (int k = 0; k < UI_KEYBOARD_KEY_COUNT; k++) {
        const UiButtonStyle style = ui_keyboard_key_is_ok(k) ? UI_BTN_PRIMARY : UI_BTN_NORMAL;
        ui_draw_button(layout.key[k], ui_keyboard_key_label(kb, k, lang), key_text, style, kb->focus == k, 1, ptr);
    }
    auditing_keys = 0;
}

#define TAB_WORDS_INSET 18.0f

void ui_draw_tab_strip(
    const UiTabStripSpec* spec, const char* const* labels, int active_index, UiTextSize font_size, int focused,
    const PointerState* ptr
)
{
    if (!spec || !labels || spec->count <= 0) return;

    // One size for the whole strip: the longest word's.
    float units = font_size.units;
    for (int i = 0; i < spec->count; i++) {
        const float room = ui_tab_strip_item_rect(spec, i).w - TAB_WORDS_INSET;
        const unsigned int len = (unsigned int)strlen(labels[i]);
        units = font_atlas_fit_size(get_font_atlas(), labels[i], len, room, units, ui_text_least(font_size, 16.0f));
    }
    font_size = ui_text_fitted(font_size, units);

    for (int i = 0; i < spec->count; i++) {
        UiRect r = ui_tab_strip_item_rect(spec, i);
        ui_audit_control(r, labels[i]);
        int is_active = (i == active_index);
        UiButtonResult st = ui_button_interact(r, ptr, 1);

        if (is_active) {
            render_draw_rect_2d(r.x + 3.0f, r.y + 3.0f, r.w, r.h, 0.04f, 0.07f, 0.02f, 0.22f);
            render_draw_rect_2d(r.x, r.y, r.w, r.h, 0.11f, 0.17f, 0.08f, 0.95f);
            draw_rect_border(r, 2.5f, 0.05f, 0.08f, 0.03f, 0.98f);
            ui_draw_words_fitted(
                labels[i], r.x + r.w * 0.5f, r.y + r.h * 0.5f, r.w - TAB_WORDS_INSET, font_size, 0.94f, 0.99f, 0.80f,
                1.0f
            );
            if (focused) ui_draw_focus_ring(r);
        } else if (st.pressed) {
            render_draw_rect_2d(r.x, r.y, r.w, r.h, 0.16f, 0.24f, 0.12f, 0.88f);
            draw_rect_border(r, 2.0f, 0.06f, 0.09f, 0.04f, 0.92f);
            ui_draw_words_fitted(
                labels[i], r.x + r.w * 0.5f, r.y + r.h * 0.5f, r.w - TAB_WORDS_INSET, font_size, 0.94f, 0.99f, 0.84f,
                1.0f
            );
        } else if (st.hovered) {
            render_draw_rect_2d(r.x, r.y, r.w, r.h, 1.0f, 0.98f, 0.78f, 0.88f);
            draw_rect_border(r, 2.0f, 0.08f, 0.12f, 0.05f, 0.75f);
            ui_draw_words_fitted(
                labels[i], r.x + r.w * 0.5f, r.y + r.h * 0.5f, r.w - TAB_WORDS_INSET, font_size, 0.0f, 0.0f, 0.0f, 1.0f
            );
        } else {
            render_draw_rect_2d(r.x, r.y, r.w, r.h, 0.95f, 0.99f, 0.86f, 0.52f);
            draw_rect_border(r, 1.5f, 0.08f, 0.12f, 0.05f, 0.42f);
            ui_draw_words_fitted(
                labels[i], r.x + r.w * 0.5f, r.y + r.h * 0.5f, r.w - TAB_WORDS_INSET, font_size, 0.0f, 0.0f, 0.0f, 0.90f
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

void ui_draw_player_badge(UiRect r, TeamControlMode control, UiTextSize font_size, Language lang)
{
    if (control != CONTROL_PLAYER_1 && control != CONTROL_PLAYER_2) return;
    float c[4];
    ui_player_identity_rgba(control, c);
    render_draw_rect_2d(r.x, r.y, r.w, r.h, c[0], c[1], c[2], 0.98f);
    draw_rect_border(r, 2.0f, 0.06f, 0.10f, 0.04f, 0.92f);

    const char* label = i18n_get(lang, (control == CONTROL_PLAYER_1) ? STR_HUD_P1_SHORT : STR_HUD_P2_SHORT);
    if (control == CONTROL_PLAYER_1) {
        ui_draw_words_fitted(label, r.x + r.w * 0.5f, r.y + r.h * 0.5f, r.w, font_size, 1.0f, 1.0f, 1.0f, 1.0f);
    } else {
        ui_draw_words_fitted(label, r.x + r.w * 0.5f, r.y + r.h * 0.5f, r.w, font_size, 0.07f, 0.10f, 0.04f, 1.0f);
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

void ui_draw_ring_2d(float cx, float cy, float inner, float outer, float r, float g, float b, float a)
{
    enum { STEPS = 36 };
    float c0 = 1.0f;
    float s0 = 0.0f;
    for (int i = 1; i <= STEPS; i++) {
        const float angle = 2.0f * (float)PI * (float)i / (float)STEPS;
        const float c1 = cosf(angle);
        const float s1 = sinf(angle);
        render_draw_quad_2d(
            cx + inner * c0, cy + inner * s0, cx + inner * c1, cy + inner * s1, cx + outer * c1, cy + outer * s1,
            cx + outer * c0, cy + outer * s0, r, g, b, a
        );
        c0 = c1;
        s0 = s1;
    }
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
