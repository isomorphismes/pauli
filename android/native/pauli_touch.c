#include "pauli_renderer.h"

/* The camera belongs to the viewer. It survives EGL surface recreation. */
static struct pauli_trackball camera = PAULI_TRACKBALL_INITIALIZER;

struct pauli_orientation pauli_view_orientation(void) {
    return camera.orientation;
}

void pauli_renderer_touch_begin(float x, float y, int width, int height) {
    pauli_trackball_begin(&camera, x, y, width, height);
}

static enum pauli_touch_result apply_gesture(enum pauli_touch_result result) {
    if (result == PAULI_DRAG) pauli_renderer_view_changed();
    return result;
}

enum pauli_touch_result pauli_renderer_touch_move(float x, float y) {
    return apply_gesture(pauli_trackball_move(&camera, x, y));
}

enum pauli_touch_result pauli_renderer_touch_end(float x, float y) {
    return apply_gesture(pauli_trackball_end(&camera, x, y));
}

void pauli_renderer_touch_cancel(void) {
    pauli_trackball_cancel(&camera);
}
