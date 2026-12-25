"""
Garments from a description (Phase 17): the request reader, the improvement loop and the agent tools.

The loop is tested against a scripted engine (its decisions, not the cloth). The end-to-end test drafts and fits a real
garment with clo3d_engine_cli and is skipped, with the reason, when that binary has no compose_garment.
"""
import asyncio
import copy
import os
import sys
import tempfile
import unittest
from pathlib import Path
from typing import Any, Dict, List, Optional
from unittest import mock

from python.agent.langgraph_agent import LangGraphAgent
from python.agent.tool_registry import DESIGN_COMMAND_OPS, GarmentDesignSpec, global_tool_registry
from python.cad.engine_client import EngineClient
from python.design.design_request import CHOICES, RANGES, parse_change, parse_request
from python.design.garment_designer import choose_construction
from python.design.document_store import global_document_store
from python.jobs.job_manager import JobManager, JobStatus
from python.providers.llm_provider import LLMProvider, MockLLMProvider
from python.workspace.workspace_model import ProjectMember, Workspace


def _finding(code="STRETCHED", severity="minor", piece="Bodice Front", prop: Optional[str] = "chest_ease", message="Bodice Front is stretched"):
    f = {"code": code, "severity": severity, "piece": piece, "where": "chest", "message": message, "value": 0.1, "at": [0, 0, 0]}
    if prop:
        f["adjust"] = {"property": prop, "direction": 1}
    return f


class ScriptedEngine:
    """Answers as the engine does; the score of a fit comes from `score(designs)`."""
    binary_path = "scripted"

    def __init__(self, score, findings):
        self.score, self.findings, self.calls, self.saved = score, findings, [], {}

    def is_available(self):
        return True

    async def execute_tool(self, name, params=None, **kw):
        return await self.run_streaming(name, params)

    async def run_streaming(self, name, params=None, on_progress=None, is_cancelled=None, timeout_s=0, **kw):
        if is_cancelled and is_cancelled():
            return {"cancelled": True, "success": False}
        self.calls.append(name)
        p = copy.deepcopy(params or {})
        if name == "document_create":
            doc = {"documentId": "d1", "name": p["name"], "garmentKind": p["garment_kind"], "revision": 1, "simulation": {}, "pattern": {"pieces": [{"name": "Front Left Leg"}]}, "outfit": {"instances": []}}
            return {"success": True, "data": {"document": doc}}
        doc = p.get("document")
        if name == "document_update_parameter":
            doc["simulation"][p["parameter"]] = p["value"]
            return {"success": True, "data": {"document": doc}}
        if name == "document_apply_command":
            for c in p["commands"]:
                if c["op"] == "compose_garment":
                    doc["pattern"]["design"] = c["design"]
                elif c["op"] == "add_garment":
                    n = len(doc["outfit"]["instances"]) + 1
                    doc["outfit"]["instances"].append({"instanceId": f"g{n}", "garment": {"pattern": {"design": c["design"]}}})
                else:
                    next(i for i in doc["outfit"]["instances"] if i["instanceId"] == c["instance"])["garment"]["pattern"]["design"] = c["command"]["design"]
            doc["revision"] += 1
            return {"success": True, "data": {"document": doc, "results": [{"created": {"decisions": ["Drafted."]}}]}}
        if name == "document_fit":
            designs = [doc["pattern"]["design"]] if doc["garmentKind"] == "pattern" else [i["garment"]["pattern"]["design"] for i in doc["outfit"]["instances"]]
            found = self.findings(designs)
            return {"success": True, "data": {"fit": {"fingerprint": "f"}, "inspection": {
                "penalty": self.score(designs), "findings": found, "major": sum(f["severity"] == "major" for f in found),
                "minor": sum(f["severity"] != "major" for f in found), "seam_gap_max_mm": 0.1, "stretch_p95": 0.05, "through_body": 0, "through_cloth": 0, "triangles": 100}}}
        if name == "document_analyze_motion":
            v = self.stretch(doc["pattern"]["design"])
            return {"success": True, "data": {"clips": [{"clip": c, "classification": "x", "metrics": {"stretch_p95_worst": v, "worst_stretch_panel": 0},
                                                        "gates": [{"metric": "stretch p95", "value": v, "limit": 0.20}]} for c in p["clips"]]}}
        if name == "document_save":
            Path(p["path"]).write_text("{}")
            self.saved[p["path"]] = doc
            return {"success": True, "data": {}}
        return {"success": False, "errorCode": "UNKNOWN", "error": name}


