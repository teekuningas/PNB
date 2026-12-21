#include "hud_layout.h"

#define EDGE 24.0f // from the picture's side to a card
#define DOCK_EDGE 20.0f
#define TOP 18.0f
#define BETWEEN 32.0f // between the score and what stands beside it
#define STACK 12.0f // between a card and the one beneath it

#define SCORE_W 464.0f
#define SCORE_H 118.0f
#define BATTER_W 610.0f
#define CARD_H 88.0f
#define STACKED_CARD_H 72.0f // under the score, where it stands before the field
#define STACKED_GAP 6.0f
#define BASES_W 212.0f
#define BASES_H 100.0f
#define BANNER_W 880.0f
#define BANNER_H 108.0f
#define BANNER_LINE_H 60.0f
#define BANNER_LEAST 560.0f // narrower than this, a banner's words and buttons need the whole breadth
#define WORD_H 108.0f
#define WORD_BESIDE_LEAST 300.0f
#define WORD_BENEATH_H 60.0f
#define SKIP_W 276.0f
#define DOCK_H 112.0f
#define METERS_LEAST 340.0f // a meter shorter than this is too coarse to time
#define METERS_ALONE_W 640.0f

static float least(float a, float b)
{
    return a < b ? a : b;
}

static float right_of(UiRect r)
{
    return r.x + r.w;
}

static float below(UiRect r)
{
    return r.y + r.h;
}

int hud_deck_carries_skip(const HudSpace* space)
{
    return space != NULL && space->deck != NULL && space->deck->offer.shown[DECK_SKIP];
}

int hud_deck_carries_choice(const HudSpace* space)
{
    if (space == NULL || space->deck == NULL || !space->deck->offer.shown[DECK_ACTION]) return 0;
    const StringId act = space->deck->offer.label[DECK_ACTION];
    return act == STR_HUD_OFFER_SELECT || act == STR_HUD_OFFER_TAKE;
}

