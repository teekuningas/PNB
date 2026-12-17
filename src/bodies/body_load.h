#ifndef BODY_LOAD_H
#define BODY_LOAD_H

// Reading the players' bodies from the files tools/bodies/bake.py writes (data/bodies/).

#include "body.h"

// Where the game reads the bodies from, relative to its data root.
#define BODY_DATA_DIRECTORY "data/bodies"

// Read the rig, every piece and every clip from `directory`. 0 on success; on any failure nothing is kept, a line
// naming the file is printed, and -1 is returned.
int body_data_load(BodyData* data, const char* directory);

void body_data_free(BodyData* data);

#endif
