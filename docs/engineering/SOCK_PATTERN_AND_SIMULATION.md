# Sock Pattern and Simulation

> **Superseded in part (2026-11-08).** The ease values below are the first version. Current sock fit (`SockFit::forStyle`): main ease 0, cuff ease −3 % (knee-high +2 % / −1 %, friction 0), retention radius halved (foot 8 → 4 mm, leg 16 → 8 mm), dome toe. The reasons and the measured trade-off are in FOOTWEAR_MOTION_RELIABILITY.md.

Socks go through the existing cloth path: `SockPatternGenerator` → `SewnGarmentBuilder` → `GarmentSimulation` (fit, step), with the existing body collider. No solver code changes. Four styles: no-show, ankle, crew and knee-high.

## 1. Pattern

One sock is two panels, lateral and medial, each an L-shaped silhouette with four semantic edges:

- **Back:** cuff, down the leg, round the heel, along the sole to the toe.
- **Toe:** across the toe end.
- **Front:** toe, over the instep, up the shin.
- **Cuff:** the opening, unsewn.

Three seams join the panels: Front to Front, Back to Back, Toe to Toe. Two socks make 4 panels and 6 seams.

### Sections from the actual body

A station is a plane through the leg or foot. Rays in that plane march in from outside until they come within the clearance of the actual surface, giving a ring on the body.

- **Leg:** horizontal planes from the cuff to the pivot height.
- **Heel:** a fan of planes through a pivot held 3.5 cm off the surface ahead of the instep crease, so the front points spread over shin and instep rather than collapsing to a point.
- **Foot:** planes across the foot, denser toward the toe, ending just past the tip in a small closure.
- **No-show:** no leg stations. Its opening is a nearly horizontal cut, low on the instep and about 4 cm up behind the heel.

Sections keep one x position, so the centre seams run straight from heel to toe. Centring on the ball made them jog 2.6 cm sideways.

Cuff heights come from the measured joints: ankle at 5.2 cm above the Ankle joint; crew at 42 % of the way to the knee; knee-high 4.5 cm below the knee.

### Flattening

`SockPatternGenerator::develop` flattens the 3D grid of half rings by relaxing springs in the plane, starting from a strip bent by the measured turn, as garment CAD flattening does. The result is the panel outline.

A heel and a toe are doubly curved, so they have no exact development. The residual is real and reported: `dev_strain_rms` 0.09–0.17 per style, local maxima of 0.8–1.5 on very short edges, and flat seam partners differing by 3.6–9.3 % in length. A developable half cylinder flattens with zero strain (tested). Attempts to remove the residual (exact edge development, seam priority) made it worse or folded the panel.

## 2. Rest state

**Justified departure from a flat pattern.** Real socks are circular-knit to shape with a turned heel pocket, so their natural state is not flat. The panels define the cut outline, mesh, seams and UVs. The rest geometry passed to the solver (`SewnGarment::flatMesh`) is the knit's shaped form: the placed mesh with each section scaled toward its centre by the ease.

`GarmentSimulation` takes rest lengths and rest dihedral angles from that mesh, so this needs no solver change. `SockBuild::planarPattern` keeps the flat layout. Seam partners start together, and the arrangement is marked `settled`, because the setup's penetration march (2 × thickness) would otherwise inflate the sock.

This means a sock's panels are a layout, not strictly a cut-and-sew pattern with flat rest lengths. A garment engineer should read them that way.

## 3. Elastic fit

| Setting | Value (estimated) | Why |
|---|---|---|
| Main ease | −2 % | The knit is smaller than the foot, so it starts stretched and hugs by the ordinary constraints |
| Cuff ease | −5 % | Tighter band |
| Collision offset | 1.5 mm | About a sock's thickness. 3 mm raised stretch p95 to 0.23 |
| Post-collision seam pass | Off | Seams start closed; the pass raised stretch p95 from 0.13 to 0.23 |
| Mesh spacing | 12 mm | 835–2713 particles for the pair |
| Floor collision | Off | The sock's sole lies under the foot |

No particle is displaced to fake compression. The cuff's top edge is bound like a waistband; everything else stays free cloth under `SockRetention` (`FOOTWEAR_COLLISION_AND_ATTACHMENT.md`).

**XPBD limitation:** distance constraints are isotropic, so a knit's anisotropy is not modelled. No extension was added. Stiffness barely affects the fit in the measured range.

## 4. Fit results (`test_sock_pattern`, bind pose)

| Style | Particles | Fit steps | Seam gap mm | Inside body | Depth mm | Stretch p95 | Stretch max |
|---|---|---|---|---|---|---|---|
| Ankle | 1119 | 35 | 0.77 | 0/1070 | 0.00 | 0.112 | 1.14 |
| Crew | 1586 | 120 | 0.29 | 1/1526 | 1.03 | 0.089 | 1.05 |
| Knee-high | 2713 | 120 | 1.13 | 0/2639 | 0.00 | 0.073 | 1.31 |
| No-show | 835 | 120 | 2.29 | 0/773 | 0.00 | 0.144 | 1.65 |

Only the ankle sock meets the fit's convergence criterion. The others stop at the 120-step cap with closed seams and low stretch, with some residual particle speed. Stretch max is a few very short edges near the toe closure and seams.

Motion results are in `FOOTWEAR_MOTION_VALIDATION.md`.

## 5. Rendering and presets

See `FOOTWEAR_MATERIALS_AND_RENDERING.md`: three estimated knit presets, ribbed cuff by shading on the firmer band, heel and toe panels, optional stripes, a render-only toe seam line and a 3 mm display lift.

## 6. Paused and resumed

`FootwearSession` shows a paused sock following the skin (plain LBS, not cloth, no correctives). Simulate continues the cloth from what is displayed, with zero velocity. A build fits in the bind pose on a worker with its own collider, and the sock is then placed in the current pose by its skin reference.
