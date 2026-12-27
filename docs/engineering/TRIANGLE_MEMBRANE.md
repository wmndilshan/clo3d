# Stretch and shear along the threads (phase 20, 2026-12-27)

Code: [XPBDMembrane.h](../../cpp/physics/XPBDMembrane.h), used by [XPBDClothSolver.h](../../cpp/physics/XPBDClothSolver.h) and [GarmentSimulation.h](../../cpp/fitting/GarmentSimulation.h). Test: [test_xpbd_membrane.cpp](../../cpp/physics/tests/test_xpbd_membrane.cpp).

**Off by default**, for every document, registered garment and new design. Turn it on with "Stretch along the threads" under "Seams and friction", or with the document parameter `threadStretch`.

**In short**

- A fabric's shear stiffness now has its full effect. With the springs, a fabric asked for 60 N/m shear behaves like one with 15 N/m.
- It does not make the designed garments fit or move better. Stretch is a little higher almost everywhere, and **slim trousers fail the squat (24.1 % of 20 %; 18.8 % with springs)**.
- Use it when a fabric has a measured shear value. None of the fabrics that ship has one.

## The problem

The solver holds cloth with springs along the mesh edges. A diagonal edge answers to stretch as well as to shear, so shear is not a property of its own, and the result depends on how the mesh lies in the cloth.

## What it does

Each triangle measures its stretch along the warp, its stretch along the weft and the angle between them. Each is one XPBD constraint with its own stiffness.

The idea is from Baraff and Witkin (1998) and the orthotropic membrane of FashionCraft (MIT licence, `src/energy.rs`). This is an independent implementation; no code was copied. FashionCraft measures Green's strain. Here it is the ordinary stretch (length over rest length, minus one), so stiffness in N/m keeps its meaning for the fabric presets and laboratory records.

- A material without a shear value gets a quarter of its stretch stiffness, which is what the springs give it. This is an estimate.
- Triangles at a gathered stitch line keep their springs. So does a whole garment if any of its fabrics has a nonlinear stretch curve.

## Measured

**Against the closed form:** a hanging strip lengthens by 3.49 mm along the warp and 3.92 mm along the weft, equal to the calculation. Cut on the bias it is 2.95 mm against 3.18 mm.

**On garments** (standard avatar, 25 mm spacing, stretch as the 95th percentile; springs / threads):

| Garment | At rest | Walk | Squat | Time per frame, Walk |
|---|---:|---:|---:|---:|
| Tee | 3.5 / 3.8 % | 8.8 / 9.6 % | 10.7 / 11.7 % | 195 / 212 ms |
| Darted dress | 2.7 / 3.1 % | 8.6 / 8.7 % | 7.3 / 7.9 % | 230 / 250 ms |
| Slim trousers | 4.6 / 4.8 % | 14.6 / 16.4 % | 18.8 / **24.1 % fail** | 287 / 303 ms |
| Cuffed top | 3.9 / 4.0 % | 8.7 / 9.0 % | 8.7 / 10.8 % | 257 / 274 ms |

Stretch is still measured along the mesh edges, so that both columns mean the same. Seams stay closed in every run.

## Limits

- CPU solver only.
- Where a waist can slide (`movingFit`), the pull on it is still estimated from the edge lengths.
- Nothing here was compared with real cloth.
