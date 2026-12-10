#pragma once
// Registered garment -> editable pattern conversion (phase 12; docs/engineering/PHASE_12_IMPLEMENTATION_REPORT.md).
//
// A registered garment is a pattern (clo3d::Garment: panels, edges with Curve2D, seams) plus one PanelArrangement per
// panel that places it around the body before the fit. The editable pattern model (PatternModel.h) can represent:
//   * edges that are straight lines or cubic Beziers (LineSegment2D, BezierCubic2D);
//   * the curved-plane arrangement (zCenter / curvature / curveLimitX / yOffset / back) and its own cone placement.
// Most generators place panels with C++ closures (PanelArrangement::mapping: leg tubes, sleeve cylinders, fit-pose
// transforms) or use other curve types (PolylineCurve2D, ArcCurve2D). Those cannot be serialised without changing what
// is built, so they are NOT converted: the capability says why, and the generator-backed garment stays the valid form.
// No approximation is ever labelled editable.
//
// A conversion is checked, not assumed: the converted pattern is built through the pattern path and its construction
// fingerprint (flat + placed mesh, normals, sewing) is compared with the generator's. The report lists every
// simulation / fit setting that the pattern path does not carry over.
#include "GarmentDocument.h"
#include <set>
#include <string>
#include <vector>

