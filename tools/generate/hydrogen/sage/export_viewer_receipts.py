"""Verify the four real-basis states and emit receipts or their Cartesian factors."""
import argparse
from math import acos, atan2, hypot

import sympy as sp


sample_points = [
    (0, 0, 0), (1, 0, 0), (0, 1, 0), (0, 0, 1),
    (1, 2, 3), (-1, 2, 3), (1, -2, 3), (1, 2, -3),
    (4, -3, 2), (-7, -5, -2),
]

r, theta, phi = sp.symbols("r theta phi", real=True)
x, y, z = sp.symbols("x y z", real=True)
spherical_coordinates = {
    x: r * sp.sin(theta) * sp.cos(phi),
    y: r * sp.sin(theta) * sp.sin(phi),
    z: r * sp.cos(theta),
}

# Each tuple is (energy level, angular degree, axis component, basis).
# The same expressions supply the independent receipts and the fast renderer.
viewer_states = [
    ((1, 0, 0, 0), sp.exp(-r) / sp.sqrt(sp.pi)),
    ((2, 1, 1, 1), x * sp.exp(-r / 2) / sp.sqrt(32 * sp.pi)),
    ((3, 2, 2, 2), 2 * x * y * sp.exp(-r / 3) / (81 * sp.sqrt(2 * sp.pi))),
    ((4, 3, 2, 2), sp.sqrt(3) * x * y * z * sp.exp(-r / 4) / (1536 * sp.sqrt(sp.pi))),
]


def independent_state(n, degree, component):
    normalization = sp.sqrt(
        sp.Rational(2, n)**3 * sp.factorial(n-degree-1)
        / (2*n*sp.factorial(n+degree))
    )
    radial = normalization * sp.exp(-r/n) * (2*r/n)**degree * sp.assoc_laguerre(
        n-degree-1, 2*degree+1, 2*r/n
    )
    return radial * sp.expand_func(sp.Ynm(degree, component, theta, phi))


def verify_cartesian_identity(state, expression):
    n, degree, component, basis = state
    positive = independent_state(n, degree, component)
    negative = independent_state(n, degree, -component)
    if basis == 0:
        independent = positive
    elif basis == 1:
        independent = (negative + (-1)**component * positive) / sp.sqrt(2)
    elif basis == 2:
        independent = sp.I * (negative - (-1)**component * positive) / sp.sqrt(2)
    else:
        raise ValueError(f"unknown viewer basis: {basis}")

    residual = sp.simplify(sp.trigsimp(sp.expand_complex(independent - expression)))
    if residual != 0:
        raise AssertionError(f"real-basis identity failed: {state}: {residual}")


def sage_receipts(index, state, expression):
    from sage.all import CDF, I, sqrt
    from hydrogen_states import bound_state, radius, polar_angle, azimuth

    n, degree, component, basis = state
    sage_positive = bound_state(n, degree, component)
    sage_negative = bound_state(n, degree, -component)
    # Equal-magnitude orthonormal coefficients preserve unit normalization.
    if basis == 0:
        sage_state = sage_positive
    elif basis == 1:
        sage_state = (sage_negative + (-1)**component * sage_positive) / sqrt(2)
    else:
        sage_state = (sage_negative - (-1)**component * sage_positive) * I / sqrt(2)
    for point in sample_points:
        sample_radius = hypot(hypot(point[0], point[1]), point[2])
        sample_theta = acos(point[2]/sample_radius) if sample_radius else 0.0
        sample_phi = atan2(point[1], point[0])
        expected = complex(expression.subs({r: sample_radius, theta: sample_theta, phi: sample_phi}).evalf(30))
        # Sage's symbolic coordinates declare positive radius; use the
        # analytic Cartesian limit at the origin, not a singular substitution.
        if sample_radius:
            checked = complex(CDF(sage_state.subs({
                radius: sample_radius, polar_angle: sample_theta, azimuth: sample_phi
            })))
            if abs(checked-expected) > 2e-13:
                raise AssertionError(f"Sage/SymPy viewer mismatch: {index}, {point}")
        yield (index, *point, format(abs(expected), ".17g"),
               format(atan2(expected.imag, expected.real), ".17g"))


def checked_receipts():
    receipts = []
    for index, (state, cartesian) in enumerate(viewer_states):
        expression = cartesian.xreplace(spherical_coordinates)
        verify_cartesian_identity(state, expression)
        receipts.extend(sage_receipts(index, state, expression))
    return receipts


def cartesian_factors(state, cartesian):
    """Separate the positive radial envelope from the signed monomial."""
    n, degree, _, _ = state
    envelope, polynomial = cartesian.as_independent(x, y, z, as_Add=False)
    normalization = sp.simplify(envelope * sp.exp(r/n))
    # Squaring a radial factor with nodes would silently erase its sign.
    if normalization.free_symbols or normalization.is_positive is not True:
        raise ValueError(f"state {state} needs another radial profile")
    factors = [axis for axis in (x, y, z) if polynomial.has(axis)]
    if len(factors) != degree or sp.prod(factors) != polynomial:
        raise ValueError(f"unsupported viewer polynomial: {polynomial}")
    return sp.simplify(normalization**2), polynomial


def render_header():
    normalization_cases = []
    polynomial_cases = []
    identity_cases = []
    for demo, (state, cartesian) in enumerate(viewer_states):
        n, degree, component, basis = state
        squared, polynomial = cartesian_factors(state, cartesian)
        # Round once to a C double and preserve the exact bits in hexadecimal.
        coefficient = float(squared.evalf(40)).hex()
        product = "1.0f" if polynomial == 1 else sp.ccode(polynomial)
        normalization_cases.append(f"        case {demo}: return {coefficient};")
        polynomial_cases.append(f"        case {demo}: return {product};")
        identity_cases.append(
            f"        case {demo}: return energy_level == {n} && angular_degree == {degree} &&\n"
            f"                       axis_component == {component} && basis == {basis};"
        )

    return """#ifndef PAULI_HYDROGEN_VIEWER_H
#define PAULI_HYDROGEN_VIEWER_H

#include <math.h>

static inline int pauli_demo_matches(
    int demo, int energy_level, int angular_degree, int axis_component, int basis
) {
    switch (demo) {
%s
        default: return 0;
    }
}

static inline double pauli_normalization_squared(int demo) {
    switch (demo) {
%s
        default: return NAN;
    }
}

static inline float pauli_signed_polynomial(int demo, float x, float y, float z) {
    switch (demo) {
%s
        default: return NAN;
    }
}

#endif""" % ("\n".join(identity_cases), "\n".join(normalization_cases), "\n".join(polynomial_cases))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--header", action="store_true", help="emit hydrogen_viewer.h")
    options = parser.parse_args()
    receipts = checked_receipts()
    if options.header:
        print(render_header())
    else:
        for receipt in receipts:
            print(*receipt, sep="\t")


if __name__ == "__main__":
    main()
