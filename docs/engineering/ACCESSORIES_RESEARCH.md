# Accessories research

Status: **Researched** (milestone A). Workstream: wearables and accessories (isolated worktree, detached at `b3732fc`).
Related: [ACCESSORIES_ARCHITECTURE.md](ACCESSORIES_ARCHITECTURE.md), [ACCESSORIES_IMPLEMENTATION_PLAN.md](ACCESSORIES_IMPLEMENTATION_PLAN.md), [ACCESSORIES_VALIDATION.md](ACCESSORIES_VALIDATION.md), [ACCESSORIES_MOTION_MATRIX.md](ACCESSORIES_MOTION_MATRIX.md).

This report separates four kinds of statement:

| Tag | Meaning |
|---|---|
| **[S]** | Fact from a cited source |
| **[I]** | Design inference from sources and measurement |
| **[D]** | Project decision (a choice, not a fact) |
| **[E]** | Estimated dimension or material assumption |

No proprietary mesh, texture, CAD file or commercial asset was used. All geometry is procedural and original.

## 1. Internal research (repository and avatar)

### 1.1 Reference subsystem
`cpp/footwear/` was read as an architectural reference and was not modified. These patterns were adopted:

- A typed definition with no geometry, and a factory that builds from the definition and the measured body.
- Attachment that is a pure function of the pose, so nothing accumulates and nothing drifts over time.
- Region colliders over body triangles selected by dominant segment joint.
- Motion tests that cover every frame and every clip, with limits declared before measurement and named, measured exceedances (`*_known_limitations.inc`).
- Persistence as an optional key embedded in the outfit JSON, which the outfit reader ignores.

### 1.2 Avatar measurements
These measurements are from `cpp/accessories/tests/diagnostic_accessory_anchors.cpp` on the SMPL neutral template (6890 vertices, 24 joints, pose correctives on). Every number below was measured in this workstream.

| Item | Measured | Consequence |
|---|---|---|
| Joints | 24 (SMPL). `L_Hand`/`R_Hand` are a single hand joint at the finger bases. No finger, toe, jaw, eye or ear joints. | No finger articulation exists to follow or validate. |
| Finger skin weights | Vertices more than 3 cm past `L_Hand`: L_Hand 0.985, L_Wrist 0.015 | Fingers are rigid relative to the hand. |
| Hand-joint motion | Max local rotation of `L_Hand`/`R_Hand`: **0.0°** in all 11 ZD_ECN clips | `L_Hand` and `L_Wrist` always move together, so a hand/wrist blend is rigid. |
| Finger geometry | 4 separated finger loops from 25 mm to about 60 mm past `L_Hand`. Ring-finger hull girth 56 mm at 25 mm, 52 mm at 45 mm. | A finger-surface frame is constructible. |
| Wrist girth (hull, perpendicular to forearm) | Left: 161 mm min (1 cm proximal of the wrist joint). Right: 167 mm. | Plausible adult wrist; the template is not exactly symmetric. |
| Skin weights at the watch position (25 mm proximal) | elbow 0.80, wrist 0.19 | Skin there blends two joints, so a rigid case cannot follow every skin point. |
| Wrist rotation range | Up to 34.4° (Dance step) | |
| Head | 1203 head-segment vertices. Left/right mirror mismatch mean 2.2 mm, max 5.4 mm. Head joint at x = +5 mm. | |
| Head weights | Min head-joint weight 0.75 above head joint +2 cm (around the ears and jaw) | Ear-region skin partly follows the neck. |
| Face midline | Nose tip y 1.582, z 0.138. **No measurable nasal-root concavity**: above the dorsum the profile flattens and the "brow" stands 0.3 mm proud of the plateau. | "Deepest point" is ill-defined, so the sellion is defined by slope (Architecture §4). |
| Ears | Present as ~1 cm lateral protrusions (max \|x\| 0.0916 at y≈1.60). Ear top (> 4 mm proud of the skull) at y 1.606 / 1.605. | Temple rest can be measured; lobe geometry is coarse (earrings deferred). |
| Head circumference (horizontal hull at brow) | 571–573 mm | |
| Neck girth (min) | 372 mm at Neck joint +3 cm | |
| Head / neck rotation | Head up to 25.9°, neck up to 14.3° | |
| SMPL pose correctives | Move face and ear skin by up to ~2–4 mm non-rigidly, even in clips where the head turns < 3° (spectacles diagnostic, Motion Matrix §2) | A rigid frame on LBS alone penetrates; support matching is used instead. |

