# Keeping cloth from passing through cloth (phase 20, 2026-12-27)

Code: [ClothCrossingGuard.h](../../cpp/physics/ClothCrossingGuard.h), used by [GarmentSimulation.h](../../cpp/fitting/GarmentSimulation.h). Test: [test_cloth_crossing_guard.cpp](../../cpp/physics/tests/test_cloth_crossing_guard.cpp).

**Off by default**, for every document, registered garment and new design. Turn it on with "Cloth stays on its side" under "Seams and friction", or with the document parameter `crossingGuard`.

**In short**

- Meant for garments worn over each other. In four of six measured outfit movements it removed 77 to 89 % of the crossings. In the other two there were more than without it.
- It makes no guarantee for a dressed body: cloth that the body pushes keeps its way, even through other cloth.
- It adds about 70 to 120 ms per frame to steps of 360 to 650 ms (measured with several runs sharing the processor).
- Within a single garment it changes little, and not always for the better.

## The problem

Contact ([ClothTriangleCollision.h](../../cpp/physics/ClothTriangleCollision.h)) pushes cloth apart. Nothing stopped a point that crosses other cloth within one substep, or that the body or a seam pushes through it afterwards. Once through, contact holds it on the wrong side.

## Where the idea comes from

"Divide and Truncate" (DAT), as published in NeDO (Zhou et al., 2026) and NVIDIA's Newton, both Apache-2.0: put a plane between two pieces of cloth and shorten every movement that would pass it. This is an independent implementation in C++; no code was copied. It differs where garments need it:

| DAT | Here |
|---|---|
| The plane stands still. Two layers carried along by a walking body both pass it and are braked. | A direction that separates the pair at the start and at the end of the substep separates it all the way, because every path is straight. Such pairs are left alone. The standing plane is only the fallback |
| All points can be shortened | Held points keep their motion, and the points of one stitch are shortened together, so a seam cannot open |
| - | **The body goes first.** Cloth that would end within 4 mm of the skin (half the body offset) or inside it is not held back. It pushes the cloth against it ahead of it, up to 8 mm per substep |
| Starts without crossings | Cloth that already passes through cloth is left out until it is free, or it could never get back |

It runs last in each substep, only after the garment is fitted. While pieces are sewn they still have to pass each other.

## Measured

Two garments on the standard avatar, CPU solver, 25 mm spacing, all settings of designed garments on. "Crossings" are edges of one garment passing through triangles of the other, counted in every frame. "Limits" are the project's unchanged motion limits.

| Outfit, movement | Mean crossings, off | on | Worst frame, off | on | Frames with any, off | on | Stretch p95, off | on |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| Tee over skirt, Squat | 88.6 | **9.6** | 233 | 81 | 202 of 255 | 110 | 12.4 % | 11.3 % |
| Tee over skirt, Walk | 7.9 | **0.9** | 97 | 30 | 96 of 292 | 25 | 9.2 % | 9.4 % |
| Tee over slim trousers, Squat | 2.1 | 3.1 (worse) | 23 | 47 | 44 of 255 | 51 | 16.3 % | 16.0 % |
| Tee over slim trousers, Walk | 5.6 | **1.3** | 58 | 65 | 130 of 292 | 29 | 13.0 % | 13.7 % |
| Cuffed top over slim trousers, Squat | 66.8 | **12.3** | 1001 | 205 | 207 of 255 | 57 | 21.8 % **fail** | 15.9 % |
| Cuffed top over slim trousers, Walk | 5.3 | 16.4 (worse) | 84 | 580 | 92 of 292 | 93 | 14.8 % | 16.4 % |

- All six pass the limits with the guard; five do without it. Depth in the body stays at or below 8.0 mm.
- With the guard, no outfit ends the movement still crossed. Without it, tee over skirt ended the squat with 143 crossings.
- This cuffed outfit is not cut like the one in the phase 19 report, which failed Walk. The two must not be compared.
- One run each. Cloth in contact is sensitive to small changes, so the smaller differences may be chance.

**Crossings inside each garment and between them, worst frame:** cuffed top over slim trousers 6436 off and 1613 on in the squat, but 1751 off and **5045 on** in the walk.

**One garment, crossings with itself** (mean per frame, off / on):

| | Walk | Squat |
|---|---:|---:|
| Tee | 133 / 133 | 153 / 107 |
| Darted dress | 0.8 / 0.2 | 0 / 0 |
| Slim trousers | 522 / 398 | 249 / 181 |
| Cuffed top | 157 / 133 | 126 / 152 (worse) |

Many of these start where the arm presses cloth against the trunk. There is no room there, so the body decides.

**Loose sheets without a body**, 240 random substeps: 0 crossings with the guard, 59,653 without.

## What was tried first

- **No priority for the body:** fewest crossings in five of the six (mean 0.1 to 7.7), but cloth ended 26 to 39 mm inside the body, against a limit of 15 mm. Rejected.
- **Priority without pushing:** slim trousers got worse (mean 2.1 to 19.2 in the squat, 5.6 to 17.7 in the walk), because cloth that was crossed stayed crossed. Rejected.
- **How near to the skin counts as the body's cloth:** 2 mm inside, 4 mm and 6.4 mm outside were compared on the six movements above. 4 mm left the fewest crossings in four of them. It was chosen on the same movements it is reported on.

## Limits

- CPU solver only.
- A push is not given a velocity, and what cannot be pushed far enough is crossed for that frame.
- Not tested on the registered garments, the saree or the school uniform.

## Regression of phase 20

Both phase 20 settings off, as they are by default:

- CTest: 154 of 155 passed. `test_boxer_briefs_motion_cloth` fails as before phase 20.
- pytest: 539 passed, 3 failed. The same three agent tests failed with the same messages in the phase 19 run.
- The motion results printed for the boxer briefs, revised skirt, set-in tee, school uniform and imported-clip tests equal those of phase 19 digit for digit (run times left out). The boxer briefs fingerprint is unchanged.
- `test_backend_client_live_server` was not run; it needs a running server.
