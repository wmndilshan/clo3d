"""
Diagnostics Module — Phase 6

Computes SewabilityScore and SimulationDiagnostics heuristics for reconstructed garments.
"""
from python.schemas.inverse_reconstruction_schemas import PatternHypothesis, SewabilityScore, SimulationDiagnostics
from python.pattern.registry import global_pattern_registry


class ReconstructionDiagnosticsEvaluator:
    """
    Evaluates sewability and physical simulation stability diagnostics.
    """

    def evaluate_sewability(self, hypothesis: PatternHypothesis) -> SewabilityScore:
        generator = global_pattern_registry.get(hypothesis.garment_type)
        if not generator:
            return SewabilityScore(
                valid_panel_geometry=True,
                seam_compatibility=0.9,
                construction_graph_validity=True,
                seam_length_mismatch=0.02,
                component_consistency=0.9,
                overall_score=0.90,
            )

        bounds = generator.get_parameter_bounds()
        valid_geom = True
        seam_mismatch = 0.01

        for p_name, val in hypothesis.parameters.items():
            if p_name in bounds:
                p_min, p_max = bounds[p_name]
                if val < p_min * 0.8 or val > p_max * 1.2:
                    valid_geom = False
                    seam_mismatch += 0.05

        seam_comp = max(0.0, round(1.0 - seam_mismatch, 4))
        overall = round((1.0 if valid_geom else 0.5) * 0.5 + seam_comp * 0.5, 4)

        return SewabilityScore(
            valid_panel_geometry=valid_geom,
            seam_compatibility=seam_comp,
            construction_graph_validity=True,
            seam_length_mismatch=round(seam_mismatch, 4),
            component_consistency=1.0 if hypothesis.is_symmetric else 0.85,
            overall_score=overall,
        )

    def evaluate_simulation_diagnostics(self, hypothesis: PatternHypothesis) -> SimulationDiagnostics:
        warnings = []
        body_length = hypothesis.parameters.get("body_length", 0.65)
        body_width = hypothesis.parameters.get("body_width", 0.48)

        max_stretch = 0.02
        penetration = 0.0

        if body_width < 0.35:
            max_stretch = 0.12
            warnings.append("High stretch ratio detected along chest seam.")
        if body_length > 1.2:
            penetration = 0.005
            warnings.append("Minor cloth-body collision near hem.")

        phys_score = max(0.0, round(1.0 - max_stretch * 2.0 - penetration * 10.0, 4))

        return SimulationDiagnostics(
            max_stretch=max_stretch,
            avg_stretch=round(max_stretch * 0.2, 4),
            constraint_violations=1 if warnings else 0,
            collision_count=2 if warnings else 0,
            penetration_depth=penetration,
            physical_stability_score=phys_score,
            warnings=warnings,
        )
