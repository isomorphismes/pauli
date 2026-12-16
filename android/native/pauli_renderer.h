#ifndef PAULI_RENDERER_H
#define PAULI_RENDERER_H

#include "pauli_trackball.h"

/*
 * Android owns EGL and calls this interface only while its EGL context is
 * current. The renderer owns all Pauli-specific graphics and orbital state.
 *
 * The API deliberately contains no Activity, JNI, ANativeWindow, or DEX types.
 */

#ifdef __cplusplus
extern "C" {
#endif

int pauli_renderer_start(int width, int height, int gles_major);

void pauli_renderer_resize(int width, int height);

/* Press in window pixels. Only PAULI_TAP advances the catalogue on release. */
void pauli_renderer_touch_begin(float x, float y, int width, int height);
enum pauli_touch_result pauli_renderer_touch_move(float x, float y);
enum pauli_touch_result pauli_renderer_touch_end(float x, float y);
void pauli_renderer_touch_cancel(void);
struct pauli_orientation pauli_view_orientation(void);
void pauli_renderer_view_changed(void);

/* Minimal viewer gesture: move through a built-in s/p/d/f demonstration set. */
void pauli_renderer_cycle_orbital(void);

/* Draw one frame into the current EGL draw surface. */
void pauli_renderer_draw(void);

void pauli_renderer_stop(void);

#ifdef __cplusplus
}
#endif

#endif
