# Saree Materials and Rendering

## Fabric presets (`cpp/fitting/FabricPresets.h`)
Three saree presets were appended after the existing ones. The existing presets (jersey, denim, blouse woven) and their indices are unchanged.

**ESTIMATED SIMULATION PRESETS, NOT CALIBRATED.** No textile was measured, so none of these represents a specific silk, cotton or synthetic.

| Preset | Density | Stretch | Bending | Slip damping | Roughness | Sheen | Weave |
|---|---|---|---|---|---|---|---|
| Silk-like saree fabric | 0.08 kg/m² | 2500 N/m | 1e-6 N·m | 0.20 | 0.45 | 0.60 | plain, 0.5 mm, 0.05 |
| Cotton saree fabric | 0.12 kg/m² | 3000 N/m | 3e-6 N·m | 0.30 | 0.88 | 0.15 | plain, 0.9 mm, 0.12 |
| Lightweight synthetic saree fabric | 0.09 kg/m² | 2000 N/m | 1.5e-6 N·m | 0.15 | 0.50 | 0.40 | plain, 0.6 mm, 0.06 |

- **Densities:** typical areal masses of the fabric class.
- **Stretch and bending:** an ordering only. Silk is most fluid in bending and cotton stiffest; synthetic is given the lowest stretch value.
- **Slip damping:** the solver's per-substep friction fraction, not a Coulomb coefficient.
- **Scope:** one preset applies to the whole outfit (single solver), and the blouse uses the same preset.
- **Behaviour:** no XPBD equation or default changed; a preset sets only density, stretch, bending and friction.
- **Desktop:** Outfit → Fabric material (applies on the next drape).

## Rendering
**Saree surface:** the cloth fragment shader's saree mode (SAREE_PATTERN_DESIGN_ENGINE.md), on top of the existing cloth lighting:
- base colour from the design layout;
- the preset's weave (fine plain weave);
- the preset's roughness and sheen.

**Zari (metallic, gold-like):**
- **Diffuse:** in zari regions the albedo darkens toward the zari colour.
- **Specular:** a tinted lobe is added (Schlick F0 0.9, roughness 0.32) for the key and fill lights, plus a sky/ground ambient term scaled by the zari coverage, so zari reads as metallic under the existing lighting presets.
- **Strength:** set by `SareeDesign::zari`.

**Outfit drawing:**
- The merged blouse+saree cloth state is drawn twice from the same vertex buffer: the blouse triangles with the fabric material, the saree triangles with the design.
- Render-only blouse details (seam lines, hems, neckline, hooks) are drawn as before.
- Attachment markers (tuck, pin) are an optional overlay (Inspection → Show tuck / pin attachments).

**Inspection modes:**
1. **Final outfit:** the default view.
2. **Construction and pattern inspection:** the flat fabric wall with drape-phase lines, pallu start and tuck/pin markers.

**Skin and existing cloth: no regression.**
- Saree mode is a separate branch (`u_SareeMode == 1`) inside the cloth branch only, and is off for every other draw (`FabricRenderMaterial::saree` is null by default).
- The skin branch is unchanged. Tested: the skin pixel is identical before and after saree draws (`test_character_shaders`).
- Existing garments render as before (no saree uniforms set).

**Not implemented:**
- normal/bump maps;
- shadowing between layers;
- per-layer fabric thickness rendering (the cloth is a two-sided surface).

## Screenshots (real desktop output, `--view3d --wait-fit --screenshot`)
![Nivi front](images/saree_nivi_front.png)
![Nivi back](images/saree_nivi_back.png)
![Complete outfit, floral design](images/saree_outfit_complete_floral.png)
