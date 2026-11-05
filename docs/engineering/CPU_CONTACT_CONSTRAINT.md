# CPU Contact Constraint Design

## Status

Design only. No contact constraint has been added to the default garment path,
and no garment-level physical validation is claimed.

## Mathematical contract

For particle position `x`, collision-surface closest point `q(x)`, and outward
normal `n(x)`, define signed separation:

```text
C(x) = dot(x - q(x), n(x)) - clearance
```

Contact is active when `C(x) < 0`. The XPBD update must use a persistent
per-contact multiplier and compliance `alpha = compliance / dt^2`; it must not
reuse a distance constraint's rest length or silently introduce friction.

## Analytical scenes

The isolated prototype must cover:

- infinite plane with gravity;
- sphere with inward/outward starts;
- axis-aligned box faces and corners;
- inclined plane;
- pinned and zero-inverse-mass particles;
- degenerate normals and exact-on-surface starts;
- activation, separation, timestep, and iteration sensitivity.

## Acceptance criteria

1. No active particle ends below the configured clearance after a settled
   solve, within a documented numerical tolerance.
2. Pinned particles remain unchanged.
3. Contact multipliers reset or persist according to an explicit lifecycle,
   not accidental vector reuse.
4. A friction-disabled test demonstrates tangential motion is not blocked.
5. Repeated runs with identical inputs are deterministic on the CPU path.
6. A failure in any analytical scene blocks integration into garment runtime.

Only after these tests pass should contact be considered for a separate
garment integration experiment. The current T-shirt has no established static
reference and must not be used to claim physical validation.