class Scripted(LLMProvider):
    def __init__(self, steps):
        self.steps = steps

    async def generate_plan(self, prompt, scene_snapshot, available_tools=None):
        return self.steps


async def _turn(engine, jm, steps, sid, approved=False) -> Dict[str, Any]:
    ws = Workspace(workspace_id="ws_design", name="Design")
    ws.add_member(ProjectMember(user_id="designer", username="designer", role="DESIGNER"))
    agent = LangGraphAgent(workspace=ws, llm_provider=Scripted(steps), engine_client=engine, job_manager=jm, max_retries=0)
    out = await agent.run({"request_id": "r", "session_id": sid, "user_id": "designer", "workspace_id": "ws_design", "approved": approved,
                           "user_prompt": "x", "scene_revision": 1, "scene_snapshot": {}})
    return out["tool_results"][0]


async def _finish(jm, result) -> Any:
    assert result.get("job_id"), result
    while jm.get_job(result["job_id"]).status not in (JobStatus.COMPLETED, JobStatus.FAILED, JobStatus.CANCELLED):
        await asyncio.sleep(0.05)
    return jm.get_job(result["job_id"])


class TestRequestReader(unittest.TestCase):
    def test_garments(self):
        r = parse_request("Design a red one-shoulder playsuit on the right shoulder")
        self.assertEqual(len(r.designs), 1)
        d = r.designs[0]
        self.assertEqual((d["type"], d["shoulders"], d["sleeve_left"], d["inseam"]), ("jumpsuit", "right", "none", 0.08))
        r = parse_request("a white tee and a long denim skirt")
        self.assertEqual([d["type"] for d in r.designs], ["top", "skirt"])
        self.assertEqual((r.designs[1]["length"], r.designs[1]["fabric"]), (1.0, "denim"))
        self.assertNotIn("color", r.designs[1])
        d = parse_request("a knee-length dress with a full skirt, long sleeves and a v neck").designs
        self.assertEqual(len(d), 1)
        self.assertEqual((d[0]["length"], d[0]["flare"], d[0]["sleeve_left"], d[0]["neckline"]), (0.58, 1.0, "long", "v"))

    def test_what_cannot_be_made_is_reported(self):
        self.assertEqual(parse_request("a dress with pockets and a zip").not_made, ["pockets"])   # a zip is drafted since Phase 18
        r = parse_request("a coat")
        self.assertEqual((r.designs, r.not_made), ([], ["jackets and coats"]))
        self.assertTrue(parse_request("a strapless dress").assumptions)   # the length was assumed

    def test_construction_words(self):
        one = lambda t: parse_request(t).designs[0]
        self.assertEqual(one("a dress with a front zip")["closure"], "zip_front")
        self.assertEqual(one("a v-neck dress with a front zip")["closure"], "zip_back")    # not drafted for a V-neck
        self.assertEqual(one("a dress without a zip")["closure"], "none")
        self.assertEqual((one("a gathered skirt")["gather"], one("a gathered skirt")["waist_finish"]), (1.35, "band"))
        d = one("high-waisted trousers with a waistband and a zip")
        self.assertEqual((d["waist_height"], d["waist_finish"], d["closure"]), ("high", "band", "zip_front"))
        d = one("a white shirt with cuffs and a mandarin collar")
        self.assertEqual((d["cuffs"], d["collar"], d["neckline"]), ("band", "stand", "crew"))
        self.assertIn("cuffs", parse_request("a strapless dress with cuffs").not_made)
        self.assertIn("collars", parse_request("a dress with a lapel").not_made)

    def test_construction_is_chosen_with_reasons(self):
        d, why = choose_construction({"type": "dress"}, [])
        self.assertEqual((d["closure"], d["darts"], len(why)), ("zip_back", "waist", 2))
        self.assertNotIn("darts", choose_construction({"type": "dress", "gather": 1.3}, [])[0])
        self.assertNotIn("closure", choose_construction({"type": "dress", "fabric": "cotton_jersey"}, [])[0])
        self.assertEqual(choose_construction({"type": "dress", "closure": "none"}, ["closure"])[0]["closure"], "none")
        d, _ = choose_construction({"type": "skirt"}, [])
        self.assertEqual((d["waist_finish"], d["closure"], d["darts"], d["waist_ease"]), ("band", "zip_back", "waist", 0.03))
        self.assertEqual(choose_construction({"type": "skirt", "waist_ease": 0.10}, ["waist_ease"])[0]["waist_ease"], 0.10)
        self.assertEqual(choose_construction({"type": "trousers"}, []), ({"type": "trousers"}, []))

    def test_every_design_read_is_within_the_schema(self):
        for t in ("oversized v-neck tee", "tight pencil skirt", "a 300 cm long skirt", "baggy cropped trousers", "strapless mini dress in pale blue chiffon",
                  "plunging jumpsuit with spaghetti straps", "tank top"):
            for d in parse_request(t).designs:
                GarmentDesignSpec(**d)
                for k, v in d.items():
                    if k in RANGES:
                        self.assertTrue(RANGES[k][0] <= v <= RANGES[k][1], (t, k, v))
                    elif k in CHOICES:
                        self.assertIn(v, CHOICES[k])

    def test_changes(self):
        d = {"type": "dress", "length": 0.58, "sleeve_left": "short", "sleeve_right": "short"}
        self.assertEqual(parse_change("make it 5 cm longer", d)[0], {"length": 0.63})
        self.assertEqual(parse_change("make the sleeves longer", d)[0], {"sleeve_left": "elbow", "sleeve_right": "elbow"})
        self.assertEqual(parse_change("looser at the waist", d)[0], {"waist_ease": 0.13})
        self.assertEqual(parse_change("thank you", d)[0], {})


