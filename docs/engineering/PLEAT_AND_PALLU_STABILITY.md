# Pleat and Pallu Stability (2026-11-06)

## Pleat system
- **Fold types:** `drape::PleatLayout` provides accordion (Z-fold, fully stacked: the Nivi default and identical to the previous geometry), knife (face, return and underlay; advances one visible width per pleat) and box (knife pairs facing away from each other).
- **Parameters:** count, width, depth ratio, direction, fan spread and block offset (`SareePleatConfiguration`, JSON v2 `pleats.type` / `depth_ratio`).
- **Folds are real geometry:** fold lines add grid lines, and pleats are laid in the cloth.
- **No temporary constraints:** none are used to hold the pleats; only the tuck rows are attached, so the pleats are free below the tuck.

### Pleat stack thickness (front, mid-height z range of the pleat particles)
| | Placed | Settled |
|---|---|---|
| Legacy outfit | 8.5 cm | 10.6 cm |
| Layered outfit (petticoat) | 8.5 cm | 14.3 cm |

**Not improved.** The settled stack is *thicker* with the petticoat underlayer: the pleats are tucked on the petticoat surface and fan out over it.
- A thinner layer spacing (6.2 mm instead of 9 mm, possible with the 2.8 mm particle radius) was measured and rejected. Nivi Spin under-blouse went 81 → 151, and Dance turn stretch was 24.0%.
- Without self-collision, layers closer than 2 × particle radius are not kept apart.
- A thinner stack needs working triangle self-collision under load (see `CONTINUOUS_CLOTH_SELF_COLLISION.md`).

### Pleat spread under motion (Accurate, lateral spread of the mid-height pleat particles; initial 0.208 m)
Idle 0.241, Walk 0.348, Jump 0.309, Squat 0.319, Spin 0.431, Dance mandiya 0.340, Dance turn 0.351, Pop hits 0.319 m. Legacy (initial 0.103 m): 0.114 to 0.470 m.

## Pallu
- **Pin:** framed body attachment at the shoulder (format-v1 behaviour, now without the attachment filter).
- **Blouse pin rejected:** attaching the pin to the nearest blouse triangles was measured and rejected. The nearest triangles include the sleeve cap, which follows the arm: Nivi Spin pallu 0.368 m from the shoulder.
- **Hang outside the wraps:** the pallu hang below the waist is kept outside the wrapped layers (`palluOverWrap` = 12 mm). It previously passed 1.3 mm from the outer wrap at the back, an initial intersection.
- **Retention (every Accurate clip, both drapes):** 0.113–0.119 m, within the 0.15 m limit.

## "Pallu jitter": worst frames measured
Fast particles (over 5 m/s, saree only) and peak speed per Accurate clip:

| Clip | Nivi legacy | Nivi layered | Kandyan layered |
|---|---|---|---|
| Idle | 2 / 7.8 m/s | 7 / 7.1 | 8 / 6.9 |
| Walk | 6 / 33.2 | 28 / 19.9 | 26 / 28.9 |
| Jump | 315 / 26.0 | 216 / 29.4 | 320 / 24.5 |
| Squat | 6 / 23.2 | 14 / 20.0 | 17 / 20.0 |
| Spin | 830 / 34.2 | 463 / 41.6 | 639 / 29.9 |
| Dance mandiya | 426 / 42.2 | 470 / 76.2 | 668 / 74.2 |
| Dance turn | 246 / 64.3 | 326 / 78.0 | 430 / 82.6 |
| Pop hits | 5 / 21.7 | 12 / 24.3 | 40 / 10.2 |

**Root cause (measured, Nivi Dance turn, frame with the most fast particles, 3.10 s).** All 326 fast particles are in the **front pleats below the knee** (y = 0.2–0.5 m, fabric 2.8–3.8 m from the pallu end), and the peak speed at that frame is 10.6 m/s. So the fast-particle count in the turns is the pleat fan swinging out, which is physical motion of a free hem, not jitter in the pallu band. The peaks of 74–83 m/s occur at other single frames as isolated particles.

**Not resolved:**
- the single-particle peaks;
- whether they come from the kinematic tuck boundary or from body-projection contacts (not isolated in this phase).

No extra damping was added (air damping 0.01 per frame, as before).
