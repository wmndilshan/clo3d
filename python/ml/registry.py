"""
Model Registry — Phase 8

Central registry for registering, inspecting, and retrieving learned garment model checkpoints.
Enforces security by avoiding arbitrary unverified file paths.
"""
from typing import Dict, List, Optional
from python.schemas.learned_garment_schemas import ModelMetadata
from python.ml.interface import ILearnedGarmentModel, FallbackModelProvider


class ModelRegistry:
    """
    Registry controlling available learned garment models and their deployment status.
    """

    def __init__(self):
        self._models: Dict[str, ILearnedGarmentModel] = {}
        self._metadata: Dict[str, ModelMetadata] = {}
        self._default_model_version: Optional[str] = None
        self._fallback_provider = FallbackModelProvider()

        # Register default baseline fallback model
        fallback_meta = ModelMetadata(
            model_name="DeterministicHeuristicFallback",
            model_version="v7.0-fallback",
            dataset_version="none",
            status="PRODUCTION",
            supported_garments=["T_SHIRT", "SHIRT", "PANTS", "SKIRT", "DRESS", "HOODIE"],
            metrics={"type_accuracy": 0.80, "param_mae": 0.045},
            timestamp="2026-08-21T00:00:00Z",
        )
        self.register_model("v7.0-fallback", self._fallback_provider, fallback_meta, set_as_default=True)

    def register_model(
        self,
        version: str,
        model: ILearnedGarmentModel,
        metadata: ModelMetadata,
        set_as_default: bool = False
    ) -> None:
        """Register a model instance with metadata."""
        self._models[version] = model
        self._metadata[version] = metadata
        if set_as_default or self._default_model_version is None:
            self._default_model_version = version

    def get_model(self, version: Optional[str] = None) -> ILearnedGarmentModel:
        """Get model by version, falling back to default or heuristic fallback on error."""
        v = version or self._default_model_version
        if v and v in self._models:
            return self._models[v]
        return self._fallback_provider

    def get_metadata(self, version: Optional[str] = None) -> Optional[ModelMetadata]:
        """Get metadata for model version."""
        v = version or self._default_model_version
        return self._metadata.get(v)

    def list_models(self) -> List[ModelMetadata]:
        """List metadata for all registered models."""
        return list(self._metadata.values())

    def set_default(self, version: str) -> bool:
        """Set active default production model version."""
        if version in self._models:
            self._default_model_version = version
            return True
        return False


# Global model registry instance
global_model_registry = ModelRegistry()
