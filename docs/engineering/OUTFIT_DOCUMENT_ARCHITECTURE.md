# Garment library integration and multi-garment outfit documents (Phase 12, 2026-12-04; Phase 13, 2026-12-05; Phase 14, 2026-12-06)

Phase 13 replaced the single-fit-pose rule with the outfit pose (section G), added the per-garment settings model (section H), the outfit engineering report, the desktop UI-script harness and the agent tool `explain_outfit_build`. Decisions 6 and 7 below are amended accordingly; results are in `PHASE_13_IMPLEMENTATION_REPORT.md`. Phase 14 added the document lifecycle model (section I): the unsaved-changes question, owned background builds, atomic New / Open and key-based undo / redo; results are in `PHASE_14_IMPLEMENTATION_REPORT.md`.

This document describes the architecture, decisions and workflows added in Phase 12: library garments as documents, multi-garment (multi-layer) outfit documents, 3D placement, fabric textures, and agent equivalence. It extends `UNIFIED_PATTERN_DESIGN_ARCHITECTURE.md` (schema v3, one command layer). Results, test counts and risks are in `PHASE_12_IMPLEMENTATION_REPORT.md`.

No production physics value, collision offset (8 mm), acceptance threshold, waiver, material estimate or registered garment construction changed. The CPU solver remains the simulation authority. All physical fabric presets remain ESTIMATED.

## A. Architecture

```
  Desktop "Outfit Builder" tab (OutfitWorkspacePanel)     AI agent: list_garment_styles, create_garment_document
  Pattern workspace (pattern garments)                     (garments[]), inspect_outfit, preview/apply_design_command,
                │                                          fit / analyze motion jobs, render, compare, undo
                ▼                                                        │ approval, permissions, jobs
  SimulationSession::applyDesignCommand(ctx)                             ▼
                │                                          clo3d_engine_cli document_apply_command (ctx)
                └─────────────────────────┬──────────────────────────────┘
                                          ▼
               doc::applyDesignCommand(doc, cmd, dryRun, actor, source, DesignContext*)   ← the ONLY mutation path
                 30 pattern commands + 13 outfit commands (PatternCommands.h)
                                          ▼
               GarmentDocument schema v4 (GarmentDocument.h)
                 single garment (v2/v3 kinds + aline_skirt, fitted_tee)  |  garmentKind "outfit": instances[]
                                          ▼
               outfit::plan  → each visible instance built from its own component document (doc::buildGarment),
                               placement applied rigidly; outfit pose composed (phase 13), arrangements
                               transferred where a garment's own pose differs; settings resolved per class
               outfit::assemble → inner layers fitted alone and settled, outer layers appended (layered path)
                                          ▼
               GarmentSimulation (final fit, motion)  →  outfit::measure (per garment metrics; reporting only)
                                          ▼
               Renderer: per (garment, fabric) render groups; optional fabric texture (render-only)
```

**Authorities.**

| Concept | Authority | Notes |
|---|---|---|
| Garment identity inside an outfit | `GarmentInstance::instanceId` (`g<N>`) | Allocated from `nextInstance`, never reused, survives save/load, reordering and removal of other garments. |
| Garment definition | `GarmentInstance::garment` (garmentKind, name, style parameters, pattern) | Registered styles: generator parameters only. Pattern garments: pieces and seams. |
| Fabrics, scene, avatar, simulation, history | the outfit document | Shared by every garment. `componentDocument(outfit, instance)` gives the single-garment view that builds it. |
| Layer order | `GarmentInstance::layer` (0 innermost, max 7) | Equal layers keep document order. |
| Placement | `GarmentInstance::placement` {dx, dy, dz (m), yawDeg} | Rigid, before the fit; bounds ±0.15 m, ±45°. Deterministic. |
| Physical material of a garment | its fabric's ESTIMATED physical preset | Registered style: `presetOverride` set only if the preset differs from the style's default. |
| Visual appearance | fabric `visual` (colour, roughness, sheen, texture reference, repeat, rotation) | Render-only. Never read by the simulation. |
| Construction identity of an outfit | FNV-1a over (instance id, garment fingerprint) in build order | Each garment keeps its own construction fingerprint; registered fingerprints are unchanged. |

