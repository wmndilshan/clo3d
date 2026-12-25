"""
Evidence records and engineering reports from C++ engine analysis results.

Every statement produced here is derived from a number the production engine
returned (python/cad/engine_client.py -> cpp/tools/engine_cli.cpp ->
cpp/fitting/GarmentEngineeringAnalysis.h). Nothing is estimated, smoothed or
re-judged in Python: the gate statuses and classifications are the engine's.

Evidence types:
  SIMULATION_MEASUREMENT  a value measured in simulation (not a physical measurement)
  SIMULATION_GATE         a simulated value compared with an engineering limit
  LIMITATION              what the result does NOT establish (always attached)

Physical validity is never claimed: every record carries the engine's
provenance ("physical_validation": "NOT_VALIDATED", estimated materials,
unvalidated avatar deformation).
"""
from typing import Any, Dict, List

from python.agent.evidence import EvidenceRecord

ENGINE_SOURCE = "cpp_engine:garment_engineering_analysis"


def _fmt(v: Any, nd: int = 3) -> str:
    if isinstance(v, float):
        return f"{v:.{nd}f}"
    return str(v)


def engine_result_evidence(tool_name: str, data: Dict[str, Any]) -> List[EvidenceRecord]:
    records: List[EvidenceRecord] = []
    garment = data.get("garment", "?")
    rev = str(data.get("analysis_version", "?"))
    n = 0

    def add(kind: str, claim: str, value: Any) -> None:
        nonlocal n
        n += 1
        records.append(EvidenceRecord(
            evidence_id=f"{tool_name}:{garment}:{n}",
            source=ENGINE_SOURCE,
            evidence_type=kind,
            claim=claim,
            value=value,
            confidence=1.0,          # the value is what the engine computed; confidence in physical truth is NOT implied
            revision_id=f"analysis-{rev}",
        ))

    fit = data.get("fit")
    if isinstance(fit, dict):
        add("SIMULATION_MEASUREMENT",
            f"{garment} fitted-state stretch p95 is {_fmt(fit.get('stretch_p95'), 4)} "
            f"(registered fit gate {_fmt(fit.get('fit_stretch_gate'), 2)}); fit check "
            f"{'passes' if fit.get('fit_check_pass') else 'FAILS'}: {fit.get('fit_check_detail')}",
            {"stretch_p95": fit.get("stretch_p95"), "seam_gap_max_mm": fit.get("seam_gap_max_mm"),
             "penetrating": fit.get("penetrating"), "fingerprint": fit.get("fingerprint")})
    doc = data.get("document")
    if isinstance(doc, dict):
        mat = doc.get("material") or {}
        cons = doc.get("construction") or {}
        add("SIMULATION_MEASUREMENT",
            f"Document '{doc.get('name', garment)}' rev {doc.get('revision', '?')} "
            f"(kind={doc.get('garmentKind', garment)}, fingerprint={cons.get('fingerprint', '?')}, "
            f"material={mat.get('presetId', '?')}, provenance={mat.get('provenanceStatus', 'ESTIMATED')})",
            {"document_id": doc.get("documentId"), "revision": doc.get("revision"),
             "fingerprint": cons.get("fingerprint"), "material_provenance": mat.get("provenanceStatus")})
    for clip in data.get("clips", []) or []:
        name = clip.get("clip")
        for g in clip.get("gates", []):
            add("SIMULATION_GATE",
                f"{garment} {name} ({data.get('quality')}): {g.get('metric')} = {_fmt(g.get('value'), 5)} "
                f"vs limit {_fmt(g.get('limit'), 5)} -> {g.get('status')}"
                + (" (near limit: within the numerical sensitivity band)" if g.get("near_limit") else ""),
                g)
        add("SIMULATION_MEASUREMENT", f"{garment} {name}: classification {clip.get('classification')}",
            {"classification": clip.get("classification"), "metrics": clip.get("metrics")})
    prov = data.get("provenance", {})
    add("LIMITATION",
        "Simulation result only: materials are estimated, avatar deformation is not validated against human "
        "measurements, and the limits are engineering limits, not validated physical tolerances",
        prov)
    return records


def render_engine_report(tool_name: str, data: Dict[str, Any]) -> str:
    """A short engineering report in Markdown: what ran, what was measured, what it does not show."""
    lines: List[str] = []
    garment = data.get("garment_name", data.get("garment", "?"))
    lines.append(f"## {garment}: {'motion analysis' if data.get('clips') is not None else 'fit'} (C++ engine)")
    lines.append("")
    if data.get("garment_status"):
        lines.append(f"Registered status: {data['garment_status']}")
        lines.append("")
    fit = data.get("fit") or {}
    if fit:
        lines.append(
            f"**Fit:** stretch p95 {_fmt(fit.get('stretch_p95'), 4)} (gate {_fmt(fit.get('fit_stretch_gate'), 2)}), seam gap "
            f"{_fmt(fit.get('seam_gap_max_mm'), 2)} mm, {fit.get('penetrating')} particles inside the body; "
            f"fit check {'PASS' if fit.get('fit_check_pass') else 'FAIL'} ({fit.get('fit_check_detail')}). "
            f"Construction fingerprint `{fit.get('fingerprint')}`.")
        lines.append("")
    clips = data.get("clips")
    if clips:
        lines.append(f"**Motion ({data.get('quality')}, {data.get('substeps')} substeps):**")
        lines.append("")
        lines.append("| Clip | Class | Stretch p95 | Penetration | Depth (mm) | Seam gap (mm) |")
        lines.append("|---|---|---|---|---|---|")
        for c in clips:
            m = c.get("metrics", {})
            lines.append(
                f"| {c.get('clip')} | {c.get('classification')} | {_fmt(m.get('stretch_p95_worst'), 3)} | "
                f"{m.get('penetrating_worst')}/{m.get('particles')} | {_fmt(m.get('depth_max_mm'), 2)} | "
                f"{_fmt(m.get('seam_gap_max_mm'), 2)} |")
        lines.append("")
        lines.append("Limits: stretch p95 0.20, penetration 2%, depth 15 mm, seam gap 15 mm. KNOWN_LIMITATION = over a "
                     "limit that the registered test waives as a documented known limitation; NEAR_LIMIT = within the "
                     "numerical sensitivity band (the outcome may change with floating-point rounding).")
        if any("clearance" in c for c in clips):
            lines.append("")
            lines.append("Supplementary clearance (reporting only, not gated): hidden intersecting cloth triangles "
                         "(worst frame) per clip: " + ", ".join(
                             f"{c.get('clip')} {c['clearance'].get('tris_hidden_worst')}" for c in clips if "clearance" in c))
        lines.append("")
    lines.append("**Not established by this result:** physical fit or comfort. Materials are estimated presets, the "
                 "SMPL avatar's deformation is not validated, and no physical garment trial exists.")
    return "\n".join(lines)
