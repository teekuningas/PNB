#include "touch_deck.h"

#include <math.h>
#include "render.h"
#include "ui_draw.h"

typedef struct {
    float r;
    float g;
    float b;
} Ink;

// Evening forest behind meadow lime: dark enough to read over sand and sky, thin enough to see them through it.
static const Ink SURFACE = {0.08f, 0.11f, 0.06f};
static const Ink LIME = {0.72f, 0.93f, 0.32f};
static const Ink PAPER = {0.93f, 0.96f, 0.90f};
#define SURFACE_ALPHA 0.58f
#define RIM 3.0f
// How much of itself a pad at rest shows: enough for a thumb to know its place, too little to ask for one.
#define REST_PRESENCE 0.38f

static UiRect grown(UiRect r, float by)
{
    return (UiRect){r.x - by, r.y - by, r.w + 2.0f * by, r.h + 2.0f * by};
}

// `presence` is how much of it shows: 1 for what can be pressed now.
static void draw_face_faint(UiRect r, int round, int held, float presence)
{
    const Ink body = held ? LIME : SURFACE;
    const float alpha = presence * (held ? 0.92f : SURFACE_ALPHA);
    const float rim = presence * 0.62f;
    if (round) {
        const float cx = r.x + 0.5f * r.w;
        const float cy = r.y + 0.5f * r.h;
        ui_draw_ring_2d(cx, cy, 0.5f * r.w - RIM, 0.5f * r.w, LIME.r, LIME.g, LIME.b, rim);
        ui_draw_ring_2d(cx, cy, 0.0f, 0.5f * r.w - RIM, body.r, body.g, body.b, alpha);
    } else {
        render_draw_rect_2d(r.x, r.y, r.w, r.h, body.r, body.g, body.b, alpha);
        ui_draw_border_2d(r, RIM - 1.0f, LIME.r, LIME.g, LIME.b, rim);
    }
}

static void draw_face(UiRect r, int round, int held)
{
    draw_face_faint(r, round, held, 1.0f);
}

static void draw_words(UiRect r, const char* words, UiTextSize size, int held)
{
    const Ink ink = held ? SURFACE : PAPER;
    ui_draw_words_fitted(words, r.x + 0.5f * r.w, r.y + 0.5f * r.h, r.w - 14.0f, size, ink.r, ink.g, ink.b, 1.0f);
}

// A chevron pointing left (-1) or right (+1).
static void draw_chevron(UiRect r, float way, int held)
{
    const Ink ink = held ? SURFACE : PAPER;
    const float cx = r.x + 0.5f * r.w;
    const float cy = r.y + 0.5f * r.h;
    const float reach = 0.18f * r.h;
    const float x0 = cx - 0.5f * way * reach;
    ui_draw_line_2d(x0, cy - reach, x0 + way * reach, cy, 5.0f, ink.r, ink.g, ink.b, 0.95f);
    ui_draw_line_2d(x0, cy + reach, x0 + way * reach, cy, 5.0f, ink.r, ink.g, ink.b, 0.95f);
}

static void draw_pause_sign(UiRect r, int held)
{
    const Ink ink = held ? SURFACE : PAPER;
    const float cx = r.x + 0.5f * r.w;
    const float h = 0.36f * r.h;
    const float y = r.y + 0.5f * (r.h - h);
    render_draw_rect_2d(cx - 11.0f, y, 7.0f, h, ink.r, ink.g, ink.b, 0.95f);
    render_draw_rect_2d(cx + 4.0f, y, 7.0f, h, ink.r, ink.g, ink.b, 0.95f);
}

// Four corners of a picture: outward to enter fullscreen, inward to leave it.
static void draw_fullscreen_sign(UiRect r, int held, int fullscreen_on)
{
    const Ink ink = held ? SURFACE : PAPER;
    const UiRect s = grown(r, -0.31f * r.w);
    const float arm = 0.34f * s.w;
    const float t = 4.0f;
    for (int corner = 0; corner < 4; corner++) {
        const int right = corner & 1;
        const int low = corner >> 1;
        if (!fullscreen_on) {
            const float x = right ? s.x + s.w - arm : s.x;
            const float y = low ? s.y + s.h - t : s.y;
            render_draw_rect_2d(x, y, arm, t, ink.r, ink.g, ink.b, 0.95f);
            render_draw_rect_2d(
                right ? s.x + s.w - t : s.x, low ? s.y + s.h - arm : s.y, t, arm, ink.r, ink.g, ink.b, 0.95f
            );
        } else {
            // Inward corner brackets: each vertex sits one arm-length in from the outer corner.
            const float vx = right ? s.x + s.w - arm : s.x + arm;
            const float vy = low ? s.y + s.h - arm : s.y + arm;
            const float hx = right ? vx : s.x;
            const float hy = low ? vy : vy - t;
            const float wx = right ? vx : vx - t;
            const float wy = low ? vy : s.y;
            render_draw_rect_2d(hx, hy, arm, t, ink.r, ink.g, ink.b, 0.95f);
            render_draw_rect_2d(wx, wy, t, arm, ink.r, ink.g, ink.b, 0.95f);
        }
    }
}

