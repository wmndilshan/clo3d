# Footwear: fitting and avatar limitations

Five questions are kept separate here, because a product can pass one and fail another. Every product is classified against all five.

| Question | What it means | How it is checked |
|---|---|---|
| **Geometric design** | The product is a valid object on its own: closed sole, finite positions, skin weights summing to 1, components present, parameters honoured | `test_footwear_geometry`, `_products`, `_heels`, `_roman`: open edges, counts, dimensions |
| **Avatar fit** | In the pose it was built for, the shoe and the foot do not intersect, and the foot is inside where the shoe covers it | Winding-number tests: shell vertices inside the foot, foot vertices through the footbed, foot vertices outside the covering shell |
| **Foot pose compatibility** | The avatar's foot can take the pose the product needs, using only the joints it has | Heels: adaptation solved, posture reported, flat-foot mismatch measured |
| **Ground contact** | Sole on the ground in the build pose, and how far it penetrates or lifts through each clip | `ground_mm`, `ground_excess`, `tip_pen`, `outsole_pen` in motion |
| **Biomechanical validity** | Would a real foot wear it this way, and would a real gait look like this? | **Not validated by anything in this project.** Stated per product below. |

## The avatar

SMPL neutral (6890 vertices, 24 joints), not the main project's other avatars. Per foot: joints Ankle (7/8) and Foot (10/11), **no toe joints**, 253 skin
vertices. Toes are a shallow relief on a single skinned block. Pose blend shapes (`poseDirs`) are applied when the app's "SMPL pose correctives" setting is on.
The footwear handles both cases: correctives are part of the inverse-skinning store for heeled products, and plain LBS is used otherwise.

Body-size coverage: **one body**, at the default shape (β = 0). Footwear is measured from the mesh (`FootMeasurer`: 41 stations, length, ball and heel widths,
instep and ankle heights), so other shapes are supported by construction, but no other shape has been built or tested.

## Per product

| Product | Geometric design | Avatar fit (build pose) | Foot pose | Ground (build pose) | Biomechanical validity |
|---|---|---|---|---|---|
| Flip-flop, slipper, sandal | pass | pass | flat foot: compatible | on ground | not validated; the toe post passes between toes that are one block (`toe_post_inside_mm` reported) |
| School shoe, casual shoe, sneaker | pass | pass (0 / 0 / 0) | compatible | on ground | not validated; no toe-box flex, rigid sole on the rear and fore segments |
| Loafer, Mary Jane | pass | pass | compatible | on ground | not validated (secondary products: in the full motion matrix like the others; no Oxford or ankle boot was built) |
| Roman ×4 | pass, 0 strap crossings | 1.39 mm minimum strap clearance | compatible | on ground | not validated; straps do not tension or slide |
| Stiletto, block, wedge, platform, ankle-strap heel | pass | pass on the **posed** foot (0 / 0 / 0, 30 cases) | **adapted**: ankle pitch 10.6–30.6°, ball counter-rotated, no toe dorsiflexion | heel tip and forefoot on ground | **not valid.** Posture is a geometric LBS result; gait is the flat-foot clip with the posture composed on top |
| Same heels on the flat foot (`--flat-foot`) | pass | **fail, by design**: 9–14 foot vertices through the footbed, up to 5.5 mm | incompatible | heel seat in the air | n/a (diagnostic view) |
| Socks ×4 | cloth: see sock tables | retention fit, see motion | compatible | n/a | knit tension is not modelled beyond the cuff; see FOOTWEAR_MOTION_RELIABILITY.md |

## What the heel posture does and does not do

The pose adaptation (`FootwearPoseAdaptation`) is an opt-in overlay of two local rotations per side, composed onto the clip's pose by `MotionController`. It
does not change clips, the skeleton, or skin weights. Cleared, the pose is the clip's exactly. It is applied only while a heeled product is installed
(`FootwearSession::applyOverlay`) and only if `pose_foot` is true.

It cannot:

- bend the toes up (no joint), so the forefoot under the ball is the flat skinned block and carries the distortion (edge ratios up to 0.76–1.34 at 40°);
- change the gait: in Walk the clip lifts the heel and toe as for a flat shoe, so the heel tip leaves the ground early and the forefoot pivots on the toe edge;
- represent load: there is no pressure, no arch compression, no sliding of the foot forward in the shoe.

## Ground contact rules

- The sole's lowest point is on the ground plane in the build pose. `groundY` is the foot's lowest point minus the footbed clearance and the sole under
  it. The avatar is not raised: the desktop draws the floor at `groundY` for the shod avatar. The bare foot's own floor is y = 0.
- Through a clip, the sole is skinned rigid in two segments (rear and fore) and goes where the foot goes. Nothing pulls it back to the ground. Penetration
  is measured as `ground_excess`: how far the sole goes below the ground, beyond how far the **bare foot** goes below it in the same frame. The clips
  themselves put the bare foot below the ground in some frames, and a shoe cannot be asked to do better than the foot it is skinned to.
- The heel bevel (10°) and toe spring (6 mm) shape the sole like a real outsole, so the rear corner no longer leads at heel strike. That removed the largest
  excess (see FOOTWEAR_MOTION_RELIABILITY.md). Moving the whole shoe up to hide penetration was not done, and is not allowed.

## Recommended next steps (not done)

1. A toe joint (or a toe corrective) in the avatar. It is a prerequisite for realistic heels and flexing shoes.
2. Gait adaptation for heels as a clip-level retarget: an explicit separate clip, not a hidden overlay.
3. Body-shape sweep (β ±2 on the first components) through `test_footwear_geometry` and the heel test.
