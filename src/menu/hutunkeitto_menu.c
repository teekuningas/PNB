#include "hutunkeitto_menu.h"
#include <stdio.h>
#include "render.h"
#include "display.h"
#include "i18n.h"
#include "key_config.h"
#include "key_states.h"
#include "menu_types.h"
#include "menu_helpers.h"
#include "rng.h"
#include "player_utils.h"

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

void init_hutunkeitto_state(HutunkeittoState* state)
{
    state->bat_timer = 0;
    state->bat_timer_limit = 0;
    state->bat_timer_count = 0;
    state->state = 0;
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
    state->pointer = 0;
    state->rem = 2;
}

MenuStage update_hutunkeitto_menu(
    HutunkeittoState* state, const KeyStates* keyStates, int team1_control, int team2_control, GameSetup* gameSetup,
    unsigned int* rng_seed
)
{
    if (state->state == 0) {
        state->bat_timer_limit = 30 + seeded_rand(rng_seed, 15);
        state->bat_timer = 0;
        state->state = 1;
    } else if (state->state == 1) {
        state->bat_timer += 1;
        state->bat_height = BAT_DEFAULT_HEIGHT + (float)state->bat_timer * BAT_DROP_MOVING_SPEED;
        if (state->bat_timer > state->bat_timer_limit) {
            state->state = 2;
            state->bat_timer_count = state->bat_timer;
            state->bat_timer = 0;
        }
    } else if (state->state == 2) {
        state->right_hand_position = 0.0f;
        state->right_hand_height = RIGHT_HAND_DEFAULT_HEIGHT;
        state->left_hand_position = 0.0f;
        state->left_hand_height = LEFT_HAND_DEFAULT_HEIGHT;
        state->state = 3;

    } else if (state->state == 3) {
        if (!team_is_ai(team1_control)) {
            if (!state->left_ready) {
                if (keyStates->down[team1_control][KEY_UP]) {
                    if (state->left_scale_count < SCALE_LIMIT) {
                        state->left_scale_count += 1;
                    }
                } else if (keyStates->down[team1_control][KEY_DOWN]) {
                    if (state->left_scale_count > -SCALE_LIMIT) {
                        state->left_scale_count -= 1;
                    }
                }
                if (keyStates->released[team1_control][KEY_2]) {
                    state->left_ready = 1;
                }
            }
        } else {
            state->left_ready = 1;
        }
        if (!team_is_ai(team2_control)) {
            if (!state->right_ready) {
                if (keyStates->down[team2_control][KEY_UP]) {
                    if (state->right_scale_count < SCALE_LIMIT) {
                        state->right_scale_count += 1;
                        state->left_hand_height =
                            LEFT_HAND_DEFAULT_HEIGHT - (float)state->right_scale_count * POSITION_SCALE_ADDITION;
                    }
                } else if (keyStates->down[team2_control][KEY_DOWN]) {
                    if (state->right_scale_count > -SCALE_LIMIT) {
                        state->right_scale_count -= 1;
                        state->left_hand_height =
                            LEFT_HAND_DEFAULT_HEIGHT - (float)state->right_scale_count * POSITION_SCALE_ADDITION;
                    }
                }
                if (keyStates->released[team2_control][KEY_2]) {
                    state->right_ready = 1;
                }
            }
        } else {
            state->right_ready = 1;
        }
        if (state->left_ready == 1 && state->right_ready == 1) {
            state->state = 4;
        }
    } else if (state->state == 4) {
        float turn_height = (HAND_WIDTH * (1.0f + SCALE_FACTOR * (float)state->left_scale_count) +
                             HAND_WIDTH * (1.0f + SCALE_FACTOR * (float)state->right_scale_count)) /
                            2.0f;
        state->bat_timer += 1;
        state->bat_height = BAT_DEFAULT_HEIGHT + (float)state->bat_timer_count * BAT_DROP_MOVING_SPEED +
                            (float)state->bat_timer * BAT_MOVING_SPEED;
        if (state->turn_count % 2 == 0) {
            if (state->right_hand_height < RIGHT_HAND_DEFAULT_HEIGHT - turn_height) {
                if (state->bat_height - BAT_HEIGHT_CONSTANT > RIGHT_HAND_DEFAULT_HEIGHT - turn_height) {
                    state->state = 5;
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
                    state->state = 5;
                    state->bat_timer = 0;
                } else {
                    state->turn_count += 1;
                }
            } else {
                state->left_hand_height -= BAT_MOVING_SPEED;
                state->right_hand_height += BAT_MOVING_SPEED;
            }
        }
    } else if (state->state == 5) {
        if (state->bat_timer < 50) {
            state->bat_timer += 1;
        } else {
            state->state = 6;
        }
        if (state->turn_count % 2 == 0) {
            state->bat_position = -(float)state->bat_timer * MOVING_AWAY_SPEED;
            state->left_hand_position = -(float)state->bat_timer * MOVING_AWAY_SPEED;
        } else if (state->turn_count % 2 == 1) {
            state->bat_position = (float)state->bat_timer * MOVING_AWAY_SPEED;
            state->right_hand_position = (float)state->bat_timer * MOVING_AWAY_SPEED;
        }
        state->hands_z = 1.0f - (float)state->bat_timer * MOVING_AWAY_SPEED / 2.0f;
    } else if (state->state == 6) {
        int control = (state->turn_count % 2 == 0) ? team1_control : team2_control;
        if (!team_is_ai(control)) {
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
            state->plays_first = (state->turn_count % 2 == 0) ? 1 : 0;
            gameSetup->plays_first = state->plays_first;
            return MENU_STAGE_GO_TO_GAME;
        }
    }
    return MENU_STAGE_HUTUNKEITTO;
}

