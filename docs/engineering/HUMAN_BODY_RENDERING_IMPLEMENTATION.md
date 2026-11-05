# Human Body Rendering Implementation

## Before
The vertex shader had no camera: positions were mapped to clip space by a fixed oblique formula
(`x + 0.35 z`, `y - 1.18`), no depth test was enabled in the viewport pass, the avatar and garment shared one GPU
buffer set (indices re-uploaded every frame), and skin shading applied `pow(1/2.2)` to a non-linear base colour.

## Now
- **Camera** (`cpp/scene/Camera.h`): orbit (LMB drag), pan (RMB/MMB), multiplicative zoom (wheel), reset and
  front/back/left/right presets; 35 deg perspective. Input is captured by an invisible ImGui button over the 3D canvas.
- **Vertex stage**: `u_Model`, `u_ViewProj`, `u_NormalMatrix` (inverse-transpose); normals interpolated unnormalised
  and normalised per fragment.
- **Normals**: area-weighted smooth normals recomputed after every skinning update and uploaded as-is
  (`ClothRenderer::updateMeshData(..., normals)`); back faces flip the normal (`gl_FrontFacing`).
- **Skin model** (`CharacterShaders.h`, linear light): per-channel wrapped diffuse (wrap 0.42/0.22/0.16), back-light
  transmission term scaled by a uniform (no thickness data exists for SMPL), two-lobe GGX specular with Schlick
  Fresnel F0 = 0.028, Fresnel-weighted sky rim, hemisphere ambient, key + fill light, ACES-fit tone curve, one sRGB
  encode. This is a visual approximation, not measured subsurface scattering.
- **Cloth model**: lightly wrapped diffuse, fibre sheen at grazing angles, weak broad specular.
- **Floor**: grid, soft contact shadow under the pelvis, radial fade (after ZD_ECN `floor.frag`).
- **Debug**: wireframe overlay (polygon-mode lines over the shaded pass), world-normal visualisation, three lighting
  presets (studio, overcast, back-lit), exposure.
- **GL plumbing**: the vendored glad stub gained `glUniformMatrix3/4fv`, `glDepthFunc/Mask`, `glPolygonMode/Offset`,
  `glScissor`, `glDrawArrays`, `glReadPixels`, `glPixelStorei`. Each mesh has its own GPU buffers; indices/UVs are
  uploaded only when they change. `PipelineStateCache::invalidate()` runs at the start of the viewport pass.

Not implemented: shadow maps, textures (SMPL cylindrical UVs are loaded but no skin texture is bound), normal maps /
tangents (no normal maps exist for the asset), GPU normal recomputation.

## Verification
- `test_character_shaders`: compiles/links both programs in a hidden GL 3.3 core context, checks the uniform
  interface, renders the SMPL body and checks coverage (18.8% of a 320x480 frame), warm skin tone on 100% of covered
  pixels, centre pixel lit but not clipped (236, 212, 187); CPU check of the normal matrix under non-uniform scale.
- Screenshots from the real desktop app (`--smoke-frames ... --screenshot`): `images/smpl_tee_fitted_tpose.png`,
  `images/smpl_tee_walk_simulated.png`, `images/smpl_skirt_squat_simulated.png`.
