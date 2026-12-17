#ifndef TEST_BODIES_H
#define TEST_BODIES_H

// The players' bodies for the tiers that drive the match screen: read once from data/bodies (tests run from the repo
// root) and kept for the whole run; NULL if they cannot be read.

#include "body.h"

const BodyData* test_bodies(void);

#endif
