#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "loadobj.h"

#define MAX_LINE 255

static int seek_to_object(FILE* objfile, const char* objectname);

static int parse_face_line(const char* line, int out[12])
{
    int p0 = 0, p1 = 0, p2 = 0;
    int t0 = 1, t1 = 1, t2 = 1;
    int n0 = 1, n1 = 1, n2 = 1;

    if (sscanf(line, "f %d/%d/%d %d/%d/%d %d/%d/%d", &p0, &t0, &n0, &p1, &t1, &n1, &p2, &t2, &n2) == 9) {
        // v/vt/vn
    } else if (sscanf(line, "f %d//%d %d//%d %d//%d", &p0, &n0, &p1, &n1, &p2, &n2) == 6) {
        // v//vn (default texcoord 0)
    } else if (sscanf(line, "f %d/%d %d/%d %d/%d", &p0, &t0, &p1, &t1, &p2, &t2) == 6) {
        // v/vt (default normal 0)
    } else if (sscanf(line, "f %d %d %d", &p0, &p1, &p2) == 3) {
        // v only (default normal 0, texcoord 0)
    } else {
        return 0;
    }

    out[0] = p0 - 1;
    out[1] = n0 - 1;
    out[2] = 0;
    out[3] = t0 - 1;
    out[4] = p1 - 1;
    out[5] = n1 - 1;
    out[6] = 0;
    out[7] = t1 - 1;
    out[8] = p2 - 1;
    out[9] = n2 - 1;
    out[10] = 0;
    out[11] = t2 - 1;
    return 1;
}

