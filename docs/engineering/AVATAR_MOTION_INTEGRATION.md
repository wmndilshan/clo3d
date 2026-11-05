# Avatar Motion Integration

## Reference

The motion design is informed by the public [ZD_ECN repository](https://github.com/wmndilshan/ZD_ECN), specifically its deterministic SMPL-24 motion generator and kinematics modules. This project does not copy the Android renderer, ONNX assets, or model weights.

## Native desktop implementation

`cpp/avatar/MotionController.h` provides the desktop seam:

- SMPL-compatible 24-joint order and parent hierarchy.
- Deterministic forward-kinematic joint transforms.
- Idle, walk, squat, and arms-up motion clips.
- Weighted linear blend deformation of the imported Antonia avatar.
- Motion-aware garment pin targets for the CPU XPBD path.
- No new Python agent, network dependency, or fabricated telemetry.

`SimulationSession` updates the avatar before collision projection and moves pinned neckline/shoulder particles with the same pose transform. The remaining cloth particles are still advanced by the existing XPBD solver.

## Current boundary

This is a deterministic native retargeting layer, not a full SMPL body model or production motion-capture importer. It intentionally does not claim ZD-ECN neural accuracy. A future milestone can add an authored skinned SMPL asset and validated BVH/GLTF motion import behind this same controller interface.
