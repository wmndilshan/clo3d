# Garment Library: Implementation Plan

Status on 2026-11-10. This is the plan for the garment library expansion. The table records what exists today; everything not marked as built is planned.

## Order and status

| Phase | Item | Base (GARMENT_LIBRARY_ARCHITECTURE.md) | Status |
|---|---|---|---|
| 1 | School uniform reliability | — | Done for this phase: SCHOOL_UNIFORM_RELIABILITY_FINAL.md |
| 2 | Architecture assessment | — | Done: GARMENT_LIBRARY_ARCHITECTURE.md |
| 3 | Boxer shorts | Trouser block, `TrouserStyle::boxerShorts` | **Built, desktop-selectable, motion-tested** (GARMENT_LIBRARY_UNDERWEAR.md) |
| 3 | Briefs, simple women's briefs | New briefs block (leg opening along the crotch curve, gusset) | Not started |
| 3 | Boxer briefs | Trouser block, negative ease | Not started: needs the close-fit stretch acceptance |
| 3 | Camisole / undershirt | Tee or bodice block | Not started |
| 3 | Swim briefs, swim shorts, one-piece, two-piece | Briefs block, trouser block, bodice | Not started: needs anisotropic stretch and close-fit acceptance |
| 3 | Tank top, long-sleeve shirt, tunic, straight long dress | Tee, blouse and skirt blocks | Not started |
| 4 | Lungi | Draped textile (wrap, tuck) | Not started |
| 4 | Kameez, salwar, salwar kameez, dupatta integration | Bodice + skirt blocks, trouser block (gathered leg), existing dupatta | Not started |
| 4 | Long frocks (A-line, gathered, empire) | Uniform bodice + gathered skirt | Not started |
| 4 | Abaya, burqa-style outer garment, hijab | Large bodice/skirt panels, draped textile | Not started: head draping not evaluated |
| 5 | Military shirt, trousers, cargo pockets, belt, jacket, camouflage | Blouse block, trouser block, attachments | Not started |
| 6 | Desktop family controls, single-garment persistence, layered outfits | `AppShell`, `SareeOutfit` JSON | Not started; the construction tree now shows the actual garment name |

## Rules for every item

These follow AGENTS.md and the mission brief.

1. **Use the real pipeline.** Pattern → sewing → fit → XPBD → render. No meshes made outside it.
2. **Garment-scoped settings only.** Global solver defaults and existing garment defaults stay unchanged.
3. **Validate before moving on.** Each garment passes `test_new_garment_motion_cloth <garment>` (11 clips, Accurate gated, Interactive reported) before the next one starts. A waiver names one metric for one clip, with evidence.
4. **Report one implementation document per family:** panels, seams, sizing, fabric (estimated), fit, attachments, collision, rendering, persistence, tests, motion results and limitations.
5. **Make no claims of pattern accuracy, cultural authenticity or calibrated fabric** without independent references.

## Design questions to settle first

- **Close-fit stretch limit:** how to separate intended pre-tension from strain in motion (for example, strain relative to the fitted rest state).
- **Anisotropic materials:** whether XPBD stretch gets per-direction stiffness, garment-scoped and measured.
- **Single-garment persistence format:** extend the outfit JSON, or add a garment JSON.

## 2026-11-10 (later): status after the reliability follow-up

| Milestone | Status |
|---|---|
| A. Audit and baseline | Done. HEAD `b71701f`; no source change since the 59/59 run; the pre-existing whitespace change in `python/providers/parametric_provider.py` is preserved |
| B. School uniform follow-up | Root causes recorded, no further fix (SCHOOL_UNIFORM_RELIABILITY_FINAL.md, dated section). The Interactive Pose point seam gap is a one-frame armpit pinch; no defensible mode-specific margin exists |
| C. Boxer shorts | **Not fixed.** The stretch is motion-induced (the fitted-state metric agrees), front-panel and waistband, block-level (the denim shorts show it too), and insensitive to four pattern variants. The waiver stays (GARMENT_LIBRARY_UNDERWEAR.md, dated section) |
| Close-fit prerequisites | The fitted-state stretch metric is added (reported). The directional-stretch extension is designed, not built (GARMENT_LIBRARY_ARCHITECTURE.md) |
| D. Briefs | **Not started.** It needs a new briefs block (leg opening along the crotch curve, front, back, gusset and waistband panels, leg bindings), a stretch material decision, and a documented close-fit gate based on the fitted-state metric |
| E, F | Not started |

**Next action:** the briefs block as a single vertical slice. In order: pattern and seam unit tests, the fit, the 11-clip motion test in both modes, desktop selection, then the documentation.

## 2026-11-10 (briefs): Milestone D

| Item | Status |
|---|---|
| Briefs | **Implemented, unit-tested, fit-tested, motion-tested. Not strictly motion-validated** (Accurate 10 / 11 strict plus Spin, penetration fraction waived; Interactive 6 / 11). Visually reviewed in the fitted state only. Not physically calibrated. Desktop-selectable (`--garment briefs`). Not persisted. BRIEFS_IMPLEMENTATION_AND_VALIDATION.md |
| Close-fit stretch limit | Decided: the motion gate stays the general flat-pattern limit (20%). The fit stage has a provisional 15% gate for the briefs. The fitted-state metric is reported, not gated |
| Directional stretch | Not needed for this slice (measured insensitivity); not implemented |
| Boxer briefs, camisole, swimwear, other phases | Not started |

**Next action:** before swimwear, which depends on stretch, the missing ingredient is a representation of elastane stretch reserve. Today's presets saturate. That calls for a measured material, and possibly a deliberately compliant preset with its own validation. It is a materials task, not a pattern task.
