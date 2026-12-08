/*
    game divides into two sections, menus and the game. this is the game screen. only main.c is higher but lots of
   initialization code is still hidden to main.c. almost all visible 3d stuff is delegated to game_frame and
   immutable_world, but here we draw the skybox and some status information for user.
*/

#include <stdio.h>
#include <string.h>
#include <math.h>
#include "field.h"
#include "display.h"
#include "key_states.h"
#include "tick_outputs.h"
#include "world.h"
#include "session.h"
#include "client_input.h"
#include "immutable_world.h"
#include "game_frame.h"
#include "render.h"
#include "font.h"
#include "i18n.h"
#include "input.h"
#include "input_profile.h"
#include "key_config.h"
#include "pointer.h"
#include "text_layout.h"
#include "ui_draw.h"
#include "ui_layout.h"
#include "game_screen.h"
#include "state_validator.h"
#include "referee.h"
#include "base_control.h"
#include "rules_pure/player_utils.h"
#include "game_reset.h"
#include "match_labels.h"
#include "action_invocations.h" // swing_widget_view — the batter's bar is a client widget, never engine state

#define EVENT_TIMER_THRESHOLD (1.5 * (1 / (UPDATE_INTERVAL * 1.0f / 1000)))

typedef struct {
    RenderMesh skybox_mesh;
    RenderTexture skybox_texture;
    RenderTexture hud_background;
    RenderTexture meter_texture;
    RenderTexture batting_marker;
    RenderTexture catching_marker;
    RenderTexture bases_texture;
    RenderTexture base_marker;
} GameScreenAssets;

static GameScreenAssets screen_assets;

static void draw_skybox(void);
static void draw_statistics_2d(const SceneView* scene, const HudState* hud, double alpha, const RenderState* rs);
static void
draw_pause_overlay_2d(const SceneView* scene, const HudState* hud, const PointerState* pointer, const RenderState* rs);
static void init_hud(HudState* hud);
static void hud_sample_meters(HudState* hud, const ClientInputState* input);
static void init_camera(CameraView* camera);
static void compute_camera_pose(const BallInfo* ballInfo, const HomeRunView* home_run, Vector3D* eye, Vector3D* target);
static void snap_camera_to_ball(CameraView* camera, const BallInfo* ballInfo);
static void load_game_screen_settings(StateInfo* stateInfo, HudState* hud, CameraView* camera);

// The view's fixed parts: which way is up, where the skybox is seen from, and the light — a point so far
// away it is practically directional.
static const Vector3D CAMERA_UP = {0.0f, 1.0f, 0.0f};
static const Vector3D SKYBOX_EYE = {0.0f, 0.0f, 0.0f};
static const Vector3D LIGHT_POSITION = {LIGHT_SOURCE_POSITION_X, LIGHT_SOURCE_POSITION_Y, LIGHT_SOURCE_POSITION_Z};