## B. Decisions

1. **One document kind for outfits (`garmentKind "outfit"`, schema v4).** Single-garment v2/v3 documents read unchanged and are only turned into outfits explicitly (`wrapSingleGarmentAsOutfit`, CLI `document_wrap_outfit`, desktop "Wrap the open garment as an outfit"). An outfit document cannot be read by an older build (`UNSUPPORTED_SCHEMA`), which is intended.
2. **Instances hold only what is per garment.** The garment section of an instance is restricted to garmentKind, name, style and pattern. Shared sections (fabrics, scene, avatar, simulation, history) inside an instance are rejected (`INVALID_OUTFIT`). Nesting outfits is rejected.
3. **Registered library styles became document kinds.** `aline_skirt` (`AvatarGarments::skirt`) and `fitted_tee` (`AvatarGarments::fittedTee`) were added beside the v2 kinds. Their generators were refactored additively (`skirtLayout`, `fittedTeeLayout`) with identical arithmetic, so the conversion can read the arrangement. The generator's own output is unchanged (verified by fingerprint, see the report).
4. **Generator-controlled versus editable.** A registered style is a `parametric_generator`: only its parameters are editable, and the geometry is regenerated. A pattern garment is an `editable_pattern`. Every view (`outfit_view`, the desktop list, `garment_library`) shows which applies.
5. **Pattern conversion only where it is exact.** `convert_garment_to_pattern` converts a registered style to an editable pattern only when its arrangement is representable (curved-plane arrangements of Line/Bezier curves: `aline_skirt`, `fitted_tee`). The result is verified by construction-fingerprint equality with the generator; setting differences (substeps, post-collision seam passes, friction substep reference) are listed, not hidden. Other styles return `CONVERSION_UNSUPPORTED` with the reason (closure placement, Polyline/Arc curves). The original stays in the outfit (hidden by default) as a valid alternative. Nothing is discarded silently.
6. **Layered build reuses the saree approach.** Inner stages are fitted alone and settled, then the next layer is appended; per-vertex collision layers and 6 mm layer pairs separate garments. Edge names are prefixed `<id>:`. A single visible garment builds exactly as its own document. *Phase 12:* global settings came from the outermost garment. *Phase 13:* settings follow the model in section H (materials per triangle, friction and seam passes per particle, integration from the outfit document).
7. **One body pose per simulation.** *Phase 12* refused garments fitted in different poses (`FIT_POSE_CONFLICT`). *Phase 13:* the simulation pose is the outfit pose, the joint-wise union of the garments' fitting poses (section G). `FIT_POSE_CONFLICT` remains for two poses that rotate the same joint differently; no pair of registered poses does.
8. **No acceptance gate is invented for outfits.** Fits report per garment stretch p95/max, seam gap, body penetration, particles behind an inner layer and the outward-triangle fraction. `fit_check_pass` is null for outfits. Registered garments keep their own gates in their own tests.
9. **Textures are references.** `textureAsset` is a path relative to the document's folder (or absolute, for manual desktop imports) to a PNG or binary PPM file. It is never embedded. `..` segments, other extensions and control characters are rejected (`INVALID_TEXTURE_REFERENCE`). A missing or invalid file is a render-time status (`TEXTURE_MISSING`, `TEXTURE_CORRUPT`, `TEXTURE_UNSUPPORTED`, `TEXTURE_TOO_LARGE`), never a document or physics error. The engine does not open absolute references (`NOT_CHECKED_ABSOLUTE`). A dependency-free decoder (`cpp/rendering/TextureImage.h`) was written because the repository has no image library.
10. **The desktop builds outfits in the background.** `DocumentOutfitJob` runs `outfit::assemble` on a worker with its own collider copy, as `OutfitBuildJob` does for the saree. The UI stays responsive and the build can be cancelled. *Phase 16:* the final fit of every garment also runs on a worker, and the previous garment stays on the avatar until the new one is fitted ([`ASYNC_FINAL_FIT.md`](ASYNC_FINAL_FIT.md)).
11. **History.** Desktop: undo/redo snapshot stacks (as for patterns). CLI: each save first snapshots the overwritten state to `<path>.history/rev-N.json` (never deleted). `document_undo` restores a revision as a new revision (append-only).

