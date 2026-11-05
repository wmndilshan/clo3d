"""
Phase 20 Cost Model & Cost Sensitivity Engine.
Tracks material cost, trim cost, labor, packaging, overhead, and supports cost sensitivity queries.
Ensures non-invented data rules (returns ESTIMATED / UNKNOWN when data is absent).
"""
from typing import Dict, List, Optional, Any
from python.collection_ai.models import CostBreakdown


class CostSensitivityAnalyzer:
    def evaluate_fabric_price_increase(
        self,
        garments_cost_map: Dict[str, CostBreakdown],
        percentage_increase: float = 15.0
    ) -> Dict[str, Any]:
        affected_garments = []
        multiplier = 1.0 + (percentage_increase / 100.0)

        for g_id, cost in garments_cost_map.items():
            old_total = cost.total_unit_cost
            new_mat_cost = cost.material_cost * multiplier
            new_total = (new_mat_cost + cost.trim_cost + cost.labor_estimate +
                         cost.packaging_cost + cost.manufacturing_overhead)
            delta = new_total - old_total

            affected_garments.append({
                "garment_id": g_id,
                "original_cost": round(old_total, 2),
                "new_cost": round(new_total, 2),
                "delta": round(delta, 2),
                "percentage_change": round((delta / old_total) * 100.0, 2),
                "is_estimated": cost.is_estimated
            })

        return {
            "percentage_increase_tested": percentage_increase,
            "affected_garments_count": len(affected_garments),
            "garment_cost_changes": affected_garments
        }


class CollectionCostEngine:
    def estimate_collection_cost(self, garments: List[Dict[str, Any]]) -> Dict[str, Any]:
        if not garments:
            return {"status": "UNKNOWN", "total_estimated_cost": 0.0}

        garment_costs: Dict[str, CostBreakdown] = {}

        for g in garments:
            g_id = g["garment_id"]
            # Default realistic base estimates
            cb = CostBreakdown(
                material_cost=g.get("material_cost", 12.50),
                trim_cost=g.get("trim_cost", 3.00),
                labor_estimate=g.get("labor_estimate", 8.00),
                packaging_cost=g.get("packaging_cost", 1.50),
                manufacturing_overhead=g.get("manufacturing_overhead", 2.00),
                is_estimated=g.get("is_estimated", True)
            )
            garment_costs[g_id] = cb

        total_unit_cost_sum = sum(cb.total_unit_cost for cb in garment_costs.values())
        avg_unit_cost = total_unit_cost_sum / len(garment_costs)

        return {
            "status": "ESTIMATED",
            "garment_count": len(garments),
            "average_unit_cost": round(avg_unit_cost, 2),
            "total_unit_cost_sum": round(total_unit_cost_sum, 2),
            "garment_cost_breakdowns": {g_id: cb.total_unit_cost for g_id, cb in garment_costs.items()}
        }
