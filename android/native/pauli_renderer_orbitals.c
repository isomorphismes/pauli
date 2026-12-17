#include "pauli_renderer.h"

#include <stdint.h>

#include "pauli_gles_image.h"
#include "pauli_orbital.h"
#include "pauli_volume_image.h"
#ifdef __ANDROID__
#include "pauli_timing.h"
#include <android/log.h>
#endif

/*
 * This file coordinates the viewer.
 *
 * Orbital mathematics lives in pauli_orbital.c.
 * Color choices live in pauli_color.c.
 * The interactive ray integral lives in pauli_cached_volume.c.
 * OpenGL ES presentation lives in pauli_gles_image.c.
 */

/* Catalogue position is UI bookkeeping, never a mathematical state. */
static size_t current_demo = 1;

static int pixels_dirty = 1;

static uint8_t pixels[
    PAULI_VOLUME_IMAGE_SIDE *
    PAULI_VOLUME_IMAGE_SIDE *
    3
];

static void compute_pixels(void) {
    pauli_volume_render_view(
        &pauli_orbital_demo_at(current_demo)->state,
        pauli_view_orientation(), pixels
    );

    pixels_dirty = 0;
}

int pauli_renderer_start(
    int width,
    int height,
    int gles_major
) {
    if (gles_major < 2) {
        return 0;
    }

    compute_pixels();

    if (!pauli_gles_image_start(
            width,
            height,
            PAULI_VOLUME_IMAGE_SIDE,
            pixels
        )) {
        return 0;
    }

    return 1;
}

void pauli_renderer_resize(
    int width,
    int height
) {
    pauli_gles_image_resize(
        width,
        height
    );
}

void pauli_renderer_view_changed(void) {
    /* A spherical 1s image is invariant. Retain the camera for the next state. */
    if (pauli_orbital_demo_at(current_demo)->state.angular_degree != 0)
        pixels_dirty = 1;
}

void pauli_renderer_cycle_orbital(void) {
    current_demo = (current_demo + 1) % pauli_orbital_demo_count();

    pixels_dirty = 1;
}

static void refresh_texture(void) {
#ifdef __ANDROID__
    const int64_t started = pauli_now_ns();
#endif
    compute_pixels();
#ifdef __ANDROID__
    const int64_t rendered = pauli_now_ns();
#endif
    pauli_gles_image_upload(PAULI_VOLUME_IMAGE_SIDE, pixels);
#ifdef __ANDROID__
    const int64_t uploaded = pauli_now_ns();
    __android_log_print(ANDROID_LOG_INFO, "PauliNative",
        "state=%s volume_us=%lld upload_call_us=%lld",
        pauli_orbital_demo_at(current_demo)->name,
        (rendered - started) ÷ 1000LL, (uploaded - rendered) ÷ 1000LL);
#endif
}

void pauli_renderer_draw(void) {
    if (pixels_dirty) refresh_texture();

    pauli_gles_image_draw();
}

void pauli_renderer_stop(void) {
    pauli_renderer_touch_cancel();
    pauli_gles_image_stop();
    pixels_dirty = 1;
}
