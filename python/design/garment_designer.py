"""
Designing a garment and improving its fit with the C++ engine (Phase 17).

    design -> compose_garment (C++ drafts an ordinary editable pattern) -> fit on the avatar -> inspect -> change the
    design where the inspection says what acts on the problem -> fit again -> keep the change only if the fit is better

Python makes no geometry and judges no fit: the pattern comes from the composer (cpp/fitting/GarmentComposer.h), the
findings, their positions, the property that acts on them and the score used for comparing versions from the inspector
(cpp/fitting/GarmentInspector.h). This module only decides what to try next, and records why.

Limits it keeps: at most `max_rounds` changes; properties the user asked for are not changed (a remaining problem that
only they would solve is reported as a trade-off); a change that does not improve the score is taken back.
"""
import os
import re
import uuid
from copy import deepcopy
from pathlib import Path
from typing import Any, Callable, Dict, List, Optional, Tuple

from python.design.design_request import RANGES, applies, clamp, default_of

_REPO = Path(__file__).resolve().parent.parent.parent
_STEP = {"chest_ease": 0.03, "waist_ease": 0.03, "hip_ease": 0.03, "leg_ease": 0.04, "torso_ease": 0.02, "flare": 0.15, "seat_rise": 0.02}
_BETTER = 0.97          # a change is kept when the score falls by at least 3 %: less is within the fit's own scatter

LIMITS = [
    "The fit is a simulation on the neutral SMPL avatar with estimated fabric values; it is not a tested physical fit.",
    "The blocks are simplified: no facings, linings, pockets or grading. A zip is drafted as an opening in the pattern and shown closed; it is not opened in the simulation.",
]


def choose_construction(design: Dict[str, Any], fixed: List[str]) -> Tuple[Dict[str, Any], List[str]]:
    """Construction the request left open, chosen as a pattern cutter would: how a woven garment gets its waist shape and
    how one gets into it. A knitted cloth stretches over the body and needs neither. Returns the design and the reasons."""
    d, why = dict(design), []
    t, knit = d.get("type"), d.get("fabric") == "cotton_jersey"

    def choose(prop: str, value: Any, reason: str) -> None:
        if prop not in d and prop not in fixed:
            d[prop] = value
            why.append(reason)

    if knit:
        spared = [name for name, has in (("darts", d.get("darts") == "waist" or d.get("bust_dart") == "side"), ("a zip", d.get("closure", "none") != "none")) if not has]
        return d, [f"Jersey stretches over the body, so the garment needs no {' and no '.join(x.replace('a zip', 'zip') for x in spared)}."] if t in ("dress", "jumpsuit") and spared else []
    gathered = float(d.get("gather", 1.0)) > 1.0
    if t in ("dress", "jumpsuit"):
        choose("closure", "zip_back", "Zip at the centre back: a woven waist does not stretch over the shoulders or the hips.")
    if t == "dress" and not gathered:
        choose("darts", "waist", "Waist darts in front and back: they take in the waist where the body narrows instead of only at the side seams.")
    if t == "skirt":
        choose("waist_finish", "band", "Waistband: the skirt hangs from a double band instead of its own cut edge.")
        if d.get("waist_finish") == "band":
            choose("closure", "zip_back", "Zip at the centre back: the closed waistband would not pass the hips.")
            if not gathered:
                choose("darts", "waist", "Waist darts: they shape the skirt from the hips up to the waistband.")
    if t == "trousers" and d.get("waist_finish") == "band":
        choose("closure", "zip_front", "Zip at the centre front: the closed waistband would not pass the hips.")
    if t in ("skirt", "trousers") and d.get("waist_finish") == "band":
        choose("waist_ease", 0.03, "The waistband is cut close, 3% wider than the waist: it holds the garment up and lies flat under a top.")
    return d, why


class DesignFailed(RuntimeError):
    def __init__(self, code: str, message: str):
        super().__init__(f"{code}: {message}")
        self.code = code


class Cancelled(Exception):
    pass


def design_dir() -> Path:
    d = Path(os.environ.get("CLO3D_DESIGN_DIR", str(_REPO / "designs")))
    d.mkdir(parents=True, exist_ok=True)
    return d


def new_design_path(name: str) -> str:
    stem = re.sub(r"[^A-Za-z0-9_-]+", "_", name).strip("_").lower()[:48] or "garment"
    return str(design_dir() / f"{stem}_{uuid.uuid4().hex[:8]}.clo3d.json")


