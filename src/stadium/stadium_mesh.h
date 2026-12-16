#ifndef STADIUM_MESH_H
#define STADIUM_MESH_H

// Pure, GL-free procedural low-poly mesh builders for the Finnish stadium, ground, crisp field lines,
// far countryside (forest, lake, wooden church), flags, scoreboard face, and GPU-animated crowd.
// Callers destroy returned MeshObjects via clean_mesh() and crowd buffers via free().

#include "field.h"
#include "loadobj.h"
#include "render.h"
#include "stadium_layout.h"

int stadium_build_sand_mesh(MeshObject* out);
int stadium_build_grass_mesh(MeshObject* out);
int stadium_build_field_lines_mesh(const FieldPositions* field, MeshObject* out);
int stadium_build_architecture_mesh(MeshObject* out);
int stadium_build_shadow_casters_mesh(MeshObject* out);
int stadium_build_landscape_mesh(MeshObject* out);
int stadium_build_scoreboard_face_mesh(MeshObject* out);
int stadium_build_flag_mesh(MeshObject* out);
// The championship trophy: a gold cup on a two-tier dark timber plinth, standing on the origin.
int stadium_build_trophy_mesh(MeshObject* out);

// Build one contiguous vertex array for all seated spectators (zero CPU animation work per frame).
// Caller owns *out_verts and must free() it. Returns 0 on success, -1 on allocation failure.
int stadium_build_crowd_vertices(
    const StadiumSeat* seats, int seat_count, RenderCrowdVertex** out_verts, int* out_vertex_count
);

#endif /* STADIUM_MESH_H */