### 1.3 Renderer
`RenderPipeline` draws opaque meshes only (fragment alpha fixed at 1.0, no blending state). The footwear shader (`FootwearShaders.h`) offers finishes for cloth, rubber, leather, suede, patent and metal (an approximation with no environment map).

**[I]** Transparent or tinted lenses, crystals and gem refraction cannot be shown correctly without new GL state. They are built and measured, but flagged `renderable = false` and `transparent`.

## 2. External sources

All sources were accessed on 2026-11-12. Standards were consulted through publisher catalogue pages and previews; the full texts were not available.

| # | Source | Organisation / author | URL | Claims used |
|---|---|---|---|---|
| 1 | ISO 8624:2020, *Ophthalmic optics — Spectacle frames — Measuring system and vocabulary* (catalogue page and preview) | ISO; iTeh / ANSI previews | https://iteh.es/catalog/standards/iso/cc99ddce-d9dd-424f-a202-345dbb3e78f9/iso-8624-2020 ; https://webstore.ansi.org/preview-pages/ISO/preview_ISO+8624-2020.pdf | **[S]** Boxed-lens system: a rectangle tangential to the lens shape. **[S]** Core dimensions: horizontal boxed lens size, distance between lenses, overall length of side. **[S]** Bridge width is measured on a line 5 mm below the horizontal centre line. |
| 2 | *The Real Details of Vertex, Tilt and Wrap* | 20/20 Magazine (trade CE article) | https://2020mag.com/ce/the-real-details-of-vertex-5E16F | **[S]** Vertex distance 11–18 mm, nominal 13–14 mm. **[S]** Pantoscopic tilt "3–7° normal". |
| 3 | *Pantoscopic tilt, wrap, and vertex fit* (study guide) | open-exam-prep.com | https://open-exam-prep.com/study-guides/national-opticianry/frame-measurements-fitting-and-dispensing-geometry/pantoscopic-tilt-wrap-and-vertex-fit | **[S]** An ideal tilt of 8–12° is quoted. Treated as a secondary source; tilt values differ between sources. |
| 4 | ISO 8653:2016, *Jewellery — Ring-sizes — Definition, measurement and designation* (catalogue page) | ISO / iTeh | https://standards.iteh.ai/catalog/standards/iso/799f4661-1465-4f4f-a23d-1a9ad8567517/iso-8653-2016 | **[S]** Ring size = inner circumference in mm. A national adoption copy states rounding to the nearest mm. |
| 5 | BIS adoption copy of ISO 8653 | Bureau of Indian Standards | https://services.bis.gov.in/tmp/1734843583.pdf | **[S]** Designation format, e.g. "Ring-size ISO 8653 - 43". |
| 6 | *Watch band sizes* | Carl Friedrik (retailer magazine) | https://www.carlfriedrik.com/magazine/watch-band-sizes | **[S]** Lug width is the inner distance between lugs. Rule of thumb: strap ≈ 50 % of the case diameter (informal). |
| 7 | *Watch strap sizing guide* | CNS Watch Bands (retailer) | https://cnswatchbands.com/blog/watch-strap-sizing-guide-lug-width-length-buckle-size/ | **[S]** "120/75" notation means long tail / buckle end in mm. Wrist ranges map to strap lengths. No formal standard was found. |
| 8 | Müller, Kim, Chentanez. *Fast Simulation of Inextensible Hair and Fur.* VRIPHYS 2012, pp. 39–44, DOI 10.2312/PE/vriphys/vriphys12/039-044 | Eurographics | https://matthias-research.github.io/pages/publications/FTLHairFur.pdf | **[S]** Follow-the-leader gives exact inextensibility in one pass but is geometric, with added damping. Considered for the chain; Architecture §6 explains why it was not used. |
| 9 | *Necklace length chart* | Blue Nile (retailer guide); cross-checked with Beadaholique | https://www.bluenile.com/blog/fashion/necklace-length-chart ; https://www.beadaholique.com/standard-necklace-and-bracelet-lengths | **[S]** Choker 14–16 in, princess 17–19 in (collarbone), matinee 20–24 in, opera 26–36 in. Length is measured flat, clasp included. |
| 10 | Hat sizing charts | kiwisizing.com; New Era sizing chart; hatshopping.com | https://kiwisizing.com/blog/size-conversion-charts-hats/ ; https://neweracap.com/pages/sizing-chart ; https://www.hatshopping.com/Find-your-perfect-cap-fit.html | **[S]** Head circumference is measured level across the forehead, above the ears. **[S]** About 1 cm per fitted size step; e.g. 56.8 cm ≈ 7 1/8, 58.7 cm ≈ 7 3/8. No source found for crown height or brim length. |

