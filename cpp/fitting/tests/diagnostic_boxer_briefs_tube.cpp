// DIAGNOSTIC (not a CTest test): the superseded straight leg-tube boxer briefs, kept as the comparison baseline. Its fit checks FAIL by design of record (leg stand-off, inner-thigh flap, fitted stretch). Boxer briefs (BOXER_BRIEFS_IMPLEMENTATION_AND_VALIDATION.md): pattern geometry (eight panels, counter-clockwise, simple
// outlines, seam-length compatibility), sewn topology (19 seams, 1:1 sewing, triangle quality, exactly three open boundary
// loops after sewing: the waist and the two hem bands), determinism, parameter variations, invalid input, and the fit on the
// SMPL body in the trouser fitting pose (seams closed, no penetration, waistband and gusset on the body, hem level).
//
// usage: test_boxer_briefs_garment [key=value ...]  (style overrides for diagnostics; the registered test uses none)
#include "MotionClothHarness.h"
#include "fitting/BoxerBriefsTubeGarments.h"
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

static void checkConstruction(const char* tag, const BoxerBriefsTubeBlock& bb, const AvatarGarment& g) {
    CLO3D_CHECK(g.pattern.panels.size() == 8 && g.pattern.seams.size() == 19);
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
    CLO3D_CHECK(s.warnings.empty() && s.seamsBuilt == 19 && s.missingBoundarySegments == 0);
    auto panelIndex = [&](PanelId id) { for (size_t i = 0; i < g.pattern.panels.size(); ++i) if (g.pattern.panels[i].id == id) return i; return size_t(99); };
    for (const Seam& seam : g.pattern.seams) {
        const auto& A = s.edgeVertices.at({panelIndex(seam.panelA), seam.edgeA.value});
        const auto& B = s.edgeVertices.at({panelIndex(seam.panelB), seam.edgeB.value});
        const float la = polyLength(s, A), lb = polyLength(s, B);
        std::printf("%s seam %2llu %-22s <-> %-22s %zu/%zu samples, %.4f / %.4f m\n", tag, (unsigned long long)seam.id.value,
                    s.edgeNames.at({panelIndex(seam.panelA), seam.edgeA.value}).c_str(), s.edgeNames.at({panelIndex(seam.panelB), seam.edgeB.value}).c_str(),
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
    for (const char* name : {"Waistband Top", "Hem Band Left Bottom", "Hem Band Right Bottom"})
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
    std::printf("%s block: waist %.3f m, leg top %.3f m, hem width %.3f m, leg depth side %.3f / min %.3f m, hem band %.3f m\n", tag, bb.body.waistGirth(),
                bb.topLength(), bb.hemWidth, bb.legDepth.front(), *std::min_element(bb.legDepth.begin(), bb.legDepth.end()), bb.hemBandHeight);
}

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    const CharacterAsset body = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
    CLO3D_CHECK(body.ok && body.rig.hasPoseCorrectives());
    const BodyLandmarks& L = body.landmarks;

    BoxerBriefsTubeStyle base = BoxerBriefsTubeStyle::boxerBriefs();
    for (int a = 1; a < argc; ++a) {
        const std::string kv = argv[a];
        const size_t eq = kv.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = kv.substr(0, eq);
        const float v = std::stof(kv.substr(eq + 1));
        std::map<std::string, float*> keys = {{"inseam", &base.inseam}, {"thighEase", &base.thighEase}, {"legLengthEase", &base.legLengthEase},
            {"hemBandHeight", &base.hemBandHeight}, {"taperPower", &base.taperPower}, {"waistEase", &base.body.waistEase}, {"hipEase", &base.body.hipEase}, {"sideSeam", &base.body.sideSeam},
            {"riseEase", &base.body.riseEase}, {"backRiseEase", &base.body.backRiseEase}, {"gussetLength", &base.body.gussetLength},
            {"frontScoop", &base.body.frontScoop}, {"backFullness", &base.body.backFullness}};
        if (!keys.count(key)) { std::printf("unknown style key %s\n", key.c_str()); return 2; }
        *keys[key] = v;
        std::printf("STYLE %s=%.4f\n", key.c_str(), v);
    }

    // Invalid input is detected, not repaired.
    {
        BoxerBriefsTubeBlock bad;
        const auto problems = BoxerBriefsTubePatternGenerator::validate(bad);
        for (const auto& p : problems) std::printf("invalid block detected: %s\n", p.c_str());
        CLO3D_CHECK(!problems.empty());
    }

    const BoxerBriefsTubeBlock bb = BoxerBriefsTubeGarments::block(L, base);
    CLO3D_CHECK(BoxerBriefsTubePatternGenerator::validate(bb).empty());
    const AvatarGarment g = BoxerBriefsTubeGarments::build(L, base);
    checkConstruction("boxer_briefs", bb, g);
    {
        const AvatarGarment again = BoxerBriefsTubeGarments::build(L, base);
        CLO3D_CHECK(again.sewn.flatMesh.indices == g.sewn.flatMesh.indices);
        float diff = 0.0f;
        for (size_t i = 0; i < g.sewn.placedMesh.vertices.size(); ++i) diff = std::max(diff, glm::length(again.sewn.placedMesh.vertices[i] - g.sewn.placedMesh.vertices[i]));
        std::printf("determinism: max placed-vertex difference %.3g m\n", diff);
        CLO3D_CHECK(diff == 0.0f);
    }
    // Variations: each must build cleanly; parameters must reach the pattern.
    struct Variant { const char* tag; BoxerBriefsTubeStyle st; };
    std::vector<Variant> variants;
    { BoxerBriefsTubeStyle s = base; s.inseam = base.inseam + 0.05f; variants.push_back({"longer_leg", s}); }
    { BoxerBriefsTubeStyle s = base; s.inseam = base.inseam - 0.05f; variants.push_back({"shorter_leg", s}); }
    { BoxerBriefsTubeStyle s = base; s.thighEase = base.thighEase + 0.08f; variants.push_back({"looser_leg", s}); }
    { BoxerBriefsTubeStyle s = base; s.body.gussetLength = base.body.gussetLength + 0.03f; variants.push_back({"longer_gusset", s}); }
    for (const Variant& v : variants) {
        const BoxerBriefsTubeBlock vb = BoxerBriefsTubeGarments::block(L, v.st);
        CLO3D_CHECK(BoxerBriefsTubePatternGenerator::validate(vb).empty());
        checkConstruction(v.tag, vb, BoxerBriefsTubeGarments::build(L, v.st));
    }
    CLO3D_CHECK(BoxerBriefsTubeGarments::block(L, variants[0].st).legDepth.front() > bb.legDepth.front());
    CLO3D_CHECK(BoxerBriefsTubeGarments::block(L, variants[2].st).hemWidth > bb.hemWidth);
    {
        const float allowance = 2.0f * 3.14159265f * base.body.collisionOffset, yHem = L.crotchY - base.inseam;
        const float expect = L.leftLeg.girthAt(yHem) * (1.0f + base.thighEase) + allowance;
        std::printf("hem: leg girth %.3f m at y %.3f, pattern hem %.3f m (expected %.3f)\n", L.leftLeg.girthAt(yHem), yHem, bb.hemWidth, expect);
        CLO3D_CHECK(std::abs(bb.hemWidth - expect) < 1e-4f);
    }

    // Fit in the trouser fitting pose.
    DeformableBodyCollider collider;
    CLO3D_CHECK(buildBodyCollider(collider, body, true));
    CLO3D_CHECK(g.fitPoseClip == MotionController::kTrouserFitClip);
    poseCollider(body, collider, g.fitPoseClip);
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
    const FitReport fit = fitted.fit(g.fit);
    std::printf("METRIC fit garment=boxer_briefs steps=%d converged=%d finite=%d initial_penetrations=%zu attachments=%zu seam_gap_max_mm=%.3f "
                "stretch_p95=%.4f stretch_max=%.4f stretch_mean=%.4f penetrating=%zu/%zu max_depth_mm=%.2f fit_ms=%.0f\n", fit.steps, fit.converged, fit.finite,
                fit.initialPenetrationsResolved, fit.attachments, fit.maxSeamGap * 1000.0f, fit.strain.p95, fit.strain.max, fit.strain.mean,
                fit.penetration.penetrating, fit.penetration.particles, fit.penetration.maxDepth * 1000.0f, fit.milliseconds);
    float gussetMedian = 1.0f, bandP90 = 1.0f, legP90 = 0.0f;
    {
        const auto& C = fitted.solver().distanceConstraints;
        const auto& X = fitted.solver().positions;
        std::vector<std::vector<float>> st(8), dist(8);
        for (const auto& c : C) {
            const size_t pn = g.sewn.vertexPanel[c.p1];
            st[pn].push_back(std::max(0.0f, (glm::length(X[c.p1] - X[c.p2]) - c.restLength) / c.restLength));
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
            const float med = d[d.size() / 2], d90 = d[static_cast<size_t>(0.9 * (d.size() - 1))];
            std::printf("METRIC fit_panel garment=boxer_briefs panel=%s stretch_p95=%.3f body_distance_median_mm=%.1f body_distance_p90_mm=%.1f\n",
                        g.pattern.panels[pn].name.c_str(), v[q], med * 1000.0f, d90 * 1000.0f);
            if (pn == 2) gussetMedian = med;
            if (pn == 3) bandP90 = d90;
            if (pn == 4 || pn == 5) legP90 = std::max(legP90, d90);
        }
        {
            // Farthest hem-band and leg vertices from the body: where (pattern x along the band; posed position).
            std::vector<std::pair<float, size_t>> far;
            for (size_t i = 0; i < X.size(); ++i) {
                if (g.sewn.vertexPanel[i] < 4) continue;
                const BodyContact bc = collider.closest(X[i]);
                if (bc.found) far.push_back({bc.signedDistance, i});
            }
            std::partial_sort(far.begin(), far.begin() + std::min<size_t>(8, far.size()), far.end(), std::greater<>());
            for (size_t k = 0; k < std::min<size_t>(8, far.size()); ++k) {
                const size_t i = far[k].second;
                std::printf("FAR d=%.1fmm panel=%s flat=(%.3f %.3f) pos=(%.3f %.3f %.3f)\n", far[k].first * 1000.0f, g.pattern.panels[g.sewn.vertexPanel[i]].name.c_str(),
                            g.sewn.flatMesh.vertices[i].x, g.sewn.flatMesh.vertices[i].y, X[i].x, X[i].y, X[i].z);
            }
        }
        float hemY = 0.0f, hemMin = 1e9f, hemMax = -1e9f;
        size_t hemN = 0;
        for (const char* name : {"Hem Band Left Top", "Hem Band Right Top"})
            for (uint32_t v : g.sewn.verticesOfEdgeNamed(name)) { hemY += X[v].y; hemMin = std::min(hemMin, X[v].y); hemMax = std::max(hemMax, X[v].y); ++hemN; }
        hemY /= static_cast<float>(std::max<size_t>(hemN, 1));
        float bandY = 0.0f;
        for (const auto& a : fitted.attachments()) bandY += X[a.particle].y;
        bandY /= static_cast<float>(std::max<size_t>(1, fitted.attachments().size()));
        std::printf("fitted: hem y mean %.3f (min %.3f, max %.3f; pattern %.3f), waistband attachments y %.3f\n", hemY, hemMin, hemMax, L.crotchY - base.inseam, bandY);
        CLO3D_CHECK(std::abs(bandY - (L.waistBandY - base.body.waistDrop + base.body.waistbandHeight)) < 0.02f);
        CLO3D_CHECK(hemY < L.crotchY - 0.05f);            // the legs reach down the thigh
        CLO3D_CHECK(hemMax - hemMin < 0.06f);             // a roughly level hem, not twisted
    }
    CLO3D_CHECK(fit.finite && fit.attachments > 0);
    CLO3D_CHECK(fit.maxSeamGap < 0.004f);
    CLO3D_CHECK(fit.penetration.penetrating == 0);
    CLO3D_CHECK(gussetMedian < 0.020f);   // in contact with the crotch (cloth offset 8 mm)
    CLO3D_CHECK(bandP90 < 0.020f);        // elastic waistband on the body
    CLO3D_CHECK(legP90 < 0.030f);         // leg panels on the thighs, not floating
    CLO3D_CHECK(fit.strain.p95 < 0.10f);  // the general fit gate (10%)
    CLO3D_CHECK(!g.details.empty() && g.details.anchorsMissed == 0);
    std::puts("PASS: boxer briefs tube diagnostic");
    return 0;
}
