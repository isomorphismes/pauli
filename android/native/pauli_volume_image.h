#ifndef PAULI_VOLUME_IMAGE_H
#define PAULI_VOLUME_IMAGE_H

#include <stdint.h>

#include "pauli_orbital.h"
#include "pauli_trackball.h"

enum {
    PAULI_VOLUME_IMAGE_SIDE = 128,
    PAULI_RAY_STEPS = 28
};

struct pauli_render_profile {
    float physical_radius;
    float gain;
};

struct pauli_render_profile pauli_render_profile_for(
    const struct pauli_hydrogen_state *state
);

/* Interactive renderer. The single rendering thread owns the radial cache. */
void pauli_volume_render_view(const struct pauli_hydrogen_state *state,
                              struct pauli_orientation orientation, uint8_t *pixels);

/* Original F64 camera path for comparison and the recorded turntable. */
void pauli_volume_render_image(
    const struct pauli_hydrogen_state *state,
    float yaw,
    float pitch,
    uint8_t *pixels
);

#ifdef PAULI_CHECK_VOLUME
double pauli_check_sample(int demo, int pixel_x, int pixel_y, int depth,
                          struct pauli_orientation orientation);
#endif

#endif
