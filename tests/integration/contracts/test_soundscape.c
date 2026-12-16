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

static int whistles_in(const SoundscapeFrame* frame)
{
    int whistles = 0;
    for (int i = 0; i < frame->trigger_count; i++) {
        const SoundClipKind clip = frame->triggers[i].clip;
        whistles +=
            (clip >= SOUND_CLIP_WHISTLE_PLAY_STOPS_OR_RESUMES && clip <= SOUND_CLIP_WHISTLE_MATCH_STARTS_OR_ENDS) ? 1
                                                                                                                  : 0;
    }
    return whistles;
}

// The one whistle a tick's facts blow, or -1 for none.
static int whistled(SoundscapeState* ss, const MatchSession* match, TickFacts facts)
{
    const SoundscapeInput in = {.facts = &facts, .match = match, .in_match = true};
    const SoundscapeFrame frame = soundscape_step(ss, &in);
    if (whistles_in(&frame) == 0) return -1;
    if (whistles_in(&frame) > 1) return -2;
    for (int i = 0; i < frame.trigger_count; i++) {
        const SoundClipKind clip = frame.triggers[i].clip;
        if (clip >= SOUND_CLIP_WHISTLE_PLAY_STOPS_OR_RESUMES && clip <= SOUND_CLIP_WHISTLE_MATCH_STARTS_OR_ENDS)
            return (int)clip;
    }
    return -1;
}

