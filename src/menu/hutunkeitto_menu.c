#include "hutunkeitto_menu.h"
#include "camera_reels.h"
#include <stdio.h>
#include "display.h"
#include "field_layout.h"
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

static UiRect hutunkeitto_grip_minus_rect(int side)
{
    float cx = (side == 0) ? 460.0f : 1460.0f;
    return (UiRect){cx - 214.0f, 266.0f, 88.0f, 68.0f};
}

static UiRect hutunkeitto_grip_ready_rect(int side)
{
    float cx = (side == 0) ? 460.0f : 1460.0f;
    return (UiRect){cx - 110.0f, 266.0f, 220.0f, 68.0f};
}

static UiRect hutunkeitto_grip_plus_rect(int side)
{
    float cx = (side == 0) ? 460.0f : 1460.0f;
    return (UiRect){cx + 126.0f, 266.0f, 88.0f, 68.0f};
}

static UiRect hutunkeitto_choice_card_rect(int side)
{
    return (side == 0) ? (UiRect){180.0f, 294.0f, 600.0f, 88.0f} : (UiRect){1140.0f, 294.0f, 600.0f, 88.0f};
}

static UiRect hutunkeitto_pause_item_rect(int index)
{
    const float w = 520.0f;
    const float h = 76.0f;
    const float x = ((float)VIRTUAL_WIDTH - w) * 0.5f;
    const float y = (index == 0) ? 314.0f : 418.0f;
    return (UiRect){x, y, w, h};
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
    HutunkeittoState* state, const KeyStates* keyStates, const PointerState* pointer, const GameSetup* setup,
    unsigned int* rng_seed
);

