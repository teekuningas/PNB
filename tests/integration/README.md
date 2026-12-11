# Integration Testing: Contract Tests

## Philosophy

Contract tests prove that **subsystems and pipeline stages honor their contracts** from constructed preconditions — including edge states that emergent play rarely reaches. Unlike scenario tests (which play out full pesäpallo rules to a verdict) and unit tests (which test pure stateless functions), contract tests isolate one boundary at a time.

The tier covers four clear categories (matching the section banners in `contract_runner.c`):

1. **Lifecycles, Resets, Motion & Client Views** — struct clears (`clear_frame_events`), reset recipes, body/path transitions, `HomeRunView` and `PlayerView` tick-fact clocks.
2. **Stage Joinery** — 1-frame handoffs between `SIMULATE`, `ADJUDICATE`, `ENFORCE`, and `SETTLE` (catch → wounding, pitch release → snapshot, foul detection, compound resets, §20/§42 overtaking edge cases).
3. **INGEST Gate Permissions & Action Lifecycles** — every `RuleId` refusal at the gate, repeat-safety of declared values, pitch/throw/swing windup clocks, fielder movement, and batter seating.
4. **State Validator Liveness & Menu State Machines** — crafted violations proving every `state_validator` resting invariant actually fires, plus the menu screens one at a time (`test_menu_screens.c`: each screen's grammar and reachability) and the router's match setup flows (`test_menu_flows.c`).

## Test Infrastructure

Contract tests share the constructed-state harness with scenario tests:
- `fixtures.c/h` — `setup_test_state()` / `cleanup_test_state()`
- `scenario_builder.c/h` — `create_scenario()`, `simulate_frames()` (delegating to `engine_tick`), player placement

## Writing a Contract Test

Start from a nearby test in the same category (for example, [`test_referee_reacts_to_catch.c`](contracts/test_referee_reacts_to_catch.c) for 1-frame stage joinery, [`test_catching_gate.c`](contracts/test_catching_gate.c) for gate permissions, or [`test_menu_screens.c`](contracts/test_menu_screens.c) for a menu screen and [`test_menu_flows.c`](contracts/test_menu_flows.c) for the router):

1. Create a `ScenarioContext` (or minimal menu struct) and set the exact precondition. Physical state lives in `ctx->state->match`; legal state lives in `ctx->state->rules`.
2. Drive the exact boundary under test (`ingest_intents` + `actualize`, `simulate_frames(ctx, 1)`, `update_main_menu`, or a short windup loop).
3. Assert the verdict and relevant non-effects, then clean up.
4. Ablate the mechanism the test defends and verify the test goes red.

## Running

```bash
nix develop --command make integration_test   # Contract tests
nix develop --command make scenario_test      # Scenario tests
nix develop --command make test               # Unit tests
```

The runners report the current counts; `contracts/all_contracts.h` is the contract inventory.
