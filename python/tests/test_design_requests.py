"""The offline reader of garment requests against a corpus of everyday wording (python/tests/data/design_requests.json), and the
fabric record tools and choices of phase 19."""
import json
import os
import unittest

from python.agent.tool_registry import ENGINE_OPERATION, global_tool_registry
from python.design.design_request import default_of, parse_change, parse_request
from python.schemas.tool_permissions import ToolPermission

_ABSENT = {"sleeve_left": "none", "sleeve_right": "none", "shoulders": "both", "closure": "none", "waist_finish": "elastic", "bust_dart": "auto", "leg_shape": "straight",
           "darts": "none", "waist_height": "mid"}


def _wrong(design, want):
    wrong = []
    for key, value in want.items():
        got = design.get(key, _ABSENT.get(key))
        if isinstance(value, list) and len(value) == 2:
            got = default_of(design, key) if got is None else got
            if not value[0] <= got <= value[1]:
                wrong.append(f"{key} = {got}, wanted {value[0]} to {value[1]}")
        elif got != value:
            wrong.append(f"{key} = {got}, wanted {value}")
    return wrong


class TestRequestCorpus(unittest.TestCase):
    def setUp(self):
        with open(os.path.join(os.path.dirname(__file__), "data", "design_requests.json"), encoding="utf-8") as f:
            self.corpus = json.load(f)

    def test_new_garments(self):
        for case in self.corpus["create"]:
            with self.subTest(case["text"]):
                got = sorted(parse_request(case["text"]).designs, key=lambda d: d["type"])
                want = sorted(case["want"], key=lambda d: d["type"])
                self.assertEqual([d["type"] for d in got], [d["type"] for d in want])
                self.assertEqual([w for d, v in zip(got, want) for w in _wrong(d, v)], [])

    def test_changes(self):
        for case in self.corpus["change"]:
            with self.subTest(case["text"]):
                changed, _ = parse_change(case["text"], case["design"])
                self.assertTrue(changed)
                self.assertEqual(_wrong(changed, case["want"]), [])

    def test_a_deeper_neckline_starts_from_its_usual_depth(self):
        for neck, depth in (("v", 0.20), ("crew", 0.11), ("scoop", 0.16)):
            self.assertAlmostEqual(parse_change("a deeper neckline", {"type": "top", "neckline": neck})[0]["neck_depth"], depth)

    def test_a_complaint_is_not_read_as_a_wish(self):
        d = {"type": "dress", "length": 0.58}
        for words, prop, sign in (("too tight at the waist", "waist_ease", 1), ("too loose at the waist", "waist_ease", -1), ("much too long", "length", -1), ("too short", "length", 1)):
            before = d.get(prop, default_of(d, prop))
            self.assertGreater(sign * (parse_change(words, d)[0][prop] - before), 0, words)


class TestFabricRecordTools(unittest.TestCase):
    def test_registered_read_only(self):
        for name, op in (("list_fabric_records", "fabric_records"), ("check_fabric_record", "fabric_measurement_check")):
            tool = global_tool_registry.get(name)
            self.assertEqual((tool.category, tool.requires_approval, ENGINE_OPERATION[name]), (ToolPermission.READ_ONLY, False, op))
        self.assertTrue(global_tool_registry.validate_args("check_fabric_record", {"record_id": "TRI_KES_COTTON_TWILL_79"})[0])
        self.assertFalse(global_tool_registry.validate_args("check_fabric_record", {"path": "C:/anything.json"})[0])   # records of the library only


if __name__ == "__main__":
    unittest.main()
