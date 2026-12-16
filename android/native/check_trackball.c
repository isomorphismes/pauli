#include "pauli_trackball.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define REQUIRE(condition) do { if (!(condition)) { \
    fprintf(stderr, "FAIL trackball line %d: %s\n", __LINE__, #condition); exit(1); \
} } while (0)

/* In a 1080 by 1920 window the ball is centered at (540, 960), radius 500. */
static const struct pauli_point front = {0, 0, 1};
static const struct pauli_point right = {1, 0, 0};
static const struct pauli_point up = {0, 1, 0};

static void expect_point(struct pauli_point point, struct pauli_point expected) {
    REQUIRE(fabsf(point.x - expected.x) < 0.00001f);
    REQUIRE(fabsf(point.y - expected.y) < 0.00001f);
    REQUIRE(fabsf(point.z - expected.z) < 0.00001f);
}

static void drag_from_center(struct pauli_trackball *ball, float x, float y) {
    pauli_trackball_begin(ball, 540, 960, 1080, 1920);
    REQUIRE(pauli_trackball_end(ball, x, y) == PAULI_DRAG);
}

static void check_front_follows_finger(void) {
    struct pauli_trackball ball = PAULI_TRACKBALL_INITIALIZER;
    drag_from_center(&ball, 840, 960);
    const struct pauli_point toward_right = {0.6f, 0, 0.8f};
    expect_point(pauli_into_orbital(ball.orientation, toward_right), front);

    /* Grab that same point in landscape, drag it downward. */
    pauli_trackball_begin(&ball, 1260, 540, 1920, 1080);
    REQUIRE(pauli_trackball_end(&ball, 960, 840) == PAULI_DRAG);
    const struct pauli_point toward_bottom = {0, -0.6f, 0.8f};
    expect_point(pauli_into_orbital(ball.orientation, toward_bottom), front);
}

static void check_order_of_turns(void) {
    struct pauli_trackball left_then_up = PAULI_TRACKBALL_INITIALIZER;
    struct pauli_trackball up_then_left = PAULI_TRACKBALL_INITIALIZER;
    drag_from_center(&left_then_up, 40, 960);
    expect_point(pauli_into_orbital(left_then_up.orientation, front), right);
    drag_from_center(&left_then_up, 540, 460);
    expect_point(pauli_into_orbital(left_then_up.orientation, up), right);
    drag_from_center(&up_then_left, 540, 460);
    drag_from_center(&up_then_left, 40, 960);
    expect_point(pauli_into_orbital(up_then_left.orientation, front), right);
}

static void check_slow_drag_and_tap(void) {
    struct pauli_trackball slow = PAULI_TRACKBALL_INITIALIZER;
    struct pauli_trackball single = PAULI_TRACKBALL_INITIALIZER;
    pauli_trackball_begin(&slow, 540, 960, 1080, 1920);
    for (int distance = 1; distance <= 300; ++distance) {
        const enum pauli_touch_result result = pauli_trackball_move(&slow, 540+distance, 960);
        REQUIRE(result == (distance <= 10 ? PAULI_IDLE : PAULI_DRAG));
    }
    REQUIRE(pauli_trackball_end(&slow, 840, 960) == PAULI_IDLE);
    drag_from_center(&single, 840, 960);
    expect_point(pauli_into_orbital(slow.orientation, front),
                 pauli_into_orbital(single.orientation, front));

    pauli_trackball_begin(&slow, 540, 960, 1080, 1920);
    REQUIRE(pauli_trackball_move(&slow, 700, 960) == PAULI_DRAG);
    REQUIRE(pauli_trackball_end(&slow, 540, 960) == PAULI_DRAG);
    expect_point(pauli_into_orbital(slow.orientation, front),
                 pauli_into_orbital(single.orientation, front));

    pauli_trackball_begin(&slow, 540, 960, 1080, 1920);
    REQUIRE(pauli_trackball_end(&slow, 542, 955) == PAULI_TAP);
    REQUIRE(pauli_trackball_end(&slow, 542, 955) == PAULI_IDLE);
    pauli_trackball_begin(&slow, 540, 960, 1080, 1920);
    pauli_trackball_cancel(&slow);
    REQUIRE(pauli_trackball_end(&slow, 540, 960) == PAULI_IDLE);
    pauli_trackball_begin(&slow, 540, 960, 1080, 1920);
    REQUIRE(pauli_trackball_end(&slow, NAN, 960) == PAULI_IDLE);
}

static void check_rim_and_unit_length(void) {
    struct pauli_trackball ball = PAULI_TRACKBALL_INITIALIZER;
    const struct pauli_point left = {-1, 0, 0};
    pauli_trackball_begin(&ball, 0, 960, 1080, 1920);
    REQUIRE(pauli_trackball_end(&ball, 1079, 960) == PAULI_DRAG);
    expect_point(pauli_into_orbital(ball.orientation, right), left);
    expect_point(pauli_into_orbital(ball.orientation, up), up);

    for (int index = 0; index < 4096; ++index) {
        drag_from_center(&ball, 110 + index % 800, 700 + index % 330);
    }
    const struct pauli_orientation turn = ball.orientation;
    const float length_squared = turn.w*turn.w + turn.x*turn.x + turn.y*turn.y + turn.z*turn.z;
    REQUIRE(fabsf(length_squared - 1.0f) < 0.000001f);
}

void check_trackball(void) {
    check_front_follows_finger();
    check_order_of_turns();
    check_slow_drag_and_tap();
    check_rim_and_unit_length();
}
