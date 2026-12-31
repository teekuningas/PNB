# Include path and object list shared by all builds
include objects.mk

IDIR = $(SRC_IDIR) -I./tests/unit -I./tests/integration -I./tests/sim -I./tests/scripted
CC=gcc
CFLAGS=$(IDIR) -O2 -Wall $(EXTRA_CFLAGS)
# Default AI difficulty for the playable `main` binary until Slice 8 adds in-game selection.
# Tests and headless benchmarks keep AI_LEVEL_HARD so they exercise full tactical AI.
MAIN_AI_LEVEL ?= AI_LEVEL_EASY
SRC_WARNFLAGS = -Wextra -Wmissing-prototypes
# Header-dependency tracking: -MMD emits a .d file next to each .o listing the
# headers it #included; -MP adds phony targets so deleting a header doesn't break
# the build. Kept OUT of CFLAGS on purpose: CFLAGS is reused on compile-and-link
# lines (test, scenario_runner, ...) where -MMD would drop a stray .d in the repo
# root. Only the per-object -c rules below add DEPFLAGS.
DEPFLAGS = -MMD -MP
LFLAGS = -lglfw -lGLEW -lGL -lm -lpthread -ldl
ODIR=obj

# Shared test infrastructure (used by both scenario and contract tests)
_OBJ_TEST_INFRA = tests/integration/fixtures.o tests/integration/scenario_builder.o tests/integration/test_bodies.o tests/integration/test_frames.o

# Scenario test objects (full-game simulations, live in tests/scenario/)
_OBJ_SCENARIOS = tests/scenario/test_runner_scores_from_third.o \
                 tests/scenario/test_batter_forced_out_at_first.o \
                 tests/scenario/test_fly_ball_runner_wounded.o \
                 tests/scenario/test_runner_chain_reaction.o \
                 tests/scenario/test_fly_ball_double_wound.o \
                 tests/scenario/test_fly_ball_double_wound_late_arrival.o \
                 tests/scenario/test_out_of_bounds_reset.o \
                 tests/scenario/test_pitching_strike.o \
                 tests/scenario/test_pitching_ball.o \
                 tests/scenario/test_free_walk.o \
                 tests/scenario/test_run_of_honor.o \
                 tests/scenario/test_run_before_ball_lands.o \
                 tests/scenario/test_run_before_catch.o \
                 tests/scenario/test_fly_ball_out_and_wound.o \
                 tests/scenario/test_fly_ball_early_arrival.o \
                 tests/scenario/test_burnt_player_bats_again.o \
                 tests/scenario/test_last_batter_ends_half_inning.o \
                 tests/scenario/test_batter_retreat_on_koppi.o \
                 tests/scenario/test_contest_foul_handling.o \
                 tests/scenario/test_kotipesakoppi.o \
                 tests/scenario/test_pitch_rights.o \
                 tests/scenario/test_overtaking.o \
                 tests/scenario/test_contest_wrong_pitch.o

