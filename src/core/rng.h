#ifndef RNG_H
#define RNG_H

// Deterministic random number generator
// Returns a random integer in range [0, max-1]
// Pass the same seed to get the same sequence
int seeded_rand(unsigned int* seed, int max);

// Shuffle an array of indices in place.
void rng_shuffle(unsigned int* seed, int* indices, int count);

// A reproducible stream for detail derived from a fixed value, without consuming a parent draw.
unsigned int rng_derive(unsigned int value);

// Derive an independent child seed from a parent stream, advancing the parent.
// Used to give the engine and each controller their own stream from one master seed:
// the streams stay reproducible from that master, but never share draws.
unsigned int rng_split(unsigned int* seed);

#endif /* RNG_H */
