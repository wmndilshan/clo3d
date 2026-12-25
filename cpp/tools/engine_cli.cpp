// clo3d_engine_cli: JSON-in / JSON-out access to the C++ engine for the Python control plane (agent tools, API).
//
// 2026-12-04: reconstructed. The working-tree file had been corrupted after the 2026-11-24 build (two versions of the
// same functions interleaved, statements outside any function; it no longer compiled). The corrupted file is preserved
// outside the repository (D:\clo3d-p11\preserved\engine_cli.cpp.corrupted-as-found-2026-12-04). This version keeps every
// operation and response field of both versions (the 2026-11-23 analysis operations and the 2026-11-24 document
// operations, as the Python agent and its tests use them) and adds the unified design-command operations.
//
// Operations handled here (before the CAD tool registry):
//   engine_capabilities, list_simulation_garments
//   fit_garment / analyze_garment_motion {garment | document | document_path, clips?, quality?, clearance?}
//   document_fit / document_analyze_motion  (aliases taking a document)
//   document_create {garment_kind, name?, template? (pattern: aline_skirt | blank), material_preset?, quality?,
//                    style_overrides?, build?, save_path?}
//   document_load {path, build?, check_assets?}     document_save {path, document | source_path}
//   document_validate {document | path}            document_list_parameters {document | path | garment_kind}
//   document_update_parameter {document | path, parameter + value | changes, dry_run?, save?, build?}
//   document_compare {before_document | before_path, after_document | after_path, before_analysis?, after_analysis?}
//   document_apply_command {document | path, command | commands[], dry_run?, build?, save?}   (PatternCommands.h)
//   document_pattern_view {document | path}
// Phase 12 (outfits, schema v4; PHASE_12_IMPLEMENTATION_REPORT.md):
//   garment_library {}                              the registered styles, parameters, conversion capability
//   document_create {garment_kind: "outfit", name?, garments?: [add_garment arguments], build?, save_path?}
//   document_outfit_view {document | path}         garments, fabrics, scene, issues
//   document_wrap_outfit {document | path, save_path?}   explicit single garment -> one-garment outfit
//   document_undo {path, dry_run?, save?}          restores the state before the last saved change as a new revision
//   document_fit / document_analyze_motion on an outfit: layered build (OutfitBuilder.h), per-garment metrics
// Saving over an existing file (save / save_path) first keeps the previous state in <path>.history/rev-<N>.json, which
// document_undo restores; nothing in the history directory is ever deleted.
// With "stream": true at the request root, progress events are written as one compact JSON object per line
// ({"event":"progress",...}) and the result as the last line ({"event":"result",...}); otherwise the result alone.
// Nothing here changes physics equations, the 8 mm collision offset, limits, waivers or estimated material values.
#include "ToolRegistry.h"
#include "fitting/DocumentLifecycle.h"
#include "fitting/GarmentEngineeringAnalysis.h"
#include "fitting/GarmentInspector.h"
#include "fitting/PatternCommands.h"
#include "fitting/OutfitBuilder.h"
#include "fitting/OutfitAnalysis.h"
#include "rendering/TextureImage.h"
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <set>
#include <sstream>
#include <string>