int load_obj(const char* path, const char* objectname, MeshObject* meshObj)
{
    if (meshObj == NULL) {
        return OBJ_FILE_OPEN_FAILED;
    }
    memset(meshObj, 0, sizeof(*meshObj));
    if (path == NULL) {
        return OBJ_FILE_OPEN_FAILED;
    }

    char line[MAX_LINE] = {0};
    int bNoNormals = 0;
    unsigned int uFaceCount = 0;
    unsigned int uPositionCount = 0;
    unsigned int uNormalCount = 0;
    unsigned int uTexCoordCount = 0;

    int* uFaceList = NULL;
    float* fPositionIndex = NULL;
    float* fNormalIndex = NULL;
    float* fTexCoordIndex = NULL;

    unsigned int vcnt = 0;
    unsigned int vncnt = 0;
    unsigned int vtcnt = 0;
    unsigned int fcnt = 0;

    FILE* objfile = fopen(path, "rb");
    if (objfile == NULL) {
        return OBJ_FILE_OPEN_FAILED;
    }

    if (objectname != NULL && seek_to_object(objfile, objectname) != 0) {
        fclose(objfile);
        return OBJ_NAME_NOT_FOUND;
    }

    while (fgets(line, MAX_LINE, objfile) != NULL) {
        if (objectname != NULL && line[0] == 'o' && (line[1] == ' ' || line[1] == '\t')) {
            break;
        }
        if (line[0] == 'v') {
            if (line[1] == ' ') {
                uPositionCount++;
            } else if (line[1] == 'n' && line[2] == ' ') {
                uNormalCount++;
            } else if (line[1] == 't' && line[2] == ' ') {
                uTexCoordCount++;
            }
        } else if (line[0] == 'f' && line[1] == ' ') {
            uFaceCount++;
        }
    }

    if (uFaceCount == 0) {
        fclose(objfile);
        return OBJ_TOO_FEW_FACES;
    }
    if (uPositionCount == 0) {
        fclose(objfile);
        return OBJ_TOO_FEW_VERTICES;
    }
    if (uFaceCount > (unsigned int)(INT_MAX / 12) || uPositionCount > (unsigned int)(INT_MAX / 3) ||
        uNormalCount > (unsigned int)(INT_MAX / 3) || uTexCoordCount > (unsigned int)(INT_MAX / 2)) {
        fclose(objfile);
        return OBJ_ALLOCATE_FAILED;
    }

    uFaceList = (int*)calloc((size_t)uFaceCount * 12u, sizeof(int));
    fPositionIndex = (float*)calloc((size_t)uPositionCount * 3u, sizeof(float));

    if (uNormalCount == 0) {
        bNoNormals = 1;
        fNormalIndex = (float*)calloc(3u, sizeof(float));
        if (fNormalIndex != NULL) {
            fNormalIndex[2] = 1.0f;
        }
    } else {
        fNormalIndex = (float*)calloc((size_t)uNormalCount * 3u, sizeof(float));
    }

    unsigned int alloc_tex_coords = (uTexCoordCount > 0) ? uTexCoordCount : 1;
    fTexCoordIndex = (float*)calloc((size_t)alloc_tex_coords * 2u, sizeof(float));

    if (uFaceList == NULL || fPositionIndex == NULL || fNormalIndex == NULL || fTexCoordIndex == NULL) {
        free(uFaceList);
        free(fPositionIndex);
        free(fNormalIndex);
        free(fTexCoordIndex);
        fclose(objfile);
        return OBJ_ALLOCATE_FAILED;
    }

    rewind(objfile);
    if (objectname != NULL && seek_to_object(objfile, objectname) != 0) {
        free(uFaceList);
        free(fPositionIndex);
        free(fNormalIndex);
        free(fTexCoordIndex);
        fclose(objfile);
        return OBJ_NAME_NOT_FOUND;
    }

    while (fgets(line, MAX_LINE, objfile) != NULL) {
        if (objectname != NULL && line[0] == 'o' && (line[1] == ' ' || line[1] == '\t')) {
            break;
        }
        if (line[0] == 's') {
            continue;
        }

        if (line[0] == 'v') {
            if (line[1] == ' ' && vcnt < uPositionCount) {
                (void)sscanf(
                    line, "v %f %f %f", &fPositionIndex[vcnt * 3 + 0], &fPositionIndex[vcnt * 3 + 1],
                    &fPositionIndex[vcnt * 3 + 2]
                );
                vcnt++;
            } else if (line[1] == 'n' && line[2] == ' ' && !bNoNormals && vncnt < uNormalCount) {
                (void)sscanf(
                    line, "vn %f %f %f", &fNormalIndex[vncnt * 3 + 0], &fNormalIndex[vncnt * 3 + 1],
                    &fNormalIndex[vncnt * 3 + 2]
                );
                vncnt++;
            } else if (line[1] == 't' && line[2] == ' ' && vtcnt < uTexCoordCount) {
                (void)sscanf(line, "vt %f %f", &fTexCoordIndex[vtcnt * 2 + 0], &fTexCoordIndex[vtcnt * 2 + 1]);
                vtcnt++;
            }
        } else if (line[0] == 'f' && line[1] == ' ' && fcnt < uFaceCount) {
            if (!parse_face_line(line, &uFaceList[fcnt * 12])) {
                free(uFaceList);
                free(fPositionIndex);
                free(fNormalIndex);
                free(fTexCoordIndex);
                fclose(objfile);
                return OBJ_FACE_TYPE_UNSUPPORTED;
            }
            fcnt++;
        }
    }

    meshObj->face_count = fcnt;
    meshObj->face_list = uFaceList;
    meshObj->positions = fPositionIndex;
    meshObj->normals = fNormalIndex;
    meshObj->tex_coords = fTexCoordIndex;
    meshObj->tex_coord_count = alloc_tex_coords;
    meshObj->position_count = uPositionCount;
    meshObj->normal_count = bNoNormals ? 1 : uNormalCount;

    fclose(objfile);
    return OBJ_NO_ERROR;
}

void clean_mesh(MeshObject* mesh)
{
    if (mesh == NULL) {
        return;
    }
    free(mesh->face_list);
    free(mesh->positions);
    free(mesh->normals);
    free(mesh->tex_coords);
    memset(mesh, 0, sizeof(*mesh));
}

static int seek_to_object(FILE* objfile, const char* objectname)
{
    char line[MAX_LINE] = {0};
    char name[MAX_LINE] = {0};
    char param = 0;

    while (fgets(line, MAX_LINE, objfile) != NULL) {
        param = 0;
        sscanf(line, "%c", &param);
        if (param != 'o') {
            continue;
        }
        name[0] = '\0';
        sscanf(line, "o %254s", name);
        if (strcmp(objectname, name) == 0) {
            return 0;
        }
    }
    return 1;
}
