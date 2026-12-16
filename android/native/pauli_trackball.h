#ifndef PAULI_TRACKBALL_H
#define PAULI_TRACKBALL_H

#include <stdbool.h>

/* The same square and unit sphere as the volume integrator. */
#define PAULI_VIEW_HALF_EXTENT 1.08f

struct pauli_point {
    float x, y, z;
};

/* Unit quaternion taking orbital coordinates into view coordinates. */
struct pauli_orientation {
    float w, x, y, z;
};

struct pauli_trackball {
    struct pauli_orientation orientation;
    struct pauli_orientation orientation_at_press;
    struct pauli_point grabbed_point;
    float center_x, center_y, units_per_pixel;
    float press_x, press_y, slop_squared;
    float last_x, last_y;
    bool pressed, dragging;
};

#define PAULI_TRACKBALL_INITIALIZER { .orientation = {1.0f, 0.0f, 0.0f, 0.0f} }

enum pauli_touch_result { PAULI_IDLE, PAULI_DRAG, PAULI_TAP };

/* Android pixels, origin at top left. Only a fresh displacement returns
 * PAULI_DRAG. Lifting after a drag can be idle but can never be a tap. */
void pauli_trackball_begin(struct pauli_trackball *ball, float x, float y,
                           int width, int height);
enum pauli_touch_result pauli_trackball_move(struct pauli_trackball *ball, float x, float y);
enum pauli_touch_result pauli_trackball_end(struct pauli_trackball *ball, float x, float y);
void pauli_trackball_cancel(struct pauli_trackball *ball);

struct pauli_point pauli_into_orbital(struct pauli_orientation orientation,
                                      struct pauli_point view);

#endif