namespace {

namespace doc = clo3d::doc;
namespace texture = clo3d::texture;
constexpr const char* kAnalysisVersion = "1.2";

nlohmann::json makeError(const std::string& msg, const std::string& code = "ENGINE_ERROR", uint64_t rev = 0) {
    return {{"success", false}, {"currentRevision", rev}, {"data", nlohmann::json::object()}, {"error", msg}, {"errorCode", code}};
}

nlohmann::json resultToJson(const clo3d::ToolResult& res) {
    return {{"success", res.success}, {"currentRevision", res.currentRevision},
            {"data", res.data.is_null() ? nlohmann::json::object() : res.data}, {"error", res.error}, {"errorCode", res.errorCode}};
}

nlohmann::json provenance() {
    return {
        {"engine", "clo3d C++ CPU XPBD solver (production path, the one the registered tests run)"},
        {"measurement", "MotionClothHarness test::run: every frame; Limits{} general engineering limits"},
        {"materials", "ESTIMATED fabric presets, not calibrated against measurements (AGENTS.md)"},
        {"avatar", "SMPL neutral body; skinned deformation NOT validated against human measurements"},
        {"limits", "simulation engineering limits (stretch p95 0.20, penetration 2%, depth 15 mm, seam gap 15 mm); NOT validated physical tolerances"},
        {"physical_validation", "NOT_VALIDATED (PHYSICAL_VALIDATION_ROADMAP.md)"},
        {"build", std::string("compiler ") + __VERSION__}};
}

std::string assetDir() {
    const char* e = std::getenv("CLO3D_ASSET_DIR");
    return (e && *e) ? std::string(e) : std::string(CLO3D_ASSET_DIR);
}

std::string hex64(uint64_t v) { char b[24]; std::snprintf(b, sizeof(b), "%016llx", static_cast<unsigned long long>(v)); return b; }

nlohmann::json ok(const nlohmann::json& data) {
    return {{"success", true}, {"currentRevision", 0}, {"data", data}, {"error", ""}, {"errorCode", ""}};
}

void emit(bool stream, const nlohmann::json& result) {
    if (stream) { nlohmann::json j = result; j["event"] = "result"; std::cout << j.dump() << std::endl; }
    else std::cout << result.dump(2) << std::endl;
}

void progress(bool stream, int completed, int total, const std::string& stage, const nlohmann::json& detail = nlohmann::json::object()) {
    if (!stream) return;
    std::cout << nlohmann::json{{"event", "progress"}, {"completed", completed}, {"total", total}, {"stage", stage}, {"detail", detail}}.dump() << std::endl;
}

nlohmann::json fitJson(const clo3d::analysis::FitOutcome& f) {
    const auto& r = f.report;
    return {{"fingerprint", hex64(f.fingerprint)}, {"particles", f.particles}, {"triangles", f.triangles}, {"seams", f.seams},
            {"steps", r.steps}, {"converged", r.converged}, {"finite", r.finite},
            {"seam_gap_max_mm", r.maxSeamGap * 1000.0f}, {"stretch_p95", r.strain.p95}, {"stretch_max", r.strain.max},
            {"penetrating", r.penetration.penetrating}, {"particles_checked", r.penetration.particles},
            {"fit_stretch_gate", f.fitStretchGate}, {"fit_check_pass", f.gatePass}, {"fit_check_detail", f.gateDetail},
            {"milliseconds", f.milliseconds}};
}

// GarmentInspector.h on a fitted garment: what is wrong, where, and which design property acts on it.
nlohmann::json inspectionJson(const clo3d::GarmentSimulation& fitted, const clo3d::DeformableBodyCollider& collider, const clo3d::analysis::FitOutcome& fit,
                              const std::vector<std::string>& pieceNames) {
    if (!fit.report.finite) return nullptr;
    return clo3d::inspect::toJson(clo3d::inspect::inspectFit(fitted, collider, pieceNames, fit.report.converged));
}

nlohmann::json clipJson(const clo3d::analysis::ClipOutcome& c) {
    const auto& r = c.result;
    nlohmann::json gates = nlohmann::json::array();
    for (const auto& g : c.gates)
        gates.push_back({{"metric", g.name}, {"value", g.value}, {"limit", g.limit}, {"margin", g.limit - g.value},
                         {"status", g.waived ? (g.pass ? "PASS" : "WAIVED") : (g.pass ? "PASS" : "FAIL")},
                         {"registered_waiver", g.waived}, {"near_limit", g.nearLimit}, {"sensitivity_band", g.band}, {"time_s", g.timeSeconds}});
    nlohmann::json j = {{"clip", c.clip}, {"substeps", c.substeps}, {"frames", r.frames}, {"finite", r.finite},
                        {"classification", c.classification}, {"within_limits", c.withinLimits}, {"pass_with_registered_waivers", c.passWithWaivers},
                        {"metrics", {{"stretch_p95_worst", r.worstP95}, {"stretch_p95_time_s", r.worstP95Time}, {"stretch_max_worst", r.worstMax},
                                     {"stretch_fit_p95_worst", r.worstFitP95}, {"penetrating_worst", r.worstPenetrating}, {"particles", r.particles},
                                     {"penetration_fraction_worst", r.worstFraction}, {"depth_max_mm", r.worstDepth * 1000.0f},
                                     {"seam_gap_max_mm", r.worstGap * 1000.0f}, {"speed_max", r.maxSpeed}, {"worst_stretch_panel", r.worstP95Panel},
                                     {"worst_penetration_body_segment", r.worstPenetratingSegment >= 0 && r.worstPenetratingSegment < clo3d::kSmplJointCount
                                                                            ? clo3d::kSmplJointNames[r.worstPenetratingSegment] : "none"},
                                     {"step_ms_mean", r.stepMs}}},
                        {"gates", gates}, {"milliseconds", c.milliseconds}};
    if (r.clearance.measured) {
        const auto& s = r.clearance;
        j["clearance"] = {{"level", s.level}, {"note", "supplementary, reporting only; not part of any gate"},
                          {"tris_intersecting_worst", s.trisIntersectingWorst}, {"tris_hidden_worst", s.trisHiddenWorst},
                          {"edges_intersecting_worst", s.edgesCrossWorst}, {"edges_hidden_worst", s.edgesHiddenWorst},
                          {"frames_with_intersection", s.framesWithIntersection}, {"swept_crossings", s.sweptCrossings()},
                          {"tunnelling_vertices", s.tunnellingVertices}, {"indeterminate_worst", s.indeterminateWorst},
                          {"swept_indeterminate", s.sweptIndeterminate}, {"min_vertex_clearance_mm", s.minVertexSd * 1000.0f},
                          {"worst_region", s.worstSegment >= 0 && s.worstSegment < clo3d::kSmplJointCount ? clo3d::kSmplJointNames[s.worstSegment] : "none"}};
    }
    return j;
}

nlohmann::json paramSpecsJson(const doc::GarmentDocument& d) {
    nlohmann::json arr = nlohmann::json::array();
    for (const auto& s : doc::listParameters(d))
        arr.push_back({{"name", s.name}, {"label", s.label}, {"type", s.kind}, {"unit", s.unit}, {"min", s.minVal}, {"max", s.maxVal},
                       {"value", s.currentValue}, {"read_only", s.readOnly}});
    return arr;
}

bool loadDocFromParams(const nlohmann::json& p, const std::string& docKey, const std::string& pathKey, doc::GarmentDocument& out,
                       std::string& err, std::string& code) {
    if (p.contains(docKey) && p[docKey].is_object()) {
        const auto vr = doc::fromJson(p[docKey], out);
        if (!vr.valid) { err = vr.errorMessage; code = vr.errorCode; return false; }
        return true;
    }
    if (p.contains(pathKey) && p[pathKey].is_string()) {
        const auto vr = doc::loadFromFile(p[pathKey].get<std::string>(), out);
        if (!vr.valid) { err = vr.errorMessage; code = vr.errorCode; return false; }
        return true;
    }
    err = "missing object '" + docKey + "' or string '" + pathKey + "'";
    code = "INVALID_ARGUMENTS";
    return false;
}

// Body context for design commands (templates, conversion) and outfit construction: the SMPL body and its A-pose
// joints. Loaded once per request, only when needed.
// Render-only fabric texture references: report whether each referenced image can be decoded (relative references
// are resolved against the document's folder; absolute references are reported but not opened from the engine, so an
// agent-authored document cannot probe arbitrary files). Never affects simulation.
// The saved location of the document being inspected: "path", or for an in-memory "document" the optional
// "document_path" (the session's saved project path; only used to resolve relative texture references).
std::string documentPathParam(const nlohmann::json& params) {
    for (const char* k : {"path", "document_path"})
        if (params.contains(k) && params[k].is_string()) return params[k].get<std::string>();
    return std::string();
}

nlohmann::json textureStatus(const doc::GarmentDocument& d, const std::string& documentPath) {
    nlohmann::json arr = nlohmann::json::array();
    const std::filesystem::path dir = documentPath.empty() ? std::filesystem::path() : std::filesystem::path(documentPath).parent_path();
    for (const auto& f : d.fabrics) {
        if (f.visual.textureAsset.empty()) continue;
        nlohmann::json e = {{"fabric", f.id}, {"reference", f.visual.textureAsset}, {"scale_m", f.visual.textureScaleM},
                            {"rotation_deg", f.visual.textureRotationDeg}, {"render_only", true}};
        if (std::filesystem::path(f.visual.textureAsset).is_absolute()) {
            e["status"] = "NOT_CHECKED_ABSOLUTE";
        } else if (documentPath.empty()) {
            e["status"] = "NOT_CHECKED_UNSAVED";
        } else {
            texture::Image img;
            const auto r = texture::loadFile(texture::resolveReference(f.visual.textureAsset, dir), img);
            e["status"] = r.ok ? "OK" : r.code;
            if (r.ok) { e["width"] = img.width; e["height"] = img.height; } else e["message"] = r.message;
        }
        arr.push_back(e);
    }
    return arr;
}

struct BodyContext {
    clo3d::analysis::Session session;
    std::array<clo3d::Vec3, clo3d::kSmplJointCount> joints{};
    doc::DesignContext ctx;
    bool load(std::string& err) {
        if (session.ok) return true;
        session = clo3d::analysis::loadBodySession(assetDir());
        if (!session.ok) { err = session.error; return false; }
        clo3d::MotionController aPose;
        aPose.initialize(session.body.renderMesh, session.body.rig);
        aPose.holdClipPose(clo3d::MotionController::kAPoseClip);
        joints = aPose.evaluation().jointPositions;
        ctx = {&session.body.landmarks, &joints};
        return true;
    }
};

// Construction check of any document (records the construction metadata): single garments through the engine
// analysis path, outfits through the outfit plan (every visible garment built; the outfit pose composed and, where a
// garment's own pose differs, its arrangement transferred; settings resolved).
bool checkConstruction(BodyContext& b, doc::GarmentDocument& d, std::string& err, std::string& code, nlohmann::json* planOut = nullptr) {
    if (!b.load(err)) { code = "ASSETS_UNAVAILABLE"; return false; }
    if (d.garmentKind == "outfit") {
        const clo3d::outfit::Plan p = clo3d::outfit::plan(d, b.session.body.landmarks, b.joints, &b.session.body);
        if (!p.ok) { err = p.errorMessage; code = p.errorCode; return false; }
        clo3d::outfit::recordConstruction(d, p);
        if (planOut) *planOut = clo3d::outfit::planToJson(p);
        return true;
    }
    clo3d::AvatarGarment g;
    if (!clo3d::analysis::buildGarmentFromDocument(b.session, d, g, err, &code)) { if (code.empty()) code = "CONSTRUCTION_FAILED"; return false; }
    return true;
}

bool buildable(const doc::GarmentDocument& d) {
    if (d.garmentKind == "pattern") return !d.pattern.pieces.empty();
    if (d.garmentKind == "outfit") return std::any_of(d.instances.begin(), d.instances.end(), [](const doc::GarmentInstance& i) { return i.visible; });
    return true;
}

nlohmann::json designView(const doc::GarmentDocument& d) {
    return d.garmentKind == "outfit" ? doc::outfitView(d) : doc::patternView(d);
}

// Keeps the state being overwritten in <path>.history/ (rev-<N>.json; never overwritten, never deleted): the rule shared
// with the desktop, doc::lifecycle::keepOverwrittenFile.
std::string historyDir(const std::string& path) { return doc::lifecycle::historyDir(path); }
doc::ValidationResult saveWithHistory(const std::string& path, const doc::GarmentDocument& d) {
    std::string kept, err;
    if (!doc::lifecycle::keepOverwrittenFile(path, kept, err)) return doc::ValidationResult::fail("IO_ERROR", "path", err);
    return doc::saveToFile(path, d);
}

nlohmann::json documentFabricProvenance(const doc::GarmentDocument& d) {
    nlohmann::json a = nlohmann::json::array();
    for (const auto& f : d.fabrics)
        a.push_back({{"fabric", f.id}, {"physicalPreset", f.physical.presetId}, {"provenanceStatus", doc::provenanceToString(f.physical.provenanceStatus)}});
    return a;
}

// Returns true if the request was an analysis or document operation (and has been answered).
bool handleAnalysis(const nlohmann::json& root, const std::string& name, const nlohmann::json& params, int& exitCode) {
    using namespace clo3d::analysis;
    static const std::set<std::string> ops = {
        "engine_capabilities", "list_simulation_garments", "fit_garment", "analyze_garment_motion", "document_create", "document_load",
        "document_save", "document_validate", "document_list_parameters", "document_update_parameter", "document_compare", "document_fit",
        "document_analyze_motion", "document_apply_command", "document_pattern_view", "garment_library", "document_outfit_view",
        "document_wrap_outfit", "document_undo", "document_outfit_plan", "fabric_records", "fabric_measurement_check"};
    if (!ops.count(name)) return false;
    const bool stream = root.value("stream", false);
    auto fail = [&](const std::string& msg, const std::string& code, const nlohmann::json& data = nlohmann::json::object()) {
        nlohmann::json j = makeError(msg, code);
        j["data"] = data;
        emit(stream, j);
        exitCode = 0;   // a handled rejection, as the CAD tools
        return true;
    };
    const std::string actor = params.value("actor", std::string("user"));
    const std::string source = params.value("source", std::string("engine_cli"));

    if (name == "engine_capabilities") {
        nlohmann::json garments = nlohmann::json::array();
        for (const auto& e : catalog()) garments.push_back(e.id);
        emit(stream, ok({{"analysis_version", kAnalysisVersion},
                         {"operations", {"list_simulation_garments", "fit_garment", "analyze_garment_motion", "document_create", "document_load",
                                         "document_save", "document_validate", "document_list_parameters", "document_update_parameter",
                                         "document_compare", "document_fit", "document_analyze_motion", "document_apply_command", "document_pattern_view",
                                         "garment_library", "document_outfit_view", "document_wrap_outfit", "document_undo", "document_outfit_plan", "fabric_records", "fabric_measurement_check"}},
                         {"garments", garments}, {"document_garments", doc::supportedGarmentKinds()},
                         {"design_commands", doc::designCommandOps()}, {"pattern_templates", {"aline_skirt", "blank"}},
                         {"document_schema_version", doc::kCurrentSchemaVersion}, {"outfit_max_garments", doc::kMaxOutfitInstances},
                         {"qualities", {"accurate", "interactive"}}, {"clearance_levels", {0, 1, 2}}, {"provenance", provenance()}}));
        return true;
    }
    if (name == "fabric_records") {
        nlohmann::json list = nlohmann::json::array();
        for (const auto& r : clo3d::measured::library()) list.push_back({{"id", r.id}, {"name", r.name}, {"construction", r.construction}, {"data_origin", r.origin}});
        emit(stream, ok({{"records", list}, {"provenance", provenance()}}));
        return true;
    }
    // A laboratory record: what the solver takes from it, what stays an estimate, and simulated strip tests beside its readings.
    if (name == "fabric_measurement_check") {
        using namespace clo3d;
        nlohmann::json given = params.value("record", nlohmann::json());
        if (params.contains("record_id") && params["record_id"].is_string()) {
            std::string error;
            given = measured::libraryRecord(params["record_id"].get<std::string>(), error);
            if (!error.empty()) return fail(error, "NOT_FOUND");
        }
        if (given.is_null() && params.contains("path") && params["path"].is_string()) {
            std::ifstream in(params["path"].get<std::string>(), std::ios::binary);
            if (!in) return fail("cannot read " + params["path"].get<std::string>(), "IO_ERROR");
            given = nlohmann::json::parse(in, nullptr, false);
        }
        if (!given.is_object()) return fail("give a fabric measurement 'record' (JSON object) or the 'path' of one", "INVALID_ARGUMENTS");
        FabricPresetId pid{};
        if (!doc::parseFabricPresetId(params.value("preset", std::string("woven_blouse")), pid)) return fail("unknown physical preset", "INVALID_MATERIAL");
        FabricSpecimenRecord record;
        clo3d::ValidationResult issues;
        if (!FabricMeasurementParser::parseJSON(given.dump(), record, issues)) {
            nlohmann::json list = nlohmann::json::array();
            for (const auto& i : issues.issues) list.push_back({{"code", i.code}, {"message", i.message}});
            return fail(issues.issues.empty() ? "unreadable record" : issues.issues.front().message, "INVALID_MEASUREMENT", {{"issues", list}});
        }
        const measured::Fabric f = measured::resolve(record, FabricPresets::get(pid));
        emit(stream, ok({{"specimen_id", record.specimenId}, {"data_origin", record.provenance.dataOrigin}, {"can_claim_validation", record.canClaimPhysicalValidation()},
                         {"audit_reason", record.provenance.auditReason}, {"properties", measured::propertiesJson(f)}, {"warnings", f.warnings},
                         {"check", measured::check(record, f)}, {"record", FabricMeasurementParser::serializeToJSON(record)}, {"provenance", provenance()}}));
        return true;
    }
    if (name == "list_simulation_garments") {
        nlohmann::json garments = nlohmann::json::array();
        for (const auto& e : catalog()) {
            nlohmann::json w = nlohmann::json::array();
            for (const auto& x : e.waivers) w.push_back({{"clip", x.clip}, {"stretch_p95", x.stretch}, {"penetration_fraction", x.fraction}});
            garments.push_back({{"id", e.id}, {"name", e.name}, {"description", e.description}, {"status", e.status},
                                {"fit_stretch_gate", e.fitStretchGate}, {"registered_waivers", w}});
        }
        nlohmann::json clips = nlohmann::json::array();
        const std::string dir = assetDir() + "/motions/zdecn";
        if (std::filesystem::is_directory(dir))
            for (const auto& f : clo3d::SmplMotionClip::listClips(dir)) clips.push_back(clo3d::SmplMotionClip::displayName(f));
        emit(stream, ok({{"garments", garments}, {"document_garments", doc::supportedGarmentKinds()}, {"clips", clips}, {"provenance", provenance()}}));
        return true;
    }

    if (name == "document_list_parameters") {
        doc::GarmentDocument d;
        if (params.contains("document") || params.contains("path")) {
            std::string err, code;
            if (!loadDocFromParams(params, "document", "path", d, err, code)) return fail(err, code);
        } else {
            const std::string kind = params.value("garment_kind", params.value("garment", std::string("boxer_briefs")));
            if (!doc::isSupportedGarmentKind(kind)) return fail("unknown garment_kind '" + kind + "'", "UNKNOWN_GARMENT");
            d = doc::createDefault(kind);
        }
        nlohmann::json out = {{"garment_kind", d.garmentKind}, {"parameters", paramSpecsJson(d)}, {"material", doc::toJson(d)["material"]},
                              {"provenance", provenance()}};
        if (d.garmentKind == "pattern") out["pattern_view"] = doc::patternView(d);
        emit(stream, ok(out));
        return true;
    }

    if (name == "document_create") {
        const std::string kind = params.value("garment_kind", params.value("garment", std::string()));
        if (kind.empty()) return fail("parameter 'garment_kind' is required", "INVALID_ARGUMENTS");
        if (!doc::isSupportedGarmentKind(kind)) return fail("unknown garment_kind '" + kind + "'", "UNKNOWN_GARMENT");
        const std::string customName = params.value("name", std::string());
        if (kind == "outfit") {
            BodyContext b;
            std::string err, code;
            if (!b.load(err)) return fail(err, "ASSETS_UNAVAILABLE");
            doc::GarmentDocument d;
            const doc::CommandResult cr = doc::createOutfitDocument(customName, params.value("garments", nlohmann::json()), d, &b.ctx, actor, source);
            if (!cr.ok) return fail(cr.errorMessage, cr.errorCode);
            nlohmann::json plan = nlohmann::json::object();
            if (params.value("build", true) && buildable(d) && !checkConstruction(b, d, err, code, &plan)) return fail(err, code);
            const std::string savePath = params.value("save_path", params.value("path", std::string()));
            if (!savePath.empty()) {
                const auto sr = saveWithHistory(savePath, d);
                if (!sr.valid) return fail(sr.errorMessage, sr.errorCode);
            }
            emit(stream, ok({{"document", doc::toJson(d)}, {"outfit_view", doc::outfitView(d)}, {"construction_plan", plan},
                             {"saved_path", savePath}, {"provenance", provenance()}}));
            return true;
        }
        doc::GarmentDocument d;
        Session body;
        if (kind == "pattern") {
            body = loadBodySession(assetDir());
            if (!body.ok) return fail(body.error, "ASSETS_UNAVAILABLE");
            const auto cr = doc::createPatternDocument(params.value("template", std::string("aline_skirt")), body.body.landmarks, d, customName, actor, source);
            if (!cr.valid) return fail(cr.errorMessage, cr.errorCode);
        } else {
            d = doc::createDefault(kind, customName, actor, source);
        }
        auto resetToRevisionOne = [&]() { d.revision = 1; if (d.revisionHistory.size() > 1) d.revisionHistory.erase(d.revisionHistory.begin() + 1, d.revisionHistory.end()); };
        if (params.contains("material_preset") && params["material_preset"].is_string()) {
            const auto mr = doc::setParameter(d, "material.presetId", params["material_preset"], false, actor, source);
            if (!mr.valid) return fail(mr.errorMessage, mr.errorCode);
            resetToRevisionOne();
        }
        if (params.contains("quality") && params["quality"].is_string()) {
            const auto qr = doc::setParameter(d, "simulation.quality", params["quality"], false, actor, source);
            if (!qr.valid) return fail(qr.errorMessage, qr.errorCode);
            resetToRevisionOne();
        }
        if (params.contains("style_overrides")) {
            if (!params["style_overrides"].is_object()) return fail("'style_overrides' must be an object", "INVALID_ARGUMENTS");
            for (const auto& [k, v] : params["style_overrides"].items()) {
                const auto pr = doc::setParameter(d, k, v, false, actor, source);
                if (!pr.valid) return fail(pr.errorMessage, pr.errorCode);
            }
        }
        const bool buildable = !(kind == "pattern" && d.pattern.pieces.empty());
        if (params.value("build", true) && buildable) {
            if (!body.ok) body = loadBodySession(assetDir());
            if (!body.ok) return fail(body.error, "ASSETS_UNAVAILABLE");
            clo3d::AvatarGarment g;
            std::string err, code;
            if (!buildGarmentFromDocument(body, d, g, err, &code)) return fail(err, code.empty() ? "CONSTRUCTION_FAILED" : code);
        }
        const std::string savePath = params.value("save_path", params.value("path", std::string()));
        if (!savePath.empty()) {
            // Phase 14: a document already at that path is kept (<path>.history/rev-N.json), as for outfits and every
            // other save; creating never silently destroys an existing document.
            const auto sr = saveWithHistory(savePath, d);
            if (!sr.valid) return fail(sr.errorMessage, sr.errorCode);
        }
        nlohmann::json out = {{"document", doc::toJson(d)}, {"parameters", paramSpecsJson(d)}, {"saved_path", savePath}, {"provenance", provenance()}};
        if (kind == "pattern") out["pattern_view"] = doc::patternView(d);
        emit(stream, ok(out));
        return true;
    }

    if (name == "document_validate") {
        doc::GarmentDocument d;
        std::string err, code;
        if (!loadDocFromParams(params, "document", "path", d, err, code)) return fail(err, code);
        if (params.value("check_assets", false)) {
            const auto ar = doc::validateAssets(d, assetDir());
            if (!ar.valid) return fail(ar.errorMessage, ar.errorCode);
        }
        nlohmann::json out = {{"valid", true}, {"document", doc::toJson(d)}, {"parameters", paramSpecsJson(d)}};
        if (d.garmentKind == "pattern") { out["pattern_view"] = doc::patternView(d); out["issues"] = doc::issuesToJson(doc::patternIssues(d)); }
        if (d.garmentKind == "outfit") { out["outfit_view"] = doc::outfitView(d); out["issues"] = doc::issuesToJson(doc::patternIssues(d)); }
        out["texture_status"] = textureStatus(d, documentPathParam(params));
        emit(stream, ok(out));
        return true;
    }

    if (name == "document_load") {
        if (!params.contains("path") || !params["path"].is_string()) return fail("parameter 'path' is required", "INVALID_ARGUMENTS");
        const std::string path = params["path"].get<std::string>();
        doc::GarmentDocument d;
        const auto lr = doc::loadFromFile(path, d);
        if (!lr.valid) return fail(lr.errorMessage, lr.errorCode);
        if (params.value("check_assets", false)) {
            const auto ar = doc::validateAssets(d, assetDir());
            if (!ar.valid) return fail(ar.errorMessage, ar.errorCode);
        }
        if (params.value("build", false) && buildable(d)) {
            BodyContext b;
            std::string err, code;
            if (!checkConstruction(b, d, err, code)) return fail(err, code);
        }
        nlohmann::json out = {{"document", doc::toJson(d)}, {"parameters", paramSpecsJson(d)}, {"loaded_path", path},
                              {"migrated_from_v1", d.metadata.migratedFromSchemaVersion == 1},
                              {"migrated_from_schema", d.metadata.migratedFromSchemaVersion}, {"provenance", provenance()}};
        if (d.garmentKind == "pattern") out["pattern_view"] = doc::patternView(d);
        if (d.garmentKind == "outfit") out["outfit_view"] = doc::outfitView(d);
        out["texture_status"] = textureStatus(d, path);
        emit(stream, ok(out));
        return true;
    }

    if (name == "document_save") {
        if (!params.contains("path") || !params["path"].is_string()) return fail("parameter 'path' is required", "INVALID_ARGUMENTS");
        doc::GarmentDocument d;
        std::string err, code;
        if (!loadDocFromParams(params, "document", "source_path", d, err, code)) return fail(err, code);
        const std::string path = params["path"].get<std::string>();
        const auto sr = saveWithHistory(path, d);
        if (!sr.valid) return fail(sr.errorMessage, sr.errorCode);
        emit(stream, ok({{"saved", true}, {"path", path}, {"document", doc::toJson(d)}}));
        return true;
    }

    if (name == "document_update_parameter") {
        doc::GarmentDocument baseDoc;
        std::string err, code;
        if (!loadDocFromParams(params, "document", "path", baseDoc, err, code)) return fail(err, code);
        const bool dryRun = params.value("dry_run", false);
        // One parameter (parameter + value) or several (changes: {name: value}), applied in order to one copy.
        std::vector<std::pair<std::string, nlohmann::json>> changes;
        if (params.contains("parameter")) {
            if (!params["parameter"].is_string() || !params.contains("value")) return fail("'parameter' (string) needs a 'value'", "INVALID_ARGUMENTS");
            changes.push_back({params["parameter"].get<std::string>(), params["value"]});
        }
        if (params.contains("changes")) {
            if (!params["changes"].is_object()) return fail("'changes' must be an object of parameter -> value", "INVALID_ARGUMENTS");
            for (const auto& [k, v] : params["changes"].items()) changes.push_back({k, v});
        }
        if (changes.empty()) return fail("no change given: use 'parameter' + 'value' or 'changes'", "INVALID_ARGUMENTS");
        doc::GarmentDocument updated = baseDoc;
        std::vector<doc::ParameterDelta> applied;
        for (const auto& [k, v] : changes) {
            doc::ParameterDelta delta;
            const auto pr = doc::setParameter(updated, k, v, false, actor, source, &delta);
            if (!pr.valid) return fail(pr.errorMessage, pr.errorCode);
            applied.push_back(delta);
        }
        const std::string beforeFp = baseDoc.construction.fingerprintHex;
        std::string afterFp = updated.construction.fingerprintHex;
        if (params.value("build", true) && buildable(updated)) {
            BodyContext b;
            if (!checkConstruction(b, updated, err, code)) return fail(err, code);
            afterFp = updated.construction.fingerprintHex;
        }
        const std::string filePath = params.value("path", std::string());
        bool savedToDisk = false;
        if (!dryRun && params.value("save", false) && !filePath.empty()) {
            const auto sr = saveWithHistory(filePath, updated);
            if (!sr.valid) return fail(sr.errorMessage, sr.errorCode);
            savedToDisk = true;
        }
        nlohmann::json chJson = nlohmann::json::array();
        for (const auto& dlt : applied) chJson.push_back({{"param", dlt.param}, {"before", dlt.before}, {"after", dlt.after}});
        emit(stream, ok({{"dry_run", dryRun}, {"requires_approval", dryRun}, {"saved_to_disk", savedToDisk}, {"path", filePath},
                         {"before_revision", baseDoc.revision}, {"after_revision", updated.revision}, {"before_fingerprint", beforeFp},
                         {"after_fingerprint", afterFp}, {"changes", chJson}, {"document", dryRun ? doc::toJson(baseDoc) : doc::toJson(updated)},
                         {"proposed_document", doc::toJson(updated)}, {"parameters", paramSpecsJson(updated)}, {"provenance", provenance()}}));
        return true;
    }

    if (name == "document_apply_command") {
        doc::GarmentDocument baseDoc;
        std::string err, code;
        if (!loadDocFromParams(params, "document", "path", baseDoc, err, code)) return fail(err, code);
        // Optional: commands made for one revision are refused for any other.
        if (params.contains("expected_document_revision") &&
            (!params["expected_document_revision"].is_number_unsigned() || params["expected_document_revision"].get<uint64_t>() != baseDoc.revision))
            return fail("the document is at revision " + std::to_string(baseDoc.revision) + ", not the one these commands were made for", "DOCUMENT_CHANGED");
        nlohmann::json commands = nlohmann::json::array();
        if (params.contains("command")) commands.push_back(params["command"]);
        if (params.contains("commands")) {
            if (!params["commands"].is_array()) return fail("'commands' must be an array", "INVALID_ARGUMENTS");
            for (const auto& c : params["commands"]) commands.push_back(c);
        }
        if (commands.empty() || commands.size() > 64) return fail("give one 'command' or 1-64 'commands'", "INVALID_ARGUMENTS");
        const bool dryRun = params.value("dry_run", false);
        // Body context only when a command or the construction check needs it (templates, conversion, outfits).
        BodyContext body;
        bool needsBody = params.value("build", true) || baseDoc.garmentKind == "outfit";
        for (const auto& c : commands)
            if (c.is_object() && (c.value("op", std::string()) == "compose_garment" || c.value("op", std::string()) == "add_garment" || c.value("op", std::string()) == "convert_garment_to_pattern")) needsBody = true;
        if (needsBody && !body.load(err)) return fail(err, "ASSETS_UNAVAILABLE");
        // All commands are applied in order to one copy; any failure leaves the document unchanged (atomic).
        doc::GarmentDocument working = baseDoc;
        nlohmann::json results = nlohmann::json::array();
        for (size_t i = 0; i < commands.size(); ++i) {
            const doc::CommandResult r = doc::applyDesignCommand(working, commands[i], false, actor, source, needsBody ? &body.ctx : nullptr);
            results.push_back({{"index", i}, {"ok", r.ok}, {"summary", r.summary}, {"created", r.created}, {"errorCode", r.errorCode}, {"error", r.errorMessage}});
            if (!r.ok)
                return fail("command " + std::to_string(i) + " (" + commands[i].value("op", std::string("?")) + ") rejected: " + r.errorMessage, r.errorCode,
                            {{"results", results}, {"issues", doc::issuesToJson(r.issues)}, {"document", doc::toJson(baseDoc)}});
        }
        std::string beforeFp = baseDoc.construction.fingerprintHex, afterFp;
        nlohmann::json construction = nlohmann::json::object();
        nlohmann::json plan = nlohmann::json::object();
        if (params.value("build", true) && buildable(working)) {
            if (!checkConstruction(body, working, err, code, &plan))
                return fail("the edited " + std::string(working.garmentKind == "outfit" ? "outfit" : "pattern") + " does not construct: " + err,
                            code.empty() ? "CONSTRUCTION_FAILED" : code,
                            {{"results", results}, {"issues", doc::issuesToJson(doc::patternIssues(working))}, {"document", doc::toJson(baseDoc)}});
            construction = doc::toJson(working)["construction"];
        }
        afterFp = working.construction.fingerprintHex;
        const std::string filePath = params.value("path", std::string());
        bool savedToDisk = false;
        if (!dryRun && params.value("save", false)) {
            if (filePath.empty()) return fail("save requested but no 'path' given", "MISSING_SAVE_PATH");
            const auto sr = saveWithHistory(filePath, working);
            if (!sr.valid) return fail(sr.errorMessage, sr.errorCode);
            savedToDisk = true;
        }
        emit(stream, ok({{"dry_run", dryRun}, {"requires_approval", dryRun}, {"saved_to_disk", savedToDisk}, {"path", filePath},
                         {"before_revision", baseDoc.revision}, {"after_revision", dryRun ? baseDoc.revision : working.revision},
                         {"proposed_revision", working.revision}, {"before_fingerprint", beforeFp}, {"after_fingerprint", afterFp},
                         {"results", results}, {"issues", doc::issuesToJson(doc::patternIssues(working))}, {"construction", construction},
                         {"document", dryRun ? doc::toJson(baseDoc) : doc::toJson(working)}, {"proposed_document", doc::toJson(working)},
                         {"pattern_view", designView(working)},
                         {"outfit_view", working.garmentKind == "outfit" ? doc::outfitView(working) : nlohmann::json()}, {"construction_plan", plan}, {"provenance", provenance()}}));
        return true;
    }

    if (name == "document_pattern_view") {
        doc::GarmentDocument d;
        std::string err, code;
        if (!loadDocFromParams(params, "document", "path", d, err, code)) return fail(err, code);
        emit(stream, ok({{"document_id", d.documentId}, {"revision", d.revision}, {"pattern_view", doc::patternView(d)}}));
        return true;
    }

    if (name == "garment_library") {
        emit(stream, ok({{"library", doc::garmentLibrary()}, {"provenance", provenance()}}));
        return true;
    }

    if (name == "document_outfit_view") {
        doc::GarmentDocument d;
        std::string err, code;
        if (!loadDocFromParams(params, "document", "path", d, err, code)) return fail(err, code);
        if (d.garmentKind != "outfit") return fail("the document is a single garment (" + d.garmentKind + "), not an outfit; see document_wrap_outfit", "NOT_AN_OUTFIT");
        emit(stream, ok({{"document_id", d.documentId}, {"revision", d.revision}, {"outfit_view", doc::outfitView(d)},
                         {"texture_status", textureStatus(d, documentPathParam(params))}}));
        return true;
    }

    // Phase 13: how the engine would build an outfit, without fitting it (read-only): the outfit pose and how it was
    // composed, each garment's preferred pose and arrangement transfer, the settings model per garment (own values and
    // what the combined simulation uses), warnings; or the typed refusal (FIT_POSE_CONFLICT, POSE_TRANSFER_UNSUPPORTED,
    // OUTFIT_SETTINGS_CONFLICT, OUTFIT_SETTINGS_UNSUPPORTED, NO_VISIBLE_GARMENTS, ...) with its reason.
    if (name == "document_outfit_plan") {
        doc::GarmentDocument d;
        std::string err, code;
        if (!loadDocFromParams(params, "document", "path", d, err, code)) return fail(err, code);
        if (d.garmentKind != "outfit") return fail("the document is a single garment (" + d.garmentKind + "), not an outfit; see document_wrap_outfit", "NOT_AN_OUTFIT");
        BodyContext b;
        if (!b.load(err)) return fail(err, "ASSETS_UNAVAILABLE");
        const auto t0 = std::chrono::steady_clock::now();
        const clo3d::outfit::Plan p = clo3d::outfit::plan(d, b.session.body.landmarks, b.joints, &b.session.body);
        const double planMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        if (!p.ok) return fail(p.errorMessage, p.errorCode, {{"document_id", d.documentId}, {"revision", d.revision}, {"buildable", false}});
        emit(stream, ok({{"document_id", d.documentId}, {"revision", d.revision}, {"buildable", true}, {"plan", clo3d::outfit::planToJson(p)},
                         {"timing_ms", {{"plan", planMs}}}, {"provenance", provenance()}}));
        return true;
    }

    if (name == "document_wrap_outfit") {
        doc::GarmentDocument d, o;
        std::string err, code;
        if (!loadDocFromParams(params, "document", "path", d, err, code)) return fail(err, code);
        const auto wr = doc::wrapSingleGarmentAsOutfit(d, o, actor, source);
        if (!wr.valid) return fail(wr.errorMessage, wr.errorCode);
        const std::string savePath = params.value("save_path", std::string());
        if (!savePath.empty()) {
            const auto sr = saveWithHistory(savePath, o);
            if (!sr.valid) return fail(sr.errorMessage, sr.errorCode);
        }
        emit(stream, ok({{"document", doc::toJson(o)}, {"outfit_view", doc::outfitView(o)}, {"saved_path", savePath}}));
        return true;
    }

    if (name == "document_undo") {
        // Restores the state before the last saved change as a NEW revision (history is append-only). Repeated undo
        // walks further back: an undo entry records the revision it restored, which becomes the reference point.
        if (!params.contains("path") || !params["path"].is_string()) return fail("parameter 'path' is required", "INVALID_ARGUMENTS");
        const std::string path = params["path"].get<std::string>();
        doc::GarmentDocument current;
        const auto lr = doc::loadFromFile(path, current);
        if (!lr.valid) return fail(lr.errorMessage, lr.errorCode);
        uint64_t effective = current.revision;
        if (!current.revisionHistory.empty()) {
            const std::string& s = current.revisionHistory.back().summary;
            const std::string tag = "Undo: restored revision ";
            if (s.rfind(tag, 0) == 0) { try { effective = std::stoull(s.substr(tag.size())); } catch (...) {} }
        }
        namespace fs = std::filesystem;
        uint64_t target = 0;
        std::string targetPath;
        if (fs::is_directory(historyDir(path)))
            for (const auto& e : fs::directory_iterator(historyDir(path))) {
                const std::string f = e.path().filename().string();
                if (f.rfind("rev-", 0) != 0 || e.path().extension() != ".json") continue;
                uint64_t r = 0;
                try { r = std::stoull(f.substr(4)); } catch (...) { continue; }
                if (r < effective && r > target) { target = r; targetPath = e.path().string(); }
            }
        if (!target) return fail("nothing to undo: no saved state before revision " + std::to_string(effective) + " in " + historyDir(path), "NOTHING_TO_UNDO");
        doc::GarmentDocument restored;
        const auto rr = doc::loadFromFile(targetPath, restored);
        if (!rr.valid) return fail("the kept revision " + std::to_string(target) + " is not readable: " + rr.errorMessage, rr.errorCode);
        if (restored.documentId != current.documentId) return fail("the kept revision belongs to another document", "HISTORY_MISMATCH");
        doc::GarmentDocument next = restored;
        next.revision = current.revision + 1;
        next.revisionHistory = current.revisionHistory;
        next.metadata.updatedAtIso = doc::nowIsoUtc();
        next.revisionHistory.push_back({next.revision, next.metadata.updatedAtIso, actor, source, "Undo: restored revision " + std::to_string(target),
                                        restored.construction.fingerprintHex, {}});
        const bool dryRun = params.value("dry_run", false);
        bool saved = false;
        if (!dryRun && params.value("save", true)) {
            const auto sr = saveWithHistory(path, next);
            if (!sr.valid) return fail(sr.errorMessage, sr.errorCode);
            saved = true;
        }
        nlohmann::json diffs = nlohmann::json::array();
        for (const auto& d : doc::diffParameters(current, next)) diffs.push_back({{"param", d.param}, {"before", d.before}, {"after", d.after}});
        emit(stream, ok({{"dry_run", dryRun}, {"saved_to_disk", saved}, {"restored_revision", target}, {"before_revision", current.revision},
                         {"after_revision", next.revision}, {"changes", diffs}, {"document", doc::toJson(dryRun ? current : next)},
                         {"proposed_document", doc::toJson(next)}}));
        return true;
    }

    if (name == "document_compare") {
        doc::GarmentDocument docA, docB;
        std::string err, code;
        if (!loadDocFromParams(params, "before_document", "before_path", docA, err, code)) return fail(err, code);
        if (!loadDocFromParams(params, "after_document", "after_path", docB, err, code)) return fail(err, code);
        nlohmann::json diffs = nlohmann::json::array();
        for (const auto& d : doc::diffParameters(docA, docB)) diffs.push_back({{"param", d.param}, {"before", d.before}, {"after", d.after}});
        nlohmann::json out = {{"same_document_id", docA.documentId == docB.documentId}, {"same_garment_kind", docA.garmentKind == docB.garmentKind},
                              {"before_revision", docA.revision}, {"after_revision", docB.revision},
                              {"before_fingerprint", docA.construction.fingerprintHex}, {"after_fingerprint", docB.construction.fingerprintHex},
                              {"parameter_diffs", diffs}};
        if (params.contains("before_analysis") && params.contains("after_analysis") && params["before_analysis"].is_object() && params["after_analysis"].is_object()) {
            const auto& a1 = params["before_analysis"];
            const auto& a2 = params["after_analysis"];
            if (a1.contains("fit") && a2.contains("fit"))
                out["fit_delta"] = {{"stretch_p95_delta", a2["fit"].value("stretch_p95", 0.0) - a1["fit"].value("stretch_p95", 0.0)},
                                    {"seam_gap_max_mm_delta", a2["fit"].value("seam_gap_max_mm", 0.0) - a1["fit"].value("seam_gap_max_mm", 0.0)},
                                    {"penetrating_delta", a2["fit"].value("penetrating", 0) - a1["fit"].value("penetrating", 0)}};
        }
        emit(stream, ok(out));
        return true;
    }

    // fit_garment / document_fit / analyze_garment_motion / document_analyze_motion: a registered "garment" OR a
    // persisted "document" / "document_path". Everything is validated before any expensive work.
    const bool isMotionOp = name == "analyze_garment_motion" || name == "document_analyze_motion";
    const bool hasDocInput = params.contains("document") || params.contains("document_path");
    if (hasDocInput) {
        // Outfits: layered build (OutfitBuilder.h) -> one fit of the combined garment -> per-garment metrics; motion with
        // the general limits (no registered waivers or fit gate exist for outfits).
        doc::GarmentDocument od;
        std::string err, code;
        if (!loadDocFromParams(params, "document", "document_path", od, err, code)) return fail(err, code);
        if (od.garmentKind == "outfit") {
            const Session s = isMotionOp ? loadSession(assetDir()) : loadBodySession(assetDir());
            if (!s.ok) return fail(s.error, "ASSETS_UNAVAILABLE");
            std::vector<const clo3d::NamedClip*> clipsToRun;
            int substeps = od.simulation.substeps;
            if (isMotionOp) {
                const std::string quality = params.value("quality", od.simulation.quality);
                if (quality != "accurate" && quality != "interactive") return fail("parameter 'quality' must be 'accurate' or 'interactive'", "INVALID_ARGUMENTS");
                substeps = quality == "accurate" ? 8 : 4;
                std::vector<std::string> wanted;
                if (params.contains("clips")) {
                    if (!params["clips"].is_array() || params["clips"].empty()) return fail("parameter 'clips' must be a non-empty array of clip names", "INVALID_ARGUMENTS");
                    for (const auto& c : params["clips"]) if (c.is_string()) wanted.push_back(c.get<std::string>());
                }
                if (wanted.empty()) for (const auto& c : s.clips) clipsToRun.push_back(&c);
                for (const auto& w : wanted) {
                    const clo3d::NamedClip* found = nullptr;
                    for (const auto& c : s.clips) if (c.name == w) found = &c;
                    if (!found) return fail("unknown clip '" + w + "'", "UNKNOWN_CLIP");
                    clipsToRun.push_back(found);
                }
            }
            clo3d::MotionController aPose;
            aPose.initialize(s.body.renderMesh, s.body.rig);
            aPose.holdClipPose(clo3d::MotionController::kAPoseClip);
            const auto joints = aPose.evaluation().jointPositions;
            const auto t0 = std::chrono::steady_clock::now();
            const auto tPlan = std::chrono::steady_clock::now();
            const clo3d::outfit::Plan plan = clo3d::outfit::plan(od, s.body.landmarks, joints, &s.body);
            if (!plan.ok) return fail(plan.errorMessage, plan.errorCode, {{"construction_plan_error", {{"code", plan.errorCode}, {"message", plan.errorMessage}}}});
            const double planMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - tPlan).count();
            clo3d::outfit::recordConstruction(od, plan);
            const int total = static_cast<int>(plan.parts.size()) + static_cast<int>(clipsToRun.size());
            progress(stream, 0, total, "PLANNED", clo3d::outfit::planToJson(plan));
            // The outfit pose: a registered clip, or the composite clip (union of the garments' fitting poses).
            const clo3d::NamedClip compositeClip = clo3d::outfit::compositePoseClip(plan.pose, s.body.rig.restJoints);
            const clo3d::NamedClip* customPose = plan.pose.composite ? &compositeClip : nullptr;
            clo3d::DeformableBodyCollider collider;
            clo3d::buildBodyCollider(collider, s.body, true);
            clo3d::test::poseCollider(s.body, collider, plan.fitPoseClip, customPose);
            int stage = 0;
            std::string lastPhase;
            const clo3d::outfit::Result built = clo3d::outfit::assemble(plan, collider, [&](const char* phase, float f) {
                if (lastPhase != phase && std::string(phase).rfind("fit ", 0) == 0)
                    progress(stream, stage++, total, "INNER_FIT", {{"phase", phase}, {"fraction", f}});
                lastPhase = phase;
                return true;
            });
            if (!built.ok) return fail(built.errorMessage, built.errorCode);
            progress(stream, static_cast<int>(plan.parts.size()) - 1, total, "FITTING", {{"garments", plan.parts.size()}});
            CatalogEntry entry{"outfit", od.name, "Outfit document (layered garments)", 0.10f, {},
                               "outfit: no registered test, waiver or acceptance gate exists; metrics are reported, not judged"};
            clo3d::GarmentSimulation fitted;
            const FitOutcome fit = fitGarment(s, entry, built.garment, collider, fitted, customPose);
            const auto tMeasure = std::chrono::steady_clock::now();
            const auto metrics = clo3d::outfit::measure(built, fitted, collider);
            clo3d::MotionController poseCtl;
            poseCtl.initialize(s.body.renderMesh, s.body.rig);
            clo3d::outfit::holdOutfitPose(poseCtl, plan.pose, s.body);
            const auto poseJoints = poseCtl.evaluation().jointPositions;
            const auto stretch = clo3d::outfit::analysis::stretchAnalysis(built, fitted, &collider, &poseJoints, 5);
            const double measureMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - tMeasure).count();
            nlohmann::json fj = fitJson(fit);
            fj["fit_check_pass"] = nullptr;
            fj["fit_stretch_gate"] = nullptr;
            fj["fit_check_detail"] = "no acceptance gate is defined for outfits (registered garment gates do not transfer to combinations)";
            nlohmann::json inner = nlohmann::json::array();
            for (const auto& part : built.parts)
                if (part.settledBeforeFinalFit)
                    inner.push_back({{"instanceId", part.instanceId}, {"seam_gap_max_mm", 1000.0 * part.stageFit.maxSeamGap}, {"stretch_p95", part.stageFit.strain.p95},
                                     {"penetrating", part.stageFit.penetration.penetrating}, {"milliseconds", part.stageFit.milliseconds}});
            progress(stream, static_cast<int>(plan.parts.size()), total, "FITTED", fj);
            nlohmann::json data = {{"garment", "outfit"}, {"garment_name", od.name}, {"garment_status", entry.status}, {"fit", fj},
                                   {"garments", clo3d::outfit::metricsToJson(metrics)}, {"inner_stage_fits", inner}, {"notes", built.notes},
                                   {"construction_plan", clo3d::outfit::planToJson(plan)}, {"document_id", od.documentId},
                                   {"document_revision", od.revision}, {"construction", doc::toJson(od)["construction"]},
                                   {"fabric_provenance", documentFabricProvenance(od)},
                                   {"settings", {{"collision_offset_m", built.garment.sim.thickness}, {"iterations", built.garment.sim.iterations},
                                                 {"fit_substeps", built.garment.sim.substeps}, {"layer_pairs", built.garment.sim.collision.layerPairs.size()},
                                                 {"materials", built.garment.sim.materials.size()}}},
                                   {"total_milliseconds", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count()},
                                   {"provenance", provenance()}, {"analysis_version", kAnalysisVersion}};
            data["outfit_report"] = clo3d::outfit::analysis::outfitReport(od, built, fitted, fit.report, metrics, stretch);
            {
                std::vector<std::string> names;
                for (const auto& part : built.parts) for (const auto& n : part.panelNames) names.push_back(part.instanceId + ": " + n);
                data["inspection"] = inspectionJson(fitted, collider, fit, names);
            }
            data["timing_ms"] = {{"plan", planMs}, {"assemble", built.milliseconds}, {"final_fit", fit.report.milliseconds}, {"measure_and_analysis", measureMs}};
            if (!isMotionOp) { emit(stream, ok(data)); return true; }
            if (!fit.report.finite) return fail("fit produced a non-finite state; motion not run", "FIT_FAILED", data);
            nlohmann::json clips = nlohmann::json::array();
            int k = static_cast<int>(plan.parts.size());
            for (const clo3d::NamedClip* c : clipsToRun) {
                const ClipOutcome o = analyzeClip(s, entry, built.garment, fitted, *c, substeps, 0, customPose);
                clips.push_back(clipJson(o));
                progress(stream, ++k, total, "CLIP_DONE", {{"clip", o.clip}, {"classification", o.classification}, {"stretch_p95_worst", o.result.worstP95}});
            }
            data["quality"] = substeps == 8 ? "accurate" : "interactive";
            data["substeps"] = substeps;
            data["clips"] = clips;
            data["summary"] = {{"clips_run", clipsToRun.size()}, {"note", "general motion limits applied to the combined outfit; no waivers exist for outfits"}};
            emit(stream, ok(data));
            return true;
        }
    }
    doc::GarmentDocument activeDoc;
    bool usingDoc = false;
    std::string garmentId;
    CatalogEntry entryStore;
    const CatalogEntry* entry = nullptr;
    if (hasDocInput) {
        std::string err, code;
        if (!loadDocFromParams(params, "document", "document_path", activeDoc, err, code)) return fail(err, code);
        usingDoc = true;
        garmentId = activeDoc.garmentKind;
        entryStore = catalogEntryForDocument(activeDoc);
        entry = &entryStore;
    } else {
        if (!params.contains("garment") || !params["garment"].is_string())
            return fail("parameter 'garment' (string) or 'document'/'document_path' is required", "INVALID_ARGUMENTS");
        garmentId = params["garment"].get<std::string>();
        entry = findGarment(garmentId);
        if (!entry) return fail("unknown garment '" + garmentId + "'; see list_simulation_garments", "UNKNOWN_GARMENT");
    }
    int substeps = usingDoc ? activeDoc.simulation.substeps : 8;
    int clearance = 0;
    std::vector<std::string> wanted;
    if (isMotionOp) {
        const std::string quality = params.value("quality", usingDoc ? activeDoc.simulation.quality : std::string("accurate"));
        if (quality == "accurate") substeps = 8;
        else if (quality == "interactive") substeps = 4;
        else return fail("parameter 'quality' must be 'accurate' or 'interactive'", "INVALID_ARGUMENTS");
        if (params.contains("clearance")) {
            if (!params["clearance"].is_number_integer()) return fail("parameter 'clearance' must be 0, 1 or 2", "INVALID_ARGUMENTS");
            clearance = params["clearance"].get<int>();
            if (clearance < 0 || clearance > 2) return fail("parameter 'clearance' must be 0, 1 or 2", "INVALID_ARGUMENTS");
        }
        if (params.contains("clips")) {
            if (!params["clips"].is_array() || params["clips"].empty()) return fail("parameter 'clips' must be a non-empty array of clip names", "INVALID_ARGUMENTS");
            for (const auto& c : params["clips"]) {
                if (!c.is_string()) return fail("parameter 'clips' must contain strings", "INVALID_ARGUMENTS");
                wanted.push_back(c.get<std::string>());
            }
        }
    }
    const Session s = isMotionOp ? loadSession(assetDir()) : loadBodySession(assetDir());
    if (!s.ok) return fail(s.error, "ASSETS_UNAVAILABLE");
    std::vector<const clo3d::NamedClip*> run;
    if (isMotionOp) {
        if (wanted.empty()) for (const auto& c : s.clips) run.push_back(&c);
        for (const auto& w : wanted) {
            const clo3d::NamedClip* found = nullptr;
            for (const auto& c : s.clips) if (c.name == w) found = &c;
            if (!found) {
                std::string names;
                for (const auto& c : s.clips) names += (names.empty() ? "" : ", ") + c.name;
                return fail("unknown clip '" + w + "'; available: " + names, "UNKNOWN_CLIP");
            }
            if (std::find(run.begin(), run.end(), found) == run.end()) run.push_back(found);
        }
    }
    clo3d::AvatarGarment g;
    std::string err, errCode;
    if (usingDoc) {
        if (!buildGarmentFromDocument(s, activeDoc, g, err, &errCode)) return fail(err, errCode.empty() ? "CONSTRUCTION_FAILED" : errCode);
    } else if (!buildGarment(s, garmentId, g, err)) {
        return fail(err, "CONSTRUCTION_FAILED");
    }
    const int total = 1 + static_cast<int>(run.size());
    progress(stream, 0, total, "FITTING", {{"garment", garmentId}});
    clo3d::DeformableBodyCollider collider;
    clo3d::GarmentSimulation fitted;
    const FitOutcome fit = fitGarment(s, *entry, g, collider, fitted);
    progress(stream, 1, total, "FITTED", fitJson(fit));
    nlohmann::json data = {{"garment", garmentId}, {"garment_name", entry->name}, {"garment_status", entry->status}, {"fit", fitJson(fit)},
                           {"settings", {{"collision_offset_m", g.sim.thickness}, {"iterations", g.sim.iterations}, {"fit_substeps", g.sim.substeps}}},
                           {"provenance", provenance()}, {"analysis_version", kAnalysisVersion}};
    {
        std::vector<std::string> names;
        for (const auto& p : g.pattern.panels) names.push_back(p.name);
        data["inspection"] = inspectionJson(fitted, collider, fit, names);
    }
    if (usingDoc) {
        data["document_id"] = activeDoc.documentId;
        data["document_revision"] = activeDoc.revision;
        data["material_provenance"] = doc::provenanceToString(activeDoc.material.provenanceStatus);
        data["material_preset"] = activeDoc.material.presetId;
        data["construction"] = doc::toJson(activeDoc)["construction"];
        if (activeDoc.garmentKind == "pattern") data["fabric_provenance"] = documentFabricProvenance(activeDoc);
    }
    if (!isMotionOp) { emit(stream, ok(data)); return true; }
    if (!fit.report.finite) return fail("fit produced a non-finite state; motion not run", "FIT_FAILED", data);
    nlohmann::json clips = nlohmann::json::array();
    std::map<std::string, int> classes;
    int k = 1;
    for (const clo3d::NamedClip* c : run) {
        const ClipOutcome o = analyzeClip(s, *entry, g, fitted, *c, substeps, clearance);
        clips.push_back(clipJson(o));
        ++classes[o.classification];
        progress(stream, ++k, total, "CLIP_DONE", {{"clip", o.clip}, {"classification", o.classification}, {"stretch_p95_worst", o.result.worstP95}});
    }
    data["quality"] = substeps == 8 ? "accurate" : "interactive";
    data["substeps"] = substeps;
    data["clips"] = clips;
    data["summary"] = {{"clips_run", run.size()}, {"classifications", classes},
                       {"note", substeps == 8 ? "Accurate: the mode the registered tests gate" : "Interactive: reported only by the registered tests (not gated)"}};
    emit(stream, ok(data));
    return true;
}

} // namespace

