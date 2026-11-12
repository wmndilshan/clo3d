// Briefs (BRIEFS_IMPLEMENTATION_AND_VALIDATION.md): pattern geometry (six panels, counter-clockwise, simple outlines,
// seam-length compatibility), sewn topology (15 seams, 1:1 sewing, triangle quality, exactly three open boundary loops
// after sewing: waist and two leg openings), determinism, parameter variations, invalid input, and the fit on the SMPL
// body in the trouser fitting pose (seams closed, no penetration, gusset and leg bindings on the body, fitted stretch).
//
// usage: test_briefs_garment [key=value ...]  (style overrides for diagnostics; the registered test uses none)
#include "MotionClothHarness.h"
#include "fitting/BriefsGarments.h"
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
    for (size_t i = 0; i < pts.size(); ++i) {
        const Vec2& u = pts[i];
        const Vec2& w = pts[(i + 1) % pts.size()];
        a += u.x * w.y - w.x * u.y;
    }
    return 0.5f * a;
}

// Proper crossings between non-adjacent outline segments (a simple polygon has none).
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

struct Construction { size_t particles = 0, triangles = 0, loops = 0; float minAngleDeg = 180.0f, minArea = 1.0f; };

static Construction checkConstruction(const char* tag, const BriefsBlock& b, const AvatarGarment& g) {
    Construction out;
    CLO3D_CHECK(g.pattern.panels.size() == 6 && g.pattern.seams.size() == 15);
    for (const Panel& p : g.pattern.panels) {
        const float area = signedArea(p);
        const int crossings = selfIntersections(p);
        std::printf("%s panel %-18s area %.4f m^2 edges %zu self-intersections %d\n", tag, p.name.c_str(), area, p.semanticEdges.size(), crossings);
        CLO3D_CHECK(area > 1e-4f);   // counter-clockwise, non-degenerate
        CLO3D_CHECK(crossings == 0);
        for (size_t e = 0; e < p.semanticEdges.size(); ++e) {
            const auto& c0 = *p.semanticEdges[e].curve;
            const auto& c1 = *p.semanticEdges[(e + 1) % p.semanticEdges.size()].curve;
            CLO3D_CHECK(glm::length(c0.evaluate(1.0f) - c1.evaluate(0.0f)) < 1e-5f);   // edges chain end to start
        }
    }
    const SewnGarment& s = g.sewn;
    for (const auto& w : s.warnings) std::printf("%s warning: %s\n", tag, w.c_str());
    CLO3D_CHECK(s.warnings.empty());
    CLO3D_CHECK(s.seamsBuilt == 15);
    CLO3D_CHECK(s.missingBoundarySegments == 0);
    auto panelIndex = [&](PanelId id) { for (size_t i = 0; i < g.pattern.panels.size(); ++i) if (g.pattern.panels[i].id == id) return i; return size_t(99); };
    for (const Seam& seam : g.pattern.seams) {
        const auto& A = s.edgeVertices.at({panelIndex(seam.panelA), seam.edgeA.value});
        const auto& B = s.edgeVertices.at({panelIndex(seam.panelB), seam.edgeB.value});
        const float la = polyLength(s, A), lb = polyLength(s, B);
        std::printf("%s seam %2llu %-22s <-> %-22s %zu/%zu samples, %.4f / %.4f m\n", tag, (unsigned long long)seam.id.value,
                    s.edgeNames.at({panelIndex(seam.panelA), seam.edgeA.value}).c_str(),
                    s.edgeNames.at({panelIndex(seam.panelB), seam.edgeB.value}).c_str(), A.size(), B.size(), la, lb);
        CLO3D_CHECK(A.size() == B.size());
        CLO3D_CHECK(std::abs(la - lb) < 0.001f);
    }
    // Triangle quality in the flat pattern (rest state): no zero-area or needle triangles.
    const auto& V = s.flatMesh.vertices;
    const auto& I = s.flatMesh.indices;
    for (size_t t = 0; t + 2 < I.size(); t += 3) {
        const Vec3 a = V[I[t]], bb = V[I[t + 1]], c = V[I[t + 2]];
        out.minArea = std::min(out.minArea, 0.5f * glm::length(glm::cross(bb - a, c - a)));
        for (int k = 0; k < 3; ++k) {
            const Vec3 p = V[I[t + k]], u = V[I[t + (k + 1) % 3]] - p, w = V[I[t + (k + 2) % 3]] - p;
            const float cosA = glm::dot(u, w) / std::max(1e-12f, glm::length(u) * glm::length(w));
            out.minAngleDeg = std::min(out.minAngleDeg, std::acos(std::clamp(cosA, -1.0f, 1.0f)) * 57.29578f);
        }
    }
    // Open boundary after sewing: merge sewn vertices, then count edges used by one triangle and the loops they form.
    std::vector<uint32_t> root(V.size());
    std::iota(root.begin(), root.end(), 0u);
    std::function<uint32_t(uint32_t)> find = [&](uint32_t x) { while (root[x] != x) x = root[x] = root[root[x]]; return x; };
    for (const auto& sp : s.sewing) root[find(sp.a)] = find(sp.b);
    std::map<std::pair<uint32_t, uint32_t>, int> edgeUse;
    for (size_t t = 0; t + 2 < I.size(); t += 3)
        for (int k = 0; k < 3; ++k) {
            uint32_t a = find(I[t + k]), c = find(I[t + (k + 1) % 3]);
            if (a == c) continue;
            edgeUse[{std::min(a, c), std::max(a, c)}]++;
        }
    std::set<uint32_t> openEdgeVerts;   // merged vertices on the intended open edges
    for (const char* name : {"Waistband Top", "Leg Binding Left Top", "Leg Binding Right Top"})
        for (uint32_t v : s.verticesOfEdgeNamed(name)) openEdgeVerts.insert(find(v));
    std::map<uint32_t, std::vector<uint32_t>> adj;
    size_t boundaryEdges = 0, unintended = 0, overused = 0;
    for (const auto& [e, n] : edgeUse) {
        if (n > 2) {
            ++overused;
            std::printf("%s non-manifold edge used %d times: panel %u (%.3f %.3f) - panel %u (%.3f %.3f)\n", tag, n, s.vertexPanel[e.first],
                        V[e.first].x, V[e.first].y, s.vertexPanel[e.second], V[e.second].x, V[e.second].y);
        }
        if (n != 1) continue;
        ++boundaryEdges;
        if (!openEdgeVerts.count(e.first) || !openEdgeVerts.count(e.second)) ++unintended;
        adj[e.first].push_back(e.second);
        adj[e.second].push_back(e.first);
    }
    std::set<uint32_t> seen;
    for (const auto& [v, nb] : adj) {
        if (seen.count(v)) continue;
        ++out.loops;
        std::vector<uint32_t> stack{v};
        while (!stack.empty()) { const uint32_t x = stack.back(); stack.pop_back(); if (!seen.insert(x).second) continue; for (uint32_t y : adj[x]) stack.push_back(y); }
    }
    out.particles = V.size();
    out.triangles = I.size() / 3;
    float gap0 = 0.0f;
    for (const auto& sp : s.sewing) gap0 = std::max(gap0, glm::length(s.placedMesh.vertices[sp.a] - s.placedMesh.vertices[sp.b]));
    std::printf("%s particles %zu triangles %zu sewing pairs %zu min triangle angle %.1f deg min area %.2e m^2 open boundary edges %zu "
                "(unintended %zu, non-manifold %zu) loops %zu initial max seam gap %.1f mm\n", tag, out.particles, out.triangles,
                s.sewing.size(), out.minAngleDeg, out.minArea, boundaryEdges, unintended, overused, out.loops, gap0 * 1000.0f);
    CLO3D_CHECK(out.minAngleDeg > 10.0f && out.minArea > 1e-6f);
    CLO3D_CHECK(unintended == 0 && overused == 0);
    CLO3D_CHECK(out.loops == 3);   // waist and two leg openings: no holes
    std::printf("%s block: waist girth %.3f m, side seam %.3f, front %.3f, gusset %.3f (%.3f/%.3f/%.3f wide), back %.3f, leg opening %.3f m\n",
                tag, b.waistGirth(), b.sideSeam, b.frontLength, b.gussetLength, 2 * b.gussetFrontHalf, 2 * b.gussetMidHalf, 2 * b.gussetBackHalf,
                b.backLength, BriefsPatternGenerator::legOpeningLength(b));
    return out;
}

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    const CharacterAsset body = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
    CLO3D_CHECK(body.ok && body.rig.hasPoseCorrectives());
    const BodyLandmarks& L = body.landmarks;
    std::printf("body: crotchY %.3f waistBandY %.3f hip joint y %.3f x %.3f hip girth %.3f midline samples %zu\n", L.crotchY, L.waistBandY,
                L.leftHip.y, L.leftHip.x, L.hipGirth, L.midFrontZ.size());
    CLO3D_CHECK(!L.midFrontZ.empty() && L.midFrontZ.size() == L.midBackZ.size());
    {
        // Seat below the crotch line (diagnostic): lowest pelvis-segment vertex behind the crotch, by distance from the midline.
        for (float x0 : {0.0f, 0.03f, 0.06f, 0.09f}) {
            float lowY = 1e9f, lowZ = 0.0f;
            for (size_t i = 0; i < body.renderMesh.vertices.size(); ++i) {
                const Vec3& p = body.renderMesh.vertices[i];
                if (body.rig.vertexSegment[i] != kPelvis || std::abs(std::abs(p.x) - x0) > 0.015f || p.z > 0.0f) continue;
                if (p.y < lowY) { lowY = p.y; lowZ = p.z; }
            }
            std::printf("seat: |x| ~ %.2f lowest pelvis vertex behind the crotch y %.3f z %.3f\n", x0, lowY, lowZ);
        }
    }
    for (float y = L.waistBandY; y >= L.crotchY - 1e-4f; y -= 0.02f)
        std::printf("  midline y %.3f front z %.3f back z %.3f | trunk girth %.3f cz %.3f halfZ %.3f halfX %.3f\n", y, L.midlineFrontZ(y),
                    L.midlineBackZ(y), L.trunk.girthAt(y), L.trunk.sample(L.trunk.cz, y), L.trunk.sample(L.trunk.halfZ, y), L.trunk.sample(L.trunk.halfX, y));

    // Diagnostic overrides.
    BriefsStyle base = BriefsStyle::briefs();
    int fitSteps = -1;   // diagnostic: FitSettings::maxSteps override
    std::string dumpPath;   // diagnostic: CSV of fitted edges (midpoint, stretch, panel, pattern direction)
    for (int a = 1; a < argc; ++a) {
        const std::string kv = argv[a];
        const size_t eq = kv.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = kv.substr(0, eq);
        if (key == "dump") { dumpPath = kv.substr(eq + 1); continue; }
        const float v = std::stof(kv.substr(eq + 1));
        std::map<std::string, float*> keys = {{"waistDrop", &base.waistDrop}, {"waistEase", &base.waistEase}, {"hipEase", &base.hipEase},
            {"sideSeam", &base.sideSeam}, {"backOffset", &base.backOffset}, {"riseEase", &base.riseEase}, {"backRiseEase", &base.backRiseEase}, {"gussetLength", &base.gussetLength},
            {"gussetFrontWidth", &base.gussetFrontWidth}, {"gussetMidWidth", &base.gussetMidWidth}, {"gussetBackWidth", &base.gussetBackWidth},
            {"gussetFrontReach", &base.gussetFrontReach}, {"frontScoop", &base.frontScoop}, {"backFullness", &base.backFullness},
            {"waistbandHeight", &base.waistbandHeight}, {"bindingHeight", &base.bindingHeight}, {"clearance", &base.clearance}};
        if (key == "bindLegOpenings") { base.bindLegOpenings = v != 0.0f; continue; }
        if (key == "bindBandAtStart") { base.bindBandAtStart = v != 0.0f; continue; }
        if (key == "bandOnBody") { base.bandOnBody = v != 0.0f; continue; }
        if (key == "fitSteps") { fitSteps = static_cast<int>(v); continue; }
        if (!keys.count(key)) { std::printf("unknown style key %s\n", key.c_str()); return 2; }
        *keys[key] = v;
        std::printf("STYLE %s=%.4f\n", key.c_str(), v);
    }

    // Invalid geometry: an empty width profile gives zero-width panels, which must be detectable (not silently fixed).
    {
        BriefsBlock bad;
        const Garment g = BriefsPatternGenerator::generate(bad);
        CLO3D_CHECK(g.panels.size() == 6);
        CLO3D_CHECK(std::abs(signedArea(g.panels[3])) < 1e-6f);   // waistband of zero length
        const auto problems = BriefsPatternGenerator::validate(bad);
        for (const auto& p : problems) std::printf("invalid block detected: %s\n", p.c_str());
        CLO3D_CHECK(!problems.empty());
    }

    // Default construction, determinism, and parameter variations (each must build cleanly).
    const AvatarGarment g = BriefsGarments::build(L, base);
    const BriefsBlock b = BriefsGarments::block(L, base);
    CLO3D_CHECK(BriefsPatternGenerator::validate(b).empty());
    const Construction con = checkConstruction("briefs", b, g);
    {
        const AvatarGarment again = BriefsGarments::build(L, base);
        CLO3D_CHECK(again.sewn.flatMesh.vertices.size() == g.sewn.flatMesh.vertices.size());
        CLO3D_CHECK(again.sewn.flatMesh.indices == g.sewn.flatMesh.indices);
        float diff = 0.0f;
        for (size_t i = 0; i < g.sewn.placedMesh.vertices.size(); ++i)
            diff = std::max(diff, glm::length(again.sewn.placedMesh.vertices[i] - g.sewn.placedMesh.vertices[i]));
        std::printf("determinism: max placed-vertex difference %.3g m\n", diff);
        CLO3D_CHECK(diff == 0.0f);
        // Fingerprint of the built garment (FNV-1a over flat and placed vertices, placed normals, indices and sewing pairs): identical
        // across refactors of the construction code that must not change the briefs.
        uint64_t h = 1469598103934665603ull;
        auto mix = [&](const void* p, size_t n) { const auto* c = static_cast<const unsigned char*>(p); for (size_t i = 0; i < n; ++i) { h ^= c[i]; h *= 1099511628211ull; } };
        for (const auto* m : {&g.sewn.flatMesh, &g.sewn.placedMesh}) { mix(m->vertices.data(), m->vertices.size() * sizeof(Vec3)); mix(m->indices.data(), m->indices.size() * sizeof(uint32_t)); }
        mix(g.sewn.placedMesh.normals.data(), g.sewn.placedMesh.normals.size() * sizeof(Vec3));
        for (const auto& sp : g.sewn.sewing) { mix(&sp.a, sizeof(sp.a)); mix(&sp.b, sizeof(sp.b)); mix(&sp.seam, sizeof(sp.seam)); }
        std::printf("METRIC briefs_fingerprint fnv1a=%016llx\n", static_cast<unsigned long long>(h));
    }
    struct Variant { const char* tag; BriefsStyle st; };
    std::vector<Variant> variants;
    { BriefsStyle s = base; s.gussetFrontWidth = 0.06f; s.gussetMidWidth = 0.05f; s.gussetBackWidth = 0.08f; variants.push_back({"narrow_gusset", s}); }
    { BriefsStyle s = base; s.gussetFrontWidth = 0.09f; s.gussetMidWidth = 0.08f; s.gussetBackWidth = 0.11f; s.gussetLength = base.gussetLength + 0.03f; variants.push_back({"wide_long_gusset", s}); }
    { BriefsStyle s = base; s.waistDrop = 0.03f; s.sideSeam = 0.09f; variants.push_back({"higher_rise", s}); }
    { BriefsStyle s = base; s.frontScoop = 0.6f; s.backFullness = 0.3f; variants.push_back({"less_coverage", s}); }
    { BriefsStyle s = base; s.waistEase = base.waistEase + 0.04f; s.hipEase = base.hipEase + 0.04f; variants.push_back({"positive_ease", s}); }
    for (const Variant& v : variants) {
        CLO3D_CHECK(BriefsPatternGenerator::validate(BriefsGarments::block(L, v.st)).empty());
        const AvatarGarment gv = BriefsGarments::build(L, v.st);
        checkConstruction(v.tag, BriefsGarments::block(L, v.st), gv);
    }
    // Pattern parameters reach the pattern: a wider gusset gives a longer gusset front seam; more waist ease a longer waist.
    {
        const BriefsBlock wide = BriefsGarments::block(L, variants[1].st), eased = BriefsGarments::block(L, variants[4].st);
        CLO3D_CHECK(wide.gussetFrontHalf > b.gussetFrontHalf && wide.gussetLength > b.gussetLength);
        CLO3D_CHECK(eased.waistGirth() > b.waistGirth());
    }
    // Sizing: pattern waist = body girth at the pattern waist x (1 + waist ease) + collision allowance.
    {
        const float waistY = L.waistBandY - base.waistDrop;
        const float allowance = 2.0f * 3.14159265f * base.collisionOffset;
        const float expect = L.trunk.girthAt(waistY) * (1.0f + base.waistEase) + allowance;
        std::printf("waist: body %.3f m, pattern %.3f m (expected %.3f), wearing ease %.1f%%\n", L.trunk.girthAt(waistY), b.waistGirth(), expect,
                    100.0f * ((b.waistGirth() - allowance) / L.trunk.girthAt(waistY) - 1.0f));
        CLO3D_CHECK(std::abs(b.waistGirth() - expect) < 0.005f);
        const BriefsGarments::CentrePath path = BriefsGarments::centrePath(L, waistY, base.collisionOffset);
        std::printf("centre path at the collision offset: total %.3f m (front end %.3f, crotch %.3f, back start %.3f); pattern %.3f m\n", path.total,
                    path.frontEnd, path.crotch, path.backStart, b.frontLength + b.gussetLength + b.backLength);
    }

    // Fit on the body in the trouser fitting pose.
    DeformableBodyCollider collider;
    CLO3D_CHECK(buildBodyCollider(collider, body, true));
    CLO3D_CHECK(g.fitPoseClip == MotionController::kTrouserFitClip);
    poseCollider(body, collider, g.fitPoseClip);
    float posedCrotchY = 1e9f;   // crotch in the fitting pose: lowest pelvis vertex within 2.5 cm of the midline
    {
        MotionController m;
        m.initialize(body.renderMesh, body.rig);
        m.holdClipPose(g.fitPoseClip);
        GarmentMesh posed;
        m.deformMesh(body.renderMesh, posed);
        for (size_t i = 0; i < posed.vertices.size(); ++i)
            if (body.rig.vertexSegment[i] == kPelvis && std::abs(posed.vertices[i].x) < 0.025f) posedCrotchY = std::min(posedCrotchY, posed.vertices[i].y);
        std::printf("fitting-pose crotch y %.3f (bind pose %.3f)\n", posedCrotchY, L.crotchY);
    }
    {
        // Placement before setup: particles inside the posed body per panel (marched out by setupSewn).
        std::vector<int> inside(6, 0), total(6, 0);
        float worst = 0.0f;
        for (size_t i = 0; i < g.sewn.placedMesh.vertices.size(); ++i) {
            const BodyContact bc = collider.closest(g.sewn.placedMesh.vertices[i]);
            const size_t pn = g.sewn.vertexPanel[i];
            ++total[pn];
            if (bc.found && bc.signedDistance < 0.0f) { ++inside[pn]; worst = std::max(worst, -bc.signedDistance); }
        }
        std::printf("placement inside the body per panel:");
        for (size_t pn = 0; pn < 6; ++pn) std::printf(" %s %d/%d", g.pattern.panels[pn].name.c_str(), inside[pn], total[pn]);
        std::printf(" (deepest %.1f mm)\n", worst * 1000.0f);
    }
    GarmentSimulation fitted;
    CLO3D_CHECK(fitted.setupSewn(g.sewn, collider, g.sim));
    FitSettings fs = g.fit;
    if (fitSteps > 0) fs.maxSteps = fitSteps;
    const FitReport fit = fitted.fit(fs);
    std::printf("METRIC fit garment=briefs steps=%d converged=%d finite=%d initial_penetrations=%zu attachments=%zu seam_gap_max_mm=%.3f "
                "stretch_p95=%.4f stretch_max=%.4f stretch_mean=%.4f penetrating=%zu/%zu max_depth_mm=%.2f fit_ms=%.0f\n", fit.steps, fit.converged,
                fit.finite, fit.initialPenetrationsResolved, fit.attachments, fit.maxSeamGap * 1000.0f, fit.strain.p95, fit.strain.max, fit.strain.mean,
                fit.penetration.penetrating, fit.penetration.particles, fit.penetration.maxDepth * 1000.0f, fit.milliseconds);
    // Per panel: fitted stretch p95 over the panel's edges, and the distance of its particles to the body (offset 8 mm).
    {
        const auto& C = fitted.solver().distanceConstraints;
        const auto& X = fitted.solver().positions;
        std::vector<std::vector<float>> st(6), dist(6);
        float gussetMedian = 1.0f, bindingP90 = 0.0f, bandP90 = 1.0f;
        std::vector<float> across(6, 0.0f), alongP(6, 0.0f);   // mean stretch of edges nearer the pattern x / y direction
        std::vector<int> nAcross(6, 0), nAlong(6, 0);
        for (const auto& c : C) {
            const size_t pn = g.sewn.vertexPanel[c.p1];
            if (pn >= 6) continue;
            const float e = std::max(0.0f, (glm::length(X[c.p1] - X[c.p2]) - c.restLength) / c.restLength);
            st[pn].push_back(e);
            const Vec3 d = g.sewn.flatMesh.vertices[c.p2] - g.sewn.flatMesh.vertices[c.p1];
            if (std::abs(d.x) > std::abs(d.y)) { across[pn] += e; ++nAcross[pn]; } else { alongP[pn] += e; ++nAlong[pn]; }
        }
        {
            // Most-stretched fitted edges (panel and flat-pattern midpoint), and the open loops' fitted vs rest length.
            std::vector<std::pair<float, size_t>> worst;
            for (size_t k = 0; k < C.size(); ++k)
                worst.push_back({(glm::length(X[C[k].p1] - X[C[k].p2]) - C[k].restLength) / C[k].restLength, k});
            std::partial_sort(worst.begin(), worst.begin() + 10, worst.end(), std::greater<>());
            for (size_t k = 0; k < 10; ++k) {
                const auto& c = C[worst[k].second];
                const Vec3 m = 0.5f * (g.sewn.flatMesh.vertices[c.p1] + g.sewn.flatMesh.vertices[c.p2]);
                const Vec3 d = g.sewn.flatMesh.vertices[c.p2] - g.sewn.flatMesh.vertices[c.p1];
                std::printf("FIT_EDGE e=%.3f panel=%s flat=(%.3f %.3f) dir=%s y=%.3f\n", worst[k].first, g.pattern.panels[g.sewn.vertexPanel[c.p1]].name.c_str(),
                            m.x, m.y, std::abs(d.x) > std::abs(d.y) ? "x" : "y", 0.5f * (X[c.p1].y + X[c.p2].y));
            }
            for (const char* name : {"Waistband Top", "Leg Binding Left Top", "Leg Binding Right Top"}) {
                const auto v = g.sewn.verticesOfEdgeNamed(name);
                float rest = 0.0f, now = 0.0f;
                for (size_t k = 1; k < v.size(); ++k) {
                    rest += glm::length(g.sewn.flatMesh.vertices[v[k]] - g.sewn.flatMesh.vertices[v[k - 1]]);
                    now += glm::length(X[v[k]] - X[v[k - 1]]);
                }
                std::printf("METRIC fit_loop edge=\"%s\" rest_m=%.3f fitted_m=%.3f stretch=%.3f\n", name, rest, now, now / std::max(rest, 1e-6f) - 1.0f);
            }
        }
        if (!dumpPath.empty()) {
            if (FILE* f = std::fopen(dumpPath.c_str(), "w")) {
                std::fprintf(f, "x,y,z,stretch,panel,dir,fx,fy\n");
                for (const auto& c : C) {
                    const Vec3 m = 0.5f * (X[c.p1] + X[c.p2]);
                    const Vec3 fm = 0.5f * (g.sewn.flatMesh.vertices[c.p1] + g.sewn.flatMesh.vertices[c.p2]);
                    const Vec3 d = g.sewn.flatMesh.vertices[c.p2] - g.sewn.flatMesh.vertices[c.p1];
                    std::fprintf(f, "%.4f,%.4f,%.4f,%.4f,%u,%c,%.4f,%.4f\n", m.x, m.y, m.z, (glm::length(X[c.p1] - X[c.p2]) - c.restLength) / c.restLength,
                                 g.sewn.vertexPanel[c.p1], std::abs(d.x) > std::abs(d.y) ? 'x' : 'y', fm.x, fm.y);
                }
                std::fclose(f);
            }
        }
        for (size_t pn = 0; pn < 6; ++pn)
            std::printf("METRIC fit_direction panel=%s mean_stretch_pattern_x=%.3f mean_stretch_pattern_y=%.3f\n", g.pattern.panels[pn].name.c_str(),
                        across[pn] / std::max(1, nAcross[pn]), alongP[pn] / std::max(1, nAlong[pn]));
        for (size_t i = 0; i < X.size(); ++i) {
            const BodyContact bc = collider.closest(X[i]);
            if (bc.found && g.sewn.vertexPanel[i] < 6) dist[g.sewn.vertexPanel[i]].push_back(bc.signedDistance);
        }
        for (size_t pn = 0; pn < 6; ++pn) {
            auto& v = st[pn];
            auto& d = dist[pn];
            if (v.empty() || d.empty()) continue;
            const size_t q = static_cast<size_t>(0.95 * (v.size() - 1));
            std::nth_element(v.begin(), v.begin() + q, v.end());
            std::sort(d.begin(), d.end());
            const float med = d[d.size() / 2], d90 = d[static_cast<size_t>(0.9 * (d.size() - 1))];
            std::printf("METRIC fit_panel garment=briefs panel=%s stretch_p95=%.3f body_distance_median_mm=%.1f body_distance_p90_mm=%.1f\n",
                        g.pattern.panels[pn].name.c_str(), v[q], med * 1000.0f, d90 * 1000.0f);
            if (pn == 2) gussetMedian = med;           // gusset in contact with the crotch (cloth offset 8 mm), not hanging
            if (pn >= 4) bindingP90 = std::max(bindingP90, d90);   // leg bindings on the leg openings, not floating
            if (pn == 3) bandP90 = d90;
        }
        // Coverage: the gusset lies below the crotch, the front panel reaches below the hip joint, the waistband stays
        // near its pattern height.
        float gussetY = 0.0f; size_t n = 0;
        for (size_t i = 0; i < X.size(); ++i) if (g.sewn.vertexPanel[i] == 2) { gussetY += X[i].y; ++n; }
        gussetY /= std::max<size_t>(n, 1);
        float bandY = 0.0f;
        for (const auto& a : fitted.attachments()) bandY += X[a.particle].y;
        bandY /= static_cast<float>(std::max<size_t>(1, fitted.attachments().size()));
        std::printf("fitted: mean gusset y %.3f (crotch %.3f), mean waistband attachment y %.3f (pattern waist %.3f)\n", gussetY, L.crotchY, bandY,
                    L.waistBandY - base.waistDrop);
        CLO3D_CHECK(gussetY < L.crotchY);   // below the bind-pose crotch (the fitting pose lowers it); contact checked below
        // The band attachments are its top edge: at the pattern waist plus the band height, within 2 cm.
        CLO3D_CHECK(bandY > L.leftHip.y && std::abs(bandY - (L.waistBandY - base.waistDrop + base.waistbandHeight)) < 0.02f);
        CLO3D_CHECK(gussetMedian < 0.020f);
        CLO3D_CHECK(bindingP90 < 0.025f);
        CLO3D_CHECK(bandP90 < 0.020f);   // the elastic band lies on the body
    }
    CLO3D_CHECK(fit.finite && fit.attachments > 0);
    CLO3D_CHECK(fit.maxSeamGap < 0.004f);
    CLO3D_CHECK(fit.penetration.penetrating == 0);
    // Provisional close-fit fit gate (15%; 10% for the other garments): see test_new_garment_motion_cloth and
    // BRIEFS_IMPLEMENTATION_AND_VALIDATION.md for the measured distribution and the stress variants that exceed it.
    CLO3D_CHECK(fit.strain.p95 < 0.15f);

    // Render-only details resolve on the cloth and add no particles.
    CLO3D_CHECK(!g.details.empty() && g.details.anchorsMissed == 0);
    CLO3D_CHECK(fitted.solver().positions.size() == con.particles);
    std::puts("PASS: briefs garment");
    return 0;
}