namespace clo3d::conv {

struct Capability {
    std::string style;
    bool convertible = false;
    std::string code;     // EXACT | PLACEMENT_NOT_SERIALIZABLE | CURVE_NOT_REPRESENTABLE | NOT_A_REGISTERED_STYLE
    std::string reason;
};

// Per style, from the generators' construction code (verified at run time by convertGarment for the convertible ones).
inline Capability capability(const std::string& style) {
    if (style == "aline_skirt")
        return {style, true, "EXACT", "2 panels, straight edges, curved-plane arrangements (AvatarGarments::skirtLayout)"};
    if (style == "fitted_tee")
        return {style, true, "EXACT", "2 panels, straight and cubic edges, curved-plane arrangements (AvatarGarments::fittedTeeLayout)"};
    if (style == "jeans" || style == "shorts" || style == "boxer_shorts")
        return {style, false, "PLACEMENT_NOT_SERIALIZABLE",
                "TrouserGarments places the leg panels on leg tubes and the waistband on a band path with generator closures "
                "(PanelArrangement::mapping), and the inseams are PolylineCurve2D profiles; the pattern model has neither"};
    if (style == "briefs")
        return {style, false, "PLACEMENT_NOT_SERIALIZABLE",
                "BriefsGarments maps the front, back and gusset through a fit-pose transform and the leg bindings around the leg "
                "openings with generator closures"};
    if (style == "boxer_briefs")
        return {style, false, "PLACEMENT_NOT_SERIALIZABLE",
                "BoxerBriefsGarments reuses the trouser leg closures and places the gusset and hem bands with closures"};
    if (style == "blouse" || style == "setin_tee")
        return {style, false, "PLACEMENT_NOT_SERIALIZABLE",
                "set-in sleeves are wrapped on cylinders around the A-pose arm joints by generator closures"};
    if (style == "revised_skirt")
        return {style, false, "CURVE_NOT_REPRESENTABLE",
                "the half-circle skirt's waist and hem are circular arcs (ArcCurve2D) wrapped by a cone closure; the pattern model "
                "has straight and cubic edges only"};
    return {style, false, "NOT_A_REGISTERED_STYLE", "'" + style + "' is not a registered garment style"};
}

inline std::vector<Capability> capabilities() {
    std::vector<Capability> out;
    for (const std::string& k : doc::supportedGarmentKinds())
        if (doc::isRegisteredStyle(k)) out.push_back(capability(k));
    return out;
}

// Exact conversion of an engine pattern + arrangements. Returns false (and the reasons) if anything cannot be
// represented; `out` is then untouched.
inline bool garmentToPattern(const Garment& g, const std::vector<PanelArrangement>& arr, const std::vector<std::string>& bandEdgeNames,
                             int fitPoseClip, pat::PatternData& out, std::vector<std::string>& unsupported) {
    unsupported.clear();
    if (arr.size() != g.panels.size()) { unsupported.push_back("arrangement count differs from the panel count"); return false; }
    pat::PatternData d;
    uint64_t maxId = 0;
    for (const Panel& p : g.panels) {
        maxId = std::max<uint64_t>(maxId, p.id.value);
        for (const Edge& e : p.semanticEdges) maxId = std::max<uint64_t>(maxId, e.id.value);
    }
    for (const Seam& s : g.seams) maxId = std::max<uint64_t>(maxId, s.id.value);
    d.nextId = maxId + 1;
    for (size_t pi = 0; pi < g.panels.size(); ++pi) {
        const Panel& panel = g.panels[pi];
        const PanelArrangement& a = arr[pi];
        if (a.mapping || a.outwardHint) unsupported.push_back("panel '" + panel.name + "': placed by a generator closure");
        pat::Piece piece;
        piece.id = panel.id.value;
        piece.name = panel.name;
        piece.grainStart = panel.grainline.start;
        piece.grainEnd = panel.grainline.end;
        piece.placement.mode = "plane";
        piece.placement.yReference = "absolute";
        piece.placement.zCenter = a.zCenter;
        piece.placement.curvature = a.curvature;
        piece.placement.curveLimitX = a.curveLimitX;
        piece.placement.yOffset = a.yOffset;
        piece.placement.back = a.back;
        const size_t n = panel.semanticEdges.size();
        for (size_t k = 0; k < n; ++k) {
            const Edge& e = panel.semanticEdges[k];
            const Edge& next = panel.semanticEdges[(k + 1) % n];
            if (!e.curve) { unsupported.push_back("panel '" + panel.name + "' edge '" + e.name + "': no curve"); continue; }
            pat::EdgeData ed;
            ed.id = e.id.value;
            ed.name = e.name;
            ed.seamAllowanceMm = e.seamAllowanceMM;
            ed.notches = e.notchPositions;
            ed.band = std::find(bandEdgeNames.begin(), bandEdgeNames.end(), e.name) != bandEdgeNames.end();
            Vec2 start{0.0f}, end{0.0f};
            if (const auto* l = dynamic_cast<const LineSegment2D*>(e.curve.get())) {
                start = l->p0; end = l->p1;
            } else if (const auto* b = dynamic_cast<const BezierCubic2D*>(e.curve.get())) {
                start = b->p0; end = b->p3;
                ed.curved = true; ed.c1 = b->p1; ed.c2 = b->p2;
            } else {
                unsupported.push_back("panel '" + panel.name + "' edge '" + e.name + "': curve type not representable (straight and cubic only)");
                continue;
            }
            // The outline must be a closed chain: this edge's end is the next edge's start (exactly).
            Vec2 nextStart{0.0f};
            if (const auto* l = dynamic_cast<const LineSegment2D*>(next.curve.get())) nextStart = l->p0;
            else if (const auto* b = dynamic_cast<const BezierCubic2D*>(next.curve.get())) nextStart = b->p0;
            else nextStart = next.curve ? next.curve->evaluate(0.0f) : end;
            if (end != nextStart) unsupported.push_back("panel '" + panel.name + "' edge '" + e.name + "': outline is not a closed chain");
            piece.vertices.push_back({d.allocId(), start});
            piece.edges.push_back(ed);
        }
        for (const InternalLine& il : panel.internalLines) {
            pat::InternalLine pl;
            pl.id = d.allocId();
            pl.type = il.type == InternalLineType::FOLD_LINE ? "fold" : il.type == InternalLineType::DART ? "dart" : "cut";
            if (il.curve) pl.points = {il.curve->evaluate(0.0f), il.curve->evaluate(1.0f)};
            piece.lines.push_back(pl);
        }
        d.pieces.push_back(std::move(piece));
    }
    for (const Seam& s : g.seams) d.seams.push_back({s.id.value, {s.panelA.value, s.edgeA.value}, {s.panelB.value, s.edgeB.value}});
    d.fitPose = fitPoseClip == MotionController::kAPoseClip ? "a_pose" : fitPoseClip == MotionController::kTrouserFitClip ? "trouser_fit" : "bind";
    if (!unsupported.empty()) return false;
    out = std::move(d);
    return true;
}

struct ConversionResult {
    bool ok = false;
    std::string errorCode, errorMessage;
    pat::PatternData pattern;
    uint64_t generatorFingerprint = 0, patternFingerprint = 0;
    bool constructionIdentical = false;
    nlohmann::json settingDifferences = nlohmann::json::array();   // generator setting the pattern path does not carry over
};

// Converts the registered style of `component` (a single-garment document, e.g. doc::componentDocument) into an
// editable pattern and verifies it by building both.
inline ConversionResult convertRegistered(const doc::GarmentDocument& component, const BodyLandmarks& L,
                                          const std::array<Vec3, kSmplJointCount>& aPoseJoints) {
    ConversionResult r;
    const Capability cap = capability(component.garmentKind);
    if (!cap.convertible) { r.errorCode = "CONVERSION_UNSUPPORTED"; r.errorMessage = component.garmentKind + ": " + cap.reason; return r; }
    const float sp = component.simulation.meshSpacingM;
    PanelArrangement front, back;
    const Garment g = component.garmentKind == "aline_skirt" ? AvatarGarments::skirtLayout(L, front, back) : AvatarGarments::fittedTeeLayout(L, front, back);
    doc::GarmentDocument reg = component;
    AvatarGarment generator;
    const doc::ValidationResult gb = doc::buildGarment(reg, L, aPoseJoints, generator);
    if (!gb.valid) { r.errorCode = gb.errorCode; r.errorMessage = gb.errorMessage; return r; }
    std::vector<std::string> unsupported;
    if (!garmentToPattern(g, {front, back}, generator.fit.bandEdges, generator.fitPoseClip, r.pattern, unsupported)) {
        r.errorCode = "CONVERSION_UNSUPPORTED";
        r.errorMessage = unsupported.front() + (unsupported.size() > 1 ? " (+" + std::to_string(unsupported.size() - 1) + " more)" : "");
        return r;
    }
    // Verify: build the pattern through the pattern path.
    doc::GarmentDocument pd = doc::createDefault("pattern", component.name);
    pd.fabrics = component.fabrics.empty() ? pd.fabrics : component.fabrics;
    pd.simulation = component.simulation;
    pd.pattern = r.pattern;
    AvatarGarment built;
    const doc::ValidationResult pb = doc::buildGarment(pd, L, aPoseJoints, built);
    if (!pb.valid) { r.errorCode = "CONVERSION_FAILED"; r.errorMessage = "the converted pattern does not build: " + pb.errorMessage; return r; }
    r.generatorFingerprint = doc::computeSewnFingerprint(generator.sewn);
    r.patternFingerprint = doc::computeSewnFingerprint(built.sewn);
    r.constructionIdentical = r.generatorFingerprint == r.patternFingerprint;
    (void)sp;
    auto diff = [&](const char* name, double a, double b) {
        if (a != b) r.settingDifferences.push_back({{"setting", name}, {"generator", a}, {"pattern", b}});
    };
    const ClothSimSettings& gs = generator.sim;
    const ClothSimSettings& ps = built.sim;
    diff("sim.density", gs.density, ps.density);
    diff("sim.stretchStiffness", gs.stretchStiffness, ps.stretchStiffness);
    diff("sim.bendingStiffness", gs.bendingStiffness, ps.bendingStiffness);
    diff("sim.friction", gs.friction, ps.friction);
    diff("sim.thickness", gs.thickness, ps.thickness);
    diff("sim.substeps", gs.substeps, ps.substeps);
    diff("sim.iterations", gs.iterations, ps.iterations);
    diff("sim.particleRadius", gs.particleRadius, ps.particleRadius);
    diff("sim.postCollisionSeamPasses", gs.postCollisionSeamPasses, ps.postCollisionSeamPasses);
    diff("sim.bodyFrictionSubstepReference", gs.bodyFrictionSubstepReference, ps.bodyFrictionSubstepReference);
    diff("fit.bandEdges.count", double(generator.fit.bandEdges.size() ? 1 : 0), double(built.fit.bandEdges.size() ? 1 : 0));
    diff("fit.fitPoseClip", generator.fitPoseClip, built.fitPoseClip);
    diff("fit.maxSteps", generator.fit.maxSteps, built.fit.maxSteps);
    diff("fit.seamClosingSteps", generator.fit.seamClosingSteps, built.fit.seamClosingSteps);
    if (!generator.details.empty()) r.settingDifferences.push_back({{"setting", "details"}, {"generator", "render-only garment details"}, {"pattern", "none"}});
    if (!r.constructionIdentical) {
        r.errorCode = "CONVERSION_NOT_IDENTICAL";
        r.errorMessage = "the converted pattern builds a different construction (fingerprint " + doc::hex64(r.patternFingerprint) +
                         " vs generator " + doc::hex64(r.generatorFingerprint) + ")";
        return r;
    }
    r.ok = true;
    return r;
}

} // namespace clo3d::conv
