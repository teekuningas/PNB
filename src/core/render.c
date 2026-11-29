#include <stdlib.h>
#include "display.h"
#include "render.h"

static void drawMesh(MeshObject* mesh)
{
    unsigned int i;

    glBegin(GL_TRIANGLES);
    for (i = 0; i < (mesh->face_count * 12); i += 4) {
        glTexCoord2fv(&(mesh->tex_coords)[2 * (mesh->face_list)[i + 3]]);
        glNormal3fv(&(mesh->normals)[3 * (mesh->face_list)[i + 1]]);
        glVertex3fv(&(mesh->positions)[3 * (mesh->face_list)[i]]);
    }
    glEnd();
}

void clean_mesh(MeshObject* mesh)
{
    if (mesh != NULL) {
        free(mesh->face_list);
        free(mesh->positions);
        free(mesh->normals);
        free(mesh->colors);
        free(mesh->tex_coords);
        free(mesh);
    }
}

void prepare_mesh(MeshObject* mesh, GLuint* displayList)
{
    *displayList = glGenLists(1);
    glNewList(*displayList, GL_COMPILE);
    drawMesh(mesh);
    glEndList();
}

void begin_3d_render(const RenderState* rs)
{
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    gluPerspective(45.0f, PERSPECTIVE_ASPECT_RATIO, 0.1f, 250.0f);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_LIGHTING);
    glEnable(GL_TEXTURE_2D);
}

void begin_2d_render(const RenderState* rs)
{
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glOrtho(0, VIRTUAL_WIDTH, VIRTUAL_HEIGHT, 0, -1, 1);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_LIGHTING);
    glEnable(GL_TEXTURE_2D);
}

// Draws a textured 2D quad.
void draw_texture_2d(GLuint texture, float x, float y, float width, float height)
{
    glBindTexture(GL_TEXTURE_2D, texture);
    glBegin(GL_QUADS);
    // Top-left
    glTexCoord2f(0.0f, 1.0f);
    glVertex2f(x, y);

    // Bottom-left
    glTexCoord2f(0.0f, 0.0f);
    glVertex2f(x, y + height);

    // Bottom-right
    glTexCoord2f(1.0f, 0.0f);
    glVertex2f(x + width, y + height);

    // Top-right
    glTexCoord2f(1.0f, 1.0f);
    glVertex2f(x + width, y);
    glEnd();
}
