# Accessories validation

Results are from the isolated worktree `D:\clo3d-accessories-worktree`: detached HEAD `b3732fc` plus uncommitted, untracked accessory files. Run on 2026-11-12 with MinGW-w64 g++ 12.2.0, RelWithDebInfo.

## 1. Status labels
The labels are not interchangeable. "Strictly motion-validated" means every declared motion limit passes in every clip with no named exceedance.

| Product | Researched | Designed | Implemented | Geometry-tested | Placement-tested | Motion-tested | Strictly motion-validated | Visually reviewed | Persistence-tested | Physically calibrated |
|---|---|---|---|---|---|---|---|---|---|---|
| Spectacles | yes | yes | yes | yes | yes | yes (5 named) | **no** | **no** | yes | no |
| Wristwatch (L/R) | yes | yes | yes | yes | yes | yes (8 named) | **no** | **no** | yes | no |
| Ring, right hand (plain) | yes | yes | yes | yes | yes | yes | **yes** (with the finger-rig caveat, §4.3) | **no** | yes | no |
| Ring, left hand (stone set) | yes | yes | yes | yes | yes | yes (1 named) | **no** | **no** | yes | no |
| Necklace | yes | yes | yes | yes | yes (settled fit) | yes (5 named) | **no** | **no** | yes | **no** (constants estimated) |
| Cap | yes | yes | yes | yes | yes | yes (10 named) | **no** | **no** | yes | no |
| Bracelet | yes | outline only | **no** | — | — | — | — | — | — | — |
| Earrings | yes | **blocked** (lobe geometry not established) | **no** | — | — | — | — | — | — | — |
| Beanie (flexible headwear) | yes | outline only | **no** | — | — | — | — | — | — | — |

**Visually reviewed: none.** The renderer was not integrated, so no product has been seen on screen. Every claim here is numeric.

## 2. Test results
Command: `ctest --test-dir build -L accessories -j 3 --timeout 1800`. Result: **14/14 passed, exit code 0**, 144 s wall time.

| Test | Result | Time |
|---|---|---|
| test_spectacles | Passed | — |
| test_wristwatch | Passed | — |
| test_ring | Passed | — |
| test_necklace | Passed | 6.4 s |
| test_cap | Passed | — |
| test_accessory_serialization | Passed | 6.2 s |
| test_accessory_motion_spectacles | Passed (5 named exceedances) | 43.7 s |
| test_accessory_motion_wristwatch_left | Passed (3 named) | 18.4 s |
| test_accessory_motion_wristwatch_right | Passed (5 named) | 17.1 s |
| test_accessory_motion_ring_left | Passed (1 named) | 12.6 s |
| test_accessory_motion_ring_right | Passed (0 named) | 13.1 s |
| test_accessory_motion_necklace | Passed (5 named) | 31.0 s |
| test_accessory_motion_cap | Passed (10 named) | 25.1 s |
| test_accessory_motion_combined | Passed (named per product) | 89.4 s |

The full project suite was **not** run: it takes about an hour, and no shared file was changed. Footwear, garment and avatar tests were not run in this workstream.

## 3. Geometry (all products)
Every part is checked with `accessory_geometry::validate`: finite, no degenerate triangles, closed, edge-manifold, consistently oriented, positive volume. All parts of all products pass, in every style variant tested.

| Product | Parts | Vertices | Triangles | Other |
|---|---|---|---|---|
| Spectacles | 8 | 3,596 | 7,140 | Front is mirror-symmetric to < 1e-5 m; deterministic bit for bit |
| Wristwatch | 10 | 2,656 | 5,216 | Round and square cases |
| Ring (plain / signet / stone set) | 1 / 2 / 3 | 1,296 / 1,338 / 1,492 | 2,592 / 2,672 / 2,976 | |
| Necklace (18 in, pendant) | 2 | 6,532 | 13,056 | 76 links; one closed component per link |
| Cap | 5 | 3,764 | 7,492 | |

## 4. Fit and placement (bind pose, SMPL neutral)

### 4.1 Spectacles
| Measurement | Value |
|---|---|
| Sellion | y 1.6184, z 0.1121 |
| Front depth from the sellion | 16.3 mm |
| Closest front approach | 3.00 mm (requested 3.0) |
| Pad arms (L/R) | 11.6 / 12.9 mm |
| Temple length to bend (L/R) | 118.4 / 120.3 mm |
| Temples built | 140.0 mm |
| Frame width | 122.5 mm |
| Sellion head weight | 0.997 |

Minimum clearance per part: rims 3.00, lenses 5.68, bridge 14.89, nose pads 0.05, pad arms 0.83, temples 1.85 mm.

A 118 mm temple is refused, honestly: "temples too short to reach behind the ear".

Turned-head test (neck 20°, head −15°/10°, root shift): trackers within 0.1 mm.

