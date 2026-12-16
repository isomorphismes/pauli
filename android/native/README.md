# Native orbital renderer

## From a fingertip to a pixel

1. `pauli_android.c` forwards motion history and window coordinates. A second
   pointer, cancellation, focus loss or resize ends the current gesture.
2. `pauli_touch.c` and `pauli_trackball.c` retain the point grabbed on the
   near hemisphere and the orientation at press. The threshold for moving is
   1% of the shorter side with a two-pixel minimum. Crossing it once rules out
   a tap, even if the finger returns to the starting point.
3. `pauli_renderer_orbitals.c` keeps the selected orbital and requests a fresh
   image after rotation or selection. Dragging 1s retains the new orientation
   for the next state without recomputing the spherical image.
4. `pauli_cached_volume.c` applies the inverse view rotation to the center of
   each ray and to the shared direction of the rays. Each of the 28 midpoint
   samples uses a signed polynomial and a cached radial weight.
5. `pauli_color.c` combines the two sign colors and applies display gain.
   `pauli_gles_image.c` uploads and displays the 128 × 128 RGB image.

## Why the cache works

All four demonstration amplitudes factor into a positive normalization
constant, exp(−r/n) and one of 1, x, xy or xyz. Rotation preserves r.
The weight includes the squared normalization, exp(−2r/n) and the physical
step length. The sign of the polynomial chooses the color. The square of
the polynomial times the weight gives the light contributed by the sample.

On the fixed grid, 11,008 rays share 937 projected radii. Pairing depths
across the center leaves 13,118 distinct weights. The single rendering
thread fills the table when the demo changes, using F64 to compute each
weight and F32 to store it. The sparse table reserves 256 KiB, including
unused slots. The generator rejects radial functions with nodes and
polynomials outside this family. A new family needs its own sign handling.

`pauli_orbital.c` evaluates the generated F64 reference. The original
`pauli_volume_image.c` camera path remains available for the profile movie
and shares the same radii and display gains with the interactive path.

## State and real-basis convention

Use atomic units (Bohr radius = 1) and the checked Condon–Shortley convention
ψ₋ₘ = (−1)ᵐ conjugate(ψₘ). A spherical state stores signed m. For a real
state, positive m labels the fixed ±m pair, not a single axis eigenvalue:

| Demo | (n, ℓ, m, basis) | Exact checked-basis combination |
| --- | --- | --- |
| 1s | (1, 0, 0, spherical) | ψ₀ |
| 2pₓ | (2, 1, 1, cosine) | (ψ₋₁ − ψ₁)/√2 |
| 3dₓᵧ | (3, 2, 2, sine) | i(ψ₋₂ − ψ₂)/√2 |
| 4fₓᵧ𝓏 | (4, 3, 2, sine) | i(ψ₋₂ − ψ₂)/√2 |

In general cosine = √2(−1)ᵐ Re(ψₘ) and sine = √2(−1)ᵐ Im(ψₘ).
The reference evaluator projects directly from polar storage. These are fixed basis changes;
no arbitrary superposition UI or editable coefficient model is introduced.
Zero phase is canonical at a zero amplitude. Node roundoff is compared with
an absolute tolerance, without treating undefined node phase as evidence.

The four-state catalogue is UI iteration only. Validation admits exactly the
generated n ≤ 4 domain and rejects invalid quantum numbers, unknown basis
tags, nonpositive real-pair m, and nonfinite coordinates. Invalid samples
contain NaNs and contribute no light. A state outside the demonstration
catalogue has no display profile and produces background.

Rotation evaluates the same const state at rotated coordinates; it never
changes coefficients, regenerates expressions, or allocates state data.
The first state remains 2pₓ, followed by 3dₓᵧ, 4fₓᵧ𝓏, 1s on taps.

The old s/p densities were normalized. The old d/f densities omitted factors
2/(6561π) and 1/(786432π). Those handwritten formulas are removed. Display
gain absorbs the inverse factors, preserving brightness and lobe shapes
while density now has the checked physical normalization.

## Generated build boundary and checks

`.github/actions/hydrogen-f64` explicitly generates both headers and numeric
receipts with SageMath 10.8 before native compilation. It repeats generation
and demands byte equality. Generated source is a build output, not committed
or silently regenerated during APK packaging. The native build requires the
two headers and verifies the generator sources and header hashes. `PAULI_GENERATED_DIRECTORY` can select an already generated
absolute directory. A custom smoke renderer does not require hydrogen data.

The APK contains compiled native code. Sage, SymPy, Python, receipt
files and host checks remain on the build host. The F64 header covers 30 checked states. The Cartesian header covers the four viewer states.

The generation action checks the generated evaluator's 90 Sage receipts and
compiles the real application adapter, volume renderer, color code and event
coordinator with warnings as errors. `export_viewer_receipts.py` independently
checks the real-basis identities with SymPy and checks Sage/SymPy values at
deterministic Cartesian points, including negative lobes. The application
check covers 40 viewer receipts, origin/axes, invalid inputs, visible images
for every demo, const-state rotation, reproducibility, immediate first image,
tap wrapping and uploads only after interaction. Its GLES presentation stub
is host evidence; actual GLES/package/lifecycle evidence comes separately
from the Android workflow and physical acceptance.

`check_volume.c` compares 16 complete images with independent F64 camera
matrices, checking signed amplitude, inversion parity, density and final
RGB, including points along nodal planes. `check_trackball.c` checks
screen-relative composition, slow drags and cancellation. The host
coordinator test also checks the blue lobe moves up after left then up.
