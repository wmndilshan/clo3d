# Studio rendering

Source: [StudioPass.h](../../cpp/rendering/StudioPass.h), [CharacterShaders.h](../../cpp/rendering/CharacterShaders.h), [ViewportRenderer.h](../../apps/desktop/src/ViewportRenderer.h). Added in Phase 17.

The 3D window draws with this path by default. "Studio rendering" in the display options, or `--classic` on the command line, switches back to the earlier look.

| Part | What it does | Limit |
|---|---|---|
| Key-light shadow map (2048) | the body, the garment and its folds cast shadows | one light; softness does not grow with distance |
| Sky map (1024) | undersides and gathers get less light from above | an approximation: one direction with a wide filter, not ambient occlusion |
| Smooth cloth (tessellation) | each triangle is drawn as a curved patch through its corners and normals | needs OpenGL 4.0; without it triangles are drawn flat |
| Joined seam normals | light runs over a seam that is closed (under 2 mm) | an open seam stays visible on purpose |
| Thread relief | the weave tilts the surface normal close up | fades out before threads are smaller than a few pixels |
| Camera fill (Phase 18) | a weak light at the camera on cloth, so dark cloth in full shade still shows its folds | studio only; it lifts shade, it is not a light in the scene |
| Seam lines, edge stitching, zip teeth (Phase 18) | drawn from the pattern of a designed garment, in the colour of the piece they lie on, also in outfits | not simulated: no thickness, weight or contact |
| 4x anti-aliasing | smooth edges | fewer samples if the driver has fewer |

Studio pictures are exposed at 0.6 of the classic view: the light presets clip skin and lift fabric colours well above the chosen ones. Rough cloth reflects less at grazing angles. The classic view is unchanged.

The application asks the driver for the dedicated GPU of a two-GPU machine; the driver settings can override that. `--frame-times` with `--smoke-frames N` prints frame times and the GPU in use. Measured in [`PHASE_17_IMPLEMENTATION_REPORT.md`](PHASE_17_IMPLEMENTATION_REPORT.md) section 4: about 6 ms per frame on a GTX 950M, about 30 ms on an Intel HD 530.

If the driver cannot create the maps or the target, the classic path is used.

**Rendering is separate from simulation.** This path reads finished geometry. The simulated points never move for display, and no fit, collision or measurement reads anything from the GPU. Smooth cloth can hide a small intersection from view, so the classic path, the wireframe and the fit check are the places to judge cloth, not the picture.

"Show cloth stretch" colours the simulated triangles, without smoothing, by the largest strain of the edges at each point: grey 0 %, yellow 7.5 %, red 15 % and more.
