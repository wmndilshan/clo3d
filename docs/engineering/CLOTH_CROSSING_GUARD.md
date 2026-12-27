# Keeping cloth from passing through cloth (phases 20 and 21, 2026-12-27)

Code: [ClothCrossingGuard.h](../../cpp/physics/ClothCrossingGuard.h), used by [GarmentSimulation.h](../../cpp/fitting/GarmentSimulation.h). Test: [test_cloth_crossing_guard.cpp](../../cpp/physics/tests/test_cloth_crossing_guard.cpp).

**Off by default**, for every document, registered garment and new design. Turn it on with "Cloth stays on its side" under "Seams and friction", or with the document parameter `crossingGuard`.

**In short** (phase 21, 6 designed outfits, 3 movements, 3 slightly different starts each)

- Garments worn over each other cross about **39 % less** (×0.61; likely range 0.45 to 0.83). Fewer crossings in 15 of 18 scenes, more in 2.
- It helps ordinary outfits: a tee over trousers or a skirt, a cuffed top over slim trousers. It does **not** rescue outfits that already fail: a loose denim top over a tee, a dress over trousers, three garments.
- No clear effect on the saree (×0.95, 0.82 to 1.10, 25 pairs of runs) and a small one on the school uniform (×0.90, 0.82 to 0.99, 9 pairs), which has few crossings anyway.
- It costs 33 to 85 ms per frame on an idle machine, 37 to 40 % less than the first version.
- It gives no guarantee for a dressed body: cloth that the body pushes keeps its way, even through other cloth.

**Status: an option for ordinary outfits of two garments. Not ready to be a default** (see the end).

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

**Finding the pairs.** One tree of boxes over all triangles is built per frame and refitted in every substep. Each particle and each edge belongs to one triangle, so a pair is found once. The boxes are compared with SSE2 where the compiler offers it, otherwise by plain code. The search for cloth that a push might reach is limited to 5 cm around the pushing points, and repeated over all cloth if a push leaves that area.

**Never into the body.** Cloth that is pushed is checked against the body like cloth that is held back. If three rounds do not settle it, the points still inside get back the motion the solver gave them, and that cloth counts as crossed. The first version did not check pushed cloth: in one run of 54 cloth of the tee and skirt outfit ended **33.3 mm inside the body** (limit 15 mm). `neverIntoTheBody()` in the test fails on the first version.

## Measured

Standard avatar, CPU solver, 25 mm spacing, all settings of designed garments on, unchanged motion limits. "Crossings" are edges of one garment passing through triangles of the other, averaged over all frames.

**Why several runs.** Cloth in contact is sensitive: starts that differ by about 0.01 mm give very different counts. The cuffed top in Walk, without the guard, gave 5, 86 and 46 crossings. A single run cannot show whether something helped. Every scene was therefore run from three starts, the same three for each version, and the scenes were compared in pairs. The range is ±2 standard errors over the scenes.

| Outfit | Bend, off / on | Walk, off / on | Squat, off / on | Runs over a limit, off / on (of 9) |
|---|---:|---:|---:|---:|
| Tee over skirt | 1.9 / **0.0** | 12.7 / **1.1** | 40.9 / **12.5** | 0 / 0 |
| Tee over straight trousers | 0.9 / **0.1** | 2.6 / **0.1** | 10.1 / **3.8** | 0 / 0 |
| Tee over slim trousers | 0.2 / 0.1 | 13.7 / **2.4** | 3.5 / 6.4 (worse) | 0 / 0 |
| Cuffed top over slim trousers | 0.2 / 0.2 | 45.9 / **27.5** | 43.5 / **28.5** | 3 / **0** |
| Dress over straight trousers | 22.5 / **10.5** | 53.0 / **37.7** | 156.8 / 404.2 (worse) | 7 / 5 |
| Loose denim top over tee | 43.4 / **15.8** | 551.8 / 500.3 | 390.1 / 299.5 | 9 / 9 |
| **All, compared in pairs** | | | **×0.61 (0.45 to 0.83)** | **19 / 14 of 54** |

Crossings within one garment: ×0.72 (0.58 to 0.89). Pairs left unresolved: 0. Deepest point in the body with the guard: 8.0 mm, as without it.

