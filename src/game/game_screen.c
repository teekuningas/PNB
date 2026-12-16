/*
    game divides into two sections, menus and the game. this is the game screen. only main.c is higher but lots of
   initialization code is still hidden to main.c. almost all visible 3d stuff is delegated to game_frame and
   stadium, while here we draw the sky dome, stadium, players, ball, and broadcast HUD.
*/

#include <stdio.h>
#include <string.h>
#include <math.h>
#include "field.h"
#include "field_layout.h"
#include "display.h"
#include "key_states.h"
#include "tick_outputs.h"
#include "world.h"
#include "session.h"
#include "client_input.h"
#include "stadium.h"
#include "game_frame.h"
#include "render.h"
#include "font.h"
#include "i18n.h"
#include "input.h"
#include "input_profile.h"
#include "key_config.h"
#include "kit_atlas.h"
#include "pointer.h"
#include "text_layout.h"
#include "ui_draw.h"
#include "ui_layout.h"
#include "game_screen.h"
#include "state_validator.h"
#include "referee.h"
#include "base_control.h"
#include "rules_pure/base_logic.h"
#include "rules_pure/player_utils.h"
#include "rules_pure/rules_situation.h"
#include "engine_tick.h"
#include "match_labels.h"
#include "action_invocations.h" // swing_widget_view — the batter's bar is a client widget, never engine state

#define EVENT_TIMER_THRESHOLD (1.5 * (1 / (UPDATE_INTERVAL * 1.0f / 1000)))
#define HINT_DURATION_TICKS 95
#define HINT_COOLDOWN_TICKS 100
#define HUD_COMPACT_HEIGHT_THRESHOLD 1220.0f

typedef struct {
    RenderTexture hud_background;
    RenderTexture meter_texture;
} GameScreenAssets;

static GameScreenAssets screen_assets;

static void draw_statistics_2d(
    const SceneView* scene, const HudState* hud, double alpha, const PointerState* pointer, const RenderState* rs
);
static void
draw_pause_overlay_2d(const SceneView* scene, const HudState* hud, const PointerState* pointer, const RenderState* rs);
static void init_hud(HudState* hud);
static void hud_sample_meters(HudState* hud, const ClientInputState* input);
static void hud_offer_button_rects(float top_y, int compact, UiRect* out_primary, UiRect* out_secondary);
static UiRect hud_skip_return_rect(float top_y, int compact);
static void load_game_screen_settings(StateInfo* stateInfo, HudState* hud, CameraView* camera);

static const Vector3D CAMERA_UP = {0.0f, 1.0f, 0.0f};

int init_game_screen(
    StateInfo* stateInfo, HudState* hud, CameraView* camera, PlayerView* players, Stadium* stadium, ResourceManager* rm
)
{
    int result;

    resource_manager_load_all_game_assets(rm);

    screen_assets.hud_background = resource_manager_get_texture(rm, "data/textures/empty_background.png");
    screen_assets.meter_texture = resource_manager_get_texture(rm, "data/textures/meter.png");

    init_hud(hud);
    field_init_positions(stateInfo->field_positions);

    result = stadium_init(stadium, stateInfo->field_positions, rm);
    if (result != 0) {
        printf("Could not init stadium.");
        return -1;
    }

    result = init_game_frame(stateInfo, rm);
    if (result != 0) {
        printf("Could not init ball. Exiting.");
        return -1;
    }

    camera_view_snap(camera, camera_subject(stateInfo->match));
    player_view_init(players, stateInfo->match);
    return 0;
}

static UiRect pause_menu_item_rect(int index)
{
    // Pause card sits centered on VIRTUAL_HEIGHT/2 - 20 = 520 (card_h = 680 -> card_y = 180)
    // across every aspect ratio because 2D vertical bounds are symmetric around VIRTUAL_HEIGHT/2.
    const float btn_w = 500.0f;
    const float btn_h = 68.0f;
    return (UiRect){((float)VIRTUAL_WIDTH - btn_w) * 0.5f, 326.0f + (float)index * 84.0f, btn_w, btn_h};
}

// The pause card: Resume and Main menu. Back (Action 2 or the pause key) resumes, like choosing Resume.
PauseAction update_pause_menu(int* focus, const KeyStates* keyStates, const PointerState* mouse)
{
    if (!focus || !keyStates) return PAUSE_ACTION_NONE;
    const UiFocusItem items[2] = {{pause_menu_item_rect(0), 1}, {pause_menu_item_rect(1), 1}};
    const UiNav nav = ui_nav_from_any(keyStates);
    if (nav.back) return PAUSE_ACTION_RESUME;
    const int chosen = ui_focus_chosen(items, 2, mouse, &nav, focus);
    if (chosen >= 0) return (chosen == 0) ? PAUSE_ACTION_RESUME : PAUSE_ACTION_MAIN_MENU;
    *focus = ui_focus_neighbor(items, 2, *focus, ui_nav_dir(&nav));
    return PAUSE_ACTION_NONE;
}

void hud_set_viewport(HudState* hud, const RenderState* rs)
{
    if (!hud || !rs) return;
    float aspect =
        render_clamp_aspect(rs->framebuffer_width, rs->framebuffer_height, MIN_ASPECT_RATIO, PERSPECTIVE_ASPECT_RATIO);
    float top_y = 0.0f;
    float bottom_y = (float)VIRTUAL_HEIGHT;
    render_compute_2d_bounds((float)VIRTUAL_WIDTH, (float)VIRTUAL_HEIGHT, aspect, &top_y, &bottom_y);
    hud->viewport_top_y = top_y;
    hud->viewport_bottom_y = bottom_y;
}

static void handle_hud_offer_pointer(StateInfo* stateInfo, const HudState* hud, PointerState* pointer)
{
    if (!stateInfo || !hud || !pointer || !pointer->clicked) return;

    float top_y = hud->viewport_top_y;
    float bottom_y = hud->viewport_bottom_y;
    if (bottom_y <= top_y) {
        top_y = 0.0f;
        bottom_y = (float)VIRTUAL_HEIGHT;
    }
    int compact = ((bottom_y - top_y) >= HUD_COMPACT_HEIGHT_THRESHOLD) ? 1 : 0;

    const Scoreboard* sb = &stateInfo->rules->scoreboard;
    if (stateInfo->match->return_play.kind != RETURN_NONE) {
        TeamControlMode human_ctrl = CONTROL_AI;
        if (!team_is_ai(sb->teams[0].control)) {
            human_ctrl = sb->teams[0].control;
        } else if (!team_is_ai(sb->teams[1].control)) {
            human_ctrl = sb->teams[1].control;
        }
        if (!team_is_ai(human_ctrl) && ui_button_interact(hud_skip_return_rect(top_y, compact), pointer, 1).clicked) {
            stateInfo->key_states->released[human_ctrl][KEY_2] = 1;
            pointer_clear_edges(pointer);
        }
        return;
    }

    if (stateInfo->match->offers.free_walk != 1 && stateInfo->match->offers.batter_seat != 1) return;

    const int bat_idx = get_batting_team_index(sb);
    const TeamControlMode bat_ctrl = sb->teams[bat_idx].control;
    if (team_is_ai(bat_ctrl)) return;

    UiRect primary_btn = {0};
    UiRect secondary_btn = {0};
    hud_offer_button_rects(top_y, compact, &primary_btn, &secondary_btn);

    if (ui_button_interact(primary_btn, pointer, 1).clicked) {
        stateInfo->key_states->released[bat_ctrl][KEY_2] = 1;
        pointer_clear_edges(pointer);
    } else if (ui_button_interact(secondary_btn, pointer, 1).clicked) {
        stateInfo->key_states->released[bat_ctrl][KEY_1] = 1;
        pointer_clear_edges(pointer);
    }
}

static void hud_reset_stats_half_inning(MatchStatsObserver* obs, const Scoreboard* sb)
{
    int bat_team = get_batting_team_index(sb);
    obs->prev_bat_team = bat_team;
    obs->prev_inning = sb->inning;
    obs->prev_runs = sb->teams[bat_team].runs;
    obs->last_batter_roster = -1;
    memset(obs->prev_scored, 0, sizeof(obs->prev_scored));
    memset(obs->prev_roh, 0, sizeof(obs->prev_roh));
}

static int batting_slot_to_roster(const Scoreboard* sb, int bat_team, int slot)
{
    if (slot < 0 || slot >= PLAYERS_IN_TEAM + JOKER_COUNT) return -1;
    int r = sb->teams[bat_team].batter_order[slot];
    if (r < 0 || r >= PLAYERS_IN_TEAM + JOKER_COUNT) return slot;
    return r;
}

