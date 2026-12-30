/*
    game divides into two sections, menus and the game. this is the game screen. only main.c is higher but lots of
   initialization code is still hidden to main.c. almost all visible 3d stuff is delegated to game_frame and
   stadium, while here we draw the sky dome, stadium, players, ball, and broadcast HUD.
*/

#include <stdio.h>
#include "field.h"
#include "field_layout.h"
#include "key_states.h"
#include "tick_outputs.h"
#include "world.h"
#include "session.h"
#include "stadium.h"
#include "ball.h"
#include "game_frame.h"
#include "render.h"
#include "i18n.h"
#include "input.h"
#include "player_renderer.h"
#include "action_invocations.h"
#include "rules_pure/player_utils.h"
#include "rules_pure/rules_situation.h"
#include "pointer.h"
#include "ui_layout.h"
#include "game_screen.h"
#include "referee.h"
#include "game_record.h"
#include "engine_tick.h"
#include "match_labels.h"
#include "period_summary_menu.h"

#define BALL_MARKS_MAX_VERTICES 1024

static void init_match_scene(MatchSceneState* view, const MatchSession* match);
static void load_game_screen_settings(StateInfo* stateInfo, HudState* hud, MatchSceneState* view);

static const Vector3D CAMERA_UP = {0.0f, 1.0f, 0.0f};

int init_game_screen(
    StateInfo* stateInfo, HudState* hud, MatchSceneState* view, Stadium* stadium, const BodyData* bodies,
    ResourceManager* rm
)
{
    int result;

    resource_manager_load_all_game_assets(rm);

    hud_init(hud);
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
    init_player_renderer(bodies);

    init_match_scene(view, stateInfo->match);
    return 0;
}

// The pause card: Resume and Main menu. Back (Action 2 or the pause key) resumes, like choosing Resume.
PauseAction update_pause_menu(int* focus, const KeyStates* keyStates, const PointerState* mouse, const UiFrame* ui)
{
    if (!focus || !keyStates) return PAUSE_ACTION_NONE;
    const UiNav nav = ui_nav_from_any(keyStates);
    if (nav.back) return PAUSE_ACTION_RESUME;
    // With no frame there is nothing to point at, and the two stand one above the other all the same.
    const UiFrame nowhere = {.safe = {0.0f, 0.0f, 800.0f, 600.0f}};
    if (ui == NULL) ui = &nowhere;
    const UiFocusItem items[2] = {{hud_pause_item(ui, 0), 1}, {hud_pause_item(ui, 1), 1}};
    const int chosen = ui_focus_chosen(items, 2, mouse, &nav, focus);
    if (chosen >= 0) return (chosen == 0) ? PAUSE_ACTION_RESUME : PAUSE_ACTION_MAIN_MENU;
    *focus = ui_focus_neighbor(items, 2, *focus, ui_nav_dir(&nav));
    return PAUSE_ACTION_NONE;
}

static bool period_break_in_view(const MatchSession* match, const MatchSceneState* view)
{
    return match->return_play.kind == RETURN_BREAK_EXIT && view->director.reel == &CAMERA_REEL_INTO_THE_DUGOUTS;
}

// The picture's own buttons for a mouse: Skip on a walk, and an open choice's two. A deck carries the same choices
// under the thumbs, and then the picture has none.
static void handle_hud_pointer(StateInfo* stateInfo, const HudSpace* space, PointerState* pointer)
{
    if (!space || !pointer || !pointer->clicked) return;
    const HudLayout at = hud_layout(space);
    const Scoreboard* sb = &stateInfo->rules->scoreboard;
    const MatchSession* match = stateInfo->match;

    TeamControlMode control;
    int key = -1;
    if (match->return_play.kind != RETURN_NONE) {
        if (hud_deck_carries_skip(space)) return;
        control = hud_skip_control(sb);
        if (ui_button_interact(at.skip, pointer, 1).clicked) key = KEY_2;
    } else {
        if (hud_deck_carries_choice(space)) return;
        control = sb->teams[get_batting_team_index(sb)].control;
        if (match->offers.free_walk != 1 && match->offers.batter_seat != 1) return;
        if (ui_button_interact(hud_choice_button(space, &at, 0), pointer, 1).clicked) key = KEY_2;
        if (ui_button_interact(hud_choice_button(space, &at, 1), pointer, 1).clicked) key = KEY_1;
    }
    if (key < 0 || team_is_ai(control)) return;
    // A click on the picture's button is a whole tap of its key.
    stateInfo->key_states->pressed[control][key] = 1;
    stateInfo->key_states->released[control][key] = 1;
    pointer_clear_edges(pointer);
}

