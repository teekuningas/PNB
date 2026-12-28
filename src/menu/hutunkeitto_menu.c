#include "hutunkeitto_menu.h"
#include "camera_reels.h"
#include <stdio.h>
#include "field_layout.h"
#include "game_screen.h"
#include "hud.h"
#include "menu_helpers.h"
#include "player_renderer.h"
#include "rng.h"
#include "player_utils.h"
#include "ui_draw.h"
#include "render.h"
#include "i18n.h"
#include "key_states.h"
#include "menu_types.h"
#include "ui_layout.h"
#include "ui_scaffold.h"

#define BAT_DEFAULT_HEIGHT -1.0f
#define LEFT_HAND_DEFAULT_HEIGHT 0.1f
#define RIGHT_HAND_DEFAULT_HEIGHT 0.22f
#define SCALE_FACTOR 0.005f
#define POSITION_SCALE_ADDITION 0.00065f
#define BAT_MOVING_SPEED 0.0025f
#define BAT_DROP_MOVING_SPEED 0.03f
#define SCALE_LIMIT 30
#define HAND_WIDTH 0.12f
#define BAT_HEIGHT_CONSTANT 0.58f
#define MOVING_AWAY_SPEED 0.002f

#define TOSS_NAME_WIDTH 620.0f
#define TOSS_NAME_HEIGHT 64.0f
#define TOSS_GRIP_STEP 88.0f
#define TOSS_GRIP_READY 220.0f
#define TOSS_GRIP_PAD 10.0f
#define TOSS_TOP_AT 0.145f

HutunkeittoLayout hutunkeitto_layout(const UiFrame* ui)
{
    const float control_h = ui_control_height(&ui->metrics);
    const float margin = ui_margin(ui);
    const UiRect safe = ui->safe;
    float top = safe.y + TOSS_TOP_AT * safe.h;
    const float beneath_corner = ui->corner.y + ui->corner.h + UI_GAP;
    if (ui->corner.h > 0.0f && top < beneath_corner) top = beneath_corner;
    const UiRect room = {safe.x + margin, top, safe.w - 2.0f * margin, safe.y + safe.h - margin - top};

    HutunkeittoLayout at;
    at.question = (UiRect){room.x, top, room.w, TOSS_NAME_HEIGHT};
    if (at.question.w > 1100.0f)
        at.question = (UiRect){safe.x + 0.5f * safe.w - 550.0f, top, 1100.0f, TOSS_NAME_HEIGHT};
    for (int side = 0; side < 2; side++) {
        const UiRect half = ui_grid_cell(room, 2, room.h, UI_GAP, 0.0f, side);
        const float w = half.w < TOSS_NAME_WIDTH ? half.w : TOSS_NAME_WIDTH;
        const UiRect column = {half.x + 0.5f * (half.w - w), half.y, w, half.h};
        const UiCut named = ui_cut_top(column, TOSS_NAME_HEIGHT, UI_GAP);
        at.name[side] = named.strip;
        at.choice[side] = ui_cut_top(named.rest, control_h + 12.0f, 0.0f).strip;

        // The two steps stand either side of Ready, or beneath it where the three do not fit in a row.
        const float abreast = 2.0f * TOSS_GRIP_STEP + TOSS_GRIP_READY + 4.0f * TOSS_GRIP_PAD;
        const int in_row = abreast <= w;
        const float grip_w = in_row ? abreast : w;
        const float grip_h = (in_row ? control_h : 2.0f * control_h + TOSS_GRIP_PAD) + 2.0f * TOSS_GRIP_PAD;
        at.grip[side] = (UiRect){column.x + 0.5f * (w - grip_w), named.rest.y, grip_w, grip_h};
        const UiRect inner = ui_inset(at.grip[side], TOSS_GRIP_PAD);
        if (in_row) {
            const UiCut narrower = ui_cut_left(inner, TOSS_GRIP_STEP, TOSS_GRIP_PAD);
            const UiCut wider = ui_cut_right(narrower.rest, TOSS_GRIP_STEP, TOSS_GRIP_PAD);
            at.narrower[side] = narrower.strip;
            at.wider[side] = wider.strip;
            at.ready[side] = wider.rest;
        } else {
            const UiCut ready = ui_cut_top(inner, control_h, TOSS_GRIP_PAD);
            at.ready[side] = ready.strip;
            at.narrower[side] = ui_grid_cell(ready.rest, 2, control_h, TOSS_GRIP_PAD, 0.0f, 0);
            at.wider[side] = ui_grid_cell(ready.rest, 2, control_h, TOSS_GRIP_PAD, 0.0f, 1);
        }
    }
    at.chooser = at.question;
    const float below_choice = at.choice[0].y + at.choice[0].h + UI_GAP;
    const float preferred_chooser_y = safe.y + 0.47f * safe.h;
    const float max_chooser_y = safe.y + safe.h - margin - at.chooser.h;
    at.chooser.y = preferred_chooser_y > below_choice ? preferred_chooser_y : below_choice;
    if (at.chooser.y > max_chooser_y) at.chooser.y = max_chooser_y;
    return at;
}

