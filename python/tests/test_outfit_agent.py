"""
Agent operation of outfit documents (phase 12; docs/engineering/PHASE_12_IMPLEMENTATION_REPORT.md).

Outfits are GarmentDocuments of kind 'outfit' (schema v4). The agent creates them with create_garment_document, reads
them with inspect_outfit / list_garment_styles, and edits them with the SAME design commands the desktop uses
(preview_design_command / apply_design_command -> document_apply_command -> applyDesignCommand). Fitting is
fit_garment_on_avatar with the document (the engine's layered outfit build). Schema tests always run; the end-to-end
test runs against the real clo3d_engine_cli and is skipped, with the reason, when the binary lacks the outfit
operations.
"""
import asyncio
import json
import os
import tempfile
import unittest
from pathlib import Path
from typing import Any, Dict, List, Optional

from python.agent.langgraph_agent import LangGraphAgent
from python.agent.tool_registry import DESIGN_COMMAND_OPS, DOCUMENT_GARMENTS, ENGINE_OPERATION, global_tool_registry
from python.cad.engine_client import EngineClient
from python.design.document_store import global_document_store
from python.jobs.job_manager import JobManager, JobStatus
from python.providers.llm_provider import LLMProvider, MockLLMProvider
from python.schemas.tool_schemas import ToolPermission
from python.workspace.workspace_model import ProjectMember, Workspace


class Scripted(LLMProvider):
    def __init__(self, steps: List[Dict[str, Any]]):
        self.steps = steps

    async def generate_plan(self, prompt, scene_snapshot, available_tools=None):
        return self.steps


def _ws() -> Workspace:
    ws = Workspace(workspace_id="ws_outfit", name="Outfit workspace")
    ws.add_member(ProjectMember(user_id="designer", username="designer", role="DESIGNER"))
    ws.add_member(ProjectMember(user_id="viewer", username="viewer", role="VIEWER"))
    return ws


async def _turn(engine, jm, steps, user="designer", approved=False, sid="outfit_sess") -> Dict[str, Any]:
    # Each script stands for its own request: an approval with the same words applies the plan that was shown, not a new one.
    agent = LangGraphAgent(workspace=_ws(), llm_provider=Scripted(steps), engine_client=engine, job_manager=jm, max_retries=0)
    out = await agent.run({"request_id": f"req_{sid}", "session_id": sid, "user_id": user, "workspace_id": "ws_outfit",
                           "approved": approved, "user_prompt": f"outfit: {json.dumps(steps)}", "scene_revision": 1, "scene_snapshot": {}})
    return out["tool_results"][0]


def _engine() -> Optional[EngineClient]:
    c = EngineClient()
    if not c.is_available():
        return None
    out = asyncio.run(c.execute_tool("engine_capabilities", {}, timeout_s=60.0))
    if not out.get("success") or "document_outfit_view" not in out.get("data", {}).get("operations", []):
        return None
    return c


async def _wait(jm: JobManager, job_id: str):
    job = None
    for _ in range(6000):
        job = jm.get_job(job_id)
        if job.status in (JobStatus.COMPLETED, JobStatus.FAILED, JobStatus.CANCELLED):
            break
        await asyncio.sleep(0.05)
    return job


