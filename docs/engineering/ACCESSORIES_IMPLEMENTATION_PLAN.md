# Accessories implementation plan

Workstream: wearables and accessories, in the isolated worktree `D:\clo3d-accessories-worktree` (detached HEAD at `b3732fc`, the latest committed `main`). Nothing was committed, merged or pushed. `D:\clo3d`, `D:\clo3d-footwear-worktree` and the footwear sources were not modified.

## 1. Milestones

| Milestone | Work | State |
|---|---|---|
| A | Repository and research audit | Done: [ACCESSORIES_RESEARCH.md](ACCESSORIES_RESEARCH.md), anchor diagnostic |
| B | Accessory core: geometry kernel, measurement, attachment, assembly, definition, factory | Done |
| C | Spectacles | Built: geometry-, placement- and motion-tested (named exceedances, see Validation) |
| D | Wristwatch (round/square case, leather-style strap) | Built: geometry-, placement- and motion-tested |
| E | Ring (plain, signet, stone set) | Built against a **documented finger-rig blocker**: no finger articulation exists. The ring follows the rigid finger mesh. |
| F | Necklace (chain, beaded, pendant) | Built: simulated chain, motion-tested |
| G | Bracelets and earrings | **Not started.** Bracelets reuse ring and chain; earrings are blocked on lobe measurement (Research §3.6). |
| H | Baseball cap | Built: rigid shell, motion-tested. Beanie (flexible) not built. |
| I | Persistence and integration preparation | Serializer and tests done; integration patch prepared, **not applied** |

## 2. Build (isolated)

```powershell
cd D:\clo3d-accessories-worktree
cmake -S . -B build -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=RelWithDebInfo `
  -DFETCHCONTENT_FULLY_DISCONNECTED=ON `
  -DFETCHCONTENT_SOURCE_DIR_GLFW=D:/clo3d-accessories-deps/glfw-src -DFETCHCONTENT_SOURCE_DIR_GLM=D:/clo3d-accessories-deps/glm-src `
  -DFETCHCONTENT_SOURCE_DIR_IMGUI=D:/clo3d-accessories-deps/imgui-src -DFETCHCONTENT_SOURCE_DIR_JSON=D:/clo3d-accessories-deps/json-src `
  -DCMAKE_PROJECT_CLO3DPlatform_INCLUDE=D:/clo3d-accessories-worktree/cpp/accessories/cmake/IsolatedBuildHook.cmake
cmake --build build --target test_spectacles test_wristwatch test_ring test_necklace test_cap test_accessory_serialization test_accessory_motion -j 6
ctest --test-dir build -L accessories --output-on-failure
```

`D:\clo3d-accessories-deps` is a copy of the four already-fetched dependency sources. It was made so the build never reads from or writes to `D:\clo3d\build`.

No pre-existing uncommitted compile fix was needed. The committed baseline builds the accessory targets as-is. The isolated build compiles only header-only modules plus GLM, and does not build the desktop app or other tests.

## 3. Tests

| CTest | What | Timeout |
|---|---|---|
| `test_spectacles` | Construction, symmetry, connectivity, dimensions, invalid input, SMPL fit, determinism, turned-head placement | 300 s |
| `test_wristwatch` | Round/square case, invalid input, both wrists, clearance, orientation | 300 s |
| `test_ring` | Three styles × both hands, inner radius, size override and refusal, finger separation requirement | 300 s |
| `test_necklace` | Settling, strain, clearance, link meshes, determinism, length → drop | 600 s |
| `test_cap` | Construction, head clearance, size, ease → crown height, determinism | 300 s |
| `test_accessory_serialization` | Round trip, defaults, per-item rejection, version refusal, outfit embedding | — |
| `test_accessory_motion_<product>` | 11 clips × every frame: penetration, attachment, lug gap, strain, finiteness, runtime | 1800 s each |
| `test_accessory_motion_combined` | Five accessories together: per-frame cost, cross-accessory clearance | 1800 s |

Diagnostic (not a test): `diagnostic_accessory_anchors`. Environment switches, for diagnostics only: `ACCESSORY_MOTION_CLIP=<name>`, and `ACCESSORY_MOTION_NO_CORRECTIVES=1` (plain LBS; the gated run keeps correctives on).

## 4. Integration plan (not applied)

Each step should be its own reviewable change:

1. **Build.** Add `add_subdirectory(cpp/accessories)` after `cpp/footwear` in the root `CMakeLists.txt` ([ACCESSORIES_INTEGRATION.patch](ACCESSORIES_INTEGRATION.patch)) and drop the hook flag. The `CLO3D_ACCESSORIES_ISOLATED` branch is then inactive.
2. **Session.** Add `std::vector<WornAccessory> accessories` to `SimulationSession` (`apps/desktop/src/SimulationSession.h`). After the avatar's `deformMesh`, call `update(eval, skinnedBody, dt)` for each. Build on demand, like footwear (cost: Validation §8; the necklace settles in about 1.3 s, so building belongs in a background job like `FootwearBuildJob`).
3. **Rendering.** Add `AccessoryRenderer` beside `FootwearRenderer`:
   - Draw only parts with `renderable`, in its own slot range (for example 200–263).
   - Reuse the registered `FootwearSurfaceShader` with the material's finish code.
   - Add no new shader and change none.
   - The pixel test is a hidden-window render like `test_footwear_rendering`.
4. **UI.** Add an Accessories tab: groups, visibility, side, product parameters, and placement offset/rotation (rigid kinds).
5. **Persistence.** On outfit save/load, call `AccessorySerializer::embedInOutfit` / `loadFromOutfit` next to the footwear calls, and show item warnings in the log.
6. **Desktop smoke.** Add `--accessory spectacles|watch|ring|necklace|cap` to the screenshot flags.

The shared files touched at integration are `CMakeLists.txt`, `SimulationSession.h`, `AppShell.cpp/.h`, `ViewportRenderer.h` and `main.cpp`. They are listed here so the integration can be scheduled against the other workstreams that change them.

## 5. Next work, in order
1. Accessory-to-accessory layering (cap vs spectacle temples), Validation §7.
2. Bracelets: rigid bangle (ring construction on the wrist section, sized for hand passage) and link bracelet (chain).
3. Earrings: measure lobe geometry first; stud on a lobe surface frame.
4. Metal-link watch bracelet (linked category).
5. Beanie, through the cloth path, as a separate flexible-headwear type.