### 4.2 Wristwatch
| Measurement | Value |
|---|---|
| Wrist hull girth at the watch | 162.8 mm (left) |
| Case lift | 2.5 mm |
| Strap path | 160.3 mm |
| Case skin weights | elbow 0.80, wrist 0.19 |
| Clearances | case 0.50 mm, strap 0.97–0.99 mm, buckle 3.37 mm |

The buckle originally penetrated by 0.91 mm (frame wrapped round the strap). It was moved to the strap's outer face.

### 4.3 Ring
- **Fitted size:** ISO 8653 62 (left) and 64 (right), i.e. inner circumference 61.8 / 63.6 mm.
- **Finger:** hull girth 53.6 / 54.1 mm. The band is minimum-enclosing-circle fitted; band clearance is 0.48 mm.
- **Weights:** hand + wrist weight 0.9996.
- **Size handling:** a 40 mm size is refused (it would penetrate); a 70 mm size builds as ISO 70.
- **Finger detection:** at 20 mm past the hand joint only 2 loops are found, so the fit fails instead of guessing.

**Limitation:** the SMPL finger section is flattened. A rigid round band that contains it is 8–10 mm larger in circumference than the finger's girth. That is what the mesh implies; it is not a sizing recommendation.

**Finger-rig blocker:** the avatar has no finger joints, and the hand joint never rotates in the clips. The ring follows the finger mesh exactly, but finger articulation is not validated, because it does not exist.

### 4.4 Necklace
| Length | Settled drop below the Neck joint | Notes |
|---|---|---|
| 16 in | 28.9 mm | |
| 18 in (with pendant) | 59.1 mm | Strain 0.02 %, clearance 0.7 mm, build + settle 0.8 s |
| 22 in beaded | 86.2 mm | |

Longer chains hang lower (42 cm → 60 cm: +55 mm). Settling is deterministic.

### 4.5 Cap
| Measurement | Value |
|---|---|
| Band head circumference | 566.8 mm (fitted size 58 cm) |
| Crown height | 90.9 mm |
| Front weight | head 0.998 |
| Minimum clearance | crown 1.83, sweatband 0.36, brim 2.36 mm |

A larger ease gives a taller crown (the shape comes from this head).

## 5. Motion
See [ACCESSORIES_MOTION_MATRIX.md](ACCESSORIES_MOTION_MATRIX.md). Summary of named exceedances:

| Product | Named exceedances | Worst value |
|---|---|---|
| Spectacles | 5 × attachment | 2.39 mm vs 2 mm |
| Watch | 8 × lug gap | 3.16 mm vs 2 mm |
| Ring (left) | 1 × attachment | 1.25 mm vs 1 mm |
| Cap | 8 × penetration, 2 × attachment | 7.67 mm vs 2 mm; 3.92 mm vs 3 mm |
| Necklace | 2 × penetration, 3 × strain | 7.02 mm vs 2 mm; 6.16 % vs 2 % |

There were no non-finite values in any product or clip.

## 6. Persistence (`test_accessory_serialization`, passed)
- Round trip of all five kinds with non-default values.
- Missing fields take the product defaults.
- Five malformed items are skipped one by one with warnings, and the valid items still load: unknown kind, wrong type, out-of-range value, malformed vector, non-object.
- A newer version, a non-object, or a foreign format is refused as a whole.
- Embedding in a legacy outfit that already holds `"footwear"`: every other key is unchanged as JSON.
- An outfit without the key loads with no accessories.
- A broken `"accessories"` value leaves the outfit's other keys readable.

The saree outfit loader itself was not run against these files; it is documented to ignore unknown keys, as it does for `"footwear"`.

## 7. Known limitations
1. **Accessory-to-accessory layering does not exist.** In the combined outfit the spectacle temples pass 9.3 mm into the cap above the ears.
2. **Rigid shells on a non-rigidly corrected body.** SMPL pose correctives move scalp, face and ear skin by several millimetres. Support matching bounds this for spectacles, but the cap sweatband reaches 7.7 mm in the dance clips.
3. **Watch strap vs case.** The strap follows the skin and the case is rigid, so they part at the lugs by up to 3.2 mm.
4. **Necklace.**
   - Not physically calibrated.
   - Contact excludes the upper arms by design.
   - The chain can be flung onto the neck (7 mm penetration, 6 % strain in Jump).
   - It costs about 7 ms/frame, dominated by per-sub-step collider refit.
5. **Ring sizing** on the flattened SMPL finger is about 8–10 mm larger than the girth; there is no finger articulation (§4.3).
6. **Transparent surfaces** (lenses, crystal, gem) are not renderable. Nothing has been rendered or visually reviewed.
7. **Template asymmetry.** Up to 5.4 mm left/right on the head; wrist 161 vs 167 mm. Fits differ slightly by side.
8. **Bracelets, earrings and beanie** were not built.
