#ifndef AWAITS_FORMATIONS_H
#define AWAITS_FORMATIONS_H

// A known gap, kept in sight. Formations, the lawful judge (§20/§36, 2-out priority), tick-based hand scatter,
// and true low pitches brought Hard-vs-Hard scoring below real pesäpallo (~2-3 runs/match; Master ~4.7)
// because runners still start without Slice 7's deep leads (kärkkyminen) and pitchers face no Slice 6 matala
// risk or imperfect pitch reading. Never a weaker fielder or wider band — Slices 6 and 7 come next.
//
// While this is 1, the tests that know the real scoring expect it to be missed, and fail as soon as it is met:
// then set it to 0, and when it has stayed there, delete this file.
#define SCORING_AWAITS_FORMATIONS 1

#endif /* AWAITS_FORMATIONS_H */