class TestDesignLoop(unittest.TestCase):
    def _design(self, engine, params, approved=False, sid=None):
        async def go():
            jm = JobManager()
            return await _finish(jm, await _turn(engine, jm, [{"tool": "design_garment", "params": params}], sid or self.id(), approved))
        return asyncio.run(go())

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        os.environ["CLO3D_DESIGN_DIR"] = self.tmp.name
        self.addCleanup(os.environ.pop, "CLO3D_DESIGN_DIR", None)

    def test_keeps_what_improves(self):
        eng = ScriptedEngine(lambda d: 5.0 - 20 * d[0].get("chest_ease", 0.08), lambda d: [_finding()])
        job = self._design(eng, {"request": "a crew neck top", "max_rounds": 2})
        self.assertEqual(job.status, JobStatus.COMPLETED, job.error)
        out = job.result["data"]
        self.assertAlmostEqual(out["document"]["pattern"]["design"]["chest_ease"], 0.14)
        self.assertEqual([s["kept"] for s in out["steps"]], [True, True, True])
        self.assertTrue(out["document"]["simulation"]["selfCollision"])
        self.assertTrue(os.path.isfile(job.result["document_path"]))
        self.assertIn("Kept: chest ease 0.08 -> 0.11", job.result["report_markdown"])
        st = global_document_store.get("ws_design", self.id())
        self.assertEqual((st.file_path, st.dirty), (out["document_path"], False))

    def test_takes_back_what_does_not(self):
        eng = ScriptedEngine(lambda d: 2.0 + d[0].get("chest_ease", 0.08), lambda d: [_finding()])
        out = self._design(eng, {"request": "a top", "max_rounds": 3}).result["data"]
        self.assertNotIn("chest_ease", out["document"]["pattern"]["design"])
        self.assertEqual([s["kept"] for s in out["steps"]], [True, False])   # the same change is not tried again
        self.assertTrue(any(d.startswith("Taken back") for d in out["decisions"]))

    def test_respects_the_request(self):
        eng = ScriptedEngine(lambda d: 5.0, lambda d: [_finding()])
        out = self._design(eng, {"request": "a tight top"}).result["data"]
        self.assertEqual(out["document"]["pattern"]["design"]["chest_ease"], 0.04)
        self.assertEqual(len(out["steps"]), 1)
        self.assertIn("the request fixed it", out["tradeoffs"][0])

    def test_motion_gives_room_where_the_cloth_binds(self):
        eng = ScriptedEngine(lambda d: 1.0, lambda d: [])
        eng.stretch = lambda d: 0.32 - 0.2 * d.get("leg_ease", 0.50)
        out = self._design(eng, {"request": "trousers", "motion_clips": ["Squat"], "max_rounds": 1}).result["data"]
        self.assertAlmostEqual(out["document"]["pattern"]["design"]["leg_ease"], 0.58)
        self.assertTrue(any("Squat" in x and x.startswith("Kept") for x in out["decisions"]))
        eng.stretch = lambda d: 0.25   # room does not help: the change is taken back
        out = self._design(eng, {"request": "trousers", "motion_clips": ["Squat"], "max_rounds": 1}, sid="motion2").result["data"]
        self.assertNotIn("leg_ease", out["document"]["pattern"]["design"])
        out = self._design(eng, {"request": "slim trousers", "motion_clips": ["Squat"], "max_rounds": 1}, sid="motion3").result["data"]
        self.assertEqual(out["document"]["pattern"]["design"]["leg_shape"], "slim")
        self.assertNotIn("leg_ease", out["document"]["pattern"]["design"])   # asked for: reported, not changed
        self.assertIn("the request fixed it", out["tradeoffs"][0])

    def test_a_planner_that_leaves_the_leg_length_out(self):
        for n, (words, kind, inseam) in enumerate((("wide trousers I can squat in", "trousers", 0.75), ("linen shorts", "trousers", 0.10), ("something for the garden", "trousers", 0.75),
                                                   ("a red playsuit", "jumpsuit", 0.08))):
            eng = ScriptedEngine(lambda d: 1.0, lambda d: [])
            out = self._design(eng, {"request": words, "garments": [{"type": kind}], "max_rounds": 0}, sid=f"legs{n}").result["data"]
            self.assertEqual(out["document"]["pattern"]["design"]["inseam"], inseam, words)

    def test_a_planner_that_leaves_out_what_the_words_say(self):
        for n, (words, garment, want) in enumerate((
                ("wool trousers with a front fly", {"type": "trousers"}, {"closure": "zip_front"}),
                ("a sweatshirt", {"type": "top"}, {"sleeve_left": "long", "sleeve_right": "long"}),
                ("a sweatshirt", {"type": "top", "shoulders": "left"}, {"sleeve_left": "long", "sleeve_right": None}),
                ("a cotton dress", {"type": "dress", "fabric": "cotton_jersey"}, {"fabric": "woven_blouse"}),
                ("a stretchy cotton dress", {"type": "dress", "fabric": "cotton_jersey"}, {"fabric": "cotton_jersey"}),
                ("a dress with a zip", {"type": "dress", "closure": "none"}, {"closure": "none"}))):   # what the planner did say stands
            out = self._design(ScriptedEngine(lambda d: 1.0, lambda d: []), {"request": words, "garments": [garment], "max_rounds": 0}, sid=f"words{n}").result["data"]
            made = out["document"]["pattern"]["design"]
            self.assertEqual({k: made.get(k) for k in want}, want, words)

    def test_outfit_changes_only_the_garment_concerned(self):
        def findings(d):
            return [_finding(piece="g1: Skirt Front", prop="hip_ease")]
        eng = ScriptedEngine(lambda d: 5.0 - 10 * d[0].get("hip_ease", 0.08), findings)
        out = self._design(eng, {"request": "a white tee and a denim skirt", "max_rounds": 1}).result["data"]
        inst = out["document"]["outfit"]["instances"]
        self.assertEqual([i["garment"]["pattern"]["design"]["type"] for i in inst], ["skirt", "top"])   # the tee is worn over the skirt
        self.assertAlmostEqual(inst[0]["garment"]["pattern"]["design"]["hip_ease"], 0.11)
        self.assertNotIn("hip_ease", inst[1]["garment"]["pattern"]["design"])

    def test_refusals(self):
        async def go():
            jm, eng = JobManager(), ScriptedEngine(lambda d: 1.0, lambda d: [])
            sid = self.id()
            r = await _turn(eng, jm, [{"tool": "design_garment", "params": {"request": "a winter coat"}}], sid)
            self.assertEqual(r["error_code"], "UNSUPPORTED_GARMENT")
            taken = Path(self.tmp.name) / "taken.clo3d.json"
            taken.write_text("mine")
            r = await _turn(eng, jm, [{"tool": "design_garment", "params": {"request": "a top", "save_path": str(taken)}}], sid)
            self.assertEqual((r["error_code"], taken.read_text()), ("FILE_EXISTS", "mine"))
            global_document_store.set_document("ws_design", sid, {"name": "Mine", "revision": 3, "documentId": "x"}, dirty=True)
            r = await _turn(eng, jm, [{"tool": "design_garment", "params": {"request": "a top"}}], sid)
            self.assertEqual(r["error_code"], "UNSAVED_CHANGES")
            r = await _turn(eng, jm, [{"tool": "design_garment", "params": {"request": "a top", "discard_unsaved": True}}], sid)
            self.assertEqual(r["error_code"], "APPROVAL_REQUIRED")
            self.assertFalse(eng.calls)
        asyncio.run(go())

    def test_document_opened_meanwhile_is_not_replaced(self):
        sid = self.id()

        def score(d):
            global_document_store.set_document("ws_design", sid, {"name": "Newer", "revision": 1, "documentId": "n"}, dirty=True)
            return 1.0
        job = self._design(ScriptedEngine(score, lambda d: []), {"request": "a top"}, sid=sid)
        self.assertEqual(job.status, JobStatus.COMPLETED, job.error)
        self.assertFalse(job.result["data"]["session_document"])
        self.assertEqual(global_document_store.get("ws_design", sid).document["name"], "Newer")

    def test_improvement_is_only_proposed_until_approved(self):
        async def go():
            jm, sid = JobManager(), self.id()
            eng = ScriptedEngine(lambda d: 5.0 - 20 * d[0].get("chest_ease", 0.08), lambda d: [_finding()])
            doc = {"documentId": "d1", "name": "Top", "garmentKind": "pattern", "revision": 4, "simulation": {}, "pattern": {"design": {"type": "top"}}}
            global_document_store.set_document("ws_design", sid, doc, dirty=False)
            r = await _turn(eng, jm, [{"tool": "apply_fit_proposal", "params": {}}], sid, approved=True)
            self.assertEqual(r["error_code"], "NO_PROPOSAL")
            job = await _finish(jm, await _turn(eng, jm, [{"tool": "improve_garment_fit", "params": {"max_rounds": 1}}], sid))
            self.assertEqual(job.status, JobStatus.COMPLETED, job.error)
            self.assertEqual(global_document_store.get("ws_design", sid).document, doc)
            r = await _turn(eng, jm, [{"tool": "apply_fit_proposal", "params": {}}], sid)
            self.assertEqual(r["error_code"], "APPROVAL_REQUIRED")
            r = await _turn(eng, jm, [{"tool": "apply_fit_proposal", "params": {}}], sid, approved=True)
            self.assertTrue(r["success"], r)
            st = global_document_store.get("ws_design", sid)
            self.assertAlmostEqual(st.document["pattern"]["design"]["chest_ease"], 0.11)
            self.assertEqual(st.undo_stack, [doc])
            # A proposal for an earlier revision is refused.
            global_document_store.set_fit_proposal("ws_design", sid, {"commands": [], "document_id": "d1", "revision": 4, "path": None})
            r = await _turn(eng, jm, [{"tool": "apply_fit_proposal", "params": {}}], sid, approved=True)
            self.assertEqual(r["error_code"], "DOCUMENT_CHANGED")
        asyncio.run(go())

    def test_hand_edited_garment_is_not_redrafted(self):
        async def go():
            jm, sid = JobManager(), self.id()
            eng = ScriptedEngine(lambda d: 5.0, lambda d: [_finding()])
            global_document_store.set_document("ws_design", sid, {"documentId": "d1", "name": "Top", "garmentKind": "pattern", "revision": 4, "simulation": {},
                                                                 "pattern": {"design": {"type": "top", "edited": True}}}, dirty=False)
            job = await _finish(jm, await _turn(eng, jm, [{"tool": "improve_garment_fit", "params": {}}], sid))
            self.assertEqual(job.result["data"]["proposal"], [])
            self.assertEqual(eng.calls, ["document_fit"])
        asyncio.run(go())


