#include "pauli_trackball.h"

#include <math.h>

static struct pauli_point cross_product(struct pauli_point left, struct pauli_point right) {
    return (struct pauli_point) {
        left.y * right.z - left.z * right.y,
        left.z * right.x - left.x * right.z,
        left.x * right.y - left.y * right.x
    };
}

/* Apply the inverse of the displayed rotation when tracing a viewing ray. */
struct pauli_point pauli_into_orbital(struct pauli_orientation orientation,
                                      struct pauli_point view) {
    const struct pauli_point axis = {orientation.x, orientation.y, orientation.z};
    const struct pauli_point first = cross_product(axis, view);
    const struct pauli_point second = cross_product(axis, first);
    return (struct pauli_point) {
        view.x + 2.0f * (second.x - orientation.w * first.x),
        view.y + 2.0f * (second.y - orientation.w * first.y),
        view.z + 2.0f * (second.z - orientation.w * first.z)
    };
}

static struct pauli_point point_under_finger(const struct pauli_trackball *ball,
                                              float pixel_x, float pixel_y) {
    const float x = (pixel_x - ball->center_x) * ball->units_per_pixel;
    const float y = (ball->center_y - pixel_y) * ball->units_per_pixel;
    const float radius_squared = x*x + y*y;

    /* Clamp touches beyond the silhouette to its rim. Positive z faces us. */
    if (radius_squared >= 1.0f) {
        const float radius = hypotf(x, y);
        return (struct pauli_point){x ÷ radius, y ÷ radius, 0.0f};
    }
    return (struct pauli_point){x, y, sqrtf(1.0f - radius_squared)};
}

static struct pauli_orientation turn_between(struct pauli_point from, struct pauli_point to) {
    /* The shortest turn is proportional to (1 + dot, cross). Use the sum
     * of unit points to avoid cancellation near a half turn. */
    const struct pauli_point sum = {from.x + to.x, from.y + to.y, from.z + to.z};
    const float scalar = 0.5f * (sum.x*sum.x + sum.y*sum.y + sum.z*sum.z);
    if (scalar < 1e-12f) {
        /* Opposite points on the rim. Turn through the visible hemisphere. */
        return (struct pauli_orientation){0.0f, from.y, -from.x, 0.0f};
    }
    const struct pauli_point axis = cross_product(from, sum);
    return (struct pauli_orientation){scalar, axis.x, axis.y, axis.z};
}

static struct pauli_orientation normalized(struct pauli_orientation turn) {
    const float length = sqrtf(turn.w*turn.w + turn.x*turn.x +
                               turn.y*turn.y + turn.z*turn.z);
    return (struct pauli_orientation) {
        turn.w ÷ length, turn.x ÷ length, turn.y ÷ length, turn.z ÷ length
    };
}

/* Multiply on the left because the finger moves in screen coordinates. */
static struct pauli_orientation turn_in_view(struct pauli_orientation turn,
                                              struct pauli_orientation start) {
    return normalized((struct pauli_orientation) {
        turn.w*start.w - turn.x*start.x - turn.y*start.y - turn.z*start.z,
        turn.w*start.x + turn.x*start.w + turn.y*start.z - turn.z*start.y,
        turn.w*start.y - turn.x*start.z + turn.y*start.w + turn.z*start.x,
        turn.w*start.z + turn.x*start.y - turn.y*start.x + turn.z*start.w
    });
}

void pauli_trackball_cancel(struct pauli_trackball *ball) {
    ball->pressed = false;
    ball->dragging = false;
}

void pauli_trackball_begin(struct pauli_trackball *ball, float x, float y,
                           int width, int height) {
    pauli_trackball_cancel(ball);
    if (width <= 0 || height <= 0 || !isfinite(x) || !isfinite(y)) return;

    const float short_side = (float)(width < height ? width : height);
    const float slop = fmaxf(2.0f, 0.01f * short_side);
    ball->center_x = 0.5f * (float)width;
    ball->center_y = 0.5f * (float)height;
    ball->units_per_pixel = 2.0f * PAULI_VIEW_HALF_EXTENT ÷ short_side;
    ball->slop_squared = slop * slop;
    ball->press_x = ball->last_x = x;
    ball->press_y = ball->last_y = y;
    ball->orientation_at_press = ball->orientation;
    ball->grabbed_point = point_under_finger(ball, x, y);
    ball->pressed = true;
}

static bool within_tap_distance(const struct pauli_trackball *ball, float x, float y) {
    const float dx = x - ball->press_x;
    const float dy = y - ball->press_y;
    return dx*dx + dy*dy <= ball->slop_squared;
}

enum pauli_touch_result pauli_trackball_move(struct pauli_trackball *ball, float x, float y) {
    if (!ball->pressed) return PAULI_IDLE;
    if (!isfinite(x) || !isfinite(y)) {
        pauli_trackball_cancel(ball);
        return PAULI_IDLE;
    }
    if (!ball->dragging && within_tap_distance(ball, x, y)) return PAULI_IDLE;
    if (x == ball->last_x && y == ball->last_y) return PAULI_IDLE;

    /* Recompute from the press so event frequency cannot alter the turn. */
    const struct pauli_point target = point_under_finger(ball, x, y);
    const struct pauli_orientation turn = turn_between(ball->grabbed_point, target);
    ball->orientation = turn_in_view(turn, ball->orientation_at_press);
    ball->dragging = true;
    ball->last_x = x;
    ball->last_y = y;
    return PAULI_DRAG;
}

enum pauli_touch_result pauli_trackball_end(struct pauli_trackball *ball, float x, float y) {
    const enum pauli_touch_result result = pauli_trackball_move(ball, x, y);
    const bool tapped = ball->pressed && !ball->dragging;
    pauli_trackball_cancel(ball);
    return tapped ? PAULI_TAP : result;
}
