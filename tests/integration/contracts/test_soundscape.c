#include <string.h>
#include "test_helpers.h"
#include "all_contracts.h"
#include "soundscape.h"

static const SoundTrigger* find_trigger(const SoundscapeFrame* frame, SoundClipKind clip)
{
    for (int i = 0; i < frame->trigger_count; i++) {
        if (frame->triggers[i].clip == clip) {
            return &frame->triggers[i];
        }
    }
    return NULL;
}

int test_soundscape_play_effects_whistles_and_pause_muting(void)
{
    static MatchSession match;
    memset(&match, 0, sizeof(match));

    SoundscapeState ss;
    soundscape_init(&ss);

    // 1. Velocity-scaled bat crack: hard drive louder than soft bunt.
    match.ball.velocity = (Vector3D){0.0f, 0.1f, -0.22f};
    TickFacts hit = {.bat_met_ball = true};
    SoundscapeInput in = {.facts = &hit, .match = &match, .in_match = true, .paused = false};
    SoundscapeFrame soft_f = soundscape_step(&ss, &in);
    const SoundTrigger* soft_bat = find_trigger(&soft_f, SOUND_CLIP_BAT_CRACK);
    ASSERT_NOT_NULL(soft_bat, "soft bat contact emits BAT_CRACK");

    match.ball.velocity = (Vector3D){0.2f, 0.35f, -0.85f};
    SoundscapeFrame hard_f = soundscape_step(&ss, &in);
    const SoundTrigger* hard_bat = find_trigger(&hard_f, SOUND_CLIP_BAT_CRACK);
    ASSERT_NOT_NULL(hard_bat, "hard bat contact emits BAT_CRACK");
    ASSERT_TRUE(hard_bat->gain > soft_bat->gain + 0.25f, "hard hit is noticeably louder than soft bunt");

    // 2. Catch, sand bounce (with cooldown), board knock, lake splash, and whistles.
    TickFacts play_facts = {
        .ball_caught = true, .ball_bounced_ground = true, .ball_bounced_wall = true, .ball_splashed_lake = true
    };
    in.facts = &play_facts;
    in.announcement = EVENT_OUT;
    SoundscapeFrame f = soundscape_step(&ss, &in);
    ASSERT_NOT_NULL(find_trigger(&f, SOUND_CLIP_CATCH), "catch triggers CATCH");
    ASSERT_NOT_NULL(find_trigger(&f, SOUND_CLIP_SAND_BOUNCE), "ground bounce triggers SAND_BOUNCE");
    ASSERT_NOT_NULL(find_trigger(&f, SOUND_CLIP_BOARD_KNOCK), "wall bounce triggers BOARD_KNOCK");
    ASSERT_NOT_NULL(find_trigger(&f, SOUND_CLIP_LAKE_SPLASH), "lake splash triggers LAKE_SPLASH");
    ASSERT_NOT_NULL(find_trigger(&f, SOUND_CLIP_WHISTLE_SHORT), "out announcement triggers short referee whistle");
    ASSERT_NOT_NULL(find_trigger(&f, SOUND_CLIP_APPLAUSE_SHORT), "out announcement triggers light polite applause");

    // Next-tick ground bounce is throttled; inning ending triggers long whistle + polite applause.
    in.announcement = EVENT_INNING_ENDING;
    SoundscapeFrame f2 = soundscape_step(&ss, &in);
    ASSERT_TRUE(find_trigger(&f2, SOUND_CLIP_SAND_BOUNCE) == NULL, "rapid next-tick bounce is throttled");
    ASSERT_NOT_NULL(find_trigger(&f2, SOUND_CLIP_WHISTLE_LONG), "inning ending triggers long referee whistle");
    ASSERT_NOT_NULL(find_trigger(&f2, SOUND_CLIP_APPLAUSE_SHORT), "inning ending triggers polite applause");

    // 3. Pause silences ringing crowd applause cleanly and emits zero match triggers.
    in.paused = true;
    SoundscapeFrame paused_f = soundscape_step(&ss, &in);
    ASSERT_EQ(0, paused_f.trigger_count, "pause emits zero match triggers");
    ASSERT_TRUE(paused_f.stop_crowd, "pause stops ringing crowd applause cleanly");

    // Menu hutunkeitto step triggers crisp wood clack.
    SoundscapeInput menu_in = {.in_match = false, .paused = false, .hutunkeitto_step = true};
    SoundscapeFrame hutu_f = soundscape_step(&ss, &menu_in);
    ASSERT_NOT_NULL(find_trigger(&hutu_f, SOUND_CLIP_HUTUNKEITTO_CLACK), "hutunkeitto climb emits wood clack");

    // The stands applaud the hutunkeitto's winner, and the applause rings out rather than being cut a tick later.
    SoundscapeInput decided_in = {.in_match = false, .paused = false, .hutunkeitto_decided = true};
    SoundscapeFrame decided_f = soundscape_step(&ss, &decided_in);
    ASSERT_NOT_NULL(find_trigger(&decided_f, SOUND_CLIP_APPLAUSE_SHORT), "deciding the hutunkeitto draws applause");
    SoundscapeInput after_in = {.in_match = false, .paused = false};
    SoundscapeFrame after_f = soundscape_step(&ss, &after_in);
    ASSERT_TRUE(!after_f.stop_crowd, "the hutunkeitto applause is not cut off on the next tick");

    // The champions' ceremony opens to the full applause of the ground.
    SoundscapeInput crowned_in = {.in_match = false, .paused = false, .champions_crowned = true};
    SoundscapeFrame crowned_f = soundscape_step(&ss, &crowned_in);
    ASSERT_NOT_NULL(find_trigger(&crowned_f, SOUND_CLIP_APPLAUSE), "the champions are crowned to full applause");

    return TEST_PASSED;
}

