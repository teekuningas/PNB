#include "test_helpers.h"
#include <math.h>
#include "crowd.h"

// The crowd claps in rounds: one begins on each ruling that is applauded, lasts as long as its recording, is clapped
// by the glad side's supporters, never stutters into a second round, and a won match is celebrated round after round.

static CrowdApplause tick_crowd(CrowdMood* crowd, const TickFacts* facts, GameEventType said, int batting_slot)
{
    const CrowdMoodInput in = {.facts = facts, .announcement = said, .batting_team_slot = batting_slot};
    crowd_mood_after_tick(crowd, &in);
    return crowd->applause;
}

int test_crowd_claps_a_round_for_each_ruling(void)
{
    const TickFacts quiet = {0};
    const TickFacts reached = {.verdicts = {.reached_base_safely = true}};
    CrowdMood crowd;
    crowd_mood_init(&crowd);

    for (int t = 0; t < 100; t++) {
        ASSERT_EQ(APPLAUSE_NONE, tick_crowd(&crowd, &quiet, EVENT_NONE, 0).kind, "between rulings the stands watch");
    }

    // A run is cheered by the batting side's supporters, for exactly as long as the cheer's recording.
    CrowdApplause a = tick_crowd(&crowd, &quiet, EVENT_RUN_SCORED, 1);
    ASSERT(crowd_applause_begins(&a), "a run begins a round");
    ASSERT_EQ(APPLAUSE_CHEER, a.kind, "a run is cheered");
    ASSERT_TRUE(a.side < -0.99f, "by the away side's supporters when the away side bats");
    int ticks = 1;
    while (tick_crowd(&crowd, &quiet, EVENT_NONE, 1).kind == APPLAUSE_CHEER) {
        ASSERT(!crowd_applause_begins(&crowd.applause), "a round begins once");
        ticks++;
    }
    ASSERT_EQ(APPLAUSE_CHEER_TICKS, ticks, "and lasts as long as the cheer's recording");

    // An out is applauded politely, by the fielders' supporters.
    a = tick_crowd(&crowd, &quiet, EVENT_OUT, 0);
    ASSERT_EQ(APPLAUSE_POLITE, a.kind, "an out is applauded politely");
    ASSERT_TRUE(a.side < -0.99f, "by the fielding side's supporters");
    for (int t = 0; t < APPLAUSE_POLITE_TICKS; t++)
        tick_crowd(&crowd, &quiet, EVENT_NONE, 0);
    ASSERT_EQ(APPLAUSE_NONE, crowd.applause.kind, "a polite round ends with its recording");

    // The captain who wins the hutunkeitto is greeted politely by his side's supporters.
    for (int t = 0; t < APPLAUSE_POLITE_TICKS; t++)
        tick_crowd(&crowd, &quiet, EVENT_NONE, 0);
    crowd_mood_after_tick(&crowd, &(CrowdMoodInput){.hutunkeitto_winner_side = -1.0f});
    ASSERT(crowd_applause_begins(&crowd.applause), "the hutunkeitto's winner is greeted");
    ASSERT_TRUE(crowd.applause.kind == APPLAUSE_POLITE && crowd.applause.side < -0.99f, "politely, by his supporters");
    for (int t = 0; t < APPLAUSE_POLITE_TICKS; t++)
        tick_crowd(&crowd, &quiet, EVENT_NONE, 0);

    // A runner safe on a base, however he got there, is applauded politely by his side's supporters.
    a = tick_crowd(&crowd, &reached, EVENT_NONE, 0);
    ASSERT(crowd_applause_begins(&a) && a.kind == APPLAUSE_POLITE, "an ehtiminen is applauded politely");
    ASSERT_TRUE(a.side > 0.99f, "by the batting side's supporters");
    return TEST_PASSED;
}

int test_crowd_never_stutters_into_a_second_round(void)
{
    const TickFacts quiet = {0};
    const TickFacts reached = {.verdicts = {.reached_base_safely = true}};
    CrowdMood crowd;
    crowd_mood_init(&crowd);

    tick_crowd(&crowd, &reached, EVENT_NONE, 0);
    const CrowdApplause again = tick_crowd(&crowd, &reached, EVENT_NONE, 0);
    ASSERT(!crowd_applause_begins(&again), "a second runner safe a tick later is part of the same round");
    for (int t = 0; t < 50; t++)
        tick_crowd(&crowd, &quiet, EVENT_NONE, 0);
    ASSERT(crowd_applause_begins(&(CrowdApplause){0}) == false, "no round is a round that never begins");
    const CrowdApplause later = tick_crowd(&crowd, &reached, EVENT_NONE, 0);
    ASSERT(crowd_applause_begins(&later), "after a lull, the next runner safe is applauded");

    // A cheer is never cut short by a polite round: a runner safe while a run is cheered is part of the cheer.
    tick_crowd(&crowd, &quiet, EVENT_RUN_SCORED, 0);
    for (int t = 0; t < 60; t++)
        tick_crowd(&crowd, &quiet, EVENT_NONE, 0);
    const CrowdApplause during = tick_crowd(&crowd, &reached, EVENT_NONE, 0);
    ASSERT_EQ(APPLAUSE_CHEER, during.kind, "the cheer goes on");
    ASSERT(!crowd_applause_begins(&during), "with no polite round begun over it");

    // A ruling that is applauded begins its own round even over one still sounding, and the clapping never dips.
    float before = crowd_applause_envelope(&crowd.applause, 0.0f);
    tick_crowd(&crowd, &quiet, EVENT_OUT, 0);
    ASSERT(crowd_applause_begins(&crowd.applause), "the out begins its round");
    for (float sub = 0.0f; sub < 8.0f; sub += 0.5f) {
        const int whole = (int)sub;
        CrowdApplause probe = crowd.applause;
        probe.ticks = whole;
        const float now = crowd_applause_envelope(&probe, sub - (float)whole);
        ASSERT(now >= 0.6f * before, "rising under the round it replaces, the clapping never drops away");
    }
    return TEST_PASSED;
}