static void hud_observe_match_stats(HudState* hud, const MatchSession* match, const GameRulesState* rules)
{
    MatchStatsObserver* obs = &hud->stats_observer;
    const Scoreboard* sb = &rules->scoreboard;
    if (sb->period >= 4) return; // Home-run contest runs do not count toward season player stats.

    int bat_team = get_batting_team_index(sb);
    if (bat_team != obs->prev_bat_team || sb->inning != obs->prev_inning) {
        hud_reset_stats_half_inning(obs, sb);
        return;
    }

    int active_batter = get_active_batter_index(match);
    if (active_batter >= 0) {
        obs->last_batter_roster = batting_slot_to_roster(sb, bat_team, player_slot(active_batter));
    }

    int runs_delta = sb->teams[bat_team].runs - obs->prev_runs;
    obs->prev_runs = sb->teams[bat_team].runs;

    int credited_runs = 0;
    for (int i = 0; i < PLAYERS_IN_TEAM + JOKER_COUNT; i++) {
        int roh = rules->referee.batting_players[i].run_of_honor_scored;
        int scored = rules->referee.batting_players[i].has_scored;
        int roster_idx = batting_slot_to_roster(sb, bat_team, i);

        if (roh && !obs->prev_roh[i] && runs_delta > credited_runs && roster_idx >= 0) {
            obs->totals.kunnarit[bat_team][roster_idx]++;
            obs->totals.tuodut[bat_team][roster_idx]++;
            credited_runs++;
        }
        if (scored && !obs->prev_scored[i] && runs_delta > credited_runs && roster_idx >= 0) {
            obs->totals.tuodut[bat_team][roster_idx]++;
            if (rules->between_pitch.bat_outcome == BAT_OUTCOME_HIT && obs->last_batter_roster >= 0) {
                obs->totals.tavalliset[bat_team][obs->last_batter_roster]++;
            }
            credited_runs++;
        }

        obs->prev_roh[i] = roh;
        obs->prev_scored[i] = scored;
    }
}

static void hud_reset_play_progress(HudPlayProgress* prog)
{
    *prog = (HudPlayProgress){
        .prev_bat_team = -1,
        .prev_inning = -1,
    };
}

static void
hud_observe_play_progress(HudState* hud, const MatchSession* match, const GameRulesState* rules, const TickFacts* facts)
{
    HudPlayProgress* prog = &hud->play_progress;
    prog->runner_advanced_this_tick = false;
    prog->free_walk_this_tick = false;

    const Scoreboard* sb = &rules->scoreboard;
    const int bat_team = get_batting_team_index(sb);
    const int reset_boundary =
        (facts->world_reset || bat_team != prog->prev_bat_team || sb->inning != prog->prev_inning);

    if (reset_boundary) {
        prog->prev_bat_team = bat_team;
        prog->prev_inning = sb->inning;
        prog->prev_free_walk_offer = match->offers.free_walk;
        for (int i = 0; i < PLAYERS_IN_TEAM + JOKER_COUNT; i++) {
            prog->prev_safety_base[i] = rules->referee.batting_players[i].current_safety_base;
        }
        return;
    }

    if (match->return_play.kind == RETURN_NONE) {
        if (match->offers.free_walk == 1 && prog->prev_free_walk_offer == 0) {
            prog->free_walk_this_tick = true;
        }
        for (int i = 0; i < PLAYERS_IN_TEAM + JOKER_COUNT; i++) {
            const BaseID prev = prog->prev_safety_base[i];
            const BaseID now = rules->referee.batting_players[i].current_safety_base;
            const int prev_valid = (prev == BASE_HOME || prev == BASE_FIRST || prev == BASE_SECOND);
            const int now_on_base = (now == BASE_FIRST || now == BASE_SECOND || now == BASE_THIRD);
            if (prev_valid && now_on_base && base_cmp(now, prev) > 0) {
                prog->runner_advanced_this_tick = true;
            }
        }
    }

    prog->prev_free_walk_offer = match->offers.free_walk;
    for (int i = 0; i < PLAYERS_IN_TEAM + JOKER_COUNT; i++) {
        prog->prev_safety_base[i] = rules->referee.batting_players[i].current_safety_base;
    }
}

// The crowd's lean while a match's winners celebrate: +1 for the home side, -1 for the away side, 0 when no match is
// being won. The referee's own prediction names the winner from the moment the match is decided.
static float celebrated_winner_bias(const MatchSession* match, const GameRulesState* rules, GameEventType announced)
{
    if (match->return_play.kind != RETURN_MATCH_END && announced != EVENT_MATCH_ENDING) return 0.0f;
    int winner = -1;
    if (referee_predict_period_transition(&rules->scoreboard, &winner) != PERIOD_TRANSITION_GAME_OVER) return 0.0f;
    return (winner == 0) ? 1.0f : (winner == 1) ? -1.0f : 0.0f;
}

// The radius round home plate the trophy needs clear of every body before it appears there.
#define TROPHY_CLEAR_RADIUS 1.5f

// Whether the champions' trophy may appear now: this match is a final, its winners are walking into their ring, a
// win for them wins the final series, and nobody is left standing where the trophy will stand.
static int trophy_may_appear(const StateInfo* stateInfo)
{
    const MatchSession* match = stateInfo->match;
    if (!stateInfo->season_fixture.active || match->return_play.kind != RETURN_MATCH_END) return 0;
    int winner = -1;
    if (referee_predict_period_transition(&stateInfo->rules->scoreboard, &winner) != PERIOD_TRANSITION_GAME_OVER) {
        return 0;
    }
    if ((winner != 0 && winner != 1) || !stateInfo->season_fixture.crowns_champions[winner]) return 0;
    const Vector3D plate = stateInfo->field_positions->pitch_plate;
    for (int pid = 0; pid < TOTAL_PLAYERS; pid++) {
        const float dx = match->players[pid].body.location.x - plate.x;
        const float dz = match->players[pid].body.location.z - plate.z;
        if (dx * dx + dz * dz < TROPHY_CLEAR_RADIUS * TROPHY_CLEAR_RADIUS) return 0;
    }
    return 1;
}

void update_game_screen(
    StateInfo* stateInfo, HudState* hud, CameraView* camera, PlayerView* players, MenuInfo* menuInfo,
    PointerState* pointer
)
{
    // if we just changed here, load basic settings.
    if (stateInfo->change_screen == 1) {
        stateInfo->change_screen = 0;
        stateInfo->updated = 1;
        load_game_screen_settings(stateInfo, hud, camera);
        player_view_init(players, stateInfo->match);
    }

    if (stateInfo->paused == 0) {
        if (any_human_released(stateInfo->key_states, KEY_HOME)) {
            stateInfo->paused = 1;
            hud->pause_focus = 0;
            state_validator_dump(stateInfo, "Manual Pause");
            clear_released_keys(stateInfo->key_states);
            pointer_clear_edges(pointer);
            return;
        }
        handle_hud_offer_pointer(stateInfo, hud, pointer);
    } else {
        PauseAction action = update_pause_menu(&hud->pause_focus, stateInfo->key_states, pointer);
        if (action == PAUSE_ACTION_RESUME) {
            stateInfo->paused = 0;
            hud->pause_focus = 0;
            clear_released_keys(stateInfo->key_states);
            pointer_clear_edges(pointer);
            return;
        }
        if (action == PAUSE_ACTION_MAIN_MENU) {
            stateInfo->paused = 0;
            hud->pause_focus = 0;
            stateInfo->change_screen = 1;
            stateInfo->updated = 0;
            stateInfo->screen = SCREEN_MAIN_MENU;
            menuInfo->mode = MENU_ENTRY_NORMAL;
            clear_released_keys(stateInfo->key_states);
            pointer_clear_edges(pointer);
            return;
        }
        clear_released_keys(stateInfo->key_states);
        pointer_clear_edges(pointer);
        return;
    }
    if (update_game_frame(stateInfo, menuInfo)) {
        hud_observe_play_progress(hud, stateInfo->match, stateInfo->rules, &stateInfo->tick_facts);
        const GameEventType announced = stateInfo->announcement;
        const int bat_team = get_batting_team_index(&stateInfo->rules->scoreboard);
        const CrowdMoodInput mood_in = {
            .facts = &stateInfo->tick_facts,
            .announcement = announced,
            .batting_team_slot = bat_team,
            .scoring_threat = has_scoring_threat(stateInfo->match) ? 1 : 0,
            .ajolahto = is_ajolahto(stateInfo->match) ? 1 : 0,
            .decisive_moment = is_decisive_moment(stateInfo->rules) ? 1 : 0,
            .pitch_hush = is_pitch_hush_active(stateInfo->match) ? 1 : 0,
            .runner_advanced = hud->play_progress.runner_advanced_this_tick ? 1 : 0,
            .free_walk_awarded = hud->play_progress.free_walk_this_tick ? 1 : 0,
            .winner_bias = celebrated_winner_bias(stateInfo->match, stateInfo->rules, announced),
        };
        crowd_mood_after_tick(&hud->crowd_mood, &mood_in);
        hud->celebration_ticks = (mood_in.winner_bias != 0.0f) ? hud->celebration_ticks + 1 : 0;
        camera_view_after_tick(camera, camera_subject(stateInfo->match), &stateInfo->tick_facts);
        camera_director_after_tick(&hud->director, stateInfo->match, &stateInfo->tick_facts);
        player_view_after_tick(players, &stateInfo->tick_facts);
        if (hud->trophy_ticks >= 0) {
            hud->trophy_ticks++;
        } else if (trophy_may_appear(stateInfo)) {
            hud->trophy_ticks = 0;
        }
        hud_after_tick(hud, &stateInfo->announcement);
        hud_ingest_refusals(
            hud, &stateInfo->tick_refusals, stateInfo->client_input->pitch_denied_rule, &stateInfo->rules->scoreboard
        );
        hud_sample_meters(hud, stateInfo->client_input);
        hud_observe_match_stats(hud, stateInfo->match, stateInfo->rules);
        if (stateInfo->change_screen == 1 && menuInfo->mode == MENU_ENTRY_GAME_OVER && stateInfo->game_conclusion) {
            stateInfo->game_conclusion->player_stats = hud->stats_observer.totals;
        }
    }
}

