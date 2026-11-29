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
#include "text_layout.h"
#include "game_screen.h"
#include "state_validator.h"
#include "referee.h"
#include "base_control.h"
#include "rules_pure/player_utils.h"
#include "game_reset.h"
#include "action_invocations.h" // swing_widget_view — the batter's bar is a client widget, never engine state

#define EVENT_TIMER_THRESHOLD (1.5 * (1 / (UPDATE_INTERVAL * 1.0f / 1000)))

static void draw_skybox(ResourceManager* rm);
static void draw_statistics_2d(const SceneView* scene, HudState* hud, double alpha, ResourceManager* rm);
static int init_lights(void);
static void init_camera(CameraView* camera);
static void load_game_screen_settings(StateInfo* stateInfo, HudState* hud, CameraView* camera);

// The view's fixed parts: which way is up, where the skybox is seen from, and the light — a point so far
// away it is practically directional.
static const Vector3D CAMERA_UP = {0.0f, 1.0f, 0.0f};
static const Vector3D SKYBOX_EYE = {0.0f, 0.0f, 0.0f};
static const float LIGHT_POSITION[4] = {
    LIGHT_SOURCE_POSITION_X, LIGHT_SOURCE_POSITION_Y, LIGHT_SOURCE_POSITION_Z, 1.0f
};

