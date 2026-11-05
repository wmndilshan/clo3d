# ZD_ECN Technical Review

Reference: https://github.com/wmndilshan/ZD_ECN

## Verified relevant sources

| Reference source | Verified technique | Desktop decision |
|---|---|---|
| `prompt_motion_app/app/src/main/assets/shaders/skin.vert` | Explicit world position, normal input, UV input, model/normal matrices | Adapted conceptually to the shared OpenGL material path |
| `prompt_motion_app/app/src/main/assets/shaders/skin.frag` | Wrapped diffuse, warm subsurface approximation, skin specular, rim and hemisphere ambient, gamma correction | Implemented as `u_SkinMode` in `RenderPipeline.h` |
| `prompt_motion_app/app/src/main/assets/shaders/normals.comp` | Face-adjacency accumulation followed by normalized smooth normals | Existing desktop renderer already computes topology normals; GPU garment path retains its existing normal path |
| `zd_ecn_motion/generator/kinematics.py` | SMPL-24 parent hierarchy, FK, analytical leg IK | Adapted into the native deterministic motion controller boundary |
| `zd_ecn_motion/generator/actions.py` | Deterministic phase actions and minimum-jerk interpolation | Used as design evidence; desktop currently exposes bounded native clips, not a Python runtime dependency |
| `prompt_motion_app/app/src/main/cpp/prompt_motion_renderer.cpp` | Perspective/look-at camera, depth floor, explicit render lifecycle | Documented as the next desktop camera/render milestone |

## License and asset boundary

The newer checkout does contain a real SMPL renderer and model-derived binary assets under `skin_rendering`, but it has no root `LICENSE` or `COPYING` file establishing redistribution rights for those model/texture assets. The older `D:\GraphicsResearch` checkout does not contain that renderer or body package. No ZD_ECN source file, binary, model, texture, or Android asset was copied. The desktop body remains the existing Antonia mesh, documented under `data/avatars/README.md` with its CC0 license. The implementation uses independently written compatible concepts and records the reference URLs rather than redistributing reference code.

## Compatibility

The reference renderer is Android OpenGL ES 3.2 and its neural path depends on SMPL binary assets. The desktop target is C++20/OpenGL and CPU/GPU XPBD. Therefore only renderer-independent contracts and visually justified shader techniques are adapted.
