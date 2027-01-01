#include "formations.h"
#include <stddef.h>
#include "field_layout.h"

// Metres across from the field's centreline (left is negative) and depth into the field from kotiraja
// (HOME_LINE_Z). Post 0 is the lukkari at field->pitcher; posts 1..8 follow the standard order:
//   1 = 1-vahti, 2 = 2-vahti, 3 = 3-vahti, 4 = sieppari,
//   5 = 3-polttaja, 6 = 2-polttaja, 7 = 3-koppari, 8 = 2-koppari.
typedef struct {
    float across;
    float depth;
} PostCoord;

// Basic pesäpallo formations by base occupancy, set at contact depth since fielders hold still during the pitch,
// plus all men guarding the sidelines and back line (edges).
static const PostCoord PATTERNS[5][PLAYERS_IN_TEAM] = {
    [FORMATION_PATTERN_EMPTY] =
        {
            {0.0f, 0.0f}, // 0: lukkari (uses field->pitcher)
            {-7.5f, 16.5f}, // 1: 1-vahti (close to 1st base for bunts, strike-3 and pitch-rights throws)
            {17.0f, 34.0f}, // 2: 2-vahti
            {-17.0f, 32.0f}, // 3: 3-vahti
            {5.0f, 15.0f}, // 4: sieppari (guards front-right bunts)
            {-7.0f, 42.0f}, // 5: 3-polttaja
            {6.5f, 36.0f}, // 6: 2-polttaja (shallower than 3-polttaja because his throw to 1st is longer)
            {-11.0f, 74.0f}, // 7: 3-koppari
            {9.5f, 76.0f}, // 8: 2-koppari
        },
    [FORMATION_PATTERN_FIRST] =
        {
            {0.0f, 0.0f}, // 0: lukkari
            {-8.2f, 15.0f}, // 1: 1-vahti (close enough to 1st base to take home pickoffs on the fly)
            {19.5f, 37.5f}, // 2: 2-vahti
            {-18.0f, 34.0f}, // 3: 3-vahti
            {4.5f, 15.5f}, // 4: sieppari
            {-6.5f, 30.0f}, // 5: 3-polttaja
            {-1.0f, 45.0f}, // 6: 2-polttaja
            {-11.0f, 77.0f}, // 7: 3-koppari
            {9.0f, 80.0f}, // 8: 2-koppari
        },
    [FORMATION_PATTERN_SECOND] =
        {
            {0.0f, 0.0f}, // 0: lukkari
            {-4.5f, 15.5f}, // 1: 1-vahti
            {19.0f, 35.0f}, // 2: 2-vahti
            {-19.5f, 37.5f}, // 3: 3-vahti
            {8.0f, 14.5f}, // 4: sieppari
            {9.5f, 34.0f}, // 5: 3-polttaja
            {0.0f, 48.0f}, // 6: 2-polttaja
            {-11.0f, 76.0f}, // 7: 3-koppari
            {9.5f, 80.0f}, // 8: 2-koppari
        },
    [FORMATION_PATTERN_THIRD] =
        {
            {0.0f, 0.0f}, // 0: lukkari
            {-4.5f, 14.0f}, // 1: 1-vahti (front-left bunt guard)
            {18.0f, 36.5f}, // 2: 2-vahti (guards right line, symmetric to 3-vahti)
            {-18.0f, 35.5f}, // 3: 3-vahti (guards left line)
            {4.5f, 14.0f}, // 4: sieppari (front-right bunt guard)
            {-6.0f, 44.0f}, // 5: 3-polttaja (even 12 m seams across the 42 m field)
            {6.0f, 45.0f}, // 6: 2-polttaja (even 12 m seams across the 42 m field)
            {-9.5f, 74.0f}, // 7: 3-koppari
            {9.5f, 75.0f}, // 8: 2-koppari
        },
    [FORMATION_PATTERN_EDGES] = {
        {0.0f, 0.0f}, // 0: lukkari
        {-15.5f, 26.0f}, // 1: 1-vahti (front-left line)
        {19.5f, 44.0f}, // 2: 2-vahti (mid-right line)
        {-19.5f, 44.0f}, // 3: 3-vahti (mid-left line)
        {15.5f, 26.0f}, // 4: sieppari (front-right line)
        {-19.5f, 66.0f}, // 5: 3-polttaja (deep-left line)
        {19.5f, 66.0f}, // 6: 2-polttaja (deep-right line)
        {-13.0f, 88.0f}, // 7: 3-koppari (back-left)
        {13.0f, 88.0f}, // 8: 2-koppari (back-right)
    },
};

