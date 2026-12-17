#include "body_load.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define BODY_LINE 1024

static const char* const CLIP_NAMES[BODY_CLIP_COUNT] = {
    [BODY_CLIP_STAND_BARE] = "stand_bare", [BODY_CLIP_WALK_BARE] = "walk_bare",
    [BODY_CLIP_RUN_BARE] = "run_bare",     [BODY_CLIP_STAND_GLOVE] = "stand_glove",
    [BODY_CLIP_STAND_BALL] = "stand_ball", [BODY_CLIP_WALK_GLOVE] = "walk_glove",
    [BODY_CLIP_WALK_BALL] = "walk_ball",   [BODY_CLIP_RUN_GLOVE] = "run_glove",
    [BODY_CLIP_RUN_BALL] = "run_ball",     [BODY_CLIP_PITCH_DOWN] = "pitch_down",
    [BODY_CLIP_PITCH_UP] = "pitch_up",     [BODY_CLIP_PITCH_FINISH] = "pitch_finish",
    [BODY_CLIP_THROW_LOAD] = "throw_load", [BODY_CLIP_THROW_RELEASE] = "throw_release",
    [BODY_CLIP_READY] = "ready",           [BODY_CLIP_SIDESTEP] = "sidestep",
    [BODY_CLIP_SWING] = "swing",           [BODY_CLIP_BUNT] = "bunt",
    [BODY_CLIP_WITHDRAW] = "withdraw",     [BODY_CLIP_CHEER] = "cheer",
};

static const char* const PIECE_NAMES[BODY_PIECE_COUNT] = {"body", "glove", "bat"};

const char* body_clip_name(BodyClipId clip)
{
    return (clip >= 0 && clip < BODY_CLIP_COUNT) ? CLIP_NAMES[clip] : "";
}

static FILE* open_in(const char* directory, const char* name)
{
    char path[512];
    snprintf(path, sizeof(path), "%s/%s", directory, name);
    FILE* file = fopen(path, "rb");
    if (file == NULL) fprintf(stderr, "body_data_load: cannot open %s\n", path);
    return file;
}

// The rig's 4x4s are written row by row; Mat4 keeps them column by column.
static Mat4 rows_to_mat4(const float rows[16])
{
    Mat4 m;
    for (int r = 0; r < 4; r++)
        for (int c = 0; c < 4; c++)
            m.m[c * 4 + r] = rows[r * 4 + c];
    return m;
}

static int load_rig(Rig* rig, const char* directory)
{
    FILE* file = open_in(directory, "rig.txt");
    if (file == NULL) return -1;
    char line[BODY_LINE];
    rig->bone_count = 0;
    while (fgets(line, sizeof(line), file) != NULL) {
        if (strncmp(line, "bone ", 5) != 0) continue;
        if (rig->bone_count >= BODY_MAX_BONES) {
            fclose(file);
            fprintf(stderr, "body_data_load: rig.txt has more bones than the game's %d\n", BODY_MAX_BONES);
            return -1;
        }
        RigBone* bone = &rig->bones[rig->bone_count];
        float rows[16];
        const int read = sscanf(
            line, "bone %31s %d %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f", bone->name, &bone->parent, &rows[0],
            &rows[1], &rows[2], &rows[3], &rows[4], &rows[5], &rows[6], &rows[7], &rows[8], &rows[9], &rows[10],
            &rows[11], &rows[12], &rows[13], &rows[14], &rows[15]
        );
        if (read != 18 || bone->parent >= rig->bone_count) {
            fclose(file);
            fprintf(stderr, "body_data_load: a bone of rig.txt cannot be read\n");
            return -1;
        }
        bone->rest = rows_to_mat4(rows);
        rig->bone_count++;
    }
    fclose(file);
    return (rig->bone_count > 0) ? 0 : -1;
}

static int count_lines(FILE* file, char tag)
{
    char line[BODY_LINE];
    int n = 0;
    rewind(file);
    while (fgets(line, sizeof(line), file) != NULL)
        n += (line[0] == tag && line[1] == ' ');
    rewind(file);
    return n;
}

// One influence list from the text after a point's place: how many bones, then each bone and its weight.
static int read_influences(const char* text, int bone_count, BodyInfluences* out)
{
    int used = 0;
    if (sscanf(text, "%d%n", &out->count, &used) != 1 || out->count < 0 || out->count > BODY_MAX_INFLUENCES) return -1;
    text += used;
    for (int i = 0; i < out->count; i++) {
        if (sscanf(text, "%d %f%n", &out->bone[i], &out->weight[i], &used) != 2) return -1;
        if (out->bone[i] < 0 || out->bone[i] >= bone_count) return -1;
        text += used;
    }
    return 0;
}