### 2.1 Cited from prior knowledge (not re-fetched in this session)
These are well-known publications, cited for method only. Their bibliographic details were not independently re-verified here.

- Müller, Heidelberger, Hennix, Ratcliff. *Position Based Dynamics.* J. Visual Communication and Image Representation 18(2), 2007. Used for the necklace sub-stepped projection.
- Macklin, Müller, Chentanez. *XPBD: Position-Based Simulation of Compliant Constrained Dynamics.* MIG 2016. Already the basis of the project's cloth solver; not used for accessories.
- Müller, Bender, Chentanez, Macklin. *A Robust Method to Extract the Rotational Part of Deformations.* MIG 2016. Used for rotation extraction in support matching (`RigidBinding::extractRotation`).
- Müller, Heidelberger, Teschner, Gross. *Meshless Deformations Based on Shape Matching.* SIGGRAPH 2005. Least-squares rigid fit of point sets (support matching).

## 3. Per-category findings

### 3.1 Spectacles

- **[S]** Frames are specified as A–DBL–side on the boxed-lens system (source 1).
- **[S]** Typical vertex distance is 12–14 mm (sources 2, 3).
- **[S]** Typical pantoscopic tilt is 3–12°; sources disagree.
- **[E]** Defaults: lens width A 50 mm, lens height B 36 mm, bridge DBL 18 mm, temple length 140 mm, tilt 8°, face form 4°, rim section 4 × 4.5 mm, temple section 2.8 × 4.5 mm.
- **[I]** A frame rests at three places, the nose and both ears. The fit therefore places nose pads on the measured nose flanks, temples over the measured ear tops, and the front as close as the brow and cheeks allow (`frontClearance` 3 mm).
- **[D]** Pads sit on adjustable pad arms, as on metal frames. A solid acetate bridge sitting directly on the nose was not modelled, because the template's flat nasal root would make it touch over a large area.
- **[D]** No optics: no prescription, no optical centres, no refraction.

### 3.2 Watches

- **[S]** Lug width equals strap width (source 6). Strap width ≈ half the case diameter is a rule of thumb, not a standard.
- **[S]** Strap lengths are quoted as tail/buckle pairs, e.g. 120/75 (source 7).
- **[E]** Defaults: 38 mm case, 10 mm thick, 20 mm lugs, 2.5 mm strap.
- **[I]** The strap wraps circumferentially, so the 12–6 axis is circumferential and the crown points along the forearm.
- **[D]** On the left wrist the crown points to the hand; on the right wrist it points to the elbow.
- **[I]** A rigid case and a skin-following strap can separate at the lugs. That gap is measured rather than hidden.
- **[D]** Leather-style strap first. A metal-link bracelet is deferred until the case and strap are stable.

### 3.3 Rings

- **[S]** ISO 8653 size = inner circumference in mm (sources 4, 5).
- **[I]** A rigid round band must contain the whole finger section under it. Its inner radius is therefore the minimum-enclosing-circle radius of the three sections under the band (centre and both edges) plus clearance.
- **Measured:** the SMPL ring-finger section is flattened, so this gives ISO 62/64 against a hull girth of 54 mm. That is an honest consequence of the mesh, recorded as a limitation.

### 3.4 Necklaces

- **[S]** A princess length of 17–19 in sits at the collarbone (source 9).
- **[I]** Two constructions were compared (Architecture §6). A controlled drape curve cannot respond to motion. A particle chain with exact-length constraints and body contact can, and was chosen.
- **[I]** Follow-the-leader (source 8) is exact in one pass but needs a root. A closed loop held only by contact has none, so sub-stepped PBD with Gauss–Seidel distance projection was used.
- **[E]** Defaults: 18 in (457 mm), 6 mm link pitch, 0.6 mm wire.

### 3.5 Hats

