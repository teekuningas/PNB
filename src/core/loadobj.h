#ifndef LOADOBJ_H
#define LOADOBJ_H

#define OBJ_NO_ERROR 0
#define OBJ_FILE_OPEN_FAILED 1
#define OBJ_NAME_NOT_FOUND 3
#define OBJ_FACE_TYPE_UNSUPPORTED 4
#define OBJ_TOO_FEW_VERTICES 6
#define OBJ_TOO_FEW_FACES 8
#define OBJ_ALLOCATE_FAILED 9

typedef struct _MeshObject {
    unsigned int face_count;
    int* face_list; // 12 ints per triangle: 3 vertices x {pos, normal, unused, texcoord} (0-based)
    unsigned int position_count;
    unsigned int normal_count;
    unsigned int tex_coord_count;

    float* positions;
    float* normals;
    float* tex_coords;
} MeshObject;

int load_obj(const char* filename, const char* objectname, MeshObject* meshObj);
void clean_mesh(MeshObject* mesh);

#endif /* LOADOBJ_H */