HudLayout hud_layout(const HudSpace* space)
{
    const UiFrame* ui = &space->frame;
    const DeckLayout* deck = space->deck != NULL ? &space->deck->layout : NULL;
    const UiRect all = ui->rect;
    const UiRect safe = ui->safe;
    HudLayout at = {0};

    // The dock along the bottom, across the picture; or the meters alone, between the thumbs or above them.
    const float dock_x = safe.x + DOCK_EDGE;
    const float dock_w = safe.w - 2.0f * DOCK_EDGE;
    const float gap = 18.0f;
    const int dock_holds_all = deck == NULL && dock_w >= BATTER_W + METERS_LEAST + BASES_W + 2.0f * gap;
    if (deck == NULL) {
        const float y = below(safe) - DOCK_H;
        at.dock = (UiRect){all.x, y, all.w, below(all) - y};
        at.bases = (UiRect){dock_x + dock_w - BASES_W, y + 0.5f * (DOCK_H - BASES_H), BASES_W, BASES_H};
        const float meters_x = dock_holds_all ? dock_x + BATTER_W + gap : dock_x;
        at.meters = (UiRect){meters_x, y + 0.5f * (DOCK_H - CARD_H), at.bases.x - gap - meters_x, CARD_H};
        at.batter = (UiRect){dock_x, at.meters.y, BATTER_W, CARD_H};
    } else {
        const int between = touch_deck_leaves_middle(deck);
        const float x = between ? right_of(deck->left) + deck->gap : safe.x + EDGE;
        const float end = between ? deck->right.x - deck->gap : right_of(safe) - EDGE;
        const float w = least(end - x, METERS_ALONE_W);
        const float top = least(deck->left.y, deck->right.y);
        const float bottom = (between ? below(safe) : top) - deck->gap;
        at.meters = (UiRect){x + 0.5f * (end - x - w), bottom - CARD_H, w, CARD_H};
        // The pad is the base map: its directions are the bases. Who only watches gets the map as a card in its corner.
        const DeckOffer* offer = &space->deck->offer;
        const UiRect corner = deck->control[DECK_PAD];
        at.bases_on_pad = offer->shown[DECK_PAD];
        if (at.bases_on_pad) {
            at.bases = corner;
        } else if (offer->shown[DECK_PAUSE] && !offer->shown[DECK_SKIP]) {
            at.bases = (UiRect){corner.x, below(corner) - BASES_H, BASES_W, BASES_H};
        }
        if (offer->shown[DECK_SKIP]) at.meters = (UiRect){0};
    }

    // The top row: the score, and beside it as much as fits before the corner buttons.
    const float top_y = safe.y + TOP;
    float row_end = right_of(safe) - EDGE;
    if (deck != NULL) {
        row_end = deck->corner.x - deck->gap;
    } else if (space->fullscreen_available) {
        const DeckLayout corner = touch_deck_layout(ui, 1);
        row_end = corner.control[DECK_FULLSCREEN].x - corner.gap;
    }
    at.score = (UiRect){safe.x + EDGE, top_y, least(SCORE_W, row_end - safe.x - EDGE), SCORE_H};
    float next_y = below(at.score) + STACK;
    if (!dock_holds_all) {
        const float w = least(BATTER_W, safe.w - 2.0f * EDGE);
        at.batter = (UiRect){safe.x + EDGE, below(at.score) + STACKED_GAP, w, STACKED_CARD_H};
        next_y = below(at.batter) + STACK;
    }

    // The choice and the referee's word: centred in the picture where the score lets them, else in what is beside it,
    // else beneath everything on the left.
    const float beside_x = right_of(at.score) + BETWEEN;
    const float beside_w = row_end - beside_x;
    if (beside_w >= BANNER_LEAST) {
        const float w = least(BANNER_W, beside_w);
        float x = safe.x + 0.5f * (safe.w - w);
        if (x < beside_x) x = beside_x;
        if (x + w > row_end) x = row_end - w;
        // The batter's card may reach past the score, beneath this row; the row keeps to its own height.
        at.banner = (UiRect){x, top_y, w, BANNER_H};
    } else {
        // On a low picture the thumbs reach up here; between them it is clear.
        const int between = deck != NULL && touch_deck_leaves_middle(deck);
        const float x = between ? right_of(deck->left) + deck->gap : safe.x + EDGE;
        const float end = between ? deck->right.x - deck->gap : right_of(safe) - EDGE;
        at.banner = (UiRect){x, next_y, end - x, BANNER_H};
    }
    at.banner_line = at.banner;
    at.banner_line.h = BANNER_LINE_H;
    at.word = (UiRect){at.banner.x, at.banner.y, at.banner.w, WORD_H};

    const UiRect choice = hud_deck_carries_choice(space) ? at.banner_line : at.banner;
    const float after_x = right_of(choice) + 28.0f;
    if (row_end - after_x >= WORD_BESIDE_LEAST && choice.y == top_y) {
        at.word_beside = (UiRect){after_x, top_y, row_end - after_x, WORD_H};
    } else {
        at.word_beside = (UiRect){choice.x, below(choice) + STACK, choice.w, WORD_BENEATH_H};
    }

    const float skip_h = ui_target_size(&ui->metrics, 56.0f);
    at.skip = (UiRect){row_end - SKIP_W, safe.y + 24.0f, SKIP_W, skip_h};
    // A word stands in the middle of its room, up to 560 wide; a Skip that would touch it goes beneath it.
    if (at.skip.x < at.word.x + 0.5f * (at.word.w + 560.0f)) at.skip.y = top_y + WORD_H + STACK;
    return at;
}

UiRect hud_choice_button(const HudSpace* space, const HudLayout* layout, int index)
{
    const UiRect card = layout->banner;
    const float pad = 22.0f;
    const float gap = 18.0f;
    const float h = ui_target_size(&space->frame.metrics, 44.0f);
    const float w = 0.5f * (card.w - 2.0f * pad - gap);
    return (UiRect){card.x + pad + (float)index * (w + gap), below(card) - h - 12.0f, w, h};
}

UiRect hud_pause_card(const UiFrame* ui)
{
    // A card rests a third of the way down the room it has, not in its middle.
    const float w = least(760.0f, ui->safe.w - 2.0f * EDGE);
    const float h = 354.0f;
    return (UiRect){ui->safe.x + 0.5f * (ui->safe.w - w), ui->safe.y + (ui->safe.h - h) * 180.0f / 726.0f, w, h};
}

UiRect hud_pause_item(const UiFrame* ui, int index)
{
    const UiRect card = hud_pause_card(ui);
    const float w = least(500.0f, card.w - 48.0f);
    return (UiRect){card.x + 0.5f * (card.w - w), card.y + 146.0f + 84.0f * (float)index, w, 68.0f};
}