def designs_of(document: Dict[str, Any]) -> Dict[str, Dict[str, Any]]:
    """The designed garments of a document: {"" (pattern document) or instance id: design}."""
    if document.get("garmentKind") == "pattern":
        d = (document.get("pattern") or {}).get("design")
        return {"": deepcopy(d)} if isinstance(d, dict) else {}
    out = {}
    for inst in (document.get("outfit") or {}).get("instances", []):
        d = ((inst.get("garment") or {}).get("pattern") or inst.get("pattern") or {}).get("design")
        if isinstance(d, dict):
            out[inst.get("instanceId", "")] = deepcopy(d)
    return out


def compose_command(instance: str, design: Dict[str, Any]) -> Dict[str, Any]:
    cmd = {"op": "compose_garment", "design": {k: v for k, v in design.items() if k != "edited"}}
    return {"op": "garment_command", "instance": instance, "command": cmd} if instance else cmd


class GarmentDesigner:
    def __init__(self, engine: Any, is_cancelled: Optional[Callable[[], bool]] = None,
                 report: Optional[Callable[[int, int, str], None]] = None, actor: str = "agent"):
        self.engine = engine
        self.is_cancelled = is_cancelled or (lambda: False)
        self.report = report or (lambda done, total, stage: None)
        self.actor = actor
        self.steps: List[Dict[str, Any]] = []     # what was tried, in order, with the measured result
        self.decisions: List[str] = []
        self.drafts: List[List[str]] = []         # how each garment was drafted, for the version that is kept

    async def call(self, op: str, params: Dict[str, Any], timeout_s: float = 900.0) -> Dict[str, Any]:
        out = await self.engine.run_streaming(op, params, is_cancelled=self.is_cancelled, timeout_s=timeout_s)
        if out.get("cancelled"):
            raise Cancelled()
        if not out.get("success"):
            raise DesignFailed(out.get("errorCode", "ENGINE_ERROR"), out.get("error", "the engine reported a failure"))
        return out.get("data", {})

    async def create(self, name: str, designs: List[Dict[str, Any]], self_collision: bool = True) -> Dict[str, Any]:
        one = len(designs) == 1
        params: Dict[str, Any] = {"garment_kind": "pattern" if one else "outfit", "name": name, "actor": self.actor, "source": "agent", "build": False}
        if one:
            params["template"] = "blank"
        document = (await self.call("document_create", params, 120.0))["document"]
        for flag in ("selfCollision", "pressedSeams", "contactFriction", "joinedSeams", "movingFit") if self_collision else ():
            document = (await self.call("document_update_parameter", {"document": document, "parameter": flag, "value": True, "build": False,
                                                                     "actor": self.actor, "source": "agent"}, 120.0))["document"]
        if one:
            commands = [compose_command("", designs[0])]
        else:   # innermost first
            commands = [{"op": "add_garment", "style": "pattern", "design": d, "name": garment_title(d)} for d in designs]
        data = await self.call("document_apply_command", {"document": document, "commands": commands, "actor": self.actor, "source": "agent"}, 180.0)
        for r in data.get("results", []):
            self.drafts.append((r.get("created") or {}).get("decisions", []))
        return data["document"]

    async def fit(self, document: Dict[str, Any], label: str) -> Dict[str, Any]:
        data = await self.call("document_fit", {"document": document})
        inspection = data.get("inspection")
        if not isinstance(inspection, dict):
            raise DesignFailed("FIT_FAILED", "the fit gave no usable cloth to inspect")
        self.steps.append({"action": label, "penalty": inspection["penalty"], "major": inspection["major"], "minor": inspection["minor"],
                           "seam_gap_max_mm": inspection["seam_gap_max_mm"], "stretch_p95": inspection["stretch_p95"],
                           "through_body": inspection["through_body"], "through_cloth": inspection["through_cloth"], "kept": True})
        return data

    def propose(self, designs: Dict[str, Dict[str, Any]], inspection: Dict[str, Any], locked: Dict[str, List[str]],
                tried: set) -> Tuple[Dict[str, Dict[str, Any]], List[str], List[str]]:
        """Changed designs for the findings that name a property, why, and what the user's own wishes rule out."""
        wanted: Dict[Tuple[str, str], List[Dict[str, Any]]] = {}
        blocked: List[str] = []
        for f in inspection.get("findings", []):
            options = [a for a in [f.get("adjust"), *(f.get("alternatives") or [])] if a]
            if not options:
                continue
            inst = f.get("piece", "").split(":")[0] if "" not in designs else ""
            design = designs.get(inst)
            if design is None:
                continue
            for adjust in options:   # the first one that this garment has and that was not tried yet
                prop = adjust["property"]
                if prop == "leg_ease" and not applies(design, prop):   # the thigh region of a skirt
                    prop = "flare"
                if not applies(design, prop) or (inst, prop) in tried:
                    continue
                if prop == "bust_dart" and (design.get(prop) == adjust.get("choice") or (design.get(prop, "auto") == "auto" and design.get("fabric") != "cotton_jersey")):
                    continue   # it has them already: woven cloth gets them where the bust needs the length
                if prop in locked.get(inst, []):
                    blocked.append(f"{f['message']}. " + ("Bust darts" if prop == "bust_dart" else f"More {prop.replace('_', ' ')}") + " would help, but the request fixed it.")
                    continue
                wanted.setdefault((inst, prop), []).append({**f, "direction": adjust["direction"], "choice": adjust.get("choice")})
                break
        changed = deepcopy(designs)
        reasons = []
        for (inst, prop), found in wanted.items():
            if found[0].get("choice"):
                changed[inst][prop] = found[0]["choice"]
                reasons.append(f"{(inst + ': ') if inst else ''}{prop.replace('_', ' ')}: {found[0]['choice']}, because {found[0]['message']}")
                continue
            serious = any(f["severity"] == "major" for f in found)
            old = float(designs[inst].get(prop, default_of(designs[inst], prop)))
            new = clamp(prop, old + found[0]["direction"] * _STEP[prop] * (2.0 if serious else 1.0))
            if new == old:
                blocked.append(f"{found[0]['message']}, and {prop.replace('_', ' ')} is already at its limit ({RANGES[prop][1]:g}).")
                continue
            changed[inst][prop] = new
            reasons.append(f"{(inst + ': ') if inst else ''}{prop.replace('_', ' ')} {old:.2f} -> {new:.2f}, because {found[0]['message']}")
        return changed, reasons, blocked

    async def move(self, document: Dict[str, Any], clips: List[str]) -> List[Dict[str, Any]]:
        data = await self.call("document_analyze_motion", {"document": document, "clips": clips, "quality": "accurate"}, 7200.0)
        return data.get("clips", [])

    async def improve_motion(self, best: Dict[str, Any], clips: List[str], locked: Dict[str, List[str]], rounds: int) -> List[Dict[str, Any]]:
        """Plays the motions; where the cloth is stretched beyond the engine's limit, gives room to the part that is
        stretched. A change stays only if the worst stretch falls and the standing fit gets no new serious problem."""
        self.report(0, rounds + 1, "MOVING")
        now = await self.move(best["document"], clips)
        for k in range(rounds):
            worst = motion_verdict(now)
            designs = designs_of(best["document"])
            design = designs.get("")   # one garment: in an outfit the layers hold each other and the cause is not this simple
            if worst <= 1.0 or design is None or design.get("edited"):
                break
            clip = max(now, key=lambda c: motion_verdict([c]))
            names = panel_names(best["document"])
            index = int((clip.get("metrics") or {}).get("worst_stretch_panel", -1))
            panel = names[index] if 0 <= index < len(names) else ""
            cause = ("leg_ease", "hip_ease") if "Leg" in panel else ("hip_ease",) if "Skirt" in panel or "Waistband" in panel else ("chest_ease",)
            free = [p for p in cause if p not in locked.get("", []) and applies(design, p)]
            said = f"in {clip.get('clip')} the cloth of '{panel}' stretches {100 * float(clip['metrics']['stretch_p95_worst']):.1f}% (95th percentile), more than the limit"
            if not free:
                best["tradeoffs"].append(f"{said[0].upper()}{said[1:]}. More {cause[0].replace('_', ' ')} would help, but the request fixed it.")
                break
            changed, notes = dict(design), []
            for p in free:
                old = float(design.get(p, default_of(design, p)))
                changed[p] = clamp(p, old + (0.08 if p == "leg_ease" else 0.03))
                notes.append(f"{p.replace('_', ' ')} {old:.2f} -> {changed[p]:.2f}")
            action = f"{', '.join(notes)}, because {said}"
            self.report(k + 1, rounds + 1, "IMPROVING")
            try:
                data = await self.call("document_apply_command", {"document": best["document"], "commands": [compose_command("", changed)], "actor": self.actor, "source": "agent"}, 180.0)
                fit = await self.fit(data["document"], action)
            except DesignFailed as e:
                self.steps.append({"action": action, "kept": False, "error": str(e)})
                break
            again = await self.move(data["document"], clips)
            after = motion_verdict(again)
            self.steps[-1]["motion_stretch_of_limit"] = [round(worst, 3), round(after, 3)]
            if after <= worst * _BETTER and fit["inspection"]["major"] <= best["fit"]["inspection"]["major"]:
                best.update(document=data["document"], fit=fit)
                now = again
                self.decisions.append(f"Kept: {action} (worst stretch {100 * worst:.0f}% -> {100 * after:.0f}% of the limit).")
                continue
            self.steps[-1]["kept"] = False
            self.decisions.append(f"Taken back: {action}. The motion got no better for it (worst stretch {100 * worst:.0f}% -> {100 * after:.0f}% of the limit).")
            break
        return now

    async def improve(self, document: Dict[str, Any], locked: Dict[str, List[str]], max_rounds: int) -> Dict[str, Any]:
        """Fits the document and changes its designs while that helps. Returns the best document with its fit."""
        total = max_rounds + 1
        self.report(0, total, "FITTING")
        best = {"document": document, "fit": await self.fit(document, "first fit")}
        tradeoffs: List[str] = []
        tried: set = set()
        for k in range(max_rounds):
            self.report(k + 1, total, "IMPROVING")
            inspection = best["fit"]["inspection"]
            designs = {i: d for i, d in designs_of(best["document"]).items() if not d.get("edited")}
            changed, reasons, blocked = self.propose(designs, inspection, locked, tried)
            tradeoffs = blocked
            if not reasons:
                break
            commands = [compose_command(i, d) for i, d in changed.items() if d != designs[i]]
            try:
                data = await self.call("document_apply_command", {"document": best["document"], "commands": commands, "actor": self.actor, "source": "agent"}, 180.0)
                fit = await self.fit(data["document"], "; ".join(reasons))
            except DesignFailed as e:   # e.g. a pattern that cannot be built: the previous version stays
                self.steps.append({"action": "; ".join(reasons), "kept": False, "error": str(e)})
                break
            before, after = inspection["penalty"], fit["inspection"]["penalty"]
            majors, majors_before = fit["inspection"]["major"], inspection["major"]
            # Better: a clearly lower score, or fewer serious problems at the same score.
            if (after <= before * _BETTER and majors <= majors_before) or (majors < majors_before and after <= before / _BETTER):
                best = {"document": data["document"], "fit": fit}
                order = list(designs)
                for (i, d), r in zip(((i, d) for i, d in changed.items() if d != designs[i]), data.get("results", [])):
                    notes = (r.get("created") or {}).get("decisions")
                    if notes and order.index(i) < len(self.drafts):
                        self.drafts[order.index(i)] = notes
                self.decisions.append(f"Kept: {'; '.join(reasons)} (score {before:.2f} -> {after:.2f}, lower is better; serious problems {majors_before} -> {majors}).")
                continue
            self.steps[-1]["kept"] = False
            self.decisions.append(f"Taken back: {'; '.join(reasons)}. It did not improve the fit (score {before:.2f} -> {after:.2f}).")
            tried |= {(i, p) for i, d in changed.items() for p in d if d[p] != designs[i].get(p)}
        best["tradeoffs"] = tradeoffs
        self.report(total, total, "DONE")
        return best