void update_ended_match_scene(HudState* hud, const GameConclusion* conclusion)
{
    const int winner = (conclusion != NULL) ? conclusion->winner : -1;
    const CrowdMoodInput mood_in = {
        .winner_bias = (winner == 0)   ? 1.0f
                       : (winner == 1) ? -1.0f
                                       : 0.0f,
    };
    crowd_mood_after_tick(&hud->crowd_mood, &mood_in);
    camera_director_after_match(&hud->director);
    hud->celebration_ticks++;
    hud->sky_ticks++;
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
    hud->sky_ticks++;
    if (hud->info_event_timer != -1) {
        hud->info_event_timer += 1;
        if (hud->info_event_timer > (int)EVENT_TIMER_THRESHOLD) {
            hud->info_event_timer = -1;
        }
    }
    hud_take_announcement(hud, announcement);
}

StringId hud_hint_string_for_rule(RuleId rule)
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
    case RULE_BASE_RUN_BATTER_NEEDS_FIRST_PITCH:
        return STR_HINT_BATTER_FIRST_PITCH;
    case RULE_THROW_TARGET_TOO_CLOSE:
        return STR_HINT_THROW_TOO_CLOSE;
    default:
        return STR_COUNT;
    }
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

void draw_match_scene(
    const SceneView* scene, const HudState* hud, const CameraView* camera, Stadium* stadium, double alpha,
    const RenderState* rs
)
{
    begin_3d_render(rs);
    const CameraPose pose = camera_director_pose_at(&hud->director, camera, alpha);
    const SceneLight light = scene_light_summer_evening();
    const float sky_time = (float)((double)hud->sky_ticks + alpha) * ((float)UPDATE_INTERVAL / 1000.0f);
    render_set_3d_camera(pose.eye, pose.target, CAMERA_UP);
    render_set_scene_light(&light);
    render_draw_sky_dome(sky_time);

    // The board shows the phase being played; once the match has ended, the phase it ended in, still lit.
    const HudFigures figures = hud_figures(scene);
    int board_runs[2] = {figures.runs[0], figures.runs[1]};
    if (scene->ended != NULL) {
        const int ended_runs[4][2] = {
            {scene->ended->period0_runs[0], scene->ended->period0_runs[1]},
            {scene->ended->period1_runs[0], scene->ended->period1_runs[1]},
            {scene->ended->period2_runs[0], scene->ended->period2_runs[1]},
            {scene->ended->period3_runs[0], scene->ended->period3_runs[1]},
        };
        const MatchPhaseKind last =
            match_phase_last_played(scene->ended->final_period, scene->ended->standalone_contest);
        board_runs[0] = ended_runs[last][0];
        board_runs[1] = ended_runs[last][1];
    }
    const StadiumDrawParams stadium_params = {
        .scoreboard = stadium_scoreboard_for_matchup(
            scene->teams, scene->num_teams, scene->rules->scoreboard.teams[0].value - 1,
            scene->rules->scoreboard.teams[1].value - 1, board_runs[0], board_runs[1], i18n_get_language()
        ),
        .mood = hud->crowd_mood,
    };
    stadium_draw(stadium, &stadium_params);
    if (hud->trophy_ticks >= 0) {
        const float shown = (float)((double)hud->trophy_ticks + alpha) * ((float)UPDATE_INTERVAL / 1000.0f);
        stadium_draw_trophy(stadium, scene->field->pitch_plate.x, scene->field->pitch_plate.z, shown);
    }

    // The sideline pelituomari watches what the ball-following camera watches: its focus is already a calm spring on
    // the ball, so he turns smoothly without state of his own, even while the director frames something else.
    draw_game_frame(
        scene->match, &scene->rules->scoreboard, scene->teams, scene->num_teams, scene->players,
        camera_view_pose_at(camera, alpha).target, alpha
    );
}

