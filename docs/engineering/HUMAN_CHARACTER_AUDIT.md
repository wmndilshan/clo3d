# Human Character Audit

## Current live path

`SimulationSession` imports `data/avatars/antonia-low.obj`, stores a bind mesh, updates `MotionController`, refreshes the body surface query, advances CPU/GPU cloth, and exposes both meshes to `ViewportRenderer`. The application does not use `cpp/scene/HumanBody.h` for the live avatar; that file remains a procedural geometry fixture used by geometry tests.

## Diagnosis

- Geometry: Antonia is a real licensed low-resolution human mesh, but it is not a production anatomical/face rig and has no authored skin weights.
- Rigging: the imported OBJ contains no skeleton. Runtime weights are deterministic nearest-joint approximations in `cpp/avatar/MotionController.h`.
- Rendering: the previous pass used one simplified fabric shader for both body and garment. The avatar now has an explicit skin mode with wrap light, warm transmission approximation, rim light, hemisphere ambient, two-sided normal handling, and gamma correction.
- Camera: the current desktop viewport remains a constrained showcase viewport rather than the reference repo's full perspective camera/floor system.
- Collision: CPU collision sees the deformed body through `BodySurfaceQuery`; GPU mesh collision remains intentionally out of scope.

## Evidence boundary

The ZD_ECN repository contains SMPL motion generation, SMPL GPU/LBS rendering, normal compute, and a skin shader, but does not provide a drop-in production human asset for this desktop project. Its Android assets, ONNX files, and neural weights are not copied.
