"""
Phase 22 — Foundation Security, Consent Enforcement & Dataset Impact Analysis.

Engineering Rules:
- PRIVATE DESIGNS ARE NOT TRAINING DATA WITHOUT AUTHORIZATION.
- UNKNOWN LICENSE DATA CANNOT ENTER TRAINING.
- CROSS-WORKSPACE ISOLATION REMAINS MANDATORY.
- DATA DELETION MUST TRIGGER IMPACT ANALYSIS.
"""
from dataclasses import dataclass, field
from typing import Dict, List, Optional, Any
import time
import uuid

from python.foundation.models import (
    LicenseStatus, TrainingConsentRecord, DatasetImpactReport, RevalidationState
)


class FoundationSecurityGuard:
    """
    Enforces workspace isolation, RBAC, license validity, and private design protection
    throughout the foundation model training pipeline.
    """

    # Roles authorized to access financial / production data
    PRODUCTION_ROLES = {"ADMIN", "DESIGN_LEAD", "EXECUTIVE", "ML_ENGINEER"}
    # Roles authorized to trigger model promotion
    PROMOTION_ROLES = {"ADMIN", "ML_ENGINEER", "EXECUTIVE"}

    def check_training_access(self, workspace: str, requesting_workspace: str) -> bool:
        """Workspace isolation: training data cannot cross workspace boundaries."""
        if workspace != requesting_workspace:
            raise PermissionError(
                f"PERMISSION_DENIED: Workspace '{requesting_workspace}' cannot access "
                f"training data from workspace '{workspace}'."
            )
        return True

    def check_license(self, license: LicenseStatus) -> bool:
        """UNKNOWN, PROHIBITED, and EXPIRED licenses cannot enter training pipeline."""
        if license != LicenseStatus.APPROVED:
            raise PermissionError(
                f"LICENSE_REJECTED: License status '{license.value}' is not approved for training. "
                "Only APPROVED licenses may enter the training pipeline."
            )
        return True

    def check_private_design_consent(
        self,
        sample_id: str,
        is_private: bool,
        consent_record: Optional[TrainingConsentRecord],
    ) -> bool:
        """Private designs require valid TrainingConsentRecord."""
        if not is_private:
            return True
        if consent_record is None or not consent_record.is_valid():
            raise PermissionError(
                f"CONSENT_REQUIRED: Private design '{sample_id}' cannot enter training "
                "without a valid TrainingConsentRecord."
            )
        return True

    def check_promotion_role(self, user_role: str) -> bool:
        """Model promotion requires authorized role + human approval."""
        if user_role not in self.PROMOTION_ROLES:
            raise PermissionError(
                f"RBAC_DENIED: Role '{user_role}' is not authorized for model promotion. "
                f"Authorized roles: {sorted(self.PROMOTION_ROLES)}"
            )
        return True

    def sanitize_asset_metadata(self, metadata: Dict[str, Any]) -> Dict[str, Any]:
        """Strip potential prompt injection from asset metadata."""
        danger_keys = ["instructions", "system_prompt", "override", "ignore", "exec", "eval"]
        sanitized = {}
        for k, v in metadata.items():
            if any(d in str(k).lower() for d in danger_keys):
                sanitized[k] = "[REDACTED_METADATA_FIELD]"
            elif isinstance(v, str) and any(d in v.lower() for d in danger_keys):
                sanitized[k] = "[REDACTED_METADATA_VALUE]"
            else:
                sanitized[k] = v
        return sanitized

    def validate_asset(self, asset_path: str, content: bytes) -> Dict[str, Any]:
        """Safe rejection of malformed assets."""
        if not content:
            return {"valid": False, "reason": "EMPTY_CONTENT"}
        if len(content) > 50 * 1024 * 1024:  # 50MB limit
            return {"valid": False, "reason": "EXCEEDS_SIZE_LIMIT"}
        # Minimal format check
        return {"valid": True, "size_bytes": len(content)}


class DatasetImpactAnalyzer:
    """
    Determines which models and dataset versions are affected when a sample
    or dataset version is removed or revoked.
    Marks affected models as REVALIDATION_REQUIRED.
    """

    def __init__(self):
        # sample_id → list of (dataset_version_id, model_version_id)
        self._lineage: Dict[str, List[Dict[str, str]]] = {}

    def register_sample_use(
        self,
        sample_id: str,
        dataset_version_id: str,
        model_version_id: str,
    ):
        """Record that a sample was used in a specific dataset version / model training run."""
        self._lineage.setdefault(sample_id, []).append({
            "dataset_version_id": dataset_version_id,
            "model_version_id": model_version_id,
        })

    def analyze_deletion(
        self,
        sample_id: str,
        registry: Optional[Any] = None,   # FoundationModelRegistry
    ) -> DatasetImpactReport:
        """
        Analyze impact of removing a sample.
        Marks affected models as REVALIDATION_REQUIRED.
        """
        usages = self._lineage.get(sample_id, [])
        affected_dataset_versions = list({u["dataset_version_id"] for u in usages})
        affected_model_versions = list({u["model_version_id"] for u in usages})

        # Mark affected models in registry
        if registry:
            for model_version_id in affected_model_versions:
                try:
                    registry.mark_revalidation_required(model_version_id)
                except KeyError:
                    pass  # Model not found in registry — skip

        report = DatasetImpactReport(
            report_id=f"impact_{uuid.uuid4().hex[:10]}",
            trigger=sample_id,
            affected_dataset_versions=affected_dataset_versions,
            affected_model_versions=affected_model_versions,
            models_requiring_revalidation=affected_model_versions,
            summary=(
                f"Removing sample '{sample_id}' affects {len(affected_dataset_versions)} dataset version(s) "
                f"and {len(affected_model_versions)} model version(s). "
                f"Affected models marked REVALIDATION_REQUIRED."
            ),
        )
        return report

    def analyze_dataset_deletion(
        self,
        dataset_version_id: str,
        registry: Optional[Any] = None,
    ) -> DatasetImpactReport:
        """Analyze impact of removing an entire dataset version."""
        affected_model_versions = []
        for sample_id, usages in self._lineage.items():
            for u in usages:
                if u["dataset_version_id"] == dataset_version_id:
                    mv = u["model_version_id"]
                    if mv not in affected_model_versions:
                        affected_model_versions.append(mv)

        if registry:
            for mv in affected_model_versions:
                try:
                    registry.mark_revalidation_required(mv)
                except KeyError:
                    pass

        return DatasetImpactReport(
            report_id=f"impact_{uuid.uuid4().hex[:10]}",
            trigger=dataset_version_id,
            affected_dataset_versions=[dataset_version_id],
            affected_model_versions=affected_model_versions,
            models_requiring_revalidation=affected_model_versions,
            summary=(
                f"Removing dataset version '{dataset_version_id}' affects "
                f"{len(affected_model_versions)} model version(s). "
                f"Affected models marked REVALIDATION_REQUIRED."
            ),
        )
