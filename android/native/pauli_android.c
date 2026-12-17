#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <android/input.h>
#include <android/log.h>
#include <android/native_window.h>
#include <android_native_app_glue.h>

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "pauli_renderer.h"
#include "pauli_timing.h"

#define PAULI_LOG_TAG "PauliNative"
#define PAULI_LOG(...) __android_log_print(ANDROID_LOG_INFO, PAULI_LOG_TAG, __VA_ARGS__)

struct pauli_android_state {
    struct android_app *app;

    EGLDisplay display;
    EGLSurface surface;
    EGLContext context;

    int gles_major;
    int width;
    int height;

    bool renderer_started;
    bool redraw;
    int64_t native_entry_ns;
    int64_t latest_input_ns;
    int64_t input_received_ns;
};

static void pauli_stop_surface(struct pauli_android_state *state) {
    if (state->renderer_started) {
        pauli_renderer_touch_cancel();
        pauli_renderer_stop();
        state->renderer_started = false;
    }

    if (state->display != EGL_NO_DISPLAY) {
        eglMakeCurrent(
            state->display,
            EGL_NO_SURFACE,
            EGL_NO_SURFACE,
            EGL_NO_CONTEXT
        );

        if (state->context != EGL_NO_CONTEXT) {
            eglDestroyContext(state->display, state->context);
        }
        if (state->surface != EGL_NO_SURFACE) {
            eglDestroySurface(state->display, state->surface);
        }

        eglTerminate(state->display);
    }

    state->display = EGL_NO_DISPLAY;
    state->surface = EGL_NO_SURFACE;
    state->context = EGL_NO_CONTEXT;
    state->gles_major = 0;
    state->width = 0;
    state->height = 0;
    state->redraw = false;
    state->latest_input_ns = 0;
}

static bool pauli_choose_config(
    EGLDisplay display,
    int gles_major,
    EGLConfig *config
) {
    const EGLint renderable =
        gles_major >= 3 ? EGL_OPENGL_ES3_BIT_KHR : EGL_OPENGL_ES2_BIT;

    const EGLint attributes[] = {
        EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
        EGL_RENDERABLE_TYPE, renderable,
        EGL_RED_SIZE, 8,
        EGL_GREEN_SIZE, 8,
        EGL_BLUE_SIZE, 8,
        EGL_ALPHA_SIZE, 8,
        EGL_DEPTH_SIZE, 16,
        EGL_NONE
    };

    EGLint count = 0;
    return eglChooseConfig(display, attributes, config, 1, &count) == EGL_TRUE
        && count == 1;
}

static bool pauli_start_surface(struct pauli_android_state *state) {
    if (state->app->window == NULL) {
        return false;
    }

    pauli_stop_surface(state);

    state->display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (state->display == EGL_NO_DISPLAY) {
        return false;
    }

    if (eglInitialize(state->display, NULL, NULL) != EGL_TRUE) {
        pauli_stop_surface(state);
        return false;
    }

    if (eglBindAPI(EGL_OPENGL_ES_API) != EGL_TRUE) {
        pauli_stop_surface(state);
        return false;
    }

    EGLConfig config = NULL;
    int gles_major = 3;

    if (!pauli_choose_config(state->display, gles_major, &config)) {
        gles_major = 2;
        if (!pauli_choose_config(state->display, gles_major, &config)) {
            pauli_stop_surface(state);
            return false;
        }
    }

    EGLint native_format = 0;
    if (eglGetConfigAttrib(
            state->display,
            config,
            EGL_NATIVE_VISUAL_ID,
            &native_format
        ) != EGL_TRUE) {
        pauli_stop_surface(state);
        return false;
    }

    ANativeWindow_setBuffersGeometry(
        state->app->window,
        0,
        0,
        native_format
    );

    const EGLint context_attributes[] = {
        EGL_CONTEXT_CLIENT_VERSION, gles_major,
        EGL_NONE
    };

    state->context = eglCreateContext(
        state->display,
        config,
        EGL_NO_CONTEXT,
        context_attributes
    );
    if (state->context == EGL_NO_CONTEXT) {
        pauli_stop_surface(state);
        return false;
    }

    state->surface = eglCreateWindowSurface(
        state->display,
        config,
        state->app->window,
        NULL
    );
    if (state->surface == EGL_NO_SURFACE) {
        pauli_stop_surface(state);
        return false;
    }

    if (eglMakeCurrent(
            state->display,
            state->surface,
            state->surface,
            state->context
        ) != EGL_TRUE) {
        pauli_stop_surface(state);
        return false;
    }

    EGLint width = 0;
    EGLint height = 0;
    eglQuerySurface(state->display, state->surface, EGL_WIDTH, &width);
    eglQuerySurface(state->display, state->surface, EGL_HEIGHT, &height);

    state->gles_major = gles_major;
    state->width = width;
    state->height = height;

    if (!pauli_renderer_start(width, height, gles_major)) {
        pauli_stop_surface(state);
        return false;
    }

    state->renderer_started = true;
    state->redraw = true;
    PAULI_LOG("EGL surface ready: %dx%d GLES %d", width, height, gles_major);
    return true;
}