FormationPattern formation_pattern_for_bases(bool on_first, bool on_second, bool on_third, FieldingFormation choice)
{
    if (choice == FORMATION_EDGES) return FORMATION_PATTERN_EDGES;
    if (on_third) return FORMATION_PATTERN_THIRD;
    if (on_second) return FORMATION_PATTERN_SECOND;
    if (on_first) return FORMATION_PATTERN_FIRST;
    return FORMATION_PATTERN_EMPTY;
}

static FormationPattern formation_pattern_for_match(const MatchSession* match)
{
    if (match->fielding_posts.formation == FORMATION_EDGES) return FORMATION_PATTERN_EDGES;
    bool on_first = false;
    bool on_second = false;
    bool on_third = false;
    const int begin = team_player_begin(match->batting_team);
    for (int i = begin; i < begin + ROSTER_SIZE; i++) {
        const BattingPresence* at = &match->players[i].batting.presence;
        if (at->state != PLAYER_STATE_ON_BASE && at->state != PLAYER_STATE_LEADING) continue;
        if (at->base_id == BASE_FIRST) on_first = true;
        if (at->base_id == BASE_SECOND) on_second = true;
        if (at->base_id == BASE_THIRD) on_third = true;
    }
    return formation_pattern_for_bases(on_first, on_second, on_third, match->fielding_posts.formation);
}

FormationPattern formation_pattern_for_foul(const MatchSession* match, const GameRulesState* rules)
{
    if (match->fielding_posts.formation == FORMATION_EDGES) return FORMATION_PATTERN_EDGES;
    if (rules->scoreboard.period >= 4) return FORMATION_PATTERN_THIRD;
    bool on_first = false;
    bool on_second = false;
    bool on_third = false;
    for (int slot = 0; slot < ROSTER_SIZE; slot++) {
        const BaseID base = rules->referee.batting_players[slot].base_at_pitch_start;
        if (base == BASE_FIRST) on_first = true;
        if (base == BASE_SECOND) on_second = true;
        if (base == BASE_THIRD) on_third = true;
    }
    return formation_pattern_for_bases(on_first, on_second, on_third, match->fielding_posts.formation);
}

// Bounded tactical lean applied on top of a base-state pattern for posts 1..8 (never moves the lukkari).
// Every shift closes one lane and opens its mirror, so an opponent who varies his play beats it.
static PostCoord formation_shift_delta(FieldingFormation choice, int post)
{
    if (post <= 0 || post >= PLAYERS_IN_TEAM) return (PostCoord){0.0f, 0.0f};
    const bool is_koppari = (post == 7 || post == 8);
    const bool is_etumies = (post == 1 || post == 4);
    switch (choice) {
    case FORMATION_SHIFT_LEFT:
        return (PostCoord){is_koppari ? -6.5f : -5.0f, 0.0f};
    case FORMATION_SHIFT_RIGHT:
        return (PostCoord){is_koppari ? 6.5f : 5.0f, 0.0f};
    case FORMATION_SHIFT_SHORT:
        return (PostCoord){0.0f, is_etumies ? -4.0f : (is_koppari ? -6.0f : -6.5f)};
    case FORMATION_SHIFT_DEEP:
        // Close the 55-75 m välilyönti gap: drop linja/polttajat deep and pinch kopparit slightly in.
        return (PostCoord){0.0f, is_etumies ? 3.5f : (is_koppari ? -4.5f : 9.0f)};
    default:
        return (PostCoord){0.0f, 0.0f};
    }
}

