/*
    A host that plays a tour on a frozen clock at any screen size and saves exactly what the screen shows.

        screen_matrix --surface WxH@RATIO[/L,T,R,B] [--touch] --script TOUR --out DIR [GAME_ARGS...]

    The surface is what a real host would report: a framebuffer of WxH pixels, RATIO of which make one reference pixel
    (2.625 for a Pixel 9a's CSS pixel), and what the device covers at the left, top, right and bottom, in those. The game
    never asks which device it is on, so any phone, tablet or desktop is one surface away; --touch keeps the touch deck
    out, as a hand on a phone would. Time advances exactly one tick a frame and the random stream has a fixed seed, so
    the same tour gives the same pictures, pixel for pixel, on any run: two builds can be compared frame by frame.

    TOUR is play.sh's language: `key`, `hold`, `wait` and `shot NAME [SCREEN]`, and one of its own: `tap LABEL`
    presses the control that says LABEL with a finger, wherever this screen's layout put it, so one tour visits the
    same screens at every size. `type`, `click` and `record` belong to a live window and are refused. Each shot is saved
    as DIR/NAME.ppm, and DIR/audit.tsv gains a line: the shot, how many texts it drew and the smallest, then how many
    targets (buttons, tabs, list rows) and the smallest side of one, each in units and in reference pixels, and whether
    the screen was held in the hand. tools/visual/matrix.sh runs it.
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <GL/glew.h>
#include <GLFW/glfw3.h>

#include "app.h"
#include "font.h"
#include "pointer.h"
#include "render.h"
#include "ui_draw.h"
#include "version.h"

#define MATRIX_TICK_MS 20u
// play.sh holds a key for 80 ms and rests 120 ms after it; a screen that waits for its name gets five seconds.
#define MATRIX_KEY_DOWN_TICKS 4
#define MATRIX_KEY_UP_TICKS 6
#define MATRIX_SCREEN_WAIT_TICKS 250
// play.sh lets the game settle for two seconds before its tour begins; so does the matrix, or the first shot would come
// before the first frame.
#define MATRIX_SETTLE_TICKS 100

typedef struct {
    GLFWwindow* window;
    int touch;
    ScreenSurface surface;
    AppContext app;
    unsigned int now_ms;
    unsigned char keys_down[PHYS_KEY_COUNT];
    PhysicalKey pressed; // the key that went down since the last poll, latched as a window's key callback does
    PointerContacts fingers;
} Matrix;

static Matrix matrix;

static void poll_script(HostInput* input, const HostInputRequest* request, void* user_data)
{
    (void)request;
    Matrix* m = user_data;
    input->keyboard_present = 1;
    input->fullscreen = m->touch ? FULLSCREEN_ON : FULLSCREEN_NONE;
    memcpy(input->keys_down, m->keys_down, sizeof(input->keys_down));
    if (m->pressed != PHYS_KEY_NONE) {
        raw_input_push_key(&input->text, m->pressed);
        m->pressed = PHYS_KEY_NONE;
    }
    input->fingers = pointer_contacts_take(&m->fingers);
}

// One tick, then the frame drawn at its end.
static int step(Matrix* m)
{
    m->now_ms += MATRIX_TICK_MS;
    int rendered = 0;
    const int running = app_step_frame(&m->app, m->now_ms, poll_script, m, &rendered);
    glfwPollEvents();
    return running;
}

static int steps(Matrix* m, int ticks)
{
    for (int i = 0; i < ticks; i++) {
        if (!step(m)) return 0;
    }
    return 1;
}

static PhysicalKey key_named(const char* name)
{
    static const struct {
        const char* name;
        PhysicalKey key;
    } KEYS[] = {
        {"Return", PHYS_KEY_ENTER}, {"Escape", PHYS_KEY_ESCAPE}, {"Up", PHYS_KEY_UP},          {"Down", PHYS_KEY_DOWN},
        {"Left", PHYS_KEY_LEFT},    {"Right", PHYS_KEY_RIGHT},   {"period", PHYS_KEY_PERIOD}, {"comma", PHYS_KEY_COMMA},
    };
    for (size_t i = 0; i < sizeof(KEYS) / sizeof(KEYS[0]); i++) {
        if (strcmp(KEYS[i].name, name) == 0) return KEYS[i].key;
    }
    return PHYS_KEY_NONE;
}

static int save_ppm(const Matrix* m, const char* dir, const char* name)
{
    const ScreenGeometry screen = screen_geometry(m->surface);
    const size_t size = (size_t)m->surface.width_px * (size_t)m->surface.height_px * 3u;
    unsigned char* rgb = malloc(size);
    if (!rgb || render_read_rgb(&screen, rgb) != 0) {
        free(rgb);
        return -1;
    }
    char path[1024];
    snprintf(path, sizeof(path), "%s/%s.ppm", dir, name);
    FILE* f = fopen(path, "wb");
    int failed = f == NULL;
    if (f) {
        fprintf(f, "P6\n%d %d\n255\n", m->surface.width_px, m->surface.height_px);
        failed = fwrite(rgb, 1, size, f) != size;
        failed |= fclose(f) != 0;
    }
    free(rgb);
    return failed ? -1 : 0;
}

// Where everything in the picture was drawn, for tools/visual/matrix_audit.py to find what runs off it or over what:
// DIR/geometry.tsv gains the picture's frame and safe part, every text with its clip, and every control.
static void put_words(FILE* f, const char* words)
{
    for (const char* c = words; *c; c++) fputc((*c == '\t' || *c == '\n') ? ' ' : *c, f);
    fputc('\n', f);
}

static int save_geometry(
    const char* dir, const char* name, const AppHostView* view, const TextAudit* text, const UiTargetAudit* targets
)
{
    char path[1024];
    snprintf(path, sizeof(path), "%s/geometry.tsv", dir);
    FILE* f = fopen(path, "a");
    if (!f) return -1;
    fprintf(f, "%s\tframe\t%.1f\t%.1f\t%.1f\t%.1f\t\t\t\t\t\n", name, view->frame.x, view->frame.y, view->frame.w,
            view->frame.h);
    fprintf(f, "%s\tsafe\t%.1f\t%.1f\t%.1f\t%.1f\t\t\t\t\t\n", name, view->safe.x, view->safe.y, view->safe.w,
            view->safe.h);
    for (int i = 0; i < text->listed; i++) {
        const TextAuditBox* b = &text->boxes[i];
        fprintf(f, "%s\ttext\t%.1f\t%.1f\t%.1f\t%.1f\t", name, b->x0, b->y0, b->x1 - b->x0, b->y1 - b->y0);
        if (b->clipped) {
            fprintf(f, "%.1f\t%.1f\t%.1f\t%.1f\t", b->clip_x, b->clip_y, b->clip_w, b->clip_h);
        } else {
            fprintf(f, "\t\t\t\t");
        }
        put_words(f, b->words);
    }
    for (int i = 0; i < targets->listed; i++) {
        const UiAuditedControl* c = &targets->controls[i];
        fprintf(f, "%s\tcontrol\t%.1f\t%.1f\t%.1f\t%.1f\t\t\t\t\t", name, c->rect.x, c->rect.y, c->rect.w, c->rect.h);
        put_words(f, c->label);
    }
    return fclose(f) == 0 ? 0 : -1;
}

// A shot that names its screen waits for it, as play.sh does, and fails when it never comes.
static int shot(Matrix* m, const char* dir, const char* name, const char* screen)
{
    if (screen[0] != '\0') {
        char want[128];
        snprintf(want, sizeof(want), "PNB: %s", screen);
        int ticks = 0;
        while (strcmp(app_host_view(&m->app).screen_title, want) != 0) {
            if (ticks++ >= MATRIX_SCREEN_WAIT_TICKS || !step(m)) {
                fprintf(
                    stderr, "screen_matrix: expected '%s', found '%s'\n", want, app_host_view(&m->app).screen_title
                );
                return -1;
            }
        }
    }
    if (save_ppm(m, dir, name) != 0) {
        fprintf(stderr, "screen_matrix: could not save %s/%s.ppm\n", dir, name);
        return -1;
    }
    // The picture's smallest text, in virtual units and in reference pixels: how big it looks.
    char path[1024];
    snprintf(path, sizeof(path), "%s/audit.tsv", dir);
    FILE* audit = fopen(path, "a");
    if (!audit) return -1;
    const TextAudit* text = font_audit();
    const UiTargetAudit* targets = ui_target_audit();
    const AppHostView view = app_host_view(&m->app);
    const float per_unit = view.reference_per_unit;
    fprintf(
        audit, "%s\t%d\t%.1f\t%.1f\t%d\t%.1f\t%.1f\t%s\t%d\t%s\n", name, text->drawn, text->smallest,
        text->smallest * per_unit, targets->drawn, targets->smallest, targets->smallest * per_unit,
        m->touch ? "touch" : "mouse", text->cut, text->first_cut
    );
    if (fclose(audit) != 0) return -1;
    return save_geometry(dir, name, &view, text, targets);
}

// The control that says one of `labels`, "Sarja|Season": one tour then plays in either language.
static int find_target(const char* labels, UiRect* out)
{
    char all[256];
    snprintf(all, sizeof(all), "%s", labels);
    for (char* at = all; at != NULL;) {
        char* bar = strchr(at, '|');
        if (bar) *bar = '\0';
        if (ui_target_find(at, out)) return 1;
        at = bar ? bar + 1 : NULL;
    }
    return 0;
}

// A finger on the control that says `label` in the last frame drawn, held as long as a key, then lifted.
static int tap(Matrix* m, const char* label)
{
    UiRect r;
    if (!find_target(label, &r)) {
        fprintf(stderr, "screen_matrix: nothing says '%s' on '%s'\n", label, app_host_view(&m->app).screen_title);
        return -1;
    }
    float x = 0.0f;
    float y = 0.0f;
    app_frame_to_point(&m->app, r.x + r.w * 0.5f, r.y + r.h * 0.5f, &x, &y);
    pointer_contact_press(&m->fingers, 1, x, y);
    if (!steps(m, MATRIX_KEY_DOWN_TICKS)) return -1;
    pointer_contact_release(&m->fingers, 1, x, y);
    return steps(m, MATRIX_KEY_UP_TICKS) ? 0 : -1;
}

static int play_line(Matrix* m, char* line, const char* dir)
{
    char* hash = strchr(line, '#');
    if (hash) *hash = '\0';
    char* cmd = strtok(line, " \t\r\n");
    if (!cmd) return 0;

    if (strcmp(cmd, "key") == 0) {
        for (char* name = strtok(NULL, " \t\r\n"); name; name = strtok(NULL, " \t\r\n")) {
            const PhysicalKey key = key_named(name);
            if (key == PHYS_KEY_NONE) {
                fprintf(stderr, "screen_matrix: unknown key '%s'\n", name);
                return -1;
            }
            m->keys_down[key] = 1;
            m->pressed = key;
            if (!steps(m, MATRIX_KEY_DOWN_TICKS)) return -1;
            m->keys_down[key] = 0;
            if (!steps(m, MATRIX_KEY_UP_TICKS)) return -1;
        }
        return 0;
    }
    if (strcmp(cmd, "hold") == 0) {
        const char* name = strtok(NULL, " \t\r\n");
        const char* secs = strtok(NULL, " \t\r\n");
        const PhysicalKey key = name ? key_named(name) : PHYS_KEY_NONE;
        if (key == PHYS_KEY_NONE || !secs) return -1;
        m->keys_down[key] = 1;
        m->pressed = key;
        const int ok = steps(m, (int)(atof(secs) * 50.0 + 0.5));
        m->keys_down[key] = 0;
        return ok ? 0 : -1;
    }
    if (strcmp(cmd, "tap") == 0) {
        char* label = strtok(NULL, "\r\n");
        while (label && (*label == ' ' || *label == '\t')) label++;
        return (label && *label) ? tap(m, label) : -1;
    }
    if (strcmp(cmd, "wait") == 0) {
        const char* secs = strtok(NULL, " \t\r\n");
        return (secs && steps(m, (int)(atof(secs) * 50.0 + 0.5))) ? 0 : -1;
    }
    if (strcmp(cmd, "shot") == 0) {
        const char* name = strtok(NULL, " \t\r\n");
        const char* screen = strtok(NULL, " \t\r\n");
        return name ? shot(m, dir, name, screen ? screen : "") : -1;
    }
    fprintf(stderr, "screen_matrix: '%s' needs a live window; use play.sh\n", cmd);
    return -1;
}

static int parse_surface(const char* text, ScreenSurface* out)
{
    ScreenInsets* in = &out->unsafe;
    const int read = sscanf(text, "%dx%d@%f/%f,%f,%f,%f", &out->width_px, &out->height_px, &out->px_per_reference,
                            &in->left, &in->top, &in->right, &in->bottom);
    return (read == 3 || read == 7) &&
                   out->width_px > 0 && out->height_px > 0 && out->px_per_reference > 0.0f
               ? 0
               : -1;
}

int main(int argc, char* argv[])
{
    ScreenSurface surface = {0};
    const char* script = NULL;
    int touch = 0;
    const char* out = NULL;
    // The game's own arguments, after ours, with the defaults a reproducible picture needs first.
    char* game_argv[64] = {argv[0], "--windowed", "--no-sound", "--no-debug-state", "--seed", "1"};
    int game_argc = 6;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--surface") == 0 && i + 1 < argc) {
            if (parse_surface(argv[++i], &surface) != 0) {
                fprintf(stderr, "screen_matrix: a surface is WxH@RATIO[/L,T,R,B], such as 2424x1080@2.625/40,0,0,0\n");
                return 2;
            }
        } else if (strcmp(argv[i], "--touch") == 0) {
            touch = 1;
        } else if (strcmp(argv[i], "--script") == 0 && i + 1 < argc) {
            script = argv[++i];
        } else if (strcmp(argv[i], "--out") == 0 && i + 1 < argc) {
            out = argv[++i];
        } else if (game_argc < (int)(sizeof(game_argv) / sizeof(game_argv[0]))) {
            game_argv[game_argc++] = argv[i];
        }
    }
    if (surface.width_px == 0 || !script || !out) {
        fprintf(stderr, "usage: screen_matrix --surface WxH@RATIO --script TOUR --out DIR [GAME_ARGS...]\n");
        return 2;
    }
    FILE* tour = fopen(script, "r");
    if (!tour) {
        fprintf(stderr, "screen_matrix: cannot read %s\n", script);
        return 2;
    }

    AppConfig config;
    app_parse_args(game_argc, game_argv, &config);
    config.deck_use = touch ? DECK_ALWAYS : DECK_NEVER;
    config.disable_resume = 1;

    if (!glfwInit()) return 1;
    glfwWindowHint(GLFW_STENCIL_BITS, 8);
    glfwWindowHint(GLFW_RESIZABLE, GLFW_FALSE);
    matrix.window = glfwCreateWindow(surface.width_px, surface.height_px, PNB_WINDOW_TITLE, NULL, NULL);
    if (!matrix.window) {
        glfwTerminate();
        return 1;
    }
    glfwMakeContextCurrent(matrix.window);
    int fb_w = 0;
    int fb_h = 0;
    glfwGetFramebufferSize(matrix.window, &fb_w, &fb_h);
    if (fb_w != surface.width_px || fb_h != surface.height_px) {
        fprintf(stderr, "screen_matrix: asked for %dx%d, got %dx%d; is the display large enough?\n",
                surface.width_px, surface.height_px, fb_w, fb_h);
        glfwTerminate();
        return 1;
    }
    if (render_init() != 0 || app_init_core(&matrix.app, &config, surface) != 0 ||
        app_init_game(&matrix.app, &config) != 0) {
        glfwTerminate();
        return 1;
    }

    matrix.surface = surface;
    matrix.touch = touch;
    int failed = !steps(&matrix, MATRIX_SETTLE_TICKS);
    char line[512];
    while (!failed && fgets(line, sizeof(line), tour)) {
        failed = play_line(&matrix, line, out) != 0;
    }
    fclose(tour);

    app_shutdown(&matrix.app);
    render_shutdown();
    glfwDestroyWindow(matrix.window);
    glfwTerminate();
    return failed ? 1 : 0;
}