// One tick of the hutunkeitto, and of the stands behind it: the tick the climb is decided, they greet the winner.
ScreenResult update_hutunkeitto_menu(
    HutunkeittoState* state, const KeyStates* keyStates, const PointerState* pointer, const GameSetup* setup,
    unsigned int* rng_seed
)
{
    const int was_paused = state->paused;
    const HutunkeittoPhase before = state->phase;
    const ScreenResult result = advance_hutunkeitto(state, keyStates, pointer, setup, rng_seed);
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
    HutunkeittoState* state, const KeyStates* keyStates, const PointerState* pointer, const GameSetup* setup,
    unsigned int* rng_seed
)
{
    const TeamControlMode team1_control = setup->teams[0].control;
    const TeamControlMode team2_control = setup->teams[1].control;
    const UiNav any_nav = ui_nav_from_any(keyStates);

    // Hutunkeitto takes place on the field (point of no return): Esc / Action 2 toggles the Pause card
    // instead of rewinding to Batting Order, so players cannot accidentally abort or re-roll the toss.
    if (state->paused) {
        if (any_nav.back) {
            state->paused = 0;
            return SCREEN_STAY;
        }
        const UiFocusItem items[2] = {{hutunkeitto_pause_item_rect(0), 1}, {hutunkeitto_pause_item_rect(1), 1}};
        const int chosen = ui_focus_chosen(items, 2, pointer, &any_nav, &state->pause_focus);
        if (chosen == 0) {
            state->paused = 0;
            return SCREEN_STAY;
        }
        if (chosen == 1) {
            state->paused = 0;
            return SCREEN_BACK;
        }
        state->pause_focus = ui_focus_neighbor(items, 2, state->pause_focus, ui_nav_dir(&any_nav));
        return SCREEN_STAY;
    }

    if (any_nav.back) {
        state->paused = 1;
        state->pause_focus = 0;
        return SCREEN_STAY;
    }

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
                int ptr_plus = ui_button_interact(hutunkeitto_grip_plus_rect(0), pointer, 1).pressed;
                int ptr_minus = ui_button_interact(hutunkeitto_grip_minus_rect(0), pointer, 1).pressed;
                int ptr_ready = ui_button_interact(hutunkeitto_grip_ready_rect(0), pointer, 1).clicked;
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
                int ptr_plus = ui_button_interact(hutunkeitto_grip_plus_rect(1), pointer, 1).pressed;
                int ptr_minus = ui_button_interact(hutunkeitto_grip_minus_rect(1), pointer, 1).pressed;
                int ptr_ready = ui_button_interact(hutunkeitto_grip_ready_rect(1), pointer, 1).clicked;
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
        const UiFocusItem items[2] = {{hutunkeitto_choice_card_rect(0), 1}, {hutunkeitto_choice_card_rect(1), 1}};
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
        // cleanly below the scoreboard against the sunlit field.
        rig_root = mat4_mul(
            mat4_mul(mat4_translate(0.0f, 2.02f, 2.65f), mat4_scale(0.78f, 0.78f, 0.78f)), mat4_rotate_x(90.0f)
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

void draw_hutunkeitto_menu(
    const HutunkeittoState* state, const MatchTeams* teams, TeamControlMode team1_control,
    TeamControlMode team2_control, int is_season_fixture, Stadium* stadium, float backdrop_seconds,
    const PointerState* pointer, const ScreenGeometry* screen, Language lang, ResourceManager* rm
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
        draw_menu_layout_2d(rm);
        if (state->toss_held) {
            draw_hutunkeitto_toss_3d(state, teams, 0, screen, rm);
        }
    }

    // 2D UI
    begin_2d_render(screen);
    const PointerState* active_ptr = state->paused ? NULL : pointer;

    const float center_x = VIRTUAL_WIDTH / 2.0f;
    const float team_y = VIRTUAL_HEIGHT * 0.16f;
    const float team1_x = VIRTUAL_WIDTH * 0.25f;
    const float team2_x = VIRTUAL_WIDTH * 0.75f;
    const float team_size = 38.0f;
    const int human1 = !team_is_ai(team1_control);
    const int human2 = !team_is_ai(team2_control);

    // Each side's name stands over its own arm (team 1 grips from the left, team 2 from the right) from
    // the toss to the choice, so it is always clear whose hand is whose.
    char team1_label[96];
    char team2_label[96];
    format_team_label(teams, 0, lang, team1_label, sizeof(team1_label));
    format_team_label(teams, 1, lang, team2_label, sizeof(team2_label));

    if (state->phase != HUTUNKEITTO_CHOICE) {
        if (has_stadium) {
            ui_draw_translucent_panel((UiRect){team1_x - 310.0f, team_y - 16.0f, 620.0f, 74.0f});
            ui_draw_translucent_panel((UiRect){team2_x - 310.0f, team_y - 16.0f, 620.0f, 74.0f});
        }
        draw_text_2d_fit(
            team1_label, team1_x, team_y, VIRTUAL_WIDTH * 0.30f, ui_text_unchecked(team_size), TEXT_ALIGN_CENTER
        );
        draw_text_2d_fit(
            team2_label, team2_x, team_y, VIRTUAL_WIDTH * 0.30f, ui_text_unchecked(team_size), TEXT_ALIGN_CENTER
        );
    }

    if (state->phase == HUTUNKEITTO_GRIP) {
        if (human1 && !state->left_ready) {
            if (has_stadium) {
                ui_draw_translucent_panel((UiRect){460.0f - 226.0f, 256.0f, 452.0f, 88.0f});
            }
            ui_draw_button(
                hutunkeitto_grip_minus_rect(0), "-", ui_text_unchecked(44.0f), UI_BTN_NORMAL, 0, 1, active_ptr
            );
            ui_draw_button(
                hutunkeitto_grip_ready_rect(0), i18n_get(lang, STR_UI_READY), ui_text_unchecked(36.0f), UI_BTN_PRIMARY,
                0, 1, active_ptr
            );
            ui_draw_button(
                hutunkeitto_grip_plus_rect(0), "+", ui_text_unchecked(44.0f), UI_BTN_NORMAL, 0, 1, active_ptr
            );
        }
        if (human2 && !state->right_ready) {
            if (has_stadium) {
                ui_draw_translucent_panel((UiRect){1460.0f - 226.0f, 256.0f, 452.0f, 88.0f});
            }
            ui_draw_button(
                hutunkeitto_grip_minus_rect(1), "-", ui_text_unchecked(44.0f), UI_BTN_NORMAL, 0, 1, active_ptr
            );
            ui_draw_button(
                hutunkeitto_grip_ready_rect(1), i18n_get(lang, STR_UI_READY), ui_text_unchecked(36.0f), UI_BTN_PRIMARY,
                0, 1, active_ptr
            );
            ui_draw_button(
                hutunkeitto_grip_plus_rect(1), "+", ui_text_unchecked(44.0f), UI_BTN_NORMAL, 0, 1, active_ptr
            );
        }
    } else if (state->phase == HUTUNKEITTO_CHOICE) {
        const float title_y = VIRTUAL_HEIGHT * 0.16f;
        const float title_size = 50.0f;

        if (has_stadium) {
            ui_draw_translucent_panel((UiRect){center_x - 560.0f, title_y - 18.0f, 1120.0f, 92.0f});
        }
        draw_text_2d_fit(
            i18n_get(lang, STR_HUTUNKEITTO_WHO_BATS_FIRST), center_x, title_y, VIRTUAL_WIDTH - 120.0f,
            ui_text_unchecked(title_size), TEXT_ALIGN_CENTER
        );
        if (!state->toss_held) {
            // Before a super inning nobody grips the bat: say whose choice it is and why (§11).
            char chooser_line[160];
            snprintf(
                chooser_line, sizeof(chooser_line), i18n_get(lang, STR_HUTUNKEITTO_WINNER_CHOOSES_FMT),
                state->chooser == 0 ? team1_label : team2_label
            );
            if (has_stadium) {
                ui_draw_translucent_panel((UiRect){center_x - 520.0f, VIRTUAL_HEIGHT * 0.48f - 14.0f, 1040.0f, 66.0f});
            }
            draw_text_2d_fit(
                chooser_line, center_x, VIRTUAL_HEIGHT * 0.48f, VIRTUAL_WIDTH - 120.0f, ui_text_unchecked(32.0f),
                TEXT_ALIGN_CENTER
            );
        }

        if (has_stadium) {
            ui_draw_translucent_panel(hutunkeitto_choice_card_rect(0));
            ui_draw_translucent_panel(hutunkeitto_choice_card_rect(1));
        }
        ui_draw_button(
            hutunkeitto_choice_card_rect(0), team1_label, ui_text_unchecked(40.0f),
            (state->focus == 0) ? UI_BTN_PRIMARY : UI_BTN_NORMAL, state->focus == 0, 1, active_ptr
        );
        ui_draw_button(
            hutunkeitto_choice_card_rect(1), team2_label, ui_text_unchecked(40.0f),
            (state->focus == 1) ? UI_BTN_PRIMARY : UI_BTN_NORMAL, state->focus == 1, 1, active_ptr
        );
    }

    if (state->paused) {
        render_blur_screen(screen, 1.35f);
        begin_2d_render(screen);
        render_draw_rect_2d(
            0.0f, -400.0f, (float)VIRTUAL_WIDTH, (float)VIRTUAL_HEIGHT + 800.0f, 0.0f, 0.0f, 0.0f, 0.45f
        );
        const UiRect card = {((float)VIRTUAL_WIDTH - 760.0f) * 0.5f, 180.0f, 760.0f, 354.0f};
        ui_draw_translucent_panel(card);
        draw_text_2d_fit(
            i18n_get(lang, STR_PAUSE_TITLE), center_x, card.y + 40.0f, card.w - 80.0f, ui_text_unchecked(66.0f),
            TEXT_ALIGN_CENTER
        );

        const char* exit_label = is_season_fixture ? i18n_get(lang, STR_SEASON_TITLE) : i18n_get(lang, STR_MAIN_MENU);
        const char* labels[2] = {i18n_get(lang, STR_PAUSE_RESUME), exit_label};
        const int pf = (state->pause_focus == 1) ? 1 : 0;
        for (int i = 0; i < 2; i++) {
            ui_draw_button(
                hutunkeitto_pause_item_rect(i), labels[i], ui_text_unchecked(42.0f),
                (pf == i) ? UI_BTN_PRIMARY : UI_BTN_NORMAL, pf == i, 1, pointer
            );
        }
    }
}
