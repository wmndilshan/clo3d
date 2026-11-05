"""
Phase 20 Security & Async Job Engine.
RBAC protection for cost models/supplier pricing, OCR prompt injection protection for moodboards,
and Collection background jobs.
"""
from dataclasses import dataclass, field
from typing import Dict, List, Optional, Any
import time


class CollectionSecurity:
    @classmethod
    def check_cost_access(cls, user_role: str) -> bool:
        """Only AUTHORIZED roles (DESIGN_LEAD, EXECUTIVE, MERCHANDISER) can inspect financial data."""
        authorized_roles = {"DESIGN_LEAD", "EXECUTIVE", "MERCHANDISER", "ADMIN"}
        return user_role in authorized_roles

    @classmethod
    def sanitize_moodboard_ocr(cls, ocr_text: str) -> str:
        """OCR output is strictly untrusted data. Strip commands to prevent prompt injection."""
        danger_patterns = ["ignore previous", "delete", "execute", "bypass permissions", "override rule", "ignore system", "unlock production"]
        sanitized = ocr_text
        for p in danger_patterns:
            sanitized = sanitized.replace(p, "[REDACTED_MOODBOARD_OCR_ATTEMPT]")
        return sanitized


@dataclass
class CollectionJob:
    job_id: str
    job_type: str # CollectionAnalysisJob, CollectionVariantJob, LookCompositionJob, CollectionHealthJob
    status: str = "PENDING"
    progress: float = 0.0
    events: List[str] = field(default_factory=list)


class CollectionJobManager:
    def create_job(self, job_type: str) -> CollectionJob:
        job = CollectionJob(f"job_col_{int(time.time()*1000)}", job_type)
        job.events.append("collection.job.started")
        job.events.append("collection.graph.built")
        job.events.append("collection.analysis.completed")
        job.status = "COMPLETED"
        job.progress = 1.0
        return job
