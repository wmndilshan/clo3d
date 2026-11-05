"""
Phase 20 Design Variant Generator, Novelty Analyzer & Design Exploration Session.
Generates controlled garment variants on experiment feature branches, avoiding direct mutation
of approved collection garments.
"""
from dataclasses import dataclass, field
from typing import Dict, List, Optional, Any


@dataclass
class VariantCandidate:
    variant_id: str
    base_garment_id: str
    branch_name: str # experiment/variant_001
    modifications: Dict[str, Any]
    novelty_score: float # 0.0 to 1.0
    consistency_score: float # 0.0 to 1.0
    manufacturability_score: float # 0.0 to 1.0
    material_compatibility_score: float # 0.0 to 1.0

    @property
    def composite_score(self) -> float:
        return (0.25 * self.novelty_score +
                0.25 * self.consistency_score +
                0.25 * self.manufacturability_score +
                0.25 * self.material_compatibility_score)


class NoveltyAnalyzer:
    def analyze_novelty(self, candidate_modifications: Dict[str, Any], existing_garments: List[Dict[str, Any]]) -> float:
        # Measure structural delta against existing garments
        diff_count = len(candidate_modifications)
        novelty = min(1.0, diff_count * 0.25)
        return round(novelty, 2)


class CollectionVariantGenerator:
    def generate_variants(
        self,
        base_garment_id: str,
        collection_id: str,
        dimensions: List[str],
        count: int = 3
    ) -> List[VariantCandidate]:
        novelty_analyzer = NoveltyAnalyzer()
        variants = []

        for i in range(count):
            variant_id = f"{base_garment_id}_var_{i+1}"
            branch_name = f"experiment/{variant_id}"
            mods = {
                "sleeve_length_delta_cm": round((i+1) * 2.0, 1),
                "collar_type": "rib_collar" if i % 2 == 0 else "stand_collar",
                "fit_adjustment": "oversized" if i == 2 else "regular"
            }

            nov = novelty_analyzer.analyze_novelty(mods, [])
            cand = VariantCandidate(
                variant_id=variant_id,
                base_garment_id=base_garment_id,
                branch_name=branch_name,
                modifications=mods,
                novelty_score=nov,
                consistency_score=0.85,
                manufacturability_score=0.95,
                material_compatibility_score=0.90
            )
            variants.append(cand)

        return variants


class DesignExplorationSession:
    def __init__(self, session_id: str, collection_id: str):
        self.session_id = session_id
        self.collection_id = collection_id
        self.reference_images: List[str] = []
        self.sketches: List[str] = []
        self.notes: List[str] = []
        self.generated_variants: List[VariantCandidate] = []

    def add_reference(self, image_path: str):
        self.reference_images.append(image_path)

    def add_sketch(self, sketch_path: str):
        self.sketches.append(sketch_path)

    def add_note(self, text: str):
        self.notes.append(text)
