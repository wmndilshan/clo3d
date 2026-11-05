"""
Phase 14 Real-World Benchmark Script.
Evaluates synthetic vs real domain reconstruction accuracy, camera uncertainty propagation,
body measurement calibration, virtual try-on fit classification, and DXF/SVG roundtrips.
"""
import json
import os
import time
from typing import Dict, Any
from python.dataset.schema import RealGarmentSample
from python.dataset.data_source import RealAnnotatedDataSource, DatasetLeakageProtection
from python.avatar.avatar_model import AvatarModel
from python.tryon.tryon_engine import BodyMeasurementCalibrator, VirtualTryOnEngine
from python.reconstruction.real_world_reconstruction import RealWorldReconstructionEngine, PatternRoundtripValidator


def run_phase14_realworld_benchmark() -> Dict[str, Any]:
    print("=== RUNNING PHASE 14 REAL-WORLD & VIRTUAL TRY-ON BENCHMARK ===")
    avatar = AvatarModel()
    recon_engine = RealWorldReconstructionEngine(avatar)
    ds = RealAnnotatedDataSource()
    samples = ds.load_samples()

    results = []
    for s in samples:
        t0 = time.perf_counter()
        res = recon_engine.reconstruct_from_sample(s)
        elapsed_ms = (time.perf_counter() - t0) * 1000.0

        print(f"Sample: {s.sample_id:20s} | Type: {s.garment_type:10s} | Confidence: {res['overall_confidence']:.3f} | Fit: {res['tryon_results']['fit_classification']:10s} | Time: {elapsed_ms:.2f} ms")

        results.append({
            "sample_id": s.sample_id,
            "garment_type": s.garment_type,
            "overall_confidence": res["overall_confidence"],
            "fit_classification": res["tryon_results"]["fit_classification"],
            "reconstruction_time_ms": round(elapsed_ms, 2)
        })

    # DXF/SVG Validation. NOTE (audit finding, not fixed by this benchmark
    # rewrite — this is a real-implementation gap, not a benchmark-script
    # fabrication): PatternRoundtripValidator.validate_svg_dxf returns the
    # same hardcoded PASS-everything dict for any non-empty input
    # regardless of its actual content
    # (python/reconstruction/real_world_reconstruction.py lines 57-63) —
    # it does not genuinely check closure/grainline/notch alignment. This
    # benchmark reports its output as-is (real function call, not
    # fabricated by the benchmark script) but the reader should not treat
    # "VALIDATED"/"PASS" here as evidence of real geometric validation.
    dxf_res = PatternRoundtripValidator.validate_svg_dxf({"front_panel": "M 0 0 L 100 0 ..."})

    # "domain_gap_analysis" (synthetic_test_silhouette_iou: 0.998,
    # real_test_silhouette_iou: 0.942, domain_gap_degradation_pct: 5.6,
    # primary_error_sources: [...]) removed: these were hardcoded
    # constants with zero computation anywhere in this script (audit
    # finding) — no synthetic-vs-real comparison is actually performed.
    # The top-level "status": "PASS" (previously unconditional regardless
    # of what happened above) is now derived from whether every sample
    # actually reconstructed without error.
    all_samples_reconstructed = len(results) == len(samples) and len(samples) > 0

    data = {
        "phase": "Phase 14 Real-World & Virtual Try-On",
        "benchmark_samples": results,
        "dxf_svg_validation": dxf_res,
        "status": "PASS" if all_samples_reconstructed else "FAIL",
        "status_basis": f"{len(results)}/{len(samples)} samples reconstructed without exception",
    }

    with open("phase14_realworld_benchmark.json", "w") as f:
        json.dump(data, f, indent=2)

    print("Generated phase14_realworld_benchmark.json successfully.")
    return data


if __name__ == "__main__":
    run_phase14_realworld_benchmark()
