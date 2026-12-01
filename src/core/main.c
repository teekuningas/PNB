/*
    Desktop GLFW host entry point.
    Owns window/context creation, HiDPI framebuffer resize & focus-loss callbacks, vsync +
    fallback frame pacing, and the desktop event loop. All game/app logic lives in app.c and
    all OpenGL calls live in render.c so other hosts (e.g. Emscripten/WASM) stay thin wrappers.
*/

#include <stdio.h>

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

#include "app.h"
#include "input.h"
#include "platform.h"
#include "render.h"
#include "version.h"

static AppContext app_context;

static void on_framebuffer_size(GLFWwindow* window, int width, int height)
{
    (void)window;
    app_on_resize(&app_context, width, height);
}

static void on_window_focus(GLFWwindow* window, int focused)
{
    (void)window;
    if (focused == GLFW_FALSE) {
        app_on_focus_lost(&app_context);
    }
}

static void poll_glfw_input(StateInfo* state_info, void* user_data)
{
    GLFWwindow* window = user_data;
    update_input(state_info, window);
}

static GLFWwindow* create_glfw_window(int fullscreen, int samples, int* out_refresh_rate)
{
    GLFWmonitor* monitor = glfwGetPrimaryMonitor();
    const GLFWvidmode* mode = (monitor != NULL) ? glfwGetVideoMode(monitor) : NULL;

    int mon_w = (mode != NULL && mode->width > 0) ? mode->width : 1280;
    int mon_h = (mode != NULL && mode->height > 0) ? mode->height : 720;
    *out_refresh_rate = (mode != NULL && mode->refreshRate > 0) ? mode->refreshRate : 60;

    glfwDefaultWindowHints();
    glfwWindowHint(GLFW_SAMPLES, samples);
    glfwWindowHint(GLFW_RESIZABLE, fullscreen ? GLFW_FALSE : GLFW_TRUE);
    if (fullscreen) {
        glfwWindowHint(GLFW_DECORATED, GLFW_FALSE);
    }

    int width = fullscreen ? mon_w : (int)(mon_w * 0.75);
    int height = fullscreen ? mon_h : (int)(mon_h * 0.75);
    GLFWwindow* window = glfwCreateWindow(width, height, PNB_WINDOW_TITLE, fullscreen ? monitor : NULL, NULL);
    return window;
}

static int init_desktop_window(GLFWwindow** out_window, int fullscreen, int* out_fb_w, int* out_fb_h, int* out_hz)
{
    if (!glfwInit()) {
        fprintf(stderr, "Failed to initialize GLFW\n");
        return -1;
    }

    // Prefer 4x MSAA, falling back to 0 samples on older OpenGL 2.1 GPUs or software renderers.
    GLFWwindow* window = create_glfw_window(fullscreen, 4, out_hz);
    if (window == NULL) {
        window = create_glfw_window(fullscreen, 0, out_hz);
    }
    if (window == NULL) {
        fprintf(stderr, "Failed to open GLFW window\n");
        glfwTerminate();
        return -1;
    }

    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);

    glfwGetFramebufferSize(window, out_fb_w, out_fb_h);
    glfwSetFramebufferSizeCallback(window, on_framebuffer_size);
    glfwSetWindowFocusCallback(window, on_window_focus);

    if (render_init() != 0) {
        fprintf(stderr, "Failed to initialize render backend\n");
        glfwDestroyWindow(window);
        glfwTerminate();
        return -1;
    }

    *out_window = window;
    return 0;
}

int main(int argc, char* argv[])
{
    AppConfig config;
    app_parse_args(argc, argv, &config);

    GLFWwindow* window = NULL;
    int fb_width = 0;
    int fb_height = 0;
    int refresh_rate = 60;
    if (init_desktop_window(&window, config.fullscreen, &fb_width, &fb_height, &refresh_rate) != 0) {
        return -1;
    }

    if (app_init_core(&app_context, &config, fb_width, fb_height) != 0) {
        app_shutdown(&app_context);
        render_shutdown();
        glfwDestroyWindow(window);
        glfwTerminate();
        return -1;
    }

    // Present the loading screen before eager-loading all 3D game meshes.
    app_draw_loading(&app_context);
    glfwSwapBuffers(window);

    if (app_init_game(&app_context, &config) != 0) {
        app_shutdown(&app_context);
        render_shutdown();
        glfwDestroyWindow(window);
        glfwTerminate();
        return -1;
    }

    // Primary frame pacing is hardware vsync (glfwSwapInterval(1)). When a driver overrides vsync off
    // or under software rendering, sleep just under the refresh period so CPU/GPU do not busy-spin
    // while still waking ahead of vblank whenever vsync is active.
    const double min_frame_sec = 1.0 / ((double)refresh_rate * 1.15);

    int running = 1;
    while (running && !glfwWindowShouldClose(window)) {
        double frame_start = glfwGetTime();
        unsigned int now_ms = (unsigned int)(frame_start * 1000.0);

        int rendered = 0;
        running = app_step_frame(&app_context, now_ms, poll_glfw_input, window, &rendered);
        if (rendered) {
            glfwSwapBuffers(window);
        }

        glfwPollEvents();

        double elapsed = glfwGetTime() - frame_start;
        if (elapsed < min_frame_sec) {
            unsigned int sleep_ms = (unsigned int)((min_frame_sec - elapsed) * 1000.0);
            if (sleep_ms > 0) {
                platform_sleep_ms(sleep_ms);
            }
        }
    }

    int shutdown_result = app_shutdown(&app_context);
    render_shutdown();
    glfwDestroyWindow(window);
    glfwTerminate();

    return (shutdown_result == 0) ? 0 : -1;
}