class TestAgentTools(unittest.TestCase):
    def test_schema(self):
        self.assertIn("compose_garment", DESIGN_COMMAND_OPS)
        for params, good in (({"request": "a dress"}, True), ({}, False), ({"garments": [{"type": "coat"}]}, False), ({"garments": [{"type": "top", "zip": True}]}, False),
                             ({"garments": [{"type": "skirt", "length": 3.0}]}, False), ({"garments": [{"type": "skirt", "length": 0.6}]}, True),
                             ({"garments": [{"type": "skirt", "motion_clips": ["Walk"]}]}, True), ({"garments": [{"type": "skirt", "motion_clips": ["Fly"]}]}, False)):
            self.assertEqual(global_tool_registry.validate_args("design_garment", params)[0], good, params)
        self.assertTrue(global_tool_registry.get("apply_fit_proposal").requires_approval)

    def test_mock_routes(self):
        plan = lambda t, s=None: asyncio.run(MockLLMProvider().generate_plan(t, s or {}))
        self.assertEqual(plan("Design a red dress")[0]["tool"], "design_garment")
        self.assertEqual(plan("Create a red dress with long sleeves")[0]["tool"], "design_garment")
        self.assertEqual(plan("Create a V-neck t-shirt")[0]["tool"], "design_garment")
        self.assertEqual(plan("Create a new skirt pattern")[0]["tool"], "create_garment_document")   # earlier routes stay
        self.assertNotEqual(plan("Create a simple T-shirt")[0]["tool"], "design_garment")
        self.assertEqual(plan("Make me a pair of shorts and check it in a squat")[0]["params"]["motion_clips"], ["Squat"])
        self.assertEqual(plan("Make a fitted white tee and a long denim skirt")[0]["tool"], "design_garment")
        self.assertNotIn("motion_clips", plan("Design a red jumpsuit")[0]["params"])   # "jump" is no motion here
        self.assertEqual(plan("Design a jumpsuit and test it jumping")[0]["params"]["motion_clips"], ["Jump"])
        doc = {"has_document": True, "design": {"type": "dress", "length": 0.58}}
        self.assertEqual(plan("improve the fit", doc)[0]["tool"], "improve_garment_fit")
        self.assertEqual(plan("apply the fit changes", doc)[0]["tool"], "apply_fit_proposal")
        p = plan("make it 5 cm longer", doc)
        self.assertEqual([s["tool"] for s in p], ["preview_design_command", "apply_design_command"])
        self.assertEqual(p[0]["params"]["commands"][0]["design"]["length"], 0.63)


