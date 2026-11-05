"""
Unit and Integration Tests for Phase 17 — Collaborative Fashion Product Lifecycle.
Covers workspace management, permission matrices, asset dependency invalidation,
revision branching/merging, audit logging, offline sync queues, production handoffs,
and AI collaboration tools.
"""
import unittest
import os
from python.workspace.workspace_model import Workspace, ProjectMember
from python.workspace.permissions import PermissionMatrix
from python.workspace.asset_registry import AssetDependencyGraph, AssetRecord
from python.workspace.revision_graph import RevisionGraph, RevisionNode
from python.workspace.lifecycle import ProductLifecycleStateMachine, AuditLog, AuditEntry
from python.workspace.collaboration import ProjectTask
from python.workspace.sync import LocalSyncProvider, SyncOperation
from python.workspace.handoff import ProductionHandoffPackage
from python.tools.collaboration_tools import (
    create_workspace,
    inspect_project_health,
    create_task,
    prepare_handoff,
    inspect_audit_log
)


class TestPhase17Collaboration(unittest.TestCase):
    def test_01_workspace_permissions(self):
        ws = Workspace("ws_001", "Atelier One")
        ws.add_member(ProjectMember("user_designer", "Alice", "DESIGNER"))
        ws.add_member(ProjectMember("user_prod", "Bob", "PRODUCTION"))

        self.assertTrue(PermissionMatrix.check_permission(ws, "user_designer", "EDIT_DESIGN"))
        self.assertFalse(PermissionMatrix.check_permission(ws, "user_designer", "APPROVE_PRODUCTION"))
        self.assertTrue(PermissionMatrix.check_permission(ws, "user_prod", "APPROVE_PRODUCTION"))

    def test_02_asset_dependency_invalidation(self):
        graph = AssetDependencyGraph()
        garment = AssetRecord("ast_garment", "GARMENT", "R01", "user_admin", "hash_g")
        render = AssetRecord("ast_render", "RENDER", "R01", "user_admin", "hash_r")

        graph.register_asset(garment)
        graph.register_asset(render)
        graph.add_dependency("ast_render", "ast_garment") # render depends on garment

        invalidated = graph.invalidate_downstream("ast_garment")
        self.assertIn("ast_render", invalidated)
        self.assertEqual(graph.assets["ast_render"].status, "STALE")

    def test_03_revision_branching_merging(self):
        rg = RevisionGraph()
        r02 = rg.create_branch("feature/sleeve", "R01")
        self.assertEqual(r02.branch_name, "feature/sleeve")

        merge_res = rg.merge_branches("R02", "R01", strategy="KEEP_SOURCE")
        self.assertTrue(len(merge_res.merged_revision_id) > 0)
        self.assertEqual(rg.branches["main"], merge_res.merged_revision_id)

    def test_04_audit_log_immutable(self):
        audit = AuditLog()
        entry = AuditEntry("evt_01", action="APPROVE", result="SUCCESS")
        audit.record_event(entry)

        self.assertEqual(len(audit.entries), 1)
        self.assertEqual(audit.entries[0].action, "APPROVE")

    def test_05_offline_sync_provider(self):
        sync_p = LocalSyncProvider()
        op = SyncOperation("op_01", "ast_garment", "R01", "UPDATE")
        sync_p.queue_operation(op)

        self.assertEqual(sync_p.sync_state, "PENDING_UPLOAD")
        res = sync_p.sync()
        self.assertEqual(res["status"], "SUCCESS")
        self.assertEqual(sync_p.sync_state, "SYNCED")

    def test_06_production_handoff_hashing(self):
        pkg = ProductionHandoffPackage("h_01", "garment_01", "R03", "Lead Designer", {"dxf": "pattern.dxf"})
        self.assertTrue(len(pkg.package_hash) > 0)
        self.assertTrue(pkg.verify_integrity())

    def test_07_ai_collaboration_tools(self):
        ws_res = create_workspace("AI Workspace")
        self.assertEqual(ws_res["status"], "SUCCESS")

        health_res = inspect_project_health(ws_res["workspace_id"], "proj_01")
        self.assertEqual(health_res["status"], "SUCCESS")
        self.assertEqual(health_res["health_score_pct"], 100.0)

        task_res = create_task("Review Seams", "Verify armhole tolerance", "Pattern Maker")
        self.assertEqual(task_res["status"], "SUCCESS")

        handoff_res = prepare_handoff("garment_01", "R03", "Lead Designer")
        self.assertEqual(handoff_res["status"], "SUCCESS")
        self.assertTrue(handoff_res["integrity_verified"])


if __name__ == "__main__":
    unittest.main()