int init_game_screen(StateInfo* stateInfo, HudState* hud, CameraView* camera, PlayerView* players, ResourceManager* rm)
{
    int result;

    resource_manager_load_all_game_assets(rm);

    init_camera(camera);

    hud->last_meter_x = 0;
    hud->last_swing_meter_x = -1.0f; // nothing drawn yet — see the marker block
    hud->info_event = EVENT_NONE;
    hud->info_event_timer = -1;

    result = init_lights();
    if (result != 0) {
        printf("Could not init lights. Exiting.");
    }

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
    // with home-key, one can return to main menu.
    if (((stateInfo->key_states)->released[0][KEY_HOME] || (stateInfo->key_states)->released[1][KEY_HOME])) {
        if (stateInfo->paused == 0) {
            stateInfo->paused = 1;
            state_validator_dump(stateInfo, "Manual Pause");
        } else if (stateInfo->paused == 1) {
            stateInfo->change_screen = 1;
            stateInfo->updated = 0;
            stateInfo->screen = SCREEN_MAIN_MENU;
            menuInfo->mode = MENU_ENTRY_NORMAL;
        }
    }
    if (stateInfo->paused == 1) {
        if (((stateInfo->key_states)->released[0][KEY_2] || (stateInfo->key_states)->released[1][KEY_2])) {
            stateInfo->paused = 0;
        }
    }
    // update camera
    camera->last_target = camera->target;
    camera->last_eye = camera->eye;
    // we follow the ball with our camera
    camera->target.x = ballInfo->location.x;
    camera->target.y = ballInfo->location.y * 0.5f;
    camera->target.z = ballInfo->location.z;

    // and our camera also moves a bit with the ball.

    camera->eye.x = 0.1f * camera->target.x;
    // if we are behind the homebase
    if (ballInfo->location.z > HOME_RADIUS) {
        camera->eye.y = camera->target.y - camera->target.z * 0.1f + 3.0f + 5.0f + (float)fabs(camera->target.x) / 3;
        camera->eye.z = camera->target.z - 0.3f * camera->target.z + 12.0f + 15.0f + (float)fabs(camera->target.x) / 2;
    }
    // the normal mode
    else if (camera->home_run.active == 0) {
        camera->eye.y = camera->target.y - camera->target.z * 0.1f + 3.0f;
        camera->eye.z = camera->target.z - 0.3f * camera->target.z + 12.0f;
    }
    // and a runner coming home from third base
    else {
        camera->eye.y = camera->target.y - camera->target.z * 0.1f + 3.0f + 5.0f;
        camera->eye.z = camera->target.z - 0.3f * camera->target.z + 12.0f + 8.0f;
    }
    if (update_game_frame(stateInfo, menuInfo)) {
        home_run_view_after_tick(&camera->home_run, &stateInfo->tick_facts);
        player_view_after_tick(players, &stateInfo->tick_facts);
        hud_after_tick(hud, &stateInfo->announcement);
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
    const SceneView* scene, HudState* hud, const CameraView* camera, double alpha, ResourceManager* rm,
    const RenderState* rs
)
{
    // Ensure the 3D rendering state is correctly set up before drawing the game screen.
    begin_3d_render(rs);
    Vector3D look, cam, skyBoxLook;

    look.x = (float)(alpha * camera->target.x + (1 - alpha) * camera->last_target.x);
    look.y = (float)(alpha * camera->target.y + (1 - alpha) * camera->last_target.y);
    look.z = (float)(alpha * camera->target.z + (1 - alpha) * camera->last_target.z);
    cam.y = (float)(alpha * camera->eye.y + (1 - alpha) * camera->last_eye.y);
    cam.z = (float)(alpha * camera->eye.z + (1 - alpha) * camera->last_eye.z);
    cam.x = (float)(alpha * camera->eye.x + (1 - alpha) * camera->last_eye.x);
    // with skybox we move to origin
    skyBoxLook.x = look.x - cam.x;
    skyBoxLook.y = look.y - cam.y;
    skyBoxLook.z = look.z - cam.z;
    // first we draw the skybox. It should not be lit or write to the depth buffer.
    glDisable(GL_LIGHTING);
    glDepthMask(GL_FALSE);
    glLoadIdentity();
    gluLookAt(
        SKYBOX_EYE.x, SKYBOX_EYE.y, SKYBOX_EYE.z, skyBoxLook.x, skyBoxLook.y, skyBoxLook.z, CAMERA_UP.x, CAMERA_UP.y,
        CAMERA_UP.z
    );

    draw_skybox(rm);

    // Re-enable depth writes for the rest of the scene.
    glDepthMask(GL_TRUE);

    glLoadIdentity();
    gluLookAt(cam.x, cam.y, cam.z, look.x, look.y, look.z, CAMERA_UP.x, CAMERA_UP.y, CAMERA_UP.z);
    glEnable(GL_LIGHTING);
    glLightfv(GL_LIGHT0, GL_POSITION, LIGHT_POSITION);

    draw_immutable_world(rm);
    draw_game_frame(scene->match, &scene->rules->scoreboard, scene->players, scene->paused, alpha, rm);

    // statistics - Switch to 2D
    begin_2d_render(rs);
    draw_statistics_2d(scene, hud, alpha, rm);
}

// lights
static int init_lights(void)
{
    // our lighting is a point light that is so far away that its practically a directional light.
    //
    // some settings, quite random, but reasonable.
    float globalAmb[] = {0.8f, 0.8f, 0.8f, 1.0f};
    float diffuse[] = {1.0f, 1.0f, 1.0f, 1.0f};
    float ambient[] = {0.8f, 0.8f, 0.8f, 1.0f};
    float specular[] = {1.0f, 1.0f, 1.0f, 1.0f};

    glEnable(GL_LIGHTING);
    glEnable(GL_LIGHT0);
    glLightModelfv(GL_LIGHT_MODEL_AMBIENT, globalAmb);
    glLightfv(GL_LIGHT0, GL_DIFFUSE, diffuse);
    glLightfv(GL_LIGHT0, GL_AMBIENT, ambient);
    glLightfv(GL_LIGHT0, GL_SPECULAR, specular);
    glLightfv(GL_LIGHT0, GL_POSITION, LIGHT_POSITION);

    return 0;
}

static void draw_skybox(ResourceManager* rm)
{
    glBindTexture(GL_TEXTURE_2D, resource_manager_get_texture(rm, "data/textures/skybox.tga"));
    glPushMatrix();
    glRotatef(90.0f, 0.0f, 1.0f, 0.0f);
    glCallList(resource_manager_get_model(rm, "data/models/skybox.obj"));
    glPopMatrix();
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

static void draw_statistics_2d(const SceneView* scene, HudState* hud, double alpha, ResourceManager* rm)
{
    const char* batter_name;
    float meterX;

    // Layout constants across the 1920x80 bottom HUD strip (symmetric ~30px outer margins):
    //   [32..130]    Outs (X / XX / XXX)
    //   [152..664]   Info / Batter (number + name + N/V stats, or announcement/cue/pause)
    //   [680..1435]  Match status (Inning/Pair, Balls, Strikes, Runs) with >=30px worst-case column gaps
    //   [1465..1665] Power / aim meter
    //   [1692..1892] Base runner map
    const float BASE_Y = VIRTUAL_HEIGHT - 80.0f;
    const float HUD_CENTER_Y = BASE_Y + 40.0f;
    const float OUTS_X = 32.0f;
    const float INFO_X = 152.0f;
    const float INFO_MAX_WIDTH = 512.0f;
    const float BATTER_STATS_X = 485.0f;
    const float BATTER_NAME_MAX_WIDTH = BATTER_STATS_X - INFO_X - 20.0f;
    const float INNING_X = 680.0f;
    const float BALLS_X = 840.0f;
    const float STRIKES_X = 1020.0f;
    const float RUNS_X = 1200.0f;
    const float METER_X = 1465.0f;
    const float BASES_X = 1692.0f;

    const float OUTS_FONT_SIZE = 38.0f;
    const float INFO_FONT_SIZE = 36.0f;
    const float STATS_FONT_SIZE = 32.0f;

    const float OUTS_Y = HUD_CENTER_Y - OUTS_FONT_SIZE * 0.5f;
    const float INFO_Y = HUD_CENTER_Y - INFO_FONT_SIZE * 0.5f;
    const float STATS_Y = HUD_CENTER_Y - STATS_FONT_SIZE * 0.5f;

    // Background strip at the bottom
    draw_texture_2d(
        resource_manager_get_texture(rm, "data/textures/empty_background.tga"), 0, BASE_Y, VIRTUAL_WIDTH, 80.0f
    );

    // OUTS (Far Left)
    if (scene->rules->scoreboard.period < 4) {
        switch (scene->rules->half_inning.outs) {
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
    if (scene->paused) {
        const float PAUSE_FONT_SIZE = 28.0f;
        draw_hud_text_fit(
            i18n_get(STR_HUD_PAUSED), INFO_X, HUD_CENTER_Y - PAUSE_FONT_SIZE * 0.5f, INFO_MAX_WIDTH, PAUSE_FONT_SIZE
        );
    } else if (hud->info_event_timer != -1) {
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
        // Who the panel is about: the candidate the human is looking at while a decision is open,
        // and otherwise the player actually at the plate.
        int index;
        int should_continue = 1;
        if (scene->rules->scoreboard.period < 4) {
            if (scene->match->offers.batter_seat == 1) {
                int candidates[BATTER_CANDIDATE_MAX];
                int count = list_batter_candidates(
                    scene->match, &scene->rules->scoreboard, &scene->rules->half_inning, candidates
                );
                int cursor = scene->input->batter_widget.highlight;
                if (count <= 0)
                    should_continue = 0;
                else
                    index = candidates[(cursor >= 0 && cursor < count) ? cursor : 0];
            } else {
                index = get_active_batter_index(scene->match);
                if (index == -1) should_continue = 0;
            }
        } else {
            int batting_team_index = get_batting_team_index(&scene->rules->scoreboard);
            int pair_idx = scene->rules->homerun_contest.pair_index;
            if (pair_idx < 0 || pair_idx >= scene->rules->scoreboard.pair_count) {
                should_continue = 0;
            } else {
                index = scene->rules->scoreboard.teams[batting_team_index].batter_runner_indices[0][pair_idx];
                if (index == -1) should_continue = 0;
            }
        }
        if (should_continue == 1) {
            const int batting_team_index = get_batting_team_index(&scene->rules->scoreboard);
            batter_name =
                scene->teams[scene->rules->scoreboard.teams[batting_team_index].value - 1].players[index].name;

            char batter_label[64];
            if (scene->match->players[index].batting.joker != JOKER_REGULAR && scene->rules->scoreboard.period < 4) {
                snprintf(batter_label, sizeof(batter_label), "%s %s", i18n_get(STR_JOKER_SHORT), batter_name);
            } else {
                snprintf(
                    batter_label, sizeof(batter_label), "%d. %s", scene->match->players[index].batting.number,
                    batter_name
                );
            }
            draw_hud_text_fit(batter_label, INFO_X, INFO_Y, BATTER_NAME_MAX_WIDTH, INFO_FONT_SIZE);

            int speed = scene->match->players[index].attributes.speed;
            int power = scene->match->players[index].attributes.power;
            char stats_str[32];
            snprintf(stats_str, sizeof(stats_str), i18n_get(STR_HUD_PLAYER_STATS_FMT), speed, power);
            draw_hud_text_fit(stats_str, BATTER_STATS_X, STATS_Y, (INNING_X - 20.0f) - BATTER_STATS_X, STATS_FONT_SIZE);
        }
    }

    // MATCH STATUS (Center — clear, readable labels with fixed non-jittering columns)
    char inn_str[32];
    if (scene->rules->scoreboard.period < 4) {
        snprintf(inn_str, sizeof(inn_str), i18n_get(STR_HUD_INNING_FMT), scene->rules->scoreboard.inning / 2 + 1);
    } else {
        int pair_count = scene->rules->scoreboard.pair_count;
        int pair_display = scene->rules->homerun_contest.pair_index + 1;
        if (pair_display < 1) pair_display = 1;
        if (pair_count > 0 && pair_display > pair_count) pair_display = pair_count;
        snprintf(inn_str, sizeof(inn_str), i18n_get(STR_HUD_PAIR_FMT), pair_display, pair_count);
    }
    print_text_2d(inn_str, (unsigned int)strlen(inn_str), INNING_X, STATS_Y, STATS_FONT_SIZE);

    char ball_str[32];
    snprintf(ball_str, sizeof(ball_str), i18n_get(STR_HUD_BALLS_FMT), scene->rules->half_inning.balls);
    print_text_2d(ball_str, (unsigned int)strlen(ball_str), BALLS_X, STATS_Y, STATS_FONT_SIZE);

    char strike_str[32];
    snprintf(strike_str, sizeof(strike_str), i18n_get(STR_HUD_STRIKES_FMT), scene->rules->half_inning.strikes);
    print_text_2d(strike_str, (unsigned int)strlen(strike_str), STRIKES_X, STATS_Y, STATS_FONT_SIZE);

    char runs_str[48];
    snprintf(
        runs_str, sizeof(runs_str), i18n_get(STR_HUD_RUNS_FMT), scene->rules->scoreboard.teams[0].runs,
        scene->rules->scoreboard.teams[1].runs
    );
    draw_hud_text_fit(runs_str, RUNS_X, STATS_Y, (METER_X - 20.0f) - RUNS_X, STATS_FONT_SIZE);

    // METER (Right-Center)
    float meter_screen_x = METER_X;
    float meter_y = BASE_Y + 20.0f;
    float meter_w = 200.0f;
    float meter_h = 40.0f;

    draw_texture_2d(
        resource_manager_get_texture(rm, "data/textures/meter.tga"), meter_screen_x, meter_y, meter_w, meter_h
    );

    // Meter Markers. The cursor value is in [0,1]; the marker travels the full bar so its edges sit flush
    // with the bar's left/right ends (no gap) — its travel range is (meter_w − marker_w), not meter_w.
    float marker_w = 5.0f;
    float marker_travel = meter_w - marker_w;
    meterX = 0.16f * catching_widget_view(scene->input);

    float field_marker_x = meter_screen_x + (alpha * meterX + (1 - alpha) * hud->last_meter_x) / 0.16f * marker_travel;
    hud->last_meter_x = meterX;

    draw_texture_2d(
        resource_manager_get_texture(rm, "data/textures/selectionBall3.tga"), field_marker_x, meter_y, marker_w, 40.0f
    );

    // The batting side's bar, asked of the gesture itself — as the catching side's is above — rather
    // than of a number the engine carries for it.
    SwingMeterView swing = swing_widget_view(&scene->input->swing_widget);

    // The MOVING marker exists only while something is actually sweeping. Drawing it unconditionally
    // parked a marker at the bar's left edge whenever there was no cursor — including through the
    // whole wait between committing a power and the ball being released, where it sat next to the
    // committed mark meaning nothing.
    if (swing.cursor_live) {
        // No previous position means nothing to interpolate FROM: a marker that has just appeared
        // would otherwise streak across the bar from wherever the last one died. -1 is the "not
        // drawn last frame" sentinel, and it is why the marker can vanish and return cleanly.
        float previous = (hud->last_swing_meter_x < 0.0f) ? swing.cursor : hud->last_swing_meter_x;
        float swing_marker_x = meter_screen_x + (alpha * swing.cursor + (1 - alpha) * previous) * marker_travel;
        hud->last_swing_meter_x = swing.cursor;
        draw_texture_2d(
            resource_manager_get_texture(rm, "data/textures/selectionBall1.tga"), swing_marker_x, meter_y, marker_w,
            40.0f
        );
    } else {
        hud->last_swing_meter_x = -1.0f;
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
        draw_texture_2d(
            resource_manager_get_texture(rm, "data/textures/selectionBall3.tga"), power_marker_x, meter_y, marker_w,
            40.0f
        );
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
        draw_texture_2d(
            resource_manager_get_texture(rm, "data/textures/selectionBall1.tga"), swing_power_marker_x, meter_y,
            marker_w, 40.0f
        );
    }

    // BASES (Far Right)
    float bases_screen_x = BASES_X;
    float bases_y = BASE_Y + 20.0f;
    float bases_w = 200.0f;
    float bases_h = 40.0f;

    draw_texture_2d(
        resource_manager_get_texture(rm, "data/textures/bases.tga"), bases_screen_x, bases_y, bases_w, bases_h
    );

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
                phase = (scene->match->players[index].body.location.z - scene->field->third_base.z) / distance;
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

            draw_texture_2d(
                resource_manager_get_texture(rm, "data/textures/basesMarker.tga"), runner_x, bases_y + 10.0f, 15.0f,
                15.0f
            );
        }
    }
}

static void load_game_screen_settings(StateInfo* stateInfo, HudState* hud, CameraView* camera)
{
    stateInfo->paused = 0;
    hud->info_event_timer = -1;
    // initialize cam
    init_camera(camera);
    // Physical world + flow + team setup
    reset_for_new_half_inning(stateInfo->match, stateInfo->field_positions, stateInfo->team_data, stateInfo->rules);
    // Referee initialization (from-menu only — no state machine active, full clean slate)
    referee_reset_for_new_inning(
        &stateInfo->rules->referee, &stateInfo->rules->half_inning, &stateInfo->rules->between_pitch
    );
    // Scan physical world to establish initial legal tracking
    initialize_referee(stateInfo->match, &stateInfo->rules->scoreboard, &stateInfo->rules->referee);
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