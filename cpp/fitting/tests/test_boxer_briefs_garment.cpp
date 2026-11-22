// Boxer briefs, trouser-style construction with a crotch gusset (BOXER_BRIEFS_IMPLEMENTATION_AND_VALIDATION.md): pattern
// geometry (eight panels, counter-clockwise, simple outlines, seam-length compatibility), sewn topology (23 seams, 1:1 sewing,
// triangle quality, exactly three open boundary loops after sewing: the waist and the two hem-band edges), determinism and a
// fingerprint, parameter variations, invalid input, and the fit on the SMPL body in the trouser fitting pose (seams closed, no
// penetration, waistband and gusset on the body, legs on the thighs, no flap at the hem, the general 10% fit stretch gate).
// The superseded straight leg-tube construction is kept as diagnostic_boxer_briefs_tube (comparison baseline).
//
// usage: test_boxer_briefs_garment [key=value ...]  (style overrides for diagnostics; the registered test uses none)
#include "MotionClothHarness.h"
#include "fitting/BoxerBriefsGarments.h"
#include <map>
#include <numeric>
#include <set>

#ifndef CLO3D_ASSET_DIR
#error "CLO3D_ASSET_DIR must be defined by CMake"
#endif

using namespace clo3d;
using namespace clo3d::test;

static float polyLength(const SewnGarment& s, const std::vector<uint32_t>& v) {
    float len = 0.0f;
    for (size_t k = 1; k < v.size(); ++k) len += glm::length(s.flatMesh.vertices[v[k]] - s.flatMesh.vertices[v[k - 1]]);
    return len;
}

static float signedArea(const Panel& p) {
    float a = 0.0f;
    const auto& pts = p.boundary.points;
    for (size_t i = 0; i < pts.size(); ++i) a += pts[i].x * pts[(i + 1) % pts.size()].y - pts[(i + 1) % pts.size()].x * pts[i].y;
    return 0.5f * a;
}

static int selfIntersections(const Panel& p) {
    const auto& q = p.boundary.points;
    const size_t n = q.size();
    auto orient = [](Vec2 a, Vec2 b, Vec2 c) { return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x); };
    int count = 0;
    for (size_t i = 0; i < n; ++i)
        for (size_t j = i + 2; j < n; ++j) {
            if (i == 0 && j == n - 1) continue;
            const Vec2 a = q[i], b = q[(i + 1) % n], c = q[j], d = q[(j + 1) % n];
            const float o1 = orient(a, b, c), o2 = orient(a, b, d), o3 = orient(c, d, a), o4 = orient(c, d, b);
            if (((o1 > 1e-10f && o2 < -1e-10f) || (o1 < -1e-10f && o2 > 1e-10f)) && ((o3 > 1e-10f && o4 < -1e-10f) || (o3 < -1e-10f && o4 > 1e-10f))) ++count;
        }
    return count;
}

static uint64_t fingerprint(const SewnGarment& s) {
    uint64_t h = 1469598103934665603ull;
    auto mix = [&](const void* p, size_t n) { const auto* c = static_cast<const unsigned char*>(p); for (size_t i = 0; i < n; ++i) { h ^= c[i]; h *= 1099511628211ull; } };
    for (const auto* m : {&s.flatMesh, &s.placedMesh}) { mix(m->vertices.data(), m->vertices.size() * sizeof(Vec3)); mix(m->indices.data(), m->indices.size() * sizeof(uint32_t)); }
    mix(s.placedMesh.normals.data(), s.placedMesh.normals.size() * sizeof(Vec3));
    for (const auto& sp : s.sewing) { mix(&sp.a, sizeof(sp.a)); mix(&sp.b, sizeof(sp.b)); mix(&sp.seam, sizeof(sp.seam)); }
    return h;
}

// Diagnostic (symMesh=1, not used by the registered test): the same garment with the right leg panels and the right hem band
// meshed as exact mirror copies of the left ones. SewnGarmentBuilder anchors each panel's interior lattice at its pattern
// box corner, so a mirrored panel normally gets a different interior mesh (measured: 60 of 200 front and 68 of 242 back
// vertices have a mirror partner). Front right <- front left, back right <- back left (pattern x -> -x, placement x -> -x),
// hem band right <- hem band left (same pattern coordinates, placement x -> -x); windings reversed so faces still point
// outward; the gusset and waistband are kept. Seams are paired as SewnGarmentBuilder pairs them.
static SewnGarment mirrorMeshedRight(const SewnGarment& s, const Garment& pattern) {
    const size_t src[8] = {0, 0, 2, 2, 4, 5, 6, 6};
    SewnGarment o;
    o.name = s.name;
    std::vector<std::vector<uint32_t>> pv(8);
    for (uint32_t i = 0; i < s.vertexPanel.size(); ++i) pv[s.vertexPanel[i]].push_back(i);
    std::vector<std::vector<std::array<uint32_t, 3>>> pt(8);
    const auto& I = s.placedMesh.indices;
    for (size_t t = 0; t + 2 < I.size(); t += 3) pt[s.vertexPanel[I[t]]].push_back({I[t], I[t + 1], I[t + 2]});
    for (size_t p = 0; p < 8; ++p) {
        const size_t q = src[p];
        const bool copy = q != p, flatMirror = copy && p != 7;
        std::map<uint32_t, uint32_t> remap;
        for (uint32_t i : pv[q]) {
            remap[i] = static_cast<uint32_t>(o.flatMesh.vertices.size());
            Vec3 f = s.flatMesh.vertices[i], x = s.placedMesh.vertices[i], n = s.placedMesh.normals[i];
            if (flatMirror) f.x = -f.x;
            if (copy) { x.x = -x.x; n.x = -n.x; }
            o.flatMesh.vertices.push_back(f);
            o.flatMesh.uvs.push_back(Vec2(f.x, f.y));
            o.placedMesh.vertices.push_back(x);
            o.placedMesh.normals.push_back(n);
            o.placedMesh.uvs.push_back(Vec2(f.x, f.y));
            o.vertexPanel.push_back(static_cast<uint32_t>(p));
        }
        for (const auto& t : pt[q]) {
            std::array<uint32_t, 3> u{remap[t[0]], remap[t[1]], remap[t[2]]};
            if (copy) std::swap(u[1], u[2]);
            for (uint32_t v : u) { o.flatMesh.indices.push_back(v); o.placedMesh.indices.push_back(v); }
        }
        for (const auto& [key, verts] : s.edgeVertices) {
            if (key.first != q) continue;
            auto& d = o.edgeVertices[{p, key.second}];
            for (uint32_t v : verts) d.push_back(remap[v]);
            o.edgeNames[{p, key.second}] = s.edgeNames.at({p, key.second});
        }
    }
    auto panelIndex = [&](PanelId id) { for (size_t i = 0; i < pattern.panels.size(); ++i) if (pattern.panels[i].id == id) return i; return size_t(99); };
    std::set<std::pair<uint32_t, uint32_t>> seen;
    uint32_t seamIndex = 0;
    for (const Seam& seam : pattern.seams) {
        const auto& A = o.edgeVertices.at({panelIndex(seam.panelA), seam.edgeA.value});
        const auto& B = o.edgeVertices.at({panelIndex(seam.panelB), seam.edgeB.value});
        if (A.size() != B.size()) { o.warnings.push_back("mirror-meshed seam could not be paired"); continue; }
        float forward = 0.0f, reverse = 0.0f;
        for (size_t k = 0; k < A.size(); ++k) {
            forward += glm::length(o.placedMesh.vertices[A[k]] - o.placedMesh.vertices[B[k]]);
            reverse += glm::length(o.placedMesh.vertices[A[k]] - o.placedMesh.vertices[B[B.size() - 1 - k]]);
        }
        for (size_t k = 0; k < A.size(); ++k) {
            const uint32_t a = A[k], b = forward <= reverse ? B[k] : B[B.size() - 1 - k];
            if (a == b || !seen.insert({std::min(a, b), std::max(a, b)}).second) continue;
            o.sewing.push_back({a, b, seamIndex});
        }
        ++seamIndex;
        ++o.seamsBuilt;
    }
    o.flatMesh.computeNormals();
    return o;
}

// Diagnostic (reverseOrder=1): the same garment with its vertices numbered in reverse (i -> N-1-i) and its triangle list
// reversed, so the solver's constraint and particle order is reversed while the geometry is identical.
static void reverseVertexOrder(SewnGarment& s) {
    const uint32_t n = static_cast<uint32_t>(s.flatMesh.vertices.size());
    auto r = [n](uint32_t i) { return n - 1 - i; };
    for (GarmentMesh* m : {&s.flatMesh, &s.placedMesh}) {
        std::reverse(m->vertices.begin(), m->vertices.end());
        std::reverse(m->normals.begin(), m->normals.end());
        std::reverse(m->uvs.begin(), m->uvs.end());
        std::vector<uint32_t> idx;
        for (size_t t = m->indices.size(); t >= 3; t -= 3) for (int k = 0; k < 3; ++k) idx.push_back(r(m->indices[t - 3 + k]));
        m->indices = idx;
    }
    std::reverse(s.vertexPanel.begin(), s.vertexPanel.end());
    for (auto& [key, v] : s.edgeVertices) for (auto& i : v) i = r(i);
    std::reverse(s.sewing.begin(), s.sewing.end());
    for (auto& p : s.sewing) { p.a = r(p.a); p.b = r(p.b); }
}

