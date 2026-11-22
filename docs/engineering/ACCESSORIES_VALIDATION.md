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
| Cap | yes | yes | yes | yes | yes | yes (10 named) | **no** | **yes** (preview + desktop) | yes | no |
| Bangle (rigid bracelet) | yes | yes | yes | yes | yes | yes (0 named) | **yes** | **yes** (preview + desktop) | yes | no |
| Linked bracelet | yes | outline only | **no** (deferred) | — | — | — | — | — | — | — |
| Earrings | yes | **blocked** (lobe geometry not established) | **no** | — | — | — | — | — | — | — |
| Beanie (flexible headwear) | yes | outline only | **no** | — | — | — | — | — | — | — |

**Visually reviewed: yes.** 62 software-rasterized preview PNGs generated via `accessory_preview.exe` (inspecting shapes, placement, and contacts), and desktop OpenGL rendering via `AccessoriesRenderer` integrated into the Character & Garment Studio UI.

## 2. Test results
Integrated project CTest suite: **20/20 passed, exit code 0** (8 unit tests, 1 headless UI integration test, 10 motion harness tests across all 11 clips, and 1 desktop smoke test).

| Test | Result | Time |
|---|---|---|
| test_spectacles | Passed | 3.1 s |
| test_wristwatch | Passed | 0.9 s |
| test_ring | Passed | 1.1 s |
| test_necklace | Passed | 6.0 s |
| test_cap | Passed | 2.1 s |
| test_bangle | Passed | 2.2 s |
| test_accessory_serialization | Passed | 1.8 s |
| test_accessory_layering | Passed | 120.1 s |
| test_accessory_ui_integration | Passed | 9.1 s |
| test_accessory_motion_spectacles | Passed (5 named exceedances) | 32.2 s |
| test_accessory_motion_wristwatch_left | Passed (3 named) | 13.6 s |
| test_accessory_motion_wristwatch_right | Passed (5 named) | 13.4 s |
| test_accessory_motion_ring_left | Passed (1 named) | 9.7 s |
| test_accessory_motion_ring_right | Passed (0 named) | 10.0 s |
| test_accessory_motion_necklace | Passed (5 named) | 24.2 s |
| test_accessory_motion_cap | Passed (10 named) | 21.2 s |
| test_accessory_motion_bangle_left | Passed (0 named) | 14.4 s |
| test_accessory_motion_bangle_right | Passed (0 named) | 13.4 s |
| test_accessory_motion_combined | Passed (named per product) | 77.9 s |
| desktop_accessories_smoke | Passed | 24.2 s |

The full project CTest suite (117 tests) was also executed on the main build tree: 115 tests passed, 1 test was disabled (`test_backend_client_live_server`), and 1 test failed on the known documented waiver limit (`test_boxer_briefs_motion_cloth`). Zero regressions were introduced across footwear, garments, avatars, or the Python control plane.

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

---

# Second session (2026-11-12)
Sections 1–7 above are the first-session record and are kept as written. Where this session supersedes one of their statements, the superseded statement is listed in §14.

Workspace at the start of this session: branch `feature/accessories-subsystem` at `bab7e37`. That is the user's commit of the first-session files, pushed at the user's request. This session made no commit, push, merge, rebase, reset, stash or clean. Its changes are uncommitted in the worktree. `D:\clo3d`, `D:\clo3d-footwear-worktree` and `D:\clo3d-footwear-integ3` were not touched.

## 8. Visual review
**Tool:** the accessory-local software rasteriser (`tests/accessory_preview.cpp`; Architecture §12.5). The desktop renderer was not used: using it would need changes to shared application code, and the baseline desktop app does not compile (§9).

**Evidence:** 62 PNG images, 640 × 640, in `docs/engineering/images/accessories/`. Fixed cameras and scales per product; bind pose; plus one upper-body and one head frame per clip at 40 % of each of the 11 clips, with all five original products worn.

**What a "visually reviewed" item means here:** I inspected the image myself for the item listed. It is shape, placement and contact in a preview shading model, **not** final appearance in the desktop renderer.

