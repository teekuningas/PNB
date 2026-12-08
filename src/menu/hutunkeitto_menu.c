#include "hutunkeitto_menu.h"
#include <stdio.h>
#include "render.h"
#include "display.h"
#include "i18n.h"
#include "input_profile.h"
#include "key_config.h"
#include "key_states.h"
#include "menu_types.h"
#include "menu_helpers.h"
#include "rng.h"
#include "player_utils.h"
#include "ui_draw.h"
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

void init_hutunkeitto_state(HutunkeittoState* state)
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
    state->pointer = 0;
    state->rem = 2;
}

void init_hutunkeitto_winner_choice(HutunkeittoState* state, int winner_slot)
{
    init_hutunkeitto_state(state);
    state->toss_held = 0;
    state->chooser = (winner_slot == 1) ? 1 : 0;
    state->phase = HUTUNKEITTO_CHOICE;
}

MenuStage update_hutunkeitto_menu(
    HutunkeittoState* state, const KeyStates* keyStates, const PointerState* pointer, TeamControlMode team1_control,
    TeamControlMode team2_control, GameSetup* gameSetup, unsigned int* rng_seed
)
{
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
        gameSetup->hutunkeitto_winner = state->chooser;
        if (!team_is_ai(control)) {
            if (pointer && pointer->active) {
                for (int side = 0; side < 2; side++) {
                    UiButtonResult res = ui_button_interact(hutunkeitto_choice_card_rect(side), pointer, 1);
                    if (res.hovered && pointer->moved) {
                        state->pointer = side;
                    }
                    if (res.clicked) {
                        state->pointer = side;
                        state->plays_first = side;
                        gameSetup->plays_first = state->plays_first;
                        return MENU_STAGE_GO_TO_GAME;
                    }
                }
            }
            if (keyStates->released[control][KEY_2]) {
                state->plays_first = (state->pointer == 0) ? 0 : 1;
                gameSetup->plays_first = state->plays_first;
                return MENU_STAGE_GO_TO_GAME;
            } else if (keyStates->released[control][KEY_RIGHT]) {
                state->pointer = (state->pointer + 1) % state->rem;
            } else if (keyStates->released[control][KEY_LEFT]) {
                state->pointer = (state->pointer - 1 + state->rem) % state->rem;
            }
        } else {
            // AI always selects to field first
            state->plays_first = (state->chooser == 0) ? 1 : 0;
            gameSetup->plays_first = state->plays_first;
            return MENU_STAGE_GO_TO_GAME;
        }
    }
    return MENU_STAGE_HUTUNKEITTO;
}

// The opening toss in 3D: the bat, the referee's striped hand and both captains' hands.
static void draw_hutunkeitto_toss_3d(
    const HutunkeittoState* state, const MatchTeams* teams, const RenderState* rs, ResourceManager* rm
)
{
    render_clear_depth();
    begin_3d_render(rs);
    render_set_3d_camera((Vector3D){0.0f, 2.3f, 0.0f}, (Vector3D){0.0f, 0.0f, 0.0f}, (Vector3D){0.0f, 0.0f, -1.0f});
    render_set_3d_light((Vector3D){LIGHT_SOURCE_POSITION_X, LIGHT_SOURCE_POSITION_Y, LIGHT_SOURCE_POSITION_Z});

    RenderMesh bat_model = resource_manager_get_model(rm, "data/models/hutunkeitto_bat.obj");
    RenderMesh hand_model = resource_manager_get_model(rm, "data/models/hutunkeitto_hand.obj");

    const int team1_idx = teams->team_ids[0];
    const int team2_idx = teams->team_ids[1];
    int tex1_slot = (team1_idx >= 0) ? (team1_idx % 8) + 1 : 1;
    int tex2_slot = (team2_idx >= 0) ? (team2_idx % 8) + 1 : 2;
    char team1_texture_path[64];
    snprintf(team1_texture_path, sizeof(team1_texture_path), "data/textures/team%d.png", tex1_slot);
    char team2_texture_path[64];
    snprintf(team2_texture_path, sizeof(team2_texture_path), "data/textures/team%d.png", tex2_slot);

    RenderTexture team1_tex = resource_manager_get_texture(rm, team1_texture_path);
    RenderTexture team2_tex = resource_manager_get_texture(rm, team2_texture_path);
    // The referee wears stripes no club kit has, so the third hand never reads as either team's.
    RenderTexture ref_tex = resource_manager_get_texture(rm, "data/textures/referee.png");

    const Mat4 rx_neg = mat4_rotate_x(-90.0f);
    const Mat4 rz_pos = mat4_rotate_z(90.0f);
    const Mat4 rz_neg = mat4_rotate_z(-90.0f);
    const Mat4 hand_offset = mat4_translate(0.0f, 0.0f, -0.35f);

    // Bat
    Mat4 bat_mat = mat4_mul(
        mat4_mul(mat4_translate(state->bat_position, state->hands_z, state->bat_height), mat4_scale(0.6f, 0.5f, 0.45f)),
        rx_neg
    );
    render_draw_mesh(bat_model, team1_tex, bat_mat, RENDER_SHADING_LIT);

    // Right hand (team 2)
    Mat4 right_mat = mat4_mul(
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
    );
    render_draw_mesh(hand_model, team2_tex, right_mat, RENDER_SHADING_LIT);

    // Left hand (team 1)
    Mat4 left_mat = mat4_mul(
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
    );
    render_draw_mesh(hand_model, team1_tex, left_mat, RENDER_SHADING_LIT);

    // Referee hand
    Mat4 ref_mat = mat4_mul(
        mat4_mul(
            mat4_mul(mat4_translate(0.0f, 1.0f, state->referee_hand_height), mat4_scale(0.5f, 0.5f, 0.5f)), rz_pos
        ),
        rx_neg
    );
    render_draw_mesh(hand_model, ref_tex, ref_mat, RENDER_SHADING_LIT);
}

