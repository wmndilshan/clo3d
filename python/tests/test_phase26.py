"""
Unit Test Suite for Phase 26 Real-World 4D Garment Digital Twin & Temporal Inverse Design Loop.
Covers 30+ tests testing all temporal observation, video ingestion, tracking, decoupling, 4D state, XPBD, loss, system ID, dynamic fit, evidence, agent, jobs, and governance modules.
"""

import unittest
import os
import tempfile
import numpy as np

from python.temporal.model import (
    TemporalLandmarkTrack, TemporalBodyObservation, TemporalGarmentObservation,
    FrameObservation, TemporalSequence
)
from python.temporal.hashing import (
    compute_content_hash, compute_perceptual_hash, compute_sequence_hash, TemporalFrameHasher
)
from python.temporal.ingestion import VideoIngestionPipeline
from python.temporal.tracker import TemporalLandmarkTracker
from python.temporal.segmentation import TemporalSegmentationConsistency, TemporalMaskConsistencyObjective
from python.temporal.motion_estimation import (
    CameraMotionEstimator, BodyMotionEstimator, GarmentMotionEstimator, TemporalDecouplingEngine
)
from python.temporal.digital_twin_4d import TemporalState, Garment4DState, TemporalDigitalTwinState
from python.temporal.xpbd_temporal import WrinkleField, TemporalXPBDSimulator
from python.temporal.objectives import (
    WrinkleConsistencyObjective, TemporalSmoothnessObjective, TemporalInverseDesignObjective
)
from python.temporal.system_id import FabricSystemIdentificationEngine
from python.temporal.virtual_tryon_2d import (
    DynamicFitScore, DynamicFitReport, MotionRestrictionAnalyzer, ComfortProxyEvaluator, DynamicVirtualTryOnEngine2
)
from python.temporal.evidence_4d import EvidenceNode, TemporalEvidenceGraph
from python.temporal.agent_integration_4d import TemporalAgentInterface
from python.temporal.governance_4d import (
    DatasetGovernanceRecord, ActiveLearningSample, TemporalFashionEmbedding, SecuritySandbox, TemporalGovernanceQueue
)
from python.jobs.temporal_jobs import (
    VideoProcessingJob, TemporalTrackingJob, DynamicReconstructionJob, MaterialIdentificationJob, DynamicFitJob
)