def _engine() -> Optional[EngineClient]:
    c = EngineClient()
    if not c.is_available():
        return None
    out = asyncio.run(c.execute_tool("document_create", {"garment_kind": "pattern", "template": "blank", "build": False}, timeout_s=60.0))
    if not out.get("success"):
        return None
    out = asyncio.run(c.execute_tool("document_apply_command", {"document": out["data"]["document"], "build": False,
                                                                "command": {"op": "compose_garment", "design": {"type": "skirt"}}}, timeout_s=120.0))
    return c if out.get("success") else None


class TestEngineEvents(unittest.TestCase):
    def test_a_result_line_longer_than_64_kb(self):
        """A garment document is one line of output; asyncio's default line limit is 64 KB."""
        real = asyncio.create_subprocess_exec
        script = "import sys, json; sys.stdin.read(); print(json.dumps({'event': 'result', 'success': True, 'data': {'x': 'y' * 300000}}), flush=True)"

        async def fake(_binary, **kw):
            return await real(sys.executable, "-c", script, **kw)

        client = EngineClient()
        client._bin_path = sys.executable
        with mock.patch("asyncio.create_subprocess_exec", fake):
            out = asyncio.run(client.run_streaming("document_fit", {}, timeout_s=30.0))
        self.assertEqual(len((out.get("data") or {}).get("x", "")), 300000, str(out)[:300])


