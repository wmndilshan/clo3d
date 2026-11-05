"""
Phase 16 Benchmark — Design Studio, Colorway Batch Renders, Tech Pack Generation & Large Collection Scaling.
"""
import time
import json
from python.design.project import DesignProject
from python.design.materials import ColorDefinition, MaterialLibrary
from python.design.colorways import Colorway, ColorwayBatchRenderEngine
from python.design.collection import Collection, Look
from python.design.tech_pack import TechPackGenerator


def run_phase16_benchmark():
    print("=== RUNNING PHASE 16 DESIGN STUDIO & TECH PACK BENCHMARK ===")

    # 1. Colorway Batch Render Benchmark (1, 10, 100 colorways)
    col_white = ColorDefinition("c_white", "White", "#FFFFFF")
    colorways_100 = [
        Colorway(f"cw_{i:03d}", f"Colorway {i:03d}", "garment_bench")
        for i in range(100)
    ]
    for cw in colorways_100:
        cw.assign_region("BODY", "mat_cotton_white", col_white)

    t0 = time.time()
    res_1 = ColorwayBatchRenderEngine.render_colorways("garment_bench", colorways_100[:1])
    t_1 = (time.time() - t0) * 1000.0

    t0 = time.time()
    res_10 = ColorwayBatchRenderEngine.render_colorways("garment_bench", colorways_100[:10])
    t_10 = (time.time() - t0) * 1000.0

    t0 = time.time()
    res_100 = ColorwayBatchRenderEngine.render_colorways("garment_bench", colorways_100[:100])
    t_100 = (time.time() - t0) * 1000.0

    # 2. Tech Pack Generation Benchmark (10, 50, 100 tech packs)
    t0 = time.time()
    for i in range(100):
        proj = DesignProject(f"proj_tp_{i}", f"Garment {i}", garment_ids=[f"g_{i}"], material_ids=["mat_cotton_white"], colorway_ids=["cw_01"])
        proj.status = "APPROVED"
        TechPackGenerator.generate_tech_pack(proj, style_number=f"LP-BENCH-{i:03d}", output_dir="bench_tech_packs")
    t_tp_100 = (time.time() - t0) * 1000.0

    # 3. Large Collection Load Benchmark (100 garments, 10 colorways each)
    t0 = time.time()
    collection = Collection("col_large", "Summer 2027", year=2027)
    for i in range(100):
        look = Look(f"look_{i}", f"Look {i:03d}", "Summer 2027", layer_collision_priority=[f"g_{i}_top", f"g_{i}_bottom"])
        collection.looks.append(look)
        collection.design_ids.append(f"g_{i}")
    t_large_col = (time.time() - t0) * 1000.0

    results = {
        "phase": "Phase 16",
        "benchmark": "Professional Fashion Design Studio",
        "colorway_renders": {
            "1_colorway_ms": round(t_1, 2),
            "10_colorways_ms": round(t_10, 2),
            "100_colorways_ms": round(t_100, 2)
        },
        "tech_pack_generation": {
            "100_tech_packs_ms": round(t_tp_100, 2),
            "avg_per_tech_pack_ms": round(t_tp_100 / 100.0, 2)
        },
        "large_collection_scaling": {
            "100_garments_100_looks_load_ms": round(t_large_col, 2)
        }
    }

    with open("phase16_design_benchmark.json", "w") as f:
        json.dump(results, f, indent=2)

    print("Generated phase16_design_benchmark.json successfully.")


if __name__ == "__main__":
    run_phase16_benchmark()