| Registered garments and three layers | Bend, off / on | Walk, off / on | Squat, off / on | Runs over a limit, off / on (of 9) |
|---|---:|---:|---:|---:|
| Saree | 519 / 819 | 1006 / 786 | 1329 / 1281 | 0 / 1 |
| School uniform | 3.4 / 2.8 | 3.7 / 3.8 | 4.1 / 3.2 | 0 / 0 |
| Straight trousers, long tee, loose denim top | 350 / 182 | 773 / 1023 | 1156 / 1141 | 9 / 9 |
| All, compared in pairs | | | ×0.89 (0.71 to 1.12), no clear effect | 9 / 10 of 27 |

**The one saree failure** was a blouse seam that opened by 23.4 mm for a moment. The guard did not move those points: the seam was open when the solver handed the substep over. With 11 starts for Walk and for Squat, the saree went over a limit **3 times in 22 without the guard and 2 times in 22 with it**, each time only by a seam gap of 16 to 32 mm (limit 15 mm). In 22 runs each, the deepest point in the body was 10.7 mm without and 12.6 mm with the guard (limit 15 mm). It is a weakness of the solver that single runs had not shown: the body can push one point of a stitch away and leave the other (see the phase 21 report).

**Two outfits are out of its reach.** The loose top and the three layers fail every run either way: stretch p95 is 23 to 91 % where 20 % is allowed.

### Cost

The same recorded movements, one program, idle machine (i7-6700HQ, 4 cores), per frame of 8 substeps:

| Outfit | First version | Now |
|---|---:|---:|
| Tee over skirt | 53.0 ms | **33.1 ms** |
| Cuffed top over slim trousers | 73.6 ms | **44.3 ms** |
| Three garments, 6395 particles | 135.8 ms | **85.4 ms** |

Nine tenths of the old cost was the search for pairs, not the collision checks. The result is bit for bit the same except where the two changes above act. With several simulations sharing the processor the guard took 57 ms on average in a step of 558 ms (91 ms before). Other computers were not measured.

Tried and dropped: keeping lists of near pairs from one substep to the next (slower), other cell sizes for the old search (no gain), leaving out cloth that already lies behind the inner garment (no improvement: ×1.21, 0.87 to 1.69).

## What was tried first

- **No priority for the body:** fewest crossings in five of the six (mean 0.1 to 7.7), but cloth ended 26 to 39 mm inside the body, against a limit of 15 mm. Rejected.
- **Priority without pushing:** slim trousers got worse (mean 2.1 to 19.2 in the squat, 5.6 to 17.7 in the walk), because cloth that was crossed stayed crossed. Rejected.
- **How near to the skin counts as the body's cloth:** 2 mm inside, 4 mm and 6.4 mm outside were compared on the six movements above. 4 mm left the fewest crossings in four of them. It was chosen on the same movements it is reported on.

## Limits

- CPU solver only.
- A push is not given a velocity, and what cannot be pushed far enough is crossed for that frame.
- The standard avatar and three movements only. No other body shapes, no real garments.

## What is needed before it can be a default

1. Outfits that fail for other reasons have to be solved first: room for thick layers over each other, and sleeves that give way to what is under them.
2. The seams of the saree blouse that jump open for a moment without the guard as well.
3. A cost low enough for live work. The search runs on one core; spreading it over several is the next step.
4. The same comparison on more bodies and movements.


## Regression of phase 20

Both phase 20 settings off, as they are by default:

- CTest: 154 of 155 passed. `test_boxer_briefs_motion_cloth` fails as before phase 20.
- pytest: 539 passed, 3 failed. The same three agent tests failed with the same messages in the phase 19 run.
- The motion results printed for the boxer briefs, revised skirt, set-in tee, school uniform and imported-clip tests equal those of phase 19 digit for digit (run times left out). The boxer briefs fingerprint is unchanged.
- `test_backend_client_live_server` was not run; it needs a running server.

The regression of phase 21 is in [PHASE_21_IMPLEMENTATION_REPORT.md](PHASE_21_IMPLEMENTATION_REPORT.md).

## Measured in phase 20: one run each, superseded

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
