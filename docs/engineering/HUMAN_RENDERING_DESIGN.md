# Human Rendering Design

## Runtime passes

1. Clear the scene overlay and depth buffer.
2. Draw the deformed avatar using the skin material mode.
3. Draw the simulated garment using the existing fabric material mode.
4. Restore the application viewport state.

The avatar and garment remain separate draw calls and materials. Skin shading is explicit rather than inferred from a fabric preset.

## Skin model

`RenderPipeline.h` now supports a skin branch with:

- two-sided normal correction;
- wrapped diffuse response;
- warm red/orange transmission approximation in back lighting;
- restrained Blinn-style specular response;
- warm rim light;
- sky/ground hemisphere ambient;
- sRGB-style gamma conversion.

These are visual approximations, not measured human skin parameters or a claim of physically based subsurface scattering.

## Remaining rendering work

The reference's perspective camera, floor, shadow context, and authored SMPL UV/material assets should be added only after a desktop camera contract and licensed asset are selected. Shader effects cannot repair missing anatomical topology, face quality, or authored skin weights.
