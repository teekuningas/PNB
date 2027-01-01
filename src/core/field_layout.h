#ifndef FIELD_LAYOUT_H
#define FIELD_LAYOUT_H

#include <stdbool.h>
#include "field.h"

/**
 * @brief Initializes the default Finnish summer ballpark ArenaGeometry (perimeter walls,
 *        coarse outer obstacles, and scenic lake footprint).
 */
void field_init_arena(ArenaGeometry* arena);

/**
 * @brief Initializes the field positions with standard Pesäpallo field dimensions
 *        and populates positions->arena via field_init_arena.
 *
 * It does NOT depend on the global StateInfo, only the pure FieldPositions struct.
 */
void field_init_positions(FieldPositions* positions);

/**
 * @brief Where a fielder stands to guard or receive a throw at `base`: a place on the field, independent of any
 *        fielder's formation post.
 */
Vector3D field_base_guard_point(const FieldPositions* field, BaseID base);

/**
 * @brief Where a runner stands/stops inside `base` (first/second/third_base_run, or home_run_point).
 */
Vector3D field_base_run_point(const FieldPositions* field, BaseID base);

/**
 * @brief Does somebody standing at (x, z) touch this base? The one answer to "on the base", for the law, the fielders
 *        and the controllers alike: the shape that is drawn on the field, and a foot's reach round it (§15).
 */
bool base_touched(const FieldPositions* field, BaseID base, float x, float z);

/**
 * @brief §14: does a batting player (runner/batter) standing at (x, z) touch `base`? Field bases use the drawn base
 *        shape + foot reach (same as §15); home base (`BASE_HOME` / `BASE_HOME_SCORED`) includes the 7 m suoja-alue.
 */
bool runner_touches_base(const FieldPositions* field, BaseID base, float x, float z);

/**
 * @brief How far somebody at `from` has to walk towards `inside`, a point on the base, before he touches the base.
 */
float metres_to_base(const FieldPositions* field, BaseID base, Vector3D from, Vector3D inside);

/**
 * @brief How far a runner at `from` has to run towards `inside`, a point inside `base`, before he touches `base` (§14).
 */
float metres_to_runner_base(const FieldPositions* field, BaseID base, Vector3D from, Vector3D inside);

typedef struct {
    Vector3D position;
    Vector3D facing;
} FieldFigure;

FieldFigure field_toss_captain(int side);
FieldFigure field_toss_referee(void);

/**
 * @brief Where roster slot `slot` of twelve stands in a voittorinki, the winners' ring, as an offset from its
 *        centre (home plate): a step and a half apart, facing in. The match's end and the champions' ceremony
 *        stand the same ring.
 */
Vector3D field_voittorinki_offset(int slot);

/**
 * @brief Where roster slot `slot` of twelve sits in his team's dugout, as an offset from its anchor: two rows of six
 *        inside the shelter, the back row half a column over, so whoever walks to it passes between the front row's
 *        spots, never through one. Every walk to a dugout and the champions' ceremony use the same spots.
 */
Vector3D field_dugout_offset(int slot);

/**
 * @brief Returns 1 if (x, z) lies strictly inside (or on) every arena wall inset by `inset`, else 0.
 */
int arena_point_inside(const ArenaGeometry* arena, float x, float z, float inset);

/**
 * @brief Projects (point.x, point.z) onto the convex arena interior inset by `inset`. Preserves point.y.
 */
Vector3D arena_clamp_point(const ArenaGeometry* arena, Vector3D point, float inset);

/**
 * @brief Tests the shoreline against the point or a square of half-width `margin` around it.
 */
int arena_point_in_lake(const ArenaLake* lake, float x, float z, float margin);

void field_init_lake(ArenaLake* lake);
Vector3D arena_lake_shore_vertex(const ArenaLake* lake, int sample, int far_shore);
int arena_lake_surface_height(const ArenaLake* lake, float x, float z, float* height);

/**
 * @brief Pure 3D slab test: returns 1 if segment [a, b] intersects oriented box `box`, else 0.
 */
int arena_segment_hits_box(Vector3D a, Vector3D b, ArenaBox box);

/**
 * @brief Where a heading runs out of playable arena.
 *
 * The point at which a ray leaving `from` along (dirX, dirZ) reaches the edge of the area a fielder
 * may stand in — the arena perimeter walls, inset by FENCE_OFFSET, which is the same boundary the
 * movement update constrains fielders against.
 *
 * A degenerate heading, or one that only leads further outside the arena, yields `from` itself.
 */
Vector3D field_boundary_point_along(const ArenaGeometry* arena, const Vector3D* from, float dirX, float dirZ);

#endif // FIELD_LAYOUT_H
