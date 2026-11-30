#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "loadobj.h"

#define MAX_LINE 255

static int seek_to_object(FILE* objfile, const char* objectname);

int load_obj(const char* path, const char* objectname, MeshObject* meshObj)
{
    char line[MAX_LINE] = {0};
    char param[2] = {0, 0};
    int bNoNormals = 0;
    unsigned int uFaceCount = 0;
    unsigned int uPositionCount = 0;
    unsigned int uNormalCount = 0;
    unsigned int uTexCoordCount = 0;

    int* uFaceList = NULL;
    float* fPositionIndex = NULL;
    float* fNormalIndex = NULL;
    float* fColorIndex = NULL;
    float* fTexCoordIndex = NULL;

    unsigned int vcnt = 0;
    unsigned int vncnt = 0;
    unsigned int vtcnt = 0;
    unsigned int fcnt = 0;

    memset(meshObj, 0, sizeof(*meshObj));

    FILE* objfile = fopen(path, "rb");
    if (objfile == NULL) {
        return OBJ_FILE_OPEN_FAILED;
    }

    if (objectname != NULL && seek_to_object(objfile, objectname) != 0) {
        fclose(objfile);
        return OBJ_NAME_NOT_FOUND;
    }

    while (fgets(line, MAX_LINE, objfile) != NULL) {
        param[0] = 0;
        param[1] = 0;
        sscanf(line, "%c%c", &param[0], &param[1]);
        if (objectname != NULL && param[0] == 'o') {
            break;
        }
        switch (param[0]) {
        case 'v':
            switch (param[1]) {
            case ' ':
                uPositionCount++;
                break;
            case 'n':
                uNormalCount++;
                break;
            case 't':
                uTexCoordCount++;
                break;
            }
            break;
        case 'f':
            uFaceCount++;
            break;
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

    uFaceList = (int*)malloc(sizeof(int) * 3 * 4 * uFaceCount);
    fPositionIndex = (float*)malloc(sizeof(float) * 3 * uPositionCount);

    if (uNormalCount == 0) {
        bNoNormals = 1;
        fNormalIndex = (float*)malloc(sizeof(float) * 3);
        if (fNormalIndex != NULL) {
            fNormalIndex[0] = 0.0f;
            fNormalIndex[1] = 0.0f;
            fNormalIndex[2] = 1.0f;
        }
    } else {
        fNormalIndex = (float*)malloc(sizeof(float) * 3 * uNormalCount);
    }

    fColorIndex = (float*)malloc(sizeof(float) * 3);
    if (fColorIndex != NULL) {
        fColorIndex[0] = 1.0f;
        fColorIndex[1] = 1.0f;
        fColorIndex[2] = 1.0f;
    }

    unsigned int alloc_tex_coords = (uTexCoordCount > 0) ? uTexCoordCount : 1;
    fTexCoordIndex = (float*)calloc(alloc_tex_coords * 2, sizeof(float));

    if (uFaceList == NULL || fPositionIndex == NULL || fNormalIndex == NULL || fColorIndex == NULL ||
        fTexCoordIndex == NULL) {
        free(uFaceList);
        free(fPositionIndex);
        free(fNormalIndex);
        free(fColorIndex);
        free(fTexCoordIndex);
        fclose(objfile);
        return OBJ_ALLOCATE_FAILED;
    }

    rewind(objfile);
    if (objectname != NULL && seek_to_object(objfile, objectname) != 0) {
        free(uFaceList);
        free(fPositionIndex);
        free(fNormalIndex);
        free(fColorIndex);
        free(fTexCoordIndex);
        fclose(objfile);
        return OBJ_NAME_NOT_FOUND;
    }

    while (fgets(line, MAX_LINE, objfile) != NULL) {
        param[0] = 0;
        param[1] = 0;
        sscanf(line, "%c%c", &param[0], &param[1]);

        if (objectname != NULL && param[0] == 'o') {
            break;
        }
        if (param[0] == 's') {
            continue;
        }

        switch (param[0]) {
        case 'v':
            switch (param[1]) {
            case ' ':
                sscanf(
                    line, "v %f %f %f", &fPositionIndex[vcnt + 0], &fPositionIndex[vcnt + 1], &fPositionIndex[vcnt + 2]
                );
                vcnt += 3;
                break;
            case 'n':
                sscanf(
                    line, "vn %f %f %f", &fNormalIndex[vncnt + 0], &fNormalIndex[vncnt + 1], &fNormalIndex[vncnt + 2]
                );
                vncnt += 3;
                break;
            case 't':
                sscanf(line, "vt %f %f", &fTexCoordIndex[vtcnt + 0], &fTexCoordIndex[vtcnt + 1]);
                vtcnt += 2;
                break;
            }
            break;
        case 'f':
            if (bNoNormals) {
                sscanf(
                    line, "f %d//%d %d//%d %d//%d", &uFaceList[fcnt + 0], &uFaceList[fcnt + 3], &uFaceList[fcnt + 4],
                    &uFaceList[fcnt + 7], &uFaceList[fcnt + 8], &uFaceList[fcnt + 11]
                );
                uFaceList[fcnt + 1] = 0;
                uFaceList[fcnt + 2] = 0;
                uFaceList[fcnt + 5] = 0;
                uFaceList[fcnt + 6] = 0;
                uFaceList[fcnt + 9] = 0;
                uFaceList[fcnt + 10] = 0;
            } else {
                sscanf(
                    line, "f %d/%d/%d %d/%d/%d %d/%d/%d", &uFaceList[fcnt + 0], &uFaceList[fcnt + 3],
                    &uFaceList[fcnt + 1], &uFaceList[fcnt + 4], &uFaceList[fcnt + 7], &uFaceList[fcnt + 5],
                    &uFaceList[fcnt + 8], &uFaceList[fcnt + 11], &uFaceList[fcnt + 9]
                );
                uFaceList[fcnt + 2] = 0;
                uFaceList[fcnt + 6] = 0;
                uFaceList[fcnt + 10] = 0;

                uFaceList[fcnt + 1]--;
                uFaceList[fcnt + 5]--;
                uFaceList[fcnt + 9]--;
            }

            uFaceList[fcnt + 0]--;
            uFaceList[fcnt + 3]--;
            uFaceList[fcnt + 4]--;
            uFaceList[fcnt + 7]--;
            uFaceList[fcnt + 8]--;
            uFaceList[fcnt + 11]--;

            fcnt += 12;
            break;
        }
    }

    meshObj->face_count = uFaceCount;
    meshObj->face_list = uFaceList;
    meshObj->positions = fPositionIndex;
    meshObj->normals = fNormalIndex;
    meshObj->colors = fColorIndex;
    meshObj->tex_coords = fTexCoordIndex;
    meshObj->tex_coord_count = alloc_tex_coords;
    meshObj->position_count = uPositionCount;
    meshObj->normal_count = bNoNormals ? 1 : uNormalCount;
    meshObj->color_count = 1;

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
    free(mesh->colors);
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