class TestPhase26TemporalDigitalTwin(unittest.TestCase):

    def setUp(self):
        self.ingestion = VideoIngestionPipeline(target_fps=30.0)
        self.test_seq = self.ingestion.create_synthetic_sequence(num_frames=30, fps=30.0)

    # 1. Model & Data Containers
    def test_01_frame_observation_hashes(self):
        frame = self.test_seq.frames[0]
        self.assertTrue(len(frame.content_hash) > 0)
        self.assertTrue(len(frame.perceptual_hash) > 0)

    def test_02_sequence_hash_calculation(self):
        self.assertTrue(len(self.test_seq.sequence_hash) > 0)
        self.assertEqual(self.test_seq.total_frames, 30)

    def test_03_get_frame_by_index(self):
        f15 = self.test_seq.get_frame(15)
        self.assertIsNotNone(f15)
        self.assertEqual(f15.frame_id, 15)

    # 2. Frame Hashing
    def test_04_content_hashing_uniqueness(self):
        h1 = compute_content_hash(b"frame_data_1")
        h2 = compute_content_hash(b"frame_data_2")
        self.assertNotEqual(h1, h2)

    def test_05_perceptual_hashing_array(self):
        arr = np.zeros((32, 32, 3), dtype=np.uint8)
        phash = compute_perceptual_hash(arr)
        self.assertTrue(len(phash) > 0)

    def test_06_temporal_hasher_deduplication(self):
        hasher = TemporalFrameHasher()
        self.assertFalse(hasher.is_duplicate_content("hash_a"))
        self.assertTrue(hasher.is_duplicate_content("hash_a"))

    # 3. Video Ingestion
    def test_07_synthetic_sequence_ingestion(self):
        seq = self.ingestion.create_synthetic_sequence(num_frames=15, fps=15.0)
        self.assertEqual(len(seq.frames), 15)
        self.assertAlmostEqual(seq.duration_seconds, 1.0)

    def test_08_image_sequence_ingestion(self):
        seq = self.ingestion.ingest_image_sequence(["dummy_1.jpg", "dummy_2.jpg"])
        self.assertEqual(len(seq.frames), 2)

    # 4. Landmark Tracking
    def test_09_landmark_tracker_init_and_update(self):
        tracker = TemporalLandmarkTracker()
        lms = [TemporalLandmarkTrack("shoulder_l", "shoulder_l", 0, (0.4, 0.8))]
        tracker.initialize_tracks(lms)
        updated = tracker.update_frame(1, lms)
        self.assertEqual(len(updated), 1)

    def test_10_landmark_occlusion_prediction(self):
        tracker = TemporalLandmarkTracker()
        lms = [TemporalLandmarkTrack("shoulder_l", "shoulder_l", 0, (0.4, 0.8))]
        tracker.initialize_tracks(lms)
        # Miss frame 1 detection
        updated = tracker.update_frame(1, [])
        self.assertTrue(updated[0].occluded)

    # 5. Temporal Mask Consistency
    def test_11_segmentation_consistency_smoothing(self):
        smoother = TemporalSegmentationConsistency()
        smoothed_seq = smoother.enforce_sequence_consistency(self.test_seq)
        self.assertEqual(len(smoothed_seq.frames), 30)

    def test_12_mask_consistency_objective(self):
        obj = TemporalMaskConsistencyObjective()
        res = obj.evaluate_sequence(self.test_seq)
        self.assertIn("mask_temporal_loss", res)
        self.assertIn("jitter_score", res)

    # 6. Motion Decoupling
    def test_13_camera_body_garment_decoupling(self):
        engine = TemporalDecouplingEngine()
        decoupled = engine.process_and_decouple(self.test_seq)
        self.assertTrue(decoupled["decoupling_verified"])

    # 7. 4D Digital Twin State
    def test_14_garment_4d_state_record(self):
        state4d = Garment4DState(sequence_id=self.test_seq.sequence_id)
        state4d.record_frame(0, [[0.0, 1.0, 0.0]], [[0.0, 0.0, 0.0]])
        self.assertEqual(len(state4d.frame_positions), 1)

    def test_15_temporal_digital_twin_overall_hash(self):
        twin = TemporalDigitalTwinState()
        h = twin.get_overall_hash()
        self.assertTrue(len(h) > 0)

    # 8. XPBD Temporal Physics & Wrinkle Field
    def test_16_xpbd_simulator_stepping(self):
        sim = TemporalXPBDSimulator()
        sim.initialize_mesh([[0.0, 1.0, 0.0], [0.1, 1.0, 0.0]])
        pos, vel, wrinkles = sim.step_frame([[0.0, 0.0, 0.0]])
        self.assertEqual(len(pos), 2)
        self.assertGreaterEqual(len(wrinkles.amplitude), 2)

    # 9. Temporal Loss & Smoothness
    def test_17_wrinkle_consistency_objective(self):
        obj = WrinkleConsistencyObjective()
        wf = WrinkleField(amplitude=[0.1, 0.1])
        loss = obj.evaluate(self.test_seq, [wf])
        self.assertGreaterEqual(loss, 0.0)

    def test_18_temporal_smoothness_objective(self):
        obj = TemporalSmoothnessObjective()
        traj = [{"w": 50.0}, {"w": 50.1}, {"w": 50.2}]
        loss = obj.evaluate_parameter_trajectory(traj)
        self.assertGreaterEqual(loss, 0.0)

    def test_19_temporal_inverse_design_composite_loss(self):
        engine = TemporalInverseDesignObjective()
        res = engine.evaluate_total_loss(self.test_seq, [0.02, 0.03])
        self.assertIn("total_loss", res)
        self.assertIn("smoothness_loss", res)

    # 10. System Identification
    def test_20_fabric_system_id_classification(self):
        engine = FabricSystemIdentificationEngine()
        info = engine.identify_fabric_class(self.test_seq)
        self.assertIn(info["fabric_class"], ["COTTON", "DENIM", "SILK", "WOOL", "POLYESTER", "JERSEY", "LINEN"])

    def test_21_fabric_parameter_estimation(self):
        engine = FabricSystemIdentificationEngine()
        params = engine.estimate_physical_parameters(self.test_seq)
        self.assertIn("stretch_stiffness", params)
        self.assertIn("bend_stiffness", params)

    # 11. Dynamic Virtual Try-On 2.0
    def test_22_motion_restriction_analysis(self):
        analyzer = MotionRestrictionAnalyzer()
        score, joints = analyzer.analyze_restrictions(self.test_seq, [[[0.0, 1.0, 0.0]]])
        self.assertGreaterEqual(score, 0.0)

    def test_23_dynamic_tryon_report(self):
        engine = DynamicVirtualTryOnEngine2()
        report = engine.evaluate_dynamic_tryon(self.test_seq, [])
        self.assertEqual(report.garment_name, "T-Shirt")
        self.assertGreater(report.fit_score.overall_fit_score, 0.0)

    # 12. Evidence Graph & Propagation
    def test_24_temporal_evidence_graph(self):
        graph = TemporalEvidenceGraph()
        graph.add_node(EvidenceNode("n1", "frame", "seq1", 0.95, 0.05, 0.0))
        graph.add_node(EvidenceNode("n2", "cad_parameter", "n1", 0.90, 0.08, 0.0, data={"name": "chest_width"}))
        unc = graph.propagate_uncertainty(["n1", "n2"])
        self.assertGreater(unc, 0.0)

    # 13. AI Design Agent Integration
    def test_25_agent_analyze_and_reconstruct(self):
        iface = TemporalAgentInterface()
        res_vid = iface.analyze_video("test.mp4")
        self.assertEqual(res_vid["status"], "SUCCESS")
        res_rec = iface.reconstruct_dynamic_garment(res_vid["sequence_id"])
        self.assertEqual(res_rec["status"], "SUCCESS")

    def test_26_agent_human_approval_gate(self):
        iface = TemporalAgentInterface()
        res = iface.accept_dynamic_candidate("cand_123", human_approved=True)
        self.assertEqual(res["approval_status"], "APPROVED")
        self.assertEqual(res["state"], "applied")

    # 14. Governance & Sandboxing
    def test_27_dataset_governance_registration(self):
        queue = TemporalGovernanceQueue()
        rec = DatasetGovernanceRecord("ds1", "s1", consent_status=True)
        queue.register_dataset(rec)
        self.assertIn("s1", queue.dataset_records)

    def test_28_security_metadata_sandboxing(self):
        dirty = {"tag": "shirt; exec('rm -rf')"}
        safe = SecuritySandbox.sanitize_metadata(dirty)
        self.assertNotIn("exec", safe["tag"])

    # 15. Background Jobs
    def test_29_temporal_job_lifecycle(self):
        job = VideoProcessingJob(total_frames=5)
        job.start()
        for _ in range(5):
            job.step()
        self.assertEqual(job.status, "COMPLETED")

    def test_30_temporal_fashion_embedding(self):
        emb_gen = TemporalFashionEmbedding()
        vec = emb_gen.generate_motion_embedding([0.4, 0.5], [0.1, 0.2])
        self.assertEqual(len(vec), 128)


if __name__ == "__main__":
    unittest.main()
