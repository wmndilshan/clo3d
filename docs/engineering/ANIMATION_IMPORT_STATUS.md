# Animation Import Status

## Investigation

ZD_ECN uses generated SMPL motion plans and native Android playback data. Its repository does not expose a desktop-ready glTF or BVH importer for this project. The motion generator uses a 24-joint schema and coordinate conversions around SMPL assets, but those Android assets and neural files are not part of the desktop runtime.

## Decision

No external animation format was enabled in this milestone. `cpp/avatar/Animation.h` is an import-neutral evaluation foundation that can receive channels from a future importer without coupling the character domain to ImGui, Python, Android, or a large new dependency.

## Future format evaluation

- glTF 2.0 is the preferred future interchange format because it carries skeletons, node hierarchy, quaternion channels, and rest transforms in one container. A loader/library must be selected and license-reviewed first.
- BVH is useful for motion capture but requires joint-name mapping, rest-pose correction, scale conversion, and coordinate conversion before it can drive this 24-joint hierarchy.

No format is claimed as supported until an actual file is imported, evaluated, and covered by a regression test.