class TestOutfitToolSchemas(unittest.TestCase):
    def test_registration(self):
        for name, cat, approval in (("list_garment_styles", ToolPermission.READ_ONLY, False),
                                    ("inspect_outfit", ToolPermission.READ_ONLY, False),
                                    ("apply_design_command", ToolPermission.MUTATING, True)):
            td = global_tool_registry.get(name)
            self.assertIsNotNone(td, name)
            self.assertEqual(td.category, cat)
            self.assertEqual(td.requires_approval, approval)
            self.assertIn(name, ENGINE_OPERATION)
        self.assertEqual(ENGINE_OPERATION["inspect_outfit"], "document_outfit_view")
        self.assertEqual(ENGINE_OPERATION["list_garment_styles"], "garment_library")
        self.assertIn("outfit", DOCUMENT_GARMENTS)
        for op in ("add_garment", "set_garment_placement", "assign_garment_fabric", "garment_command", "convert_garment_to_pattern"):
            self.assertIn(op, DESIGN_COMMAND_OPS)

    def test_invalid_arguments_rejected_before_engine(self):
        ok, _, _ = global_tool_registry.validate_args("create_garment_document", {"garment_kind": "outfit", "garments": [{"style": "ballgown"}]})
        self.assertFalse(ok)
        ok, _, _ = global_tool_registry.validate_args("create_garment_document", {"garment_kind": "jeans", "garments": [{"style": "jeans"}]})
        self.assertFalse(ok)
        ok, _, _ = global_tool_registry.validate_args("create_garment_document", {"garment_kind": "outfit", "garments": [{"style": "outfit"}]})
        self.assertFalse(ok)
        ok, _, _ = global_tool_registry.validate_args("create_garment_document",
                                                       {"garment_kind": "outfit", "garments": [{"style": "fitted_tee"}, {"style": "pattern", "template": "aline_skirt"}]})
        self.assertTrue(ok)
        ok, _, _ = global_tool_registry.validate_args("apply_design_command", {"commands": [{"op": "teleport_garment"}]})
        self.assertFalse(ok)

    def test_mock_routes(self):
        p = asyncio.run(MockLLMProvider().generate_plan("Create a new outfit with a skirt and a tee", {}))
        self.assertEqual(p[0]["tool"], "create_garment_document")
        self.assertEqual(p[0]["params"]["garment_kind"], "outfit")
        self.assertEqual([g["style"] for g in p[0]["params"]["garments"]], ["pattern", "fitted_tee"])
        self.assertEqual(asyncio.run(MockLLMProvider().generate_plan("Inspect the outfit", {}))[0]["tool"], "inspect_outfit")
        self.assertEqual(asyncio.run(MockLLMProvider().generate_plan("List the garment styles", {}))[0]["tool"], "list_garment_styles")


