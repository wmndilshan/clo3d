# Human Rig and Motion Design

## Current implementation

`cpp/avatar/MotionController.h` is a domain-only deterministic controller. It contains:

- 24 joints in SMPL-compatible order;
- explicit parent hierarchy;
- local Euler clip controls;
- recursive global transforms;
- deterministic weighted deformation of the imported bind mesh;
- Idle, Walk, Squat, and Arms Up clips;
- cached pose evaluation per frame.

The UI only selects clips and playback. It does not own skeleton state.

## Reference relationship

ZD_ECN's `kinematics.py` provides a more complete 24-joint FK/IK and motion generator. The desktop controller is intentionally a smaller native boundary. It does not claim motion capture, neural pose correction, SMPL blendshape fidelity, or production retargeting.

## Planned extensions

- quaternion local rotations and spherical interpolation;
- authored GLTF/BVH clip import;
- validated leg IK and foot locking;
- authored vertex weights or a licensed SMPL asset;
- pose telemetry and deterministic fixed-step playback tests.

The existing XPBD formulation, defaults, thresholds, and solver ordering are unchanged.