int test_soundscape_crowd_applause_tiers_and_calm_stillness(void)
{
    static MatchSession match;
    memset(&match, 0, sizeof(match));

    SoundscapeState ss;
    soundscape_reset_match(&ss);
    const TickFacts quiet = {0};

    // 1. Calm pre-pitch waiting stays peacefully silent (zero organ music, zero mechanical claps).
    for (int t = 0; t < 200; t++) {
        SoundscapeInput in = {.facts = &quiet, .match = &match, .in_match = true, .paused = false};
        SoundscapeFrame f = soundscape_step(&ss, &in);
        ASSERT_EQ(0, f.trigger_count, "calm waiting emits zero rhythmic/music clutter");
    }

    // 2. Polite applause on vapaataival, runner base advances (with cooldown), and haava (wounded).
    SoundscapeInput walk_in = {.facts = &quiet, .match = &match, .in_match = true, .free_walk_awarded = true};
    SoundscapeFrame walk_f = soundscape_step(&ss, &walk_in);
    ASSERT_NOT_NULL(find_trigger(&walk_f, SOUND_CLIP_APPLAUSE_SHORT), "vapaataival triggers polite crowd applause");

    // Rapid next-tick runner advance does not double-stutter the short applause.
    SoundscapeInput adv_in = {.facts = &quiet, .match = &match, .in_match = true, .runner_advanced = true};
    SoundscapeFrame throttled_adv = soundscape_step(&ss, &adv_in);
    ASSERT_TRUE(
        find_trigger(&throttled_adv, SOUND_CLIP_APPLAUSE_SHORT) == NULL,
        "rapid back-to-back base advance is throttled by applause cooldown"
    );

    // After cooldown expires, a runner safely advancing a base triggers light polite applause.
    SoundscapeInput idle_in = {.facts = &quiet, .match = &match, .in_match = true};
    for (int t = 0; t < 50; t++) {
        (void)soundscape_step(&ss, &idle_in);
    }
    SoundscapeFrame adv_f = soundscape_step(&ss, &adv_in);
    ASSERT_NOT_NULL(find_trigger(&adv_f, SOUND_CLIP_APPLAUSE_SHORT), "safe base advance triggers polite applause");

    // 3. Scoring moments escalate naturally with the longer full applause (and supersede base-advance clap).
    SoundscapeInput in = {.facts = &quiet, .match = &match, .in_match = true, .paused = false, .runner_advanced = true};
    in.announcement = EVENT_RUN_SCORED;
    SoundscapeFrame run_f = soundscape_step(&ss, &in);
    const SoundTrigger* run_app = find_trigger(&run_f, SOUND_CLIP_APPLAUSE);
    ASSERT_NOT_NULL(run_app, "run scored triggers longer full crowd applause");
    ASSERT_TRUE(
        find_trigger(&run_f, SOUND_CLIP_APPLAUSE_SHORT) == NULL,
        "run scored does not stack short applause on the same tick"
    );

    in.announcement = EVENT_TWO_RUNS_SCORED;
    SoundscapeFrame two_f = soundscape_step(&ss, &in);
    const SoundTrigger* two_app = find_trigger(&two_f, SOUND_CLIP_APPLAUSE);
    ASSERT_NOT_NULL(two_app, "kunnari / two runs triggers full crowd applause");
    ASSERT_TRUE(two_app->gain > run_app->gain, "two runs / kunnari applause is fuller than single run");

    in.announcement = EVENT_DECISIVE_RUN;
    SoundscapeFrame dec_f = soundscape_step(&ss, &in);
    const SoundTrigger* dec_app = find_trigger(&dec_f, SOUND_CLIP_APPLAUSE);
    ASSERT_NOT_NULL(dec_app, "decisive run triggers full crowd applause");
    ASSERT_NOT_NULL(find_trigger(&dec_f, SOUND_CLIP_WHISTLE_LONG), "decisive run blows long referee whistle");
    ASSERT_TRUE(dec_app->gain > two_app->gain, "decisive run applause is the fullest peak");

    // 4. Leaving match stops ringing applause cleanly.
    SoundscapeInput leave_in = {.in_match = false, .paused = false};
    SoundscapeFrame leave_f = soundscape_step(&ss, &leave_in);
    ASSERT_TRUE(leave_f.stop_crowd, "leaving match stops ringing applause cleanly");

    return TEST_PASSED;
}
