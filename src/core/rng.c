#include "rng.h"
#include <stddef.h>

// One step of the linear congruential generator.
// Same constants as glibc's rand() for consistency.
static void lcg_step(unsigned int* seed)
{
    *seed = (*seed * 1103515245 + 12345) & 0x7fffffff;
}

int seeded_rand(unsigned int* seed, int max)
{
    if (seed == NULL || max <= 0) return 0;

    lcg_step(seed);

    // Return value in range [0, max-1]
    return (*seed >> 16) % max;
}

void rng_shuffle(unsigned int* seed, int* indices, int count)
{
    for (int i = count - 1; i > 0; i--) {
        int j = seeded_rand(seed, i + 1);
        int tmp = indices[i];
        indices[i] = indices[j];
        indices[j] = tmp;
    }
}

unsigned int rng_derive(unsigned int s)
{
    // Handing the child the parent's raw state would not actually split anything: two LCG
    // states one step apart generate the SAME sequence, merely offset by one draw. So the
    // state is bit-mixed (an xor-shift/multiply finalizer) before it becomes a child seed,
    // which decorrelates parent from child and each child from its siblings.
    s ^= s >> 15;
    s *= 2246822519u;
    s ^= s >> 13;
    s *= 3266489917u;
    s ^= s >> 16;

    // Keep children inside the LCG's 31-bit state space.
    return s & 0x7fffffff;
}

unsigned int rng_split(unsigned int* seed)
{
    if (seed == NULL) return 0;
    lcg_step(seed);
    return rng_derive(*seed);
}
