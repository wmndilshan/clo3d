# Footwear Reliability Baseline (2026-11-07)

The state before any reliability work: reproduced on the current source, not copied from the earlier report. No footwear source changed before these measurements. Two diagnostics were added first (`diagnostic_footwear_ground.cpp`, `diagnostic_sock_stretch.cpp`); they are not part of the product.

## 1. Workspace

| Item | State |
|---|---|
| Worktree, branch | `D:\clo3d-footwear-worktree`, `feature/footwear-subsystem` |
| Revision | `1b16707`, same as `main`. No commits on the branch; all footwear work is uncommitted |
| Modified | `CMakeLists.txt`, `apps/desktop/CMakeLists.txt`, `AppShell.cpp`, `AppShell.h`, `ViewportRenderer.h`, `main.cpp` |
| Untracked | `cpp/footwear/`, `SockPatternGenerator.h`, `FootwearRenderer.h`, `FootwearSession.h`, `FootwearPanel.h`, 8 documents, 41 captures |
| Build | `build-footwear`, MinGW Makefiles, RelWithDebInfo, dependency sources read from `D:/clo3d/build/_deps` |

**The worktree contains no school-uniform code.** It is based on `1b16707`, and the uniform exists only as uncommitted work in `D:\clo3d`. Uniform compatibility can only be tested in a scratch copy of that tree. The earlier integration copy (`build-footwear/compat`) is out of date: `main.cpp`, `AppShell.*`, `ViewportRenderer.h`, `GarmentSimulation.h`, `DeformableBodyCollider.h` and `cpp/fitting/CMakeLists.txt` have all changed in the main tree since it was taken. Its result does not prove current compatibility.

## 2. Reproduced results

```text
cmake --build build-footwear -j 6                      rc = 0
ctest -L footwear --timeout 6000 -j 3                  rc = 0, 14/14 passed, 824 s
```

All 154 motion metric lines (66 rigid, 88 sock) are numerically identical to the earlier run, apart from timing fields. The simulation is deterministic at this level.

**Full CTest:** not rerun at this point. The last full run (59/60, rc = 8, 4,605 s) was on this same source, per file timestamps. It is rerun on the final source.

### `test_layered_outfit`

Verified by control, not by the old report: built from a pristine `git archive HEAD` with no footwear code (`build-footwear/head_control`), it fails the same way.

```text
CLO3D_CHECK FAILED: move < 1e-6f && sim.kinematicClothAttachments() == s.clothAttachments.size()
  at cpp/fitting/tests/test_layered_outfit.cpp:94      rc = 127 run directly
```

So it is a failure of the baseline commit, independent of footwear.

## 3. How named exceedances work

`test_footwear_motion` and `test_sock_motion` compare each metric with its declared limit. An exceedance prints `EXCEEDED ... (named)` or `(UNNAMED)`. Unnamed exceedances fail the test; named ones, listed per clip and metric in `*_known_limitations.inc`, do not. A named entry that no longer occurs prints as stale when the whole suite runs. The `within` field of each metric line is the **strict** result and ignores naming. A passing CTest therefore does **not** mean every clip is within limits.

Reproduced: 32 named (18 rigid, 14 sock), 0 unnamed, 0 stale.

## 4. Strict motion results at baseline

| Item | Accurate, strict | Interactive, strict | Exceeds |
|---|---|---|---|
| Each of 6 products | 8/11 | Not applicable | Ground excess, 5.80–7.26 mm on Walk, Dance step, Dance turn |
| Crew socks | 11/11 | 4/11 | – |
| Ankle socks | 9/11 | 1/11 | Stretch p95 0.2022, 0.2007 |
| Knee-high socks | 6/11 | 2/11 | Stretch p95 up to 0.241 |
| No-show socks | 4/11 | 0/11 | Stretch p95 up to 0.241 |

Rigid and hybrid footwear has no substeps: it is a function of the pose, so Interactive and Accurate are the same result.

## 5. Experiment: ground excess

`diagnostic_footwear_ground` reports the vertex and foot orientation at each clip's worst frame.

| Product | Thickness | Clip | Excess mm | Worst vertex | Foot pitch |
|---|---|---|---|---|---|
| Slipper | 16.2 mm | Walk | 7.13 | Rear edge, 12 mm behind the heel | 7.7° toes up |
| Slipper | | Dance turn | 7.26 | Rear edge, 12 mm behind | 6.7° |
| Sneaker | 30.2 mm | Walk | 5.91 | Rear edge, 4 mm behind | 7.7° |
| Sneaker | | Dance turn | 6.22 | Rear edge, 4 mm behind | 6.7° |

Every exceedance is the **rear bottom corner of the sole during a heel strike**.

**This corrects the earlier report**, which blamed sole thickness and width and said IK was required. Thickness is not the cause: the thinnest sole has the largest excess. The bare heel is rounded and pivots on a contact point about 30 mm forward of its end, while the sole has a square back edge overhanging it. Check: 42 mm × sin 7.7° = 5.6 mm, against 7.1 measured with its share of the crossfade. Real shoes bevel the heel for this reason. Sole contact is deterministic per frame (a function of the pose), so tunnelling and contact sampling do not apply.

## 6. Experiment: sock stretch

`diagnostic_sock_stretch`, worst clips, production p95 definition. `skin_only` is the strain if every particle sat exactly on its skin anchor: what the body's own deformation forces, whatever the cloth does.

| Trial | No-show, Dance turn | Knee-high, Jump | Crew, Jump |
|---|---|---|---|
| Base: worst p95 | 0.241 | 0.241 | 0.187 |
| `skin_only` p95 | 0.192 | **0.206** | 0.178 |
| Retention radius ×1.5 | 0.251 | 0.250 | 0.199 |
| Retention radius ×2.5 | 0.270 | 0.258 | 0.223 |
| Ease +2 % | 0.204 | 0.225 | 0.170 |
| Ease +4 % | Pattern folded | 0.210 | 0.157 |
| Cuff ease = main ease | 0.219 | 0.236 | 0.182 |
| Friction 0 | 0.253 | 0.212 | 0.181 |

Where edges over 15 % sit at the worst frame:

| Style | Leg | Ankle | Heel and sole | Forefoot |
|---|---|---|---|---|
| No-show | 0 | 11 | 127 | 63 |
| Knee-high | 896 | 105 | 41 | 28 |
| Crew | 146 | 102 | 54 | 36 |

Conclusions:

1. Most stretch is the **avatar's skin deforming**. In knee-high Jump the skin alone exceeds the limit.
2. Retention is not the source: loosening it makes stretch worse.
3. Ease and, for long tubes, friction are what reduce it. The defaults of −2 % and −5 % work against a floor that is already at the limit.
4. A positive-ease no-show pattern folds in the flat development, which aborts the build. That is a robustness defect.

## 7. Known issues carried into the work

- `SockRetention` bounds slip by design, so the slip metric does not independently show fit retention.
- No per-frame sock-against-shoe or garment-against-shoe measure exists.
- Garments do not collide with footwear.
- Sock toes pinch and show skin spots. The closure sits at the big toe's x position, pulling the cloth across the lateral toes.
- The tongue is a rectangular strap section, which is why it looks blocky.
- Outfit loading does not apply embedded footwear.
- The cloth shader limits specular roughness to at least 0.5, so patent leather and metal cannot look right through it.