// §48: every verdict the referee reaches is whistled with its own signal, one signal a tick. An end says everything
// before it — the third palo is whistled as the side change — and a third-strike laiton is whistled as the laiton it
// is. Nothing that is not a verdict is whistled.
int test_soundscape_whistles_one_section_48_signal_a_tick(void)
{
    static MatchSession match;
    memset(&match, 0, sizeof(match));
    SoundscapeState ss;
    soundscape_init(&ss);

    ASSERT_EQ(-1, whistled(&ss, &match, (TickFacts){0}), "a quiet tick blows nothing");
    ASSERT_EQ(
        SOUND_CLIP_WHISTLE_MATCH_STARTS_OR_ENDS,
        whistled(&ss, &match, (TickFacts){.field_entered = FIELD_ENTRY_MATCH_BEGINS}),
        "the teams on the field for the match's first half-inning: peli alkaa, the call it ends with"
    );
    ASSERT_EQ(
        SOUND_CLIP_WHISTLE_PLAY_STOPS_OR_RESUMES,
        whistled(&ss, &match, (TickFacts){.field_entered = FIELD_ENTRY_PLAY_RESUMES}),
        "the teams back on the field after a break: peli jatkuu"
    );
    ASSERT_EQ(
        SOUND_CLIP_WHISTLE_CATCH, whistled(&ss, &match, (TickFacts){.verdicts = {.catch_confirmed = true}}),
        "a koppi that stands"
    );
    ASSERT_EQ(SOUND_CLIP_WHISTLE_BURN, whistled(&ss, &match, (TickFacts){.verdicts = {.burn = true}}), "a palo");
    ASSERT_EQ(
        SOUND_CLIP_WHISTLE_ILLEGAL_HIT, whistled(&ss, &match, (TickFacts){.verdicts = {.illegal_hit = true}}),
        "a laiton"
    );
    ASSERT_EQ(
        SOUND_CLIP_WHISTLE_SIDE_CHANGE, whistled(&ss, &match, (TickFacts){.verdicts = {.half_inning_over = true}}),
        "the side change"
    );
    ASSERT_EQ(
        SOUND_CLIP_WHISTLE_MATCH_STARTS_OR_ENDS,
        whistled(&ss, &match, (TickFacts){.verdicts = {.half_inning_over = true, .match_over = true}}),
        "the match's end, which ends its last half-inning too, is whistled once, as the end"
    );
    ASSERT_EQ(
        SOUND_CLIP_WHISTLE_SIDE_CHANGE,
        whistled(&ss, &match, (TickFacts){.verdicts = {.burn = true, .half_inning_over = true}}),
        "the third palo is whistled as the side change"
    );
    ASSERT_EQ(
        SOUND_CLIP_WHISTLE_ILLEGAL_HIT,
        whistled(&ss, &match, (TickFacts){.verdicts = {.illegal_hit = true, .burn = true}}),
        "a third-strike laiton is whistled as the laiton"
    );

    // A paused tick blows nothing, whatever its facts say.
    TickFacts burn = {.verdicts = {.burn = true}};
    const SoundscapeInput paused_in = {.facts = &burn, .match = &match, .in_match = true, .paused = true};
    const SoundscapeFrame paused = soundscape_step(&ss, &paused_in);
    ASSERT_EQ(0, whistles_in(&paused), "a paused tick blows no whistle");
    return TEST_PASSED;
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
        .ball_caught = true,
        .ball_bounced_ground = true,
        .ball_bounced_wall = true,
        .ball_splashed_lake = true,
        .verdicts = {.burn = true},
    };
    in.facts = &play_facts;
    in.announcement = EVENT_OUT;
    SoundscapeFrame f = soundscape_step(&ss, &in);
    ASSERT_NOT_NULL(find_trigger(&f, SOUND_CLIP_CATCH), "catch triggers CATCH");
    ASSERT_NOT_NULL(find_trigger(&f, SOUND_CLIP_SAND_BOUNCE), "ground bounce triggers SAND_BOUNCE");
    ASSERT_NOT_NULL(find_trigger(&f, SOUND_CLIP_BOARD_KNOCK), "wall bounce triggers BOARD_KNOCK");
    ASSERT_NOT_NULL(find_trigger(&f, SOUND_CLIP_LAKE_SPLASH), "lake splash triggers LAKE_SPLASH");
    ASSERT_NOT_NULL(find_trigger(&f, SOUND_CLIP_WHISTLE_BURN), "a burn blows the palo whistle");
    ASSERT_NOT_NULL(find_trigger(&f, SOUND_CLIP_APPLAUSE_SHORT), "out announcement triggers light polite applause");

    // Next-tick ground bounce is throttled; the side change blows its whistle and draws polite applause.
    play_facts.verdicts = (RefereeVerdicts){.half_inning_over = true};
    in.announcement = EVENT_INNING_ENDING;
    SoundscapeFrame f2 = soundscape_step(&ss, &in);
    ASSERT_TRUE(find_trigger(&f2, SOUND_CLIP_SAND_BOUNCE) == NULL, "rapid next-tick bounce is throttled");
    ASSERT_NOT_NULL(find_trigger(&f2, SOUND_CLIP_WHISTLE_SIDE_CHANGE), "the side change blows the vuoronvaihto");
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

    // A celebration is applauded from its own clock: the champions' ceremony from its very first tick (a fixture opens
    // it before any tick has run), and again each time a round begins to fade, for as long as it lasts; leaving it
    // stops it.
    int applause_ticks[4] = {0};
    int applause_rounds = 0;
    for (int tick = 1; tick <= 640; tick++) {
        SoundscapeInput ceremony_in = {.in_match = false, .celebrating = true, .celebration_ticks = tick};
        SoundscapeFrame ceremony_f = soundscape_step(&ss, &ceremony_in);
        ASSERT_TRUE(!ceremony_f.stop_crowd, "the ceremony never stops its own applause");
        if (find_trigger(&ceremony_f, SOUND_CLIP_APPLAUSE) != NULL && applause_rounds < 4) {
            applause_ticks[applause_rounds++] = tick;
        }
    }
    ASSERT_EQ(4, applause_rounds, "four rounds of applause in 640 ticks of ceremony");
    ASSERT_EQ(1, applause_ticks[0], "the first on the ceremony's first tick");
    ASSERT_EQ(211, applause_ticks[1], "the next as the first begins to fade");
    ASSERT_EQ(421, applause_ticks[2], "and so on");
    SoundscapeInput left_in = {.in_match = false, .paused = false};
    SoundscapeFrame left_f = soundscape_step(&ss, &left_in);
    ASSERT_TRUE(left_f.stop_crowd, "leaving the ceremony stops its applause");

    // The winners' ring is the same celebration: the announcement that decides the match is its first round, alone,
    // and the clapping restarts round after round, on through the match's last card, until the card is left.
    static MatchSession won_match;
    memset(&won_match, 0, sizeof(won_match));
    const TickFacts still = {0};
    soundscape_reset_match(&ss);
    int ring_rounds = 0;
    for (int tick = 1; tick <= 420; tick++) {
        SoundscapeInput ring_in = {
            .facts = &still,
            .announcement = (tick == 1) ? EVENT_MATCH_ENDING : EVENT_NONE,
            .match = &won_match,
            .in_match = true,
            .celebrating = true,
            .celebration_ticks = tick,
        };
        SoundscapeFrame ring_f = soundscape_step(&ss, &ring_in);
        int applause = 0;
        for (int i = 0; i < ring_f.trigger_count; i++) {
            if (ring_f.triggers[i].clip == SOUND_CLIP_APPLAUSE) applause++;
        }
        if (tick == 1) ASSERT_EQ(1, applause, "the match's end is one round of applause, not two");
        if (tick == 211) ASSERT_EQ(1, applause, "the ring is applauded again as the first round fades");
        ring_rounds += applause;
    }
    ASSERT_EQ(2, ring_rounds, "two rounds in the ring's first 420 ticks");
    SoundscapeInput card_in = {.in_match = false, .celebrating = true, .celebration_ticks = 421};
    SoundscapeFrame card_f = soundscape_step(&ss, &card_in);
    ASSERT_TRUE(!card_f.stop_crowd, "the match's last card keeps the clapping");
    ASSERT_NOT_NULL(find_trigger(&card_f, SOUND_CLIP_APPLAUSE), "and its rounds go on under it");
    // A won final hands over to its ceremony on a tick the ceremony's clock has not yet run: still celebrating.
    SoundscapeInput handover_in = {.in_match = false, .celebrating = true, .celebration_ticks = 0};
    SoundscapeFrame handover_f = soundscape_step(&ss, &handover_in);
    ASSERT_TRUE(!handover_f.stop_crowd, "the hand-over from the ring to the ceremony never cuts the clapping");
    ASSERT_EQ(0, handover_f.trigger_count, "nor starts a round before the ceremony's clock runs");
    SoundscapeInput after_card_in = {.in_match = false};
    ASSERT_TRUE(soundscape_step(&ss, &after_card_in).stop_crowd, "leaving the card stops the clapping");
    SoundscapeInput ring_again_in = {
        .facts = &still, .match = &won_match, .in_match = true, .celebrating = true, .celebration_ticks = 211
    };
    const SoundscapeFrame ring_again_f = soundscape_step(&ss, &ring_again_in);
    ASSERT_NOT_NULL(find_trigger(&ring_again_f, SOUND_CLIP_APPLAUSE), "the ring claps on");
    SoundscapeInput paused_ring_in = {.in_match = true, .paused = true, .celebrating = true, .celebration_ticks = 212};
    ASSERT_TRUE(soundscape_step(&ss, &paused_ring_in).stop_crowd, "and a pause still silences it");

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

    // 2. Polite applause on a runner safe on a base (with cooldown), and haava (wounded). A free walk offered is no
    //    ruling: the crowd waits for the walker to be ruled safe on his base, as every runner is.
    match.offers.free_walk = 1;
    SoundscapeFrame offered_f =
        soundscape_step(&ss, &(SoundscapeInput){.facts = &quiet, .match = &match, .in_match = true});
    ASSERT_EQ(0, offered_f.trigger_count, "a free walk on offer is not applauded");
    match.offers.free_walk = 0;

    const TickFacts reached = {.verdicts = {.reached_base_safely = true}};
    SoundscapeInput adv_in = {.facts = &reached, .match = &match, .in_match = true};
    SoundscapeFrame first_adv = soundscape_step(&ss, &adv_in);
    ASSERT_NOT_NULL(find_trigger(&first_adv, SOUND_CLIP_APPLAUSE_SHORT), "an ehtiminen triggers polite crowd applause");

    // Rapid next-tick runner advance does not double-stutter the short applause.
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
    SoundscapeInput in = {.facts = &reached, .match = &match, .in_match = true, .paused = false};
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
    ASSERT_EQ(0, whistles_in(&dec_f), "what the screen announces is no whistle: the verdicts alone blow it");
    ASSERT_TRUE(dec_app->gain > two_app->gain, "decisive run applause is the fullest peak");

    // 4. Leaving match stops ringing applause cleanly.
    SoundscapeInput leave_in = {.in_match = false, .paused = false};
    SoundscapeFrame leave_f = soundscape_step(&ss, &leave_in);
    ASSERT_TRUE(leave_f.stop_crowd, "leaving match stops ringing applause cleanly");

    return TEST_PASSED;
}