void draw_hutunkeitto_menu(
    const HutunkeittoState* state, const MatchTeams* teams, TeamControlMode team1_control,
    TeamControlMode team2_control, const PointerState* pointer, const RenderState* rs, ResourceManager* rm
)
{
    begin_2d_render(rs);
    draw_menu_layout_2d(rm);

    if (state->toss_held) {
        draw_hutunkeitto_toss_3d(state, teams, rs, rm);
    }

    // 2D UI
    begin_2d_render(rs);

    const float center_x = VIRTUAL_WIDTH / 2.0f;
    const float team_y = VIRTUAL_HEIGHT * 0.16f;
    const float team1_x = VIRTUAL_WIDTH * 0.25f;
    const float team2_x = VIRTUAL_WIDTH * 0.75f;
    const float team_size = 38.0f;
    const KeyBindings* bindings = key_config_get_active();
    const InputProfile* profile = input_profile_get_active();
    const Language lang = i18n_get_language();
    const int human1 = !team_is_ai(team1_control);
    const int human2 = !team_is_ai(team2_control);
    const int is_touch = (profile->pad_device[0] == INPUT_DEVICE_TOUCH);

    // Each side's name stands over its own arm (team 1 grips from the left, team 2 from the right) from
    // the toss to the choice, so it is always clear whose hand is whose.
    char team1_label[96];
    char team2_label[96];
    format_team_label(teams, 0, lang, team1_label, sizeof(team1_label));
    format_team_label(teams, 1, lang, team2_label, sizeof(team2_label));

    if (state->phase != HUTUNKEITTO_CHOICE) {
        draw_text_2d_fit(team1_label, team1_x, team_y, VIRTUAL_WIDTH * 0.36f, team_size, TEXT_ALIGN_CENTER);
        draw_text_2d_fit(team2_label, team2_x, team_y, VIRTUAL_WIDTH * 0.36f, team_size, TEXT_ALIGN_CENTER);
    }

    // A meadow-lime strip under the key hints, the same height in every phase so it never pops in or out
    // and black hint text never meets the black bat barrel. Two stacked hints need a taller strip.
    if (human1 || human2) {
        const float strip_y = (human1 && human2) ? (VIRTUAL_HEIGHT * 0.865f) : (VIRTUAL_HEIGHT * 0.905f);
        draw_texture_2d(
            resource_manager_get_texture(rm, "data/textures/empty_background.png"), 0.0f, strip_y, VIRTUAL_WIDTH,
            (VIRTUAL_HEIGHT + 400.0f) - strip_y
        );
    }

    if (state->phase == HUTUNKEITTO_GRIP) {
        if (human1 && !state->left_ready) {
            ui_draw_button(hutunkeitto_grip_minus_rect(0), "-", 44.0f, UI_BTN_NORMAL, 0, 1, pointer);
            ui_draw_button(
                hutunkeitto_grip_ready_rect(0), i18n_get(STR_UI_READY), 36.0f, UI_BTN_PRIMARY, 0, 1, pointer
            );
            ui_draw_button(hutunkeitto_grip_plus_rect(0), "+", 44.0f, UI_BTN_NORMAL, 0, 1, pointer);
        }
        if (human2 && !state->right_ready) {
            ui_draw_button(hutunkeitto_grip_minus_rect(1), "-", 44.0f, UI_BTN_NORMAL, 0, 1, pointer);
            ui_draw_button(
                hutunkeitto_grip_ready_rect(1), i18n_get(STR_UI_READY), 36.0f, UI_BTN_PRIMARY, 0, 1, pointer
            );
            ui_draw_button(hutunkeitto_grip_plus_rect(1), "+", 44.0f, UI_BTN_NORMAL, 0, 1, pointer);
        }

        char hint[256];
        if (is_touch) {
            draw_text_2d_fit(
                i18n_get(STR_UI_TOUCH_GRIP_HINT), center_x, VIRTUAL_HEIGHT * 0.925f, VIRTUAL_WIDTH - 120.0f, 28.0f,
                TEXT_ALIGN_CENTER
            );
        } else if (human1 && human2) {
            const int pads[2] = {
                (team1_control == CONTROL_PLAYER_2) ? 1 : 0, (team2_control == CONTROL_PLAYER_2) ? 1 : 0
            };
            const int ready[2] = {state->left_ready, state->right_ready};
            const float hint_y[2] = {VIRTUAL_HEIGHT * 0.885f, VIRTUAL_HEIGHT * 0.935f};
            for (int side = 0; side < 2; side++) {
                char sub[192];
                snprintf(
                    sub, sizeof(sub), i18n_get(STR_HUTUNKEITTO_GRIP_HINT_FMT),
                    input_profile_control_label(profile, bindings, pads[side], INPUT_CONTROL_UP, lang),
                    input_profile_control_label(profile, bindings, pads[side], INPUT_CONTROL_DOWN, lang),
                    input_profile_control_label(profile, bindings, pads[side], INPUT_CONTROL_ACTION, lang)
                );
                snprintf(hint, sizeof(hint), "%s:  %s", i18n_get(pads[side] == 0 ? STR_PAD_1 : STR_PAD_2), sub);
                draw_text_2d_fit_alpha(
                    hint, center_x, hint_y[side], VIRTUAL_WIDTH - 120.0f, 24.0f, TEXT_ALIGN_CENTER,
                    ready[side] ? 0.35f : 1.0f
                );
            }
        } else if (human1 || human2) {
            const TeamControlMode ctrl = human1 ? team1_control : team2_control;
            const int pad_idx = (ctrl == CONTROL_PLAYER_2) ? 1 : 0;
            snprintf(
                hint, sizeof(hint), i18n_get(STR_HUTUNKEITTO_GRIP_HINT_FMT),
                input_profile_control_label(profile, bindings, pad_idx, INPUT_CONTROL_UP, lang),
                input_profile_control_label(profile, bindings, pad_idx, INPUT_CONTROL_DOWN, lang),
                input_profile_control_label(profile, bindings, pad_idx, INPUT_CONTROL_ACTION, lang)
            );
            draw_text_2d_fit(hint, center_x, VIRTUAL_HEIGHT * 0.925f, VIRTUAL_WIDTH - 120.0f, 28.0f, TEXT_ALIGN_CENTER);
        }
    } else if (state->phase == HUTUNKEITTO_CHOICE) {
        const float title_y = VIRTUAL_HEIGHT * 0.16f;
        const float title_size = 50.0f;

        draw_text_2d_fit(
            i18n_get(STR_HUTUNKEITTO_WHO_BATS_FIRST), center_x, title_y, VIRTUAL_WIDTH - 120.0f, title_size,
            TEXT_ALIGN_CENTER
        );
        if (!state->toss_held) {
            // Before a super inning nobody grips the bat: say whose choice it is and why (§11).
            char chooser_line[160];
            snprintf(
                chooser_line, sizeof(chooser_line), i18n_get(STR_HUTUNKEITTO_WINNER_CHOOSES_FMT),
                state->chooser == 0 ? team1_label : team2_label
            );
            draw_text_2d_fit(
                chooser_line, center_x, VIRTUAL_HEIGHT * 0.48f, VIRTUAL_WIDTH - 120.0f, 32.0f, TEXT_ALIGN_CENTER
            );
        }

        ui_draw_button(
            hutunkeitto_choice_card_rect(0), team1_label, 40.0f, (state->pointer == 0) ? UI_BTN_PRIMARY : UI_BTN_NORMAL,
            state->pointer == 0, 1, pointer
        );
        ui_draw_button(
            hutunkeitto_choice_card_rect(1), team2_label, 40.0f, (state->pointer == 1) ? UI_BTN_PRIMARY : UI_BTN_NORMAL,
            state->pointer == 1, 1, pointer
        );

        TeamControlMode control = (state->chooser == 0) ? team1_control : team2_control;
        if (!team_is_ai(control)) {
            if (is_touch) {
                draw_text_2d_fit(
                    i18n_get(STR_UI_TOUCH_CHOOSE_HINT), center_x, VIRTUAL_HEIGHT * 0.925f, VIRTUAL_WIDTH - 120.0f,
                    28.0f, TEXT_ALIGN_CENTER
                );
            } else {
                const int pad_idx = (control == CONTROL_PLAYER_2) ? 1 : 0;
                char hint[192];
                snprintf(
                    hint, sizeof(hint), i18n_get(STR_HUTUNKEITTO_CHOOSE_HINT_FMT),
                    input_profile_control_label(profile, bindings, pad_idx, INPUT_CONTROL_LEFT, lang),
                    input_profile_control_label(profile, bindings, pad_idx, INPUT_CONTROL_RIGHT, lang),
                    input_profile_control_label(profile, bindings, pad_idx, INPUT_CONTROL_ACTION, lang)
                );
                draw_text_2d_fit(
                    hint, center_x, VIRTUAL_HEIGHT * 0.925f, VIRTUAL_WIDTH - 120.0f, 28.0f, TEXT_ALIGN_CENTER
                );
            }
        }
    }
}
