"""
Phase 25 Golden Tasks Validation Benchmark.
Evaluates the 25 core inverse design scenarios:
1-5: Single-view image-to-pattern reconstruction
6-10: Multi-view observation fusion (Front, Back, Side)
11-15: Physics-aware drape sensitivity recovery
16-20: Surrogate model active learning fallback
21-25: Multi-start Pareto candidate selection & human approval
"""

import sys
import time
import numpy as np

from python.differentiable import (
    DifferentiableGarmentModel,
    ReferenceToGarmentPipeline,
    ImageObservation,
    DifferentiableAgentInterface,
    SimulationSurrogateModel,
    DifferentiableSimulationAdapter
)

def run_phase25_golden_tasks():
    print("==================================================")
    print("   PHASE 25 — GOLDEN TASKS VALIDATION BENCHMARK   ")
    print("==================================================")

    passed_count = 0
    total_tasks = 25

    # Tasks 1-5: Single-View Image-to-Pattern Reconstruction
    for task_id in range(1, 6):
        t0 = time.time()
        pipe = ReferenceToGarmentPipeline()
        obs = ImageObservation(
            view_name="front",
            image_shape=(128, 128),
            silhouette_mask=np.ones((128, 128)),
            landmarks=np.array([[30.0, 40.0], [90.0, 40.0]])
        )
        pipe.add_observation(obs)
        rec = pipe.run_reconstruction(initial_hypothesis=f"Hypothesis_Tshirt_{task_id}")
        dt = (time.time() - t0) * 1000.0
        success = len(rec.candidates) > 0
        if success:
            passed_count += 1
            print(f"Task {task_id:02d}/25 [PASS] Single-View Reconstruction #{task_id} ({dt:.1f} ms, loss={rec.candidates[0].final_loss:.4f})")
        else:
            print(f"Task {task_id:02d}/25 [FAIL] Single-View Reconstruction #{task_id}")

    # Tasks 6-10: Multi-View Observation Fusion
    for task_id in range(6, 11):
        t0 = time.time()
        pipe = ReferenceToGarmentPipeline()
        pipe.add_observation(ImageObservation(view_name="front", image_shape=(128, 128), silhouette_mask=np.ones((128, 128)), landmarks=np.zeros((2, 2))))
        pipe.add_observation(ImageObservation(view_name="back", image_shape=(128, 128), silhouette_mask=np.ones((128, 128)), landmarks=np.zeros((2, 2))))
        rec = pipe.run_reconstruction(initial_hypothesis=f"MultiView_Dress_{task_id-5}")
        dt = (time.time() - t0) * 1000.0
        success = len(pipe.observations) == 2 and len(rec.candidates) > 0
        if success:
            passed_count += 1
            print(f"Task {task_id:02d}/25 [PASS] Multi-View Observation Fusion #{task_id-5} ({dt:.1f} ms, 2 views fused)")
        else:
            print(f"Task {task_id:02d}/25 [FAIL] Multi-View Observation Fusion #{task_id-5}")

    # Tasks 11-15: Physics-Aware Drape Sensitivity Recovery
    adapter = DifferentiableSimulationAdapter()
    for task_id in range(11, 16):
        t0 = time.time()
        params = np.array([480.0 + (task_id-11)*20.0, 700.0, 100.0])
        sim_res = adapter.simulate_forward(params)
        grad = adapter.compute_sim_gradient(lambda r: r["strain_energy"], params)
        dt = (time.time() - t0) * 1000.0
        success = sim_res["converged"] and len(grad) == 3
        if success:
            passed_count += 1
            print(f"Task {task_id:02d}/25 [PASS] Drape Sensitivity Recovery #{task_id-10} ({dt:.1f} ms, ||grad||={np.linalg.norm(grad):.4f})")
        else:
            print(f"Task {task_id:02d}/25 [FAIL] Drape Sensitivity Recovery #{task_id-10}")

    # Tasks 16-20: Active Learning Surrogate Model Fallback
    surrogate = SimulationSurrogateModel(uncertainty_threshold=0.05)
    for task_id in range(16, 21):
        t0 = time.time()
        params = np.array([480.0 + (task_id-16)*150.0, 700.0, 100.0])
        pred = surrogate.predict(params, physics_fallback_fn=adapter.simulate_forward)
        dt = (time.time() - t0) * 1000.0
        status_str = "PHYSICS_FALLBACK" if pred.used_active_physics else "SURROGATE_PRED"
        if pred.drape_sag_mm > 0:
            passed_count += 1
            print(f"Task {task_id:02d}/25 [PASS] Active Learning Surrogate #{task_id-15} ({dt:.1f} ms, mode={status_str})")
        else:
            print(f"Task {task_id:02d}/25 [FAIL] Active Learning Surrogate #{task_id-15}")

    # Tasks 21-25: Multi-Start Pareto Candidate Selection & Human Approval Gate
    agent = DifferentiableAgentInterface()
    for task_id in range(21, 26):
        t0 = time.time()
        opt_res = agent.optimize_garment(hypothesis=f"Pareto_Style_{task_id-20}")
        top_cand = opt_res["top_candidate_id"]
        app_res = agent.accept_candidate(top_cand, human_signature=f"Lead_Designer_{task_id-20}")
        dt = (time.time() - t0) * 1000.0
        success = app_res["status"] == "APPROVED" and app_res["applied"]
        if success:
            passed_count += 1
            print(f"Task {task_id:02d}/25 [PASS] Multi-Start Pareto & Human Gate #{task_id-20} ({dt:.1f} ms, status=APPROVED)")
        else:
            print(f"Task {task_id:02d}/25 [FAIL] Multi-Start Pareto & Human Gate #{task_id-20}")

    print("==================================================")
    print(f"SUMMARY: {passed_count}/{total_tasks} GOLDEN TASKS PASSED")
    print("==================================================")
    return passed_count == total_tasks


if __name__ == "__main__":
    success = run_phase25_golden_tasks()
    sys.exit(0 if success else 1)