// Keep every shifted formation post strictly inside the legal playing field lines:
// at least 6 m past kotiraja (clear of the 2.7 m etukaari), at least 1.5 m inside takaraja (96 m),
// and at least 1.5 m inside both the diagonal front sidelines (opening from SIDELINE_APEX_Z to
// ±FIELD_HALF_WIDTH at depth 32 m) and the parallel sidelines (±FIELD_HALF_WIDTH beyond 32 m).
#define FORMATION_MIN_DEPTH_M 6.0f
#define FORMATION_MAX_DEPTH_M 94.5f
#define FORMATION_FRONT_CORNER_DEPTH_M 32.0f
#define FORMATION_LINE_INSET_M 1.5f

static PostCoord clamp_to_playing_field(PostCoord coord)
{
    if (coord.depth < FORMATION_MIN_DEPTH_M) coord.depth = FORMATION_MIN_DEPTH_M;
    if (coord.depth > FORMATION_MAX_DEPTH_M) coord.depth = FORMATION_MAX_DEPTH_M;

    float half_w = FIELD_HALF_WIDTH;
    if (coord.depth < FORMATION_FRONT_CORNER_DEPTH_M) {
        const float apex_behind_home = SIDELINE_APEX_Z - HOME_LINE_Z;
        half_w =
            FIELD_HALF_WIDTH * (coord.depth + apex_behind_home) / (FORMATION_FRONT_CORNER_DEPTH_M + apex_behind_home);
    }
    const float max_across = half_w - FORMATION_LINE_INSET_M;
    if (coord.across < -max_across) coord.across = -max_across;
    if (coord.across > max_across) coord.across = max_across;
    return coord;
}

Vector3D formation_post_spot(const FieldPositions* field, FormationPattern pattern, FieldingFormation choice, int post)
{
    if (post <= 0 || post >= PLAYERS_IN_TEAM) return field->pitcher;
    const int p = (pattern >= 0 && pattern <= FORMATION_PATTERN_EDGES) ? (int)pattern : 0;
    const PostCoord base = PATTERNS[p][post];
    const PostCoord shift =
        (p == FORMATION_PATTERN_EDGES) ? (PostCoord){0.0f, 0.0f} : formation_shift_delta(choice, post);
    const PostCoord coord = clamp_to_playing_field((PostCoord){base.across + shift.across, base.depth + shift.depth});
    const Vector3D raw = {
        field->pitch_plate.x + coord.across,
        0.0f,
        field->pitch_plate.z + HOME_LINE_Z - coord.depth,
    };
    return arena_clamp_point(&field->arena, raw, FENCE_OFFSET);
}

Vector3D formation_post_location(const FieldPositions* field, FormationPattern pattern, int post)
{
    return formation_post_spot(field, pattern, FORMATION_AUTO, post);
}

Vector3D fielder_formation_spot(const MatchSession* match, const FieldPositions* field, int fielder)
{
    const int post = match->players[fielder].fielding.post;
    if (post <= 0 || post >= PLAYERS_IN_TEAM) return field->pitcher;
    const FormationPattern pattern = formation_pattern_for_match(match);
    return formation_post_spot(field, pattern, match->fielding_posts.formation, post);
}

static void clean_batting_order(const int raw_order[ROSTER_SIZE], int out[ROSTER_SIZE])
{
    int seen[ROSTER_SIZE] = {0};
    int valid = (raw_order != NULL);
    for (int i = 0; i < ROSTER_SIZE && valid; i++) {
        const int idx = raw_order[i];
        if (idx < 0 || idx >= ROSTER_SIZE || seen[idx]) {
            valid = 0;
        } else {
            seen[idx] = 1;
            out[i] = idx;
        }
    }
    if (!valid) {
        for (int i = 0; i < ROSTER_SIZE; i++) {
            out[i] = i;
        }
    }
}