## C. Commands (outfit)

All commands are atomic and validated, take part in batches (`commands[]`), and support dry run (preview). Registered styles and conversion need the body context (`BODY_REQUIRED` otherwise).

| Command | Arguments | Notes |
|---|---|---|
| `add_garment` | `style`, optional `name`, `fabric`, `layer`, `parameters{}`, pattern: `template` (`blank`, `aline_skirt`) or `pattern` | Max 8 garments. `UNKNOWN_STYLE`, `UNKNOWN_PARAMETER`. |
| `remove_garment` / `duplicate_garment` / `rename_garment` | `instance`, (`name`) | Ids are never reused. |
| `set_garment_parameter` | `instance`, `parameter`, `value` | Style parameters only (material and shared settings are outfit-level). |
| `set_garment_visibility` | `instance`, `visible` | Hidden garments are not built or simulated. |
| `set_garment_layer` | `instance`, `layer` (0..7) | |
| `set_garment_placement` / `nudge_garment` | `instance`, any of `dx`, `dy`, `dz`, `yawDeg` | Absolute or relative; bounds checked. |
| `reset_garment_placement` | `instance` | |
| `assign_garment_fabric` | `instance`, `fabric` | Summary states whether the physical preset changed. |
| `garment_command` | `instance`, `command{}` | A pattern command applied to a pattern garment; shared-section commands are refused here (use them at outfit level). |
| `convert_garment_to_pattern` | `instance`, optional `keepOriginal` (default true) | Exact or refused (see B.5). |
| Fabric / scene commands | `create_fabric`, `update_fabric_visual` (incl. `textureAsset`, `textureScaleM`, `textureRotationDeg`), `update_fabric_physical`, `rename_fabric`, `delete_fabric`, `set_scene` | Outfit-level; a fabric in use cannot be deleted. |

Engine CLI operations added: `garment_library`, `document_outfit_view` (with `texture_status`), `document_wrap_outfit`, `document_undo`. `document_create` accepts `garment_kind: "outfit"` with `garments[]`; `document_fit` / `document_analyze_motion` run the layered build. `document_load` and `document_validate` report `texture_status`.

Agent tools added: `list_garment_styles`, `inspect_outfit` (both READ_ONLY). Existing tools accept outfits: `create_garment_document` (`garments`), `preview_design_command`, `apply_design_command` (approval required, viewer forbidden), `fit_garment_on_avatar` and motion analysis (jobs with progress), `render_garment_document` (desktop renderer job), `compare_garment_revisions`, `undo_garment_document_change`.

## D. Desktop workflow (Outfit Builder tab, Character & Garment Studio)