def motion_verdict(clips: List[Dict[str, Any]]) -> float:
    """The largest share of its stretch limit any clip reaches (1 = at the limit); the engine's gates hold the limits."""
    worst = 0.0
    for c in clips:
        for g in c.get("gates", []):
            if "stretch" in g.get("metric", "") and g.get("limit"):
                worst = max(worst, float(g["value"]) / float(g["limit"]))
    return worst


def panel_names(document: Dict[str, Any]) -> List[str]:
    return [p.get("name", "") for p in (document.get("pattern") or {}).get("pieces", [])]


def garment_title(design: Dict[str, Any]) -> str:
    return design.get("type", "garment").capitalize()


def order_for_layers(designs: List[Dict[str, Any]], explicit: List[List[str]]) -> Tuple[List[Dict[str, Any]], List[List[str]]]:
    """Innermost first: skirts and trousers under tops (worn untucked), dresses and jumpsuits innermost."""
    rank = {"dress": 0, "jumpsuit": 0, "trousers": 1, "skirt": 1, "top": 2}
    order = sorted(range(len(designs)), key=lambda i: rank.get(designs[i].get("type"), 1))
    return [designs[i] for i in order], [explicit[i] for i in order]


def describe(result: Dict[str, Any]) -> str:
    """The answer to the user, in Markdown: what was made, how it fits, what was changed and why, what is not good."""
    inspection = result["inspection"]
    lines = [f"## {result['name']}"]
    if result.get("decisions"):
        lines += ["", "How it was made:"] + [f"- {d}" for d in result["decisions"]]
    lines += ["", f"Fit: largest seam opening {inspection['seam_gap_max_mm']:.1f} mm, stretch {100 * inspection['stretch_p95']:.1f}% (95th percentile), "
                  f"{inspection['through_body']} of {inspection['triangles']} cloth triangles touch through the skin, {inspection['through_cloth']} pass through other cloth."]
    serious = [f["message"] for f in inspection["findings"] if f["severity"] == "major"]
    minor = [f["message"] for f in inspection["findings"] if f["severity"] != "major"]
    if serious:
        lines += ["", "Serious problems that remain:"] + [f"- {m}" for m in serious]
    if minor:
        lines += ["", "Smaller points:"] + [f"- {m}" for m in minor[:6]]
    if not serious and not minor:
        lines += ["", "The inspection found no problems."]
    for title, key in (("Because of what you asked for:", "tradeoffs"), ("I assumed:", "assumptions")):
        if result.get(key):
            lines += ["", title] + [f"- {t}" for t in result[key]]
    if result.get("not_made"):
        lines += ["", "You asked for these, but I cannot make them yet, so they are missing: " + ", ".join(result["not_made"]) + "."]
    for clip in result.get("motion", []):
        m = clip.get("metrics", {})
        lines += ["", f"Movement ({clip.get('clip')}): {clip.get('classification')}, stretch {100 * float(m.get('stretch_p95_worst', 0)):.0f}%, seams open at most "
                      f"{float(m.get('seam_gap_max_mm', 0)):.1f} mm, {m.get('penetrating_worst')} of {m.get('particles')} cloth points inside the body at worst."]
    if result.get("proposal"):
        lines += ["", "Nothing was changed yet. Say \"apply the fit changes\" to use this version."]
    lines += ["", "Keep in mind:"] + [f"- {t}" for t in LIMITS]
    return "\n".join(lines)