class TestOutfitAgentE2E(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.engine = _engine()

    def setUp(self):
        os.environ["CLO3D_LLM_MODE"] = "mock"
        if self.engine is None:
            self.skipTest("clo3d_engine_cli with the outfit operations not found (set CLO3D_ENGINE_BIN)")

    def test_outfit_workflow(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = str(Path(tmp) / "outfit.clo3d.json")

            async def go():
                jm = JobManager()
                eng = self.engine
                # 1. Library.
                r = await _turn(eng, jm, [{"tool": "list_garment_styles", "params": {}}])
                self.assertTrue(r["success"] and r["engine_executed"], r)
                styles = {s["style"]: s for s in r["data"]["library"]["styles"]}
                self.assertTrue(styles["aline_skirt"]["conversion"]["convertible"])
                self.assertFalse(styles["jeans"]["conversion"]["convertible"])
                self.assertIn("closures", styles["jeans"]["conversion"]["reason"])
                # 2. Create an outfit: an editable pattern skirt and a registered tee (engine builds both).
                r = await _turn(eng, jm, [{"tool": "create_garment_document", "params": {
                    "garment_kind": "outfit", "name": "Agent outfit", "save_path": path,
                    "garments": [{"style": "pattern", "template": "aline_skirt", "name": "Skirt"}, {"style": "fitted_tee", "name": "Tee"}]}}])
                self.assertTrue(r["success"], r)
                doc = r["data"]["document"]
                self.assertEqual((doc["garmentKind"], doc["schemaVersion"], doc["revision"]), ("outfit", 4, 1))
                self.assertEqual([i["instanceId"] for i in doc["outfit"]["instances"]], ["g1", "g2"])
                self.assertEqual(r["data"]["construction_plan"]["fitPose"], "bind")
                # 3. Inspect.
                r = await _turn(eng, jm, [{"tool": "inspect_outfit", "params": {}}])
                self.assertTrue(r["success"], r)
                g = {x["instanceId"]: x for x in r["data"]["outfit_view"]["garments"]}
                self.assertEqual(g["g1"]["control"], "editable_pattern")
                self.assertEqual(g["g2"]["control"], "parametric_generator")
                self.assertTrue(g["g2"]["conversion"]["convertible"])
                # 4. Preview: fabric + assignment + placement; nothing changes.
                cmds = [{"op": "create_fabric", "id": "denim", "name": "Agent denim", "physicalPreset": "denim", "color": [0.12, 0.18, 0.4]},
                        {"op": "assign_garment_fabric", "instance": "g1", "fabric": "denim"},
                        {"op": "set_garment_placement", "instance": "g2", "dz": 0.01}]
                r = await _turn(eng, jm, [{"tool": "preview_design_command", "params": {"commands": cmds}}])
                self.assertTrue(r["success"] and r["data"]["dry_run"], r)
                self.assertEqual((r["data"]["after_revision"], r["data"]["proposed_revision"]), (1, 4))
                self.assertEqual(global_document_store.get("ws_outfit", "outfit_sess").document["revision"], 1)
                # 5. Without approval / as a viewer: refused before the engine.
                r = await _turn(eng, jm, [{"tool": "apply_design_command", "params": {"commands": cmds}}])
                self.assertEqual(r["error_code"], "APPROVAL_REQUIRED")
                r = await _turn(eng, jm, [{"tool": "apply_design_command", "params": {"commands": cmds}}], user="viewer", approved=True)
                self.assertEqual(r["error_code"], "FORBIDDEN")
                # 6. Approved and saved.
                r = await _turn(eng, jm, [{"tool": "apply_design_command", "params": {"commands": cmds, "save": True}}], approved=True)
                self.assertTrue(r["success"], r)
                self.assertTrue(r["data"]["saved_to_disk"])
                saved = json.loads(Path(path).read_text(encoding="utf-8"))
                self.assertEqual(saved["revision"], 4)
                self.assertEqual(saved["outfit"]["instances"][0]["fabricId"], "denim")
                self.assertTrue(Path(path + ".history", "rev-1.json").is_file())   # the overwritten state is kept
                # 7. An atomic batch whose second command fails leaves the document unchanged.
                bad = [{"op": "nudge_garment", "instance": "g2", "dz": 0.01}, {"op": "set_garment_parameter", "instance": "g9", "parameter": "x", "value": 1}]
                r = await _turn(eng, jm, [{"tool": "apply_design_command", "params": {"commands": bad, "save": True}}], approved=True)
                self.assertFalse(r["success"])
                self.assertEqual(r["error_code"], "UNKNOWN_INSTANCE")
                self.assertEqual(json.loads(Path(path).read_text(encoding="utf-8"))["revision"], 4)
                self.assertEqual(global_document_store.get("ws_outfit", "outfit_sess").document["revision"], 4)
                # 8. Adding trousers (fitted in another pose): phase 12 refused this (FIT_POSE_CONFLICT); phase 13 builds the
                #    outfit in the composed outfit pose. The preview shows the pose and the transfer; nothing changes.
                r = await _turn(eng, jm, [{"tool": "preview_design_command", "params": {"commands": [{"op": "add_garment", "style": "jeans"}]}}])
                self.assertTrue(r["success"], r)
                plan = r["data"]["construction_plan"]
                self.assertEqual(plan["fitPose"], "trouser_fit")
                moved = {g["instanceId"]: g["poseTransfer"]["applied"] for g in plan["garments"]}
                self.assertEqual(moved, {"g1": True, "g2": True, "g3": False})   # skirt and tee transferred; the jeans are in their own pose
                self.assertEqual(global_document_store.get("ws_outfit", "outfit_sess").document["revision"], 4)
                # 9. Pattern edit inside the outfit, and conversion of the registered tee (verified by the engine).
                piece = saved["outfit"]["instances"][0]["garment"]["pattern"]["pieces"][0]
                notch = {"op": "garment_command", "instance": "g1",
                         "command": {"op": "add_notch", "piece": piece["id"], "edge": piece["edges"][1]["id"], "t": 0.5}}
                r = await _turn(eng, jm, [{"tool": "apply_design_command", "params": {"commands": [notch, {"op": "convert_garment_to_pattern", "instance": "g2"}]}}],
                                approved=True)
                self.assertTrue(r["success"], r)
                conv = r["data"]["results"][1]["created"]["conversion"]
                self.assertTrue(conv["constructionIdentical"])
                self.assertEqual(conv["generatorFingerprint"], conv["patternFingerprint"])
                # 10. Compare and undo (session snapshot).
                r = await _turn(eng, jm, [{"tool": "compare_garment_revisions", "params": {}}])
                self.assertTrue(r["success"], r)
                params = {d["param"] for d in r["data"]["parameter_diffs"]}
                self.assertIn("instances.g3", params)
                r = await _turn(eng, jm, [{"tool": "undo_garment_document_change", "params": {}}])
                self.assertTrue(r["success"], r)
                self.assertEqual(r["data"]["restored_revision"], 4)
                # 11. Fit the outfit through the engine job path: layered build, per-garment metrics.
                r = await _turn(eng, jm, [{"tool": "fit_garment_on_avatar", "params": {"use_active_document": True}}])
                self.assertTrue(r["dispatched_to_job"], r)
                job = await _wait(jm, r["job_id"])
                self.assertEqual(job.status, JobStatus.COMPLETED, job.error)
                data = job.result["data"]
                self.assertEqual(data["garment"], "outfit")
                self.assertTrue(data["fit"]["finite"])
                self.assertIsNone(data["fit"]["fit_check_pass"])        # no gate is invented for outfits
                self.assertEqual([m["instanceId"] for m in data["garments"]], ["g1", "g2"])
                self.assertEqual(len(data["inner_stage_fits"]), 1)
                self.assertLess(data["fit"]["seam_gap_max_mm"], 4.0)

            asyncio.run(go())

    def test_fabric_texture_reference(self):
        """Textures are render-only references: assigned through the same design command, reported honestly
        (missing / decoded), refused when they escape the document folder, and never change the construction."""
        with tempfile.TemporaryDirectory() as tmp:
            path = str(Path(tmp) / "textured.clo3d.json")

            async def go():
                jm = JobManager()
                eng = self.engine
                sid = "texture_sess"
                r = await _turn(eng, jm, [{"tool": "create_garment_document", "params": {
                    "garment_kind": "outfit", "name": "Textured", "save_path": path,
                    "garments": [{"style": "aline_skirt"}, {"style": "fitted_tee"}]}}], sid=sid)
                self.assertTrue(r["success"], r)
                fp_before = r["data"]["document"]["construction"]["fingerprint"]
                # Escaping reference: refused by the engine, document unchanged.
                bad = [{"op": "create_fabric", "id": "print", "name": "Print", "physicalPreset": "cotton_jersey", "textureAsset": "../outside.png"}]
                r = await _turn(eng, jm, [{"tool": "apply_design_command", "params": {"commands": bad}}], approved=True, sid=sid)
                self.assertEqual(r["error_code"], "INVALID_TEXTURE_REFERENCE", r)
                # Valid reference to a file that does not exist yet: accepted, reported as missing.
                ok = [{"op": "create_fabric", "id": "print", "name": "Print", "physicalPreset": "cotton_jersey", "textureAsset": "textures/print.ppm"},
                      {"op": "update_fabric_visual", "fabric": "print", "textureScaleM": 0.05, "textureRotationDeg": 15},
                      {"op": "assign_garment_fabric", "instance": "g2", "fabric": "print"}]
                r = await _turn(eng, jm, [{"tool": "apply_design_command", "params": {"commands": ok, "save": True}}], approved=True, sid=sid)
                self.assertTrue(r["success"], r)
                r = await _turn(eng, jm, [{"tool": "inspect_outfit", "params": {}}], sid=sid)
                self.assertTrue(r["success"], r)
                st = {t["fabric"]: t for t in r["data"]["texture_status"]}
                self.assertEqual(st["print"]["status"], "TEXTURE_MISSING")
                self.assertTrue(st["print"]["render_only"])
                # Provide the file (binary PPM, 2x2): now decoded.
                (Path(tmp) / "textures").mkdir()
                (Path(tmp) / "textures" / "print.ppm").write_bytes(b"P6\n2 2\n255\n" + bytes(range(12)))
                r = await _turn(eng, jm, [{"tool": "inspect_outfit", "params": {}}], sid=sid)
                st = {t["fabric"]: t for t in r["data"]["texture_status"]}
                self.assertEqual((st["print"]["status"], st["print"]["width"], st["print"]["height"]), ("OK", 2, 2))
                # The saved document holds the reference only; the construction (same physical preset) is unchanged.
                saved = json.loads(Path(path).read_text(encoding="utf-8"))
                vis = next(f for f in saved["fabrics"] if f["id"] == "print")["visual"]
                self.assertEqual(vis["textureAsset"], "textures/print.ppm")
                self.assertAlmostEqual(vis["textureScaleM"], 0.05, places=6)
                self.assertAlmostEqual(vis["textureRotationDeg"], 15.0, places=5)
                self.assertEqual(saved["construction"]["fingerprint"], fp_before)

            asyncio.run(go())


if __name__ == "__main__":
    unittest.main()