static int load_piece(BodyPiece* piece, const char* directory, const char* name, int bone_count)
{
    char file_name[64];
    snprintf(file_name, sizeof(file_name), "%s.txt", name);
    FILE* file = open_in(directory, file_name);
    if (file == NULL) return -1;
    piece->point_count = count_lines(file, 'p');
    piece->corner_count = count_lines(file, 'c');
    piece->triangle_count = count_lines(file, 't');
    piece->rest_points = calloc((size_t)piece->point_count, sizeof(Vector3D));
    piece->influences = calloc((size_t)piece->point_count, sizeof(BodyInfluences));
    piece->corners = calloc((size_t)piece->corner_count, sizeof(BodyCorner));
    piece->triangles = calloc((size_t)piece->triangle_count * 3u, sizeof(unsigned short));
    int ok =
        piece->rest_points && piece->influences && piece->corners && piece->triangles && piece->corner_count <= 65535;
    char line[BODY_LINE];
    int points = 0, corners = 0, triangles = 0;
    while (ok && fgets(line, sizeof(line), file) != NULL) {
        if (line[0] == 'p' && line[1] == ' ') {
            Vector3D* p = &piece->rest_points[points];
            int used = 0;
            ok = sscanf(line, "p %f %f %f%n", &p->x, &p->y, &p->z, &used) == 3 &&
                 read_influences(line + used, bone_count, &piece->influences[points]) == 0;
            points++;
        } else if (line[0] == 'c' && line[1] == ' ') {
            BodyCorner* c = &piece->corners[corners++];
            ok = sscanf(line, "c %d %f %f", &c->point, &c->uv[0], &c->uv[1]) == 3 && c->point >= 0 &&
                 c->point < piece->point_count;
        } else if (line[0] == 't' && line[1] == ' ') {
            int a, b, c;
            ok = sscanf(line, "t %d %d %d", &a, &b, &c) == 3 && a >= 0 && b >= 0 && c >= 0 && a < piece->corner_count &&
                 b < piece->corner_count && c < piece->corner_count;
            if (ok) {
                piece->triangles[triangles * 3 + 0] = (unsigned short)a;
                piece->triangles[triangles * 3 + 1] = (unsigned short)b;
                piece->triangles[triangles * 3 + 2] = (unsigned short)c;
            }
            triangles++;
        }
    }
    fclose(file);
    if (!ok) fprintf(stderr, "body_data_load: %s cannot be read\n", file_name);
    return ok ? 0 : -1;
}

static int load_clip(BodyClip* clip, const char* directory, const char* name, int bone_count)
{
    char file_name[96];
    snprintf(file_name, sizeof(file_name), "clips/%s.txt", name);
    FILE* file = open_in(directory, file_name);
    if (file == NULL) return -1;
    char line[BODY_LINE];
    char dress[16] = "";
    int loops = 0;
    int ok = 0;
    while (fgets(line, sizeof(line), file) != NULL) {
        char named[BODY_NAME_LENGTH];
        if (sscanf(line, "clip %31s frames %d loop %d dress %15s", named, &clip->frame_count, &loops, dress) == 4) {
            ok = strcmp(named, name) == 0 && clip->frame_count > 0;
            break;
        }
    }
    clip->loops = loops != 0;
    if (ok) {
        clip->frames = calloc((size_t)clip->frame_count * (size_t)bone_count, sizeof(BoneMove));
        ok = clip->frames != NULL;
    }
    int moves = 0;
    const int expected = ok ? clip->frame_count * bone_count : 0;
    while (ok && moves < expected && fgets(line, sizeof(line), file) != NULL) {
        if (line[0] != 'b' || line[1] != ' ') continue;
        BoneMove* m = &clip->frames[moves++];
        ok = sscanf(
                 line, "b %f %f %f %f %f %f %f %f %f %f", &m->location[0], &m->location[1], &m->location[2],
                 &m->rotation[0], &m->rotation[1], &m->rotation[2], &m->rotation[3], &m->scale[0], &m->scale[1],
                 &m->scale[2]
             ) == 10;
    }
    fclose(file);
    ok = ok && moves == expected;
    if (!ok) fprintf(stderr, "body_data_load: %s cannot be read\n", file_name);
    return ok ? 0 : -1;
}

int body_data_load(BodyData* data, const char* directory)
{
    memset(data, 0, sizeof(*data));
    int ok = load_rig(&data->rig, directory) == 0;
    for (int i = 0; ok && i < BODY_PIECE_COUNT; i++)
        ok = load_piece(&data->pieces[i], directory, PIECE_NAMES[i], data->rig.bone_count) == 0;
    for (int i = 0; ok && i < BODY_CLIP_COUNT; i++)
        ok = load_clip(&data->clips[i], directory, CLIP_NAMES[i], data->rig.bone_count) == 0;
    if (!ok) {
        body_data_free(data);
        return -1;
    }
    return 0;
}

void body_data_free(BodyData* data)
{
    for (int i = 0; i < BODY_PIECE_COUNT; i++) {
        free(data->pieces[i].rest_points);
        free(data->pieces[i].influences);
        free(data->pieces[i].corners);
        free(data->pieces[i].triangles);
    }
    for (int i = 0; i < BODY_CLIP_COUNT; i++)
        free(data->clips[i].frames);
    memset(data, 0, sizeof(*data));
}
