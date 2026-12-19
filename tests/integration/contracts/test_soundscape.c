#include <string.h>
#include "test_helpers.h"
#include "all_contracts.h"
#include "soundscape.h"

static const CrowdAudience TEST_AUDIENCE = {.home = 110, .away = 60, .neutral = 100};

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
    soundscape_init(&ss, 1u);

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
    soundscape_init(&ss, 0u);

    // 1. Velocity-scaled bat crack: hard drive louder than soft bunt.
    match.ball.velocity = (Vector3D){0.0f, 0.1f, -0.22f};
    TickFacts hit = {.bat_met_ball = true};
    SoundscapeInput in = {.facts = &hit, .match = &match, .in_match = true, .paused = false};
    SoundscapeFrame soft_f = soundscape_step(&ss, &in);
    const SoundTrigger* soft_bat = find_trigger(&soft_f, SOUND_CLIP_BAT_CRACK);
    ASSERT_NOT_NULL(soft_bat, "soft bat contact emits BAT_CRACK");
    SoundscapeState replay;
    soundscape_init(&replay, 0u);
    soundscape_reset_match(&replay);
    SoundscapeFrame repeated = soundscape_step(&replay, &in);
    ASSERT_EQ(soft_f.trigger_count, repeated.trigger_count, "same effects after resetting the match");
    ASSERT(soft_bat->pitch == repeated.triggers[0].pitch, "zero is a valid seed across match resets");
    soundscape_reset_match(&replay);
    repeated = soundscape_step(&replay, &in);
    ASSERT(soft_bat->pitch != repeated.triggers[0].pitch, "resetting the match does not restart pitch variation");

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
    in.audience = TEST_AUDIENCE;
    in.applause = (CrowdApplause){.kind = APPLAUSE_POLITE, .strength = 0.38f, .side = -1.0f, .ticks = 0};
    SoundscapeFrame f = soundscape_step(&ss, &in);
    ASSERT_NOT_NULL(find_trigger(&f, SOUND_CLIP_CATCH), "catch triggers CATCH");
    ASSERT_NOT_NULL(find_trigger(&f, SOUND_CLIP_SAND_BOUNCE), "ground bounce triggers SAND_BOUNCE");
    ASSERT_NOT_NULL(find_trigger(&f, SOUND_CLIP_BOARD_KNOCK), "wall bounce triggers BOARD_KNOCK");
    ASSERT_NOT_NULL(find_trigger(&f, SOUND_CLIP_LAKE_SPLASH), "lake splash triggers LAKE_SPLASH");
    ASSERT_NOT_NULL(find_trigger(&f, SOUND_CLIP_WHISTLE_BURN), "a burn blows the palo whistle");
    ASSERT_NOT_NULL(find_trigger(&f, SOUND_CLIP_APPLAUSE_SHORT), "the crowd's polite round begins with its recording");

    // Next-tick ground bounce is throttled; the side change blows its whistle and draws polite applause.
    play_facts.verdicts = (RefereeVerdicts){.half_inning_over = true};
    in.applause.ticks = 1;
    SoundscapeFrame f2 = soundscape_step(&ss, &in);
    ASSERT_TRUE(find_trigger(&f2, SOUND_CLIP_SAND_BOUNCE) == NULL, "rapid next-tick bounce is throttled");
    ASSERT_NOT_NULL(find_trigger(&f2, SOUND_CLIP_WHISTLE_SIDE_CHANGE), "the side change blows the vuoronvaihto");
    ASSERT_TRUE(find_trigger(&f2, SOUND_CLIP_APPLAUSE_SHORT) == NULL, "a round's recording plays once, as it begins");

    // 3. Pause silences ringing crowd applause cleanly and emits zero match triggers.
    in.paused = true;
    SoundscapeFrame paused_f = soundscape_step(&ss, &in);
    ASSERT_EQ(0, paused_f.trigger_count, "pause emits zero match triggers");
    ASSERT_TRUE(paused_f.stop_crowd, "pause stops ringing crowd applause cleanly");

    // Menu hutunkeitto step triggers crisp wood clack.
    SoundscapeInput menu_in = {.in_match = false, .paused = false, .hutunkeitto_step = true};
    SoundscapeFrame hutu_f = soundscape_step(&ss, &menu_in);
    ASSERT_NOT_NULL(find_trigger(&hutu_f, SOUND_CLIP_HUTUNKEITTO_CLACK), "hutunkeitto climb emits wood clack");

    // The stands greet the hutunkeitto's winner with a round of their own, which rings on while they are on the screen
    // and into the match that follows; the screens with no stands stop it.
    CrowdMood hutunkeitto_crowd;
    crowd_mood_init(&hutunkeitto_crowd);
    crowd_mood_after_tick(&hutunkeitto_crowd, &(CrowdMoodInput){.hutunkeitto_winner_side = -1.0f});
    SoundscapeInput decided_in = {
        .crowd_on_stage = true, .audience = TEST_AUDIENCE, .applause = hutunkeitto_crowd.applause
    };
    SoundscapeFrame decided_f = soundscape_step(&ss, &decided_in);
    ASSERT_NOT_NULL(find_trigger(&decided_f, SOUND_CLIP_APPLAUSE_SHORT), "deciding the hutunkeitto draws applause");
    crowd_mood_after_tick(&hutunkeitto_crowd, &(CrowdMoodInput){0});
    SoundscapeInput after_in = decided_in;
    after_in.applause = hutunkeitto_crowd.applause;
    SoundscapeFrame after_f = soundscape_step(&ss, &after_in);
    ASSERT_TRUE(!after_f.stop_crowd, "the hutunkeitto applause is not cut off on the next tick");
    ASSERT_EQ(0, after_f.trigger_count, "nor played twice");
    soundscape_reset_match(&ss);

    // A celebration is applauded from its own clock: the champions' ceremony from its very first tick (a fixture opens
    // it before any tick has run), and again each time a round begins to fade, for as long as it lasts; leaving it
    // stops it.
    int applause_ticks[4] = {0};
    int applause_rounds = 0;
    for (int tick = 1; tick <= 640; tick++) {
        SoundscapeInput ceremony_in = {
            .crowd_on_stage = true,
            .audience = TEST_AUDIENCE,
            .applause = crowd_applause_of_celebration(tick, 0.0f),
        };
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
    CrowdMood ring_crowd;
    crowd_mood_init(&ring_crowd);
    int ring_rounds = 0;
    for (int tick = 1; tick <= 420; tick++) {
        const CrowdMoodInput crowd_in = {
            .facts = &still,
            .announcement = (tick == 1) ? EVENT_MATCH_ENDING : EVENT_NONE,
            .winner_bias = 1.0f,
            .celebration_ticks = tick,
        };
        crowd_mood_after_tick(&ring_crowd, &crowd_in);
        SoundscapeInput ring_in = {
            .facts = &still,
            .match = &won_match,
            .in_match = true,
            .crowd_on_stage = true,
            .audience = TEST_AUDIENCE,
            .applause = ring_crowd.applause,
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
    const CrowdMoodInput card_crowd_in = {.winner_bias = 1.0f, .celebration_ticks = 421};
    crowd_mood_after_tick(&ring_crowd, &card_crowd_in);
    SoundscapeInput card_in = {.crowd_on_stage = true, .audience = TEST_AUDIENCE, .applause = ring_crowd.applause};
    SoundscapeFrame card_f = soundscape_step(&ss, &card_in);
    ASSERT_TRUE(!card_f.stop_crowd, "the match's last card keeps the clapping");
    ASSERT_NOT_NULL(find_trigger(&card_f, SOUND_CLIP_APPLAUSE), "and its rounds go on under it");
    // A won final hands over to its ceremony on a tick the ceremony's clock has not yet run: still celebrating.
    SoundscapeInput handover_in = card_in;
    handover_in.applause = crowd_applause_of_celebration(0, 0.0f);
    SoundscapeFrame handover_f = soundscape_step(&ss, &handover_in);
    ASSERT_TRUE(!handover_f.stop_crowd, "the hand-over from the ring to the ceremony never cuts the clapping");
    ASSERT_EQ(0, handover_f.trigger_count, "nor starts a round before the ceremony's clock runs");
    SoundscapeInput after_card_in = {.in_match = false};
    ASSERT_TRUE(soundscape_step(&ss, &after_card_in).stop_crowd, "leaving the card stops the clapping");
    SoundscapeInput ring_again_in = {
        .facts = &still,
        .match = &won_match,
        .in_match = true,
        .crowd_on_stage = true,
        .audience = TEST_AUDIENCE,
        .applause = crowd_applause_of_celebration(211, 1.0f),
    };
    const SoundscapeFrame ring_again_f = soundscape_step(&ss, &ring_again_in);
    ASSERT_NOT_NULL(find_trigger(&ring_again_f, SOUND_CLIP_APPLAUSE), "the ring claps on");
    SoundscapeInput paused_ring_in = {
        .in_match = true, .paused = true, .crowd_on_stage = true, .applause = crowd_applause_of_celebration(212, 1.0f)
    };
    ASSERT_TRUE(soundscape_step(&ss, &paused_ring_in).stop_crowd, "and a pause still silences it");

    return TEST_PASSED;
}

// One tick of the crowd and the soundscape together, as the app runs them: the crowd decides, the soundscape plays.
static SoundscapeFrame crowd_and_sound_tick(
    CrowdMood* crowd, SoundscapeState* ss, const MatchSession* match, const TickFacts* facts, GameEventType said
)
{
    const CrowdMoodInput crowd_in = {.facts = facts, .announcement = said, .batting_team_slot = 0};
    crowd_mood_after_tick(crowd, &crowd_in);
    const SoundscapeInput in = {
        .facts = facts, .match = match, .in_match = true, .audience = TEST_AUDIENCE, .applause = crowd->applause
    };
    return soundscape_step(ss, &in);
}

int test_soundscape_crowd_applause_tiers_and_calm_stillness(void)
{
    static MatchSession match;
    memset(&match, 0, sizeof(match));

    SoundscapeState ss;
    soundscape_init(&ss, 7u);
    CrowdMood crowd;
    crowd_mood_init(&crowd);
    const TickFacts quiet = {0};

    SoundscapeFrame f;

    // 1. Calm pre-pitch waiting stays peacefully silent (zero organ music, zero mechanical claps).
    for (int t = 0; t < 200; t++) {
        f = crowd_and_sound_tick(&crowd, &ss, &match, &quiet, EVENT_NONE);
        ASSERT_EQ(0, f.trigger_count, "calm waiting emits zero rhythmic/music clutter");
    }

    // 2. A free walk offered is no ruling: the crowd waits for the walker to be ruled safe on his base.
    match.offers.free_walk = 1;
    f = crowd_and_sound_tick(&crowd, &ss, &match, &quiet, EVENT_NONE);
    ASSERT_EQ(0, f.trigger_count, "a free walk on offer is not applauded");
    match.offers.free_walk = 0;

    // Every round heard is a round the stands clap, for exactly as long as its recording lasts.
    const TickFacts reached = {.verdicts = {.reached_base_safely = true}};
    f = crowd_and_sound_tick(&crowd, &ss, &match, &reached, EVENT_NONE);
    ASSERT_NOT_NULL(find_trigger(&f, SOUND_CLIP_APPLAUSE_SHORT), "an ehtiminen is applauded politely");
    int clapped_ticks = 0;
    for (int t = 0; t < APPLAUSE_POLITE_TICKS + 20; t++) {
        clapped_ticks += crowd_applause_envelope(&crowd.applause, 0.0f) > 0.0f;
        f = crowd_and_sound_tick(&crowd, &ss, &match, &quiet, EVENT_NONE);
        ASSERT_TRUE(find_trigger(&f, SOUND_CLIP_APPLAUSE_SHORT) == NULL, "and heard once");
    }
    ASSERT(clapped_ticks > 90 && clapped_ticks <= APPLAUSE_POLITE_TICKS, "seen for as long as it is heard");

    // 3. Scoring moments are cheered, more fully the more they mean.
    f = crowd_and_sound_tick(&crowd, &ss, &match, &reached, EVENT_RUN_SCORED);
    const SoundTrigger* run_app = find_trigger(&f, SOUND_CLIP_APPLAUSE);
    ASSERT_NOT_NULL(run_app, "run scored is cheered");
    const float run_gain = run_app->gain;
    ASSERT_TRUE(run_gain > 0.66f, "a run with the neutrals joining exceeds the original single-run gain");
    ASSERT_TRUE(find_trigger(&f, SOUND_CLIP_APPLAUSE_SHORT) == NULL, "one round at a time, not a polite one beside it");
    f = crowd_and_sound_tick(&crowd, &ss, &match, &quiet, EVENT_TWO_RUNS_SCORED);
    const SoundTrigger* two_app = find_trigger(&f, SOUND_CLIP_APPLAUSE);
    ASSERT_NOT_NULL(two_app, "kunnari / two runs is cheered");
    const float two_gain = two_app->gain;
    ASSERT_TRUE(two_gain > run_gain, "two runs / kunnari more fully than a single run");
    f = crowd_and_sound_tick(&crowd, &ss, &match, &quiet, EVENT_DECISIVE_RUN);
    const SoundTrigger* dec_app = find_trigger(&f, SOUND_CLIP_APPLAUSE);
    ASSERT_NOT_NULL(dec_app, "the decisive run is cheered");
    ASSERT_EQ(0, whistles_in(&f), "what the screen announces is no whistle: the verdicts alone blow it");
    ASSERT_TRUE(dec_app->gain > two_gain, "the decisive run most fully of all");

    // 4. Leaving match stops ringing applause cleanly.
    SoundscapeInput leave_in = {.in_match = false, .paused = false};
    SoundscapeFrame leave_f = soundscape_step(&ss, &leave_in);
    ASSERT_TRUE(leave_f.stop_crowd, "leaving match stops ringing applause cleanly");

    return TEST_PASSED;
}

static float applause_gain(SoundscapeInput input)
{
    SoundscapeState ss;
    soundscape_init(&ss, 7u);
    const SoundscapeFrame frame = soundscape_step(&ss, &input);
    const SoundClipKind clip =
        (input.applause.kind == APPLAUSE_CHEER) ? SOUND_CLIP_APPLAUSE : SOUND_CLIP_APPLAUSE_SHORT;
    const SoundTrigger* trigger = find_trigger(&frame, clip);
    return trigger != NULL ? trigger->gain : 0.0f;
}

int test_soundscape_applause_reflects_turnout(void)
{
    const float strength = 0.80f;
    SoundscapeInput in = {
        .in_match = true,
        .audience = TEST_AUDIENCE,
        .applause = {.kind = APPLAUSE_POLITE, .strength = strength, .side = -1.0f},
    };
    const float away_polite = applause_gain(in);
    in.applause.side = 1.0f;
    const float home_polite = applause_gain(in);
    ASSERT_FLOAT_EQ(strength, home_polite, 0.0001f, "home-only applause stays at the original gain");
    ASSERT_TRUE(
        away_polite < home_polite && away_polite > strength * 0.90f,
        "away-only applause is slightly quieter than home-only applause"
    );

    in.applause.side = 0.0f;
    const float supporters_polite = applause_gain(in);
    ASSERT_TRUE(supporters_polite > home_polite, "both groups together are louder than the home supporters alone");

    in.applause.kind = APPLAUSE_CHEER;
    const float full_cheer = applause_gain(in);
    ASSERT_TRUE(full_cheer > supporters_polite, "neutrals sit out even a shared polite round");
    in.applause.side = -1.0f;
    const float away_cheer = applause_gain(in);
    in.applause.side = 1.0f;
    const float home_cheer = applause_gain(in);
    ASSERT_TRUE(away_cheer > strength && home_cheer > strength, "either side with neutrals beats the original gain");
    ASSERT_TRUE(full_cheer > home_cheer && home_cheer > away_cheer, "more clappers make the same event louder");

    in.in_match = false;
    in.crowd_on_stage = true;
    ASSERT_FLOAT_EQ(home_cheer, applause_gain(in), 0.0001f, "celebrations outside the match use the same mix");

    in.audience = (CrowdAudience){.neutral = 100};
    in.applause.kind = APPLAUSE_POLITE;
    ASSERT_FLOAT_EQ(0.0f, applause_gain(in), 0.0001f, "no clapping spectators means no recording");
    return TEST_PASSED;
}