void draw_game_screen(
    const SceneView* scene, const HudState* hud, const CameraView* camera, Stadium* stadium, double alpha,
    const PointerState* pointer, const RenderState* rs
)
{
    // While paused, freeze interpolation at the latest simulated tick so the field stays rock-solid
    // behind the dimmed pause overlay.
    const double effective_alpha = scene->paused ? 1.0 : alpha;
    draw_match_scene(scene, hud, camera, stadium, effective_alpha, rs);

    // statistics - Switch to 2D
    begin_2d_render(rs);
    draw_statistics_2d(scene, hud, effective_alpha, scene->paused ? NULL : pointer, rs);
    if (scene->paused) {
        render_blur_screen(rs, 1.35f);
        begin_2d_render(rs);
        draw_pause_overlay_2d(scene, hud, pointer, rs);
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
    f.runs[0] = scoreboard->teams[0].runs;
    f.runs[1] = scoreboard->teams[1].runs;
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

static const char* hud_info_event_text(GameEventType event)
{
    switch (event) {
    case EVENT_OUT:
        return i18n_get(STR_HUD_OUT);
    case EVENT_WOUNDED:
        return i18n_get(STR_HUD_WOUNDED);
    case EVENT_RUN_SCORED:
        return i18n_get(STR_HUD_RUN);
    case EVENT_OUT_OF_BOUNDS:
        return i18n_get(STR_HUD_FOUL);
    case EVENT_STRIKE:
        return i18n_get(STR_HUD_STRIKE);
    case EVENT_BALL:
        return i18n_get(STR_HUD_BALL);
    case EVENT_INNING_ENDING:
        return i18n_get(STR_HUD_INNING_ENDING);
    case EVENT_NEXT_PAIR:
        return i18n_get(STR_HUD_NEXT_PAIR);
    case EVENT_TWO_RUNS_SCORED:
        return i18n_get(STR_HUD_TWO_RUNS);
    case EVENT_DECISIVE_RUN:
        return i18n_get(STR_HUD_DECISIVE_RUN);
    case EVENT_MATCH_ENDING:
        return i18n_get(STR_HUD_MATCH_ENDING);
    case EVENT_NONE:
    default:
        return "";
    }
}

static void draw_hud_text_fit_rgba(
    const char* text, float x, float y, float max_width, float size, float r, float g, float b, float a
)
{
    if (!text || text[0] == '\0') return;
    unsigned int len = (unsigned int)strlen(text);
    float fitted = font_atlas_fit_size(get_font_atlas(), text, len, max_width, size, 16.0f);
    float draw_y = y + (size - fitted) * 0.5f;
    print_text_2d_rgba(text, len, x, draw_y, fitted, r, g, b, a);
}

static void draw_hud_text_center_rgba(
    const char* text, float center_x, float y, float max_width, float size, float r, float g, float b, float a
)
{
    if (!text || text[0] == '\0') return;
    unsigned int len = (unsigned int)strlen(text);
    float fitted = font_atlas_fit_size(get_font_atlas(), text, len, max_width, size, 16.0f);
    float w = get_text_width_2d(text, len, fitted);
    float draw_y = y + (size - fitted) * 0.5f;
    print_text_2d_rgba(text, len, center_x - w * 0.5f, draw_y, fitted, r, g, b, a);
}

static UiRect hud_top_banner_rect(float top_y, int compact)
{
    if (compact) {
        return (UiRect){748.0f, top_y + 20.0f, 1148.0f, 174.0f};
    }
    return (UiRect){520.0f, top_y + 18.0f, 880.0f, 108.0f};
}

static void hud_offer_button_rects(float top_y, int compact, UiRect* out_primary, UiRect* out_secondary)
{
    UiRect card = hud_top_banner_rect(top_y, compact);
    const float pad_x = compact ? 24.0f : 22.0f;
    const float gap = compact ? 22.0f : 18.0f;
    const float btn_h = compact ? 58.0f : 44.0f;
    const float btn_y = card.y + card.h - btn_h - (compact ? 16.0f : 12.0f);
    const float btn_w = (card.w - pad_x * 2.0f - gap) * 0.5f;
    if (out_primary) {
        *out_primary = (UiRect){card.x + pad_x, btn_y, btn_w, btn_h};
    }
    if (out_secondary) {
        *out_secondary = (UiRect){card.x + pad_x + btn_w + gap, btn_y, btn_w, btn_h};
    }
}

static UiRect hud_skip_return_rect(float top_y, int compact)
{
    if (compact) {
        return (UiRect){1560.0f, top_y + 204.0f, 336.0f, 68.0f};
    }
    return (UiRect){1620.0f, top_y + 24.0f, 276.0f, 56.0f};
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
        snprintf(detail, detail_size, i18n_get(STR_HUD_INNING_FMT), phase.inning);
        break;
    case MATCH_PHASE_HOMERUN_CONTEST:
        if (phase.contest_round > 1) {
            snprintf(caption, caption_size, i18n_get(STR_PHASE_CONTEST_ROUND_FMT), phase.contest_round);
        } else {
            snprintf(caption, caption_size, "%s", match_phase_name(phase.kind, lang));
        }
        snprintf(detail, detail_size, i18n_get(STR_HUD_PAIR_FMT), figures->pair_number, figures->pair_count);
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
        snprintf(name_out, name_size, "%s %s", i18n_get(STR_JOKER_SHORT), batter_name);
    } else if (figures->batter_number > 0) {
        snprintf(name_out, name_size, "%d. %s", figures->batter_number, batter_name);
    } else {
        snprintf(name_out, name_size, "%s", batter_name);
    }

    const int pid = team_player_id(batting_team_index, index);
    if (out_speed) *out_speed = scene->match->players[pid].attributes.speed;
    if (out_power) *out_power = scene->match->players[pid].attributes.power;
}

static void draw_hud_scorebug_2d(const SceneView* scene, const HudFigures* figures, float top_y, int compact)
{
    const Scoreboard* sb = &scene->rules->scoreboard;
    const int bat_idx = get_batting_team_index(sb);
    const Language lang = i18n_get_language();

    const UiRect card =
        compact ? (UiRect){24.0f, top_y + 20.0f, 700.0f, 174.0f} : (UiRect){24.0f, top_y + 18.0f, 464.0f, 118.0f};
    const float header_h = compact ? 48.0f : 36.0f;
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

    const float outs_area_w = (figures->outs >= 0) ? (compact ? 124.0f : 90.0f) : 12.0f;
    const float hdr_font = compact ? 30.0f : 21.0f;
    draw_hud_text_fit_rgba(
        header_text, card.x + 14.0f, card.y + (header_h - hdr_font) * 0.5f, card.w - outs_area_w - 22.0f, hdr_font,
        0.94f, 0.99f, 0.80f, 1.0f
    );

    if (figures->outs >= 0) {
        const float pip_r = compact ? 11.5f : 8.5f;
        const float pip_step = compact ? 32.0f : 24.0f;
        const float pip_cy = card.y + header_h * 0.5f;
        const float first_cx = card.x + card.w - (compact ? 92.0f : 68.0f);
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
    const float team_font = compact ? 38.0f : 27.0f;
    const float score_col_w = compact ? 96.0f : 68.0f;
    const float badge_w = compact ? 54.0f : 40.0f;
    const float badge_h = compact ? 36.0f : 25.0f;
    const float badge_font = compact ? 24.0f : 18.0f;

    // Resolve active match kits (including away clash variant for Team 2) so HUD swatches match the field.
    TeamKit active_kits[2];
    int has_kits = (scene->teams != NULL && scene->num_teams > 0);
    if (has_kits) {
        for (int t = 0; t < 2; t++) {
            int ridx = sb->teams[t].value - 1;
            active_kits[t] = (ridx >= 0 && ridx < scene->num_teams) ? scene->teams[ridx].kit : kit_default_for_index(t);
        }
        if (kit_colors_clash(&active_kits[0], &active_kits[1])) {
            active_kits[1] = kit_make_away_variant(&active_kits[1]);
        }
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

        float name_x = card.x + (compact ? 18.0f : 14.0f);
        if (has_kits) {
            const float sw_w = compact ? 18.0f : 14.0f;
            const float sw_h = compact ? 34.0f : 24.0f;
            ui_draw_kit_swatch((UiRect){name_x, ry + (row_h - sw_h) * 0.5f, sw_w, sw_h}, &active_kits[t]);
            name_x += sw_w + (compact ? 10.0f : 8.0f);
        }
        TeamControlMode ctrl = sb->teams[t].control;
        if (!team_is_ai(ctrl)) {
            UiRect badge = {name_x, ry + (row_h - badge_h) * 0.5f, badge_w, badge_h};
            ui_draw_player_badge(badge, ctrl, badge_font);
            name_x += badge_w + (compact ? 12.0f : 10.0f);
        }

        char team_label[64];
        format_team_label(&mt, t, lang, team_label, sizeof(team_label));
        draw_hud_text_fit_rgba(
            team_label, name_x, ry + (row_h - team_font) * 0.5f, (card.x + card.w - score_col_w - 12.0f) - name_x,
            team_font, 0.05f, 0.08f, 0.03f, is_batting ? 1.0f : 0.78f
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
            team_font, 0.04f, 0.07f, 0.02f, 1.0f
        );
    }

    ui_draw_border_2d(card, 2.5f, 0.08f, 0.13f, 0.05f, 0.92f);
}

static void draw_hud_feedback_pill(
    UiRect pill, const char* text, float font_sz, float bg_r, float bg_g, float bg_b, float bg_a, float bd_r,
    float bd_g, float bd_b, float bd_a, float fg_r, float fg_g, float fg_b, float bd_w
)
{
    render_draw_rect_2d(pill.x + 4.0f, pill.y + 4.0f, pill.w, pill.h, 0.03f, 0.05f, 0.02f, 0.24f);
    render_draw_rect_2d(pill.x, pill.y, pill.w, pill.h, bg_r, bg_g, bg_b, bg_a);
    ui_draw_border_2d(pill, bd_w, bd_r, bd_g, bd_b, bd_a);
    draw_hud_text_center_rgba(
        text, pill.x + pill.w * 0.5f, pill.y + (pill.h - font_sz) * 0.5f, pill.w - 32.0f, font_sz, fg_r, fg_g, fg_b,
        1.0f
    );
}

static void draw_hud_top_banner_2d(
    const SceneView* scene, const HudState* hud, const HudFigures* figures, float top_y, int compact,
    const PointerState* pointer
)
{
    const Scoreboard* sb = &scene->rules->scoreboard;
    const int bat_idx = get_batting_team_index(sb);
    const int catch_idx = (bat_idx + 1) % 2;
    const TeamControlMode bat_ctrl = sb->teams[bat_idx].control;
    const TeamControlMode catch_ctrl = sb->teams[catch_idx].control;
    const InputProfile* profile = input_profile_get_active();
    const KeyBindings* bindings = key_config_get_active();
    const Language lang = i18n_get_language();

    // Dead-ball return skip button (top-right sky, never overlapping the center callout banner).
    if (scene->match->return_play.kind != RETURN_NONE && (!team_is_ai(bat_ctrl) || !team_is_ai(catch_ctrl))) {
        const TeamControlMode human_ctrl = !team_is_ai(bat_ctrl) ? bat_ctrl : catch_ctrl;
        const int pad_idx = (human_ctrl == CONTROL_PLAYER_2) ? 1 : 0;
        const char* act_key = input_profile_control_label(profile, bindings, pad_idx, INPUT_CONTROL_ACTION, lang);
        char skip_lbl[64];
        snprintf(skip_lbl, sizeof(skip_lbl), "%s  (%s)", i18n_get(STR_HUD_SKIP_RETURN), act_key);
        ui_draw_button(
            hud_skip_return_rect(top_y, compact), skip_lbl, compact ? 30.0f : 24.0f, UI_BTN_NORMAL, 0, 1, pointer
        );
    }

    // Slot A (Interactive Decision): Free Walk or Batter Selection — ALWAYS shown immediately when open
    // so referee announcements like "VÄÄRÄ" or "PALO" never hide an actionable human prompt.
    const int has_offer =
        (!team_is_ai(bat_ctrl) && (scene->match->offers.free_walk == 1 || scene->match->offers.batter_seat == 1));
    if (has_offer) {
        const UiRect card = hud_top_banner_rect(top_y, compact);
        UiRect btn_primary = {0};
        UiRect btn_secondary = {0};
        hud_offer_button_rects(top_y, compact, &btn_primary, &btn_secondary);

        render_draw_rect_2d(card.x + 5.0f, card.y + 5.0f, card.w, card.h, 0.04f, 0.07f, 0.02f, 0.24f);
        render_draw_rect_2d(card.x, card.y, card.w, card.h, 0.93f, 0.98f, 0.80f, 0.95f);
        ui_draw_border_2d(card, 2.5f, 0.08f, 0.13f, 0.05f, 0.92f);

        const int pad_idx = (bat_ctrl == CONTROL_PLAYER_2) ? 1 : 0;
        const char* act_key = input_profile_control_label(profile, bindings, pad_idx, INPUT_CONTROL_ACTION, lang);
        const char* sec_key =
            input_profile_control_label(profile, bindings, pad_idx, INPUT_CONTROL_SECOND_ACTION, lang);

        char title[96];
        char pri_lbl[64];
        char sec_lbl[64];
        if (scene->match->offers.free_walk == 1) {
            snprintf(title, sizeof(title), "%s", i18n_get(STR_HUD_FREE_WALK_PROMPT));
            snprintf(pri_lbl, sizeof(pri_lbl), "%s  (%s)", i18n_get(STR_HUD_OFFER_TAKE), act_key);
            snprintf(sec_lbl, sizeof(sec_lbl), "%s  (%s)", i18n_get(STR_HUD_OFFER_DECLINE), sec_key);
        } else {
            char batter_name[64];
            int spd = 0, pow = 0;
            format_hud_batter_labels(scene, figures, batter_name, sizeof(batter_name), &spd, &pow);
            snprintf(title, sizeof(title), "%s", batter_name);
            snprintf(pri_lbl, sizeof(pri_lbl), "%s  (%s)", i18n_get(STR_HUD_OFFER_SELECT), act_key);
            snprintf(sec_lbl, sizeof(sec_lbl), "%s  (%s)", i18n_get(STR_HUD_OFFER_NEXT), sec_key);
        }

        const float title_sz = compact ? 38.0f : 30.0f;
        draw_hud_text_center_rgba(
            title, card.x + card.w * 0.5f, card.y + (compact ? 18.0f : 12.0f), card.w - 40.0f, title_sz, 0.05f, 0.08f,
            0.03f, 1.0f
        );

        const float btn_font = compact ? 30.0f : 24.0f;
        ui_draw_button(btn_primary, pri_lbl, btn_font, UI_BTN_PRIMARY, 0, 1, pointer);
        ui_draw_button(btn_secondary, sec_lbl, btn_font, UI_BTN_NORMAL, 0, 1, pointer);
    }

    // Slot B (Transient Broadcast Callout / Hint — strictly 1 item max, never an unbounded stack):
    // Priority: 1) time-critical 0.5 s koppi drop cue, 2) referee callout, 3) RuleId refusal / §24 cue.
    // When Slot A (offer) is also open, Slot B sits cleanly beside it in the top-right sky (wide) or
    // as a slim ribbon directly beneath it in the open sky (compact), so neither ever hides the other.
    if (!team_is_ai(catch_ctrl) && scene->match->ball.holder != -1 &&
        scene->rules->referee.wounding_evaluation_active == 1) {
        const int pad_idx = (catch_ctrl == CONTROL_PLAYER_2) ? 1 : 0;
        const char* act_key = input_profile_control_label(profile, bindings, pad_idx, INPUT_CONTROL_ACTION, lang);
        char cue[96];
        snprintf(cue, sizeof(cue), i18n_get(STR_HINT_DROP_KOPPI_FMT), act_key);

        UiRect pill;
        if (has_offer) {
            pill = compact ? (UiRect){748.0f, top_y + 204.0f, 1148.0f, 60.0f}
                           : (UiRect){1428.0f, top_y + 18.0f, 468.0f, 108.0f};
        } else {
            const float w = compact ? 760.0f : 560.0f;
            const float h = compact ? 76.0f : 56.0f;
            const float x = compact ? (748.0f + (1148.0f - w) * 0.5f) : (((float)VIRTUAL_WIDTH - w) * 0.5f);
            pill = (UiRect){x, top_y + (compact ? 32.0f : 24.0f), w, h};
        }
        draw_hud_feedback_pill(
            pill, cue, compact ? 34.0f : 28.0f, 1.0f, 0.91f, 0.42f, 0.96f, 0.08f, 0.13f, 0.05f, 0.94f, 0.05f, 0.08f,
            0.03f, 2.5f
        );
        return;
    }

    if (hud->info_event_timer != -1 && hud->info_event != EVENT_NONE) {
        const char* text = hud_info_event_text(hud->info_event);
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

        UiRect pill;
        float font_sz;
        if (has_offer) {
            pill = compact ? (UiRect){748.0f, top_y + 204.0f, 1148.0f, 60.0f}
                           : (UiRect){1428.0f, top_y + 18.0f, 468.0f, 108.0f};
            font_sz = compact ? 38.0f : 34.0f;
        } else {
            const float w = compact ? 680.0f : 560.0f;
            const float h = compact ? 92.0f : 68.0f;
            const float x = compact ? (748.0f + (1148.0f - w) * 0.5f) : (((float)VIRTUAL_WIDTH - w) * 0.5f);
            pill = (UiRect){x, top_y + (compact ? 28.0f : 22.0f), w, h};
            font_sz = compact ? 48.0f : 38.0f;
        }
        draw_hud_feedback_pill(
            pill, text, font_sz, 0.11f, 0.17f, 0.08f, 0.95f, br, bg, bb, 0.96f, 0.97f, 0.99f, 0.84f, 3.0f
        );
        return;
    }

    const char* hint_text = NULL;
    if (hud->hint_timer != -1) {
        StringId sid = hud_hint_string_for_rule(hud->hint_rule);
        if (sid != STR_COUNT) hint_text = i18n_get(sid);
    } else if (should_show_pitch_rights_cue(scene)) {
        hint_text = i18n_get(STR_HINT_PITCH_RIGHTS);
    }

    if (hint_text != NULL) {
        UiRect pill;
        float font_sz;
        if (has_offer) {
            pill = compact ? (UiRect){748.0f, top_y + 204.0f, 1148.0f, 58.0f}
                           : (UiRect){1428.0f, top_y + 34.0f, 468.0f, 76.0f};
            font_sz = compact ? 32.0f : 24.0f;
        } else {
            const float w = compact ? 920.0f : 680.0f;
            const float h = compact ? 74.0f : 54.0f;
            const float x = compact ? (748.0f + (1148.0f - w) * 0.5f) : (((float)VIRTUAL_WIDTH - w) * 0.5f);
            pill = (UiRect){x, top_y + (compact ? 34.0f : 24.0f), w, h};
            font_sz = compact ? 34.0f : 26.0f;
        }
        draw_hud_feedback_pill(
            pill, hint_text, font_sz, 0.96f, 0.99f, 0.84f, 0.94f, 0.08f, 0.13f, 0.05f, 0.88f, 0.06f, 0.10f, 0.04f, 2.5f
        );
    }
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
    int compact
)
{
    render_draw_rect_2d(card.x, card.y, card.w, card.h, 0.94f, 0.98f, 0.84f, 0.78f);
    ui_draw_border_2d(card, 2.0f, 0.08f, 0.13f, 0.05f, 0.72f);

    const float pad_x = compact ? 14.0f : 12.0f;
    const float badge_w = compact ? 52.0f : 42.0f;
    const float badge_h = compact ? 38.0f : 28.0f;
    const float badge_font = compact ? 24.0f : 18.0f;
    UiRect badge = {card.x + pad_x, card.y + (card.h - badge_h) * 0.5f, badge_w, badge_h};
    ui_draw_player_badge(badge, control, badge_font);

    // Concise contextual gesture label beside the badge (bright when live, calm muted cue when idle).
    const char* role_lbl = NULL;
    int role_live = 0;
    if (is_batting) {
        role_lbl = i18n_get(STR_HUD_METER_SWING);
        role_live =
            (hud->curr_swing_meter >= 0.0f || scene->input->swing_widget.beat == SWING_BEAT_LOADED ||
             scene->input->swing_widget.beat == SWING_BEAT_COMMITTED);
    } else {
        if (scene->input->pitch_widget.meter.mode != WIDGET_IDLE) {
            role_lbl = i18n_get(STR_HUD_METER_PITCH);
            role_live = 1;
        } else if (scene->input->throw_widget.meter.mode != WIDGET_IDLE || scene->input->throw_widget.power_committed) {
            role_lbl = i18n_get(STR_HUD_METER_THROW);
            role_live = 1;
        } else if (scene->match->ball.holder != -1 &&
                   scene->match->catching.controlled_fielder == scene->match->fielding_posts.baseman[0]) {
            role_lbl = i18n_get(STR_HUD_METER_PITCH);
        } else {
            role_lbl = i18n_get(STR_HUD_METER_THROW);
        }
    }

    const float lbl_w = compact ? 106.0f : 82.0f;
    const float lbl_font = compact ? 26.0f : 21.0f;
    if (role_lbl) {
        draw_hud_text_fit_rgba(
            role_lbl, badge.x + badge.w + 10.0f, card.y + (card.h - lbl_font) * 0.5f, lbl_w - 6.0f, lbl_font, 0.06f,
            0.10f, 0.04f, role_live ? 0.98f : 0.54f
        );
    }

    const float meter_x = badge.x + badge.w + lbl_w + 8.0f;
    const float meter_w = (card.x + card.w - pad_x) - meter_x;
    const float meter_h = compact ? 46.0f : 36.0f;
    const float meter_y = card.y + (card.h - meter_h) * 0.5f;
    const float marker_w = compact ? 12.0f : 8.0f;
    const float border = compact ? 5.0f : 3.0f;
    const float overhang = compact ? 10.0f : 7.0f;
    const float frame = compact ? 3.0f : 2.5f;

    render_draw_rect_2d(
        meter_x - frame, meter_y - frame, meter_w + frame * 2.0f, meter_h + frame * 2.0f, 0.08f, 0.11f, 0.05f, 0.92f
    );
    draw_texture_2d(screen_assets.meter_texture, meter_x, meter_y, meter_w, meter_h);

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

static void draw_hud_meters_zone(const SceneView* scene, const HudState* hud, double alpha, UiRect zone, int compact)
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
        float w = compact ? zone.w : ((zone.w > 640.0f) ? 640.0f : zone.w);
        UiRect card = {zone.x + (zone.w - w) * 0.5f, zone.y, w, zone.h};
        draw_hud_player_meter_card(scene, hud, alpha, card, ctrl, is_batting, compact);
        return;
    }

    // 2 humans: two dedicated meters side-by-side (P1 left, P2 right) — never overlapping.
    const float gap = compact ? 18.0f : 16.0f;
    const float half_w = (zone.w - gap) * 0.5f;
    UiRect left_card = {zone.x, zone.y, half_w, zone.h};
    UiRect right_card = {zone.x + half_w + gap, zone.y, half_w, zone.h};
    draw_hud_player_meter_card(scene, hud, alpha, left_card, CONTROL_PLAYER_1, p1_bat, compact);
    draw_hud_player_meter_card(scene, hud, alpha, right_card, CONTROL_PLAYER_2, p2_bat, compact);
}

static float clamp01(float v)
{
    if (v < 0.0f) return 0.0f;
    if (v > 1.0f) return 1.0f;
    return v;
}

// 2D pesäpallo base diamond radar (Down=K/H, Left=1, Right=2, Up=3), visually matching the exact
// 4-direction controls while drawing the authentic K -> 1 -> 2 -> 3 -> K pesäpallo zig-zag path
// and highlighting armed/leading runners in warm amber-gold.
static void draw_hud_base_diamond(const SceneView* scene, UiRect card, int compact)
{
    render_draw_rect_2d(card.x + 4.0f, card.y + 4.0f, card.w, card.h, 0.04f, 0.07f, 0.02f, 0.22f);
    render_draw_rect_2d(card.x, card.y, card.w, card.h, 0.92f, 0.98f, 0.80f, 0.94f);
    ui_draw_border_2d(card, 2.5f, 0.08f, 0.13f, 0.05f, 0.90f);

    const float cx = card.x + card.w * 0.5f;
    const float cy = card.y + card.h * 0.5f;
    const float pad_y = compact ? 24.0f : 18.0f;
    const float pad_x = compact ? 52.0f : 38.0f;

    // Base node coordinates indexed by BaseID (0=Home/Down, 1=First/Left, 2=Second/Right, 3=Third/Up).
    const float bx[4] = {cx, card.x + pad_x, card.x + card.w - pad_x, cx};
    const float by[4] = {card.y + card.h - pad_y, cy + card.h * 0.06f, cy - card.h * 0.06f, card.y + pad_y};

    // Authentic pesäpallo running path: K -> 1 -> 2 -> 3 -> K.
    const float line_w = compact ? 4.8f : 3.4f;
    ui_draw_line_2d(bx[0], by[0], bx[1], by[1], line_w, 0.08f, 0.14f, 0.05f, 0.68f);
    ui_draw_line_2d(bx[1], by[1], bx[2], by[2], line_w, 0.08f, 0.14f, 0.05f, 0.68f);
    ui_draw_line_2d(bx[2], by[2], bx[3], by[3], line_w, 0.08f, 0.14f, 0.05f, 0.68f);
    ui_draw_line_2d(bx[3], by[3], bx[0], by[0], line_w, 0.08f, 0.14f, 0.05f, 0.45f);

    const Scoreboard* sb = &scene->rules->scoreboard;
    const int bat_idx = get_batting_team_index(sb);
    const TeamControlMode bat_ctrl = sb->teams[bat_idx].control;

    const float pad_r = compact ? 14.5f : 10.5f;
    const float lbl_sz = compact ? 25.0f : 18.0f;
    const char* base_lbls[4] = {i18n_get(STR_HUD_HOME_SHORT), "1", "2", "3"};

    // Draw base pads + amber-gold armed/leading rings.
    for (int b = 0; b < 4; b++) {
        int runner = get_base_controller(scene->match, &scene->rules->referee, (BaseID)b);
        int armed_or_leading = 0;
        if (runner != -1) {
            if (scene->match->players[runner].batting.presence.state == PLAYER_STATE_LEADING) {
                armed_or_leading = 1;
            } else if (!team_is_ai(bat_ctrl) && scene->match->runner_commitments.armed[b] == 1) {
                armed_or_leading = 1;
            }
        }
        if (armed_or_leading) {
            ui_draw_diamond_2d(bx[b], by[b], pad_r + (compact ? 9.0f : 7.0f), 0.96f, 0.68f, 0.08f, 0.92f);
            ui_draw_diamond_2d(bx[b], by[b], pad_r + (compact ? 5.0f : 4.0f), 1.0f, 0.96f, 0.72f, 0.96f);
        }
        ui_draw_diamond_2d(bx[b], by[b], pad_r + 2.0f, 0.08f, 0.13f, 0.05f, 0.92f);
        ui_draw_diamond_2d(bx[b], by[b], pad_r, 0.96f, 0.99f, 0.88f, 0.98f);
    }

    // Crisp base labels tucked outside each pad so they never collide with runner dots.
    draw_hud_text_center_rgba(
        base_lbls[3], bx[3] + pad_r + 14.0f, by[3] - lbl_sz * 0.5f, 28.0f, lbl_sz, 0.08f, 0.13f, 0.05f, 0.85f
    );
    draw_hud_text_center_rgba(
        base_lbls[0], bx[0] + pad_r + 14.0f, by[0] - lbl_sz * 0.5f, 28.0f, lbl_sz, 0.08f, 0.13f, 0.05f, 0.85f
    );
    draw_hud_text_center_rgba(
        base_lbls[1], bx[1] - pad_r - 14.0f, by[1] - lbl_sz * 0.5f, 28.0f, lbl_sz, 0.08f, 0.13f, 0.05f, 0.85f
    );
    draw_hud_text_center_rgba(
        base_lbls[2], bx[2] + pad_r + 14.0f, by[2] - lbl_sz * 0.5f, 28.0f, lbl_sz, 0.08f, 0.13f, 0.05f, 0.85f
    );

    // Draw live runners in batting team's player-identity color (or forest ink when AI is batting).
    float runner_col[4];
    ui_player_identity_rgba(bat_ctrl, runner_col);
    const float dot_r = compact ? 10.5f : 7.8f;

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

static void draw_hud_batter_and_count_card(const SceneView* scene, const HudFigures* figures, UiRect card, int compact)
{
    render_draw_rect_2d(card.x, card.y, card.w, card.h, 0.94f, 0.98f, 0.84f, 0.82f);
    ui_draw_border_2d(card, 2.0f, 0.08f, 0.13f, 0.05f, 0.72f);

    const float pad_x = compact ? 18.0f : 14.0f;
    const float count_col_w = compact ? 480.0f : 228.0f;
    const float divider_x = card.x + card.w - count_col_w;

    // Left section: active batter name + emerald Speed & clay-red Power mini bars.
    if (figures->batter_index >= 0) {
        char batter_label[64];
        int speed = 0;
        int power = 0;
        format_hud_batter_labels(scene, figures, batter_label, sizeof(batter_label), &speed, &power);

        const float name_font = compact ? 36.0f : 28.0f;
        const float bars_w = compact ? 250.0f : 168.0f;
        const float name_max_w = (divider_x - bars_w - 22.0f) - (card.x + pad_x);
        draw_hud_text_fit_rgba(
            batter_label, card.x + pad_x, card.y + (card.h - name_font) * 0.5f, name_max_w, name_font, 0.04f, 0.07f,
            0.02f, 1.0f
        );

        const float bx = divider_x - bars_w - 14.0f;
        const float bar_h = compact ? 16.0f : 12.0f;
        const float stat_font = compact ? 22.0f : 17.0f;
        const float lbl_w = compact ? 44.0f : 34.0f;
        const float bar_w = bars_w - lbl_w - 6.0f;

        char s_buf[16];
        char p_buf[16];
        const int is_en = (i18n_get_language() == LANG_EN);
        snprintf(s_buf, sizeof(s_buf), "%c%d", is_en ? 'S' : 'N', speed);
        snprintf(p_buf, sizeof(p_buf), "%c%d", is_en ? 'P' : 'V', power);

        float row1_y = card.y + (compact ? 14.0f : 12.0f);
        float row2_y = card.y + card.h - (compact ? 32.0f : 26.0f);
        draw_hud_text_fit_rgba(s_buf, bx, row1_y - 2.0f, lbl_w, stat_font, 0.06f, 0.24f, 0.12f, 0.96f);
        ui_draw_rating_bar(bx + lbl_w, row1_y + 1.0f, bar_w, bar_h, (float)speed, 5.0f, 0);

        draw_hud_text_fit_rgba(p_buf, bx, row2_y - 2.0f, lbl_w, stat_font, 0.48f, 0.12f, 0.07f, 0.96f);
        ui_draw_rating_bar(bx + lbl_w, row2_y + 1.0f, bar_w, bar_h, (float)power, 5.0f, 1);
    } else {
        // Between batters or ball in flight: show the batting club + remaining jokers so the card is never empty.
        const Scoreboard* sb = &scene->rules->scoreboard;
        const int bat_idx = get_batting_team_index(sb);
        const Language lang = i18n_get_language();
        MatchTeams mt = {
            .team_data = scene->teams,
            .num_teams = (scene->num_teams > 0) ? scene->num_teams : 16,
            .team_ids = {sb->teams[0].value - 1, sb->teams[1].value - 1},
        };
        char club_label[64];
        format_team_label(&mt, bat_idx, lang, club_label, sizeof(club_label));

        const float name_font = compact ? 34.0f : 26.0f;
        const int jokers =
            (figures->phase.kind == MATCH_PHASE_HOMERUN_CONTEST) ? 0 : scene->rules->half_inning.jokers_left;
        const float joker_w = (jokers > 0) ? (compact ? 128.0f : 96.0f) : 0.0f;
        draw_hud_text_fit_rgba(
            club_label, card.x + pad_x, card.y + (card.h - name_font) * 0.5f,
            (divider_x - joker_w - 22.0f) - (card.x + pad_x), name_font, 0.08f, 0.14f, 0.05f, 0.78f
        );
        if (jokers > 0) {
            char j_buf[24];
            snprintf(j_buf, sizeof(j_buf), "%s ×%d", i18n_get(STR_JOKER_SHORT), jokers);
            const float j_font = compact ? 28.0f : 22.0f;
            draw_hud_text_center_rgba(
                j_buf, divider_x - joker_w * 0.5f - 8.0f, card.y + (card.h - j_font) * 0.5f, joker_w - 8.0f, j_font,
                0.11f, 0.36f, 0.16f, 0.88f
            );
        }
    }

    // Subtle divider between batter and Balls/Strikes count.
    render_draw_rect_2d(divider_x, card.y + 10.0f, 2.0f, card.h - 20.0f, 0.08f, 0.13f, 0.05f, 0.22f);

    // Right section: Wrong pitches (Väärät — unbounded in pesäpallo, highlighted in warm amber at 1+/2+)
    // and Strikes (Lyönnit — strictly 0..3, with 3 authentic crimson strike diamonds).
    char ball_str[32];
    char strike_str[32];
    snprintf(ball_str, sizeof(ball_str), i18n_get(STR_HUD_BALLS_FMT), figures->balls);
    snprintf(strike_str, sizeof(strike_str), i18n_get(STR_HUD_STRIKES_FMT), figures->strikes);

    if (compact) {
        const float font_sz = 34.0f;
        const float cy = card.y + (card.h - font_sz) * 0.5f;
        if (figures->balls > 0) {
            UiRect bp = {divider_x + 12.0f, card.y + 8.0f, 218.0f, card.h - 16.0f};
            float alpha_tint = (figures->balls >= 2) ? 0.85f : 0.45f;
            render_draw_rect_2d(bp.x, bp.y, bp.w, bp.h, 0.98f, 0.78f, 0.22f, alpha_tint);
            ui_draw_border_2d(bp, 1.5f, 0.08f, 0.13f, 0.05f, 0.55f);
        }
        draw_hud_text_fit_rgba(ball_str, divider_x + 20.0f, cy, 206.0f, font_sz, 0.06f, 0.10f, 0.04f, 0.96f);
        draw_hud_text_fit_rgba(strike_str, divider_x + 245.0f, cy, 220.0f, font_sz, 0.06f, 0.10f, 0.04f, 0.96f);
    } else {
        const float font_sz = 23.0f;
        if (figures->balls > 0) {
            UiRect bp = {divider_x + 8.0f, card.y + 8.0f, count_col_w - 16.0f, 34.0f};
            float alpha_tint = (figures->balls >= 2) ? 0.88f : 0.48f;
            render_draw_rect_2d(bp.x, bp.y, bp.w, bp.h, 0.98f, 0.78f, 0.22f, alpha_tint);
            ui_draw_border_2d(bp, 1.5f, 0.08f, 0.13f, 0.05f, 0.62f);
        }
        draw_hud_text_fit_rgba(
            ball_str, divider_x + 14.0f, card.y + 14.0f, count_col_w - 28.0f, font_sz, 0.06f, 0.10f, 0.04f, 0.96f
        );
        draw_hud_text_fit_rgba(
            strike_str, divider_x + 14.0f, card.y + card.h - 37.0f, count_col_w - 78.0f, font_sz, 0.06f, 0.10f, 0.04f,
            0.96f
        );

        // 3 authentic strike diamonds (0..3 strikes per batter).
        const float pip_r = 6.2f;
        const float pip_step = 16.5f;
        const float pip_right = card.x + card.w - 18.0f;
        for (int s = 0; s < 3; s++) {
            float cx = pip_right - (float)(2 - s) * pip_step;
            float cy = card.y + card.h - 26.0f;
            if (s < figures->strikes) {
                ui_draw_diamond_2d(cx, cy, pip_r + 1.2f, 0.06f, 0.10f, 0.04f, 0.90f);
                ui_draw_diamond_2d(cx, cy, pip_r, 0.82f, 0.24f, 0.14f, 0.98f);
            } else {
                ui_draw_diamond_2d(cx, cy, pip_r, 0.08f, 0.13f, 0.05f, 0.42f);
                ui_draw_diamond_2d(cx, cy, pip_r - 1.8f, 0.94f, 0.98f, 0.84f, 0.96f);
            }
        }
    }
}

static void draw_statistics_wide_2d(
    const SceneView* scene, const HudState* hud, double alpha, float top_y, float bottom_y, const PointerState* pointer
)
{
    const HudFigures figures = hud_figures(scene);

    // Upper broadcast layer (sits in the open Finnish sky).
    draw_hud_scorebug_2d(scene, &figures, top_y, 0);
    draw_hud_top_banner_2d(scene, hud, &figures, top_y, 0, pointer);

    // Bottom meadow-lime tactical dock (base diamond sits cleanly flush inside the dock).
    const float dock_h = 112.0f;
    const float dock_y = bottom_y - dock_h;
    draw_texture_2d(screen_assets.hud_background, 0.0f, dock_y, (float)VIRTUAL_WIDTH, dock_h);
    render_draw_rect_2d(0.0f, dock_y, (float)VIRTUAL_WIDTH, 3.0f, 0.08f, 0.13f, 0.05f, 0.88f);

    UiRect batter_card = {20.0f, dock_y + 12.0f, 610.0f, 88.0f};
    draw_hud_batter_and_count_card(scene, &figures, batter_card, 0);

    UiRect meter_zone = {648.0f, dock_y + 12.0f, 1022.0f, 88.0f};
    draw_hud_meters_zone(scene, hud, alpha, meter_zone, 0);

    UiRect base_card = {1688.0f, dock_y + 6.0f, 212.0f, 100.0f};
    draw_hud_base_diamond(scene, base_card, 0);
}

static void draw_statistics_compact_2d(
    const SceneView* scene, const HudState* hud, double alpha, float top_y, float bottom_y, const PointerState* pointer
)
{
    const HudFigures figures = hud_figures(scene);

    // Upper broadcast layer (sits comfortably inside the 4:3 Hor+ sky margin).
    draw_hud_scorebug_2d(scene, &figures, top_y, 1);
    draw_hud_top_banner_2d(scene, hud, &figures, top_y, 1, pointer);

    // Bottom 2-row high-legibility meadow-lime tactical dock.
    const float dock_h = 188.0f;
    const float dock_y = bottom_y - dock_h;
    draw_texture_2d(screen_assets.hud_background, 0.0f, dock_y, (float)VIRTUAL_WIDTH, dock_h);
    render_draw_rect_2d(0.0f, dock_y, (float)VIRTUAL_WIDTH, 3.5f, 0.08f, 0.13f, 0.05f, 0.90f);

    UiRect batter_card = {20.0f, dock_y + 12.0f, 1554.0f, 74.0f};
    draw_hud_batter_and_count_card(scene, &figures, batter_card, 1);

    UiRect meter_zone = {20.0f, dock_y + 96.0f, 1554.0f, 80.0f};
    draw_hud_meters_zone(scene, hud, alpha, meter_zone, 1);

    UiRect base_card = {1594.0f, dock_y + 12.0f, 306.0f, 164.0f};
    draw_hud_base_diamond(scene, base_card, 1);
}

static void draw_statistics_2d(
    const SceneView* scene, const HudState* hud, double alpha, const PointerState* pointer, const RenderState* rs
)
{
    float aspect =
        render_clamp_aspect(rs->framebuffer_width, rs->framebuffer_height, MIN_ASPECT_RATIO, PERSPECTIVE_ASPECT_RATIO);
    float top_y = 0.0f;
    float bottom_y = (float)VIRTUAL_HEIGHT;
    render_compute_2d_bounds((float)VIRTUAL_WIDTH, (float)VIRTUAL_HEIGHT, aspect, &top_y, &bottom_y);

    if ((bottom_y - top_y) >= HUD_COMPACT_HEIGHT_THRESHOLD) {
        draw_statistics_compact_2d(scene, hud, alpha, top_y, bottom_y, pointer);
    } else {
        draw_statistics_wide_2d(scene, hud, alpha, top_y, bottom_y, pointer);
    }
}

static void draw_centered_text_fit(const char* text, float center_x, float y, float max_width, float size)
{
    unsigned int len = (unsigned int)strlen(text);
    float fitted = font_atlas_fit_size(get_font_atlas(), text, len, max_width, size, 18.0f);
    float w = get_text_width_2d(text, len, fitted);
    float draw_y = y + (size - fitted) * 0.5f;
    print_text_2d(text, len, center_x - w * 0.5f, draw_y, fitted);
}

static void
draw_pause_overlay_2d(const SceneView* scene, const HudState* hud, const PointerState* pointer, const RenderState* rs)
{

    float aspect =
        render_clamp_aspect(rs->framebuffer_width, rs->framebuffer_height, MIN_ASPECT_RATIO, PERSPECTIVE_ASPECT_RATIO);
    float top_y = 0.0f;
    float bottom_y = (float)VIRTUAL_HEIGHT;
    render_compute_2d_bounds((float)VIRTUAL_WIDTH, (float)VIRTUAL_HEIGHT, aspect, &top_y, &bottom_y);

    // Calm full-viewport dim over the frozen field and HUD.
    render_draw_rect_2d(0.0f, top_y, (float)VIRTUAL_WIDTH, bottom_y - top_y, 0.0f, 0.0f, 0.0f, 0.50f);

    // A calm card: the title and the two ways out. The controls have their own screen in the main menu.
    const float card_w = 760.0f;
    const float card_h = 354.0f;
    const float card_x = ((float)VIRTUAL_WIDTH - card_w) * 0.5f;
    const float card_y = 180.0f;
    const float center_x = (float)VIRTUAL_WIDTH * 0.5f;

    // Soft drop shadow + crisp black ink frame + native PNB meadow-lime card.
    render_draw_rect_2d(card_x + 8.0f, card_y + 8.0f, card_w, card_h, 0.0f, 0.0f, 0.0f, 0.35f);
    render_draw_rect_2d(card_x - 3.0f, card_y - 3.0f, card_w + 6.0f, card_h + 6.0f, 0.0f, 0.0f, 0.0f, 0.85f);
    draw_texture_2d(screen_assets.hud_background, card_x, card_y, card_w, card_h);

    draw_centered_text_fit(i18n_get(STR_PAUSE_TITLE), center_x, card_y + 40.0f, card_w - 80.0f, 66.0f);

    const char* exit_label = scene->season_fixture ? i18n_get(STR_SEASON_TITLE) : i18n_get(STR_MAIN_MENU);
    const char* items[2] = {i18n_get(STR_PAUSE_RESUME), exit_label};
    const int ptr = (hud->pause_focus == 1) ? 1 : 0;
    for (int i = 0; i < 2; i++) {
        UiButtonStyle style = (ptr == i) ? UI_BTN_PRIMARY : UI_BTN_NORMAL;
        ui_draw_button(pause_menu_item_rect(i), items[i], 42.0f, style, ptr == i, 1, pointer);
    }
}

static void init_hud(HudState* hud)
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
    hud->viewport_top_y = 0.0f;
    hud->viewport_bottom_y = (float)VIRTUAL_HEIGHT;
    hud->pause_focus = 0;
    hud->sky_ticks = 0u;
    crowd_mood_init(&hud->crowd_mood);
    camera_director_init(&hud->director);
    hud->celebration_ticks = 0;
    hud->trophy_ticks = -1;
    hud_reset_play_progress(&hud->play_progress);
}

static void hud_sample_meters(HudState* hud, const ClientInputState* input)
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

static void load_game_screen_settings(StateInfo* stateInfo, HudState* hud, CameraView* camera)
{
    stateInfo->paused = 0;
    stateInfo->announcement = EVENT_NONE;
    stateInfo->tick_facts = (TickFacts){0};
    stateInfo->tick_refusals = (TickRefusals){0};
    stateInfo->channels = (IntentChannels){0};
    init_client_input(stateInfo->client_input);
    init_hud(hud);
    engine_enter_field(stateInfo->match, stateInfo->rules, stateInfo->field_positions, stateInfo->match_rosters);
    // A new half-inning is a cut: the first frame drawn must not swoop in from wherever the camera was
    camera_view_snap(camera, camera_subject(stateInfo->match));
    camera_director_enter_match(&hud->director, stateInfo->match);
    if (stateInfo->rules->scoreboard.period == 0 && stateInfo->rules->scoreboard.inning == 0) {
        memset(&hud->stats_observer.totals, 0, sizeof(hud->stats_observer.totals));
    }
    hud_reset_stats_half_inning(&hud->stats_observer, &stateInfo->rules->scoreboard);
}

int clean_game_screen(Stadium* stadium)
{
    int result;

    screen_assets = (GameScreenAssets){0};
    stadium_clean(stadium);

    result = clean_game_frame();
    if (result != 0) {
        printf("Could not clean mutable world properly.\n");
        return -1;
    }

    return 0;
}