# Foot Measurement and Fitting

> **Superseded in part (2026-11-08).** "All six products" below refers to the first collection. `test_footwear_geometry` now covers every flat product. Heeled products are checked on the posed foot in `test_footwear_heels`. See FOOTWEAR_FITTING_AND_AVATAR_LIMITATIONS.md.

## 1. What the avatar actually provides

The mission brief describes a low-resolution Antonia mesh with nearest-joint weights. The live code path is different: `SimulationSession::initialize` loads the **SMPL neutral template** (`SmplAsset`) with authored LBS weights and pose correctives. Antonia remains only as an optional OBJ path. Everything below is measured on SMPL.

| Property | Finding |
|---|---|
| Foot joints | Ankle (7, 8) and Foot (10, 11, at the ball). Nothing below them |
| Toes | Shallow relief on one surface. No toe joints, no separate geometry, no gaps |
| Resolution | 253 vertices per foot, mean edge 1.7 cm |
| Ball joint in the clips | 0° in 7 of 11 clips. 31° Spin, 49° Pose point, 54° Moonwalk, 60° Toe stand |
| Ankle joint in the clips | Up to 84° (Dance turn) |
| Bare foot below y = 0 | Up to 10.5 mm in the clips alone, 25 mm including the 0.5 s crossfade from the T-pose |

No anatomical accuracy is claimed. These are measurements of one template mesh, and fit on it does not show compatibility with other bodies.

## 2. Foot frame

One right-handed frame per foot, the same handedness on both (geometry is never mirrored, so winding stays outward):

- **+X** transverse, toward the character's left, as in the engine.
- **+Y** up.
- **+Z** longitudinal, heel to toe, from the measured heel and toe references.
- **Origin:** rearmost heel point, on the foot's lowest height, centred on the heel.

Lateral means away from the mid-plane: +X on the left foot, −X on the right (`lateralSign()`). No world-space constants are used. The measured axes are 2–3° off +Z, in opposite directions.

## 3. Measurements (`test_foot_measurements`)

Measured by exact triangle/plane sections of the foot's own segments. Girths are convex-hull perimeters, as a tape would read.

| mm | Left | Right |
|---|---|---|
| Length | 255.0 | 256.5 |
| Maximum width | 93.9 | 94.7 |
| Ball width | 93.6 | 94.2 |
| Heel width (approximation: at 15 % of length) | 61.9 | 58.9 |
| Instep height (approximation: at 55 % of length) | 61.1 | 64.8 |
| Instep girth (same station) | 234.0 | 236.7 |
| Ankle joint height | 71.3 | 67.0 |
| Smallest ankle girth (3–15 cm above the joint) | 215.3 | 217.4 |
| Largest calf girth | 369.8 | 369.5 |
| Lowest foot vertex, world y | 2.69 | 0.00 |

The template is not symmetric, so each foot is fitted from its own measurements.

**Approximations, not landmarks:** the toe post position is a rule (80 % of length, one third of the section width from the medial edge), because no toe gap exists to locate.

## 4. Fitting

`FootwearFit` (per foot; the right foot uses the left's unless `rightFit` is set):

| Parameter | Effect (tested on both feet) |
|---|---|
| `sizeDelta` | Paris points from the automatic fit; 3 points = 2 cm at the toe |
| `lengthAdjust`, `widthAdjust` | Outline length and width |
| `heelClearance`, `toeClearance` | Sole and shell beyond the foot's ends |
| `instepClearance`, `ankleClearance` | Shell from the foot's top, and collar from the leg |
| `soleThickness`, `footbedClearance` | Sole under the foot; moves the ground, not the foot |
| `positionOffset` | Moves the built geometry in the foot frame |
| `soleEdgeMargin` | Outline beyond the foot's sections |

Worn over a sock, the interior clearances grow by the sock's offset. A flip-flop refuses a sock (toe post).

### Bind-pose checks (`test_footwear_geometry`, all six products, both feet)

| Failure prevented | Check | Result |
|---|---|---|
| Floating | Lowest sole vertex on the ground plane | Within 0.1 mm |
| Foot through sole | Foot vertices under the footbed | 0 |
| Toes through toe box | Winding number over shell and footbed | 0 outside |
| Shell or straps in the foot | Vertices under the leg surface | 0 |
| Heel past the rear, toes past the front | Sole extends beyond both | Yes |
| Left/right errors | Each sole wholly on its own side; medial post on the medial side | Yes |

The sole's top follows the foot's underside; its bottom is one plane. Sole solids are watertight (0 open edges after welding).