# Contract test objects (1-frame pipeline tests, live in tests/integration/contracts/)
_OBJ_CONTRACTS = tests/integration/contracts/test_clear_frame_events.o \
                 tests/integration/contracts/test_camera_view.o \
                 tests/integration/contracts/test_camera_director.o \
                 tests/integration/contracts/test_soundscape.o \
                 tests/integration/contracts/test_player_view.o \
                 tests/integration/contracts/test_player_motion.o \
                 tests/integration/contracts/test_batting_lifetimes.o \
                 tests/integration/contracts/test_player_paths.o \
                 tests/integration/contracts/test_simulate_order.o \
                 tests/integration/contracts/test_reset_clears_declarations.o \
                 tests/integration/contracts/test_referee_reacts_to_catch.o \
                 tests/integration/contracts/test_referee_reacts_to_pitch.o \
                 tests/integration/contracts/test_foul_detection.o \
                 tests/integration/contracts/test_return_play.o \
                 tests/integration/contracts/test_end_of_inning_blocks_runs.o \
                 tests/integration/contracts/test_compound_foul_and_end_of_inning.o \
                 tests/integration/contracts/test_compound_hr_pair_and_uncatchable.o \
                 tests/integration/contracts/test_bat_outcome_promotion.o \
                                  tests/integration/contracts/test_wounded_runner_cannot_score.o \
                 tests/integration/contracts/test_control_stage_ordering.o \
                 tests/integration/contracts/test_pitch_declaration.o tests/integration/contracts/test_swing_declaration.o \
                 tests/integration/contracts/test_throw_declaration.o \
                 tests/integration/contracts/test_catching_gate.o \
                 tests/integration/contracts/test_base_run_gate.o \
                 tests/integration/contracts/test_play_judge.o tests/integration/contracts/test_fielder_movement.o tests/integration/contracts/test_batter_selection.o \
                 tests/integration/contracts/test_pitch_in_progress.o \
                 tests/integration/contracts/test_contest_side_change.o \
                 tests/integration/contracts/test_contest_foul_contracts.o \
                 tests/integration/contracts/test_contest_wrong_pitch_contracts.o \
                 tests/integration/contracts/test_koppi_catch_guard.o \
                 tests/integration/contracts/test_pitch_rights_contract.o \
                 tests/integration/contracts/test_overtaking_contracts.o \
                 tests/integration/contracts/test_period_summary_menu.o \
                 tests/integration/contracts/test_state_validator_invariants.o \
                 tests/integration/contracts/test_menu_screens.o tests/integration/contracts/test_menu_layouts.o \
                 tests/integration/contracts/test_menu_flows.o tests/integration/contracts/test_app_input.o

# Simulation test objects (headless AI-vs-AI, drive the real pipeline, live in tests/sim/)
_OBJ_SIMS = tests/sim/sim_harness.o \
            tests/sim/sim_observers.o \
            tests/sim/test_ai_vs_ai_half_inning.o \
            tests/sim/test_ai_vs_ai_homerun.o \
            tests/sim/test_period_end_menu.o \
            tests/sim/test_determinism.o \
            tests/sim/test_ai_offense_breakdown.o \
            tests/sim/test_no_batter_lock_stall.o \
            tests/sim/test_world_retick.o \
            tests/sim/test_ai_ignores_frame_events.o \
            tests/sim/test_ai_swing_plan_lifecycle.o \
            tests/sim/test_announcements.o tests/sim/test_moving_bodies.o \
            tests/sim/test_screen_writes_nothing.o \
            tests/sim/test_camera_frames_the_play.o \
            tests/sim/test_whole_match.o \
            tests/sim/test_season_calibration.o \
            tests/sim/test_world_replay.o

# Scripted-human test objects (headless, drive the REAL action_invocations via scripted KeyStates,
# live in tests/scripted/). Reuses the sim harness + observers (boot, real rosters, validator).
_OBJ_SCRIPTED = tests/sim/sim_harness.o \
                tests/sim/sim_observers.o \
                tests/scripted/scripted_harness.o \
                tests/scripted/test_scripted_smoke.o \
                tests/scripted/test_scripted_base_run.o \
                tests/scripted/test_scripted_pitch.o \
                tests/scripted/test_scripted_throw.o \
                tests/scripted/test_scripted_move.o tests/scripted/test_scripted_batter_aim.o tests/scripted/test_scripted_swing.o \
                tests/scripted/test_scripted_h2h_swing.o \
                tests/scripted/test_scripted_late_game.o

