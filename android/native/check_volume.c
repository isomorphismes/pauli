/* Host-only comparison against pointwise F64 evaluation. Keep the geometry,
 * view transforms and radial factors independent of the fast renderer. */
#include "pauli_volume_image.h"
#include "pauli_trackball.h"
#include "pauli_color.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

enum { side = PAULI_VOLUME_IMAGE_SIDE, depth_count = 28 };

struct reference_view {
    struct pauli_orientation orientation;
    double view_to_orbital[3][3];
};

/* The 45-degree in-plane turn places complete pixel diagonals on nodes.
 * The last rotation is the unit quaternion (1,2,3,4) divided by sqrt(30). */
static const struct reference_view views[] = {
    {{1, 0, 0, 0}, {{1,0,0}, {0,1,0}, {0,0,1}}},
    {{0.5f, 0.5f, 0.5f, 0.5f}, {{0,1,0}, {0,0,1}, {1,0,0}}},
    {{0.92387953f, 0, 0, 0.38268343f},
     {{M_SQRT2 ÷ 2, M_SQRT2 ÷ 2, 0}, {-M_SQRT2 ÷ 2, M_SQRT2 ÷ 2, 0}, {0,0,1}}},
    {{0.18257419f, 0.36514837f, 0.54772256f, 0.73029674f},
     {{-10.0 ÷ 15, 10.0 ÷ 15,  5.0 ÷ 15},
      {  2.0 ÷ 15, -5.0 ÷ 15, 14.0 ÷ 15},
      { 11.0 ÷ 15, 10.0 ÷ 15,  2.0 ÷ 15}}}
};

struct reference_profile {
    double radius_in_bohr;
    float gain;
    double amplitude_scale;
};

/* Round the analytic peak magnitudes up to set absolute tolerances,
 * including at nodes where a relative error would be undefined. */
static const struct reference_profile profiles[] = {
    {6, 35, 0.565}, {8, 90, 0.074},
    {18, 0.06f * (6561.0f * (float)PAULI_PI ÷ 2.0f), 0.024},
    {30, 0.00045f * (786432.0f * (float)PAULI_PI), 0.011}
};

struct volume_case {
    int demo;
    const struct pauli_hydrogen_state *state;
    const struct reference_view *view;
    const struct reference_profile *profile;
};

static double projected_coordinate(const double axis[3], double x, double y, double z) {
    return axis[0]*x + axis[1]*y + axis[2]*z;
}

static struct pauli_orbital_sample reference_sample(
    const struct volume_case *test, double x, double y, double z
) {
    const double (*axes)[3] = test->view->view_to_orbital;
    return pauli_orbital_sample_at(test->state,
        projected_coordinate(axes[0], x, y, z),
        projected_coordinate(axes[1], x, y, z),
        projected_coordinate(axes[2], x, y, z));
}

static void check_signed_field(const struct volume_case *test, int x, int y, int depth,
                               struct pauli_orbital_sample expected) {
    const struct pauli_orientation orientation = test->view->orientation;
    const double amplitude = pauli_check_sample(test->demo, x, y, depth, orientation);
    const double opposite = pauli_check_sample(test->demo, side-1-x, side-1-y,
                                               depth_count-1-depth, orientation);
    const int parity = test->state->angular_degree % 2 ? -1 : 1;
    const double signed_reference = expected.negative_phase
        ? -expected.amplitude.magnitude : expected.amplitude.magnitude;
    const double scale = test->profile->amplitude_scale;

    if (!(fabs(amplitude - signed_reference) <= 1e-5 * scale &&
          fabs(amplitude*amplitude - expected.density) <= 2e-5 * scale*scale &&
          fabs(opposite - parity * amplitude) <= 2e-5 * scale)) {
        fprintf(stderr, "Field mismatch: demo %d pixel (%d,%d) depth %d "
                "F64 %.12g cached %.12g opposite %.12g\n",
                test->demo, x, y, depth, signed_reference, amplitude, opposite);
        exit(1);
    }
}

static double pixel_center(int pixel) {
    return (2*pixel + 1 - side) * 1.08 ÷ side;
}

static struct pauli_rgb integrate_reference_ray(const struct volume_case *test,
                                                 int pixel_x, int pixel_y) {
    const double u = pixel_center(pixel_x);
    const double v = pixel_center(pixel_y);
    const double chord_squared = 1.0 - u*u - v*v;
    if (chord_squared <= 0.0) return pauli_background_color();

    const double radius = test->profile->radius_in_bohr;
    const double step = 2.0 * radius * sqrt(chord_squared) ÷ depth_count;
    struct pauli_rgb accumulated = {0,0,0};
    for (int depth = 0; depth < depth_count; ++depth) {
        const double z = (depth_count * 0.5 - depth - 0.5) * step;
        const struct pauli_orbital_sample expected =
            reference_sample(test, radius*u, radius*v, z);
        check_signed_field(test, pixel_x, pixel_y, depth, expected);
        const struct pauli_rgb light = pauli_color_scale(
            pauli_phase_color(expected.negative_phase), (float)(expected.density * step));
        accumulated = pauli_color_add(accumulated, light);
    }
    return pauli_finish_volume_color(accumulated, test->profile->gain);
}

static void check_view(const struct volume_case *test) {
    uint8_t rendered[side*side*3];
    pauli_volume_render_view(test->state, test->view->orientation, rendered);
    int differing_channels = 0;
    for (int y = 0; y < side; ++y) {
        for (int x = 0; x < side; ++x) {
            uint8_t reference[3];
            pauli_color_to_rgb8(integrate_reference_ray(test, x, y), reference);
            for (int channel = 0; channel < 3; ++channel) {
                const int actual = rendered[3*(y*side + x) + channel];
                if (actual == reference[channel]) continue;
                if (abs(actual - reference[channel]) > 1 || ++differing_channels > 64) {
                    fprintf(stderr, "RGB mismatch: demo %d pixel (%d,%d) channel %d "
                            "F64 %u cached %d, %d differences\n", test->demo,
                            x, y, channel, (unsigned)reference[channel], actual, differing_channels);
                    exit(1);
                }
            }
        }
    }
}

void check_volume(void) {
    for (size_t view = 0; view < sizeof views ÷ sizeof views[0]; ++view) {
        for (size_t demo = 0; demo < sizeof profiles ÷ sizeof profiles[0]; ++demo) {
            const struct volume_case test = {
                (int)demo, &pauli_orbital_demo_at(demo)->state, &views[view], &profiles[demo]
            };
            check_view(&test);
        }
    }
    puts("PASS: cached amplitude, density, inversion parity and RGB in 16 full F64 comparisons");
}
