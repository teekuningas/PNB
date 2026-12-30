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

#define WORD_SKY_W 560.0f
#define WORD_SKY_H 64.0f
#define WORD_STACK_H 56.0f

#define BASES_W 152.0f
#define BASES_H 96.0f
#define METERS_H 80.0f
#define METERS_MAX_W 600.0f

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

// The referee's word under `card`: a band of its own width, whatever the cards above it are cut to. Where the base
// diamond would reach into it, it stands beneath the diamond instead, and where the thumbs would, between them.
static UiRect word_under(UiRect card, UiRect diamond, UiRect safe, const DeckLayout* deck, float edge, float stack_gap)
{
    float x = safe.x + edge;
    float w = least(HUD_WORD_W, safe.w - 2.0f * edge);
    float y = below(card) + stack_gap;
    if (x + w > diamond.x && y + WORD_STACK_H > diamond.y && y < below(diamond)) y = below(diamond) + stack_gap;
    if (deck != NULL && touch_deck_leaves_middle(deck) && y + WORD_STACK_H > deck->left.y) {
        x = right_of(deck->left) + deck->gap;
        w = least(w, deck->right.x - deck->gap - x);
    }
    return (UiRect){x, y, w, WORD_STACK_H};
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

    // Landscape touch phones have short skies above 2nd and 3rd base: compact the top-left cards and tuck
    // the base diamond into the top-right sky beside the corner buttons so the field corners stay open.
    const int compact = (deck != NULL && touch_deck_leaves_middle(deck));
    const float edge = compact ? 10.0f : EDGE;
    const float top = compact ? 8.0f : TOP;
    const float stack_gap = compact ? 4.0f : STACK;
    const float score_base_w = compact ? 384.0f : SCORE_BASE_W;
    const float score_h_two = compact ? 62.0f : SCORE_H_TWO_ROW;
    const float score_h_three = compact ? 90.0f : SCORE_H_THREE_ROW;
    const float batter_h = compact ? 30.0f : BATTER_H;
    const float bases_w = compact ? 124.0f : BASES_W;
    const float bases_h = compact ? 78.0f : BASES_H;

    const float left_x = safe.x + edge;
    const float top_y = safe.y + top;
    float corner_x = right_of(safe) - edge;
    float corner_bottom = top_y;
    if (deck != NULL) {
        corner_x = deck->corner.x - deck->gap;
        corner_bottom = below(deck->corner);
    } else if (space->fullscreen_available) {
        const DeckLayout fs = touch_deck_layout(ui, 1);
        corner_x = fs.control[DECK_FULLSCREEN].x - fs.gap;
        corner_bottom = below(fs.control[DECK_FULLSCREEN]);
    }
    // 1. Independent compact Base Diamond: inline beside the corner buttons in the top-right sky on
    // landscape touch (keeping 2nd base clear), beneath the corner buttons on upright touch, bottom-right on desktop.
    const int skip_walk = offer != NULL && offer->shown[DECK_SKIP];
    UiRect diamond = {right_of(safe) - edge - bases_w, below(safe) - edge - bases_h, bases_w, bases_h};
    if (deck != NULL) {
        if (compact) {
            diamond.x = corner_x - bases_w;
            diamond.y = top_y;
            if (!skip_walk) corner_x = diamond.x - edge;
        } else {
            diamond.y = corner_bottom + 10.0f;
            if (below(diamond) + 10.0f > deck->right.y) {
                diamond.x = corner_x - bases_w;
                diamond.y = top_y;
                if (!skip_walk) corner_x = diamond.x - edge;
            }
        }
    }
    if (!skip_walk) at.bases = diamond;
    const float top_avail = corner_x - left_x;

    // 2. Universal Evening-Glass Scorebug: two rows by default, widening up to SCORE_MAX_WIDE_W when sky permits, and
    // wrapping cleanly to three rows (Team 1 / Team 2 / Meta) whenever long team names will not fit side-by-side.
    float score_w = least(score_base_w, top_avail);
    float score_h = score_h_two;
    int stacked = 0;
    if (space->score_team_need > 0.0f) {
        // Side by side, a name may shrink a tenth to fit, but never under its floor: where the floor leaves less room
        // than that, the bug wraps sooner rather than cut a name short.
        const UiTextSize name = ui_text_size(&space->frame.metrics, UI_TEXT_LABEL, HUD_TEAM_NAME_SIZE);
        const float squeeze = most(0.90f, ui_text_least(name, name.units) / name.units);
        const float need_side = 2.0f * space->score_team_need * squeeze;
        const float wide_cap = (top_avail >= SCORE_MAX_WIDE_W + BETWEEN + HUD_WORD_W) ? SCORE_MAX_WIDE_W : score_base_w;
        const float max_side_w = least(wide_cap, top_avail);
        if (need_side <= max_side_w) {
            score_w = most(score_w, least(2.0f * space->score_team_need, max_side_w));
        } else {
            stacked = 1;
            score_h = score_h_three;
            const float stack_cap = least(SCORE_MAX_STACKED_W, top_avail);
            score_w = least(most(score_base_w, space->score_team_need + 12.0f), stack_cap);
        }
    }
    score_w = clear_of_bases(left_x, top_y, score_h, score_w, at.bases);
    at.score = (UiRect){left_x, top_y, score_w, score_h};
    at.score_stacked = stacked;

    // 3. Shared Batter / Decision slot directly beneath the scorebug, matching its exact width (clamped only if the
    // base diamond reaches into that band).
    const float slot_y = below(at.score) + stack_gap;
    const float batter_w = clear_of_bases(left_x, slot_y, batter_h, at.score.w, at.bases);
    const float choice_line_w = clear_of_bases(left_x, slot_y, CHOICE_LINE_H, at.score.w, at.bases);
    const float choice_w = clear_of_bases(left_x, slot_y, CHOICE_H, at.score.w, at.bases);
    at.batter = (UiRect){left_x, slot_y, batter_w, batter_h};
    at.banner_line = (UiRect){left_x, slot_y, choice_line_w, CHOICE_LINE_H};
    at.banner = (UiRect){left_x, slot_y, choice_w, CHOICE_H};

    // 4. Referee word & hints: high in the sky beside the scorebug when the longest fits there; otherwise beneath the
    // batter's strip, whether or not he is shown, so a word never stands in two places in one play.
    const float sky_left = right_of(at.score) + BETWEEN;
    const float sky_avail = corner_x - sky_left;
    if (sky_avail >= HUD_WORD_W) {
        const float ww = least(WORD_SKY_W, sky_avail);
        float wx = safe.x + 0.5f * (safe.w - ww);
        if (wx < sky_left) wx = sky_left;
        if (wx + ww > corner_x) wx = corner_x - ww;
        at.word = (UiRect){wx, top_y, ww, WORD_SKY_H};
        at.word_beside = at.word;
    } else {
        at.word = word_under(at.batter, diamond, safe, deck, edge, stack_gap);
        at.word_beside = word_under(
            hud_deck_carries_choice(space) ? at.banner_line : at.banner, diamond, safe, deck, edge, stack_gap
        );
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

    // 6. Skip on a walk, where every other way on is. The base diamond's corner is free then: a walk is not a play.
    at.skip = ui_way_on_rect(ui);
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

#define PAUSE_PAD 28.0f
#define PAUSE_TITLE_GAP 24.0f
#define PAUSE_BTN_GAP 16.0f
#define PAUSE_MAX_W 680.0f
#define PAUSE_BTN_MAX_W 480.0f

UiRect hud_pause_card(const UiFrame* ui)
{
    // A card rests a third of the way down the room it has, not in its middle, and clears any top-right corner chrome.
    const float margin = ui_margin(ui);
    const UiTextSize title = ui_text(&ui->metrics, UI_TEXT_TITLE);
    const float btn_h = ui_target_size(&ui->metrics, 64.0f);
    const float w = least(PAUSE_MAX_W, ui->safe.w - 2.0f * margin);
    const float h = 2.0f * PAUSE_PAD + title.units + PAUSE_TITLE_GAP + 2.0f * btn_h + PAUSE_BTN_GAP;
    UiRect room = {ui->safe.x + 0.5f * (ui->safe.w - w), ui->safe.y + margin, w, ui->safe.h - 2.0f * margin};
    if (ui->corner.w > 0.0f && room.x + room.w > ui->corner.x - UI_GAP) {
        const float below_corner = ui->corner.y + ui->corner.h + UI_GAP;
        if (below_corner > room.y && room.y + room.h - below_corner >= h) {
            room.h -= (below_corner - room.y);
            room.y = below_corner;
        }
    }
    return ui_rest(room, h);
}

UiRect hud_pause_item(const UiFrame* ui, int index)
{
    const UiRect card = hud_pause_card(ui);
    const UiTextSize title = ui_text(&ui->metrics, UI_TEXT_TITLE);
    const float btn_h = ui_target_size(&ui->metrics, 64.0f);
    const UiCut after_title = ui_cut_top(ui_inset(card, PAUSE_PAD), title.units, PAUSE_TITLE_GAP);
    const float w = least(PAUSE_BTN_MAX_W, after_title.rest.w);
    const UiRect col = {
        after_title.rest.x + 0.5f * (after_title.rest.w - w), after_title.rest.y, w, after_title.rest.h
    };
    return ui_grid_cell(col, 1, btn_h, 0.0f, PAUSE_BTN_GAP, index);
}