OBJ_MAIN     = $(patsubst %,$(ODIR)/main/%,core/main.o $(_OBJ_COMMON))
# A host for tools: plays a tour on a frozen clock at any screen size (tools/visual/matrix.sh).
OBJ_MATRIX   = $(patsubst %,$(ODIR)/main/%,$(_OBJ_COMMON)) $(ODIR)/main/tools/visual/screen_matrix.o
OBJ_SCENARIO = $(patsubst %,$(ODIR)/int/%,$(_OBJ_COMMON) $(_OBJ_TEST_INFRA) $(_OBJ_SCENARIOS))
OBJ_CONTRACT = $(patsubst %,$(ODIR)/int/%,$(_OBJ_COMMON) $(_OBJ_TEST_INFRA) $(_OBJ_CONTRACTS))
OBJ_SIM      = $(patsubst %,$(ODIR)/int/%,$(_OBJ_COMMON) $(_OBJ_TEST_INFRA) $(_OBJ_SIMS))
OBJ_SCRIPTED = $(patsubst %,$(ODIR)/int/%,$(_OBJ_COMMON) $(_OBJ_TEST_INFRA) $(_OBJ_SCRIPTED))

# Unit test objects (No OpenGL; pure leaf modules only — no referee/state_validator baggage)
_TEST_OBJ = core/fixtures.o core/rng.o core/vector_math.o core/mat4.o core/screen.o core/scene_light.o core/field_layout.o core/text_layout.o core/i18n.o core/match_labels.o core/key_config.o core/settings.o core/profile_migrate.o core/log.o core/input_profile.o core/gamepad.o core/input_router.o core/input.o core/pointer.o core/raw_input.o core/platform.o core/loadobj.o core/tiny_xml.o core/kit_atlas.o core/fill_player_data.o stadium/stadium_layout.o stadium/crowd.o stadium/stadium_textures.o stadium/stadium_mesh.o game/camera_view.o game/camera_reels.o game/ball_view.o bodies/body_load.o bodies/body_pose.o game/body_view.o ui/ui_layout.o ui/ui_scaffold.o ui/ui_metrics.o ui/ui_keyboard.o ui/touch_deck.o game/hud_layout.o season/season.o season/hall_of_fame.o physics/ball_physics.o physics/ball_race.o physics/running.o physics/collision.o physics/surface.o game/actions_pure/batting_physics.o game/actions_pure/pitching_physics.o game/actions_pure/throwing_physics.o game/actions_pure/swing_geometry.o game/ai_pure/batting_ai_strategy.o game/rules_pure/rules_outs.o game/rules_pure/rules_runs.o game/rules_pure/rules_strikes.o game/rules_pure/base_logic.o game/rules_pure/base_control.o game/rules_pure/player_utils.o game/rules_pure/scoring_helpers.o game/game_record.o game/formations.o game/rules_pure/rules_side_change.o game/rules_pure/rules_batting_order.o game/rules_pure/rules_resolution.o game/rules_pure/rules_pitch_rights.o game/rules_pure/rules_situation.o game/rules_pure/match_phase.o tests/unit/test_season_logic.o tests/unit/test_match_phase_and_labels.o tests/unit/test_batting_physics.o tests/unit/test_swing_geometry.o tests/unit/test_pitching_physics.o tests/unit/test_throwing_physics.o tests/unit/test_ball_physics.o tests/unit/test_ball_race.o tests/unit/test_running.o tests/unit/test_field_layout.o tests/unit/test_formations.o tests/unit/test_vector_math.o tests/unit/test_mat4.o tests/unit/test_scene_light.o tests/unit/test_stadium.o tests/unit/test_camera_reels.o tests/unit/test_crowd.o tests/unit/test_ball_view.o tests/unit/test_body_pose.o tests/unit/test_body_view.o tests/unit/test_batting_ai_strategy.o tests/unit/test_rules_outs.o tests/unit/test_rules_runs.o tests/unit/test_rules_strikes.o tests/unit/test_rules_side_change.o tests/unit/test_rules_batting_order.o tests/unit/test_rules_resolution.o tests/unit/test_rules_pitch_rights.o tests/unit/test_rules_situation.o tests/unit/test_base_logic.o tests/unit/test_collision.o tests/unit/test_base_control.o tests/unit/test_player_utils.o tests/unit/test_scoring_helpers.o tests/unit/test_game_record.o tests/unit/test_rng.o tests/unit/test_text_and_i18n.o tests/unit/test_key_config.o tests/unit/test_tiny_xml.o tests/unit/test_input_and_loaders.o tests/unit/test_pointer_and_ui.o tests/unit/test_touch_deck.o
TEST_OBJ = $(patsubst %,$(ODIR)/unit/%,$(_TEST_OBJ))

