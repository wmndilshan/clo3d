"""
Unit and Integration Tests for Phase 16 — Professional Fashion Design Studio.
Covers design projects, colorways, materials, collections, looks, Tech Packs,
reviews, approval gates, completeness reports, backward compatibility, and AI design tools.
"""
import unittest
import os
import json
from python.design.project import DesignProject, GarmentVariant
from python.design.materials import MaterialLibrary, ColorDefinition, MaterialSwatch
from python.design.colorways import Colorway, ColorwayBatchRenderEngine
from python.design.details import GarmentGraphicLayer, EmbroideryDesign, TrimLibrary
from python.design.collection import Collection, Look, CollectionPalette
from python.design.review import DesignReview, ReviewComment
from python.design.tech_pack import TechPackGenerator, DesignCompletenessReport
from python.tools.design_tools import (
    create_design_project,
    create_colorway,
    create_collection,
    create_look,
    generate_tech_pack,
    inspect_design_completeness
)


class TestPhase16DesignStudio(unittest.TestCase):
    def test_01_design_project_lifecycle(self):
        proj = DesignProject(project_id="proj_001", name="Summer T-Shirt", brand="Clo3D Couture")
        self.assertEqual(proj.status, "CONCEPT")
        proj.advance_status("DEVELOPMENT")
        self.assertEqual(proj.status, "DEVELOPMENT")
        proj.advance_status("APPROVED")
        self.assertEqual(proj.status, "APPROVED")

    def test_02_color_conversion_rgb_lab(self):
        col = ColorDefinition(color_id="c_navy", name="Navy", hex_code="#000080", rgb=(0.0, 0.0, 0.5))
        self.assertTrue(col.lab[0] >= 0.0)
        self.assertTrue(len(col.lab) == 3)

    def test_03_material_library_swatches(self):
        mat_lib = MaterialLibrary()
        cotton = mat_lib.get_material("mat_cotton_white")
        self.assertIsNotNone(cotton)
        self.assertEqual(cotton.category, "COTTON")
        self.assertEqual(cotton.swatch.color.hex_code, "#FFFFFF")

    def test_04_colorway_batch_render(self):
        col_white = ColorDefinition("c_white", "White", "#FFFFFF", (1.0, 1.0, 1.0))
        col_black = ColorDefinition("c_black", "Black", "#000000", (0.0, 0.0, 0.0))

        cw1 = Colorway("cw_01", "White/Black", "garment_001")
        cw1.assign_region("BODY", "mat_cotton_white", col_white)
        cw1.assign_region("COLLAR", "mat_cotton_white", col_black)

        cw2 = Colorway("cw_02", "Black/White", "garment_001")
        cw2.assign_region("BODY", "mat_cotton_white", col_black)
        cw2.assign_region("COLLAR", "mat_cotton_white", col_white)

        render_res = ColorwayBatchRenderEngine.render_colorways("garment_001", [cw1, cw2])
        self.assertEqual(render_res["status"], "SUCCESS")
        self.assertEqual(render_res["total_colorways_rendered"], 2)

    def test_05_collection_look_palette(self):
        primary = ColorDefinition("c_white", "White", "#FFFFFF")
        palette = CollectionPalette("Summer Palette", primary_colors=[primary])

        look = Look("look_01", "Look 01", "Summer 2027", layer_collision_priority=["shirt_01", "pants_01"])
        col = Collection("col_01", "Summer 2027", looks=[look], palette=palette)

        self.assertEqual(len(col.looks), 1)
        self.assertTrue(col.palette.validate_color_in_palette(primary))

    def test_06_design_review_annotations(self):
        review = DesignReview("rev_01", "proj_001")
        comment = ReviewComment("c_01", "Lead Designer", "Check armhole seam clearance", coord_2d=(0.4, 0.6))
        review.add_comment(comment)
        review.update_status("CHANGES_REQUESTED", "Lead Designer")

        self.assertEqual(len(review.comments), 1)
        self.assertEqual(review.status, "CHANGES_REQUESTED")

    def test_07_tech_pack_generation(self):
        proj = DesignProject("proj_001", "Active T-Shirt", garment_ids=["garment_001"], material_ids=["mat_cotton_white"], colorway_ids=["cw_01"])
        proj.status = "APPROVED"

        res = TechPackGenerator.generate_tech_pack(proj, style_number="LP-TS-001", output_dir="test_tech_packs")
        self.assertEqual(res["status"], "SUCCESS")
        self.assertTrue(os.path.exists(res["tech_pack_json"]))
        self.assertEqual(res["completeness_score_pct"], 100.0)

    def test_08_ai_design_tools(self):
        proj_res = create_design_project("AI Shirt", brand="Clo3D")
        self.assertEqual(proj_res["status"], "SUCCESS")

        cw_res = create_colorway(proj_res["project_id"], "Navy Classic", "#000080")
        self.assertEqual(cw_res["status"], "SUCCESS")

        col_res = create_collection("Resort 2027")
        self.assertEqual(col_res["status"], "SUCCESS")

        look_res = create_look(col_res["collection_id"], "Resort Look 01", ["shirt_01", "shorts_01"])
        self.assertEqual(look_res["status"], "SUCCESS")

        tp_res = generate_tech_pack(proj_res["project_id"], style_number="LP-SH-002")
        self.assertEqual(tp_res["status"], "SUCCESS")


if __name__ == "__main__":
    unittest.main()