static void checkConstruction(const char* tag, const BoxerBriefsBlock& bb, const AvatarGarment& g) {
    // 23 seams with the diamond gusset; the blunt-tipped hexagon adds the four end-half seams (27).
    const size_t seams = BoxerBriefsPatternGenerator::bluntTips(bb) ? 27 : 23;
    CLO3D_CHECK(g.pattern.panels.size() == 8 && g.pattern.seams.size() == seams);
    for (const Panel& p : g.pattern.panels) {
        const float area = signedArea(p);
        const int crossings = selfIntersections(p);
        std::printf("%s panel %-16s area %.4f m^2 edges %zu self-intersections %d\n", tag, p.name.c_str(), area, p.semanticEdges.size(), crossings);
        CLO3D_CHECK(area > 1e-4f);
        CLO3D_CHECK(crossings == 0);
        for (size_t e = 0; e < p.semanticEdges.size(); ++e)
            CLO3D_CHECK(glm::length(p.semanticEdges[e].curve->evaluate(1.0f) - p.semanticEdges[(e + 1) % p.semanticEdges.size()].curve->evaluate(0.0f)) < 1e-5f);
    }
    const SewnGarment& s = g.sewn;
    for (const auto& w : s.warnings) std::printf("%s warning: %s\n", tag, w.c_str());
    CLO3D_CHECK(s.warnings.empty() && s.seamsBuilt == seams && s.missingBoundarySegments == 0);
    auto panelIndex = [&](PanelId id) { for (size_t i = 0; i < g.pattern.panels.size(); ++i) if (g.pattern.panels[i].id == id) return i; return size_t(99); };
    for (const Seam& seam : g.pattern.seams) {
        const auto& A = s.edgeVertices.at({panelIndex(seam.panelA), seam.edgeA.value});
        const auto& B = s.edgeVertices.at({panelIndex(seam.panelB), seam.edgeB.value});
        const float la = polyLength(s, A), lb = polyLength(s, B);
        std::printf("%s seam %2llu %-12s %-20s <-> %-12s %-20s %zu/%zu samples, %.4f / %.4f m\n", tag, (unsigned long long)seam.id.value,
                    g.pattern.panels[panelIndex(seam.panelA)].name.c_str(), s.edgeNames.at({panelIndex(seam.panelA), seam.edgeA.value}).c_str(),
                    g.pattern.panels[panelIndex(seam.panelB)].name.c_str(), s.edgeNames.at({panelIndex(seam.panelB), seam.edgeB.value}).c_str(),
                    A.size(), B.size(), la, lb);
        CLO3D_CHECK(A.size() == B.size());
        CLO3D_CHECK(std::abs(la - lb) < 0.001f);
    }
    const auto& V = s.flatMesh.vertices;
    const auto& I = s.flatMesh.indices;
    float minAngle = 180.0f, minArea = 1.0f;
    for (size_t t = 0; t + 2 < I.size(); t += 3) {
        const Vec3 a = V[I[t]], b = V[I[t + 1]], c = V[I[t + 2]];
        minArea = std::min(minArea, 0.5f * glm::length(glm::cross(b - a, c - a)));
        for (int k = 0; k < 3; ++k) {
            const Vec3 p = V[I[t + k]], u = V[I[t + (k + 1) % 3]] - p, w = V[I[t + (k + 2) % 3]] - p;
            minAngle = std::min(minAngle, std::acos(std::clamp(glm::dot(u, w) / std::max(1e-12f, glm::length(u) * glm::length(w)), -1.0f, 1.0f)) * 57.29578f);
        }
    }
    std::vector<uint32_t> root(V.size());
    std::iota(root.begin(), root.end(), 0u);
    std::function<uint32_t(uint32_t)> find = [&](uint32_t x) { while (root[x] != x) x = root[x] = root[root[x]]; return x; };
    for (const auto& sp : s.sewing) root[find(sp.a)] = find(sp.b);
    std::map<std::pair<uint32_t, uint32_t>, int> edgeUse;
    for (size_t t = 0; t + 2 < I.size(); t += 3)
        for (int k = 0; k < 3; ++k) {
            const uint32_t a = find(I[t + k]), c = find(I[t + (k + 1) % 3]);
            if (a != c) edgeUse[{std::min(a, c), std::max(a, c)}]++;
        }
    std::set<uint32_t> openEdgeVerts;
    for (const char* name : {"Waistband Top", "Hem Band Left Edge", "Hem Band Right Edge"})
        for (uint32_t v : s.verticesOfEdgeNamed(name)) openEdgeVerts.insert(find(v));
    std::map<uint32_t, std::vector<uint32_t>> adj;
    size_t boundaryEdges = 0, unintended = 0, overused = 0;
    for (const auto& [e, n] : edgeUse) {
        if (n > 2) ++overused;
        if (n != 1) continue;
        ++boundaryEdges;
        if (!openEdgeVerts.count(e.first) || !openEdgeVerts.count(e.second)) ++unintended;
        adj[e.first].push_back(e.second);
        adj[e.second].push_back(e.first);
    }
    std::set<uint32_t> seen;
    size_t loops = 0;
    for (const auto& [v, nb] : adj) {
        if (seen.count(v)) continue;
        ++loops;
        std::vector<uint32_t> stack{v};
        while (!stack.empty()) { const uint32_t x = stack.back(); stack.pop_back(); if (!seen.insert(x).second) continue; for (uint32_t y : adj[x]) stack.push_back(y); }
    }
    float gap0 = 0.0f;
    for (const auto& sp : s.sewing) gap0 = std::max(gap0, glm::length(s.placedMesh.vertices[sp.a] - s.placedMesh.vertices[sp.b]));
    std::printf("%s particles %zu triangles %zu sewing pairs %zu min triangle angle %.1f deg min area %.2e m^2 open boundary edges %zu "
                "(unintended %zu, non-manifold %zu) loops %zu initial max seam gap %.1f mm\n", tag, V.size(), I.size() / 3, s.sewing.size(), minAngle,
                minArea, boundaryEdges, unintended, overused, loops, gap0 * 1000.0f);
    CLO3D_CHECK(minAngle > 10.0f && minArea > 1e-6f);
    CLO3D_CHECK(unintended == 0 && overused == 0);
    CLO3D_CHECK(loops == 3);
    const auto gs = BoxerBriefsPatternGenerator::gussetShape(bb);
    std::printf("%s block: waist %.3f m, rise %.3f m, length %.3f m, hem girth %.3f m; gusset length %.3f m width %.3f m (corner %.3f m below the front tip), "
                "edges front %.3f back %.3f m, inseam cut %.4f m\n", tag, bb.trouser.waistGirth(), bb.trouser.riseDepth, bb.trouser.length,
                bb.trouser.legWidth(true, bb.trouser.length) + bb.trouser.legWidth(false, bb.trouser.length), gs.length, 2.0f * gs.halfWidth, gs.cornerDepth,
                BoxerBriefsPatternGenerator::gussetEdgeLength(bb, true), BoxerBriefsPatternGenerator::gussetEdgeLength(bb, false), bb.inseamCut);
}

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    const CharacterAsset body = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
    CLO3D_CHECK(body.ok && body.rig.hasPoseCorrectives());
    const BodyLandmarks& L = body.landmarks;

    BoxerBriefsStyle base = BoxerBriefsStyle::boxerBriefs();
    std::string dumpPath;   // diagnostic: CSV of the fitted edges (midpoint, stretch, panel, pattern position)
    // diagnostic: mesh=PREFIX writes PREFIX_garment.obj (fitted garment; each vertex line carries its panel and largest adjacent
    // edge stretch after x y z) and PREFIX_body.obj (the posed body), for an offline visual review.
    std::string meshPath;
    // Diagnostics (not used by the registered test): mirrorAudit=1 prints the left/right correspondence audit; swapSides=1
    // mirrors the placed garment across x = 0 before the fit (each pattern side then sits on the other leg).
    // fitSteps=N runs the fit for N steps instead of the default (convergence diagnostic).
    // symMesh=1 meshes the right panels as mirror copies of the left (mirrorMeshedRight).
    // reverseOrder=1 numbers the vertices in reverse (reverseVertexOrder).
    // waistAudit=1 prints the waist / hip / waistband audit (rest, placed and fitted band lengths against the body, residuals,
    // strain by depth and direction).
    // gravityScale=s scales gravity during the fit (diagnostic: how much of the stretch is hanging load).
    bool mirrorAudit = false, swapSides = false, symMesh = false, reverseOrder = false, waistAudit = false;
    float gravityScale = 1.0f;
    float fitAbduction = -1.0f;   // fitAbduction=a: fit in a diagnostic legs-apart pose (legsApartPose) instead of the trouser fitting pose
    int fitSteps = 0;
    for (int a = 1; a < argc; ++a) {
        const std::string kv = argv[a];
        const size_t eq = kv.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = kv.substr(0, eq);
        if (key == "dump") { dumpPath = kv.substr(eq + 1); continue; }
        if (key == "mesh") { meshPath = kv.substr(eq + 1); continue; }
        if (key == "mirrorAudit") { mirrorAudit = kv.substr(eq + 1) != "0"; continue; }
        if (key == "fitAbduction") { fitAbduction = std::stof(kv.substr(eq + 1)); std::printf("DIAGNOSTIC fitting pose: hips abducted %.3f rad (registered: %.3f)\n", fitAbduction, ProceduralClipLibrary::kTrouserFitAbduction); continue; }
        if (key == "waistAudit") { waistAudit = kv.substr(eq + 1) != "0"; continue; }
        if (key == "gravityScale") { gravityScale = std::stof(kv.substr(eq + 1)); std::printf("DIAGNOSTIC gravityScale=%.2f (the registered fit uses 1)\n", gravityScale); continue; }
        if (key == "fitSteps") { fitSteps = std::stoi(kv.substr(eq + 1)); std::printf("DIAGNOSTIC fitSteps=%d (the registered fit uses the default)\n", fitSteps); continue; }
        if (key == "reverseOrder") { reverseOrder = kv.substr(eq + 1) != "0"; std::printf("DIAGNOSTIC reverseOrder: vertices and triangles numbered in reverse\n"); continue; }
        if (key == "symMesh") { symMesh = kv.substr(eq + 1) != "0"; std::printf("DIAGNOSTIC symMesh: right panels meshed as mirror copies of the left\n"); continue; }
        if (key == "swapSides") { swapSides = kv.substr(eq + 1) != "0"; std::printf("DIAGNOSTIC swapSides: the placed garment is mirrored across x = 0 before the fit\n"); continue; }
        const float v = std::stof(kv.substr(eq + 1));
        std::map<std::string, float*> keys = {{"frontCut", &base.frontCut}, {"backCut", &base.backCut}, {"inseamCut", &base.inseamCut},
            {"gussetLengthScale", &base.gussetLengthScale}, {"gussetTipWidth", &base.gussetTipWidth}, {"gussetWidth", &base.gussetWidth}, {"centreFrontExtension", &base.centreFrontExtension}, {"centreBackExtension", &base.centreBackExtension}, {"crotchCurveHeightFront", &base.crotchCurveHeightFront}, {"crotchCurveHeightBack", &base.crotchCurveHeightBack},{"gussetDrop", &base.gussetDrop}, {"hemBandHeight", &base.hemBandHeight},
            {"inseam", &base.trouser.inseam}, {"riseBelowCrotch", &base.trouser.riseBelowCrotch}, {"waistDrop", &base.trouser.waistDrop},
            {"waistEase", &base.trouser.waistEase}, {"hipEase", &base.trouser.hipEase}, {"thighEase", &base.trouser.thighEase},
            {"openingEase", &base.trouser.openingEase}, {"frontShare", &base.trouser.frontShare}, {"backLegOffset", &base.trouser.backLegOffset},
            {"centreBackRaise", &base.trouser.centreBackRaise}};
        if (!keys.count(key)) { std::printf("unknown style key %s\n", key.c_str()); return 2; }
        *keys[key] = v;
        std::printf("STYLE %s=%.4f\n", key.c_str(), v);
    }

    // Invalid input is detected, not repaired: an empty block, and cuts that cannot form a gusset.
    {
        const auto problems = BoxerBriefsPatternGenerator::validate(BoxerBriefsBlock{});
        for (const auto& p : problems) std::printf("invalid block detected: %s\n", p.c_str());
        CLO3D_CHECK(!problems.empty());
        BoxerBriefsStyle bad = base;
        bad.frontCut = 1.0f;
        const auto p2 = BoxerBriefsPatternGenerator::validate(BoxerBriefsGarments::block(L, bad));
        for (const auto& p : p2) std::printf("invalid block detected: %s\n", p.c_str());
        CLO3D_CHECK(!p2.empty());
        // Blunt-tip width: negative, non-finite, degenerate (< 1 cm) and too large are rejected.
        for (float tip : {-0.01f, std::numeric_limits<float>::quiet_NaN(), 0.004f, 0.08f}) {
            BoxerBriefsStyle t = base;
            t.gussetTipWidth = tip;
            const auto p3 = BoxerBriefsPatternGenerator::validate(BoxerBriefsGarments::block(L, t));
            for (const auto& p : p3) std::printf("invalid block detected (tip %.3f): %s\n", tip, p.c_str());
            CLO3D_CHECK(!p3.empty());
        }
    }

    const BoxerBriefsBlock bb = BoxerBriefsGarments::block(L, base);
    for (const auto& p : BoxerBriefsPatternGenerator::validate(bb)) std::printf("validate: %s\n", p.c_str());
    CLO3D_CHECK(BoxerBriefsPatternGenerator::validate(bb).empty());
    AvatarGarment g = BoxerBriefsGarments::build(L, base);
    checkConstruction("boxer_briefs", bb, g);
    {
        const AvatarGarment again = BoxerBriefsGarments::build(L, base);
        CLO3D_CHECK(fingerprint(again.sewn) == fingerprint(g.sewn));
        std::printf("METRIC boxer_briefs_fingerprint fnv1a=%016llx (identical on rebuild)\n", static_cast<unsigned long long>(fingerprint(g.sewn)));
    }
    // The construction before the centre waist extension (2026-11-12): still reproducible, unchanged.
    if (argc <= 1) {   // registered run (no style override)
        BoxerBriefsStyle s = base;
        s.centreFrontExtension = s.centreBackExtension = 0.0f;
        const AvatarGarment old = BoxerBriefsGarments::build(L, s);
        checkConstruction("trouser_waist_line", BoxerBriefsGarments::block(L, s), old);
        std::printf("METRIC boxer_briefs_trouser_waist_line_fingerprint fnv1a=%016llx (the default before 2026-11-12: c47af73500963583)\n",
                    static_cast<unsigned long long>(fingerprint(old.sewn)));
        CLO3D_CHECK(fingerprint(old.sewn) == 0xc47af73500963583ull);
        // The extension lengthens only the centre lines: the side seams and the waistband's girth are unchanged.
        const BoxerBriefsBlock ob = BoxerBriefsGarments::block(L, s);
        CLO3D_CHECK(std::abs(ob.trouser.length - bb.trouser.length) < 1e-6f && std::abs(ob.trouser.waistGirth() - bb.trouser.waistGirth()) < 1e-6f);
        CLO3D_CHECK(bb.waistRaise(true) > ob.waistRaise(true) && bb.waistRaise(false) > ob.waistRaise(false));
    }
    // Variations: each must build cleanly; parameters reach the pattern.
    struct Variant { const char* tag; BoxerBriefsStyle st; };
    std::vector<Variant> variants;
    { BoxerBriefsStyle s = base; s.trouser.inseam = base.trouser.inseam + 0.05f; variants.push_back({"longer_leg", s}); }
    { BoxerBriefsStyle s = base; s.trouser.inseam = base.trouser.inseam - 0.04f; variants.push_back({"shorter_leg", s}); }
    { BoxerBriefsStyle s = base; s.gussetWidth = 0.0f; s.inseamCut = BoxerBriefsGarments::block(L, base).inseamCut + 0.02f; variants.push_back({"wider_gusset", s}); }
    { BoxerBriefsStyle s = base; s.frontCut = base.frontCut + 0.02f; s.backCut = base.backCut + 0.02f; variants.push_back({"longer_gusset", s}); }
    { BoxerBriefsStyle s = base; s.trouser.thighEase = base.trouser.thighEase + 0.08f; s.trouser.openingEase = base.trouser.openingEase + 0.08f; variants.push_back({"looser_leg", s}); }
    // The blunt-tipped hexagon gusset at 2, 3 and 4 cm tip width (construction checks).
    { BoxerBriefsStyle s = base; s.gussetTipWidth = 0.02f; variants.push_back({"blunt_tips_2cm", s}); }
    { BoxerBriefsStyle s = base; s.gussetTipWidth = 0.03f; variants.push_back({"blunt_tips_3cm", s}); }
    { BoxerBriefsStyle s = base; s.gussetTipWidth = 0.04f; variants.push_back({"blunt_tips_4cm", s}); }
    // Gusset width decoupled from the thigh ease (2026-11-12): the default width at the default ease reproduces the default
    // cut; at 6% and 8% thigh ease the inseam cut is solved so the gusset keeps that width.
    const float defaultGussetWidth = 2.0f * BoxerBriefsPatternGenerator::gussetShape(BoxerBriefsGarments::block(L, base)).halfWidth;
    const size_t firstFixedWidth = variants.size();
    for (float thigh : {0.0f, 0.02f, 0.04f}) {
        BoxerBriefsStyle s = base;
        s.trouser.thighEase = base.trouser.thighEase + thigh;
        s.gussetWidth = defaultGussetWidth;
        variants.push_back({thigh == 0.0f ? "fixed_width_default_thigh" : thigh < 0.03f ? "fixed_width_thigh_plus2" : "fixed_width_thigh_plus4", s});
    }
    const bool overridden = argc > 1;   // diagnostic runs: a variant derived from an overridden style may be invalid
    for (const Variant& v : variants) {
        const BoxerBriefsBlock vb = BoxerBriefsGarments::block(L, v.st);
        const auto vp = BoxerBriefsPatternGenerator::validate(vb);
        if (overridden && !vp.empty()) { std::printf("%s skipped (diagnostic run): %s\n", v.tag, vp.front().c_str()); continue; }
        CLO3D_CHECK(vp.empty());
        checkConstruction(v.tag, vb, BoxerBriefsGarments::build(L, v.st));
    }
    CLO3D_CHECK(BoxerBriefsGarments::block(L, variants[0].st).trouser.length > bb.trouser.length);
    CLO3D_CHECK(BoxerBriefsPatternGenerator::gussetShape(BoxerBriefsGarments::block(L, variants[2].st)).halfWidth > BoxerBriefsPatternGenerator::gussetShape(bb).halfWidth);
    CLO3D_CHECK(BoxerBriefsPatternGenerator::gussetShape(BoxerBriefsGarments::block(L, variants[3].st)).length > BoxerBriefsPatternGenerator::gussetShape(bb).length);
    for (size_t k = firstFixedWidth; k < variants.size(); ++k) {   // the solved width is the requested width; the centre length is kept
        const BoxerBriefsBlock vb = BoxerBriefsGarments::block(L, variants[k].st);
        if (overridden && !BoxerBriefsPatternGenerator::validate(vb).empty()) continue;
        const auto vs = BoxerBriefsPatternGenerator::gussetShape(vb);
        const auto bs = BoxerBriefsPatternGenerator::gussetShape(BoxerBriefsGarments::block(L, base));
        std::printf("%s: gusset width %.4f m (requested %.4f), length %.4f m, inseam cut %.4f m\n", variants[k].tag, 2.0f * vs.halfWidth,
                    variants[k].st.gussetWidth, vs.length, vb.inseamCut);
        CLO3D_CHECK(std::abs(2.0f * vs.halfWidth - variants[k].st.gussetWidth) < 2e-4f);
        CLO3D_CHECK(std::abs(vs.length - bs.length) < 1e-6f);
        if (k == firstFixedWidth && !overridden) CLO3D_CHECK(std::abs(vb.inseamCut - base.inseamCut) < 1e-4f);
    }
    {   // An unreachable width is reported, not clamped.
        BoxerBriefsStyle s = base;
        s.gussetWidth = 0.30f;
        const auto p = BoxerBriefsPatternGenerator::validate(BoxerBriefsGarments::block(L, s));
        for (const auto& m : p) std::printf("invalid block detected (gusset width 0.30 m): %s\n", m.c_str());
        CLO3D_CHECK(!p.empty());
    }

    // Fit in the trouser fitting pose.
    DeformableBodyCollider collider;
    CLO3D_CHECK(buildBodyCollider(collider, body, true));
    CLO3D_CHECK(g.fitPoseClip == MotionController::kTrouserFitClip);
    const NamedClip diagnosticPose = legsApartPose(body, std::max(0.0f, fitAbduction));
    const NamedClip* fitPose = fitAbduction >= 0.0f ? &diagnosticPose : nullptr;
    poseCollider(body, collider, g.fitPoseClip, fitPose);
    if (fitSteps > 0) g.fit.maxSteps = fitSteps;
    if (symMesh) {
        g.sewn = mirrorMeshedRight(g.sewn, g.pattern);
        checkConstruction("mirror_meshed", bb, g);
    }
    if (reverseOrder) {
        reverseVertexOrder(g.sewn);
        checkConstruction("reverse_order", bb, g);
    }
    if (swapSides) {   // diagnostic: mirror the placement (positions, normals) and reverse the winding so faces still point outward
        for (auto& v : g.sewn.placedMesh.vertices) v.x = -v.x;
        for (auto& n : g.sewn.placedMesh.normals) n.x = -n.x;
        for (GarmentMesh* m : {&g.sewn.placedMesh, &g.sewn.flatMesh})
            for (size_t t = 0; t + 2 < m->indices.size(); t += 3) std::swap(m->indices[t + 1], m->indices[t + 2]);
    }
    {
        std::vector<int> inside(8, 0), total(8, 0);
        for (size_t i = 0; i < g.sewn.placedMesh.vertices.size(); ++i) {
            const BodyContact bc = collider.closest(g.sewn.placedMesh.vertices[i]);
            ++total[g.sewn.vertexPanel[i]];
            if (bc.found && bc.signedDistance < 0.0f) ++inside[g.sewn.vertexPanel[i]];
        }
        std::printf("placement inside the body per panel:");
        for (size_t pn = 0; pn < 8; ++pn) std::printf(" %s %d/%d", g.pattern.panels[pn].name.c_str(), inside[pn], total[pn]);
        std::printf("\n");
    }
    GarmentSimulation fitted;
    CLO3D_CHECK(fitted.setupSewn(g.sewn, collider, g.sim));
    if (gravityScale != 1.0f) fitted.solver().gravity *= gravityScale;   // diagnostic only: the share of the hanging load
    const FitReport fit = fitted.fit(g.fit);
    std::printf("METRIC fit garment=boxer_briefs steps=%d converged=%d finite=%d initial_penetrations=%zu attachments=%zu seam_gap_max_mm=%.3f "
                "stretch_p95=%.4f stretch_max=%.4f stretch_mean=%.4f penetrating=%zu/%zu max_depth_mm=%.2f fit_ms=%.0f\n", fit.steps, fit.converged, fit.finite,
                fit.initialPenetrationsResolved, fit.attachments, fit.maxSeamGap * 1000.0f, fit.strain.p95, fit.strain.max, fit.strain.mean,
                fit.penetration.penetrating, fit.penetration.particles, fit.penetration.maxDepth * 1000.0f, fit.milliseconds);
    float gussetMedian = 1.0f, bandP90 = 1.0f, legP90 = 0.0f, hemP90 = 0.0f, legMax = 0.0f;
    {
        const auto& C = fitted.solver().distanceConstraints;
        const auto& X = fitted.solver().positions;
        std::vector<std::vector<float>> st(8), dist(8);
        for (const auto& c : C) st[g.sewn.vertexPanel[c.p1]].push_back(std::max(0.0f, (glm::length(X[c.p1] - X[c.p2]) - c.restLength) / c.restLength));
        if (!meshPath.empty()) {
            std::vector<float> vs(X.size(), 0.0f);
            for (const auto& c : C) {
                const float s = std::max(0.0f, (glm::length(X[c.p1] - X[c.p2]) - c.restLength) / c.restLength);
                vs[c.p1] = std::max(vs[c.p1], s); vs[c.p2] = std::max(vs[c.p2], s);
            }
            if (FILE* f = std::fopen((meshPath + "_garment.obj").c_str(), "w")) {
                for (size_t i = 0; i < X.size(); ++i) std::fprintf(f, "v %.5f %.5f %.5f %u %.4f\n", X[i].x, X[i].y, X[i].z, g.sewn.vertexPanel[i], vs[i]);
                const auto& I = g.sewn.placedMesh.indices;
                for (size_t t = 0; t + 2 < I.size(); t += 3) std::fprintf(f, "f %u %u %u\n", I[t] + 1, I[t + 1] + 1, I[t + 2] + 1);
                std::fclose(f);
            }
            MotionController mc;
            mc.initialize(body.renderMesh, body.rig);
            holdFitPose(mc, g.fitPoseClip, fitPose);
            GarmentMesh posed;
            mc.deformMesh(body.renderMesh, posed);
            if (FILE* f = std::fopen((meshPath + "_body.obj").c_str(), "w")) {
                for (const Vec3& v : posed.vertices) std::fprintf(f, "v %.5f %.5f %.5f\n", v.x, v.y, v.z);
                const auto& I = body.renderMesh.indices;
                for (size_t t = 0; t + 2 < I.size(); t += 3) std::fprintf(f, "f %u %u %u\n", I[t] + 1, I[t + 1] + 1, I[t + 2] + 1);
                std::fclose(f);
            }
        }
        if (!dumpPath.empty())
            if (FILE* f = std::fopen(dumpPath.c_str(), "w")) {
                std::fputs("x,y,z,stretch,panel,dir,fx,fy\n", f);
                for (const auto& c : C) {
                    const Vec3 m = 0.5f * (X[c.p1] + X[c.p2]), fm = 0.5f * (g.sewn.flatMesh.vertices[c.p1] + g.sewn.flatMesh.vertices[c.p2]);
                    const Vec3 d = g.sewn.flatMesh.vertices[c.p2] - g.sewn.flatMesh.vertices[c.p1];
                    std::fprintf(f, "%.4f,%.4f,%.4f,%.4f,%u,%c,%.4f,%.4f\n", m.x, m.y, m.z, (glm::length(X[c.p1] - X[c.p2]) - c.restLength) / c.restLength,
                                 g.sewn.vertexPanel[c.p1], std::abs(d.x) > std::abs(d.y) ? 'x' : 'y', fm.x, fm.y);
                }
                std::fclose(f);
            }
        for (size_t i = 0; i < X.size(); ++i) {
            const BodyContact bc = collider.closest(X[i]);
            if (bc.found) dist[g.sewn.vertexPanel[i]].push_back(bc.signedDistance);
        }
        for (size_t pn = 0; pn < 8; ++pn) {
            auto& v = st[pn];
            auto& d = dist[pn];
            if (v.empty() || d.empty()) continue;
            const size_t q = static_cast<size_t>(0.95 * (v.size() - 1));
            std::nth_element(v.begin(), v.begin() + q, v.end());
            std::sort(d.begin(), d.end());
            const float med = d[d.size() / 2], d90 = d[static_cast<size_t>(0.9 * (d.size() - 1))], dmax = d.back();
            std::printf("METRIC fit_panel garment=boxer_briefs panel=%s stretch_p95=%.3f body_distance_median_mm=%.1f body_distance_p90_mm=%.1f body_distance_max_mm=%.1f\n",
                        g.pattern.panels[pn].name.c_str(), v[q], med * 1000.0f, d90 * 1000.0f, dmax * 1000.0f);
            if (pn == 4) gussetMedian = med;
            if (pn == 5) bandP90 = d90;
            if (pn < 4) { legP90 = std::max(legP90, d90); legMax = std::max(legMax, dmax); }
            if (pn >= 6) hemP90 = std::max(hemP90, d90);
        }
        // The farthest leg and hem-band vertices from the body (the old construction's inner-thigh flap was 60-90 mm here).
        std::vector<std::pair<float, size_t>> far;
        for (size_t i = 0; i < X.size(); ++i) {
            const uint32_t pn = g.sewn.vertexPanel[i];
            if (pn == 4 || pn == 5) continue;
            const BodyContact bc = collider.closest(X[i]);
            if (bc.found) far.push_back({bc.signedDistance, i});
        }
        std::partial_sort(far.begin(), far.begin() + std::min<size_t>(6, far.size()), far.end(), std::greater<>());
        for (size_t k = 0; k < std::min<size_t>(6, far.size()); ++k) {
            const size_t i = far[k].second;
            std::printf("FAR d=%.1fmm panel=%s flat=(%.3f %.3f) pos=(%.3f %.3f %.3f)\n", far[k].first * 1000.0f, g.pattern.panels[g.sewn.vertexPanel[i]].name.c_str(),
                        g.sewn.flatMesh.vertices[i].x, g.sewn.flatMesh.vertices[i].y, X[i].x, X[i].y, X[i].z);
        }
        // Local strain at the gusset junctions (diagnostic, not gated; same edge strain as GarmentSimulation::strain()):
        // front and back tip (the crotch seam's end: three panels meet), the two side corners (gusset + front + back inseam
        // start), and along the crotch seams. All distance constraints whose two particles lie within 25 mm of the junction.
        {
            using P = BoxerBriefsPatternGenerator;
            const bool blunt = P::bluntTips(bb);
            auto ev = [&](uint64_t e) { return g.sewn.edgeVertices.at({size_t(4), e}); };
            auto common = [&](uint64_t ea, uint64_t eb) {
                const auto a = ev(ea), b = ev(eb);
                for (uint32_t v : a) if (std::find(b.begin(), b.end(), v) != b.end()) return v;
                return uint32_t(~0u);
            };
            struct Junction { const char* name; uint32_t v; };
            const Junction J[4] = {
                {"front_tip", blunt ? common(P::kGusFrontEndRight, P::kGusFrontEndLeft) : common(P::kGusFrontRight, P::kGusFrontLeft)},
                {"back_tip", blunt ? common(P::kGusBackEndRight, P::kGusBackEndLeft) : common(P::kGusBackRight, P::kGusBackLeft)},
                {"left_corner", common(P::kGusFrontLeft, P::kGusBackLeft)},
                {"right_corner", common(P::kGusFrontRight, P::kGusBackRight)}};
            auto e = [&](const XPBDDistanceConstraintData& c) { return std::max(0.0f, (glm::length(X[c.p1] - X[c.p2]) - c.restLength) / c.restLength); };
            auto stats = [&](std::vector<float> v, const char* name) {
                if (v.empty()) { std::printf("METRIC fit_local garment=boxer_briefs region=%s n=0\n", name); return; }
                const size_t q = static_cast<size_t>(0.95 * (v.size() - 1));
                std::nth_element(v.begin(), v.begin() + q, v.end());
                const float p95 = v[q];
                std::printf("METRIC fit_local garment=boxer_briefs region=%s n=%zu stretch_p95=%.3f stretch_max=%.3f\n", name, v.size(), p95, *std::max_element(v.begin(), v.end()));
            };
            for (const Junction& j : J) {
                CLO3D_CHECK(j.v != ~0u);
                if (j.v == ~0u) continue;
                std::vector<float> v;
                for (const auto& c : C)
                    if (glm::length(X[c.p1] - X[j.v]) < 0.025f && glm::length(X[c.p2] - X[j.v]) < 0.025f) v.push_back(e(c));
                std::printf("junction %s at (%.3f %.3f %.3f)\n", j.name, X[j.v].x, X[j.v].y, X[j.v].z);
                stats(v, j.name);
            }
            std::set<uint32_t> crotch;
            for (const char* n : {"Front Crotch", "Back Crotch"}) for (uint32_t v : g.sewn.verticesOfEdgeNamed(n)) crotch.insert(v);
            std::vector<float> cv;
            for (const auto& c : C) if (crotch.count(c.p1) || crotch.count(c.p2)) cv.push_back(e(c));
            stats(cv, "crotch_seams");
            // Leg-panel edges within 50 mm of the gusset or the crotch seams (the adjacent panel regions), front and back
            // separately; and the share of all edges above the 10% gate, garment-wide and in those regions.
            std::vector<Vec3> seamPts;
            for (size_t i = 0; i < X.size(); ++i) if (g.sewn.vertexPanel[i] == 4 || crotch.count(static_cast<uint32_t>(i))) seamPts.push_back(X[i]);
            auto nearSeam = [&](const Vec3& p) { for (const Vec3& q : seamPts) if (glm::length(p - q) < 0.05f) return true; return false; };
            std::vector<float> adjF, adjB;
            size_t over = 0, overAdj = 0;
            for (const auto& c : C) {
                const float s = e(c);
                if (s > 0.10f) ++over;
                const uint32_t pn = g.sewn.vertexPanel[c.p1];
                if (pn < 4 && g.sewn.vertexPanel[c.p2] == pn && nearSeam(0.5f * (X[c.p1] + X[c.p2]))) {
                    (pn < 2 ? adjF : adjB).push_back(s);
                    if (s > 0.10f) ++overAdj;
                }
            }
            stats(adjF, "front_panels_near_crotch");
            stats(adjB, "back_panels_near_crotch");
            std::printf("METRIC fit_tail garment=boxer_briefs edges=%zu over_10pct=%zu (%.1f%%) over_10pct_adjacent_panels=%zu\n", C.size(), over,
                        100.0 * over / std::max<size_t>(1, C.size()), overAdj);
            // Where the edges above 10% are (the regions of BOXER_BRIEFS_IMPLEMENTATION_AND_VALIDATION.md section 7): leg
            // panels split by fitted height into the crotch band (crotchY - 0.07 to crotchY + 0.04 m), the thigh below it
            // (with the count running around the girth, i.e. horizontal in the pattern) and the hip and waist above it.
            {
                size_t crotchBand = 0, gussetN = 0, thigh = 0, thighGirth = 0, hipWaist = 0, band = 0, hemL = 0, hemR = 0;
                const float lo = L.crotchY - 0.07f, hi = L.crotchY + 0.04f;
                for (const auto& c : C) {
                    if (e(c) <= 0.10f) continue;
                    const uint32_t pn = g.sewn.vertexPanel[c.p1];
                    const float y = 0.5f * (X[c.p1].y + X[c.p2].y);
                    const Vec3 d = g.sewn.flatMesh.vertices[c.p2] - g.sewn.flatMesh.vertices[c.p1];
                    if (pn == 4) ++gussetN;
                    else if (pn == 5) ++band;
                    else if (pn == 6) ++hemL;
                    else if (pn == 7) ++hemR;
                    else if (y < lo) { ++thigh; if (std::abs(d.x) > std::abs(d.y)) ++thighGirth; }
                    else if (y > hi) ++hipWaist;
                    else ++crotchBand;
                }
                std::printf("METRIC fit_tail_regions garment=boxer_briefs crotch_band=%zu gusset=%zu thigh=%zu thigh_girth_direction=%zu hip_waist=%zu waistband=%zu "
                            "hem_band_left=%zu hem_band_right=%zu (crotch band y %.3f-%.3f m)\n", crotchBand, gussetN, thigh, thighGirth, hipWaist, band, hemL, hemR, lo, hi);
            }
            // The ten most stretched edges, with the nearest junction.
            std::vector<std::pair<float, size_t>> worst;
            for (size_t k = 0; k < C.size(); ++k) worst.push_back({e(C[k]), k});
            std::partial_sort(worst.begin(), worst.begin() + std::min<size_t>(10, worst.size()), worst.end(), std::greater<>());
            for (size_t k = 0; k < std::min<size_t>(10, worst.size()); ++k) {
                const auto& c = C[worst[k].second];
                const Vec3 m = 0.5f * (X[c.p1] + X[c.p2]);
                const char* nearest = "-";
                float nd = 1e9f;
                for (const Junction& j : J) if (j.v != ~0u && glm::length(m - X[j.v]) < nd) { nd = glm::length(m - X[j.v]); nearest = j.name; }
                std::printf("WORST stretch=%.3f panels=%s/%s pos=(%.3f %.3f %.3f) nearest=%s %.0fmm\n", worst[k].first,
                            g.pattern.panels[g.sewn.vertexPanel[c.p1]].name.c_str(), g.pattern.panels[g.sewn.vertexPanel[c.p2]].name.c_str(), m.x, m.y, m.z,
                            nearest, nd * 1000.0f);
            }
        }
        if (waistAudit) {
            // Waist / hip / waistband audit (diagnostic, not gated; BOXER_BRIEFS_IMPLEMENTATION_AND_VALIDATION.md section 10).
            // Rest, placed and fitted lengths of the band edges against the posed body's trunk sections; attachment and seam
            // residuals; edge strain of the band and the leg panels by pattern depth below the waist and by pattern direction
            // (girth = mostly along pattern x, vertical = mostly along pattern y, otherwise diagonal).
            using TP = TrouserPatternGenerator;
            const auto& C = fitted.solver().distanceConstraints;
            const auto& X = fitted.solver().positions;
            const auto& F = g.sewn.flatMesh.vertices;
            const auto& P0 = g.sewn.placedMesh.vertices;
            const float waistY = L.waistBandY - base.trouser.waistDrop, pi = 3.14159265f;
            auto strainOf = [&](const XPBDDistanceConstraintData& c) { return (glm::length(X[c.p1] - X[c.p2]) - c.restLength) / c.restLength; };
            auto pct = [](std::vector<float> v, float q) { if (v.empty()) return 0.0f; std::sort(v.begin(), v.end()); return v[static_cast<size_t>(q * (v.size() - 1))]; };
            MotionController mc;
            mc.initialize(body.renderMesh, body.rig);
            holdFitPose(mc, g.fitPoseClip, fitPose);
            GarmentMesh posed;
            mc.deformMesh(body.renderMesh, posed);
            // Convex-hull perimeter of the posed body's plane section at height y (the length a taut ring wraps), points
            // within the landmark trunk box + 1 cm (arms excluded).
            auto trunkSection = [&](float y) {
                const auto& V = posed.vertices;
                const auto& Idx = body.renderMesh.indices;
                const float hx = L.trunk.sample(L.trunk.halfX, y) + 0.01f, hz = L.trunk.sample(L.trunk.halfZ, y) + 0.01f, cz = L.trunk.sample(L.trunk.cz, y);
                std::vector<Vec2> pts;
                for (size_t t = 0; t + 2 < Idx.size(); t += 3)
                    for (int k = 0; k < 3; ++k) {
                        const Vec3& a = V[Idx[t + k]];
                        const Vec3& b = V[Idx[t + (k + 1) % 3]];
                        if ((a.y - y) * (b.y - y) > 0.0f || a.y == b.y) continue;
                        const Vec3 q = a + (b - a) * ((y - a.y) / (b.y - a.y));
                        if (std::abs(q.x) <= hx && std::abs(q.z - cz) <= hz) pts.push_back(Vec2(q.x, q.z));
                    }
                return convexHullPerimeter(pts);
            };
            auto ev = [&](size_t pn, uint64_t e) { return g.sewn.edgeVertices.at({pn, e}); };
            auto len = [&](const std::vector<uint32_t>& v, const std::vector<Vec3>& P) { float s = 0.0f; for (size_t k = 1; k < v.size(); ++k) s += glm::length(P[v[k]] - P[v[k - 1]]); return s; };
            auto meanY = [&](const std::vector<uint32_t>& v) { float s = 0.0f; for (uint32_t i : v) s += X[i].y; return s / static_cast<float>(std::max<size_t>(1, v.size())); };
            const float offset = g.sim.thickness;
            std::printf("WAIST block: pattern waist y %.3f, waist girth (pattern) %.4f m = front %.4f + back %.4f (x2), waist ease %.2f, hip ease %.2f, frontShare %.2f, "
                        "centre-back raise %.3f m, band height %.3f m, cloth offset %.4f m (ring +%.4f m)\n", waistY, bb.trouser.waistGirth(),
                        2.0f * bb.trouser.upperWidth(true, 0.0f), 2.0f * bb.trouser.upperWidth(false, 0.0f), base.trouser.waistEase, base.trouser.hipEase,
                        base.trouser.frontShare, bb.trouser.centreBackRaise, bb.trouser.waistbandHeight, offset, 2.0f * pi * offset);
            // Band edges: top (bound to the body), bottom (sewn to the panel waists), and the panel waists themselves.
            {
                const auto top = ev(5, TP::kBandTop);
                float rb = 0.0f, pb = 0.0f, fb = 0.0f, rw = 0.0f, pw = 0.0f, fw = 0.0f;
                std::vector<uint32_t> bottomAll, waistAll;
                for (uint64_t e : {TP::kBandFrontLeft, TP::kBandBackLeft, TP::kBandBackRight, TP::kBandFrontRight}) {
                    const auto v = ev(5, e);
                    rb += len(v, F); pb += len(v, P0); fb += len(v, X);
                    bottomAll.insert(bottomAll.end(), v.begin(), v.end());
                }
                for (size_t pn = 0; pn < 4; ++pn) {
                    const auto v = ev(pn, TP::kWaist);
                    rw += len(v, F); pw += len(v, P0); fw += len(v, X);
                    waistAll.insert(waistAll.end(), v.begin(), v.end());
                }
                const float rt = len(top, F), pt = len(top, P0), ft = len(top, X) + glm::length(X[top.front()] - X[top.back()]);
                const float yTop = meanY(top), yBot = meanY(bottomAll);
                const float bodyTop = trunkSection(yTop), bodyBot = trunkSection(yBot);
                std::printf("WAIST band top (bound): rest %.4f placed %.4f fitted %.4f m (%+.1f%%), mean y %.3f; posed body section there %.4f m (+ offset ring %.4f): "
                            "a ring at the cloth offset is %+.1f%% against the band rest; landmark girth %.4f\n", rt, pt, ft, 100.0f * (ft / rt - 1.0f), yTop, bodyTop,
                            bodyTop + 2.0f * pi * offset, 100.0f * ((bodyTop + 2.0f * pi * offset) / rt - 1.0f), L.trunk.girthAt(yTop));
                std::printf("WAIST band bottom (sewn): rest %.4f placed %.4f fitted %.4f m (%+.1f%%), mean y %.3f; posed body section there %.4f m (+ ring %.4f, %+.1f%%); "
                            "panel waists rest %.4f placed %.4f fitted %.4f m (%+.1f%%)\n", rb, pb, fb, 100.0f * (fb / rb - 1.0f), yBot, bodyBot,
                            bodyBot + 2.0f * pi * offset, 100.0f * ((bodyBot + 2.0f * pi * offset) / rb - 1.0f), rw, pw, fw, 100.0f * (fw / rw - 1.0f));
                std::printf("WAIST band placement: top edge %.1f%% and bottom edge %.1f%% longer than rest when placed (placement ring at the waist section + clearance)\n",
                            100.0f * (pt / rt - 1.0f), 100.0f * (pb / rb - 1.0f));
            }
            // Body sections, waist to crotch: posed section vs the pattern girth at that depth (pattern = front + back widths x 2).
            for (float d : {-0.03f, -0.015f, 0.0f, 0.03f, 0.06f, 0.09f, 0.12f, 0.15f, 0.18f}) {
                const float y = waistY - d, dd = std::max(0.0f, d);
                const float pattern = 2.0f * (bb.trouser.upperWidth(true, dd) + bb.trouser.upperWidth(false, dd));
                const float s = trunkSection(y);
                std::printf("WAIST section depth %+.3f m (y %.3f): posed body hull %.4f m, landmark girth %.4f m, pattern girth %.4f m (%+.1f%% against hull + ring)\n", d, y, s,
                            L.trunk.girthAt(y), pattern, 100.0f * (pattern / (s + 2.0f * pi * offset) - 1.0f));
            }
            // Body crotch length: the posed body's mid-sagittal section (plane x = 0) below the pattern waist height, as the
            // convex hull (the cloth bridges concavities) from the front waist under the crotch to the back waist, against the
            // pattern's centre path (centre front + front crotch + gusset centre + back crotch + centre back, minus the
            // centre-back raise, which lies above the pattern waist height).
            {
                const auto& V = posed.vertices;
                const auto& Idx = body.renderMesh.indices;
                const float cz = L.trunk.sample(L.trunk.cz, waistY);
                std::vector<Vec2> pts;   // (z, y)
                for (size_t t = 0; t + 2 < Idx.size(); t += 3)
                    for (int k = 0; k < 3; ++k) {
                        const Vec3& a = V[Idx[t + k]];
                        const Vec3& b = V[Idx[t + (k + 1) % 3]];
                        if (a.x * b.x > 0.0f || a.x == b.x) continue;
                        const Vec3 q = a + (b - a) * (-a.x / (b.x - a.x));
                        if (q.y <= waistY && q.y > L.crotchY - 0.15f && std::abs(q.z - cz) < 0.25f) pts.push_back(Vec2(q.x * 0.0f + q.z, q.y));
                    }
                std::sort(pts.begin(), pts.end(), [](const Vec2& p, const Vec2& q) { return p.x < q.x || (p.x == q.x && p.y < q.y); });
                auto cross = [](Vec2 o, Vec2 a, Vec2 b) { return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x); };
                // Full convex hull (monotone chain); the path is the hull without its top edges at the clipping height (the chord
                // across the body at the waist).
                std::vector<Vec2> lower, upper;
                for (const Vec2& p : pts) {
                    while (lower.size() >= 2 && cross(lower[lower.size() - 2], lower.back(), p) <= 0.0f) lower.pop_back();
                    lower.push_back(p);
                }
                for (auto it = pts.rbegin(); it != pts.rend(); ++it) {
                    while (upper.size() >= 2 && cross(upper[upper.size() - 2], upper.back(), *it) <= 0.0f) upper.pop_back();
                    upper.push_back(*it);
                }
                std::vector<Vec2> hull(lower.begin(), lower.end());
                if (upper.size() > 2) hull.insert(hull.end(), upper.begin() + 1, upper.end() - 1);
                float bodyLen = 0.0f;
                for (size_t k = 0; k < hull.size(); ++k) {
                    const Vec2 a = hull[k], b = hull[(k + 1) % hull.size()];
                    if (a.y > waistY - 0.015f && b.y > waistY - 0.015f) continue;   // the waist chord (both ends within 1.5 cm of the clip height)
                    bodyLen += glm::length(b - a);
                }
                std::printf("WAIST sagittal hull (z, y):");
                for (const Vec2& h : hull) std::printf(" (%.3f %.3f)", h.x, h.y);
                std::printf("\n");
                const float lowest = lower.empty() ? 0.0f : std::min_element(lower.begin(), lower.end(), [](const Vec2& a, const Vec2& b) { return a.y < b.y; })->y;
                using P = BoxerBriefsPatternGenerator;
                const float cf = len(ev(0, TP::kCentre), F), cfc = len(ev(0, TP::kCrotch), F), cb = len(ev(3, TP::kCentre), F), cbc = len(ev(3, TP::kCrotch), F);
                const float gl = P::gussetShape(bb).length;
                const float patternLen = cf + cfc + gl + cbc + cb - bb.trouser.centreBackRaise;
                const float fcf = len(ev(0, TP::kCentre), X), fcfc = len(ev(0, TP::kCrotch), X), fcb = len(ev(3, TP::kCentre), X), fcbc = len(ev(3, TP::kCrotch), X);
                std::printf("WAIST crotch length: body mid-sagittal hull %.4f m (front z %.3f to back z %.3f at y %.3f, lowest y %.3f; + offset path ~%.4f), pattern centre path "
                            "%.4f m without the CB raise (CF %.4f + front crotch %.4f + gusset %.4f + back crotch %.4f + CB %.4f - raise %.3f): %+.1f%% against body + offset; "
                            "fitted panel centre lines front %.4f (%+.1f%%) back %.4f (%+.1f%%)\n", bodyLen, lower.empty() ? 0.0f : lower.back().x,
                            lower.empty() ? 0.0f : lower.front().x, waistY, lowest, bodyLen + pi * offset, patternLen, cf, cfc, gl, cbc, cb, bb.trouser.centreBackRaise,
                            100.0f * (patternLen / (bodyLen + pi * offset) - 1.0f), fcf + fcfc, 100.0f * ((fcf + fcfc) / (cf + cfc) - 1.0f), fcb + fcbc,
                            100.0f * ((fcb + fcbc) / (cb + cbc) - 1.0f));
            }
            // Vertical seam lines of the leg panels: rest and fitted length (centre, crotch, outseam, inseam) and the gusset sides.
            for (size_t pn = 0; pn < 5; ++pn)
                for (const auto& [key, v] : g.sewn.edgeVertices) {
                    if (key.first != pn || v.size() < 2) continue;
                    const uint64_t e = key.second;
                    if (pn < 4 && e != TP::kCentre && e != TP::kCrotch && e != TP::kOutseam && e != TP::kInseam && e != TP::kWaist) continue;
                    const float r = len(v, F), f = len(v, X);
                    std::printf("WAIST edge %s/%llu: rest %.4f fitted %.4f m (%+.1f%%), fitted y %.3f..%.3f\n", g.pattern.panels[pn].name.c_str(), (unsigned long long)e, r, f,
                                100.0f * (f / r - 1.0f), std::min(X[v.front()].y, X[v.back()].y), std::max(X[v.front()].y, X[v.back()].y));
                }
            // Attachment residual: bound vertices are kinematic (inverse mass 0), so the residual is their offset error.
            {
                float worst = 0.0f;
                for (const auto& a : fitted.attachments()) {
                    const BodyContact bc = collider.closest(X[a.particle]);
                    if (bc.found) worst = std::max(worst, std::abs(bc.signedDistance - a.offset));
                }
                std::printf("WAIST attachments %zu (all on Waistband Top), kinematic; largest |body distance - offset| %.2f mm\n", fitted.attachments().size(), worst * 1000.0f);
            }
            // Seam residual per seam.
            {
                std::map<uint32_t, float> gap;
                for (const auto& sp : g.sewn.sewing) gap[sp.seam] = std::max(gap[sp.seam], glm::length(X[sp.a] - X[sp.b]));
                for (const auto& [k, v] : gap) {
                    const Seam& sm = g.pattern.seams.at(k);
                    std::printf("WAIST seam %u panels %llu/%llu edges %llu/%llu: max gap %.3f mm\n", k, (unsigned long long)sm.panelA.value, (unsigned long long)sm.panelB.value,
                                (unsigned long long)sm.edgeA.value, (unsigned long long)sm.edgeB.value, v * 1000.0f);
                }
            }
            // Edge strain by panel group, pattern depth below the waist (3 cm rows) and direction.
            {
                struct Cell { std::vector<float> s; };
                // group 0 = front panels, 1 = back panels, 2 = waistband (rows = bottom / middle / top third).
                std::map<std::tuple<int, int, int>, Cell> cells;
                std::map<std::tuple<int, int>, size_t> over;
                for (const auto& c : C) {
                    const uint32_t pn = g.sewn.vertexPanel[c.p1];
                    if (pn > 5 || pn == 4 || g.sewn.vertexPanel[c.p2] != pn) continue;
                    const Vec3 dF = F[c.p2] - F[c.p1];
                    const int dir = std::abs(dF.x) > 2.0f * std::abs(dF.y) ? 0 : std::abs(dF.y) > 2.0f * std::abs(dF.x) ? 1 : 2;
                    const float fy = 0.5f * (F[c.p1].y + F[c.p2].y);
                    int group, row;
                    if (pn == 5) { group = 2; row = std::clamp(static_cast<int>(fy / bb.trouser.waistbandHeight * 3.0f), 0, 2); }
                    else { group = (pn < 2) ? 0 : 1; row = std::clamp(static_cast<int>(std::floor((-fy + 0.03f) / 0.03f)), 0, 12); }
                    const float s = strainOf(c);
                    cells[{group, row, dir}].s.push_back(s);
                    if (s > 0.10f) ++over[{group, row}];
                }
                const char* gname[3] = {"front", "back", "band"};
                const char* dname[3] = {"girth", "vertical", "diagonal"};
                for (int gi = 0; gi < 3; ++gi)
                    for (int row = 0; row <= 12; ++row) {
                        if (!cells.count({gi, row, 0}) && !cells.count({gi, row, 1}) && !cells.count({gi, row, 2})) continue;
                        std::printf("WAIST rows %s ", gname[gi]);
                        if (gi == 2) std::printf("third %d (0 = sewn edge)", row);
                        else std::printf("depth %+.2f..%+.2f m", -0.03f + 0.03f * row, 0.03f * row);
                        for (int di = 0; di < 3; ++di) {
                            auto it = cells.find({gi, row, di});
                            if (it == cells.end()) continue;
                            const auto& v = it->second.s;
                            std::printf(" | %s n %zu median %+.1f%% p95 %+.1f%%", dname[di], v.size(), 100.0f * pct(v, 0.5f), 100.0f * pct(v, 0.95f));
                        }
                        std::printf(" | over 10%%: %zu\n", over[{gi, row}]);
                    }
            }
            // Where the over-10% edges of the whole garment are: panel x direction.
            {
                std::map<std::pair<size_t, int>, size_t> n;
                size_t total = 0;
                for (const auto& c : C) {
                    if (strainOf(c) <= 0.10f) continue;
                    const Vec3 dF = F[c.p2] - F[c.p1];
                    const int dir = std::abs(dF.x) > 2.0f * std::abs(dF.y) ? 0 : std::abs(dF.y) > 2.0f * std::abs(dF.x) ? 1 : 2;
                    ++n[{g.sewn.vertexPanel[c.p1], dir}];
                    ++total;
                }
                std::printf("WAIST over-10%% edges %zu of %zu:", total, C.size());
                for (const auto& [k, v] : n) std::printf(" %s/%s %zu", g.pattern.panels[k.first].name.c_str(), k.second == 0 ? "girth" : k.second == 1 ? "vertical" : "diagonal", v);
                std::printf("\n");
            }
        }
        if (mirrorAudit) {
            // Left/right audit (diagnostic, not gated). Each vertex of side A is matched to the vertex of side B at the mirrored
            // pattern position (leg panels: mirrored within the panel boxes; hem bands: the same pattern coordinates; gusset and
            // waistband: mirrored within themselves, A = the +x pattern half); each A edge to the B edge between the matched
            // vertices. Equivalent locations only: no index-to-index comparison.
            const auto& F = g.sewn.flatMesh.vertices;
            const auto& P0 = g.sewn.placedMesh.vertices;
            std::vector<std::vector<uint32_t>> pv(8);
            for (uint32_t i = 0; i < F.size(); ++i) pv[g.sewn.vertexPanel[i]].push_back(i);
            auto box = [&](size_t pn, Vec2& lo, Vec2& hi) {
                lo = Vec2(1e9f); hi = Vec2(-1e9f);
                for (uint32_t i : pv[pn]) { lo = glm::min(lo, Vec2(F[i].x, F[i].y)); hi = glm::max(hi, Vec2(F[i].x, F[i].y)); }
            };
            std::map<uint64_t, size_t> conOf;
            auto key = [](uint32_t a, uint32_t b) { return (uint64_t(std::min(a, b)) << 32) | std::max(a, b); };
            for (size_t k = 0; k < C.size(); ++k) conOf[key(C[k].p1, C[k].p2)] = k;
            auto bodyDist = [&](const Vec3& p) { const BodyContact bc = collider.closest(p); return bc.found ? bc.signedDistance : 0.0f; };
            auto mirrorW = [](Vec3 p) { p.x = -p.x; return p; };
            auto pct = [](std::vector<float> v, float q) { if (v.empty()) return 0.0f; std::sort(v.begin(), v.end()); return v[static_cast<size_t>(q * (v.size() - 1))]; };
            auto mean = [](const std::vector<float>& v) { return v.empty() ? 0.0f : std::accumulate(v.begin(), v.end(), 0.0f) / static_cast<float>(v.size()); };
            struct Pair { size_t a, b; bool mirror; const char* name; };
            const Pair pairs[] = {{0, 1, true, "front_FL_vs_FR"}, {2, 3, true, "back_BL_vs_BR"}, {6, 7, false, "hem_band_L_vs_R"},
                                  {4, 4, true, "gusset_halves"}, {5, 5, true, "waistband_halves"}};
            for (const Pair& pr : pairs) {
                Vec2 loA, hiA, loB, hiB;
                box(pr.a, loA, hiA);
                box(pr.b, loB, hiB);
                const float mid = 0.5f * (loA.x + hiA.x);
                std::map<uint32_t, uint32_t> match;
                float worstMatch = 0.0f;
                size_t candidates = 0;
                for (uint32_t i : pv[pr.a]) {
                    if (pr.a == pr.b && F[i].x <= mid + 1e-4f) continue;
                    ++candidates;
                    const float tx = pr.mirror ? loB.x + (hiA.x - F[i].x) : loB.x + (F[i].x - loA.x), ty = loB.y + (F[i].y - loA.y);
                    float best = 1e9f;
                    uint32_t bi = 0;
                    for (uint32_t j : pv[pr.b]) { const float d = glm::length(Vec2(F[j].x - tx, F[j].y - ty)); if (d < best) { best = d; bi = j; } }
                    if (best < 0.001f) { match[i] = bi; worstMatch = std::max(worstMatch, best); }
                }
                // Edges.
                std::vector<float> restDiff, s0A, s0B, sA, sB, dS;
                size_t edgesA = 0, overA = 0, overB = 0;
                for (const auto& c : C) {
                    if (!match.count(c.p1) || !match.count(c.p2)) {
                        if (g.sewn.vertexPanel[c.p1] == pr.a && g.sewn.vertexPanel[c.p2] == pr.a && (pr.a != pr.b || (F[c.p1].x > mid + 1e-4f && F[c.p2].x > mid + 1e-4f))) ++edgesA;
                        continue;
                    }
                    ++edgesA;
                    const auto it = conOf.find(key(match[c.p1], match[c.p2]));
                    if (it == conOf.end()) continue;
                    const auto& d = C[it->second];
                    restDiff.push_back(std::abs(c.restLength - d.restLength));
                    s0A.push_back((glm::length(P0[c.p1] - P0[c.p2]) - c.restLength) / c.restLength);
                    s0B.push_back((glm::length(P0[d.p1] - P0[d.p2]) - d.restLength) / d.restLength);
                    const float a = std::max(0.0f, (glm::length(X[c.p1] - X[c.p2]) - c.restLength) / c.restLength);
                    const float b = std::max(0.0f, (glm::length(X[d.p1] - X[d.p2]) - d.restLength) / d.restLength);
                    sA.push_back(a); sB.push_back(b); dS.push_back(b - a);
                    overA += a > 0.10f; overB += b > 0.10f;
                }
                // Vertices: placement and fitted asymmetry (B mirrored into A's world side), body distance, and the body's own
                // asymmetry at the fitted A points (distance at p minus distance at the mirrored point).
                std::vector<float> place, fitAsym, dA, dB, bodyAsym;
                float xA = 0.0f, xB = 0.0f;
                for (const auto& [a, b] : match) {
                    place.push_back(glm::length(mirrorW(P0[b]) - P0[a]));
                    fitAsym.push_back(glm::length(mirrorW(X[b]) - X[a]));
                    dA.push_back(bodyDist(X[a])); dB.push_back(bodyDist(X[b]));
                    bodyAsym.push_back(bodyDist(X[a]) - bodyDist(mirrorW(X[a])));
                    xA += X[a].x; xB += X[b].x;
                }
                const float nm = static_cast<float>(std::max<size_t>(1, match.size()));
                std::printf("MIRROR %s: vertices matched %zu/%zu (worst %.2f mm) world x A %.3f B %.3f; edges matched %zu/%zu, rest length diff max %.2e m\n",
                            pr.name, match.size(), candidates, worstMatch * 1000.0f, xA / nm, xB / nm, sA.size(), edgesA, restDiff.empty() ? 0.0f : *std::max_element(restDiff.begin(), restDiff.end()));
                std::printf("MIRROR %s: placed strain p95 A %.3f B %.3f (mean %.4f / %.4f); fitted strain p95 A %.3f B %.3f mean %.4f / %.4f; >10%% A %zu B %zu; "
                            "B-A mean %.4f p05 %.3f p95 %.3f\n", pr.name, pct(s0A, 0.95f), pct(s0B, 0.95f), mean(s0A), mean(s0B), pct(sA, 0.95f), pct(sB, 0.95f), mean(sA), mean(sB),
                            overA, overB, mean(dS), pct(dS, 0.05f), pct(dS, 0.95f));
                std::printf("MIRROR %s: placement asymmetry p50 %.2f p95 %.2f max %.2f mm; fitted asymmetry p50 %.1f p95 %.1f mm; body distance A p50 %.1f p90 %.1f, "
                            "B p50 %.1f p90 %.1f mm; body asymmetry at A points (d(p)-d(mirror p)) mean %.1f p05 %.1f p95 %.1f mm\n", pr.name, pct(place, 0.5f) * 1000.0f,
                            pct(place, 0.95f) * 1000.0f, place.empty() ? 0.0f : *std::max_element(place.begin(), place.end()) * 1000.0f, pct(fitAsym, 0.5f) * 1000.0f,
                            pct(fitAsym, 0.95f) * 1000.0f, pct(dA, 0.5f) * 1000.0f, pct(dA, 0.9f) * 1000.0f, pct(dB, 0.5f) * 1000.0f, pct(dB, 0.9f) * 1000.0f,
                            mean(bodyAsym) * 1000.0f, pct(bodyAsym, 0.05f) * 1000.0f, pct(bodyAsym, 0.95f) * 1000.0f);
                // Fitted stretch by row of the A pattern (bands of 2 cm from the top of the panel box) for the leg panels and hem bands.
                if (pr.a != pr.b) {
                    std::map<int, std::pair<std::vector<float>, std::vector<float>>> rows;
                    size_t k = 0;
                    for (const auto& c : C) {
                        if (!match.count(c.p1) || !match.count(c.p2)) continue;
                        if (conOf.find(key(match[c.p1], match[c.p2])) == conOf.end()) continue;
                        const int row = static_cast<int>((hiA.y - 0.5f * (F[c.p1].y + F[c.p2].y)) / (pr.a >= 6 ? 0.005f : 0.02f));
                        rows[row].first.push_back(sA[k]); rows[row].second.push_back(sB[k]);
                        ++k;
                    }
                    for (auto& [row, v] : rows)
                        std::printf("MIRROR_ROW %s row %d (%.3f m below the top) n %zu fitted p95 A %.3f B %.3f mean %.3f / %.3f\n", pr.name, row,
                                    row * (pr.a >= 6 ? 0.005f : 0.02f), v.first.size(), pct(v.first, 0.95f), pct(v.second, 0.95f), mean(v.first), mean(v.second));
                }
            }
            // Triangle orientation per panel against the body normal, placed and fitted.
            {
                const auto& I = g.sewn.placedMesh.indices;
                std::vector<int> inward0(8, 0), inward(8, 0), total(8, 0);
                for (size_t t = 0; t + 2 < I.size(); t += 3) {
                    const uint32_t pn = g.sewn.vertexPanel[I[t]];
                    ++total[pn];
                    for (int pass = 0; pass < 2; ++pass) {
                        const auto& V = pass ? X : P0;
                        const Vec3 c = (V[I[t]] + V[I[t + 1]] + V[I[t + 2]]) / 3.0f, n = glm::cross(V[I[t + 1]] - V[I[t]], V[I[t + 2]] - V[I[t]]);
                        const BodyContact bc = collider.closest(c);
                        if (bc.found && glm::dot(n, bc.normal) < 0.0f) ++(pass ? inward : inward0)[pn];
                    }
                }
                std::printf("MIRROR triangles facing the body (placed / fitted):");
                for (size_t pn = 0; pn < 8; ++pn) std::printf(" %s %d/%d/%d", g.pattern.panels[pn].name.c_str(), inward0[pn], inward[pn], total[pn]);
                std::printf("\n");
            }
            // Hem circumference: rest, placed and fitted length of each hem band's lower (sewn) and upper (free) edge.
            for (const char* side : {"Left", "Right"}) {
                float rest[2] = {0, 0}, placed[2] = {0, 0}, fittedLen[2] = {0, 0}, yMean = 0.0f;
                size_t yn = 0;
                for (int e = 0; e < 3; ++e) {
                    const std::string name = std::string("Hem Band ") + side + (e == 0 ? " Front" : e == 1 ? " Back" : " Edge");
                    for (auto& [kk, nm] : g.sewn.edgeNames) {
                        if (nm != name) continue;
                        const auto& v = g.sewn.edgeVertices.at(kk);
                        const int slot = e < 2 ? 0 : 1;
                        for (size_t q = 1; q < v.size(); ++q) {
                            rest[slot] += glm::length(F[v[q]] - F[v[q - 1]]);
                            placed[slot] += glm::length(P0[v[q]] - P0[v[q - 1]]);
                            fittedLen[slot] += glm::length(X[v[q]] - X[v[q - 1]]);
                        }
                        if (e < 2) for (uint32_t q : v) { yMean += X[q].y; ++yn; }
                    }
                }
                std::printf("MIRROR hem %s: lower edge rest %.4f placed %.4f fitted %.4f m (%+.1f%%); upper edge rest %.4f placed %.4f fitted %.4f m (%+.1f%%); hem y %.3f\n",
                            side, rest[0], placed[0], fittedLen[0], 100.0f * (fittedLen[0] / rest[0] - 1.0f), rest[1], placed[1], fittedLen[1],
                            100.0f * (fittedLen[1] / rest[1] - 1.0f), yMean / static_cast<float>(std::max<size_t>(1, yn)));
            }
            // The posed body: leg cross-sections (convex hull perimeter in x-z, centre) at the hem height and higher on the thigh,
            // per side; the same in the rest (bind) pose.
            {
                MotionController m;
                m.initialize(body.renderMesh, body.rig);
                holdFitPose(m, g.fitPoseClip, fitPose);
                GarmentMesh posed;
                m.deformMesh(body.renderMesh, posed);
                // Exact plane sections (as BodyLandmarks: every triangle edge crossing the plane), leg segments of each side.
                const auto& seg = body.rig.vertexSegment;
                auto legTri = [&](uint32_t v, bool left) {
                    const int s = seg[v];
                    return left ? (s == kLeftHip || s == kLeftKnee || s == kPelvis) : (s == kRightHip || s == kRightKnee || s == kPelvis);
                };
                const auto& Idx = body.renderMesh.indices;
                for (int pose = 0; pose < 2; ++pose) {
                    const auto& V = pose ? body.renderMesh.vertices : posed.vertices;
                    for (float y : {L.crotchY - 0.17f, L.crotchY - 0.13f, L.crotchY - 0.09f, L.crotchY - 0.05f, L.crotchY - 0.02f}) {
                        float girth[2], cxs[2], czs[2];
                        for (int side = 0; side < 2; ++side) {
                            std::vector<Vec2> pts;
                            for (size_t t = 0; t + 2 < Idx.size(); t += 3) {
                                const uint32_t id[3] = {Idx[t], Idx[t + 1], Idx[t + 2]};
                                bool ok = true;
                                for (uint32_t v : id) ok = ok && legTri(v, side == 0) && (side == 0 ? V[v].x > -0.005f : V[v].x < 0.005f);
                                if (!ok) continue;
                                for (int k = 0; k < 3; ++k) {
                                    const Vec3& a = V[id[k]];
                                    const Vec3& b = V[id[(k + 1) % 3]];
                                    if ((a.y - y) * (b.y - y) > 0.0f || a.y == b.y) continue;
                                    const Vec3 q = a + (b - a) * ((y - a.y) / (b.y - a.y));
                                    pts.push_back(Vec2(q.x, q.z));
                                }
                            }
                            Vec2 c(0.0f);
                            for (const Vec2& p : pts) c += p;
                            if (!pts.empty()) c /= static_cast<float>(pts.size());
                            girth[side] = convexHullPerimeter(pts);
                            cxs[side] = c.x; czs[side] = c.y;
                        }
                        std::printf("MIRROR body %s y %.3f: left (+x) leg girth %.4f m centre (%.3f %.3f); right (-x) %.4f m centre (%.3f %.3f); right-left %+.1f mm\n",
                                    pose ? "bind " : "posed", y, girth[0], cxs[0], czs[0], girth[1], cxs[1], czs[1], (girth[1] - girth[0]) * 1000.0f);
                    }
                }
                std::printf("MIRROR landmark leftLeg girth (used for both legs by TrouserGarments::block) at y %.3f: %.4f m\n", L.crotchY - 0.05f, L.leftLeg.girthAt(L.crotchY - 0.05f));
            }
        }
        float hemY = 0.0f, hemMin = 1e9f, hemMax = -1e9f;
        size_t hemN = 0;
        for (const char* name : {"Hem Band Left Front", "Hem Band Left Back", "Hem Band Right Front", "Hem Band Right Back"})
            for (uint32_t v : g.sewn.verticesOfEdgeNamed(name)) { hemY += X[v].y; hemMin = std::min(hemMin, X[v].y); hemMax = std::max(hemMax, X[v].y); ++hemN; }
        hemY /= static_cast<float>(std::max<size_t>(hemN, 1));
        float bandY = 0.0f;
        for (const auto& a : fitted.attachments()) bandY += X[a.particle].y;
        bandY /= static_cast<float>(std::max<size_t>(1, fitted.attachments().size()));
        std::printf("fitted: hem y mean %.3f (min %.3f, max %.3f), waistband attachments y %.3f (pattern waist %.3f + band %.3f)\n", hemY, hemMin, hemMax, bandY,
                    L.waistBandY - base.trouser.waistDrop, base.trouser.waistbandHeight);
        std::printf("METRIC fit_summary garment=boxer_briefs leg_p90_mm=%.1f leg_max_mm=%.1f hem_band_p90_mm=%.1f gusset_median_mm=%.1f band_p90_mm=%.1f fit_stretch_p95=%.4f\n",
                    legP90 * 1000.0f, legMax * 1000.0f, hemP90 * 1000.0f, gussetMedian * 1000.0f, bandP90 * 1000.0f, fit.strain.p95);
        CLO3D_CHECK(std::abs(bandY - (L.waistBandY - base.trouser.waistDrop + base.trouser.waistbandHeight)) < 0.02f);
        CLO3D_CHECK(hemY < L.crotchY - 0.05f);            // the legs reach down the thigh
        CLO3D_CHECK(hemMax - hemMin < 0.06f);             // a roughly level hem, not twisted
    }
    CLO3D_CHECK(fit.finite && fit.attachments > 0);
    CLO3D_CHECK(fit.maxSeamGap < 0.004f);
    CLO3D_CHECK(fit.penetration.penetrating == 0);
    CLO3D_CHECK(gussetMedian < 0.020f);   // in contact with the crotch (cloth offset 8 mm)
    CLO3D_CHECK(bandP90 < 0.020f);        // elastic waistband on the body
    CLO3D_CHECK(legP90 < 0.030f);         // leg panels on the thighs, not floating (unchanged criterion)
    CLO3D_CHECK(hemP90 < 0.030f);         // the same criterion at the hem bands, where the old construction's flap was
    CLO3D_CHECK(fit.strain.p95 < 0.10f);  // the general fit gate (10%)
    CLO3D_CHECK(!g.details.empty() && g.details.anchorsMissed == 0);

    // Body friction reference (2026-11-21, BOXER_BRIEFS_IMPLEMENTATION_AND_VALIDATION.md section 14). The legacy reference
    // (DeformableBodyCollider substep friction reference off) sees the body move backwards by 7/8 of each frame's motion on
    // the first substep and drags contact cloth against the motion (GARMENT_BODY_FRICTION_ROLLOUT.md). The boxer briefs are in
    // contact almost everywhere, so they must use the corrected reference. Check on the fitted garment: the body translates
    // rigidly (0.5 m/s sideways for 0.5 s, then held 0.5 s). The exact answer is that the garment moves with it: zero net slip
    // of the cloth relative to the body and no added stretch. The legacy reference leaves the cloth behind.
    if (argc <= 1) {
        CLO3D_CHECK(g.sim.bodyFrictionSubstepReference);
        MotionController mc;
        mc.initialize(body.renderMesh, body.rig);
        holdFitPose(mc, g.fitPoseClip, nullptr);
        GarmentMesh posed = body.renderMesh;
        mc.deformMesh(body.renderMesh, posed);
        struct Slip { float mean = 0.0f, p95 = 0.0f, stretchP95 = 0.0f, movingMean = 0.0f, movingP95 = 0.0f; };
        // Control: the same 60 frames on a still body (the fitted state keeps settling a little; that drift is not slip).
        std::vector<Vec3> still30, still60;
        {
            DeformableBodyCollider still;
            CLO3D_CHECK(buildBodyCollider(still, body, true));
            still.update(posed.vertices);
            still.snapToCurrent();
            GarmentSimulation sim;
            sim.copyStateFrom(fitted, still);
            sim.setSubsteps(8);
            for (int f = 0; f < 60; ++f) {
                still.update(posed.vertices);
                sim.step(1.0f / 60.0f, false);
                if (f == 29) still30 = sim.solver().positions;
            }
            still60 = sim.solver().positions;
        }
        auto stats = [&](const GarmentSimulation& sim, const std::vector<Vec3>& control, const Vec3& offset, float& mean, float& p95) {
            std::vector<float> slip;
            for (size_t i = 0; i < control.size(); ++i)
                if (sim.solver().invMass[i] > 0.0f) slip.push_back(glm::length(sim.solver().positions[i] - offset - control[i]));
            mean = std::accumulate(slip.begin(), slip.end(), 0.0f) / static_cast<float>(std::max<size_t>(slip.size(), 1));
            const size_t q = static_cast<size_t>(0.95 * (slip.size() - 1));
            std::nth_element(slip.begin(), slip.begin() + q, slip.end());
            p95 = slip[q];
        };
        auto translate = [&](bool corrected) {
            DeformableBodyCollider moving;
            CLO3D_CHECK(buildBodyCollider(moving, body, true));
            moving.update(posed.vertices);
            moving.snapToCurrent();
            GarmentSimulation sim;
            sim.copyStateFrom(fitted, moving);
            sim.setSubsteps(8);
            moving.setSubstepFrictionReference(corrected);   // after copyStateFrom: its hook installation may turn it on
            const float dt = 1.0f / 60.0f;
            const Vec3 velocity(0.5f, 0.0f, 0.0f);
            Vec3 offset(0.0f);
            std::vector<Vec3> shifted = posed.vertices;
            Slip s;
            for (int f = 0; f < 60; ++f) {
                if (f < 30) offset += velocity * dt;
                for (size_t i = 0; i < shifted.size(); ++i) shifted[i] = posed.vertices[i] + offset;
                moving.update(shifted);
                sim.step(dt, false);
                if (f == 29) stats(sim, still30, offset, s.movingMean, s.movingP95);   // at the end of the motion
            }
            stats(sim, still60, offset, s.mean, s.p95);   // after the hold
            s.stretchP95 = sim.strain().p95;
            return s;
        };
        const Slip legacy = translate(false), corrected = translate(true);
        std::printf("METRIC friction_reference_translation garment=boxer_briefs translation_mm=250 (slip relative to the still-body control) "
                    "legacy_moving_slip_mean_mm=%.2f legacy_moving_slip_p95_mm=%.2f legacy_slip_mean_mm=%.2f legacy_slip_p95_mm=%.2f legacy_stretch_p95=%.4f "
                    "corrected_moving_slip_mean_mm=%.2f corrected_moving_slip_p95_mm=%.2f corrected_slip_mean_mm=%.2f corrected_slip_p95_mm=%.2f corrected_stretch_p95=%.4f fitted_stretch_p95=%.4f\n",
                    legacy.movingMean * 1000.0f, legacy.movingP95 * 1000.0f, legacy.mean * 1000.0f, legacy.p95 * 1000.0f, legacy.stretchP95,
                    corrected.movingMean * 1000.0f, corrected.movingP95 * 1000.0f, corrected.mean * 1000.0f, corrected.p95 * 1000.0f, corrected.stretchP95, fit.strain.p95);
        // Measured 2026-11-21: lag at the end of the motion, mean 5.66 mm legacy vs 1.90 mm corrected (p95 13.8 vs 6.8 mm).
        CLO3D_CHECK(corrected.movingMean < 0.5f * legacy.movingMean);   // the defect: the legacy reference drags the garment behind the body
        CLO3D_CHECK(corrected.movingMean < 0.003f);                     // corrected: the garment travels with the body
        CLO3D_CHECK(corrected.stretchP95 < fit.strain.p95 + 0.01f);     // and a rigid motion adds no stretch
    }
    std::puts("PASS: boxer briefs garment");
    return 0;
}