# Generic rules for each build type
$(ODIR)/main/%.o: src/%.c
	@mkdir -p $(@D)
	$(CC) -c -o $@ $< $(CFLAGS) -DPNB_AI_LEVEL=$(MAIN_AI_LEVEL) $(SRC_WARNFLAGS) $(DEPFLAGS)

$(ODIR)/main/tools/visual/%.o: tools/visual/%.c
	@mkdir -p $(@D)
	$(CC) -c -o $@ $< $(CFLAGS) $(SRC_WARNFLAGS) $(DEPFLAGS)

$(ODIR)/int/%.o: src/%.c
	@mkdir -p $(@D)
	$(CC) -c -o $@ $< $(CFLAGS) $(DEPFLAGS) -DNO_RENDER

$(ODIR)/int/tests/integration/%.o: tests/integration/%.c
	@mkdir -p $(@D)
	$(CC) -c -o $@ $< $(CFLAGS) $(DEPFLAGS) -DNO_RENDER

$(ODIR)/int/tests/scenario/%.o: tests/scenario/%.c
	@mkdir -p $(@D)
	$(CC) -c -o $@ $< $(CFLAGS) $(DEPFLAGS) -DNO_RENDER

$(ODIR)/int/tests/sim/%.o: tests/sim/%.c
	@mkdir -p $(@D)
	$(CC) -c -o $@ $< $(CFLAGS) $(DEPFLAGS) -DNO_RENDER

$(ODIR)/int/tests/scripted/%.o: tests/scripted/%.c
	@mkdir -p $(@D)
	$(CC) -c -o $@ $< $(CFLAGS) $(DEPFLAGS) -DNO_RENDER

$(ODIR)/unit/%.o: src/%.c
	@mkdir -p $(@D)
	$(CC) -c -o $@ $< $(CFLAGS) $(SRC_WARNFLAGS) $(DEPFLAGS)

$(ODIR)/unit/tests/unit/%.o: tests/unit/%.c
	@mkdir -p $(@D)
	$(CC) -c -o $@ $< $(CFLAGS) $(DEPFLAGS)

# Pull in the generated header-dependency files. The lists are derived from the
# object lists above (.o -> .d); '-include' (leading dash) ignores the ones that
# don't exist yet on a clean build. After this, touching a .h rebuilds exactly the
# .o files that #include it — no more stale-object ABI mismatches.
DEPS = $(OBJ_MAIN:.o=.d) $(OBJ_MATRIX:.o=.d) $(OBJ_SCENARIO:.o=.d) $(OBJ_CONTRACT:.o=.d) $(OBJ_SIM:.o=.d) $(OBJ_SCRIPTED:.o=.d) $(TEST_OBJ:.o=.d)
-include $(DEPS)

.PHONY: main
main: $(OBJ_MAIN)
	$(CC) $^ -o $@ $(CFLAGS) $(LFLAGS)

