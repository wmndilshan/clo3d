# Garment Assembly Design

## Status

Design only. The current pattern generators and `GarmentMeshBuilder` remain
unchanged; a complete seam-to-sewing builder is not yet implemented.

## Proposed domain objects

```mermaid
classDiagram
    Garment o-- Panel
    Garment o-- SewingRelationship
    Panel o-- PanelBoundary
    Panel --> FabricMaterial
    Garment --> SimulationMesh
    SewingRelationship --> PanelBoundary

    class PanelBoundary {
      boundary_id
      ordered_vertices
      semantic_edge
      local_transform
    }
    class SewingRelationship {
      seam_a
      seam_b
      orientation
      rest_length
      allowance
    }
    class SimulationMesh {
      vertices
      triangles
      uv
      seam_constraints
    }
```

## Assembly pipeline

1. Validate each panel boundary and local coordinate system.
2. Preserve panel identity and boundary-edge identity through triangulation.
3. Map paired boundary edges into a sewing relationship with orientation and
   rest-length metadata.
4. Assemble a simulation mesh while retaining panel/vertex provenance.
5. Generate distance, bending, and sewing constraints in a dedicated builder.
6. Assign material and UV domains without making rendering data authoritative
   for simulation topology.

## Required tests before implementation

- two-panel straight seam with matching vertex counts;
- reversed seam orientation;
- unequal boundary discretization with an explicit resampling policy;
- seam length mismatch rejection;
- multiple seams sharing a panel;
- provenance from final triangle/particle back to panel and boundary edge;
- serialization round-trip of panel/seam identity.

The implementation should be introduced behind a builder API and must not
modify XPBD equations or silently sew arbitrary nearest vertices.