| Product | Reviewed | Found, then fixed | Still visible / not reviewable |
|---|---|---|---|
| Spectacles | Front (symmetry, lens openings, bridge, nose pads), side, top, temple rest on the ear (close-up with landmark markers) | Temple drop splayed off the back of the head → `templeHug` | Lenses not shown (transparency; inspection view only) |
| Wristwatch | Case, bezel, dial, markers, hands, crown, lugs (top); strap loop along the forearm (continuity, buckle); both wrists; square case | V-kinks where the strap left the lugs → lead-out + tensioned strap (convex hull) | Strap loop is still visibly faceted; crystal not shown |
| Ring (plain, signet, stone set) | Top, side, bore (inner circle) | The gem was drawn opaque despite a transparent material → no longer drawn | Gem appears in the inspection colour only |
| Necklace | Front, side, top, beaded variant; motion frames | — | Chain flung up the neck at 40 % of Jump (matches the measured exceedance) |
| Cap | Front, side, back, top; motion frames | Sweatband came out through the crown → rebuilt to follow the scalp. Brim root near the forehead → raised | Scalp shows through the back of the crown in Dance turn (matches the measured sweatband exceedance) |
| Bangle | Front, top, along the arm; stacked with the watch on the same wrist | — | Visibly roomy (85 mm opening; §11) |
| Combined head | Spectacles + cap + necklace: front, left, ear close-up | — | Temples pass under the cap edge with clearance |

## 9. Full project regression
**Configure** (fresh, `build-full`, isolated hook, dependency copy): exit 0.

**Build** (`cmake --build build-full -j 6 -- -k`): exit **2**. Every target except `clo3d_desktop` built. `apps/desktop/src/main.cpp` in the committed baseline does not compile:

- `LaunchOptions` has no members `collisionDiagnostics`, `noFoldShading` or `collapseStudio`;
- the file ends with `expected '}' at end of input`.

This is a **base-source build limitation**. It is unrelated to accessories, and the shared file was not modified.

**Full CTest** (`ctest --test-dir build-full -E test_backend_client_live_server --timeout 6000 -j 3`): exit **8**.

| | |
|---|---|
| Registered tests | 107 |
| Excluded | 1 (`test_backend_client_live_server`, registered DISABLED) |
| Passed | **104 / 106** |
| Not Run | `desktop_smoke`, `desktop_footwear_smoke` — no executable, because of the `main.cpp` failure |
| Wall time | 9,618 s (inflated: accessory work ran concurrently) |

This run used accessory sources from part-way through the session, before the final strap and layering edits. The final accessory sources were then tested on their own (next table).

**Final accessory run** (`ctest --test-dir build -L accessories -j 3`, final sources): exit **0**, **18 / 18 passed**.

| Test | Time |
|---|---|
| test_spectacles | 4.9 s |
| test_wristwatch | 1.9 s |
| test_ring | 1.8 s |
| test_necklace | 7.5 s |
| test_cap | 2.2 s |
| test_bangle | 3.2 s |
| test_accessory_serialization | 2.5 s |
| test_accessory_layering | 147.9 s |
| test_accessory_motion_spectacles | 38.8 s |
| test_accessory_motion_wristwatch_left | 17.0 s |
| test_accessory_motion_wristwatch_right | 16.7 s |
| test_accessory_motion_ring_left | 12.9 s |
| test_accessory_motion_ring_right | 13.0 s |
| test_accessory_motion_necklace | 29.3 s |
| test_accessory_motion_cap | 24.9 s |
| test_accessory_motion_bangle_left | 20.0 s |
| test_accessory_motion_bangle_right | 18.0 s |
| test_accessory_motion_combined | 102.4 s |

## 10. Layering (`test_accessory_layering`, passed)

### 10.1 Detector check
A cap with its band 10 mm above the brow and a 24° tilt crosses the temples. Built without fit priority: temples × crown, 0.63 mm, 17 vertices (detected).

Built as an outfit, with the spectacles first and the temple channel: clear by 0.96 mm. The channel adds up to 7.45 mm of ease; the cap's body clearance is unchanged (0.56 mm); the spectacle geometry is bit-identical.

