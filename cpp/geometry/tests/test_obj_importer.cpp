// Tests for ObjImporter.h (Phase 7 milestone M0, design: audit/phase7_internal_blockers/mesh_body_collision_design.md, C1).
// Expected values are analytic (unit cube: 8 vertices, 12 triangles, volume 1; axis/scale transforms exact).
#include "../ObjImporter.h"
#include "core/TestCheck.h"
#include <cmath>
#include <cstdio>
#include <string>

using namespace clo3d;

static const char* kCubeQuads =   // unit cube [0,1]^3, outward winding, quads
    "# unit cube\nv 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\nv 0 0 1\nv 1 0 1\nv 1 1 1\nv 0 1 1\n"
    "f 1 4 3 2\nf 5 6 7 8\nf 1 2 6 5\nf 3 4 8 7\nf 1 5 8 4\nf 2 3 7 6\n";

static ObjImportOptions opts(double s = 1.0, UpAxis a = UpAxis::Y, double weld = 0.0) { ObjImportOptions o; o.unitScale = s; o.upAxis = a; o.weldTolerance = weld; return o; }
static bool rejects(const std::string& txt, const char* what, ObjImportOptions o = opts()) {
    ObjImportResult r = importObjFromString(txt, o);
    if (r.ok) { std::fprintf(stderr, "expected rejection (%s) but import succeeded\n", what); return false; }
    std::printf("  rejected as expected (%s): %s\n", what, r.error.c_str()); return true;
}

