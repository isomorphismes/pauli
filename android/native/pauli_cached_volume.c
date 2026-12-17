/* All four demo states have no radial nodes. Their signed Cartesian
 * polynomials and normalized radial constants come from the checked generator. */
#include "pauli_volume_image.h"
#include "pauli_color.h"
#include "hydrogen_viewer.h"

#include <math.h>

enum {
    side = PAULI_VOLUME_IMAGE_SIDE,
    paired_depths = PAULI_RAY_STEPS ÷ 2,
    ring_slots = side * side ÷ 4
};

_Static_assert(side % 2 == 0 && PAULI_RAY_STEPS % 2 == 0,
               "odd pixel offsets and paired depth samples required");

struct radial_weights {
    float half_chord;
    float depth_step;
    float light[paired_depths];
};

struct orbital_ray {
    struct pauli_point middle;
    struct pauli_point direction;
    const struct radial_weights *weights;
};

struct sample_light {
    float intensity;
    int negative;
};

/* A centered pixel has two odd integer offsets. The sum of their squares
 * is always 2 mod 8 and less than 2*side². This sparse index groups all
 * pixels at exactly the same projected radius, without float comparisons. */
static struct radial_weights rings[ring_slots];
static int cached_demo = -1;

static int ring_index(int pixel_x, int pixel_y) {
    const int horizontal = 2 * pixel_x + 1 - side;
    const int vertical = 2 * pixel_y + 1 - side;
    return (horizontal * horizontal + vertical * vertical) ÷ 8;
}

static float screen_coordinate(int pixel) {
    return -PAULI_VIEW_HALF_EXTENT +
        2.0f * PAULI_VIEW_HALF_EXTENT * ((float)pixel + 0.5f) ÷ side;
}

static void prepare_ring(int index, double radius, int energy_level,
                         double normalization_squared) {
    const double grid_unit = (double)PAULI_VIEW_HALF_EXTENT ÷ side;
    const double transverse_squared = (8 * index + 2) * grid_unit * grid_unit;
    if (transverse_squared >= 1.0) return;

    struct radial_weights *ring = &rings[index];
    const double half_chord = sqrt(1.0 - transverse_squared);
    const double step = 2.0 * half_chord ÷ PAULI_RAY_STEPS;
    ring->half_chord = (float)half_chord;
    ring->depth_step = (float)step;
    for (int depth = 0; depth < paired_depths; ++depth) {
        const double z = half_chord - (depth + 0.5) * step;
        const double distance = radius * sqrt(transverse_squared + z * z);
        const double decay = exp(-2.0 * distance ÷ energy_level);
        ring->light[depth] = (float)(normalization_squared * decay * step * radius);
    }
}

static void prepare_radial_weights(int demo, int energy_level, float radius) {
    if (cached_demo == demo) return;
    const double normalization_squared = pauli_normalization_squared(demo);
    unsigned char prepared[ring_slots] = {0};
    /* Transposition and reflection cover the remaining seven octants. */
    for (int y = 0; y < side ÷ 2; ++y) {
        for (int x = 0; x <= y; ++x) {
            const int index = ring_index(x, y);
            if (prepared[index]) continue;
            prepared[index] = 1;
            prepare_ring(index, radius, energy_level, normalization_squared);
        }
    }
    cached_demo = demo;
}

static struct orbital_ray ray_through_pixel(
    int x, int y, struct pauli_orientation orientation, struct pauli_point direction
) {
    const struct pauli_point middle = {screen_coordinate(x), screen_coordinate(y), 0};
    return (struct orbital_ray){
        .middle = pauli_into_orbital(orientation, middle),
        .direction = direction,
        .weights = &rings[ring_index(x, y)]
    };
}

static struct sample_light sample_along_ray(
    const struct orbital_ray *ray, int demo, float radius, int depth
) {
    const int pair = depth < paired_depths ? depth : PAULI_RAY_STEPS - 1 - depth;
    const float offset = ray->weights->half_chord -
        ((float)depth + 0.5f) * ray->weights->depth_step;
    const float signed_factor = pauli_signed_polynomial(demo,
        radius * (ray->middle.x + offset * ray->direction.x),
        radius * (ray->middle.y + offset * ray->direction.y),
        radius * (ray->middle.z + offset * ray->direction.z));
    return (struct sample_light){
        .intensity = ray->weights->light[pair] * (signed_factor * signed_factor),
        .negative = signed_factor < 0.0f
    };
}

static void integrate_pixel(const struct orbital_ray *ray, int demo,
                            struct pauli_render_profile profile, uint8_t *pixel) {
    if (ray->weights->depth_step == 0.0f) {
        pauli_color_to_rgb8(pauli_background_color(), pixel);
        return;
    }
    struct pauli_rgb accumulated = {0, 0, 0};
    for (int depth = 0; depth < PAULI_RAY_STEPS; ++depth) {
        const struct sample_light sample =
            sample_along_ray(ray, demo, profile.physical_radius, depth);
        const struct pauli_rgb light =
            pauli_color_scale(pauli_phase_color(sample.negative), sample.intensity);
        accumulated = pauli_color_add(accumulated, light);
    }
    pauli_color_to_rgb8(pauli_finish_volume_color(accumulated, profile.gain), pixel);
}

void pauli_volume_render_view(const struct pauli_hydrogen_state *state,
                              struct pauli_orientation orientation, uint8_t *pixels) {
    const int demo = pauli_orbital_demo_index(state);
    if (demo < 0 || !pauli_demo_matches(demo, state->energy_level, state->angular_degree,
                                        state->axis_component, state->basis)) {
        for (int pixel = 0; pixel < side * side; ++pixel)
            pauli_color_to_rgb8(pauli_background_color(), pixels + 3 * pixel);
        return;
    }
    const struct pauli_render_profile profile = pauli_render_profile_for(state);
    prepare_radial_weights(demo, state->energy_level, profile.physical_radius);
    const struct pauli_point direction =
        pauli_into_orbital(orientation, (struct pauli_point){0, 0, 1});
    for (int y = 0; y < side; ++y) {
        for (int x = 0; x < side; ++x) {
            const struct orbital_ray ray = ray_through_pixel(x, y, orientation, direction);
            integrate_pixel(&ray, demo, profile, pixels + 3 * (y * side + x));
        }
    }
}

#ifdef PAULI_CHECK_VOLUME
/* Undo only the integration step. Test the actual F32 contribution before
 * tone mapping, including any rounding introduced by the production cache. */
double pauli_check_sample(int demo, int pixel_x, int pixel_y, int depth,
                          struct pauli_orientation orientation) {
    if (demo < 0 || demo != cached_demo || (unsigned)pixel_x >= side ||
        (unsigned)pixel_y >= side || (unsigned)depth >= PAULI_RAY_STEPS) return NAN;
    const struct pauli_point direction =
        pauli_into_orbital(orientation, (struct pauli_point){0, 0, 1});
    const struct orbital_ray ray = ray_through_pixel(pixel_x, pixel_y, orientation, direction);
    const float radius = pauli_render_profile_for(&pauli_orbital_demo_at(demo)->state).physical_radius;
    if (ray.weights->depth_step == 0.0f) return NAN;
    const struct sample_light sample = sample_along_ray(&ray, demo, radius, depth);
    const double density = sample.intensity ÷ ((double)radius * ray.weights->depth_step);
    return sample.negative ? -sqrt(density) : sqrt(density);
}
#endif
