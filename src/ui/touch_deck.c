#include "touch_deck.h"

#include <math.h>
#include <string.h>

// Sizes in units of the readable frame, where a finger's 44 reference pixels are 64: shares of the picture's shorter
// side, held between the least a thumb finds and the most it spans.
#define PAD_SHARE 0.40f
#define PAD_LEAST 210.0f
#define PAD_MOST 270.0f
#define ACTION_SHARE 0.205f
#define ACTION_LEAST 112.0f
#define ACTION_MOST 140.0f
#define SECOND_OF_ACTION 0.84f
#define AIM_W 100.0f
#define AIM_H 68.0f
#define AIM_CAPTION 30.0f
#define CORNER_BUTTON 68.0f
#define DECK_GAP 20.0f
// The action stands this much higher than its neighbour, as a thumb's arc does.
#define ACTION_RISE 22.0f
// The least room between the thumbs worth standing anything in.
#define MIDDLE_LEAST 380.0f

// A card narrower than this beside the corner buttons goes beneath them.
#define CARD_BESIDE_LEAST 760.0f

// The middle of the pad gives no direction, out to this share of its radius.
#define PAD_REST 0.16f
// A finger beside a control still means it, this many units out.
#define DECK_SLACK 12.0f
// tan(22.5 degrees): eight directions share the circle evenly.
#define EIGHTH 0.41421356f

#define KEY_BIT(key) (1u << (key))

static float clamped(float v, float least, float most)
{
    return v < least ? least : (v > most ? most : v);
}

DeckOffer touch_deck_offer(AppUiContext context, int fullscreen_available)
{
    DeckOffer offer = {{0}, {0}, 0};
    for (int c = 0; c < DECK_CONTROL_COUNT; c++)
        offer.label[c] = STR_COUNT;

    StringId action = STR_COUNT;
    StringId second = STR_COUNT;
    switch (context) {
    case APP_UI_CTX_MENU:
    case APP_UI_CTX_HUTUNKEITTO_GRIP:
    case APP_UI_CTX_HUTUNKEITTO_CHOICE:
    case APP_UI_CTX_PAUSED:
        return offer; // the screen's own buttons are under the finger already
    case APP_UI_CTX_WATCHING:
        break;
    case APP_UI_CTX_RETURN:
        offer.shown[DECK_SKIP] = 1;
        offer.label[DECK_SKIP] = STR_HUD_SKIP_RETURN;
        break;
    case APP_UI_CTX_BATTING:
        action = STR_DECK_SWING;
        second = STR_DECK_CANCEL;
        offer.shown[DECK_AIM_LEFT] = 1;
        offer.shown[DECK_AIM_RIGHT] = 1;
        break;
    case APP_UI_CTX_BATTING_SELECT:
        action = STR_HUD_OFFER_SELECT;
        second = STR_HUD_OFFER_NEXT;
        break;
    case APP_UI_CTX_BATTING_WALK:
        action = STR_HUD_OFFER_TAKE;
        second = STR_HUD_OFFER_DECLINE;
        break;
    case APP_UI_CTX_FIELDING_PITCH:
        action = STR_DECK_PITCH;
        break;
    case APP_UI_CTX_FIELDING_THROW:
        action = STR_DECK_THROW;
        offer.eight_way = 1;
        break;
    case APP_UI_CTX_FIELDING_DROP:
        action = STR_DECK_DROP;
        offer.eight_way = 1;
        break;
    case APP_UI_CTX_FIELDING_CHASE:
        action = STR_DECK_SWITCH;
        offer.eight_way = 1;
        break;
    }
    offer.shown[DECK_PAD] = action != STR_COUNT;
    offer.shown[DECK_ACTION] = action != STR_COUNT;
    offer.label[DECK_ACTION] = action;
    offer.shown[DECK_SECOND] = second != STR_COUNT;
    offer.label[DECK_SECOND] = second;
    offer.shown[DECK_PAUSE] = 1;
    offer.shown[DECK_FULLSCREEN] = fullscreen_available ? 1 : 0;
    return offer;
}

float touch_deck_nudge(double seconds)
{
    const double first = 5.0;
    const double every = 30.0;
    const double pulse = 1.2;
    if (seconds < first) return 0.0f;
    const double at = fmod(seconds - first, every);
    if (at >= 2.0 * pulse) return 0.0f;
    return (float)(0.5 - 0.5 * cos(2.0 * 3.14159265358979323846 * at / pulse));
}

int touch_deck_is_empty(const DeckOffer* offer)
{
    for (int c = 0; c < DECK_CONTROL_COUNT; c++) {
        if (offer->shown[c]) return 0;
    }
    return 1;
}