1. **Create:** "New: skirt + tee" (registered A-line skirt inside, grown-on tee outside), "New: tee + jeans" (phase 13: jeans inside, tee outside, fitted in the outfit pose `trouser_fit`), or "New empty outfit" and then add garments. "Wrap the open garment as an outfit" turns the open single-garment document into the first garment of an outfit.
2. **Add from the library:** choose a style. The panel shows whether it is a parametric generator or an editable pattern, its fit pose and its default ESTIMATED preset. Then "Add garment".
3. **Arrange:** in the garment list (inner layer first), tick visibility and select a garment. For the selected garment, set the name, the layer, the fabric (from the outfit's fabric library) and its parameters (applied on release).
4. **Place in 3D:** "3D placement" has sliders for dx/dy/dz (m) and yaw (deg), applied on release. "Preview" runs a dry run and shows the result without committing it. Nudge buttons move in 5 mm and 5° steps, and "Reset placement" restores the origin. Placement takes effect on Build & Fit, which assembles the outfit in the background (progress, "Cancel build"), shows the result in the 3D viewport and runs the final fit.
5. **Fabrics and textures:** create fabrics, select one, then set the colour (which multiplies the texture), the texture file (.png/.ppm, relative to the project file's folder or absolute), the repeat (m) and the rotation. "Apply texture" stores the reference, and the panel shows the file's status (OK w×h, missing, invalid). A missing texture renders the plain colour.
6. **Convert:** for convertible registered garments, "Convert to editable pattern" adds the pattern garment and keeps the original hidden. Otherwise the reason is shown.
7. **Results:** assembly time, inner-stage fits, the final fit, a per-garment metrics table and build notes. Phase 13 adds the outfit pose and solver settings, a pose-transfer table (each garment's preferred pose, whether it was transferred, the joints and the vertices moved more than 1 mm), the plan warnings, and a "Stretch distribution and hotspots" tree per garment (no pooled values, no gate).
8. **Save / open:** path, then Save/Open. Undo/Redo apply to every outfit command. With unsaved changes, New and Open open the "Unsaved changes" question (Save and continue / Discard changes / Cancel; phase 14, section I). Phase 13 asked for a second click instead; that guard was not bound to the document and is removed.
9. **Render (phase 13):** "Render file" and "Render image" capture the viewport to a PNG; the outcome is shown on the feedback line.
10. **Feedback (phase 13):** one feedback line under the create buttons reports the outcome of every action: ok (green), warning (amber: unsaved changes, missing texture, nothing to undo) or error (red: typed rejections such as `OUT_OF_RANGE`, plan errors such as `NO_VISIBLE_GARMENTS`, `FIT_POSE_CONFLICT`, failed or non-finite fits). Long builds show "Building outfit" with progress until "Fitted in …". Button rows wrap when the window is narrow.

**Scripted UI test (phase 13).** `clo3d_desktop --ui-script apps/desktop/tests/ui/outfit_builder_tee_jeans.json` (CTest `desktop_outfit_builder_ui`, label `outfit_ui`) operates this workflow through real Dear ImGui input events. Controls are found by their labels via the Dear ImGui test-engine item hooks (`cpp/ui_test/ImGuiTestHooks.*`, inert in normal use). After each action the script checks a JSON snapshot of the session, document and panel, and files on disk. It prints `UI_SCRIPT PASSED` or `UI_SCRIPT FAILED` and exits 0 or 3.

Launch capture of an outfit project (the same command line the agent's `render_garment_document` job uses): `clo3d_desktop --project <outfit.clo3d.json> --wait-fit --smoke-frames N --collapse-studio --render <png>`. The smoke runner waits for the background assembly and the final fit, and the document's scene is applied unless camera options are given.

## E. Agent workflow (example)

```
list_garment_styles                                   → library (11 styles, control type, conversion capability)
create_garment_document {garment_kind: outfit, garments: [{style: pattern, template: aline_skirt}, {style: fitted_tee}], save_path}
inspect_outfit                                        → garments, parameters, fit pose, fabrics, issues, texture_status
preview_design_command {commands: [create_fabric …, assign_garment_fabric …, set_garment_placement …]}
apply_design_command {commands: [...], save: true}    → approval required; atomic; history snapshot on save
explain_outfit_build {path}                           → phase 13, read-only: outfit pose, each garment's preferred pose and transfer, settings, warnings, or the typed refusal
fit_garment_on_avatar {use_active_document: true}     → job: layered build, per-garment metrics and outfit_report (no outfit gate)
render_garment_document {output_name}                 → job: desktop renderer
compare_garment_revisions / undo_garment_document_change
```

## F. Limitations

- *(Phase 12 limitation removed in phase 13: garments with different fitting poses are combined in the outfit pose.)* The arrangement transfer is a skinning-based relocation of the pre-fit mesh, not a refit of the garment's generator in the new pose; garments with cloth attachments cannot be transferred (`POSE_TRANSFER_UNSUPPORTED`).
- At most 8 garments and 8 layers. Placement is rigid (translation and yaw only).
- Conversion to an editable pattern is limited to `aline_skirt` and `fitted_tee`. Other styles are refused with the reason.
- No acceptance gate exists for outfits. The per-garment metrics are measurements, not pass/fail criteria. Fabric presets are ESTIMATED.
- Textures: PNG (non-interlaced) and binary PPM only. They are tiled in pattern space (cloth UVs are metres), colour-multiplied, with no normal or roughness maps. Phase 13 adds a 2D preview on the pattern canvas (same mapping; visual only).
- Phase 12 verified the desktop by build, launch and render capture only. Phase 13 operates the Outfit Builder controls through the UI-script harness (`desktop_outfit_builder_ui`); see `PHASE_13_IMPLEMENTATION_REPORT.md` for what is and is not exercised.

## G. Outfit fitting pose (phase 13; `cpp/fitting/OutfitPose.h`)

**What a fit pose controls (audited).** A garment's fit pose is the body pose in which its generator arranges the pre-fit panels, and in which its body collider is posed during the fit. It does not change the flat pattern, the sewing, the materials or the solver settings. The registered poses are pure joint rotations from the bind pose, baked without a root offset:

| Pose | Joints rotated | Used by |
|---|---|---|
| bind | none | fitted_tee, aline_skirt, revised_skirt, pattern (default) |
| a_pose | L/R_Shoulder lowered 45° | blouse, setin_tee (pattern: `set_fit_pose a_pose`) |
| trouser_fit | L/R_Hip abducted 0.25 rad | jeans, shorts, boxer_shorts, briefs, boxer_briefs (pattern: `set_fit_pose trouser_fit`) |

**Rule.** A pose is a set of joint requirements. The outfit pose is their joint-wise union, so a_pose + trouser_fit gives shoulders lowered and hips abducted. A single distinct pose is used as its registered clip. A composite pose is held through a baked static clip ("Outfit fit pose (a_pose+trouser_fit)"), with the same convention as the registered poses. Two poses requiring different rotations of one joint are `FIT_POSE_CONFLICT`, and the message names both garments and the joint. Composition is order independent and deterministic.

**Preferred versus actual.** Each garment keeps its preferred pose (`InstancePart::preferredPose`). When it differs from the outfit pose, the garment's arranged mesh is transferred to the outfit pose by the body's own skinning:
- each vertex follows its four nearest body vertices (collision surface only);
- the transfer is anchor displacement plus the blended skinning rotation, weighted by inverse distance;
- normals are rotated too.

Nothing else of the garment changes: flat pattern, sewing, materials and construction fingerprint stay the same. The transfer is reported per garment (joints, displaced vertices with 0.1 mm and 1 mm bands, largest displacement) in the plan, the outfit report, the desktop results table and warnings. It needs the avatar (`POSE_TRANSFER_NEEDS_BODY` without it). A garment with cloth attachments placed in its own pose is refused (`POSE_TRANSFER_UNSUPPORTED`).

## H. Settings model of a combined outfit (phase 13; `outfit::detail::resolveSettings`)

Every field of a garment's `ClothSimSettings` / `FitSettings` belongs to exactly one class:

| Class | Fields | In a combined stage |
|---|---|---|
| Per triangle | density, stretch, bending, orthotropic wale/course/shear/bending, tensile curves; panel grain directions | Each garment's own values (`materials` table, complete copy; grain concatenated per panel, zero entries for panels without grain). *Phase 12 copied density, stretch and bending only, and took grain from the outermost garment.* |
| Per particle | body friction (a fabric property: denim 0.1, jersey 0.3); post-collision seam passes | Each garment's own value (`particleFriction`, `particleSeamPasses`), filled only where the garments differ. The empty default is the unchanged scalar path, and the filled path with equal values is bit-identical (tested). *Phase 12 used the outermost garment's friction for every particle.* |
| Global, must be equal | body collision offset (8 mm), air damping, particle radius, analytic bending, floor, sewn-cluster exclusion | Must match in every garment, else `OUTFIT_SETTINGS_CONFLICT` (field, values, garments). |
| Global, outfit | substeps, iterations | The outfit document's `simulation` settings (one solver steps every garment). A garment whose own value differs is listed in the warnings. |
| Global, collider | body friction substep reference | One collider. Inert in a fit (the body is held still). For motion it uses the shared value when all garments agree; otherwise the legacy reference, with a warning. |
| Stage | fit schedule (steps, seam closing, gravity ramp, band binding) | Each stage uses the fit of the garment added in it; band edges of every garment are bound. |
| Unsupported | arm-side rule, exterior hull, tethers, triangle body-contact groups, kinematic cloth attachments, legacy layer split | `OUTFIT_SETTINGS_UNSUPPORTED` naming the garment and the rule. No library garment kind uses them. |

The plan, the outfit report, the CLI `document_outfit_plan` and the agent's `explain_outfit_build` show each garment's own settings beside what the combined simulation uses. The desktop shows the same values from the same plan.

## I. Document lifecycle and background work (phase 14; `cpp/fitting/DocumentLifecycle.h`, `apps/desktop/src/SimulationSession.h`)

Settings outside the document (saree outfit, footwear, accessories; the school uniform since phase 16), recovery copies and the non-waiting cancellation of builds were added in phase 15: [`EDITING_LIFECYCLE_AND_RECOVERY.md`](EDITING_LIFECYCLE_AND_RECOVERY.md).

Phase 14 fixed a data-loss defect: the phase 13 "click again to discard" guard could replace an outfit with unsaved changes after a single click. The root cause, the evidence and the test results are in `PHASE_14_IMPLEMENTATION_REPORT.md`. This section describes the model that replaced the guard. There is still one document model and one command path; the rules live in the C++ session, not in the panels.

**State.** The desktop session holds one open document. Besides the document it now keeps:

| State | Changes when | Used for |
|---|---|---|
| generation | the document is replaced (New outfit / pattern / project, Open, wrap as outfit, switch to a registered garment) | job ownership; stale answers |
| epoch | every edit, undo, redo, save, appearance or quality change, replacement | binding a question to the exact state it was asked for |
| dirty | edits / undo / redo / creation set it; save and open clear it | whether a replacement must ask |
| pending question | a replacement was requested with unsaved changes | the "Unsaved changes" window |
| installed build key | a 3D garment is installed (sync build, or an owned background result) | "3D out of date", undo / redo reuse, stale results |

**Build key.** `doc::lifecycle::buildKey(doc)` is the canonical JSON of the document without the parts that cannot change the built and fitted garment: document id, name, revision, revision history, metadata, appearance, scene, construction record, fabric names / colours / textures, piece and garment names, instance origin labels and next-id counters. Fabric references are replaced by the referenced fabric's physical description, so assigning another fabric with identical physics is render-only. The key is conservative: only fields known to be render-only or bookkeeping are removed, so an unknown field can make a fit look out of date but never wrongly current. Commands are classified by comparing the key before and after, not by their names.

**Replacement rule (invariants A, B, E).** Every replacement goes through `SimulationSession::replaceDocument`:
1. No unsaved changes: the replacement runs.
2. Unsaved changes: nothing is replaced. A pending question is recorded with the action and the document's stamp (generation, epoch); the call returns `UNSAVED_CHANGES`. Further replacement requests are refused with `CONFIRMATION_PENDING`; they never confirm anything.
3. The question is answered with `resolvePendingReplacement`:
   - Cancel keeps the document.
   - Discard runs the replacement.
   - Save writes the document to its own path or a given path, then runs the replacement. A missing path (`SAVE_PATH_REQUIRED`) or a failed save (`SAVE_FAILED`) keeps the question open and replaces nothing.
   - An answer given after the document changed (edit, undo, redo, save, replacement) is refused as `STALE_CONFIRMATION`.
4. Open reads and validates the file before asking. An unreadable file is refused at once and nothing changes. The file is read again when the replacement runs. Once the file is valid, the document, its path, its history and the dirty flag are replaced together. If the garment then cannot be built, the opened document stays (it is the file asked for) and the build problem is reported.

**Background builds (invariant C).** Every `DocumentOutfitJob` carries an owner: {generation, build key, revision}. When it finishes, its result is installed only if the owner still matches the open document: same generation, same build key. A rename during a build keeps the key, so the result is installed. A construction edit or a replacement makes the result stale; it is discarded and counted, and the 3D garment stays marked out of date. A replacement also stops the running build (without waiting for it, since phase 15). *Phase 16:* the final fit has the same owner and the same rule. A finished build is no longer shown unfitted: "installed" now means built **and** fitted. Plans are made before anything is cancelled or cleared, so a refused plan (for example `NO_VISIBLE_GARMENTS`) leaves the installed fit and its results in place.

**Revision and dirty consistency (invariants D, F).** A rejected command leaves the document, revision, dirty flag and epoch unchanged. A parameter edit whose garment cannot be built is rolled back as a whole, including the undo and redo history and the dirty flag. Saving is synchronous on the main thread: the file holds exactly the open state, and only that state is marked saved. Any later edit, undo or redo sets the dirty flag again. Appearance and quality changes now set the dirty flag, because they are saved with the document.

**Undo / redo.** After an undo or redo the session compares the document's build key with the installed one and with that of any running build:
- Equal (render-only differences, or a return to the installed state): nothing is rebuilt. Only the render groups are refreshed, and a build running for another state is stopped.
- Different: the garment is rebuilt from the document, as for any construction change. Phase 13 started a full rebuild on every undo and redo.

**Front ends.**
- The Outfit Builder's New / Open, the Pattern workspace's New buttons, the studio's Open, the File-menu dialogs, garment switching in the Garment tab and the agent's "Reload Updated Project" all call the guarded session functions.
- The "Unsaved changes" window (AppShell) shows the pending question until it is answered. The Outfit Builder also shows it on its own line, so build messages cannot hide it.
- "Re-fit garment" on a document-backed garment rebuilds from the open document. In phase 13 it reset the garment to its default document.
- In UI-script runs the application drops the desktop's real mouse, keyboard and focus events every frame, so only scripted input reaches the widgets.
- The engine CLI's `document_create` for single garments now keeps an existing file at the target path in `<path>.history/`, as outfits and every other save already did.

**Second pass (2026-12-23).** A re-audit closed the paths the first pass left open:
- **Closing the application** goes through the same guard. File > Exit, the command palette, Alt+F4 and the title-bar button only set GLFW's close flag; the main loop turns the flag into `AppShell::requestClose`, which calls `replaceDocument("Close CLO3D Atelier", ...)`. The application stays open until the question is answered. Not covered: Windows sign-out / shutdown and killing the process.
- **Saving over a file that holds something else.** `doc::lifecycle::keepOverwrittenFile` (shared by the engine CLI and the desktop) copies the previous content to `<path>.history/` first. The desktop does this only when the bytes on disk are not the ones it last read or wrote for the open document: another project, or this one changed since by the agent. If the content cannot be kept, nothing is saved. If `rev-<N>.json` already holds different content, the copy is named `kept-rev-<N>-<k>.json`; before, the CLI skipped it and the content was lost. `document_undo` reads only `rev-<N>.json`. A never-saved document is offered a free file name.
- **Exceptions on a build worker** (`DocumentOutfitJob`, `OutfitBuildJob`) end the job as failed (`BUILD_EXCEPTION`). They used to terminate the application.
- **Garments without a document** (saree outfit, legacy shell): loading a saree outfit file is guarded and no longer reports "Loaded" when it was refused. A document discarded for such a garment is really closed, so it is not asked about again.
- **Agent and API session documents** (`python/design/document_store.py`) follow the same rules. Create / open on a session document with unsaved changes returns `UNSAVED_CHANGES`; before, it replaced the document and cleared its undo history. The agent can discard only with `discard_unsaved: true` **and** human approval (`APPROVAL_REQUIRED` otherwise); the REST endpoints answer 409 unless `discard_unsaved` is set. Every state change has a version: a result computed from an older version is refused (`DOCUMENT_CHANGED`), and a save marks the document saved only if it did not change while being written (`newer_changes_unsaved`).
