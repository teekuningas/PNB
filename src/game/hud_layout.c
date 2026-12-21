#include "hud_layout.h"

#define EDGE 20.0f // from the safe area's side to a card
#define TOP 16.0f
#define BETWEEN 20.0f // between the scorebug and a referee word beside it
#define STACK 6.0f // vertical rhythm between stacked cards on the left

#define SCORE_BASE_W 476.0f
#define SCORE_MAX_WIDE_W 580.0f
#define SCORE_MAX_STACKED_W 520.0f
#define SCORE_H_TWO_ROW 76.0f
#define SCORE_H_THREE_ROW 108.0f

#define BATTER_H 36.0f
#define CHOICE_H 108.0f
#define CHOICE_LINE_H 54.0f

#define WORD_BESIDE_LEAST 320.0f // minimum clear sky beside the scorebug before referee words stack beneath it
#define WORD_SKY_W 560.0f
#define WORD_SKY_H 64.0f
#define WORD_STACK_H 56.0f

#define BASES_W 152.0f
#define BASES_H 96.0f
#define METERS_H 80.0f
#define METERS_MAX_W 600.0f
#define SKIP_W 236.0f

static float least(float a, float b)
{
    return a < b ? a : b;
}

static float most(float a, float b)
{
    return a > b ? a : b;
}

static float right_of(UiRect r)
{
    return r.x + r.w;
}

static float below(UiRect r)
{
    return r.y + r.h;
}