DeckLayout touch_deck_layout(const UiFrame* ui, int fullscreen_available)
{
    const UiRect safe = ui->safe;
    const float shorter = safe.w < safe.h ? safe.w : safe.h;
    const float pad = clamped(shorter * PAD_SHARE, PAD_LEAST, PAD_MOST);
    const float action = clamped(shorter * ACTION_SHARE, ACTION_LEAST, ACTION_MOST);
    const float second = action * SECOND_OF_ACTION;
    const float gap = DECK_GAP;
    const float right = safe.x + safe.w - gap;
    const float bottom = safe.y + safe.h - gap;

    DeckLayout layout;
    memset(&layout, 0, sizeof(layout));
    layout.gap = gap;
    UiRect* at = layout.control;
    at[DECK_PAD] = (UiRect){safe.x + gap, bottom - pad, pad, pad};

    const float cluster_w = second + 0.6f * gap + action;
    const float cluster_x = right - cluster_w;
    at[DECK_ACTION] = (UiRect){right - action, bottom - ACTION_RISE - action, action, action};
    at[DECK_SKIP] = at[DECK_ACTION];
    at[DECK_SECOND] = (UiRect){cluster_x, bottom - second, second, second};

    const float aim_gap = cluster_w - 2.0f * AIM_W;
    const float aim_y = at[DECK_ACTION].y - 0.8f * gap - AIM_H;
    at[DECK_AIM_LEFT] = (UiRect){cluster_x, aim_y, AIM_W, AIM_H};
    at[DECK_AIM_RIGHT] = (UiRect){cluster_x + AIM_W + aim_gap, aim_y, AIM_W, AIM_H};

    at[DECK_PAUSE] = (UiRect){right - CORNER_BUTTON, safe.y + 0.8f * gap, CORNER_BUTTON, CORNER_BUTTON};
    at[DECK_FULLSCREEN] = at[DECK_PAUSE];
    if (fullscreen_available) at[DECK_PAUSE].x -= CORNER_BUTTON + 0.6f * gap;

    layout.left = at[DECK_PAD];
    layout.aim_caption = (UiRect){cluster_x, aim_y - AIM_CAPTION, cluster_w, AIM_CAPTION};
    layout.right = (UiRect){cluster_x, layout.aim_caption.y, cluster_w, bottom - layout.aim_caption.y};
    layout.corner = at[DECK_PAUSE];
    layout.corner.w = right - layout.corner.x;
    return layout;
}

int touch_deck_leaves_middle(const DeckLayout* layout)
{
    return layout->right.x - (layout->left.x + layout->left.w) - 2.0f * layout->gap >= MIDDLE_LEAST;
}

UiFrame touch_deck_clear_of_corner(const UiFrame* ui, const DeckLayout* layout)
{
    UiFrame clear = *ui;
    const float beside = layout->corner.x - ui->safe.x;
    if (beside >= CARD_BESIDE_LEAST) {
        clear.safe.w = beside;
    } else {
        const float down = layout->corner.y + layout->corner.h - ui->safe.y;
        clear.safe.y += down;
        clear.safe.h -= down;
    }
    return clear;
}

UiRect touch_deck_view(const UiFrame* ui, const DeckLayout* layout)
{
    UiRect view = ui->rect;
    if (touch_deck_leaves_middle(layout)) return view;
    const float top = layout->left.y < layout->right.y ? layout->left.y : layout->right.y;
    view.h = top - layout->gap - view.y;
    return view;
}

UiRect touch_deck_control_hit_rect(const DeckOffer* offer, const DeckLayout* layout, DeckControl control, int touch)
{
    if (layout == NULL || control <= DECK_NONE || control >= DECK_CONTROL_COUNT) return (UiRect){0};
    UiRect r = layout->control[control];
    if (!touch) return r;
    float left = DECK_SLACK;
    if (control == DECK_FULLSCREEN && offer != NULL && offer->shown[DECK_PAUSE]) {
        const UiRect pause = layout->control[DECK_PAUSE];
        const float half_gap = 0.5f * (r.x - (pause.x + pause.w));
        if (half_gap >= 0.0f && half_gap < left) left = half_gap;
    }
    return (UiRect){r.x - left, r.y - DECK_SLACK, r.w + left + DECK_SLACK, r.h + 2.0f * DECK_SLACK};
}

// The control a finger landing here means: the nearest offered, if near enough.
static DeckControl control_at(const DeckOffer* offer, const DeckLayout* layout, float x, float y)
{
    DeckControl nearest = DECK_NONE;
    float least_euclid = 1e9f;
    for (int c = DECK_NONE + 1; c < DECK_CONTROL_COUNT; c++) {
        if (!offer->shown[c]) continue;
        const UiRect r = layout->control[c];
        const float dx = fmaxf(fmaxf(r.x - x, x - (r.x + r.w)), 0.0f);
        const float dy = fmaxf(fmaxf(r.y - y, y - (r.y + r.h)), 0.0f);
        const float euclid = sqrtf(dx * dx + dy * dy);
        const int box = (c == DECK_FULLSCREEN || c == DECK_PAUSE);
        const float reach = box ? fmaxf(dx, dy) : euclid;
        if (reach < DECK_SLACK && euclid < least_euclid) {
            nearest = (DeckControl)c;
            least_euclid = euclid;
        }
    }
    return nearest;
}