static int pick_best_regular(
    const int regulars[PLAYERS_IN_TEAM], bool used[PLAYERS_IN_TEAM], const PlayerData* roster, int speed_weight,
    int power_weight
)
{
    int best = -1;
    int best_score = -1;
    for (int i = 0; i < PLAYERS_IN_TEAM; i++) {
        if (used[i]) continue;
        const int slot = regulars[i];
        const int score = speed_weight * roster[slot].speed + power_weight * roster[slot].power;
        if (best == -1 || score > best_score) {
            best = i;
            best_score = score;
        }
    }
    used[best] = true;
    return regulars[best];
}

void formations_default_posts(
    const int batter_order[ROSTER_SIZE], const PlayerData* roster, int out_posts[PLAYERS_IN_TEAM]
)
{
    int order[ROSTER_SIZE];
    clean_batting_order(batter_order, order);
    bool varies = false;
    if (roster != NULL) {
        const int s0 = roster[order[0]].speed;
        const int p0 = roster[order[0]].power;
        for (int r = 1; r < PLAYERS_IN_TEAM; r++) {
            if (roster[order[r]].speed != s0 || roster[order[r]].power != p0) {
                varies = true;
                break;
            }
        }
    }
    if (!varies) {
        for (int r = 0; r < PLAYERS_IN_TEAM; r++) {
            out_posts[r] = order[r];
        }
        return;
    }

    // Fill posts in order of physical demand: deep outfield arms first, then fast middle roamers,
    // then the front/base guards, and the remaining regular at lukkari (standing at the plate).
    static const int FILL_ORDER[PLAYERS_IN_TEAM][3] = {
        {7, 1, 2}, // 3-koppari: strong arm + speed
        {8, 1, 2}, // 2-koppari: strong arm + speed
        {5, 2, 1}, // 3-polttaja: fast roamer + arm
        {6, 2, 1}, // 2-polttaja: fast roamer + arm
        {4, 2, 1}, // sieppari: quickness at front
        {3, 1, 1}, // 3-vahti
        {2, 1, 1}, // 2-vahti
        {1, 1, 1}, // 1-vahti
        {0, 1, 1}, // lukkari
    };
    bool used[PLAYERS_IN_TEAM] = {false};
    for (int k = 0; k < PLAYERS_IN_TEAM; k++) {
        const int post = FILL_ORDER[k][0];
        out_posts[post] = pick_best_regular(order, used, roster, FILL_ORDER[k][1], FILL_ORDER[k][2]);
    }
}

void formations_resolve_posts(const TeamInfo* team, int out_posts[PLAYERS_IN_TEAM])
{
    int order[ROSTER_SIZE];
    clean_batting_order(team != NULL ? team->batter_order : NULL, order);
    if (team != NULL) {
        bool is_regular[ROSTER_SIZE] = {false};
        for (int r = 0; r < PLAYERS_IN_TEAM; r++) {
            is_regular[order[r]] = true;
        }
        bool seen[ROSTER_SIZE] = {false};
        bool valid = true;
        for (int p = 0; p < PLAYERS_IN_TEAM; p++) {
            const int slot = team->fielding_order[p];
            if (slot < 0 || slot >= ROSTER_SIZE || !is_regular[slot] || seen[slot]) {
                valid = false;
                break;
            }
            seen[slot] = true;
        }
        if (valid) {
            for (int p = 0; p < PLAYERS_IN_TEAM; p++) {
                out_posts[p] = team->fielding_order[p];
            }
            return;
        }
    }
    for (int r = 0; r < PLAYERS_IN_TEAM; r++) {
        out_posts[r] = order[r];
    }
}
