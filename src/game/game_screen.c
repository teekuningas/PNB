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
#include "key_config.h"
#include "text_layout.h"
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
    RenderTexture pause_arrow;
} GameScreenAssets;

static GameScreenAssets screen_assets;

static void draw_skybox(void);
static void draw_statistics_2d(const SceneView* scene, const HudState* hud, double alpha);
static void draw_pause_overlay_2d(const SceneView* scene, const HudState* hud);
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
    screen_assets.pause_arrow = resource_manager_get_texture(rm, "data/textures/arrow.png");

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

PauseAction update_pause_menu(int* pointer, const KeyStates* keyStates)
{
    if (!pointer || !keyStates) return PAUSE_ACTION_NONE;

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
    StateInfo* stateInfo, HudState* hud, CameraView* camera, PlayerView* players, MenuInfo* menuInfo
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
            return;
        }
    } else {
        PauseAction action = update_pause_menu(&hud->pause_pointer, stateInfo->key_states);
        if (action == PAUSE_ACTION_RESUME) {
            stateInfo->paused = 0;
            hud->pause_pointer = 0;
            clear_released_keys(stateInfo->key_states);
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
            return;
        }
        clear_released_keys(stateInfo->key_states);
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
    const SceneView* scene, const HudState* hud, const CameraView* camera, double alpha, const RenderState* rs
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
    draw_statistics_2d(scene, hud, effective_alpha);
    if (scene->paused) {
        draw_pause_overlay_2d(scene, hud);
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

static void draw_statistics_2d(const SceneView* scene, const HudState* hud, double alpha)
{
    const char* batter_name;

    // Layout constants across the 1920x80 bottom HUD strip (symmetric ~30px outer margins):
    //   [32..130]    Outs (X / XX / XXX)
    //   [152..664]   Info / Batter (number + name + N/V stats, or announcement/cue/pause)
    //   [630..1435]  Match status (phase over Inning/Pair, Balls, Strikes, Runs), >=30px worst-case column gaps
    //   [1465..1665] Power / aim meter
    //   [1692..1892] Base runner map
    const float BASE_Y = VIRTUAL_HEIGHT - 80.0f;
    const float HUD_CENTER_Y = BASE_Y + 40.0f;
    const float OUTS_X = 32.0f;
    const float INFO_X = 152.0f;
    const float INFO_MAX_WIDTH = 512.0f;
    const float BATTER_STATS_X = 485.0f;
    const float BATTER_NAME_MAX_WIDTH = BATTER_STATS_X - INFO_X - 20.0f;
    const float INNING_X = 630.0f;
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

    // Background strip at the bottom
    draw_texture_2d(screen_assets.hud_background, 0, BASE_Y, VIRTUAL_WIDTH, 80.0f);

    const HudFigures figures = hud_figures(scene);

    // OUTS (Far Left)
    if (figures.outs >= 0) {
        switch (figures.outs) {
        case 3:
            print_text_2d("XXX", 3, OUTS_X, OUTS_Y, OUTS_FONT_SIZE);
            break;
        case 2:
            print_text_2d("XX", 2, OUTS_X, OUTS_Y, OUTS_FONT_SIZE);
            break;
        case 1:
            print_text_2d("X", 1, OUTS_X, OUTS_Y, OUTS_FONT_SIZE);
            break;
        case 0:
        default:
            break;
        }
    }

    // INFO AREA (Left-Center)
    if (hud->info_event_timer != -1) {
        const char* msg = "";
        switch (hud->info_event) {
        case EVENT_OUT:
            msg = i18n_get(STR_HUD_OUT);
            break;
        case EVENT_WOUNDED:
            msg = i18n_get(STR_HUD_WOUNDED);
            break;
        case EVENT_RUN_SCORED:
            msg = i18n_get(STR_HUD_RUN);
            break;
        case EVENT_OUT_OF_BOUNDS:
            msg = i18n_get(STR_HUD_FOUL);
            break;
        case EVENT_STRIKE:
            msg = i18n_get(STR_HUD_STRIKE);
            break;
        case EVENT_BALL:
            msg = i18n_get(STR_HUD_BALL);
            break;
        case EVENT_INNING_ENDING:
            msg = i18n_get(STR_HUD_INNING_ENDING);
            break;
        case EVENT_NEXT_PAIR:
            msg = i18n_get(STR_HUD_NEXT_PAIR);
            break;
        case EVENT_TWO_RUNS_SCORED:
            msg = i18n_get(STR_HUD_TWO_RUNS);
            break;
        case EVENT_DECISIVE_RUN:
            msg = i18n_get(STR_HUD_DECISIVE_RUN);
            break;
        case EVENT_NONE:
            break;
        }
        draw_hud_text_fit(msg, INFO_X, INFO_Y, INFO_MAX_WIDTH, INFO_FONT_SIZE);
    } else if (scene->match->offers.free_walk == 1) {
        draw_hud_text_fit(i18n_get(STR_HUD_FREE_WALK_PROMPT), INFO_X, INFO_Y, INFO_MAX_WIDTH, INFO_FONT_SIZE);
    } else if (should_show_pitch_rights_cue(scene)) {
        draw_hud_text_fit(i18n_get(STR_HUD_THROW_TO_BASE), INFO_X, INFO_Y, INFO_MAX_WIDTH, INFO_FONT_SIZE);
    } else {
        const int index = figures.batter_index;
        if (index >= 0) {
            const int batting_team_index = get_batting_team_index(&scene->rules->scoreboard);
            batter_name =
                scene->teams[scene->rules->scoreboard.teams[batting_team_index].value - 1].players[index].name;

            char batter_label[64];
            if (figures.batter_is_joker && figures.phase.kind != MATCH_PHASE_HOMERUN_CONTEST) {
                snprintf(batter_label, sizeof(batter_label), "%s %s", i18n_get(STR_JOKER_SHORT), batter_name);
            } else if (figures.batter_number > 0) {
                snprintf(batter_label, sizeof(batter_label), "%d. %s", figures.batter_number, batter_name);
            } else {
                snprintf(batter_label, sizeof(batter_label), "%s", batter_name);
            }
            draw_hud_text_fit(batter_label, INFO_X, INFO_Y, BATTER_NAME_MAX_WIDTH, INFO_FONT_SIZE);

            int speed = scene->match->players[index].attributes.speed;
            int power = scene->match->players[index].attributes.power;
            char stats_str[32];
            snprintf(stats_str, sizeof(stats_str), i18n_get(STR_HUD_PLAYER_STATS_FMT), speed, power);
            draw_hud_text_fit(stats_str, BATTER_STATS_X, STATS_Y, (INNING_X - 20.0f) - BATTER_STATS_X, STATS_FONT_SIZE);
        }
    }

    // MATCH STATUS (Center — clear, readable labels with fixed non-jittering columns). The phase sits as a
    // small caption over the inning or the contest pair, so which period is being played is always shown.
    const MatchPhase phase = figures.phase;
    const Language lang = i18n_get_language();
    const float phase_col_w = (BALLS_X - 20.0f) - INNING_X;
    char phase_caption[64] = "";
    char phase_detail[64] = "";
    switch (phase.kind) {
    case MATCH_PHASE_FIRST_PERIOD:
    case MATCH_PHASE_SECOND_PERIOD:
    case MATCH_PHASE_SUPER_INNING:
        snprintf(phase_caption, sizeof(phase_caption), "%s", match_phase_name(phase.kind, lang));
        snprintf(phase_detail, sizeof(phase_detail), i18n_get(STR_HUD_INNING_FMT), phase.inning);
        break;
    case MATCH_PHASE_HOMERUN_CONTEST:
        if (phase.contest_round > 1) {
            snprintf(phase_caption, sizeof(phase_caption), i18n_get(STR_PHASE_CONTEST_ROUND_FMT), phase.contest_round);
        } else {
            snprintf(phase_caption, sizeof(phase_caption), "%s", match_phase_name(phase.kind, lang));
        }
        snprintf(
            phase_detail, sizeof(phase_detail), i18n_get(STR_HUD_PAIR_FMT), figures.pair_number, figures.pair_count
        );
        break;
    }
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

    // METER (Right-Center)
    float meter_screen_x = METER_X;
    float meter_y = BASE_Y + 20.0f;
    float meter_w = 200.0f;
    float meter_h = 40.0f;

    draw_texture_2d(screen_assets.meter_texture, meter_screen_x, meter_y, meter_w, meter_h);

    // Meter Markers. The cursor value is in [0,1]; the marker travels the full bar so its edges sit flush
    // with the bar's left/right ends (no gap) — its travel range is (meter_w − marker_w), not meter_w.
    // Endpoints are sampled once per 50 Hz tick in hud_sample_meters so high-refresh renders interpolate
    // smoothly across the full tick without mutating HudState during draw.
    float marker_w = 5.0f;
    float marker_travel = meter_w - marker_w;
    float catching_pos = (float)(alpha * hud->curr_catching_meter + (1.0 - alpha) * hud->prev_catching_meter);
    float field_marker_x = meter_screen_x + catching_pos * marker_travel;

    draw_texture_2d(screen_assets.catching_marker, field_marker_x, meter_y, marker_w, 40.0f);

    // The batting side's bar, asked of the gesture itself — as the catching side's is above — rather
    // than of a number the engine carries for it.
    SwingMeterView swing = swing_widget_view(&scene->input->swing_widget);

    // The MOVING marker exists only while something is actually sweeping. Drawing it unconditionally
    // parked a marker at the bar's left edge whenever there was no cursor — including through the
    // whole wait between committing a power and the ball being released, where it sat next to the
    // committed mark meaning nothing.
    if (hud->curr_swing_meter >= 0.0f) {
        float prev = (hud->prev_swing_meter < 0.0f) ? hud->curr_swing_meter : hud->prev_swing_meter;
        float swing_pos = (float)(alpha * hud->curr_swing_meter + (1.0 - alpha) * prev);
        float swing_marker_x = meter_screen_x + swing_pos * marker_travel;
        draw_texture_2d(screen_assets.batting_marker, swing_marker_x, meter_y, marker_w, 40.0f);
    }

    // Pitch dance — a SECOND catching-team marker. While the human aims (power already locked, the aim
    // cursor descending = field_marker above), also show a STATIC marker at the locked power, in the same
    // catching-team marker colour. This removes the old visual "jump" (the single cursor used to teleport
    // to the far right on power-lock). Shown only during the human aim phase; the AI drives no widget, so
    // an AI pitch never shows a marker. Render-only — reads the gesture's own copy of what it declared,
    // which is correct even while the declaration is still on its way to the engine.
    if (scene->input->pitch_widget.meter.mode == WIDGET_DESCENT) {
        float locked_power = scene->input->pitch_widget.power;
        float power_marker_x = meter_screen_x + locked_power * marker_travel;
        draw_texture_2d(screen_assets.catching_marker, power_marker_x, meter_y, marker_w, 40.0f);
    }

    // ...and the batting team's own, the same dance on the other side of it: a STATIC marker holding
    // the power already committed, in the batting-team colour. Without it the single cursor appeared
    // to teleport on commit, and the batter lost sight of the decision he had just made while making
    // the next one.
    //
    // Keyed on the GESTURE having a committed power, not on its second meter running. Those are the
    // same condition for the pitcher and are NOT for the batter: his elevation meter cannot arm until
    // the ball is in the air, so a mark keyed on the meter went dark for the whole wait between the
    // two beats — visible, then gone at the moment of the press, then back when the ball came up.
    // That wait is the batter's own beat of the four, so it needs a state the pitcher's gesture never
    // had, which is exactly what SwingBeat is for.
    //
    // Like the pitch's, it reads the CLIENT's own copy rather than the engine's: only that is still
    // correct when the declaration takes a wire's delay to arrive.
    if (swing.power_committed) {
        float swing_power_marker_x = meter_screen_x + swing.power * marker_travel;
        draw_texture_2d(screen_assets.batting_marker, swing_power_marker_x, meter_y, marker_w, 40.0f);
    }

    // BASES (Far Right)
    float bases_screen_x = BASES_X;
    float bases_y = BASE_Y + 20.0f;
    float bases_w = 200.0f;
    float bases_h = 40.0f;

    draw_texture_2d(screen_assets.bases_texture, bases_screen_x, bases_y, bases_w, bases_h);

    // Base Runners
    for (int i = 0; i < PLAYERS_IN_TEAM + JOKER_COUNT; i++) {
        int index = i;
        if (scene->match->players[index].batting.presence.base_id != BASE_NONE) {
            float phase = 0.0f;
            BaseID base = BASE_HOME;
            float distance;
            // Logic copied from original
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

            // Map to screen
            // width is bases_w
            float interval_px = bases_w / 4.0f;
            float runner_x = bases_screen_x + ((int)base * interval_px) + (phase * interval_px) -
                             6.0f; // -6.0f offset to center on image spots

            draw_texture_2d(screen_assets.base_marker, runner_x, bases_y + 10.0f, 15.0f, 15.0f);
        }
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
    const PadBindings* pad, const char* header, Language lang, float center_x, float start_y, float max_width
)
{
    char dir_buf[64];
    char line[128];

    draw_centered_text_fit(header, center_x, start_y, max_width, 30.0f);

    key_config_format_directions(pad, lang, 1, dir_buf, sizeof(dir_buf));
    snprintf(line, sizeof(line), i18n_get(STR_PAUSE_CTRL_MOVE_FMT), dir_buf);
    draw_centered_text_fit(line, center_x, start_y + 42.0f, max_width, 25.0f);

    snprintf(
        line, sizeof(line), i18n_get(STR_PAUSE_CTRL_ACTIONS_FMT), key_config_key_label(pad->action, lang),
        key_config_key_label(pad->second_action, lang)
    );
    draw_centered_text_fit(line, center_x, start_y + 78.0f, max_width, 25.0f);

    snprintf(
        line, sizeof(line), i18n_get(STR_PAUSE_CTRL_STRAFE_FMT), key_config_key_label(pad->strafe_left, lang),
        key_config_key_label(pad->strafe_right, lang)
    );
    draw_centered_text_fit(line, center_x, start_y + 114.0f, max_width, 25.0f);
}

static void draw_pause_overlay_2d(const SceneView* scene, const HudState* hud)
{
    const Scoreboard* sb = &scene->rules->scoreboard;
    const int show_two_pads = (sb->teams[0].control == CONTROL_PLAYER_2 || sb->teams[1].control == CONTROL_PLAYER_2);
    const KeyBindings* bindings = key_config_get_active();
    const Language lang = i18n_get_language();

    // Calm full-screen dim over the frozen field and HUD.
    render_draw_rect_2d(0.0f, 0.0f, (float)VIRTUAL_WIDTH, (float)VIRTUAL_HEIGHT, 0.0f, 0.0f, 0.0f, 0.50f);

    const float card_w = show_two_pads ? 1340.0f : 840.0f;
    const float card_h = 590.0f;
    const float card_x = ((float)VIRTUAL_WIDTH - card_w) * 0.5f;
    const float card_y = ((float)VIRTUAL_HEIGHT - card_h) * 0.5f - 20.0f;
    const float center_x = (float)VIRTUAL_WIDTH * 0.5f;

    // Soft drop shadow + crisp black ink frame + native PNB meadow-lime card (matches the HUD strip
    // and menus so black serif ink has sharp contrast and arrow.png blends seamlessly).
    render_draw_rect_2d(card_x + 8.0f, card_y + 8.0f, card_w, card_h, 0.0f, 0.0f, 0.0f, 0.35f);
    render_draw_rect_2d(card_x - 3.0f, card_y - 3.0f, card_w + 6.0f, card_h + 6.0f, 0.0f, 0.0f, 0.0f, 0.85f);
    draw_texture_2d(screen_assets.hud_background, card_x, card_y, card_w, card_h);

    draw_centered_text_fit(i18n_get(STR_PAUSE_TITLE), center_x, card_y + 40.0f, card_w - 80.0f, 60.0f);

    const char* exit_label = (sb->is_cup_game == 1) ? i18n_get(STR_CUP_MENU_TITLE) : i18n_get(STR_MAIN_MENU);
    const char* items[2] = {i18n_get(STR_PAUSE_RESUME), exit_label};
    const float item_start_y = card_y + 148.0f;
    const float item_spacing = 68.0f;
    const float item_size = 44.0f;
    float max_item_w = 0.0f;
    for (int i = 0; i < 2; i++) {
        float w = get_text_width_2d(items[i], (unsigned int)strlen(items[i]), item_size);
        if (w > max_item_w) max_item_w = w;
        print_text_2d(
            items[i], (unsigned int)strlen(items[i]), center_x - w * 0.5f, item_start_y + (float)i * item_spacing,
            item_size
        );
    }

    const int ptr = (hud->pause_pointer == 1) ? 1 : 0;
    const float arrow_size = 56.0f;
    const float arrow_x = center_x + max_item_w * 0.5f + 28.0f;
    const float arrow_y = item_start_y + (float)ptr * item_spacing - (arrow_size - item_size) * 0.5f;
    draw_texture_2d(screen_assets.pause_arrow, arrow_x, arrow_y, arrow_size, arrow_size);

    // Subtle black ink divider between menu actions and controls reminder.
    render_draw_rect_2d(card_x + 60.0f, card_y + 296.0f, card_w - 120.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.22f);

    const float controls_y = card_y + 324.0f;
    if (show_two_pads) {
        const float col_offset = card_w * 0.25f;
        const float col_max_w = card_w * 0.45f;
        draw_pause_pad_controls(
            &bindings->pads[0], i18n_get(STR_PAD_1), lang, center_x - col_offset, controls_y, col_max_w
        );
        draw_pause_pad_controls(
            &bindings->pads[1], i18n_get(STR_PAD_2), lang, center_x + col_offset, controls_y, col_max_w
        );
    } else {
        draw_pause_pad_controls(&bindings->pads[0], i18n_get(STR_PAD_1), lang, center_x, controls_y, card_w - 100.0f);
    }

    char hint[128];
    snprintf(
        hint, sizeof(hint), i18n_get(STR_PAUSE_HINT_FMT), key_config_key_label(bindings->pause, lang),
        key_config_key_label(bindings->pads[0].action, lang)
    );
    draw_centered_text_fit(hint, center_x, card_y + card_h - 54.0f, card_w - 80.0f, 24.0f);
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