static void init_hutunkeitto_state(HutunkeittoState* state)
{
    state->bat_timer = 0;
    state->bat_timer_limit = 0;
    state->bat_timer_count = 0;
    state->phase = HUTUNKEITTO_TOSS;
    state->bat_height = BAT_DEFAULT_HEIGHT;
    state->bat_position = 0.0f;
    state->left_ready = 0;
    state->right_ready = 0;
    state->turn_count = 0;
    state->hands_z = 1.0f;
    state->left_hand_height = 0.15f;
    state->left_hand_position = -0.075f;
    state->right_hand_height = 0.25f;
    state->right_hand_position = 0.075f;
    state->referee_hand_height = 0.15f;
    state->temp_left_height = 0.0f;
    state->left_scale_count = 0;
    state->right_scale_count = 0;
    state->plays_first = 0;
    state->chooser = 0;
    state->toss_held = 1;
    state->focus = 0;
    state->paused = 0;
    state->pause_focus = 0;
    crowd_mood_init(&state->crowd);
}

static void init_hutunkeitto_winner_choice(HutunkeittoState* state, int winner_slot)
{
    init_hutunkeitto_state(state);
    state->toss_held = 0;
    state->chooser = (winner_slot == 1) ? 1 : 0;
    state->phase = HUTUNKEITTO_CHOICE;
}

void enter_hutunkeitto(HutunkeittoState* state, int toss, const GameSetup* setup)
{
    if (toss) {
        init_hutunkeitto_state(state);
    } else {
        init_hutunkeitto_winner_choice(state, setup->hutunkeitto_winner);
    }
}

void finish_hutunkeitto(const HutunkeittoState* state, GameSetup* setup)
{
    setup->hutunkeitto_winner = state->chooser;
    setup->plays_first = state->plays_first;
}

static ScreenResult advance_hutunkeitto(
    HutunkeittoState* state, const KeyStates* keyStates, const PointerState* pointer, const UiFrame* ui,
    const GameSetup* setup, unsigned int* rng_seed
);

// One tick of the hutunkeitto, and of the stands behind it: the tick the climb is decided, they greet the winner.
ScreenResult update_hutunkeitto_menu(
    HutunkeittoState* state, const KeyStates* keyStates, const PointerState* pointer, const UiFrame* ui,
    const GameSetup* setup, unsigned int* rng_seed
)
{
    const int was_paused = state->paused;
    const HutunkeittoPhase before = state->phase;
    const ScreenResult result = advance_hutunkeitto(state, keyStates, pointer, ui, setup, rng_seed);
    if (!was_paused) {
        const int decided = (before == HUTUNKEITTO_LIFT && state->phase == HUTUNKEITTO_CHOICE);
        const CrowdMoodInput crowd_in = {
            .hutunkeitto_winner_side = !decided ? 0.0f : ((state->chooser == 0) ? 1.0f : -1.0f),
        };
        crowd_mood_after_tick(&state->crowd, &crowd_in);
    }
    return result;
}

