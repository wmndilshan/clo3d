# Animation System Audit

## Actual implementation before this milestone

`MotionController` contained a 24-joint SMPL-style parent array, procedural Euler-angle clips, recursive matrix evaluation, approximate nearest-joint weights, and a frame-advance method. Playback time was stored inside the controller and was tied directly to the caller's delta time. There was no reusable keyframe channel, quaternion interpolation, arbitrary timestamp API, clip duration, or playback-speed/loop policy.

`SimulationSession` evaluated motion before CPU cloth, updated the body mesh referenced by `BodySurfaceQuery`, moved pinned cloth particles, stepped XPBD, and projected cloth outside the body. GPU deforming-body collision was not implemented.

## Changes in this milestone

`cpp/avatar/Animation.h` adds a small domain-only foundation:

- `AnimationTransform` with translation, quaternion rotation, and scale;
- `AnimationChannel` with sorted keyframes and arbitrary-time evaluation;
- `AnimationClip` with duration and per-joint channels;
- `AnimationPlayer` with deterministic seek, speed, looping, and playback state.

The existing procedural clips remain in `MotionController`; they now use `AnimationPlayer` as their clock. This preserves the existing clips while separating animation time from the cloth solver timestep.

## Limitations

The current runtime still uses procedural clips and approximate weights. It is not a BVH/glTF importer, production retargeter, motion-capture system, or authored SMPL skinning implementation.