int test_crowd_applause_swells_and_fades_with_its_recording(void)
{
    const CrowdApplause cheer = {.kind = APPLAUSE_CHEER, .strength = 0.8f, .side = 1.0f};
    CrowdApplause at = cheer;
    ASSERT_TRUE(crowd_applause_envelope(&at, 0.0f) < 0.05f, "a cheer swells from nothing");
    at.ticks = 100;
    ASSERT_TRUE(crowd_applause_envelope(&at, 0.0f) > 0.99f, "is full at two seconds");
    at.ticks = 230;
    const float fading = crowd_applause_envelope(&at, 0.0f);
    ASSERT_TRUE(fading > 0.1f && fading < 0.9f, "fades from four seconds");
    at.ticks = APPLAUSE_CHEER_TICKS - 1;
    ASSERT_TRUE(crowd_applause_envelope(&at, 0.0f) < 0.02f, "and is gone as its recording ends");
    const CrowdApplause none = {0};
    ASSERT_TRUE(crowd_applause_envelope(&none, 0.5f) == 0.0f, "no round, no clapping");
    return TEST_PASSED;
}

int test_crowd_celebrates_a_won_match_round_after_round(void)
{
    const TickFacts quiet = {0};
    CrowdMood crowd;
    crowd_mood_init(&crowd);
    int rounds = 0;
    float quietest = 1.0f;
    for (int tick = 1; tick <= 640; tick++) {
        const CrowdMoodInput in = {
            .facts = &quiet,
            .announcement = (tick == 1) ? EVENT_MATCH_ENDING : EVENT_NONE,
            .batting_team_slot = 0,
            .winner_bias = -1.0f,
            .celebration_ticks = tick,
        };
        crowd_mood_after_tick(&crowd, &in);
        rounds += crowd_applause_begins(&crowd.applause);
        ASSERT_EQ(APPLAUSE_CHEER, crowd.applause.kind, "the ground is on its feet all through the celebration");
        ASSERT_TRUE(crowd.applause.side < -0.99f, "the winners' supporters cheering, though the losers batted last");
        if (tick > 20) quietest = fminf(quietest, crowd_applause_envelope(&crowd.applause, 0.0f));

        // The champions' ceremony keeps no crowd of its own: its clock alone gives the same round.
        const CrowdApplause from_clock = crowd_applause_of_celebration(tick, -1.0f);
        ASSERT_EQ(crowd.applause.ticks, from_clock.ticks, "a celebration's round is its clock's");
    }
    ASSERT_EQ(4, rounds, "a round on the deciding tick, and another each time the last begins to fade");
    ASSERT_TRUE(quietest > 0.6f, "so the clapping never falls away between rounds");
    return TEST_PASSED;
}

int test_crowd_claps_the_taputus_and_hushes_for_a_pitch(void)
{
    const TickFacts quiet = {0};
    const TickFacts hit = {.bat_met_ball = true};
    CrowdMood third_only;
    CrowdMood ajolahto;
    crowd_mood_init(&third_only);
    crowd_mood_init(&ajolahto);
    const CrowdMoodInput in_third = {.facts = &quiet, .batting_team_slot = 1, .scoring_threat = 1};
    const CrowdMoodInput in_ajo = {.facts = &quiet, .batting_team_slot = 1, .scoring_threat = 1, .ajolahto = 1};
    for (int i = 0; i < 40; i++) {
        crowd_mood_after_tick(&third_only, &in_third);
        crowd_mood_after_tick(&ajolahto, &in_ajo);
    }
    ASSERT_TRUE(third_only.taputus > 0.45f && third_only.taputus < 0.70f, "a runner on third draws a steady taputus");
    ASSERT_TRUE(third_only.taputus_side < -0.99f, "from the batting side's supporters");
    ASSERT_TRUE(ajolahto.taputus > third_only.taputus + 0.25f, "§40 ajolähtö lifts it to the whole stand");
    ASSERT_EQ(APPLAUSE_NONE, third_only.applause.kind, "a taputus is no round of applause");

    const CrowdMoodInput in_hush = {.facts = &quiet, .batting_team_slot = 1, .scoring_threat = 1, .pitch_hush = 1};
    for (int i = 0; i < 12; i++)
        crowd_mood_after_tick(&ajolahto, &in_hush);
    ASSERT_TRUE(ajolahto.hush > 0.85f, "the windup hushes the stands");
    const CrowdMoodInput in_contact = {.facts = &hit, .batting_team_slot = 1, .pitch_hush = 1};
    crowd_mood_after_tick(&ajolahto, &in_contact);
    ASSERT_TRUE(ajolahto.hush < 0.75f, "contact breaks the hush");

    const CrowdMoodInput in_calm = {.facts = &quiet, .batting_team_slot = 1};
    for (int i = 0; i < 300; i++)
        crowd_mood_after_tick(&ajolahto, &in_calm);
    ASSERT_TRUE(ajolahto.taputus < 0.05f, "the taputus fades when the threat is gone");
    ASSERT_TRUE(ajolahto.clock_seconds > 6.0f, "the crowd's clock runs with the ticks");
    return TEST_PASSED;
}
