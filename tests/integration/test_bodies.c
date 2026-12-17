#include "test_bodies.h"
#include <stddef.h>
#include "body_load.h"

const BodyData* test_bodies(void)
{
    static BodyData bodies;
    static int state = 0; // 0 unread, 1 read, -1 unreadable
    if (state == 0) state = (body_data_load(&bodies, BODY_DATA_DIRECTORY) == 0) ? 1 : -1;
    return (state == 1) ? &bodies : NULL;
}
