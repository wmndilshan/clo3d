"""
Phase 27 Wave 10 — Real Image-to-Observation Benchmark.

Benchmarks decode time, classical segmentation time, landmark extraction time,
component detection time, and color extraction time across controlled image fixtures.
Outputs results to phase10_image_observation_benchmark.json.
"""

import os
import json
import time
from typing import Dict, Any, List

from python.tests.fixtures.generate_test_fixtures import generate_all_fixtures
from python.multimodal.observation import ImageIngestionPipeline
from python.multimodal.vision import VisionProcessor


def run_benchmark() -> Dict[str, Any]:
    fixtures = generate_all_fixtures()
    pipeline = ImageIngestionPipeline()
    processor = VisionProcessor()

    results: List[Dict[str, Any]] = []
    total_start = time.perf_counter()

    for name, path in fixtures.items():
        t0 = time.perf_counter()
        obs = pipeline.ingest_image(path)
        t_decode = (time.perf_counter() - t0) * 1000.0

        t0 = time.perf_counter()
        seg_res = processor.segment_garment(obs)
        t_seg = (time.perf_counter() - t0) * 1000.0

        t0 = time.perf_counter()
        landmarks = processor.detect_landmarks(obs)
        t_lm = (time.perf_counter() - t0) * 1000.0

        t0 = time.perf_counter()
        components = processor.detect_components(obs)
        t_comp = (time.perf_counter() - t0) * 1000.0

        t0 = time.perf_counter()
        colors = processor.extract_colors(obs)
        t_color = (time.perf_counter() - t0) * 1000.0

        t0 = time.perf_counter()
        mat_cues = processor.extract_material_cues(obs)
        t_mat = (time.perf_counter() - t0) * 1000.0

        t_total_fixture = t_decode + t_seg + t_lm + t_comp + t_color + t_mat

        results.append(
            {
                "fixture_name": name,
                "resolution": obs.resolution,
                "content_hash": obs.content_hash[:12],
                "decode_ms": round(t_decode, 3),
                "segmentation_ms": round(t_seg, 3),
                "landmark_ms": round(t_lm, 3),
                "component_ms": round(t_comp, 3),
                "color_ms": round(t_color, 3),
                "material_ms": round(t_mat, 3),
                "total_fixture_ms": round(t_total_fixture, 3),
                "observed_landmarks_count": len(landmarks),
                "observed_components_count": len(components),
                "primary_color": colors.get("PRIMARY_COLOR_NAME", "UNKNOWN"),
            }
        )

    total_duration_ms = (time.perf_counter() - total_start) * 1000.0
    avg_fixture_ms = total_duration_ms / float(max(1, len(fixtures)))

    report = {
        "benchmark_name": "Wave 10 Real Image-to-Observation Benchmark",
        "timestamp": time.time(),
        "fixture_count": len(fixtures),
        "total_duration_ms": round(total_duration_ms, 3),
        "avg_fixture_duration_ms": round(avg_fixture_ms, 3),
        "fixtures": results,
        "provenance": "GENUINE_BENCHMARK_NO_FABRICATION",
    }

    out_path = os.path.join(os.path.dirname(__file__), "phase10_image_observation_benchmark.json")
    with open(out_path, "w", encoding="utf-8") as f:
        json.dump(report, f, indent=2)

    return report


if __name__ == "__main__":
    report = run_benchmark()
    print(f"Completed benchmark across {report['fixture_count']} fixtures in {report['total_duration_ms']:.2f} ms")