# The one target to run before committing: the build, all five test tiers, and the
# guardrails. Nothing here mutates the tree — `make format` is the separate, explicit
# fixer, and guardrails only *reports* a formatting deviation. Steps run in order and
# stop at the first failure, so the first thing printed after a break is the break.
.PHONY: check
check:
	@$(MAKE) --no-print-directory main
	@$(MAKE) --no-print-directory test
	@$(MAKE) --no-print-directory integration_test
	@$(MAKE) --no-print-directory scenario_test
	@$(MAKE) --no-print-directory sim_test
	@$(MAKE) --no-print-directory scripted_test
	@$(MAKE) --no-print-directory guardrails
	@$(MAKE) --no-print-directory dead_exports
	@$(MAKE) --no-print-directory golden_tool_test
	@$(MAKE) --no-print-directory balance_report
	@$(MAKE) --no-print-directory arena_report
	@$(MAKE) --no-print-directory fork_report
	@$(MAKE) --no-print-directory screen_matrix
	@$(MAKE) --no-print-directory matrix_tool_test
	@$(MAKE) --no-print-directory naming_tool_test
	@$(MAKE) --no-print-directory sounds_tool_test
	@$(MAKE) --no-print-directory bodies_tool_test
	@echo
	@echo "  make check: build + all five tiers + guardrails + the exported surface + tool tests, all green."

# The golden-trace harness is a tool, not a tier (tools/golden/record.sh runs it), but it is COMPILED
# here: its projection.h names the structs a refactor moves, and a move that forgot to carry the
# projection along should fail now rather than on the day someone next needs the net.
.PHONY: golden_harness
golden_harness: $(OBJ_SCRIPTED)
	@mkdir -p $(ODIR)
	@$(CC) tools/golden/golden.c $(OBJ_SCRIPTED) -o $(ODIR)/golden_harness $(CFLAGS) $(LFLAGS)

# The balance report is a tool beside the golden harness (not a sixth tier), compiled here so a
# struct change never breaks it silently. Run ./$(ODIR)/balance_report --help for options.
.PHONY: balance_report
balance_report: $(OBJ_SIM)
	@mkdir -p $(ODIR)
	@$(CC) tools/balance/balance.c $(OBJ_SIM) -o $(ODIR)/balance_report $(CFLAGS) $(SRC_WARNFLAGS) $(LFLAGS)

# The swapped-seed head-to-head AI arena, compiled alongside balance_report so it never drifts.
.PHONY: arena_report
arena_report: $(OBJ_SIM)
	@mkdir -p $(ODIR)
	@$(CC) tools/balance/arena.c $(OBJ_SIM) -o $(ODIR)/arena_report $(CFLAGS) $(SRC_WARNFLAGS) $(LFLAGS)

# What a choice is worth, tried in copies of the World. Run ./$(ODIR)/fork_report for its questions.
.PHONY: fork_report
fork_report: $(OBJ_SIM)
	@mkdir -p $(ODIR)
	@$(CC) tools/balance/fork.c $(OBJ_SIM) -o $(ODIR)/fork_report $(CFLAGS) $(SRC_WARNFLAGS) $(LFLAGS)

# The screen matrix is a tool too (tools/visual/matrix.sh runs it), compiled here for the same reason: it is a host,
# and a change to the host contract should fail now.
.PHONY: screen_matrix
screen_matrix: $(OBJ_MATRIX)
	@$(CC) $^ -o $(ODIR)/screen_matrix $(CFLAGS) $(LFLAGS)

# The screen matrix's audit, on pictures made up for it: every geometry fault it names is found, and no other.
.PHONY: matrix_tool_test
matrix_tool_test:
	@python3 tools/visual/test_matrix_audit.py

.PHONY: golden_tool_test
golden_tool_test: golden_harness
	@$(CC) tools/golden/golden.c tools/golden/test_failures.c $(OBJ_SCRIPTED) -o $(ODIR)/golden_failure_probe $(CFLAGS) $(LFLAGS) -Wl,--wrap=sim_tick -Wl,--wrap=scripted_tick
	@python3 tools/golden/test_tools.py $(ODIR)/golden_harness $(ODIR)/golden_failure_probe "$(CFLAGS)"

.PHONY: naming_tool_test
naming_tool_test:
	@python3 tools/test_naming.py

# The game's sounds: the referee's whistle as tools/gen_sounds.py writes it (the notation, one time, one breath, and
# the clips it made), and the applause recordings, each as long as the round of applause the crowd claps to it.
.PHONY: sounds_tool_test
sounds_tool_test:
	@python3 tools/test_gen_sounds.py
	@python3 tools/test_applause.py