void touch_deck_draw_fullscreen_button(UiRect r, int held, int fullscreen_on, float nudge)
{
    ui_audit_control(r, "deck fullscreen");
    draw_face(r, 0, held);
    if (nudge > 0.0f) ui_draw_border_2d(grown(r, 4.0f), 5.0f, LIME.r, LIME.g, LIME.b, nudge);
    draw_fullscreen_sign(r, held, fullscreen_on);
}

// The pad's dark face and an arrowhead at its rim each way, lit where the finger points. The HUD marks on it, faintly,
// the base each direction means; the bases and the runners themselves are on the HUD's own map, clear of the thumb.
static void draw_pad(UiRect r, const TouchDeck* held, float presence)
{
    draw_face_faint(r, 1, 0, presence);
    static const struct {
        int key;
        float x;
        float y;
    } WAYS[4] = {{KEY_UP, 0.0f, -1.0f}, {KEY_DOWN, 0.0f, 1.0f}, {KEY_LEFT, -1.0f, 0.0f}, {KEY_RIGHT, 1.0f, 0.0f}};
    const float radius = 0.5f * r.w;
    const float cx = r.x + radius;
    const float cy = r.y + radius;
    for (int i = 0; i < 4; i++) {
        const int lit = touch_deck_pad_points(held, WAYS[i].key);
        const float wx = WAYS[i].x;
        const float wy = WAYS[i].y;
        if (lit) {
            const float at = 0.62f * radius;
            ui_draw_ring_2d(cx + wx * at, cy + wy * at, 0.0f, 0.34f * radius, LIME.r, LIME.g, LIME.b, 0.55f);
        }
        const float tip = 0.93f * radius;
        const float back = 0.82f * radius;
        const float half = 0.11f * radius;
        const float bx = cx + wx * back;
        const float by = cy + wy * back;
        const Ink ink = lit ? LIME : PAPER;
        render_draw_quad_2d(
            cx + wx * tip, cy + wy * tip, bx - wy * half, by + wx * half, bx, by, bx + wy * half, by - wx * half, ink.r,
            ink.g, ink.b, presence * (lit ? 1.0f : 0.70f)
        );
    }
}

void touch_deck_draw(const DeckPicture* deck, const UiFrame* ui, int fullscreen_on, float nudge, Language lang)
{
    // What tools call the controls that wear a sign instead of a word.
    static const char* const SIGNED[DECK_CONTROL_COUNT] = {
        [DECK_PAD] = "deck pad",     [DECK_AIM_LEFT] = "deck aim left",     [DECK_AIM_RIGHT] = "deck aim right",
        [DECK_PAUSE] = "deck pause", [DECK_FULLSCREEN] = "deck fullscreen",
    };
    const UiTextSize words = ui_text_size(&ui->metrics, UI_TEXT_BODY, 26.0f);
    if (deck->offer.shown[DECK_AIM_LEFT]) {
        const UiRect r = deck->layout.aim_caption;
        render_draw_rect_2d(r.x, r.y, r.w, r.h, SURFACE.r, SURFACE.g, SURFACE.b, SURFACE_ALPHA);
        draw_words(r, i18n_get(lang, STR_DECK_AIM), ui_text_size(&ui->metrics, UI_TEXT_CAPTION, 18.0f), 0);
    }
    if (deck->offer.pad_rests) draw_pad(deck->layout.control[DECK_PAD], &deck->held, REST_PRESENCE);
    for (int c = DECK_NONE + 1; c < DECK_CONTROL_COUNT; c++) {
        if (!deck->offer.shown[c]) continue;
        const UiRect r = deck->layout.control[c];
        const int held = touch_deck_holds(&deck->held, (DeckControl)c);
        const StringId label = deck->offer.label[c];
        ui_audit_control(r, label != STR_COUNT ? i18n_get(lang, label) : SIGNED[c]);
        switch ((DeckControl)c) {
        case DECK_PAD:
            draw_pad(r, &deck->held, 1.0f);
            break;
        case DECK_ACTION:
        case DECK_SKIP:
        case DECK_SECOND:
            draw_face(r, 1, held);
            draw_words(r, i18n_get(lang, label), words, held);
            break;
        case DECK_AIM_LEFT:
        case DECK_AIM_RIGHT:
            draw_face(r, 0, held);
            draw_chevron(r, c == DECK_AIM_LEFT ? -1.0f : 1.0f, held);
            break;
        case DECK_PAUSE:
            draw_face(r, 0, held);
            draw_pause_sign(r, held);
            break;
        case DECK_FULLSCREEN:
            draw_face(r, 0, held);
            if (nudge > 0.0f) ui_draw_border_2d(grown(r, 4.0f), 5.0f, LIME.r, LIME.g, LIME.b, nudge);
            draw_fullscreen_sign(r, held, fullscreen_on);
            break;
        case DECK_NONE:
        case DECK_CONTROL_COUNT:
            break;
        }
    }
}