// One tick of the celebration. It begins on the tick the match is decided, when the referee's own prediction names the
// winner, and once begun it only goes on.
static void
celebrate_win(Celebration* celebration, const MatchSession* match, const GameRulesState* rules, GameEventType announced)
{
    if (celebration->ticks == 0) {
        if (match->return_play.kind != RETURN_MATCH_END && announced != EVENT_MATCH_ENDING) return;
        int winner = -1;
        if (referee_predict_period_transition(&rules->scoreboard, &rules->record, &winner) !=
                PERIOD_TRANSITION_GAME_OVER ||
            winner < 0) {
            return;
        }
        celebration->team = winner;
    }
    celebration->ticks++;
}

// The crowd's lean while a win is celebrated: +1 for the home side, -1 for the away side, 0 before one is.
static float celebrated_winner_bias(Celebration celebration)
{
    if (celebration.ticks == 0) return 0.0f;
    return (celebration.team == 0) ? 1.0f : -1.0f;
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
    if (referee_predict_period_transition(&stateInfo->rules->scoreboard, &stateInfo->rules->record, &winner) !=
        PERIOD_TRANSITION_GAME_OVER) {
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
    StateInfo* stateInfo, HudState* hud, MatchSceneState* view, const BodyData* bodies, MenuInfo* menuInfo,
    const HudSpace* space, PointerState* pointer
)
{
    // if we just changed here, load basic settings.
    if (stateInfo->change_screen == 1) {
        stateInfo->change_screen = 0;
        stateInfo->updated = 1;
        load_game_screen_settings(stateInfo, hud, view);
    }

    if (stateInfo->paused == 0) {
        if (any_human_released(stateInfo->key_states, KEY_HOME)) {
            stateInfo->paused = 1;
            stateInfo->client_input->fielding_press = FIELDING_PRESS_UNCLAIMED;
            hud->pause_focus = 0;
            // A pause stops the crowd's applause, so the round it was clapping ends with it: never clapped unheard.
            view->crowd_mood.applause = (CrowdApplause){0};
            clear_released_keys(stateInfo->key_states);
            pointer_clear_edges(pointer);
            return;
        }
        handle_hud_pointer(stateInfo, space, pointer);
    } else {
        PauseAction action =
            update_pause_menu(&hud->pause_focus, stateInfo->key_states, pointer, space != NULL ? &space->frame : NULL);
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
        const GameEventType announced = stateInfo->announcement;
        const int bat_team = get_batting_team_index(&stateInfo->rules->scoreboard);
        celebrate_win(&view->celebration, stateInfo->match, stateInfo->rules, announced);
        const CrowdMoodInput mood_in = {
            .facts = &stateInfo->tick_facts,
            .announcement = announced,
            .batting_team_slot = bat_team,
            .pitch_hush = is_pitch_hush_active(stateInfo->match) ? 1 : 0,
            .winner_bias = celebrated_winner_bias(view->celebration),
            .celebration_ticks = view->celebration.ticks,
        };
        crowd_mood_after_tick(&view->crowd_mood, &mood_in);
        camera_view_after_tick(&view->camera, camera_subject(stateInfo->match), &stateInfo->tick_facts);
        if (stateInfo->screen != SCREEN_GAME) {
            camera_director_after_phase(&view->director, stateInfo->match);
        } else {
            camera_director_after_tick(&view->director, stateInfo->match, &stateInfo->tick_facts);
        }
        ball_view_after_tick(&view->ball_view, &stateInfo->match->ball, &stateInfo->tick_facts);
        player_view_after_tick(&view->players, &stateInfo->tick_facts);
        body_view_after_tick(
            &view->body_view, bodies, &view->players, stateInfo->match, stateInfo->tick_facts.world_reset,
            view->celebration
        );
        if (view->trophy_ticks >= 0) {
            view->trophy_ticks++;
        } else if (trophy_may_appear(stateInfo)) {
            view->trophy_ticks = 0;
        }
        view->sky_ticks++;
        hud_after_tick(hud, &stateInfo->tick_facts.verdicts, &stateInfo->announcement);
        hud_ingest_refusals(
            hud, &stateInfo->tick_refusals, stateInfo->client_input->pitch_denied_rule, &stateInfo->rules->scoreboard
        );
        if (stateInfo->client_input->fielding_press == FIELDING_PRESS_THROW_CHORD ||
            stateInfo->match->catching_action.kind == CATCHING_ACTION_THROWING ||
            !fielding_primary_pitches(stateInfo->match, &stateInfo->rules->referee)) {
            hud_cancel_pitch_hint(hud);
        }
        hud_sample_meters(hud, stateInfo->client_input);
    }
}

void update_closed_phase_scene(MatchSceneState* view, const BodyData* bodies, const MatchSession* match)
{
    if (view->celebration.ticks > 0) view->celebration.ticks++;
    const CrowdMoodInput mood_in = {
        .winner_bias = celebrated_winner_bias(view->celebration),
        .celebration_ticks = view->celebration.ticks,
    };
    crowd_mood_after_tick(&view->crowd_mood, &mood_in);
    camera_director_after_phase(&view->director, match);
    ball_view_after_tick(&view->ball_view, NULL, NULL);
    body_view_hold(&view->body_view, bodies, view->celebration.ticks);
    view->sky_ticks++;
}

void draw_match_scene(
    const SceneView* scene, const MatchSceneState* view, Stadium* stadium, double alpha, const ScreenGeometry* screen
)
{
    begin_3d_render(screen);
    const CameraPose pose = view->presented_camera;
    const SceneLight light = scene_light_summer_evening();
    const float sky_time = (float)((double)view->sky_ticks + alpha) * ((float)UPDATE_INTERVAL / 1000.0f);
    render_set_3d_camera(pose.eye, pose.target, CAMERA_UP);
    render_set_scene_light(&light);
    render_draw_sky_dome(sky_time);

    // The board shows the phase being played; behind a phase's card, the phase that ended, still lit.
    const Scoreboard* scoreboard = &scene->rules->scoreboard;
    int board_runs[2] = {
        game_record_current_runs(&scene->rules->record, scoreboard, 0),
        game_record_current_runs(&scene->rules->record, scoreboard, 1),
    };
    if (scene->ended != NULL) {
        const MatchPhaseKind last =
            match_phase_last_played(scene->ended->final_period, scene->ended->standalone_contest);
        board_runs[0] = game_record_completed_runs(&scene->ended->record, last, 0);
        board_runs[1] = game_record_completed_runs(&scene->ended->record, last, 1);
    } else if (return_closes_phase(scene->match->return_play.kind) && scene->rules->record.phase_count > 0) {
        const RecordPhase* last = &scene->rules->record.phases[scene->rules->record.phase_count - 1];
        for (int side = 0; side < 2; side++) {
            board_runs[side] = game_record_phase_runs(last, side);
        }
    }
    const StadiumDrawParams stadium_params = {
        .scoreboard = stadium_scoreboard_for_matchup(
            scene->teams, scene->num_teams, scene->rules->scoreboard.teams[0].value - 1,
            scene->rules->scoreboard.teams[1].value - 1, board_runs[0], board_runs[1], scene->language
        ),
        .mood = view->crowd_mood,
    };
    stadium_draw(stadium, &stadium_params);
    if (view->trophy_ticks >= 0) {
        const float shown = (float)((double)view->trophy_ticks + alpha) * ((float)UPDATE_INTERVAL / 1000.0f);
        stadium_draw_trophy(stadium, scene->field->pitch_plate.x, scene->field->pitch_plate.z, shown);
    }

    // The sideline pelituomari watches what the ball-following camera watches: its focus is already a calm spring on
    // the ball, so he turns smoothly without state of his own, even while the director frames something else.
    draw_game_frame(
        scene->match, scoreboard, scene->teams, scene->num_teams, &view->body_view,
        camera_view_pose_at(&view->camera, alpha).target, alpha, screen_mark_scale(screen)
    );
    draw_ball(&scene->match->ball, alpha);

    // The ball's marks last, over everything they lie on or fly past.
    static RenderEffectVertex marks[BALL_MARKS_MAX_VERTICES];
    const int mark_count =
        ball_view_build_marks(&view->ball_view, alpha, pose.eye, &light, marks, BALL_MARKS_MAX_VERTICES);
    render_draw_effects(marks, mark_count);
}

void draw_game_screen(
    const SceneView* scene, const HudState* hud, const MatchSceneState* view, Stadium* stadium, double alpha,
    const PointerState* pointer, const ScreenGeometry* screen, const HudSpace* space
)
{
    // While paused, freeze interpolation at the latest simulated tick so the field stays rock-solid
    // behind the dimmed pause overlay.
    const double effective_alpha = scene->paused ? 1.0 : alpha;
    draw_match_scene(scene, view, stadium, effective_alpha, screen);

    begin_2d_render(screen);
    if (space->deck != NULL && !scene->paused) {
        touch_deck_draw(space->deck, &space->frame, space->fullscreen_on, space->nudge, scene->language);
    } else if (space->fullscreen_available && !scene->paused) {
        const DeckLayout corner = touch_deck_layout(&space->frame, 1);
        const UiRect fs = corner.control[DECK_FULLSCREEN];
        const int held = space->fullscreen_held || (pointer != NULL && ui_button_interact(fs, pointer, 1).pressed);
        touch_deck_draw_fullscreen_button(fs, held, space->fullscreen_on, space->nudge);
    }
    const PointerState* playing = scene->paused ? NULL : pointer;
    PeriodSummaryState summary;
    if (period_break_in_view(scene->match, view) && period_summary_during_break(&summary, scene->rules)) {
        const bool deck_has_skip = space->deck != NULL && space->deck->offer.shown[DECK_SKIP];
        const bool can_skip =
            !scene->paused && !deck_has_skip && !team_is_ai(hud_skip_control(&scene->rules->scoreboard));
        draw_period_summary_menu(
            &summary, scene->teams, scene->num_teams, can_skip ? STR_HUD_SKIP_RETURN : STR_COUNT, playing,
            &space->frame, scene->language
        );
    } else {
        draw_hud(scene, hud, effective_alpha, space, playing);
    }
    if (scene->paused) {
        render_blur_screen(screen, 1.35f);
        begin_2d_render(screen);
        draw_pause_card(
            &space->frame, hud->pause_focus, scene->season_fixture ? STR_SEASON_TITLE : STR_MAIN_MENU, screen, pointer,
            scene->language
        );
        if (space->fullscreen_available) {
            const UiRect fs = space->deck != NULL ? space->deck->layout.control[DECK_FULLSCREEN]
                                                  : touch_deck_layout(&space->frame, 1).control[DECK_FULLSCREEN];
            const int held = space->fullscreen_held ||
                             (space->deck != NULL && touch_deck_holds(&space->deck->held, DECK_FULLSCREEN)) ||
                             (pointer != NULL && ui_button_interact(fs, pointer, 1).pressed);
            touch_deck_draw_fullscreen_button(fs, held, space->fullscreen_on, space->nudge);
        }
    }
}

static void init_match_scene(MatchSceneState* view, const MatchSession* match)
{
    view->sky_ticks = 0u;
    crowd_mood_init(&view->crowd_mood);
    camera_director_init(&view->director);
    view->ball_view = (BallView){0};
    view->celebration = (Celebration){0};
    view->trophy_ticks = -1;
    camera_view_snap(&view->camera, camera_subject(match));
    view->presented_camera = camera_director_pose_at(&view->director, &view->camera, 0.0);
    player_view_init(&view->players, match);
    body_view_init(&view->body_view, &view->players, match);
}

void game_screen_sync_views(StateInfo* stateInfo, HudState* hud, MatchSceneState* view)
{
    init_client_input(stateInfo->client_input);
    hud_init(hud);
    init_match_scene(view, stateInfo->match);
}

static void load_game_screen_settings(StateInfo* stateInfo, HudState* hud, MatchSceneState* view)
{
    stateInfo->paused = 0;
    stateInfo->state_fault = 0;
    stateInfo->announcement = EVENT_NONE;
    stateInfo->tick_facts = (TickFacts){0};
    stateInfo->tick_refusals = (TickRefusals){0};
    stateInfo->channels = (IntentChannels){0};
    init_client_input(stateInfo->client_input);
    hud_init(hud);
    engine_enter_field(
        stateInfo->match, stateInfo->rules, stateInfo->field_positions, stateInfo->match_rosters, stateInfo->entrance
    );
    stateInfo->entrance = ENTRANCE_DUGOUTS;
    // A new half-inning is a cut: the first frame drawn must not swoop in from wherever the camera was
    init_match_scene(view, stateInfo->match);
    camera_director_enter_match(&view->director, stateInfo->match);
    view->presented_camera = camera_director_pose_at(&view->director, &view->camera, 0.0);
}

int clean_game_screen(Stadium* stadium)
{
    int result;

    stadium_clean(stadium);

    result = clean_game_frame();
    if (result != 0) {
        printf("Could not clean mutable world properly.\n");
        return -1;
    }
    clean_player_renderer();

    return 0;
}