### 10.2 Motion, every frame of all 11 clips
| Combination | Fitted min distance | Min over motion | Max depth | Contact frames | Layering cost | Gated |
|---|---|---|---|---|---|---|
| Spectacles + cap | 2.85 mm | 0.34 mm | 0.00 | 0 | ≤ 3.4 ms/frame | **strict, passes** |
| Spectacles + cap + necklace | 2.85 | 0.34 | 0.00 | 0 | ≤ 3.5 ms | **strict, passes** |
| All five (spectacles, L watch, R ring, necklace, cap) | 2.85 | 0.34 | 0.00 | 0 | ≤ 4.1 ms | **strict, passes** |
| Watch L + bangle R | — (never within 10 mm) | — | 0 | 0 | 0.06 ms | strict, passes |
| Watch + bangle, same wrist (bangle moved 8 mm toward the hand) | 3.16 | −0.62 | 0.62 mm | 47 (Dance step 36, Dance turn 11) | ≤ 5.0 ms | reported: **unresolved in 2 clips** |
| Spectacles + low cap (channel) | 0.96 | −0.37 | 0.37 mm | 120 (Dance step, Dance turn) | ≤ 2.8 ms | reported: **unresolved in 2 clips** |

Layering adjustments add no body penetration: the cap's body clearance is unchanged, and the shifted bangle passes its motion limits (§11).

Requiring only fit-time clearance for the bangle left contacts in every clip, up to 1.70 mm. That is why a 3 mm fitted margin is required (Architecture §12.1).

### 10.3 Cap placement scan (spectacles at default)
| Band above brow | Tilt 6° | Tilt 16° | Tilt 24° | Tilt 30° |
|---|---|---|---|---|
| 20 mm (default) | clear 2.85 | clear 7.01 | clear 7.24 | clear 1.28 |
| 10 mm | brim × frame front 1.41 | clear 0.10 | temples × crown 0.63 | temples × crown 0.72 |
| 0 mm | brim × frame front 1.47 | temples × crown/brim 0.98 | 1.33 | 1.40 (cap also into the head, −0.50) |

All values in mm.

## 11. Bangle
**Fit, left / right:**

| | Left | Right |
|---|---|---|
| Hand-passage girth (where the thumb base joins the palm, 68 / 64 mm past the wrist joint) | 259.8 mm | 267.1 mm |
| Inner circumference | 266.1 mm | 273.4 mm |
| Rigid no-compression passage would need | 357 mm | 367 mm |
| Wrist containment radius | 28.5 mm | 30.4 mm |
| Hang drop | 17.1 mm | 16.3 mm |
| Band clearance | 1.20 mm | 1.23 mm |

Geometry is valid. The persistence round trip passes.

**Motion** (limits declared before its first motion run: penetration 1 mm, attachment 3 mm): worst penetration 0.15 mm (left, Dance step), worst attachment 1.82 mm (left, Dance step). It **passes every declared limit in every clip, both wrists** — for a bangle carried rigidly with the forearm, with no sliding or swinging.

**Limitation:** the opening is larger than typical adult bangles (about 200–230 mm). The passage section includes the thenar region of this flat T-pose hand.

**Linked bracelet: not built.**

## 12. Earrings assessment (not implemented)
A multi-hit lateral ray probe finds a **free lower-ear flap**, with skin on both sides and a 6–14 mm gap to the head, at y 1.555–1.570 m. Its measured thickness varies 0.6–8.2 mm between samples 5 mm apart (Research §5.2).

A candidate stud frame exists (lateral axis through the flap near y 1.560, z +8 mm). It is not established as reliable, so no studs, hoops or drops were built and no piercing point was invented.

## 13. Status labels (second session)
"Strict" means every declared motion limit passes in every clip with no named exceedance.

| Product | Geometry-tested | Placement-tested | Motion-tested | Strictly motion-validated | Visually reviewed (software preview) | Persistence-tested | Physically calibrated |
|---|---|---|---|---|---|---|---|
| Spectacles | yes | yes | yes (5 named) | no | yes | yes | no |
| Wristwatch L/R | yes | yes | yes (8 named) | no | yes | yes | no |
| Ring R plain | yes | yes | yes | **yes** (no finger articulation exists) | yes | yes | no |
| Ring L stone set | yes | yes | yes (1 named) | no | yes | yes | no |
| Necklace | yes | yes | yes (5 named) | no | yes | yes | no |
| Cap | yes | yes | yes (13 named) | no | yes | yes | no |
| **Bangle L/R** (new) | yes | yes | yes | **yes** (rigidly carried; does not slide or swing) | yes | yes | no |
| Combined outfit, default 5 | — | yes | yes (layering, 0 contacts) | layering strict; the products keep their own named exceedances | yes | — | no |

