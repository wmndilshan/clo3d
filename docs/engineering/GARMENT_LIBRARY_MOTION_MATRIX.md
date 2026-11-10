# Garment Library: Motion Matrix

Status on 2026-11-10. These are new library garments under the 11 ZD_ECN clips. Accurate (8 substeps) is gated with the unchanged `Limits{}`; Interactive (4 substeps) is reported.

| Garment | Accurate strict | Accurate named exceptions | Interactive within | Source |
|---|---|---|---|---|
| Boxer shorts | 10 / 11 | Dance mandiya: stretch p95 22.8% | 5 / 11 (stretch p95 up to 28.6%) | GARMENT_LIBRARY_UNDERWEAR.md, CTest `test_boxer_shorts_motion_cloth` |

Per-clip values: GARMENT_LIBRARY_UNDERWEAR.md.

**No other new garment exists yet.** Briefs, boxer briefs, the camisole, swimwear, casual tops and dresses, the traditional families and the uniform family were not implemented, so they have no motion results (GARMENT_LIBRARY_IMPLEMENTATION_PLAN.md).

**Idle** was not run separately. The test's clips are the 11 ZD_ECN motions, and each starts with a crossfade from the fitting pose.

## 2026-11-10 (later): fitted-state stretch (reported, not gated)

Stretch p95 over the flat pattern (gated) and over the fitted state (reported):

| Garment | Mode | Clips within all limits | Worst stretch p95, flat-pattern / fitted-state |
|---|---|---|---|
| Boxer shorts | Accurate | 10 / 11 (Dance mandiya waived, stretch) | 22.8% / 22.8% (Dance mandiya) |
| Boxer shorts | Interactive | 5 / 11 | 28.6% / 27.1% (Jump) |
| Denim shorts (existing, for comparison) | Accurate | 9 / 11 | 26.0% / 23.5% (Dance mandiya) |
| Denim shorts | Interactive | 6 / 11 | 26.0% / 23.3% (Dance mandiya) |

Analysis: GARMENT_LIBRARY_UNDERWEAR.md (dated section).

**Denim shorts Accurate:** 9 of 11 clips are within all limits. The two exceptions are both named waivers:

- Dance mandiya: stretch;
- Spin: penetration fraction.

So the gated test passes.

## 2026-11-10 (briefs)

| Garment | Mode | Clips within all limits | Named exceptions | Worst stretch p95, flat / fitted-state |
|---|---|---|---|---|
| Briefs | Accurate (gated) | 10 / 11 strict | Spin: penetration fraction 2.19% (waived; not strict) | 19.6% / 19.1% (Jump), 19.6% / 19.3% (Dance turn) |
| Briefs | Interactive (reported) | 6 / 11 | — | 34.5% / 34.2% (Jump) |

Per-clip values: BRIEFS_IMPLEMENTATION_AND_VALIDATION.md, section 6.
