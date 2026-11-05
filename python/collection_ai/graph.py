"""
Phase 20 Collection Knowledge Graph.
Nodes: Collection, Garment, Look, Colorway, Material, Silhouette, Component, Pattern, Avatar, Season, DesignTheme.
Relationships: COLLECTION_HAS_GARMENT, COLLECTION_HAS_LOOK, GARMENT_HAS_COLORWAY, GARMENT_USES_MATERIAL,
GARMENT_HAS_SILHOUETTE, LOOK_CONTAINS_GARMENT, GARMENT_SHARES_COMPONENT, GARMENT_DERIVED_FROM, GARMENT_COMPLEMENTS.
"""
from dataclasses import dataclass, field
from typing import Dict, List, Set, Optional, Any


@dataclass
class GraphNode:
    node_id: str
    node_type: str # Collection, Garment, Look, Colorway, Material, Silhouette, Component, Pattern, Avatar, Season, DesignTheme
    attributes: Dict[str, Any] = field(default_factory=dict)


@dataclass
class GraphEdge:
    source_id: str
    target_id: str
    relationship_type: str # COLLECTION_HAS_GARMENT, GARMENT_USES_MATERIAL, etc.
    attributes: Dict[str, Any] = field(default_factory=dict)


class CollectionKnowledgeGraph:
    NODE_TYPES = {
        "Collection", "Garment", "Look", "Colorway", "Material",
        "Silhouette", "Component", "Pattern", "Avatar", "Season", "DesignTheme"
    }

    RELATIONSHIP_TYPES = {
        "COLLECTION_HAS_GARMENT", "COLLECTION_HAS_LOOK", "GARMENT_HAS_COLORWAY",
        "GARMENT_USES_MATERIAL", "GARMENT_HAS_SILHOUETTE", "LOOK_CONTAINS_GARMENT",
        "GARMENT_SHARES_COMPONENT", "GARMENT_DERIVED_FROM", "GARMENT_COMPLEMENTS"
    }

    def __init__(self):
        self.nodes: Dict[str, GraphNode] = {}
        self.edges: List[GraphEdge] = []
        self._adjacency: Dict[str, List[GraphEdge]] = {}

    def add_node(self, node_id: str, node_type: str, attributes: Optional[Dict[str, Any]] = None) -> bool:
        if node_type not in self.NODE_TYPES:
            raise ValueError(f"Invalid node type: {node_type}")
        node = GraphNode(node_id, node_type, attributes or {})
        self.nodes[node_id] = node
        if node_id not in self._adjacency:
            self._adjacency[node_id] = []
        return True

    def add_edge(self, source_id: str, target_id: str, relationship_type: str, attributes: Optional[Dict[str, Any]] = None) -> bool:
        if relationship_type not in self.RELATIONSHIP_TYPES:
            raise ValueError(f"Invalid relationship type: {relationship_type}")
        if source_id not in self.nodes or target_id not in self.nodes:
            return False
        edge = GraphEdge(source_id, target_id, relationship_type, attributes or {})
        self.edges.append(edge)
        self._adjacency[source_id].append(edge)
        return True

    def get_related_nodes(self, node_id: str, relationship_type: Optional[str] = None) -> List[GraphNode]:
        if node_id not in self._adjacency:
            return []
        res = []
        for edge in self._adjacency[node_id]:
            if relationship_type is None or edge.relationship_type == relationship_type:
                if edge.target_id in self.nodes:
                    res.append(self.nodes[edge.target_id])
        return res

    def get_garments_for_collection(self, collection_id: str) -> List[GraphNode]:
        return self.get_related_nodes(collection_id, "COLLECTION_HAS_GARMENT")

    def get_shared_materials(self, collection_id: str) -> Dict[str, List[str]]:
        """Maps material_id to list of garment_ids using it."""
        garments = self.get_garments_for_collection(collection_id)
        material_to_garments: Dict[str, List[str]] = {}
        for g in garments:
            materials = self.get_related_nodes(g.node_id, "GARMENT_USES_MATERIAL")
            for m in materials:
                if m.node_id not in material_to_garments:
                    material_to_garments[m.node_id] = []
                material_to_garments[m.node_id].append(g.node_id)
        return material_to_garments
