#ifndef ALL_SIMS_H
#define ALL_SIMS_H

// Headless AI-vs-AI simulation tests (the "sim" tier).
int test_ai_vs_ai_half_inning(void);
int test_half_inning_seed_sweep(void);
int test_a_broken_state_fails_the_run(void);
int test_ai_vs_ai_homerun(void);
int test_homerun_contest_seed_sweep(void);
int test_a_period_end_opens_the_menu_its_transition_calls_for(void);
int test_a_closing_walk_skipped_is_the_walk_walked(void);
int test_ai_vs_ai_determinism(void);
int test_different_seeds_produce_different_games(void);
int test_sim_hash_matches_recorded_baseline(void);
int test_ai_offense_breakdown(void);
int test_no_batter_lock_stall(void);

// The tick equation made executable: World(T) = tick(World(T-1), messages).
int test_world_snapshot_retick_is_identical(void);
int test_retick_diverges_when_engine_seed_is_not_restored(void);

// Controller symmetry, law 1 — controllers may not read (or write) frame events.
int test_ai_ignores_frame_events(void);

// Controller memory is the controller's to end: the batting plan lives exactly one pitch.
int test_ai_swing_plan_lives_one_pitch(void);
int test_ai_recalls_third_base_runner_on_vaara(void);

// The tick's announcement is an output: the same game whether or not a screen consumes it.
int test_announcements_do_not_depend_on_the_screen(void);
int test_a_moving_body_is_seen_to_move(void);
int test_the_info_line_holds_its_message_while_paused(void);
int test_a_pause_ends_the_round_the_stands_clap(void);
int test_a_won_match_is_celebrated_to_its_last_tick(void);

// The screen writes nothing into the World, and the World holds no pointers: screened and bare, the same bytes.
int test_the_screen_writes_nothing_into_the_world(void);
int test_the_camera_frames_every_play_without_a_jump(void);

// Whole-match coverage across period boundaries (Period 0 -> Period 1 -> Super Inning -> Contest -> GAME_OVER).
int test_whole_match_crosses_all_period_boundaries(void);

// The Season's other matches score at the rates the game itself plays, at every period length.
int test_the_seasons_other_matches_score_as_the_game_plays(void);

// World-only replay proof: recorded IntentChannels replay into a bare World via engine_tick with zero controllers.
int test_world_only_replay_matches_live_play_byte_for_byte(void);
int test_world_only_replay_diverges_when_an_intent_is_perturbed(void);

#endif /* ALL_SIMS_H */