class TestDesignE2E(unittest.TestCase):
    def test_design_fit_and_reopen(self):
        eng = _engine()
        if eng is None:
            self.skipTest("clo3d_engine_cli with compose_garment not found (set CLO3D_ENGINE_BIN)")

        async def go(tmp):
            jm, sid = JobManager(), self.id()
            path = str(Path(tmp) / "top.clo3d.json")
            job = await _finish(jm, await _turn(eng, jm, [{"tool": "design_garment", "params": {"request": "a white sleeveless top", "save_path": path, "max_rounds": 1}}], sid))
            self.assertEqual(job.status, JobStatus.COMPLETED, job.error)
            out = job.result["data"]
            self.assertEqual(out["inspection"]["particles_inside"], 0)
            self.assertLess(out["inspection"]["seam_gap_max_mm"], 2.0)
            r = await eng.execute_tool("document_load", {"path": path, "build": True}, timeout_s=120.0)
            self.assertTrue(r["success"], r)
            doc = r["data"]["document"]
            self.assertTrue(doc["pattern"]["pieces"] and doc["pattern"]["seams"])
            self.assertEqual(doc["pattern"]["design"]["type"], "top")
        with tempfile.TemporaryDirectory() as tmp:
            asyncio.run(go(tmp))


if __name__ == "__main__":
    unittest.main()