static void pauli_resize(struct pauli_android_state *state) {
    if (!state->renderer_started || state->surface == EGL_NO_SURFACE) {
        return;
    }

    EGLint width = 0;
    EGLint height = 0;
    eglQuerySurface(state->display, state->surface, EGL_WIDTH, &width);
    eglQuerySurface(state->display, state->surface, EGL_HEIGHT, &height);

    if (width > 0 && height > 0) {
        if (width != state->width || height != state->height) {
            pauli_renderer_touch_cancel();
        }
        state->width = width;
        state->height = height;
        pauli_renderer_resize(width, height);
        state->redraw = true;
    }
}

static void pauli_handle_command(struct android_app *app, int32_t command) {
    struct pauli_android_state *state =
        (struct pauli_android_state *)app->userData;

    switch (command) {
        case APP_CMD_INIT_WINDOW:
            (void)pauli_start_surface(state);
            break;

        case APP_CMD_TERM_WINDOW:
            pauli_stop_surface(state);
            break;

        case APP_CMD_WINDOW_RESIZED:
        case APP_CMD_CONFIG_CHANGED:
            pauli_resize(state);
            break;

        case APP_CMD_GAINED_FOCUS:
            state->redraw = true;
            break;

        case APP_CMD_LOST_FOCUS:
        case APP_CMD_PAUSE:
            pauli_renderer_touch_cancel();
            break;

        default:
            break;
    }
}

static void apply_touch_result(struct pauli_android_state *state,
                               enum pauli_touch_result result) {
    if (result == PAULI_IDLE) return;
    if (result == PAULI_TAP) {
        pauli_renderer_cycle_orbital();
        PAULI_LOG("tap: cycle orbital");
    } else {
        PAULI_LOG("drag: rotate");
    }
    state->redraw = true;
}

static enum pauli_touch_result move_finger(AInputEvent *event, float x, float y) {
    /* A batched move can leave the tap region and return before delivery. */
    bool rotated = false;
    const size_t count = AMotionEvent_getHistorySize(event);
    for (size_t index = 0; index < count; ++index) {
        const float previous_x = AMotionEvent_getHistoricalX(event, 0, index);
        const float previous_y = AMotionEvent_getHistoricalY(event, 0, index);
        if (pauli_renderer_touch_move(previous_x, previous_y) == PAULI_DRAG) {
            rotated = true;
        }
    }
    const enum pauli_touch_result latest = pauli_renderer_touch_move(x, y);
    return rotated ? PAULI_DRAG : latest;
}