static float clear_of_bases(float x, float y, float h, float fallback_w, UiRect bases)
{
    if (bases.w <= 0.0f || bases.h <= 0.0f) return fallback_w;
    if (y + h <= bases.y || y >= below(bases)) return fallback_w;
    const float room = bases.x - 12.0f - x;
    return room > 0.0f ? least(fallback_w, room) : fallback_w;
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
    const DeckOffer* offer = space->deck != NULL ? &space->deck->offer : NULL;
    const UiRect safe = ui->safe;
    HudLayout at = {0};

    const float left_x = safe.x + EDGE;
    const float top_y = safe.y + TOP;
    float corner_x = right_of(safe) - EDGE;
    float corner_bottom = top_y;
    if (deck != NULL) {
        corner_x = deck->corner.x - deck->gap;
        corner_bottom = below(deck->corner);
    } else if (space->fullscreen_available) {
        const DeckLayout fs = touch_deck_layout(ui, 1);
        corner_x = fs.control[DECK_FULLSCREEN].x - fs.gap;
        corner_bottom = below(fs.control[DECK_FULLSCREEN]);
    }
    const float top_avail = corner_x - left_x;

    // 1. Independent compact Base Diamond: top-right beneath the corner buttons on touch, bottom-right on desktop.
    const int skip_walk = offer != NULL && offer->shown[DECK_SKIP];
    if (!skip_walk) {
        if (deck != NULL) {
            at.bases = (UiRect){right_of(safe) - EDGE - BASES_W, corner_bottom + 10.0f, BASES_W, BASES_H};
        } else {
            at.bases = (UiRect){right_of(safe) - EDGE - BASES_W, below(safe) - EDGE - BASES_H, BASES_W, BASES_H};
        }
    }

    // 2. Universal Evening-Glass Scorebug: two rows by default, widening up to SCORE_MAX_WIDE_W when sky permits, and
    // wrapping cleanly to three rows (Team 1 / Team 2 / Meta) whenever long team names will not fit side-by-side.
    float score_w = least(SCORE_BASE_W, top_avail);
    float score_h = SCORE_H_TWO_ROW;
    int stacked = 0;
    if (space->score_team_need > 0.0f) {
        // Gentle 0.90 tolerance reflects smooth font fitting (20u -> 18u) before wrapping.
        const float need_side = 2.0f * space->score_team_need * 0.90f;
        const float wide_cap =
            (top_avail >= SCORE_MAX_WIDE_W + BETWEEN + WORD_BESIDE_LEAST) ? SCORE_MAX_WIDE_W : SCORE_BASE_W;
        const float max_side_w = least(wide_cap, top_avail);
        if (need_side <= max_side_w) {
            score_w = most(score_w, least(2.0f * space->score_team_need, max_side_w));
        } else {
            stacked = 1;
            score_h = SCORE_H_THREE_ROW;
            const float stack_cap = least(SCORE_MAX_STACKED_W, top_avail);
            score_w = least(most(SCORE_BASE_W, space->score_team_need + 12.0f), stack_cap);
        }
    }
    score_w = clear_of_bases(left_x, top_y, score_h, score_w, at.bases);
    at.score = (UiRect){left_x, top_y, score_w, score_h};
    at.score_stacked = stacked;

    // 3. Shared Batter / Decision slot directly beneath the scorebug, matching its exact width (clamped only if the
    // base diamond reaches into that band).
    const float slot_y = below(at.score) + STACK;
    const float batter_w = clear_of_bases(left_x, slot_y, BATTER_H, at.score.w, at.bases);
    const float choice_line_w = clear_of_bases(left_x, slot_y, CHOICE_LINE_H, at.score.w, at.bases);
    const float choice_w = clear_of_bases(left_x, slot_y, CHOICE_H, at.score.w, at.bases);
    at.batter = (UiRect){left_x, slot_y, batter_w, BATTER_H};
    at.banner_line = (UiRect){left_x, slot_y, choice_line_w, CHOICE_LINE_H};
    at.banner = (UiRect){left_x, slot_y, choice_w, CHOICE_H};

    // 4. Referee word & hints: high in the sky beside the scorebug when room allows; otherwise stacked beneath the
    // scorebug (taking the batter slot directly when no batter/choice card is shown).
    const float sky_left = right_of(at.score) + BETWEEN;
    const float sky_avail = corner_x - sky_left;
    if (sky_avail >= WORD_BESIDE_LEAST) {
        const float ww = least(WORD_SKY_W, sky_avail);
        float wx = safe.x + 0.5f * (safe.w - ww);
        if (wx < sky_left) wx = sky_left;
        if (wx + ww > corner_x) wx = corner_x - ww;
        at.word = (UiRect){wx, top_y, ww, WORD_SKY_H};
        at.word_below_batter = at.word;
        at.word_beside = at.word;
    } else {
        const float w_slot = clear_of_bases(left_x, slot_y, WORD_STACK_H, at.score.w, at.bases);
        at.word = (UiRect){left_x, slot_y, w_slot, WORD_STACK_H};

        const float below_bat_y = below(at.batter) + STACK;
        const float w_bat = clear_of_bases(left_x, below_bat_y, WORD_STACK_H, at.score.w, at.bases);
        at.word_below_batter = (UiRect){left_x, below_bat_y, w_bat, WORD_STACK_H};

        const UiRect choice = hud_deck_carries_choice(space) ? at.banner_line : at.banner;
        const float below_ch_y = below(choice) + STACK;
        const float w_ch = clear_of_bases(left_x, below_ch_y, WORD_STACK_H, at.score.w, at.bases);
        at.word_beside = (UiRect){left_x, below_ch_y, w_ch, WORD_STACK_H};
    }

    // 5. Bottom timing meters zone (1 ribbon for 1 human, 2 stacked ribbons for 2 humans; empty on a walk in the hand).
    if (deck != NULL) {
        const int between = touch_deck_leaves_middle(deck);
        const float x = between ? right_of(deck->left) + deck->gap : left_x;
        const float end = between ? deck->right.x - deck->gap : right_of(safe) - EDGE;
        const float w = least(end - x, METERS_MAX_W);
        const float top = least(deck->left.y, deck->right.y);
        const float bottom = between ? below(safe) - 14.0f : top - 12.0f;
        if (!skip_walk) {
            at.meters = (UiRect){x + 0.5f * (end - x - w), bottom - METERS_H, w, METERS_H};
        }
    } else {
        const float left = left_x;
        const float right = at.bases.w > 0.0f ? at.bases.x - EDGE : right_of(safe) - EDGE;
        const float w = least(right - left, METERS_MAX_W);
        float mx = safe.x + 0.5f * (safe.w - w);
        if (mx + w > right) mx = right - w;
        if (mx < left) mx = left;
        at.meters = (UiRect){mx, below(safe) - EDGE - METERS_H, w, METERS_H};
    }

    // 6. Desktop/mouse Skip button on a walk: top-right beside the scorebug if it fits, else cleanly beneath it.
    const float skip_h = ui_target_size(&ui->metrics, 50.0f);
    const float skip_w = least(SKIP_W, safe.w - 2.0f * EDGE);
    if (corner_x - skip_w >= right_of(at.score) + 12.0f) {
        at.skip = (UiRect){corner_x - skip_w, top_y, skip_w, skip_h};
        if (at.word.y == top_y && at.skip.x < right_of(at.word) + 12.0f) {
            at.skip.y = below(at.word) + 10.0f;
        }
    } else {
        float sy = below(at.score) + 10.0f;
        if (at.word.y >= below(at.score) && sy < below(at.word) + 8.0f) sy = below(at.word) + 8.0f;
        at.skip = (UiRect){right_of(safe) - EDGE - skip_w, sy, skip_w, skip_h};
    }
    return at;
}

UiRect hud_choice_button(const HudSpace* space, const HudLayout* layout, int index)
{
    const UiRect card = layout->banner;
    const float pad = 16.0f;
    const float gap = 14.0f;
    const float h = ui_target_size(&space->frame.metrics, 42.0f);
    const float w = 0.5f * (card.w - 2.0f * pad - gap);
    return (UiRect){card.x + pad + (float)index * (w + gap), below(card) - h - 10.0f, w, h};
}

UiRect hud_pause_card(const UiFrame* ui)
{
    // A card rests a third of the way down the room it has, not in its middle.
    const float w = least(760.0f, ui->safe.w - 2.0f * 24.0f);
    const float h = 354.0f;
    return (UiRect){ui->safe.x + 0.5f * (ui->safe.w - w), ui->safe.y + (ui->safe.h - h) * 180.0f / 726.0f, w, h};
}

UiRect hud_pause_item(const UiFrame* ui, int index)
{
    const UiRect card = hud_pause_card(ui);
    const float w = least(500.0f, card.w - 48.0f);
    return (UiRect){card.x + 0.5f * (card.w - w), card.y + 146.0f + 84.0f * (float)index, w, 68.0f};
}