int main(int argc, char* argv[]) {
    std::string inputStr;
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--json" && i + 1 < argc) { inputStr = argv[++i]; break; }
        if (arg == "--help" || arg == "-h") {
            std::cout << "CLO3D Engine CLI Tool Runner\nUsage: clo3d_engine_cli [--json '<json_payload>']\n       or pipe JSON via stdin.\n";
            return 0;
        }
    }
    if (inputStr.empty()) { std::stringstream ss; ss << std::cin.rdbuf(); inputStr = ss.str(); }
    if (inputStr.find_first_not_of(" \t\n\r") == std::string::npos) {
        std::cout << makeError("Empty or missing JSON payload", "EMPTY_INPUT").dump(2) << std::endl;
        return 1;
    }
    nlohmann::json root;
    try {
        root = nlohmann::json::parse(inputStr);
    } catch (const std::exception& e) {
        std::cout << makeError(std::string("Malformed JSON input: ") + e.what(), "MALFORMED_JSON").dump(2) << std::endl;
        return 1;
    }
    if (!root.is_object()) {
        std::cout << makeError("Root JSON payload must be an object", "INVALID_ROOT_TYPE").dump(2) << std::endl;
        return 1;
    }
    clo3d::ToolRequest req;
    req.name = root.value("name", "");
    req.version = root.value("version", "1.0");
    req.expectedRevision = root.value("expectedRevision", 0ULL);
    req.requestId = root.value("requestId", "");
    req.params = (root.contains("params") && root["params"].is_object()) ? root["params"] : nlohmann::json::object();
    if (req.name.empty()) {
        std::cout << makeError("Missing required field 'name' in tool request", "MISSING_TOOL_NAME").dump(2) << std::endl;
        return 1;
    }
    {
        int analysisExit = 0;
        try {
            if (handleAnalysis(root, req.name, req.params, analysisExit)) return analysisExit;
        } catch (const std::exception& e) {
            std::cout << makeError(std::string("analysis failed: ") + e.what(), "ANALYSIS_EXCEPTION").dump() << std::endl;   // one line: valid for streamed and plain callers
            return 1;
        }
    }

    static clo3d::AppState state;
    static clo3d::CommandHistory history;
    if (req.expectedRevision > 0) state.sceneRevision = req.expectedRevision;
    // Parameter range checks for the parametric t-shirt.
    if (req.name == "generate_parametric_tshirt") {
        for (const char* k : {"body_length", "body_width", "sleeve_length"}) {
            if (req.params.contains(k) && req.params[k].is_number() && req.params[k].get<float>() <= 0.0f) {
                std::cout << makeError(std::string("Parameter '") + k + "' must be greater than 0", "INVALID_ARGUMENTS", state.sceneRevision).dump(2) << std::endl;
                return 0;   // handled rejection
            }
        }
    }
    // generate_mesh on an empty scene: build the base parametric t-shirt first.
    if (req.name == "generate_mesh" && state.activeGarment.panels.empty()) {
        clo3d::ToolRequest prepReq;
        prepReq.name = "generate_parametric_tshirt";
        prepReq.version = "2.0";
        prepReq.params = nlohmann::json::object();
        clo3d::ToolRegistry::instance().execute(prepReq, state, history);
    }
    clo3d::ToolResult res = clo3d::ToolRegistry::instance().execute(req, state, history);
    std::cout << resultToJson(res).dump(2) << std::endl;
    return 0;
}
