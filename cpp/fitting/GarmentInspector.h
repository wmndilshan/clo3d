#pragma once
// Reads a fitted garment and names what is wrong with it, where, and what in its design would change it (phase 17;
// docs/engineering/GARMENT_INSPECTION.md). The desktop, the CLI's document_fit and the agent's design loop use the same
// report. Read-only: nothing here moves cloth or decides whether a registered garment passes its tests.
//
// What each check rests on:
//   skin through cloth   exact edge / triangle intersections of the cloth with the body surface (SurfaceClearance.h)
//   particles inside     the production penetration metric
//   open seams           distance between sewn particles
//   stretch              edge strain against the flat pattern, per piece, split into across and along the piece
//   cloth through cloth  exact triangle intersections, neighbours excluded
//   slipped              how far a piece moved down from where it was arranged
//   sharp folds          angle between neighbouring triangles
// The levels at which a measure becomes a finding are engineering choices (below), not physical limits. Findings are
// about the simulated garment on this avatar with estimated fabrics; they do not predict a sewn garment.
#include "GarmentSimulation.h"
#include "SurfaceClearance.h"
#include <nlohmann/json.hpp>
#include <map>
#include <string>
#include <vector>

namespace clo3d::inspect {

struct Levels {
    float stretchMinor = 0.06f, stretchMajor = 0.10f;       // p95 per piece; 0.10 is the fit gate of the registered garments
    float seamMinor = 0.002f, seamMajor = 0.004f;           // m; 4 mm is the fit gate
    float skinMinor = 0.0f, skinMajor = 0.01f;              // share of a piece's triangles that intersect the body
    float selfMinor = 0.005f, selfMajor = 0.03f;            // share of a piece's triangles that intersect other cloth
    float slipMinor = 0.03f, slipMajor = 0.06f;             // m
    float foldMinor = 0.03f;                                // share of a piece's edges folded by more than 120 degrees
};

struct Finding {
    std::string severity;      // "major" | "minor"
    std::string code;          // SKIN_THROUGH | PARTICLES_INSIDE | OPEN_SEAM | STRETCHED | CLOTH_THROUGH_CLOTH | SLIPPED | SHARP_FOLDS | NOT_SETTLED
    std::string piece, where;  // piece name(s) and body region
    std::string message;
    float value = 0.0f;
    Vec3 at{0.0f};
    std::string property;      // design property (GarmentComposer.h) that acts on it, if there is one
    int direction = 0;         // +1: increase it, -1: decrease it
    std::string choice;        // for a property that is a choice: the value to try
    std::vector<std::pair<std::string, int>> alternatives;   // further properties that act on it, in the order to try them
};

struct PieceMeasure {
    std::string name;
    size_t triangles = 0, throughBody = 0, throughCloth = 0;
    float stretchP95 = 0.0f, acrossP95 = 0.0f, alongP95 = 0.0f, slip = 0.0f, foldShare = 0.0f, standoffMedian = 0.0f;
};

struct Report {
    std::vector<Finding> findings;        // major first
    std::vector<PieceMeasure> pieces;
    size_t triangles = 0, throughBody = 0, throughCloth = 0, particlesInside = 0;
    float stretchP95 = 0.0f, seamGap = 0.0f;
    bool settled = true;
    float penalty = 0.0f;                 // lower is better; only for comparing versions of one design (see penaltyOf)
    double milliseconds = 0.0;
    size_t major() const { size_t n = 0; for (const auto& f : findings) n += f.severity == "major"; return n; }
};

inline const char* regionName(int joint) {
    static const char* n[kSmplJointCount] = {"hips", "left thigh", "right thigh", "waist", "left calf", "right calf", "ribs", "left ankle", "right ankle",
                                             "chest", "left foot", "right foot", "neck", "left collarbone", "right collarbone", "head", "left upper arm",
                                             "right upper arm", "left forearm", "right forearm", "left wrist", "right wrist", "left hand", "right hand"};
    return joint >= 0 && joint < kSmplJointCount ? n[joint] : "body";
}

// Which ease acts at a body region.
inline std::string easeProperty(int joint) {
    switch (joint) {
        case kPelvis: return "hip_ease";
        case kLeftHip: case kRightHip: case kLeftKnee: case kRightKnee: return "leg_ease";
        case kSpine1: return "waist_ease";
        case kSpine2: case kSpine3: case kLeftCollar: case kRightCollar: case kLeftShoulder: case kRightShoulder: return "chest_ease";
        default: return "";
    }
}

// Lengthwise strain here is taken by a longer torso in a garment that has one between shoulders and crotch (a jumpsuit).
inline bool torso(int joint) {
    return joint == kPelvis || joint == kSpine1 || joint == kSpine2 || joint == kSpine3 || joint == kLeftCollar || joint == kRightCollar;
}

// Weighted sum of the measures. The weights only order versions of the same design; the number means nothing on its own.
inline float penaltyOf(const Report& r) {
    const float n = static_cast<float>(std::max<size_t>(1, r.triangles));
    float slip = 0.0f, fold = 0.0f;
    for (const auto& p : r.pieces) { slip = std::max(slip, p.slip); fold = std::max(fold, p.foldShare); }
    return 1000.0f * std::max(0.0f, r.seamGap - 0.002f) + 300.0f * static_cast<float>(r.throughBody) / n + 100.0f * static_cast<float>(r.throughCloth) / n +
           100.0f * std::max(0.0f, r.stretchP95 - 0.05f) + 40.0f * std::max(0.0f, slip - 0.03f) + 10.0f * std::max(0.0f, fold - 0.03f) +
           5.0f * static_cast<float>(r.particlesInside) + (r.settled ? 0.0f : 0.5f);
}

inline float percentile95(std::vector<float>& v) {
    if (v.empty()) return 0.0f;
    const size_t k = static_cast<size_t>(0.95 * static_cast<double>(v.size() - 1));
    std::nth_element(v.begin(), v.begin() + static_cast<std::ptrdiff_t>(k), v.end());
    return v[k];
}

inline Report inspectFit(const GarmentSimulation& sim, const DeformableBodyCollider& body, const std::vector<std::string>& pieceNames,
                         bool converged, const Levels& lv = {}) {
    const auto t0 = std::chrono::steady_clock::now();
    Report r;
    const SewnGarment& g = sim.garment();
    const auto& X = sim.solver().positions;
    const auto& I = g.flatMesh.indices;
    const size_t nt = I.size() / 3;
    size_t np = pieceNames.size();
    for (uint32_t p : g.vertexPanel) np = std::max<size_t>(np, p + 1);
    r.pieces.resize(np);
    for (size_t p = 0; p < np; ++p) r.pieces[p].name = p < pieceNames.size() ? pieceNames[p] : "piece " + std::to_string(p + 1);
    r.triangles = nt;
    r.settled = converged;
    auto pieceOf = [&](size_t t) { return g.vertexPanel[I[3 * t]]; };
    for (size_t t = 0; t < nt; ++t) ++r.pieces[pieceOf(t)].triangles;
    auto regionAt = [&](const Vec3& x) {
        const BodyContact c = body.closest(x);
        return c.found ? static_cast<int>(body.vertexRegion(body.triangleVertex(c.triangle, 0))) : -1;
    };
    auto pct = [](float v) { char b[24]; std::snprintf(b, sizeof b, "%.1f%%", 100.0f * v); return std::string(b); };
    auto mm = [](float v) { char b[24]; std::snprintf(b, sizeof b, "%.1f mm", 1000.0f * v); return std::string(b); };
    auto add = [&](bool major, const char* code, const std::string& piece, const Vec3& at, float value, const std::string& message, const std::string& property = "", int direction = 0) {
        const int region = regionAt(at);
        r.findings.push_back({major ? "major" : "minor", code, piece, regionName(region), message + " near the " + regionName(region), value, at, property, direction});
    };

    // ---- body surface against cloth surface -----------------------------------------------------------------------------
    const clearance::EdgeTopology cloth = clearance::clothTopology(I);
    clearance::DiscreteOptions opt;
    opt.winding = false;
    const std::vector<float> freeMass(X.size(), 1.0f);
    const clearance::DiscreteResult d = clearance::discreteClearance(body, clearance::bodyTopology(body), X, freeMass, cloth, opt);
    std::map<std::pair<uint32_t, int>, std::pair<size_t, Vec3>> through;   // (piece, region) -> triangles, position sum
    for (size_t t = 0; t < nt; ++t) {
        if (d.triangleState[t] != 1 && d.triangleState[t] != 2) continue;
        const Vec3 c = (X[I[3 * t]] + X[I[3 * t + 1]] + X[I[3 * t + 2]]) / 3.0f;
        ++r.throughBody;
        ++r.pieces[pieceOf(t)].throughBody;
        auto& e = through[{pieceOf(t), regionAt(c)}];
        ++e.first; e.second += c;
    }
    for (const auto& [key, e] : through) {
        const PieceMeasure& p = r.pieces[key.first];
        const float share = static_cast<float>(e.first) / static_cast<float>(std::max<size_t>(1, p.triangles));
        add(share > lv.skinMajor, "SKIN_THROUGH", p.name, e.second / static_cast<float>(e.first), share,
            "skin shows through " + std::to_string(e.first) + " cloth triangle(s) of " + p.name, easeProperty(key.second), 1);
    }
    std::vector<std::vector<float>> standoff(np);
    Vec3 insideAt(0.0f);
    for (size_t v = 0; v < X.size() && v < g.vertexPanel.size(); ++v) {
        const BodyContact c = body.closest(X[v]);
        if (!c.found) continue;
        standoff[g.vertexPanel[v]].push_back(c.signedDistance);
        if (c.signedDistance < 0.0f) { ++r.particlesInside; insideAt = X[v]; }
    }
    if (r.particlesInside > 0) add(true, "PARTICLES_INSIDE", "", insideAt, static_cast<float>(r.particlesInside), std::to_string(r.particlesInside) + " cloth point(s) are inside the body");

    // ---- stretch, per piece, across (x of the flat piece) and along (y) ---------------------------------------------------
    const auto& C = sim.solver().distanceConstraints;
    std::vector<std::vector<float>> all(np), across(np), along(np);
    std::vector<std::pair<float, Vec3>> worst(np, {0.0f, Vec3(0.0f)});
    std::vector<Vec3> hot(np, Vec3(0.0f));
    std::vector<float> hotWeight(np, 0.0f), everything;
    for (const auto& c : C) {
        if (c.p1 >= g.vertexPanel.size() || c.p2 >= g.vertexPanel.size()) continue;
        const uint32_t p = g.vertexPanel[c.p1];
        const float e = std::max(0.0f, (glm::length(X[c.p1] - X[c.p2]) - c.restLength) / std::max(c.restLength, 1e-9f));
        all[p].push_back(e);
        everything.push_back(e);
        const Vec3 f = g.flatMesh.vertices[c.p1] - g.flatMesh.vertices[c.p2];
        (std::fabs(f.x) > std::fabs(f.y) ? across : along)[p].push_back(e);
        if (e > lv.stretchMinor) { hot[p] += e * 0.5f * (X[c.p1] + X[c.p2]); hotWeight[p] += e; }
    }
    r.stretchP95 = percentile95(everything);
    for (size_t p = 0; p < np; ++p) {
        PieceMeasure& m = r.pieces[p];
        m.stretchP95 = percentile95(all[p]);
        m.acrossP95 = percentile95(across[p]);
        m.alongP95 = percentile95(along[p]);
        if (m.stretchP95 <= lv.stretchMinor || hotWeight[p] <= 0.0f) continue;
        const Vec3 at = hot[p] / hotWeight[p];
        const bool girth = m.acrossP95 >= m.alongP95;
        const std::string property = girth ? easeProperty(regionAt(at)) : torso(regionAt(at)) ? "torso_ease" : "";
        add(m.stretchP95 > lv.stretchMajor, "STRETCHED", m.name, at, m.stretchP95,
            m.name + " is stretched " + pct(m.stretchP95) + " (95th percentile), mostly " + (girth ? "around the body" : "along its length"), property, property.empty() ? 0 : 1);
        if (!girth) {   // length is missing where the body curves: over the bust, over the seat
            Finding& f = r.findings.back();
            const int at2 = regionAt(at);
            const bool chest = at2 == kSpine2 || at2 == kSpine3 || at2 == kLeftCollar || at2 == kRightCollar;
            if (chest && m.name.find("Front") != std::string::npos) {
                if (!property.empty()) f.alternatives.push_back({property, 1});
                f.property = "bust_dart";
                f.choice = "side";
                f.direction = 0;
            } else if (m.name.find("Leg") != std::string::npos && (at2 == kPelvis || at2 == kLeftHip || at2 == kRightHip)) f.alternatives.push_back({"seat_rise", 1});
        }
    }

    // ---- seams ------------------------------------------------------------------------------------------------------------
    const auto gaps = sim.seamGaps();
    for (const auto& s : gaps) {
        r.seamGap = std::max(r.seamGap, s.gap);
        if (s.gap <= lv.seamMinor || s.pair < 0) continue;
        const auto& pr = g.sewing[static_cast<size_t>(s.pair)];
        const std::string a = r.pieces[g.vertexPanel[pr.a]].name, b = r.pieces[g.vertexPanel[pr.b]].name;
        add(s.gap > lv.seamMajor, "OPEN_SEAM", a == b ? a : a + " / " + b, 0.5f * (X[pr.a] + X[pr.b]), s.gap, "the seam between " + a + " and " + b + " is open by " + mm(s.gap));
    }

    // ---- cloth against cloth ------------------------------------------------------------------------------------------------
    {
        // Sewn particles are one point of the garment: triangles that share one are neighbours.
        std::vector<uint32_t> root(X.size());
        for (uint32_t i = 0; i < root.size(); ++i) root[i] = i;
        auto find = [&](uint32_t v) { while (root[v] != v) v = root[v] = root[root[v]]; return v; };
        for (const auto& s : g.sewing) root[find(s.a)] = find(s.b);
        clearance::Grid grid(0.02f);
        auto corner = [&](size_t t, int k) -> const Vec3& { return X[I[3 * t + static_cast<size_t>(k)]]; };
        std::vector<uint32_t> stamp(nt, 0), cand;
        std::vector<char> hit(nt, 0);
        std::map<uint32_t, Vec3> where;
        for (uint32_t t = 0; t < nt; ++t) grid.insert(t, glm::min(glm::min(corner(t, 0), corner(t, 1)), corner(t, 2)), glm::max(glm::max(corner(t, 0), corner(t, 1)), corner(t, 2)));
        for (uint32_t t = 0; t < nt; ++t) {
            const Vec3 lo = glm::min(glm::min(corner(t, 0), corner(t, 1)), corner(t, 2)), hi = glm::max(glm::max(corner(t, 0), corner(t, 1)), corner(t, 2));
            grid.query(lo, hi, stamp, t + 1, cand);
            for (uint32_t u : cand) {
                if (u <= t) continue;
                bool near = false;
                for (int a = 0; a < 3 && !near; ++a) for (int b = 0; b < 3 && !near; ++b) near = find(I[3 * t + a]) == find(I[3 * u + b]);
                if (near) continue;
                const Vec3 ul = glm::min(glm::min(corner(u, 0), corner(u, 1)), corner(u, 2)), uh = glm::max(glm::max(corner(u, 0), corner(u, 1)), corner(u, 2));
                if (glm::any(glm::lessThan(uh, lo)) || glm::any(glm::greaterThan(ul, hi))) continue;
                const clearance::D3 T[3] = {clearance::dv(corner(t, 0)), clearance::dv(corner(t, 1)), clearance::dv(corner(t, 2))};
                const clearance::D3 U[3] = {clearance::dv(corner(u, 0)), clearance::dv(corner(u, 1)), clearance::dv(corner(u, 2))};
                if (clearance::triangleTriangle(T, U) != clearance::Hit::Cross) continue;
                for (uint32_t x : {t, u}) if (!hit[x]) { hit[x] = 1; ++r.throughCloth; ++r.pieces[pieceOf(x)].throughCloth; where[pieceOf(x)] += corner(x, 0); }
            }
        }
        for (const auto& [p, sum] : where) {
            const PieceMeasure& m = r.pieces[p];
            const float share = static_cast<float>(m.throughCloth) / static_cast<float>(std::max<size_t>(1, m.triangles));
            if (share > lv.selfMinor)
                add(share > lv.selfMajor, "CLOTH_THROUGH_CLOTH", m.name, sum / static_cast<float>(m.throughCloth), share,
                    std::to_string(m.throughCloth) + " triangle(s) of " + m.name + " pass through other cloth");
        }
    }

    // ---- folds and slip ----------------------------------------------------------------------------------------------------
    std::vector<size_t> edges(np, 0), folded(np, 0);
    std::vector<Vec3> foldAt(np, Vec3(0.0f));
    for (size_t e = 0; e < cloth.edges.size(); ++e) {
        const uint32_t t = cloth.edgeTris[e][0], u = cloth.edgeTris[e][1];
        if (u == UINT32_MAX) continue;
        auto normal = [&](uint32_t k) { return glm::cross(X[I[3 * k + 1]] - X[I[3 * k]], X[I[3 * k + 2]] - X[I[3 * k]]); };
        const Vec3 a = normal(t), b = normal(u);
        const float l = glm::length(a) * glm::length(b);
        const uint32_t p = pieceOf(t);
        ++edges[p];
        if (l > 1e-16f && glm::dot(a, b) < -0.5f * l) { ++folded[p]; foldAt[p] += X[cloth.edges[e][0]]; }
    }
    std::vector<double> drop(np, 0.0);
    std::vector<size_t> count(np, 0);
    for (size_t v = 0; v < X.size() && v < g.vertexPanel.size(); ++v) { drop[g.vertexPanel[v]] += double(g.placedMesh.vertices[v].y) - X[v].y; ++count[g.vertexPanel[v]]; }
    for (size_t p = 0; p < np; ++p) {
        PieceMeasure& m = r.pieces[p];
        if (!standoff[p].empty()) { auto& s = standoff[p]; std::nth_element(s.begin(), s.begin() + static_cast<std::ptrdiff_t>(s.size() / 2), s.end()); m.standoffMedian = s[s.size() / 2]; }
        m.foldShare = edges[p] ? static_cast<float>(folded[p]) / static_cast<float>(edges[p]) : 0.0f;
        m.slip = count[p] ? static_cast<float>(drop[p] / static_cast<double>(count[p])) : 0.0f;
        if (m.foldShare > lv.foldMinor)
            add(false, "SHARP_FOLDS", m.name, foldAt[p] / static_cast<float>(folded[p]), m.foldShare, m.name + " is creased: " + pct(m.foldShare) + " of its edges are folded sharply");
        if (m.slip > lv.slipMinor) {
            Vec3 at(0.0f);
            for (size_t v = 0; v < X.size() && v < g.vertexPanel.size(); ++v) if (g.vertexPanel[v] == p) at += X[v];
            add(m.slip > lv.slipMajor, "SLIPPED", m.name, at / static_cast<float>(count[p]), m.slip, m.name + " settled " + mm(m.slip) + " below where it was arranged");
        }
    }
    if (!converged) r.findings.push_back({"minor", "NOT_SETTLED", "", "", "the cloth was still moving when the fit reached its step limit", 0.0f, Vec3(0.0f), "", 0});
    std::stable_sort(r.findings.begin(), r.findings.end(), [](const Finding& a, const Finding& b) { return a.severity == "major" && b.severity != "major"; });
    r.penalty = penaltyOf(r);
    r.milliseconds = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    return r;
}

inline nlohmann::json toJson(const Report& r) {
    nlohmann::json f = nlohmann::json::array(), p = nlohmann::json::array();
    for (const auto& x : r.findings) {
        f.push_back({{"severity", x.severity}, {"code", x.code}, {"piece", x.piece}, {"where", x.where}, {"message", x.message}, {"value", x.value}, {"at", {x.at.x, x.at.y, x.at.z}}});
        if (!x.property.empty()) f.back()["adjust"] = {{"property", x.property}, {"direction", x.direction}};
        if (!x.choice.empty()) f.back()["adjust"]["choice"] = x.choice;
        for (const auto& [property, direction] : x.alternatives) f.back()["alternatives"].push_back({{"property", property}, {"direction", direction}});
    }
    for (const auto& x : r.pieces)
        p.push_back({{"name", x.name}, {"triangles", x.triangles}, {"through_body", x.throughBody}, {"through_cloth", x.throughCloth}, {"stretch_p95", x.stretchP95},
                     {"stretch_across_p95", x.acrossP95}, {"stretch_along_p95", x.alongP95}, {"slip_mm", 1000.0f * x.slip}, {"fold_share", x.foldShare},
                     {"standoff_median_mm", 1000.0f * x.standoffMedian}});
    return {{"findings", f}, {"major", r.major()}, {"minor", r.findings.size() - r.major()}, {"pieces", p}, {"triangles", r.triangles}, {"through_body", r.throughBody},
            {"through_cloth", r.throughCloth}, {"particles_inside", r.particlesInside}, {"stretch_p95", r.stretchP95}, {"seam_gap_max_mm", 1000.0f * r.seamGap},
            {"settled", r.settled}, {"penalty", r.penalty}, {"milliseconds", r.milliseconds},
            {"basis", "simulation of this pattern on the neutral avatar with estimated fabrics; levels are engineering choices, not physical limits"}};
}

} // namespace clo3d::inspect