static ScreenResult advance_hutunkeitto(
    HutunkeittoState* state, const KeyStates* keyStates, const PointerState* pointer, const UiFrame* ui,
    const GameSetup* setup, unsigned int* rng_seed
)
{
    const TeamControlMode team1_control = setup->teams[0].control;
    const TeamControlMode team2_control = setup->teams[1].control;
    const UiNav any_nav = ui_nav_from_any(keyStates);

    // Hutunkeitto takes place on the field (point of no return): Esc / Action 2 toggles the Pause card
    // instead of rewinding to Batting Order, so players cannot accidentally abort or re-roll the toss.
    if (state->paused) {
        const PauseAction action = update_pause_menu(&state->pause_focus, keyStates, pointer, ui);
        if (action != PAUSE_ACTION_NONE) state->paused = 0;
        return action == PAUSE_ACTION_MAIN_MENU ? SCREEN_BACK : SCREEN_STAY;
    }

    if (any_nav.back) {
        state->paused = 1;
        state->pause_focus = 0;
        return SCREEN_STAY;
    }

    const HutunkeittoLayout at = hutunkeitto_layout(ui);
    if (state->phase == HUTUNKEITTO_TOSS) {
        state->bat_timer_limit = 30 + seeded_rand(rng_seed, 15);
        state->bat_timer = 0;
        state->phase = HUTUNKEITTO_BAT_FALLING;
    } else if (state->phase == HUTUNKEITTO_BAT_FALLING) {
        state->bat_timer += 1;
        state->bat_height = BAT_DEFAULT_HEIGHT + (float)state->bat_timer * BAT_DROP_MOVING_SPEED;
        if (state->bat_timer > state->bat_timer_limit) {
            state->phase = HUTUNKEITTO_CATCH;
            state->bat_timer_count = state->bat_timer;
            state->bat_timer = 0;
        }
    } else if (state->phase == HUTUNKEITTO_CATCH) {
        state->right_hand_position = 0.0f;
        state->right_hand_height = RIGHT_HAND_DEFAULT_HEIGHT;
        state->left_hand_position = 0.0f;
        state->left_hand_height = LEFT_HAND_DEFAULT_HEIGHT;
        state->phase = HUTUNKEITTO_GRIP;

    } else if (state->phase == HUTUNKEITTO_GRIP) {
        if (!team_is_ai(team1_control)) {
            if (!state->left_ready) {
                int ptr_plus = ui_button_interact(at.wider[0], pointer, 1).pressed;
                int ptr_minus = ui_button_interact(at.narrower[0], pointer, 1).pressed;
                int ptr_ready = ui_button_interact(at.ready[0], pointer, 1).clicked;
                if (keyStates->down[team1_control][KEY_UP] || ptr_plus) {
                    if (state->left_scale_count < SCALE_LIMIT) {
                        state->left_scale_count += 1;
                    }
                } else if (keyStates->down[team1_control][KEY_DOWN] || ptr_minus) {
                    if (state->left_scale_count > -SCALE_LIMIT) {
                        state->left_scale_count -= 1;
                    }
                }
                if (keyStates->released[team1_control][KEY_2] || ptr_ready) {
                    state->left_ready = 1;
                }
            }
        } else {
            state->left_ready = 1;
        }
        if (!team_is_ai(team2_control)) {
            if (!state->right_ready) {
                int ptr_plus = ui_button_interact(at.wider[1], pointer, 1).pressed;
                int ptr_minus = ui_button_interact(at.narrower[1], pointer, 1).pressed;
                int ptr_ready = ui_button_interact(at.ready[1], pointer, 1).clicked;
                if (keyStates->down[team2_control][KEY_UP] || ptr_plus) {
                    if (state->right_scale_count < SCALE_LIMIT) {
                        state->right_scale_count += 1;
                        state->left_hand_height =
                            LEFT_HAND_DEFAULT_HEIGHT - (float)state->right_scale_count * POSITION_SCALE_ADDITION;
                    }
                } else if (keyStates->down[team2_control][KEY_DOWN] || ptr_minus) {
                    if (state->right_scale_count > -SCALE_LIMIT) {
                        state->right_scale_count -= 1;
                        state->left_hand_height =
                            LEFT_HAND_DEFAULT_HEIGHT - (float)state->right_scale_count * POSITION_SCALE_ADDITION;
                    }
                }
                if (keyStates->released[team2_control][KEY_2] || ptr_ready) {
                    state->right_ready = 1;
                }
            }
        } else {
            state->right_ready = 1;
        }
        if (state->left_ready == 1 && state->right_ready == 1) {
            state->phase = HUTUNKEITTO_CLIMB;
        }
    } else if (state->phase == HUTUNKEITTO_CLIMB) {
        float turn_height = (HAND_WIDTH * (1.0f + SCALE_FACTOR * (float)state->left_scale_count) +
                             HAND_WIDTH * (1.0f + SCALE_FACTOR * (float)state->right_scale_count)) /
                            2.0f;
        state->bat_timer += 1;
        state->bat_height = BAT_DEFAULT_HEIGHT + (float)state->bat_timer_count * BAT_DROP_MOVING_SPEED +
                            (float)state->bat_timer * BAT_MOVING_SPEED;
        if (state->turn_count % 2 == 0) {
            if (state->right_hand_height < RIGHT_HAND_DEFAULT_HEIGHT - turn_height) {
                if (state->bat_height - BAT_HEIGHT_CONSTANT > RIGHT_HAND_DEFAULT_HEIGHT - turn_height) {
                    state->phase = HUTUNKEITTO_LIFT;
                    state->bat_timer = 0;
                } else {
                    state->turn_count += 1;
                    state->temp_left_height = state->left_hand_height;
                }
            } else {
                state->left_hand_height += BAT_MOVING_SPEED;
                state->right_hand_height -= BAT_MOVING_SPEED;
            }
        } else if (state->turn_count % 2 == 1) {
            if (state->left_hand_height < state->temp_left_height - turn_height) {
                if (state->bat_height - BAT_HEIGHT_CONSTANT > state->temp_left_height - turn_height) {
                    state->phase = HUTUNKEITTO_LIFT;
                    state->bat_timer = 0;
                } else {
                    state->turn_count += 1;
                }
            } else {
                state->left_hand_height -= BAT_MOVING_SPEED;
                state->right_hand_height += BAT_MOVING_SPEED;
            }
        }
    } else if (state->phase == HUTUNKEITTO_LIFT) {
        if (state->bat_timer < 50) {
            state->bat_timer += 1;
        } else {
            state->chooser = (state->turn_count % 2 == 0) ? 0 : 1;
            state->phase = HUTUNKEITTO_CHOICE;
        }
        if (state->turn_count % 2 == 0) {
            state->bat_position = -(float)state->bat_timer * MOVING_AWAY_SPEED;
            state->left_hand_position = -(float)state->bat_timer * MOVING_AWAY_SPEED;
        } else if (state->turn_count % 2 == 1) {
            state->bat_position = (float)state->bat_timer * MOVING_AWAY_SPEED;
            state->right_hand_position = (float)state->bat_timer * MOVING_AWAY_SPEED;
        }
        state->hands_z = 1.0f - (float)state->bat_timer * MOVING_AWAY_SPEED / 2.0f;
    } else if (state->phase == HUTUNKEITTO_CHOICE) {
        const TeamControlMode control = (state->chooser == 0) ? team1_control : team2_control;
        if (team_is_ai(control)) {
            // The AI always chooses to field first.
            state->plays_first = (state->chooser == 0) ? 1 : 0;
            return SCREEN_DONE;
        }
        // The winning captain's pad chooses: who bats first, Team 1 or Team 2.
        const UiFocusItem items[2] = {{at.choice[0], 1}, {at.choice[1], 1}};
        const UiNav nav = ui_nav_from_pad(keyStates, control);
        const int chosen = ui_focus_chosen(items, 2, pointer, &nav, &state->focus);
        if (chosen >= 0) {
            state->plays_first = chosen;
            return SCREEN_DONE;
        }
        state->focus = ui_focus_neighbor(items, 2, state->focus, ui_nav_dir(&nav));
    }
    return SCREEN_STAY;
}

