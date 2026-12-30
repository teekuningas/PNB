#ifndef AWAITS_FORMATIONS_H
#define AWAITS_FORMATIONS_H

// A known gap, kept in sight. Formations, the lawful judge (§20/§36, 2-out priority), tick-based hand scatter,
// and true low pitches brought Hard-vs-Hard scoring below real pesäpallo (~1.4 runs/match; Master ~5.2)
// because runners still start without Slice 6's variable leads (kärkkyminen) and pitchers face no Slice 8 matala
// risk or imperfect pitch reading. Never a weaker fielder or wider band — Slices 6 and 8 close this gap.
//
// While this is 1, the tests that know the real scoring expect it to be missed, and fail as soon as it is met:
// then set it to 0, and when it has stayed there, delete this file.
#define SCORING_AWAITS_FORMATIONS 1

#endif /* AWAITS_FORMATIONS_H */