async def design_garment(engine: Any, params: Dict[str, Any], designs: List[Dict[str, Any]], explicit: List[List[str]], path: str,
                         assumptions: List[str], not_made: List[str], is_cancelled=None, report=None, actor: str = "agent") -> Dict[str, Any]:
    """Drafts, fits and improves new garments and writes them to `path` (a new file)."""
    d = GarmentDesigner(engine, is_cancelled, report, actor)
    designs, explicit = order_for_layers(designs, explicit)
    name = params.get("name") or " and ".join(garment_title(x) for x in designs)
    chosen: List[str] = []
    for k, design in enumerate(designs):
        if "leg_shape" in explicit[k] and design.get("leg_shape") == "slim":
            explicit[k] = [*explicit[k], "leg_ease", "hip_ease"]   # widening the legs would take back what was asked for
        designs[k], why = choose_construction(design, explicit[k])
        chosen += why
    document = await d.create(name, designs)
    ids = list(designs_of(document))
    best = await d.improve(document, dict(zip(ids, explicit)), int(params.get("max_rounds", 2)))
    motion: List[Dict[str, Any]] = []
    if params.get("motion_clips"):
        motion = await d.improve_motion(best, list(params["motion_clips"]), dict(zip(ids, explicit)), min(1, int(params.get("max_rounds", 2))))
    if is_cancelled and is_cancelled():
        raise Cancelled()
    if os.path.exists(path):
        raise DesignFailed("FILE_EXISTS", f"'{path}' already exists; choose another name")
    await d.call("document_save", {"document": best["document"], "path": path}, 120.0)
    return {"name": name, "document": best["document"], "document_path": path, "fit": best["fit"], "inspection": best["fit"]["inspection"], "steps": d.steps,
            "decisions": chosen + [n for notes in d.drafts for n in notes] + d.decisions, "tradeoffs": best["tradeoffs"], "assumptions": assumptions, "not_made": not_made, "motion": motion, "limits": LIMITS}


async def improve_fit(engine: Any, document: Dict[str, Any], max_rounds: int, is_cancelled=None, report=None, actor: str = "agent") -> Dict[str, Any]:
    """Works on a copy: returns the changes as design commands. The caller's document is not touched."""
    d = GarmentDesigner(engine, is_cancelled, report, actor)
    before = designs_of(document)
    best = await d.improve(document, {}, max_rounds)
    after = designs_of(best["document"])
    commands = [compose_command(i, x) for i, x in after.items() if x != before.get(i)]
    if not [x for x in before.values() if not x.get("edited")]:
        d.decisions.append("The fit was only inspected: this garment was not made from a design (or was edited by hand), so I do not redraft it.")
    return {"name": document.get("name", "Garment"), "fit": best["fit"], "inspection": best["fit"]["inspection"], "steps": d.steps, "decisions": d.decisions,
            "tradeoffs": best["tradeoffs"], "proposal": commands, "limits": LIMITS}