// The opening toss in 3D: the bat, the referee's striped hand and both captains' hands.
// When `upright` is non-zero, the rig stands vertically at home plate inside the already-active
// 3D stadium pass alongside both captains and the referee; otherwise it renders the classic top-down view.
static void draw_hutunkeitto_toss_3d(
    const HutunkeittoState* state, const MatchTeams* teams, int upright, const ScreenGeometry* screen,
    ResourceManager* rm
)
{
    const int team1_idx = teams->team_ids[0];
    const int team2_idx = teams->team_ids[1];
    RenderTexture captain_tex[2];
    for (int side = 0; side < 2; side++)
        captain_tex[side] =
            player_renderer_get_team_texture(teams->team_data, teams->num_teams, team1_idx, team2_idx, side, 0);
    // The referee wears stripes no club kit has, so the third hand never reads as either team's.
    RenderTexture ref_tex = resource_manager_get_texture(rm, "data/textures/referee.png");

    Mat4 rig_root = mat4_identity();
    if (upright) {
        // Both club captains face each other across home plate, with the striped referee centered behind them.
        for (int side = 0; side < 2; side++) {
            const FieldFigure captain = field_toss_captain(side);
            player_renderer_draw_standing(
                captain_tex[side], BODY_DRESS_BARE, captain.position.x, captain.position.z, captain.facing.x,
                captain.facing.z
            );
        }
        const FieldFigure referee = field_toss_referee();
        player_renderer_draw_standing(
            player_renderer_get_referee_texture(), BODY_DRESS_BARE, referee.position.x, referee.position.z,
            referee.facing.x, referee.facing.z
        );
        if (!state->toss_held || state->phase == HUTUNKEITTO_CHOICE) return;

        // Soft macro depth-of-field blur over the sunlit stadium and standing figures so the foreground
        // upright bat and hands read naturally in crisp close-up focus.
        render_blur_screen(screen, 1.20f);
        render_clear_depth();
        begin_3d_render(screen);

        // Rotate the classic top-down rig +90 deg around X so the bat stands vertically (+Y up)
        // cleanly below the scoreboard against the sunlit field, framed at the same relative depth
        // and scale in front of BEHIND_THE_BAT as in 1.6.
        rig_root = mat4_mul(
            mat4_mul(mat4_translate(0.0f, 1.86f, 2.55f), mat4_scale(0.75f, 0.75f, 0.75f)), mat4_rotate_x(90.0f)
        );
    } else {
        if (!state->toss_held) return;
        render_clear_depth();
        begin_3d_render(screen);
        render_set_3d_camera((Vector3D){0.0f, 2.3f, 0.0f}, (Vector3D){0.0f, 0.0f, 0.0f}, (Vector3D){0.0f, 0.0f, -1.0f});
        const SceneLight light = scene_light_summer_evening();
        render_set_scene_light(&light);
    }

    RenderMesh bat_model = resource_manager_get_model(rm, "data/models/hutunkeitto_bat.obj");
    RenderMesh hand_model = resource_manager_get_model(rm, "data/models/hutunkeitto_hand.obj");

    const Mat4 rx_neg = mat4_rotate_x(-90.0f);
    const Mat4 rz_pos = mat4_rotate_z(90.0f);
    const Mat4 rz_neg = mat4_rotate_z(-90.0f);
    const Mat4 hand_offset = mat4_translate(0.0f, 0.0f, -0.35f);

    // Bat
    Mat4 bat_mat = mat4_mul(
        rig_root,
        mat4_mul(
            mat4_mul(
                mat4_translate(state->bat_position, state->hands_z, state->bat_height), mat4_scale(0.6f, 0.5f, 0.45f)
            ),
            rx_neg
        )
    );
    render_draw_mesh(bat_model, captain_tex[0], bat_mat, RENDER_SHADING_LIT);

    // Right hand (team 2)
    Mat4 right_mat = mat4_mul(
        rig_root, mat4_mul(
                      mat4_mul(
                          mat4_mul(
                              mat4_mul(
                                  mat4_translate(state->right_hand_position, state->hands_z, state->right_hand_height),
                                  mat4_scale(0.5f, 0.5f, 0.5f * (1.0f + (float)state->right_scale_count * SCALE_FACTOR))
                              ),
                              hand_offset
                          ),
                          rz_neg
                      ),
                      rx_neg
                  )
    );
    render_draw_mesh(hand_model, captain_tex[1], right_mat, RENDER_SHADING_LIT);

    // Left hand (team 1)
    Mat4 left_mat = mat4_mul(
        rig_root, mat4_mul(
                      mat4_mul(
                          mat4_mul(
                              mat4_mul(
                                  mat4_translate(state->left_hand_position, state->hands_z, state->left_hand_height),
                                  mat4_scale(0.5f, 0.5f, 0.5f * (1.0f + (float)state->left_scale_count * SCALE_FACTOR))
                              ),
                              hand_offset
                          ),
                          rz_pos
                      ),
                      rx_neg
                  )
    );
    render_draw_mesh(hand_model, captain_tex[0], left_mat, RENDER_SHADING_LIT);

    // Referee hand
    Mat4 ref_mat = mat4_mul(
        rig_root,
        mat4_mul(
            mat4_mul(
                mat4_mul(mat4_translate(0.0f, 1.0f, state->referee_hand_height), mat4_scale(0.5f, 0.5f, 0.5f)), rz_pos
            ),
            rx_neg
        )
    );
    render_draw_mesh(hand_model, ref_tex, ref_mat, RENDER_SHADING_LIT);
}