- **[S]** Head circumference is measured level across the forehead, above the ears (source 10). One fitted size step is about 1 cm.
- **[I]** The band plane is tilted (front higher), following that tape-measure line over the brow and occiput.
- **[D]** A structured cap is rigid. A beanie (flexible) is a separate construction type and was not built.
- **[E]** Defaults: crown ease 10 mm, brim 70 mm, brim tilt 8°.

### 3.6 Bracelets and earrings (researched, not built)

- **[I]** A rigid bangle reuses the ring construction on the wrist section (hand-passage clearance would decide its size). A link bracelet reuses the chain. Neither was built in this phase.
- **[I]** Earrings need a lobe frame. The template's ear is a ~1 cm protrusion with no separated lobe geometry suitable for piercing placement, so earrings are deferred pending a closer lobe measurement.

## 4. What was not established
- No calibrated mass, stiffness or friction for chains or straps.
- No measured BRDF for any material.
- Fit values are geometric. No comfort, pressure or anatomical accuracy claim is made for this avatar.

## 5. Second session additions (2026-11-12)
Everything in §1–§4 is preserved; this section adds findings from the second session and corrects one first-session statement.

### 5.1 Bangle sizing (new source)
| # | Source | Organisation | URL | Claims used |
|---|---|---|---|---|
| 11 | Bangle size guides | The Jewellery Room; Jewellerybox; Abbott Lyon (retailers) | https://thejewelleryroom.com/pages/size-guide-bangles ; https://www.jewellerybox.co.uk/blogs/blog/how-to-find-your-bangle-size ; https://www.abbottlyon.com/blogs/size-fit/sizing-your-bangle-for-perfect-fit | **[S]** A closed bangle is sized by **hand** circumference: a snug tape around the knuckles including the thumb knuckle, with the thumb tucked toward the little finger. **[S]** Inner diameter = hand circumference / π. **[S]** Open, hinged and cuff bangles are sized by the wrist instead. |

- **[I]** The hand compresses into a near-round section while a closed bangle passes over it. The passage requirement is therefore the hand's girth / 2π, not the minimum enclosing circle of the rigid hand.
- **Measured on SMPL:** girth model 41.3 / 42.5 mm radius (L/R); rigid no-compression circle 56.8 / 58.4 mm. The rigid circle would demand an inner circumference of about 360 mm, which is unrealistic.

### 5.2 Ear lobe: a candidate frame exists (corrects §3.6)
§3.6 said the ear had "no separated lobe geometry". A multi-hit ray probe shows that is wrong.

**Method:** lateral rays from +x through the lower left ear, counting every surface crossing, plus upward rays under the ear at x = 78 mm.

**Finding:** at y 1.555–1.570 m and z 0 to +15 mm the rays cross three surfaces: into the lobe, out of the lobe, then into the head. The lower ear is a **free flap** with a 6–14 mm gap behind it, and its underside (the lobe bottom) is at about y 1.555–1.560 m.

| Sample (y, z) | Lobe surface in | Lobe surface out | Head surface | Lobe thickness |
|---|---|---|---|---|
| 1.565, 0 | 80.7 | 80.1 | 65.6 | 0.6 mm |
| 1.560, +5 | 79.6 | 78.0 | 64.1 | 1.6 mm |
| 1.555, +15 | 77.5 | 72.6 | 66.0 | 4.9 mm |
| 1.560, +10 | 79.6 | 71.4 | 66.2 | 8.2 mm |

(Values are |x| in mm.)

**[I]** A lobe frame is constructible: a lateral piercing axis through the flap near y 1.560, z +8 mm. However, the thickness varies from 0.6 to 8.2 mm across samples 5 mm apart, an artefact of about 1 cm mesh edges; a real lobe is about 4–5 mm. The frame is therefore **not yet established as reliable**, and studs, hoops and drops remain unbuilt. The probe code is described in ACCESSORIES_VALIDATION.md §12.

### 5.3 Measurement method correction (cross-accessory clearance)
The first session reported spectacles vs cap at −9.34 mm. That used the sign of an open-feature closest-point query against accessory meshes, which is not reliable. All accessory parts are closed and consistently oriented, so the exact pseudo-normal signed distance (`TriangleMeshDistance`; Bærentzen & Aanæs 2005, already cited in that header) is used now.

With the second-session cap geometry the pair is clear by 2.85 mm. The two changes (method, and the sweatband rebuild) happened together, so the share of the old −9.34 mm due to each is **not separated**.