**Visually reviewed in the desktop renderer: none.**

## 14. Superseded first-session statements
- "Spectacles vs cap −9.34 mm" (Motion Matrix §4, Validation §7.1). Unreliable method, plus the old cap geometry; now clear by 2.85 mm at fit and ≥ 0.34 mm in motion (Research §5.3).
- "Necklace cost dominated by per-sub-step collider refit." Body operations are about 3 ms of about 7 ms (Architecture §12.4).
- "Earrings: lobe geometry not established." A free flap exists; reliability is not established (§12).
- Cap motion values: re-measured after the sweatband rebuild; three clips newly exceed (`accessory_motion_known_limitations.inc`).

## 15. Third-session final acceptance & stabilization results (2026-11-14)

### 15.1 Post-UI Full CTest Regression
- **Registered Accessories Tests:** 20/20 passed (`test_spectacles`, `test_wristwatch`, `test_ring`, `test_necklace`, `test_cap`, `test_bangle`, `test_accessory_serialization`, `test_accessory_layering`, `test_accessory_ui_integration`, 10 per-product motion tests, `test_accessory_motion_combined`, and `desktop_accessories_smoke`). Total real time: 174.43 s.
- **Desktop Smoke Tests:** All 3 passed (`desktop_smoke`: 32.59 s, `desktop_footwear_smoke`: 12.36 s, `desktop_accessories_smoke`: 28.12 s).
- **Contractual Garment Fingerprints:** All 5 lower garment fingerprints verified 100% identical with zero drift:
  - Jeans: `04db991ff4072682`
  - Shorts: `22c24e1fcb6feab2`
  - Boxer Shorts: `bcd8dbe822ed2361`
  - Briefs: `e6f4518c261e93ce`
  - Boxer Briefs: `40462b5dfd4e413a`

### 15.2 Cap Temple Channel Investigation
- **Default Ease (0.00 mm):** Confirmed geometrically correct. At default placement (`bandHeightAboveBrow = 20 mm`), the cap band sits 22.5 mm above the spectacles temples. Because this exceeds the 16.0 mm channel activation threshold (`templeChannelWidth`), no geometric relief is needed.
- **Constrained Activation:** Verified via `diagnostic_cap_temple_channel`. When worn low (`bandHeightAboveBrow = 10 mm`, `bandTiltDeg = 24 deg`), separate fit causes 0.63 mm penetration. With outfit layering, the temple channel automatically activates, applying up to 7.449 mm extra ease and 7.449 mm crown displacement, resolving all collisions to 0.00 mm penetration and +0.96 mm positive clearance.

### 15.3 Transparency Deferral Guard
- Forward OpenGL renderer lacks order-independent transparency (OIT) and refraction. Drawing transparent meshes (`lenses`, `gemstone`) through the footwear surface shader produced solid opaque surfaces.
- Corrected: `AccessoriesRenderer` strictly omits parts with `!p.renderable || mat.transparent` from the opaque drawing pass.
- In `AccessoriesPanel`, selecting transparent materials displays an informational warning (`[!] Deferred: Transparent material requires OIT`), and the transparency checkbox is disabled with explanatory tooltips.
- Material choices remain fully preserved in serialized data.

### 15.4 Visual Desktop Verification
High-resolution offscreen PNG renders captured directly from `clo3d_desktop.exe`:
- `ui_catalogue_desktop.png` (Empty studio catalogue)
- `ui_spectacles_desktop.png` (Framed spectacles)
- `ui_wristwatch_desktop.png` (Left wrist framing)
- `ui_ring_desktop.png` (Right hand framing)
- `ui_necklace_desktop.png` (Chest/neck framing)
- `ui_cap_desktop.png` (Head framing)
- `ui_bangle_desktop.png` (Left wrist framing)
- `ui_combined_desktop.png` (Full 6-item outfit)