// Words on a panel of their own over the stadium, or straight on the menu's meadow without one.
static void draw_toss_words(UiRect r, const char* text, UiTextSize size, int on_panel)
{
    if (on_panel) ui_draw_translucent_panel(r);
    ui_draw_words_fitted(
        text, r.x + 0.5f * r.w, r.y + 0.5f * r.h, r.w - UI_BUTTON_TEXT_INSET, size, 0.0f, 0.0f, 0.0f, 1.0f
    );
}

void draw_hutunkeitto_menu(
    const HutunkeittoState* state, const MatchTeams* teams, TeamControlMode team1_control,
    TeamControlMode team2_control, int is_season_fixture, Stadium* stadium, float backdrop_seconds,
    const PointerState* pointer, const UiFrame* ui, const ScreenGeometry* screen, Language lang, ResourceManager* rm
)
{
    CrowdMood mood = state->crowd;
    mood.clock_seconds = backdrop_seconds;
    const CameraPose view = camera_reel_pose(&CAMERA_REEL_HUTUNKEITTO, backdrop_seconds);
    const StadiumBackdropParams backdrop = {
        .eye = view.eye,
        .target = view.target,
        .sky_time = backdrop_seconds,
        .scoreboard = stadium_scoreboard_for_matchup(
            teams->team_data, teams->num_teams, teams->team_ids[0], teams->team_ids[1], 0, 0, lang
        ),
        .mood = mood,
    };
    const int has_stadium = stadium_draw_backdrop(stadium, &backdrop, screen);

    if (has_stadium) {
        draw_hutunkeitto_toss_3d(state, teams, 1, screen, rm);
    } else {
        begin_2d_render(screen);
        draw_menu_layout_2d(rm, screen);
        if (state->toss_held) {
            draw_hutunkeitto_toss_3d(state, teams, 0, screen, rm);
        }
    }

    // 2D UI
    begin_2d_render(screen);
    const PointerState* active_ptr = state->paused ? NULL : pointer;

    const HutunkeittoLayout at = hutunkeitto_layout(ui);
    const UiMetrics* m = &ui->metrics;
    const int human[2] = {!team_is_ai(team1_control), !team_is_ai(team2_control)};
    const int ready[2] = {state->left_ready, state->right_ready};
    char team_label[2][96];
    for (int side = 0; side < 2; side++)
        format_team_label(teams, side, lang, team_label[side], sizeof(team_label[side]));

    if (state->phase == HUTUNKEITTO_CHOICE) {
        const UiTextSize heading = ui_text(m, UI_TEXT_HEADING);
        draw_toss_words(at.question, i18n_get(lang, STR_HUTUNKEITTO_WHO_BATS_FIRST), heading, has_stadium);
        if (!state->toss_held) {
            // Before a super inning nobody grips the bat: say whose choice it is and why (§11).
            char chooser_line[160];
            snprintf(
                chooser_line, sizeof(chooser_line), i18n_get(lang, STR_HUTUNKEITTO_WINNER_CHOOSES_FMT),
                team_label[state->chooser == 0 ? 0 : 1]
            );
            draw_toss_words(at.chooser, chooser_line, ui_text(m, UI_TEXT_LABEL), has_stadium);
        }
        for (int side = 0; side < 2; side++) {
            const int focused = state->focus == side;
            if (has_stadium) ui_draw_translucent_panel(at.choice[side]);
            ui_draw_button(
                at.choice[side], team_label[side], ui_text(m, UI_TEXT_BODY), focused ? UI_BTN_PRIMARY : UI_BTN_NORMAL,
                focused, 1, active_ptr
            );
        }
    } else {
        // Each side's name stands over its own arm from the toss to the choice, so it is always clear whose hand is
        // whose.
        for (int side = 0; side < 2; side++) {
            draw_toss_words(at.name[side], team_label[side], ui_text(m, UI_TEXT_HEADING), has_stadium);
            if (state->phase != HUTUNKEITTO_GRIP || !human[side] || ready[side]) continue;
            if (has_stadium) ui_draw_translucent_panel(at.grip[side]);
            const UiTextSize words = ui_text(m, UI_TEXT_BODY);
            ui_draw_button(at.narrower[side], "-", words, UI_BTN_NORMAL, 0, 1, active_ptr);
            ui_draw_button(at.ready[side], i18n_get(lang, STR_UI_READY), words, UI_BTN_PRIMARY, 0, 1, active_ptr);
            ui_draw_button(at.wider[side], "+", words, UI_BTN_NORMAL, 0, 1, active_ptr);
        }
    }

    if (state->paused) {
        render_blur_screen(screen, 1.35f);
        begin_2d_render(screen);
        draw_pause_card(
            ui, state->pause_focus, is_season_fixture ? STR_SEASON_TITLE : STR_MAIN_MENU, screen, pointer, lang
        );
    }
}
