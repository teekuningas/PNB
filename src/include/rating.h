#ifndef RATING_H
#define RATING_H

// A player's speed and power are ratings from 1 to 5, and everything a body does is stated at the middle of the scale
// with a step for each rating away from it. This is how far away: -2 to 2. A player nobody rated is a middling one.
static inline float rating_from_middle(int rating)
{
    if (rating <= 0) return 0.0f;
    return (float)((rating > 5 ? 5 : rating) - 3);
}

#endif /* RATING_H */