# The players' bodies as tools/bodies/bake.py writes them from assets/bodies/bodies.blend: every file baked, every
# clip the game reads there and whole, every piece one closed surface, every triangle in one box of the kit.
.PHONY: bodies_tool_test
bodies_tool_test:
	@python3 tools/test_bodies.py

# The architectural numbers that may only go down (dead parameters, what the engine
# can see, function-quality audit coverage, ...). The script carries the floors
# and is the definition of each measurement; IDIR is passed in so the sweep can
# never drift from the build's own include path.
.PHONY: guardrails
guardrails:
	@./tools/guardrails.sh "$(IDIR)"

# The exported surface: functions in src/ that nothing outside their own translation
# unit uses (dead code, or a header exporting an edge that does not exist). The
# guardrails sweep above is the compiler front end alone and structurally cannot see
# this — only the whole link can. The prerequisites are the same object lists the five
# tiers link, so make itself guarantees the measurement is never taken from a stale
# obj/; the cost of that is a build, which is why this row rides with `make check`
# instead of with the quicker compile-only sweep.
.PHONY: dead_exports
dead_exports: $(OBJ_MAIN) $(ODIR)/main/tools/visual/screen_matrix.o $(OBJ_SCENARIO) $(OBJ_CONTRACT) $(OBJ_SIM) $(OBJ_SCRIPTED) $(TEST_OBJ)
	@./tools/dead_exports.sh $^

.PHONY: test
test: $(TEST_OBJ) tests/unit/test_runner.c
	$(CC) tests/unit/test_runner.c $(TEST_OBJ) -o test_runner $(CFLAGS) -lm
	./test_runner

.PHONY: scenario_runner
scenario_runner: $(OBJ_SCENARIO) tests/scenario/scenario_runner.c
	$(CC) tests/scenario/scenario_runner.c $(OBJ_SCENARIO) -o scenario_runner $(CFLAGS) $(LFLAGS)

.PHONY: scenario_test
scenario_test: scenario_runner
	./scenario_runner

.PHONY: contract_runner
contract_runner: $(OBJ_CONTRACT) tests/integration/contract_runner.c
	$(CC) tests/integration/contract_runner.c $(OBJ_CONTRACT) -o contract_runner $(CFLAGS) $(LFLAGS)

.PHONY: integration_test
integration_test: contract_runner
	./contract_runner

.PHONY: sim_runner
sim_runner: $(OBJ_SIM) tests/sim/sim_runner.c
	$(CC) tests/sim/sim_runner.c $(OBJ_SIM) -o sim_runner $(CFLAGS) $(LFLAGS)

.PHONY: sim_test
sim_test: sim_runner
	./sim_runner

.PHONY: scripted_runner
scripted_runner: $(OBJ_SCRIPTED) tests/scripted/scripted_runner.c
	$(CC) tests/scripted/scripted_runner.c $(OBJ_SCRIPTED) -o scripted_runner $(CFLAGS) $(LFLAGS)

.PHONY: scripted_test
scripted_test: scripted_runner
	./scripted_runner

.PHONY: run
run:
	./main --windowed

.PHONY: run-super-inning
run-super-inning:
	./main --windowed --fixture super-inning

.PHONY: run-homerun
run-homerun:
	./main --windowed --fixture homerun-contest

.PHONY: run-season-final-super-inning
run-season-final-super-inning:
	./main --windowed --fixture season-final-super-inning

.PHONY: clean
clean:
	rm -rf $(ODIR)
	rm -f *~ core test_runner scenario_runner contract_runner integration_runner sim_runner scripted_runner main
	find . -type f -name '*.orig' -print0 | xargs -0 rm -f

.PHONY: shell
shell:
	nix develop

.PHONY: format
format:
	@find src tests web \( -name "*.c" -o -name "*.h" \) ! -name "miniaudio.h" ! -name "stb_image.h" | xargs clang-format -i