static int32_t pauli_handle_input(struct android_app *app, AInputEvent *event) {
    struct pauli_android_state *state = (struct pauli_android_state *)app->userData;
    if (!state->renderer_started || AInputEvent_getType(event) != AINPUT_EVENT_TYPE_MOTION) {
        return 0;
    }

    const int32_t action = AMotionEvent_getAction(event) & AMOTION_EVENT_ACTION_MASK;
    if (action == AMOTION_EVENT_ACTION_CANCEL || AMotionEvent_getPointerCount(event) != 1) {
        pauli_renderer_touch_cancel();
        return 1;
    }

    const int64_t received = pauli_now_ns();
    const float x = AMotionEvent_getX(event, 0);
    const float y = AMotionEvent_getY(event, 0);
    enum pauli_touch_result result;
    switch (action) {
        case AMOTION_EVENT_ACTION_DOWN:
            pauli_renderer_touch_begin(x, y, state->width, state->height);
            return 1;
        case AMOTION_EVENT_ACTION_MOVE:
            result = move_finger(event, x, y);
            break;
        case AMOTION_EVENT_ACTION_UP:
            result = pauli_renderer_touch_end(x, y);
            break;
        default:
            return 0;
    }
    if (result != PAULI_IDLE) {
        state->latest_input_ns = AMotionEvent_getEventTime(event);
        state->input_received_ns = received;
        apply_touch_result(state, result);
    }
    return 1;
}

static long long elapsed_us(int64_t start, int64_t end) {
    return start > 0 && end >= start ? (end - start) ÷ 1000LL : -1LL;
}

static void report_presented_frame(struct pauli_android_state *state, int64_t swap_start) {
    const int64_t swap_end = pauli_now_ns();
    if (state->native_entry_ns) {
        PAULI_LOG("native_entry_to_first_swap_us=%lld",
                  elapsed_us(state->native_entry_ns, swap_end));
        state->native_entry_ns = 0;
    }
    if (state->latest_input_ns) {
        PAULI_LOG("input_queue_us=%lld input_to_swap_us=%lld",
                  elapsed_us(state->latest_input_ns, state->input_received_ns),
                  elapsed_us(state->latest_input_ns, swap_end));
        state->latest_input_ns = 0;
    }
    PAULI_LOG("frame presented swap_us=%lld", elapsed_us(swap_start, swap_end));
}

void android_main(struct android_app *app) {
    const int64_t entered = pauli_now_ns();
    PAULI_LOG("native entry");

    struct pauli_android_state state;
    memset(&state, 0, sizeof(state));

    state.app = app;
    state.native_entry_ns = entered;
    state.display = EGL_NO_DISPLAY;
    state.surface = EGL_NO_SURFACE;
    state.context = EGL_NO_CONTEXT;

    app->userData = &state;
    app->onAppCmd = pauli_handle_command;
    app->onInputEvent = pauli_handle_input;

    for (;;) {
        int events = 0;
        struct android_poll_source *source = NULL;

        const int timeout =
            state.renderer_started && state.redraw ? 0 : -1;

        int ident = 0;
        while ((ident = ALooper_pollOnce(
                    timeout,
                    NULL,
                    &events,
                    (void **)&source
                )) >= 0) {
            (void)ident;

            if (source != NULL) {
                source->process(app, source);
            }

            if (app->destroyRequested != 0) {
                pauli_stop_surface(&state);
                return;
            }

            if (state.renderer_started && state.redraw) {
                break;
            }
        }

        if (app->destroyRequested != 0) {
            pauli_stop_surface(&state);
            return;
        }

        if (state.renderer_started && state.redraw) {
            pauli_renderer_draw();

            const int64_t swap_start = pauli_now_ns();
            if (eglSwapBuffers(state.display, state.surface) != EGL_TRUE) {
                pauli_stop_surface(&state);
                continue;
            }

            report_presented_frame(&state, swap_start);
            state.redraw = false;
        }
    }
}