int init_game_screen(StateInfo* stateInfo, HudState* hud, CameraView* camera, PlayerView* players, ResourceManager* rm)
{
    int result;

    resource_manager_load_all_game_assets(rm);

    screen_assets.skybox_mesh = resource_manager_get_model(rm, "data/models/skybox.obj");
    screen_assets.skybox_texture = resource_manager_get_texture(rm, "data/textures/skybox.png");
    screen_assets.hud_background = resource_manager_get_texture(rm, "data/textures/empty_background.png");
    screen_assets.meter_texture = resource_manager_get_texture(rm, "data/textures/meter.png");
    screen_assets.batting_marker = resource_manager_get_texture(rm, "data/textures/selectionBall1.png");
    screen_assets.catching_marker = resource_manager_get_texture(rm, "data/textures/selectionBall3.png");
    screen_assets.bases_texture = resource_manager_get_texture(rm, "data/textures/bases.png");
    screen_assets.base_marker = resource_manager_get_texture(rm, "data/textures/basesMarker.png");

    init_camera(camera);
    init_hud(hud);

    result = init_immutable_world(stateInfo, rm);
    if (result != 0) {
        printf("Could not init immutable world.");
        return -1;
    }

    result = init_game_frame(stateInfo, rm);
    if (result != 0) {
        printf("Could not init ball. Exiting.");
        return -1;
    }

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

PauseAction update_pause_menu(int* pointer, const KeyStates* keyStates, const PointerState* mouse)
{
    if (!pointer || !keyStates) return PAUSE_ACTION_NONE;

    if (mouse && mouse->active) {
        for (int i = 0; i < 2; i++) {
            UiButtonResult res = ui_button_interact(pause_menu_item_rect(i), mouse, 1);
            if (res.hovered && mouse->moved) {
                *pointer = i;
            }
            if (res.clicked) {
                *pointer = i;
                return (i == 0) ? PAUSE_ACTION_RESUME : PAUSE_ACTION_MAIN_MENU;
            }
        }
    }

    if (any_human_released(keyStates, KEY_HOME) || any_human_released(keyStates, KEY_1)) {
        return PAUSE_ACTION_RESUME;
    }

    if (any_human_released(keyStates, KEY_UP) || any_human_released(keyStates, KEY_DOWN)) {
        *pointer = (*pointer == 0) ? 1 : 0;
    }

    if (any_human_released(keyStates, KEY_2)) {
        return (*pointer == 0) ? PAUSE_ACTION_RESUME : PAUSE_ACTION_MAIN_MENU;
    }

    return PAUSE_ACTION_NONE;
}

void update_game_screen(
    StateInfo* stateInfo, HudState* hud, CameraView* camera, PlayerView* players, MenuInfo* menuInfo,
    PointerState* pointer
)
{
    const BallInfo* ballInfo = &(stateInfo->match->ball);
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
            hud->pause_pointer = 0;
            state_validator_dump(stateInfo, "Manual Pause");
            clear_released_keys(stateInfo->key_states);
            pointer_clear_edges(pointer);
            return;
        }
    } else {
        PauseAction action = update_pause_menu(&hud->pause_pointer, stateInfo->key_states, pointer);
        if (action == PAUSE_ACTION_RESUME) {
            stateInfo->paused = 0;
            hud->pause_pointer = 0;
            clear_released_keys(stateInfo->key_states);
            pointer_clear_edges(pointer);
            return;
        }
        if (action == PAUSE_ACTION_MAIN_MENU) {
            stateInfo->paused = 0;
            hud->pause_pointer = 0;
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
    // update camera
    camera->last_target = camera->target;
    camera->last_eye = camera->eye;
    compute_camera_pose(ballInfo, &camera->home_run, &camera->eye, &camera->target);

    if (update_game_frame(stateInfo, menuInfo)) {
        home_run_view_after_tick(&camera->home_run, &stateInfo->tick_facts);
        player_view_after_tick(players, &stateInfo->tick_facts);
        hud_after_tick(hud, &stateInfo->announcement);
        hud_sample_meters(hud, stateInfo->client_input);
    }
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

void draw_game_screen(
    const SceneView* scene, const HudState* hud, const CameraView* camera, double alpha, const PointerState* pointer,
    const RenderState* rs
)
{
    // While paused, freeze interpolation at the latest simulated tick so the field stays rock-solid
    // behind the dimmed pause overlay.
    const double effective_alpha = scene->paused ? 1.0 : alpha;

    // Ensure the 3D rendering state is correctly set up before drawing the game screen.
    begin_3d_render(rs);
    Vector3D look, cam, skyBoxLook;

    look.x = (float)(effective_alpha * camera->target.x + (1.0 - effective_alpha) * camera->last_target.x);
    look.y = (float)(effective_alpha * camera->target.y + (1.0 - effective_alpha) * camera->last_target.y);
    look.z = (float)(effective_alpha * camera->target.z + (1.0 - effective_alpha) * camera->last_target.z);
    cam.y = (float)(effective_alpha * camera->eye.y + (1.0 - effective_alpha) * camera->last_eye.y);
    cam.z = (float)(effective_alpha * camera->eye.z + (1.0 - effective_alpha) * camera->last_eye.z);
    cam.x = (float)(effective_alpha * camera->eye.x + (1.0 - effective_alpha) * camera->last_eye.x);
    // with skybox we move to origin
    skyBoxLook.x = look.x - cam.x;
    skyBoxLook.y = look.y - cam.y;
    skyBoxLook.z = look.z - cam.z;
    // first we draw the skybox. It should not be lit or write to the depth buffer.
    render_set_depth_write(0);
    render_set_3d_camera(SKYBOX_EYE, skyBoxLook, CAMERA_UP);
    draw_skybox();

    // Re-enable depth writes for the rest of the scene.
    render_set_depth_write(1);

    render_set_3d_camera(cam, look, CAMERA_UP);
    render_set_3d_light(LIGHT_POSITION);

    draw_immutable_world();
    draw_game_frame(scene->match, &scene->rules->scoreboard, scene->players, effective_alpha);

    // statistics - Switch to 2D
    begin_2d_render(rs);
    draw_statistics_2d(scene, hud, effective_alpha, rs);
    if (scene->paused) {
        draw_pause_overlay_2d(scene, hud, pointer, rs);
    }
}

static void draw_skybox(void)
{
    render_draw_mesh(
        screen_assets.skybox_mesh, screen_assets.skybox_texture, mat4_rotate_y(90.0f), RENDER_SHADING_UNLIT
    );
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

static void draw_hud_text_fit(const char* text, float x, float y, float max_width, float size)
{
    unsigned int len = (unsigned int)strlen(text);
    float fitted = font_atlas_fit_size(get_font_atlas(), text, len, max_width, size, 18.0f);
    float draw_y = y + (size - fitted) * 0.5f;
    print_text_2d(text, len, x, draw_y, fitted);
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
        f.batter_index = get_active_batter_index(scene->match);
    }
    if (f.batter_index >= 0) {
        f.batter_is_joker = (scene->match->players[f.batter_index].batting.joker != JOKER_REGULAR);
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
    case EVENT_NONE:
    default:
        return "";
    }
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

static int format_hud_free_walk_keys(const SceneView* scene, char* out, size_t out_size)
{
    out[0] = '\0';
    const Scoreboard* sb = &scene->rules->scoreboard;
    const int bat_idx = get_batting_team_index(sb);
    const TeamControlMode ctrl = sb->teams[bat_idx].control;
    if (team_is_ai(ctrl)) return 0;

    const int pad_idx = (ctrl == CONTROL_PLAYER_2) ? 1 : 0;
    const InputProfile* profile = input_profile_get_active();
    const KeyBindings* bindings = key_config_get_active();
    const Language lang = i18n_get_language();
    snprintf(
        out, out_size, "(%s / %s)", input_profile_control_label(profile, bindings, pad_idx, INPUT_CONTROL_ACTION, lang),
        input_profile_control_label(profile, bindings, pad_idx, INPUT_CONTROL_SECOND_ACTION, lang)
    );
    return 1;
}

static void format_hud_free_walk(const SceneView* scene, char* out, size_t out_size)
{
    const Scoreboard* sb = &scene->rules->scoreboard;
    const int bat_idx = get_batting_team_index(sb);
    const TeamControlMode ctrl = sb->teams[bat_idx].control;
    if (team_is_ai(ctrl)) {
        snprintf(out, out_size, "%s", i18n_get(STR_HUD_FREE_WALK_PROMPT));
        return;
    }
    const int pad_idx = (ctrl == CONTROL_PLAYER_2) ? 1 : 0;
    const InputProfile* profile = input_profile_get_active();
    const KeyBindings* bindings = key_config_get_active();
    const Language lang = i18n_get_language();
    snprintf(
        out, out_size, i18n_get(STR_HUD_FREE_WALK_HINT_FMT),
        input_profile_control_label(profile, bindings, pad_idx, INPUT_CONTROL_ACTION, lang),
        input_profile_control_label(profile, bindings, pad_idx, INPUT_CONTROL_SECOND_ACTION, lang)
    );
}

static int format_hud_batter_choice_cue(const SceneView* scene, char* out, size_t out_size)
{
    out[0] = '\0';
    if (scene->match->offers.batter_seat != 1) return 0;
    const Scoreboard* sb = &scene->rules->scoreboard;
    const int bat_idx = get_batting_team_index(sb);
    const TeamControlMode ctrl = sb->teams[bat_idx].control;
    if (team_is_ai(ctrl)) return 0;

    const int pad_idx = (ctrl == CONTROL_PLAYER_2) ? 1 : 0;
    const InputProfile* profile = input_profile_get_active();
    const KeyBindings* bindings = key_config_get_active();
    const Language lang = i18n_get_language();
    snprintf(
        out, out_size, i18n_get(STR_HUD_CHOOSE_BATTER_FMT),
        input_profile_control_label(profile, bindings, pad_idx, INPUT_CONTROL_ACTION, lang),
        input_profile_control_label(profile, bindings, pad_idx, INPUT_CONTROL_SECOND_ACTION, lang)
    );
    return 1;
}

static void format_hud_batter_labels(
    const SceneView* scene, const HudFigures* figures, char* name_out, size_t name_size, char* stats_out,
    size_t stats_size
)
{
    name_out[0] = '\0';
    stats_out[0] = '\0';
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

    int speed = scene->match->players[index].attributes.speed;
    int power = scene->match->players[index].attributes.power;
    snprintf(stats_out, stats_size, i18n_get(STR_HUD_PLAYER_STATS_FMT), speed, power);
}

static void draw_hud_outs(int outs, float x, float y, float font_size)
{
    if (outs == 3) {
        print_text_2d("XXX", 3, x, y, font_size);
    } else if (outs == 2) {
        print_text_2d("XX", 2, x, y, font_size);
    } else if (outs == 1) {
        print_text_2d("X", 1, x, y, font_size);
    }
}

// High-contrast meter needle so red catching and blue batting markers stay unmistakable against
// every part of meter.png (green, bright yellow sweet-spot, and red right half), even on small
// phone screens. Moving needles protrude above/below the bar with a dual dark+white casing;
// static locked-power pins sit flush inside the bar with a dark ink frame.
static void draw_meter_needle(
    RenderTexture marker_tex, float x, float y, float w, float h, float border, float overhang, int is_moving
)
{
    const float ink_x = x - border;
    const float ink_w = w + border * 2.0f;
    if (is_moving) {
        const float rim = (border >= 4.0f) ? 2.0f : 1.0f;
        const float rim_overhang = overhang * 0.5f;
        render_draw_rect_2d(ink_x, y - overhang, ink_w, h + overhang * 2.0f, 0.06f, 0.08f, 0.05f, 0.96f);
        render_draw_rect_2d(
            x - rim, y - rim_overhang, w + rim * 2.0f, h + rim_overhang * 2.0f, 1.0f, 1.0f, 1.0f, 0.96f
        );
    } else {
        const float pin_border = (border >= 4.0f) ? 4.0f : 2.0f;
        render_draw_rect_2d(x - pin_border, y - 1.0f, w + pin_border * 2.0f, h + 2.0f, 0.06f, 0.08f, 0.05f, 0.92f);
    }
    draw_texture_2d(marker_tex, x, y, w, h);
}

static void draw_hud_meter(
    const SceneView* scene, const HudState* hud, double alpha, float meter_x, float meter_y, float meter_w,
    float meter_h, float marker_w, float border, float overhang
)
{
    const float frame = (border >= 4.0f) ? 3.0f : 2.0f;
    render_draw_rect_2d(
        meter_x - frame, meter_y - frame, meter_w + frame * 2.0f, meter_h + frame * 2.0f, 0.08f, 0.10f, 0.06f, 0.90f
    );
    draw_texture_2d(screen_assets.meter_texture, meter_x, meter_y, meter_w, meter_h);

    // Meter Markers. The cursor value is in [0,1]; the marker travels the full bar so its edges sit flush
    // with the bar's left/right ends (no gap) — its travel range is (meter_w − marker_w), not meter_w.
    // Endpoints are sampled once per 50 Hz tick in hud_sample_meters so high-refresh renders interpolate
    // smoothly across the full tick without mutating HudState during draw.
    // Static locked-power pins are drawn first so live moving needles remain unobstructed as they pass.
    float marker_travel = meter_w - marker_w;

    // The batting side's bar, asked of the gesture itself — as the catching side's is below — rather
    // than of a number the engine carries for it.
    SwingMeterView swing = swing_widget_view(&scene->input->swing_widget);

    // Pitch dance — a static catching-team pin holding locked power during human aim descent.
    if (scene->input->pitch_widget.meter.mode == WIDGET_DESCENT) {
        float locked_power = scene->input->pitch_widget.power;
        float power_marker_x = meter_x + locked_power * marker_travel;
        draw_meter_needle(
            screen_assets.catching_marker, power_marker_x, meter_y, marker_w, meter_h, border, overhang, 0
        );
    }

    // Batting side's static pin holding committed power until contact/withdrawal.
    if (swing.power_committed) {
        float swing_power_marker_x = meter_x + swing.power * marker_travel;
        draw_meter_needle(
            screen_assets.batting_marker, swing_power_marker_x, meter_y, marker_w, meter_h, border, overhang, 0
        );
    }

    // Catching side's moving needle.
    float catching_pos = (float)(alpha * hud->curr_catching_meter + (1.0 - alpha) * hud->prev_catching_meter);
    float field_marker_x = meter_x + catching_pos * marker_travel;
    draw_meter_needle(screen_assets.catching_marker, field_marker_x, meter_y, marker_w, meter_h, border, overhang, 1);

    // Batting side's moving needle exists only while something is actually sweeping.
    if (hud->curr_swing_meter >= 0.0f) {
        float prev = (hud->prev_swing_meter < 0.0f) ? hud->curr_swing_meter : hud->prev_swing_meter;
        float swing_pos = (float)(alpha * hud->curr_swing_meter + (1.0 - alpha) * prev);
        float swing_marker_x = meter_x + swing_pos * marker_travel;
        draw_meter_needle(
            screen_assets.batting_marker, swing_marker_x, meter_y, marker_w, meter_h, border, overhang, 1
        );
    }
}

static void
draw_hud_bases(const SceneView* scene, float bases_x, float bases_y, float bases_w, float bases_h, float dot_size)
{
    draw_texture_2d(screen_assets.bases_texture, bases_x, bases_y, bases_w, bases_h);

    for (int i = 0; i < PLAYERS_IN_TEAM + JOKER_COUNT; i++) {
        int index = i;
        if (scene->match->players[index].batting.presence.base_id != BASE_NONE) {
            float phase = 0.0f;
            BaseID base = BASE_HOME;
            float distance;
            if (scene->match->players[index].batting.presence.base_id == BASE_HOME) {
                if (scene->match->players[index].body.location.z - HOME_LINE_Z > 0) {
                    phase = 0.0f;
                } else {
                    distance = scene->field->first_base_run.z - HOME_LINE_Z;
                    phase = (scene->match->players[index].body.location.z - HOME_LINE_Z) / distance;
                }
                base = BASE_HOME;
            } else if (scene->match->players[index].batting.presence.base_id == BASE_FIRST) {
                distance = scene->field->second_base_run.x - scene->field->first_base_run.x;
                phase = (scene->match->players[index].body.location.x - scene->field->first_base_run.x) / distance;
                base = BASE_FIRST;
            } else if (scene->match->players[index].batting.presence.base_id == BASE_SECOND) {
                distance = scene->field->third_base_run.x - scene->field->second_base_run.x;
                phase = (scene->match->players[index].body.location.x - scene->field->second_base_run.x) / distance;
                base = BASE_SECOND;
            } else if (scene->match->players[index].batting.presence.base_id == BASE_THIRD) {
                distance = HOME_LINE_Z - scene->field->third_base_run.z;
                phase = (scene->match->players[index].body.location.z - scene->field->third_base_run.z) / distance;
                base = BASE_THIRD;
            } else if (scene->match->players[index].batting.presence.base_id == BASE_HOME_SCORED) {
                phase = 0.0f;
                base = BASE_HOME_SCORED;
            }

            float interval_px = bases_w / 4.0f;
            float runner_x = bases_x + ((int)base * interval_px) + (phase * interval_px) - dot_size * 0.5f;
            float runner_y = bases_y + (bases_h - dot_size) * 0.5f;
            draw_texture_2d(screen_assets.base_marker, runner_x, runner_y, dot_size, dot_size);
        }
    }
}

static void draw_statistics_wide_2d(const SceneView* scene, const HudState* hud, double alpha, float bottom_y)
{
    // Layout constants across the 1920x80 bottom HUD strip (symmetric ~30px outer margins):
    //   [32..130]    Outs (X / XX / XXX)
    //   [152..606]   Info / Batter (number + name + N/V stats, or announcement/cue)
    //   [630..1435]  Match status (phase over Inning/Pair, Balls, Strikes, Runs), >=24px worst-case column gaps
    //   [1465..1665] Power / aim meter
    //   [1692..1892] Base runner map
    const float BASE_Y = bottom_y - 80.0f;
    const float HUD_CENTER_Y = BASE_Y + 40.0f;
    const float OUTS_X = 32.0f;
    const float INFO_X = 152.0f;
    const float BATTER_STATS_X = 505.0f;
    const float BATTER_NAME_MAX_WIDTH = BATTER_STATS_X - INFO_X - 20.0f;
    const float INNING_X = 630.0f;
    const float INFO_MAX_WIDTH = INNING_X - INFO_X - 24.0f;
    const float BALLS_X = 840.0f;
    const float STRIKES_X = 1020.0f;
    const float RUNS_X = 1200.0f;
    const float METER_X = 1465.0f;
    const float BASES_X = 1692.0f;

    const float OUTS_FONT_SIZE = 38.0f;
    const float INFO_FONT_SIZE = 36.0f;
    const float STATS_FONT_SIZE = 32.0f;
    const float PHASE_CAPTION_FONT_SIZE = 22.0f;
    const float PHASE_DETAIL_FONT_SIZE = 30.0f;

    const float OUTS_Y = HUD_CENTER_Y - OUTS_FONT_SIZE * 0.5f;
    const float INFO_Y = HUD_CENTER_Y - INFO_FONT_SIZE * 0.5f;
    const float STATS_Y = HUD_CENTER_Y - STATS_FONT_SIZE * 0.5f;

    draw_texture_2d(screen_assets.hud_background, 0.0f, BASE_Y, VIRTUAL_WIDTH, 80.0f);

    const HudFigures figures = hud_figures(scene);
    draw_hud_outs(figures.outs, OUTS_X, OUTS_Y, OUTS_FONT_SIZE);

    if (hud->info_event_timer != -1) {
        draw_hud_text_fit(hud_info_event_text(hud->info_event), INFO_X, INFO_Y, INFO_MAX_WIDTH, INFO_FONT_SIZE);
    } else if (scene->match->offers.free_walk == 1) {
        char walk_keys[64];
        if (format_hud_free_walk_keys(scene, walk_keys, sizeof(walk_keys))) {
            draw_hud_text_fit(
                i18n_get(STR_HUD_FREE_WALK_PROMPT), INFO_X, BASE_Y + 8.0f, INFO_MAX_WIDTH, PHASE_DETAIL_FONT_SIZE
            );
            draw_hud_text_fit(walk_keys, INFO_X, BASE_Y + 44.0f, INFO_MAX_WIDTH, PHASE_CAPTION_FONT_SIZE);
        } else {
            draw_hud_text_fit(i18n_get(STR_HUD_FREE_WALK_PROMPT), INFO_X, INFO_Y, INFO_MAX_WIDTH, INFO_FONT_SIZE);
        }
    } else if (should_show_pitch_rights_cue(scene)) {
        draw_hud_text_fit(i18n_get(STR_HUD_THROW_TO_BASE), INFO_X, INFO_Y, INFO_MAX_WIDTH, INFO_FONT_SIZE);
    } else if (figures.batter_index >= 0) {
        char batter_label[64];
        char stats_str[32];
        char cue[96];
        format_hud_batter_labels(scene, &figures, batter_label, sizeof(batter_label), stats_str, sizeof(stats_str));
        if (format_hud_batter_choice_cue(scene, cue, sizeof(cue))) {
            draw_hud_text_fit(cue, INFO_X, BASE_Y + 8.0f, BATTER_NAME_MAX_WIDTH, PHASE_CAPTION_FONT_SIZE);
            draw_hud_text_fit(batter_label, INFO_X, BASE_Y + 34.0f, BATTER_NAME_MAX_WIDTH, PHASE_DETAIL_FONT_SIZE);
        } else {
            draw_hud_text_fit(batter_label, INFO_X, INFO_Y, BATTER_NAME_MAX_WIDTH, INFO_FONT_SIZE);
        }
        draw_hud_text_fit(stats_str, BATTER_STATS_X, STATS_Y, (INNING_X - 20.0f) - BATTER_STATS_X, STATS_FONT_SIZE);
    }

    const Language lang = i18n_get_language();
    const float phase_col_w = (BALLS_X - 20.0f) - INNING_X;
    char phase_caption[64];
    char phase_detail[64];
    format_hud_phase(&figures, lang, phase_caption, sizeof(phase_caption), phase_detail, sizeof(phase_detail));
    draw_hud_text_fit(phase_caption, INNING_X, BASE_Y + 8.0f, phase_col_w, PHASE_CAPTION_FONT_SIZE);
    draw_hud_text_fit(phase_detail, INNING_X, BASE_Y + 34.0f, phase_col_w, PHASE_DETAIL_FONT_SIZE);

    char ball_str[32];
    snprintf(ball_str, sizeof(ball_str), i18n_get(STR_HUD_BALLS_FMT), figures.balls);
    print_text_2d(ball_str, (unsigned int)strlen(ball_str), BALLS_X, STATS_Y, STATS_FONT_SIZE);

    char strike_str[32];
    snprintf(strike_str, sizeof(strike_str), i18n_get(STR_HUD_STRIKES_FMT), figures.strikes);
    print_text_2d(strike_str, (unsigned int)strlen(strike_str), STRIKES_X, STATS_Y, STATS_FONT_SIZE);

    char runs_str[48];
    snprintf(runs_str, sizeof(runs_str), i18n_get(STR_HUD_RUNS_FMT), figures.runs[0], figures.runs[1]);
    draw_hud_text_fit(runs_str, RUNS_X, STATS_Y, (METER_X - 20.0f) - RUNS_X, STATS_FONT_SIZE);

    draw_hud_meter(scene, hud, alpha, METER_X, BASE_Y + 20.0f, 200.0f, 40.0f, 7.0f, 3.0f, 6.0f);
    draw_hud_bases(scene, BASES_X, BASE_Y + 20.0f, 200.0f, 40.0f, 15.0f);
}

// Spacious 2-row high-legibility HUD for narrower viewports (4:3 / 3:2 — mobile portrait, mobile
// landscape handheld rails, and 4:3 desktop windows). Keeps every readout, the swing/pitch meter,
// and the base runner map large and unmistakable without crowding a single 1920-wide row.
static void draw_statistics_compact_2d(const SceneView* scene, const HudState* hud, double alpha, float bottom_y)
{
    const float HUD_H = 192.0f;
    const float ROW_H = 96.0f;
    const float BASE_Y = bottom_y - HUD_H;
    const float ROW1_CY = BASE_Y + ROW_H * 0.5f;
    const float ROW2_CY = BASE_Y + ROW_H + ROW_H * 0.5f;

    draw_texture_2d(screen_assets.hud_background, 0.0f, BASE_Y, VIRTUAL_WIDTH, HUD_H);
    render_draw_rect_2d(0.0f, BASE_Y, VIRTUAL_WIDTH, 3.0f, 0.0f, 0.0f, 0.0f, 0.30f);
    render_draw_rect_2d(28.0f, BASE_Y + ROW_H, VIRTUAL_WIDTH - 56.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.16f);

    const HudFigures figures = hud_figures(scene);
    const float OUTS_FONT = 52.0f;
    const float MAIN_FONT = 50.0f;
    const float SUB_FONT = 26.0f;
    const float DETAIL_FONT = 42.0f;
    const float ROW2_FONT = 46.0f;

    // Row 1: Outs | Batter / Event / Prompt + Stats | Phase & Inning | Runs
    draw_hud_outs(figures.outs, 32.0f, ROW1_CY - OUTS_FONT * 0.5f, OUTS_FONT);

    const float INFO_X = 185.0f;
    const float STATS_X = 760.0f;
    const float PHASE_X = 1040.0f;
    const float RUNS_X = 1490.0f;

    if (hud->info_event_timer != -1) {
        draw_hud_text_fit(
            hud_info_event_text(hud->info_event), INFO_X, ROW1_CY - MAIN_FONT * 0.5f, PHASE_X - INFO_X - 24.0f,
            MAIN_FONT
        );
    } else if (scene->match->offers.free_walk == 1) {
        char walk_msg[96];
        format_hud_free_walk(scene, walk_msg, sizeof(walk_msg));
        draw_hud_text_fit(walk_msg, INFO_X, ROW1_CY - MAIN_FONT * 0.5f, PHASE_X - INFO_X - 24.0f, MAIN_FONT);
    } else if (should_show_pitch_rights_cue(scene)) {
        draw_hud_text_fit(
            i18n_get(STR_HUD_THROW_TO_BASE), INFO_X, ROW1_CY - MAIN_FONT * 0.5f, PHASE_X - INFO_X - 24.0f, MAIN_FONT
        );
    } else if (figures.batter_index >= 0) {
        char batter_label[64];
        char stats_str[32];
        char cue[96];
        format_hud_batter_labels(scene, &figures, batter_label, sizeof(batter_label), stats_str, sizeof(stats_str));
        const float name_max_w = STATS_X - INFO_X - 24.0f;
        if (format_hud_batter_choice_cue(scene, cue, sizeof(cue))) {
            draw_hud_text_fit(cue, INFO_X, BASE_Y + 8.0f, name_max_w, SUB_FONT);
            draw_hud_text_fit(batter_label, INFO_X, BASE_Y + 42.0f, name_max_w, DETAIL_FONT);
        } else {
            draw_hud_text_fit(batter_label, INFO_X, ROW1_CY - MAIN_FONT * 0.5f, name_max_w, MAIN_FONT);
        }
        draw_hud_text_fit(stats_str, STATS_X, ROW1_CY - DETAIL_FONT * 0.5f, PHASE_X - STATS_X - 24.0f, DETAIL_FONT);
    }

    char phase_caption[64];
    char phase_detail[64];
    format_hud_phase(
        &figures, i18n_get_language(), phase_caption, sizeof(phase_caption), phase_detail, sizeof(phase_detail)
    );
    const float phase_w = RUNS_X - PHASE_X - 24.0f;
    draw_hud_text_fit(phase_caption, PHASE_X, BASE_Y + 8.0f, phase_w, SUB_FONT);
    draw_hud_text_fit(phase_detail, PHASE_X, BASE_Y + 42.0f, phase_w, DETAIL_FONT);

    char runs_str[48];
    snprintf(runs_str, sizeof(runs_str), i18n_get(STR_HUD_RUNS_FMT), figures.runs[0], figures.runs[1]);
    draw_hud_text_fit(runs_str, RUNS_X, ROW1_CY - MAIN_FONT * 0.5f, (float)VIRTUAL_WIDTH - RUNS_X - 32.0f, MAIN_FONT);

    // Row 2: Balls | Strikes | Large Power/Aim Meter | Large Base Runner Map
    char ball_str[32];
    snprintf(ball_str, sizeof(ball_str), i18n_get(STR_HUD_BALLS_FMT), figures.balls);
    draw_hud_text_fit(ball_str, 32.0f, ROW2_CY - ROW2_FONT * 0.5f, 320.0f, ROW2_FONT);

    char strike_str[32];
    snprintf(strike_str, sizeof(strike_str), i18n_get(STR_HUD_STRIKES_FMT), figures.strikes);
    draw_hud_text_fit(strike_str, 375.0f, ROW2_CY - ROW2_FONT * 0.5f, 360.0f, ROW2_FONT);

    const float widget_h = 62.0f;
    const float widget_y = ROW2_CY - widget_h * 0.5f;
    draw_hud_meter(scene, hud, alpha, 770.0f, widget_y, 520.0f, widget_h, 14.0f, 6.0f, 11.0f);
    draw_hud_bases(scene, 1350.0f, widget_y, 516.0f, widget_h, 26.0f);
}

static void draw_statistics_2d(const SceneView* scene, const HudState* hud, double alpha, const RenderState* rs)
{
    float aspect =
        render_clamp_aspect(rs->framebuffer_width, rs->framebuffer_height, MIN_ASPECT_RATIO, PERSPECTIVE_ASPECT_RATIO);
    float top_y = 0.0f;
    float bottom_y = (float)VIRTUAL_HEIGHT;
    render_compute_2d_bounds((float)VIRTUAL_WIDTH, (float)VIRTUAL_HEIGHT, aspect, &top_y, &bottom_y);

    if ((bottom_y - top_y) >= 1220.0f) {
        draw_statistics_compact_2d(scene, hud, alpha, bottom_y);
    } else {
        draw_statistics_wide_2d(scene, hud, alpha, bottom_y);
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

static void draw_pause_pad_controls(
    const InputProfile* profile, const KeyBindings* bindings, int pad_index, const char* header, Language lang,
    float center_x, float start_y, float max_width
)
{
    char dir_buf[64];
    char line[128];

    draw_centered_text_fit(header, center_x, start_y, max_width, 36.0f);

    input_profile_format_directions(profile, bindings, pad_index, lang, 1, dir_buf, sizeof(dir_buf));
    snprintf(line, sizeof(line), i18n_get(STR_PAUSE_CTRL_MOVE_FMT), dir_buf);
    draw_centered_text_fit(line, center_x, start_y + 50.0f, max_width, 32.0f);

    snprintf(
        line, sizeof(line), i18n_get(STR_PAUSE_CTRL_ACTIONS_FMT),
        input_profile_control_label(profile, bindings, pad_index, INPUT_CONTROL_ACTION, lang),
        input_profile_control_label(profile, bindings, pad_index, INPUT_CONTROL_SECOND_ACTION, lang)
    );
    draw_centered_text_fit(line, center_x, start_y + 94.0f, max_width, 32.0f);

    snprintf(
        line, sizeof(line), i18n_get(STR_PAUSE_CTRL_STRAFE_FMT),
        input_profile_control_label(profile, bindings, pad_index, INPUT_CONTROL_STRAFE_LEFT, lang),
        input_profile_control_label(profile, bindings, pad_index, INPUT_CONTROL_STRAFE_RIGHT, lang)
    );
    draw_centered_text_fit(line, center_x, start_y + 138.0f, max_width, 32.0f);
}

static void
draw_pause_overlay_2d(const SceneView* scene, const HudState* hud, const PointerState* pointer, const RenderState* rs)
{
    const Scoreboard* sb = &scene->rules->scoreboard;
    const InputProfile* profile = input_profile_get_active();
    const int show_two_pads = (sb->teams[0].control == CONTROL_PLAYER_2 || sb->teams[1].control == CONTROL_PLAYER_2) &&
                              input_profile_pad_available(profile, 1);
    const KeyBindings* bindings = key_config_get_active();
    const Language lang = i18n_get_language();

    float aspect =
        render_clamp_aspect(rs->framebuffer_width, rs->framebuffer_height, MIN_ASPECT_RATIO, PERSPECTIVE_ASPECT_RATIO);
    float top_y = 0.0f;
    float bottom_y = (float)VIRTUAL_HEIGHT;
    render_compute_2d_bounds((float)VIRTUAL_WIDTH, (float)VIRTUAL_HEIGHT, aspect, &top_y, &bottom_y);

    // Calm full-viewport dim over the frozen field and HUD.
    render_draw_rect_2d(0.0f, top_y, (float)VIRTUAL_WIDTH, bottom_y - top_y, 0.0f, 0.0f, 0.0f, 0.50f);

    const float card_w = show_two_pads ? 1420.0f : 1040.0f;
    const float card_h = 680.0f;
    const float card_x = ((float)VIRTUAL_WIDTH - card_w) * 0.5f;
    const float card_y = 180.0f;
    const float center_x = (float)VIRTUAL_WIDTH * 0.5f;

    // Soft drop shadow + crisp black ink frame + native PNB meadow-lime card.
    render_draw_rect_2d(card_x + 8.0f, card_y + 8.0f, card_w, card_h, 0.0f, 0.0f, 0.0f, 0.35f);
    render_draw_rect_2d(card_x - 3.0f, card_y - 3.0f, card_w + 6.0f, card_h + 6.0f, 0.0f, 0.0f, 0.0f, 0.85f);
    draw_texture_2d(screen_assets.hud_background, card_x, card_y, card_w, card_h);

    draw_centered_text_fit(i18n_get(STR_PAUSE_TITLE), center_x, card_y + 42.0f, card_w - 80.0f, 66.0f);

    const char* exit_label = (sb->is_cup_game == 1) ? i18n_get(STR_CUP_MENU_TITLE) : i18n_get(STR_MAIN_MENU);
    const char* items[2] = {i18n_get(STR_PAUSE_RESUME), exit_label};
    const int ptr = (hud->pause_pointer == 1) ? 1 : 0;
    for (int i = 0; i < 2; i++) {
        UiButtonStyle style = (ptr == i) ? UI_BTN_PRIMARY : UI_BTN_NORMAL;
        ui_draw_button(pause_menu_item_rect(i), items[i], 42.0f, style, ptr == i, 1, pointer);
    }

    // Subtle black ink divider between menu actions and controls reminder.
    render_draw_rect_2d(card_x + 60.0f, card_y + 324.0f, card_w - 120.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.22f);

    const float controls_y = card_y + 354.0f;
    if (show_two_pads) {
        const float col_offset = card_w * 0.25f;
        const float col_max_w = card_w * 0.45f;
        draw_pause_pad_controls(
            profile, bindings, 0, i18n_get(STR_PAD_1), lang, center_x - col_offset, controls_y, col_max_w
        );
        draw_pause_pad_controls(
            profile, bindings, 1, i18n_get(STR_PAD_2), lang, center_x + col_offset, controls_y, col_max_w
        );
    } else {
        const char* pad0_header =
            (profile->pad_device[0] == INPUT_DEVICE_TOUCH) ? i18n_get(STR_TOUCH_CONTROLS) : i18n_get(STR_PAD_1);
        draw_pause_pad_controls(profile, bindings, 0, pad0_header, lang, center_x, controls_y, card_w - 100.0f);
    }

    if (profile->pad_device[0] == INPUT_DEVICE_TOUCH) {
        draw_centered_text_fit(
            i18n_get(STR_UI_TOUCH_TAP_HINT), center_x, card_y + card_h - 64.0f, card_w - 80.0f, 28.0f
        );
    } else {
        char hint[128];
        snprintf(
            hint, sizeof(hint), i18n_get(STR_PAUSE_HINT_FMT),
            input_profile_control_label(profile, bindings, 0, INPUT_CONTROL_PAUSE, lang),
            input_profile_control_label(profile, bindings, 0, INPUT_CONTROL_ACTION, lang)
        );
        draw_centered_text_fit(hint, center_x, card_y + card_h - 64.0f, card_w - 80.0f, 28.0f);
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
    hud->pause_pointer = 0;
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
    stateInfo->channels = (IntentChannels){0};
    init_client_input(stateInfo->client_input);
    init_hud(hud);
    // Physical world + flow + team setup
    reset_for_new_half_inning(stateInfo->match, stateInfo->field_positions, stateInfo->team_data, stateInfo->rules);
    // Snap camera directly to the reset ball pose so the first rendered frame never interpolates from origin
    snap_camera_to_ball(camera, &stateInfo->match->ball);
    // Referee initialization (from-menu only — no state machine active, full clean slate)
    referee_reset_for_new_inning(
        &stateInfo->rules->referee, &stateInfo->rules->half_inning, &stateInfo->rules->between_pitch
    );
    // Scan physical world to establish initial legal tracking
    initialize_referee(stateInfo->match, &stateInfo->rules->scoreboard, &stateInfo->rules->referee);
}

static void compute_camera_pose(const BallInfo* ballInfo, const HomeRunView* home_run, Vector3D* eye, Vector3D* target)
{
    // Follow the ball with the camera
    target->x = ballInfo->location.x;
    target->y = ballInfo->location.y * 0.5f;
    target->z = ballInfo->location.z;

    // Move the eye with the ball, pulling back behind home or for a homeward run from third
    eye->x = 0.1f * target->x;
    if (ballInfo->location.z > HOME_RADIUS) {
        eye->y = target->y - target->z * 0.1f + 3.0f + 5.0f + (float)fabs(target->x) / 3;
        eye->z = target->z - 0.3f * target->z + 12.0f + 15.0f + (float)fabs(target->x) / 2;
    } else if (home_run->active == 0) {
        eye->y = target->y - target->z * 0.1f + 3.0f;
        eye->z = target->z - 0.3f * target->z + 12.0f;
    } else {
        eye->y = target->y - target->z * 0.1f + 3.0f + 5.0f;
        eye->z = target->z - 0.3f * target->z + 12.0f + 8.0f;
    }
}

static void snap_camera_to_ball(CameraView* camera, const BallInfo* ballInfo)
{
    camera->home_run = (HomeRunView){.hold_ticks = -1};
    compute_camera_pose(ballInfo, &camera->home_run, &camera->eye, &camera->target);
    camera->last_eye = camera->eye;
    camera->last_target = camera->target;
}

static void init_camera(CameraView* camera)
{
    camera->home_run = (HomeRunView){.hold_ticks = -1};
    camera->last_target = (Vector3D){0.0f, 0.0f, 0.0f};
    camera->target = (Vector3D){0.0f, 0.0f, -1.0f};
    camera->last_eye = (Vector3D){0.0f, 0.0f, 0.0f};
    camera->eye = (Vector3D){0.0f, 0.0f, 0.0f};
}

int clean_game_screen(void)
{
    int result;

    screen_assets = (GameScreenAssets){0};

    result = clean_immutable_world();
    if (result != 0) {
        printf("Could not clean immutable world properly.\n");
        return -1;
    }

    result = clean_game_frame();
    if (result != 0) {
        printf("Could not clean mutable world properly.\n");
        return -1;
    }

    return 0;
}