void draw_hutunkeitto_menu(
    const HutunkeittoState* state, const RenderState* rs, ResourceManager* rm, const TeamData* team_data, int team1_idx,
    int team2_idx, TeamControlMode team1_control, TeamControlMode team2_control
)
{
    begin_2d_render(rs);
    draw_menu_layout_2d(rm);

    render_clear_depth();
    begin_3d_render(rs);
    render_set_3d_camera((Vector3D){0.0f, 2.3f, 0.0f}, (Vector3D){0.0f, 0.0f, 0.0f}, (Vector3D){0.0f, 0.0f, -1.0f});
    render_set_3d_light((Vector3D){LIGHT_SOURCE_POSITION_X, LIGHT_SOURCE_POSITION_Y, LIGHT_SOURCE_POSITION_Z});

    RenderMesh bat_model = resource_manager_get_model(rm, "data/models/hutunkeitto_bat.obj");
    RenderMesh hand_model = resource_manager_get_model(rm, "data/models/hutunkeitto_hand.obj");

    int tex1_slot = (team1_idx >= 0) ? (team1_idx % 8) + 1 : 1;
    int tex2_slot = (team2_idx >= 0) ? (team2_idx % 8) + 1 : 2;
    char team1_texture_path[64];
    snprintf(team1_texture_path, sizeof(team1_texture_path), "data/textures/team%d.png", tex1_slot);
    char team2_texture_path[64];
    snprintf(team2_texture_path, sizeof(team2_texture_path), "data/textures/team%d.png", tex2_slot);

    RenderTexture team1_tex = resource_manager_get_texture(rm, team1_texture_path);
    RenderTexture team2_tex = resource_manager_get_texture(rm, team2_texture_path);
    RenderTexture ref_tex = resource_manager_get_texture(rm, "data/textures/team2.png");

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

    // 2D UI
    begin_2d_render(rs);

    const float center_x = VIRTUAL_WIDTH / 2.0f;
    const KeyBindings* bindings = key_config_get_active();
    const Language lang = i18n_get_language();

    if (state->state == 3) {
        int human1 = !team_is_ai(team1_control);
        int human2 = !team_is_ai(team2_control);
        char hint[256];
        if (human1 || human2) {
            // Match the lime menu backdrop behind the bottom hint strip so black text never
            // collides with the lower end of the black 3D bat barrel.
            const float strip_y = (human1 && human2) ? (VIRTUAL_HEIGHT * 0.865f) : (VIRTUAL_HEIGHT * 0.905f);
            draw_texture_2d(
                resource_manager_get_texture(rm, "data/textures/empty_background.png"), 0.0f, strip_y, VIRTUAL_WIDTH,
                VIRTUAL_HEIGHT - strip_y
            );
        }
        if (human1 && human2) {
            int pad1 = (team1_control == CONTROL_PLAYER_2) ? 1 : 0;
            int pad2 = (team2_control == CONTROL_PLAYER_2) ? 1 : 0;
            char sub[192];
            snprintf(
                sub, sizeof(sub), i18n_get(STR_HUTUNKEITTO_GRIP_HINT_FMT),
                key_config_key_label(bindings->pads[pad1].up, lang),
                key_config_key_label(bindings->pads[pad1].down, lang),
                key_config_key_label(bindings->pads[pad1].action, lang)
            );
            snprintf(hint, sizeof(hint), "%s:  %s", i18n_get(pad1 == 0 ? STR_PAD_1 : STR_PAD_2), sub);
            draw_text_2d_fit_alpha(
                hint, center_x, VIRTUAL_HEIGHT * 0.885f, VIRTUAL_WIDTH - 120.0f, 24.0f, TEXT_ALIGN_CENTER,
                state->left_ready ? 0.35f : 1.0f
            );

            snprintf(
                sub, sizeof(sub), i18n_get(STR_HUTUNKEITTO_GRIP_HINT_FMT),
                key_config_key_label(bindings->pads[pad2].up, lang),
                key_config_key_label(bindings->pads[pad2].down, lang),
                key_config_key_label(bindings->pads[pad2].action, lang)
            );
            snprintf(hint, sizeof(hint), "%s:  %s", i18n_get(pad2 == 0 ? STR_PAD_1 : STR_PAD_2), sub);
            draw_text_2d_fit_alpha(
                hint, center_x, VIRTUAL_HEIGHT * 0.935f, VIRTUAL_WIDTH - 120.0f, 24.0f, TEXT_ALIGN_CENTER,
                state->right_ready ? 0.35f : 1.0f
            );
        } else if (human1 || human2) {
            int ctrl = human1 ? team1_control : team2_control;
            int pad_idx = (ctrl == CONTROL_PLAYER_2) ? 1 : 0;
            snprintf(
                hint, sizeof(hint), i18n_get(STR_HUTUNKEITTO_GRIP_HINT_FMT),
                key_config_key_label(bindings->pads[pad_idx].up, lang),
                key_config_key_label(bindings->pads[pad_idx].down, lang),
                key_config_key_label(bindings->pads[pad_idx].action, lang)
            );
            draw_text_2d_fit(hint, center_x, VIRTUAL_HEIGHT * 0.93f, VIRTUAL_WIDTH - 120.0f, 24.0f, TEXT_ALIGN_CENTER);
        }
    } else if (state->state == 6) {
        const float title_y = VIRTUAL_HEIGHT * 0.18f;
        const float team_y = VIRTUAL_HEIGHT * 0.30f;
        const float team1_x = VIRTUAL_WIDTH * 0.25f;
        const float team2_x = VIRTUAL_WIDTH * 0.75f;
        const float title_size = 48.0f;
        const float team_size = 38.0f;
        const float arrow_size = 56.0f;

        const char* team1_label = team_data ? team_data[team1_idx].name : i18n_get(STR_TEAM_1);
        const char* team2_label = team_data ? team_data[team2_idx].name : i18n_get(STR_TEAM_2);

        draw_text_2d_fit(
            i18n_get(STR_HUTUNKEITTO_WHO_BATS_FIRST), center_x, title_y, VIRTUAL_WIDTH - 120.0f, title_size,
            TEXT_ALIGN_CENTER
        );
        draw_text_2d_fit(team1_label, team1_x, team_y, VIRTUAL_WIDTH * 0.36f, team_size, TEXT_ALIGN_CENTER);
        draw_text_2d_fit(team2_label, team2_x, team_y, VIRTUAL_WIDTH * 0.36f, team_size, TEXT_ALIGN_CENTER);

        float arrow_x = (state->pointer == 0) ? menu_arrow_x_for_centered(team1_x, team1_label, team_size, 24.0f)
                                              : menu_arrow_x_for_centered(team2_x, team2_label, team_size, 24.0f);
        float arrow_y = team_y - (arrow_size - team_size) * 0.5f;
        draw_menu_arrow_2d(rm, arrow_x, arrow_y, arrow_size);

        int control = (state->turn_count % 2 == 0) ? team1_control : team2_control;
        if (!team_is_ai(control)) {
            int pad_idx = (control == CONTROL_PLAYER_2) ? 1 : 0;
            char hint[192];
            snprintf(
                hint, sizeof(hint), i18n_get(STR_HUTUNKEITTO_CHOOSE_HINT_FMT),
                key_config_key_label(bindings->pads[pad_idx].left, lang),
                key_config_key_label(bindings->pads[pad_idx].right, lang),
                key_config_key_label(bindings->pads[pad_idx].action, lang)
            );
            draw_text_2d_fit(hint, center_x, VIRTUAL_HEIGHT * 0.93f, VIRTUAL_WIDTH - 120.0f, 24.0f, TEXT_ALIGN_CENTER);
        }
    }
}