// The directions a finger on the pad gives: one, or two on a diagonal when the pad has eight.
static unsigned int pad_keys(UiRect pad, float x, float y, int eight_way)
{
    const float dx = x - (pad.x + 0.5f * pad.w);
    const float dy = y - (pad.y + 0.5f * pad.h);
    if (sqrtf(dx * dx + dy * dy) < 0.5f * pad.w * PAD_REST) return 0u;
    const float ax = fabsf(dx);
    const float ay = fabsf(dy);
    const unsigned int across = KEY_BIT(dx >= 0.0f ? KEY_RIGHT : KEY_LEFT);
    const unsigned int along = KEY_BIT(dy >= 0.0f ? KEY_DOWN : KEY_UP);
    if (!eight_way) return ax >= ay ? across : along;
    return (ax >= ay * EIGHTH ? across : 0u) | (ay >= ax * EIGHTH ? along : 0u);
}

static unsigned int button_keys(DeckControl control)
{
    switch (control) {
    case DECK_ACTION:
    case DECK_SKIP:
        return KEY_BIT(KEY_2);
    case DECK_SECOND:
        return KEY_BIT(KEY_1);
    case DECK_AIM_LEFT:
        return KEY_BIT(KEY_MINUS);
    case DECK_AIM_RIGHT:
        return KEY_BIT(KEY_PLUS);
    case DECK_PAUSE:
        return KEY_BIT(KEY_HOME);
    default:
        return 0u;
    }
}

static int screen_has_finger(const TouchDeck* deck)
{
    for (int i = 0; i < POINTER_CONTACTS_MAX; i++) {
        if (deck->hold[i].finger != 0 && deck->hold[i].on_screen) return 1;
    }
    return 0;
}

DeckKeys touch_deck_step(
    TouchDeck* deck, const DeckOffer* offer, const DeckLayout* layout, const ScreenGeometry* screen,
    const PointerContacts* fingers, PointerInputBuffer* pointer
)
{
    unsigned int down = 0u;
    unsigned int forgotten = 0u;

    // Who holds what: fingers that landed take a control or the screen, and holds that lost their control end.
    for (int i = 0; i < POINTER_CONTACTS_MAX; i++) {
        const PointerContact* finger = &fingers->contact[i];
        DeckHold* hold = &deck->hold[i];
        if (hold->finger != finger->id) {
            // Whoever was here went without a word.
            forgotten |= hold->keys;
            *hold = (DeckHold){.finger = finger->id};
            if (finger->id == 0) continue;
            float x = 0.0f;
            float y = 0.0f;
            screen_point_to_frame(screen, finger->events.press_norm_x, finger->events.press_norm_y, &x, &y);
            hold->control = control_at(offer, layout, x, y);
            hold->on_screen = hold->control == DECK_NONE && !screen_has_finger(deck);
        }
        if (finger->id == 0) continue;
        if (finger->events.cancelled || (hold->control != DECK_NONE && !offer->shown[hold->control])) {
            forgotten |= hold->keys;
            hold->keys = 0u;
            hold->control = DECK_NONE;
        }
    }

    // Then what the holds press, the pad last: whether it gives diagonals depends on the action.
    const int throwing = touch_deck_holds(deck, DECK_ACTION);
    for (int i = 0; i < POINTER_CONTACTS_MAX; i++) {
        const PointerContact* finger = &fingers->contact[i];
        DeckHold* hold = &deck->hold[i];
        if (finger->id == 0) continue;
        const int pressing = finger->events.is_down || finger->events.latched_press;
        hold->keys = pressing ? button_keys(hold->control) : 0u;
        if (pressing && hold->control == DECK_PAD) {
            float x = 0.0f;
            float y = 0.0f;
            screen_point_to_frame(screen, finger->events.norm_x, finger->events.norm_y, &x, &y);
            hold->keys = pad_keys(layout->control[DECK_PAD], x, y, offer->eight_way && !throwing);
        }
        down |= hold->keys;
        if (hold->on_screen) *pointer = finger->events;
        // A finger that lifted has had its last say; a tap shorter than a tick was held for this one.
        if (!finger->events.is_down) *hold = (DeckHold){0};
    }

    DeckKeys keys;
    for (int k = 0; k < KEY_COUNT; k++) {
        keys.down[k] = (down & KEY_BIT(k)) != 0u;
        keys.cancelled[k] = (forgotten & KEY_BIT(k)) != 0u && !keys.down[k];
    }
    return keys;
}

int touch_deck_holds(const TouchDeck* deck, DeckControl control)
{
    for (int i = 0; i < POINTER_CONTACTS_MAX; i++) {
        if (deck->hold[i].finger != 0 && deck->hold[i].control == control) return 1;
    }
    return 0;
}

int touch_deck_pad_points(const TouchDeck* deck, int key)
{
    for (int i = 0; i < POINTER_CONTACTS_MAX; i++) {
        const DeckHold* hold = &deck->hold[i];
        if (hold->finger != 0 && hold->control == DECK_PAD && (hold->keys & KEY_BIT(key)) != 0u) return 1;
    }
    return 0;
}
