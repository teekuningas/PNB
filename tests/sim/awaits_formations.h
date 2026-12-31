#ifndef AWAITS_FORMATIONS_H
#define AWAITS_FORMATIONS_H

// A known gap, kept in sight: the Season scores the matches nobody plays by a model fitted to Easy, and this tier plays
// Hard. Hard's inning rate (0.32 against 0.42) and period scaling now sit within tolerance, while a home-run contest
// still brings nearly twice what the model says (1.93 against 1.00). It is fitted again once Slice 6 and Slice 8 land.
// Never a weaker fielder or a wider band.
//
// While this is 1, the calibration test expects the model to be missed, and fails as soon as it is met: then set it to
// 0, and when it has stayed there, delete this file.
#define SCORING_AWAITS_FORMATIONS 1

#endif /* AWAITS_FORMATIONS_H */