int main() {
    {   ObjImportResult r = importObjFromString(kCubeQuads, opts());
        CLO3D_CHECK(r.ok && r.report.vertices == 8 && r.report.triangles == 12 && r.polygonsTriangulated == 6);
        CLO3D_CHECK(r.report.closed() && r.report.consistentlyOriented() && r.report.components == 1 && r.report.degenerateTriangles == 0);
        CLO3D_CHECK(std::fabs(r.report.signedVolume - 1.0) < 1e-12 && "outward unit cube: signed volume +1");
        std::printf("[PASS] unit cube (quads): 8 V, 12 T, closed, consistent, volume %.12f\n", r.report.signedVolume); }

    {   // index forms v/vt, v//vn, v/vt/vn and negative (relative) indices must give the identical mesh
        std::string t = "v 0 0 0\nv 1 0 0\nv 0 1 0\nv 0 0 1\nvt 0 0\nvn 0 0 1\n"
                        "f 1/1 3/1 2/1\nf 1//1 2//1 4//1\nf -4/1/1 -1/1/1 -2/1/1\nf 2 3 4\n";
        ObjImportResult r = importObjFromString(t, opts());
        CLO3D_CHECK(r.ok && r.report.triangles == 4 && r.ignoredLines == 2);
        CLO3D_CHECK(r.mesh.indices[6] == 0 && r.mesh.indices[7] == 3 && r.mesh.indices[8] == 2 && "negative indices resolve relative to vertices read so far");
        CLO3D_CHECK(r.report.closed() && r.report.consistentlyOriented() && std::fabs(r.report.signedVolume - 1.0 / 6.0) < 1e-12);
        std::printf("[PASS] index forms + negative indices: tetrahedron volume %.12f\n", r.report.signedVolume); }

    {   ObjImportResult r = importObjFromString(kCubeQuads, opts(0.001));
        // GarmentMesh stores float positions: 0.001 -> 0.0010000000475f, so volume = (0.001f)^3 = 1.0000000712e-9 (relative 7e-8).
        CLO3D_CHECK(r.ok && std::fabs(r.report.signedVolume / 1e-9 - 1.0) < 1e-6 && r.report.bboxMax.x == 0.001f);
        std::printf("[PASS] unitScale 0.001: volume %.3e m^3, bbox max %.6f m\n", r.report.signedVolume, r.report.bboxMax.x); }

    {   ObjImportResult r = importObjFromString("v 0 0 1\nv 1 0 0\nv 0 1 0\nf 1 2 3\n", opts(1.0, UpAxis::Z));
        CLO3D_CHECK(r.ok && r.mesh.vertices[0] == Vec3(0, 1, 0) && r.mesh.vertices[2] == Vec3(0, 0, -1) && "Z-up (x,y,z) -> Y-up (x,z,-y)");
        ObjImportResult c = importObjFromString(kCubeQuads, opts(1.0, UpAxis::Z));
        CLO3D_CHECK(c.ok && std::fabs(c.report.signedVolume - 1.0) < 1e-12 && "the axis change is a proper rotation: volume and winding preserved");
        std::printf("[PASS] upAxis Z -> Y mapping and orientation preserved\n"); }

    {   ObjImportResult r = importObjFromString(std::string(kCubeQuads).replace(std::string(kCubeQuads).find("f 1 4 3 2"), 9, "f 1 2 3 4"), opts());
        CLO3D_CHECK(r.ok && r.report.inconsistentEdges == 4 && !r.report.consistentlyOriented() && "one reversed face: 4 inconsistent edges");
        std::string flipped = "v 0 0 0\nv 1 0 0\nv 0 1 0\nv 0 0 1\nf 1 2 3\nf 1 4 2\nf 1 3 4\nf 2 4 3\n";
        ObjImportResult f = importObjFromString(flipped, opts());
        CLO3D_CHECK(f.ok && f.report.consistentlyOriented() && f.report.signedVolume < 0 && "inward winding: consistent but negative volume");
        std::printf("[PASS] orientation: reversed face detected (%zu inconsistent edges); inward winding -> volume %.4f\n", r.report.inconsistentEdges, f.report.signedVolume); }

    {   // welding: per-face duplicated cube (24 vertices) is open until welded
        std::string t; const int F[6][4] = {{1,4,3,2},{5,6,7,8},{1,2,6,5},{3,4,8,7},{1,5,8,4},{2,3,7,6}};
        const float P[8][3] = {{0,0,0},{1,0,0},{1,1,0},{0,1,0},{0,0,1},{1,0,1},{1,1,1},{0,1,1}};
        for (int f = 0; f < 6; ++f) for (int k = 0; k < 4; ++k) { const float* p = P[F[f][k] - 1]; t += "v " + std::to_string(p[0]) + " " + std::to_string(p[1]) + " " + std::to_string(p[2]) + "\n"; }
        for (int f = 0; f < 6; ++f) t += "f " + std::to_string(4 * f + 1) + " " + std::to_string(4 * f + 2) + " " + std::to_string(4 * f + 3) + " " + std::to_string(4 * f + 4) + "\n";
        ObjImportResult open = importObjFromString(t, opts()), w = importObjFromString(t, opts(1.0, UpAxis::Y, 1e-6));
        CLO3D_CHECK(open.ok && !open.report.closed() && open.report.components == 6);
        CLO3D_CHECK(w.ok && w.weldedVertices == 16 && w.report.vertices == 8 && w.report.closed() && w.report.consistentlyOriented() && std::fabs(w.report.signedVolume - 1.0) < 1e-12);
        std::printf("[PASS] weld: 24 -> 8 vertices, open (6 components) -> closed\n"); }

    {   ObjImportResult r = importObjFromString("v 0 0 0\r\nv 1 0 0\r\nv 0 1 0\r\nv 2 0.5 0\r\nv 1.2 1.6 0\r\nf 1 2 4 5 3\r\n", opts());
        CLO3D_CHECK(r.ok && r.report.triangles == 3 && "convex pentagon (CRLF) -> 3 fan triangles");
        std::printf("[PASS] convex pentagon with CRLF line endings -> 3 triangles\n"); }

    {   // Non-convex but star-shaped from vertex 1: the fan IS a valid triangulation; total area must equal the shoelace area 3.
        ObjImportResult r = importObjFromString("v 0 0 0\nv 2 0 0\nv 1 0.2 0\nv 2 2 0\nv 0 2 0\nf 1 2 3 4 5\n", opts());
        CLO3D_CHECK(r.ok && r.report.triangles == 3);
        double area = 0;
        for (size_t t = 0; t < 9; t += 3) { glm::dvec3 a(r.mesh.vertices[r.mesh.indices[t]]), b(r.mesh.vertices[r.mesh.indices[t + 1]]), c(r.mesh.vertices[r.mesh.indices[t + 2]]);
            area += 0.5 * glm::length(glm::cross(b - a, c - a)); }
        CLO3D_CHECK(std::fabs(area - 3.0) < 1e-6 && "fan triangles tile the polygon exactly");
        std::printf("[PASS] non-convex polygon star-shaped from vertex 1 -> 3 triangles, area %.6f (shoelace 3)\n", area); }

    std::printf("[RUN ] rejection cases\n");
    CLO3D_CHECK(rejects(kCubeQuads, "unitScale not given", opts(0.0)));
    CLO3D_CHECK(rejects(kCubeQuads, "upAxis not given", opts(1.0, UpAxis::Unspecified)));
    CLO3D_CHECK(rejects("v 0 0 0\nv 1 0 0\nv 0 1 0\nf 0 1 2\n", "index 0"));
    CLO3D_CHECK(rejects("v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 4\n", "index out of range"));
    CLO3D_CHECK(rejects("v 0 0 0\nv 1 0 0\nv 0 1 0\nf -4 1 2\n", "negative index out of range"));
    CLO3D_CHECK(rejects("v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\nf 3 4 1\nv 1 1 0\n", "forward reference (index defined later)"));
    CLO3D_CHECK(rejects("v 0 0 nan\nv 1 0 0\nv 0 1 0\nf 1 2 3\n", "nan coordinate"));
    CLO3D_CHECK(rejects("v 0 0 1e999\nv 1 0 0\nv 0 1 0\nf 1 2 3\n", "overflowing coordinate"));
    CLO3D_CHECK(rejects("v 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n", "vertex with 2 coordinates"));
    CLO3D_CHECK(rejects("v 0 0 0\nv 1 0 0\nf 1 2\n", "face with 2 vertices"));
    // Non-convex polygon whose fan from vertex 1 is NOT a valid triangulation (notch at (2,1) hidden from vertex 1).
    CLO3D_CHECK(rejects("v 0 0 0\nv 4 0 0\nv 4 4 0\nv 2 1 0\nv 0 4 0\nf 1 2 3 4 5\n", "fan from first vertex invalid (non-convex)"));
    CLO3D_CHECK(rejects("v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\nfoo 1\n", "unsupported keyword"));
    CLO3D_CHECK(rejects("v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 x\n", "non-integer index"));
    CLO3D_CHECK(rejects("", "empty file"));
    CLO3D_CHECK(rejects("v 0 0 0\nv 0 0 0\nv 0 0 0\nf 1 2 3\n", "all triangles collapse under welding", opts(1.0, UpAxis::Y, 1e-6)));
    std::printf("[PASS] all rejection cases\nALL OBJ IMPORTER TESTS PASSED\n");
    return 0;
}
