#pragma once

#include <chrono>
#include <functional>
#include <list>
#include <memory>
#include <string>

#include "cpp/avatar/BvhImporter.h"
#include "cpp/avatar/SmplAsset.h"
#include "cpp/avatar/SmplMotionClip.h"
#include "cpp/avatar/MotionController.h"
#include "cpp/fitting/AvatarGarments.h"
#include "cpp/fitting/BlouseGarments.h"
#include "cpp/fitting/FabricPresets.h"
#include "cpp/fitting/GarmentDocument.h"
#include "cpp/fitting/DocumentLifecycle.h"
#include "cpp/fitting/PatternCommands.h"
#include "cpp/fitting/TrouserGarments.h"
#include "cpp/fitting/BriefsGarments.h"
#include "cpp/fitting/BoxerBriefsGarments.h"
#include "cpp/fitting/SareeOutfit.h"
#include "cpp/fitting/OutfitBuildJob.h"
#include "cpp/fitting/OutfitAnalysis.h"
#include <map>
#include "DocumentOutfitJob.h"
#include "cpp/fitting/GarmentFitJob.h"
#include "cpp/rendering/TextureImage.h"
#include "cpp/fitting/SchoolUniformGarments.h"
#include "cpp/physics/LayerPenetrationClassifier.h"
#include "cpp/fitting/BodyColliderSetup.h"
#include "cpp/garment/DefaultTShirtMesh.h"
#include "cpp/physics/GPUXPBDClothSolver.h"
#include "cpp/scene/DeformableBodyCollider.h"

namespace clo3d::ui {

// Owns simulation-domain state for the desktop application: the character (render mesh, rig, motion), the body
// collision proxy, the active garment and its cloth simulation. UI code inspects state through accessors; frame
// advancement, fitting and asset initialisation stay outside AppShell.
//
// Installed garment and candidate (phase 16; docs/engineering/ASYNC_FINAL_FIT.md). The installed garment is what the avatar
// wears: it is drawn, simulated and measured, and only the main thread touches it. Building or fitting produces a
// candidate on a worker, from copies: a const garment and a body posed in the fitting pose that is not the avatar's. The
// avatar, the camera and the installed garment stay usable meanwhile. A finished candidate replaces the installed garment
// as a whole, in advance(), if it still belongs to the open document; a cancelled, failed or outdated one changes nothing.
// kind_ and fabric_ describe the open document (or the selected garment); installedKind_ and installedFabric_ what is worn.
class SimulationSession {
public:
    using FitOwner = DocumentOwner;
    using FitJob = GarmentFitJob<FitOwner>;

    bool initialize(std::string& error) {
        // The avatar is the SMPL neutral body exported by ZD_ECN (authored LBS weights + joint regressor).
        character_ = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
        if (!character_.ok) {
            error = "Avatar import failed: " + character_.error;
            return false;
        }
        bodyMesh_ = character_.renderMesh;
        motion_.initialize(character_.renderMesh, character_.rig);
        fitMotion_.initialize(character_.renderMesh, character_.rig);
        loadZdecnMotions(CLO3D_ASSET_DIR "/motions/zdecn");
        // Overlap-aware collision proxy: surface buried inside another body part (arm in torso) is culled per frame.
        if (!buildBodyCollider(collider_, character_, true)) {
            error = "Avatar collision proxy could not be built";
            return false;
        }
        lastPoseRevision_ = motion_.poseRevision();
        initialized_ = true;
        selectGarment(GarmentKind::SetInSleeveTee, true);
        return true;
    }

    // ---- per-frame ---------------------------------------------------------------------------------------------
    void advance(float frameDt) {
        lastStepMs_ = 0.0f;
        if (!initialized_) return;
        retiredSim_.reset();   // see installCandidate
        retiredDocs_.clear();   // see setDocument
        docOutfitJob_.collect();
        outfitJob_.collect();
        fitJob_.collect();
        // The body a running build or fit was started for has changed (pose correctives, collision hull, heel posture,
        // footwear): its result would belong to another body. Start again with the current one.
        if (garmentWorkPending() && !(bodyInputs() == fitInputs_)) restartGarmentWork();
        pollOutfitJob();
        pollDocumentOutfitJob();
        const uint64_t installs = installs_;
        pollFitJob();
        if (!installed_ && garmentWorkPending()) return;   // the first garment is shown while it is fitted: the avatar waits in its pose
        if (installs_ != installs) return;                 // this frame shows the garment as fitted; the callers attach their contacts before the next one
        if (collisionDiagnostics_ && (++diagnosticFrame_ % 15) == 0) refreshCollisionDiagnostic();
        motion_.advance(frameDt);
        updateBody();
        if (settleWhenStill_ && !motion_.crossfading()) startFit();
        if (!isSimulating_ || !installed_) return;
        const auto start = std::chrono::steady_clock::now();
        if (installedKind_ == GarmentKind::LegacyShell && useGPUBackend_ && gpuAvailable_) {
            gpuSolver_.step(frameDt);
            gpuSolver_.computeNormalsGPU();
        } else {
            const bool measure = (++frameCounter_ % 15) == 0;
            const ClothFrameMetrics m = garmentSim_->step(frameDt, measure);
            lastFrame_.finite = m.finite;
            lastFrame_.projection = m.projection;
            lastFrame_.stepMilliseconds = m.stepMilliseconds;
            if (measure) lastMeasured_ = m;
        }
        lastStepMs_ = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - start).count();
    }

    // ---- garment workflow --------------------------------------------------------------------------------------
    // Fitting pose of each garment: the A-pose for set-in sleeves (tee, blouse), legs apart for trousers, the bind
    // (T-)pose otherwise.
    static int fitPoseClipFor(GarmentKind kind) {
        switch (kind) {
            case GarmentKind::SetInSleeveTee: case GarmentKind::Blouse: case GarmentKind::SareeBlouse: case GarmentKind::SareeOutfit:
            case GarmentKind::SchoolUniform:
                return MotionController::kAPoseClip;
            case GarmentKind::Jeans: case GarmentKind::DenimShorts: case GarmentKind::BoxerShorts: case GarmentKind::Briefs: case GarmentKind::BoxerBriefs: return MotionController::kTrouserFitClip;
            default: return -1;
        }
    }
    // Fabric preset each garment is built with (estimated presets, FabricPresets.h).
    static FabricPresetId defaultFabricFor(GarmentKind kind) {
        switch (kind) {
            case GarmentKind::Jeans: case GarmentKind::DenimShorts: return FabricPresetId::Denim;
            case GarmentKind::BoxerShorts: return FabricPresetId::WovenBlouse;
            case GarmentKind::Blouse: return FabricPresetId::WovenBlouse;
            case GarmentKind::SareeBlouse: case GarmentKind::SareeOutfit: return FabricPresetId::SilkLike;
            case GarmentKind::SchoolUniform: return FabricPresetId::SchoolCotton;
            default: return FabricPresetId::CottonJersey;
        }
    }

    // Builds the garment for the avatar and starts fitting it in its fitting pose. Legacy shell garments have no
    // seams and are only pinned. `fabric`: preset override (default: the garment's own preset); a preset changes
    // the cloth's simulation parameters, so the garment is rebuilt and re-fitted.
    // Switching to another garment replaces the open document (each registered garment opens its own default
    // document), so it goes through the same unsaved-changes guard as New / Open (phase 14). Returns false when the
    // switch did not happen (a confirmation is pending; status() says why).
    bool selectGarment(GarmentKind kind, bool startFitting = true, int fabric = -1) {
        if (kind == GarmentKind::CustomPattern) {   // built from its document only: not a replacement
            std::string m;
            if (isDocumentDrivenKind(currentDoc_.garmentKind)) rebuildFromDocument(startFitting, m);
            return true;
        }
        std::string m;
        const bool ok = replaceDocument(std::string("Switch to ") + garmentKindName(kind),
                                        [this, kind, startFitting, fabric](std::string& out) {
                                            selectGarmentNow(kind, startFitting, fabric);
                                            out = std::string("Switched to ") + garmentKindName(kind);
                                            return true;
                                        }, m);
        if (!ok) status_ = m;
        return ok;
    }
    // Builds the selected school uniform again from its present settings (after loading them; EditingContexts).
    void restartUniform() { if (isSchoolUniform()) selectGarmentNow(kind_, true, requestedFabric_); }
private:
    // newDocument = false: builds the selected garment again without starting a new document (non-document garments).
    void selectGarmentNow(GarmentKind kind, bool startFitting, int fabric, bool newDocument = true) {
        stopGarmentWork();
        kind_ = kind;
        requestedFabric_ = fabric;
        startFittingWhenBuilt_ = startFitting;
        if (kind == GarmentKind::SareeOutfit || kind == GarmentKind::SareeBlouse)
            fabric_ = fabric >= 0 ? static_cast<FabricPresetId>(fabric) : outfit_.fabric;
        else fabric_ = fabric >= 0 ? static_cast<FabricPresetId>(fabric) : defaultFabricFor(kind);
        status_.clear();
        if (kind == GarmentKind::LegacyShell) {
            if (newDocument) syncNewDocumentForKind(kind, fabric, AvatarGarment{});   // the previous document was replaced (the shell has none)
            installLegacyShell();
            return;
        }
        poseFitBody(HeldPose{fitPoseClipFor(kind)});
        Candidate c;
        c.kind = kind;
        AvatarGarment built;
        const BodyLandmarks& L = character_.landmarks;
        const auto& joints = fitMotion_.evaluation().jointPositions;
        switch (kind) {
            case GarmentKind::SetInSleeveTee: built = AvatarGarments::setInSleeveTee(L, joints); break;
            case GarmentKind::Skirt: built = AvatarGarments::skirt(L); break;
            case GarmentKind::RevisedSkirt: built = AvatarGarments::circleSkirt(L, 0.5f); break;
            case GarmentKind::Jeans: built = TrouserGarments::jeans(L); break;
            case GarmentKind::DenimShorts: built = TrouserGarments::shorts(L); break;
            case GarmentKind::BoxerShorts: built = TrouserGarments::boxerShorts(L); break;
            case GarmentKind::Briefs: built = BriefsGarments::briefs(L); break;
            case GarmentKind::BoxerBriefs: built = BoxerBriefsGarments::boxerBriefs(L); break;
            case GarmentKind::Blouse: built = BlouseGarments::blouse(L, joints); break;
            case GarmentKind::SchoolUniform: {
                uniformConfig_.frockFabric = fabric_;
                const auto t0 = std::chrono::steady_clock::now();
                built = SchoolUniformGarments::build(L, joints, uniformConfig_);
                uniformBuildMs_ = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
                break;
            }
            case GarmentKind::SareeBlouse:
                built = SareeBlouseGarments::build(L, joints, outfit_.blouse);
                FabricPresets::apply(FabricPresets::get(fabric_), built.sim);
                break;
            case GarmentKind::SareeOutfit: {
                outfit_.fabric = fabric_;
                SareeOutfit::syncDesign(outfit_);
                if (asyncOutfit_) {
                    // Background build (OutfitBuildJob): the blouse / petticoat fits and the drape run on a worker with
                    // its own copy of the posed collider. Until it is installed the avatar keeps what it wears.
                    if (newDocument) syncNewDocumentForKind(kind, fabric, AvatarGarment{});   // the previous document was replaced (a saree outfit has none)
                    outfitJob_.start(L, joints, fitCollider_, outfit_, docGeneration_);
                    status_ = "Preparing the outfit in the background";
                    refreshBuildState(std::string());
                    return;
                }
                c.saree = SareeOutfit::build(L, joints, fitCollider_, outfit_);
                if (!c.saree.ok()) {
                    status_ = "Saree outfit: " + c.saree.error;
                    if (newDocument) syncNewDocumentForKind(kind, fabric, AvatarGarment{});
                    return;
                }
                built = c.saree.garment;
                break;
            }
            default: built = AvatarGarments::fittedTee(L); break;
        }
        // Only an explicit override changes the garment's validated simulation settings.
        if (fabric >= 0 && kind != GarmentKind::SareeOutfit && kind != GarmentKind::SareeBlouse)
            FabricPresets::apply(FabricPresets::get(fabric_), built.sim);
        if (newDocument) syncNewDocumentForKind(kind, fabric, built);
        c.garment = std::make_shared<const AvatarGarment>(std::move(built));
        startCandidate(std::move(c), startFitting);
        refreshBuildState(currentBuildKey());
    }
public:

    static std::string docKindForGarmentKind(GarmentKind k) {
        switch (k) {
            case GarmentKind::Jeans: return "jeans";
            case GarmentKind::DenimShorts: return "shorts";
            case GarmentKind::BoxerShorts: return "boxer_shorts";
            case GarmentKind::Briefs: return "briefs";
            case GarmentKind::BoxerBriefs: return "boxer_briefs";
            case GarmentKind::Blouse: return "blouse";
            case GarmentKind::SetInSleeveTee: return "setin_tee";
            case GarmentKind::RevisedSkirt: return "revised_skirt";
            case GarmentKind::CustomPattern: return "pattern";
            default: return "";
        }
    }

    static GarmentKind garmentKindForDocKind(const std::string& dk) {
        if (dk == "jeans") return GarmentKind::Jeans;
        if (dk == "shorts") return GarmentKind::DenimShorts;
        if (dk == "boxer_shorts") return GarmentKind::BoxerShorts;
        if (dk == "briefs") return GarmentKind::Briefs;
        if (dk == "boxer_briefs") return GarmentKind::BoxerBriefs;
        if (dk == "blouse") return GarmentKind::Blouse;
        if (dk == "setin_tee") return GarmentKind::SetInSleeveTee;
        if (dk == "revised_skirt") return GarmentKind::RevisedSkirt;
        if (isDocumentDrivenKind(dk)) return GarmentKind::CustomPattern;
        return GarmentKind::SetInSleeveTee;
    }
    // Documents built only from their document (no legacy GarmentKind of their own): editable patterns, multi-garment
    // outfits, and the registered library styles that became document kinds in schema v4 (Phase 12). They all run as
    // GarmentKind::CustomPattern ("document garment"); the registered GarmentKind::Skirt / FittedTee menu entries are
    // unchanged.
    static bool isDocumentDrivenKind(const std::string& dk) {
        return dk == "pattern" || dk == "outfit" || dk == "aline_skirt" || dk == "fitted_tee";
    }

    bool hasActiveDocument() const { return !docKindForGarmentKind(kind_).empty() && !currentDoc_.documentId.empty(); }
    bool isCustomPattern() const { return kind_ == GarmentKind::CustomPattern && currentDoc_.garmentKind == "pattern"; }
    // Any document-driven garment (pattern, outfit, registered library style document).
    bool isDocumentGarment() const { return kind_ == GarmentKind::CustomPattern && !currentDoc_.documentId.empty(); }
    bool isOutfit() const { return kind_ == GarmentKind::CustomPattern && currentDoc_.garmentKind == "outfit"; }
    // ---- multi-garment outfit documents (Phase 12) ----
    const DocumentOutfitJob& documentOutfitJob() const { return docOutfitJob_; }
    // Building, or finished but not yet installed (installed by advance() on the next frame).
    bool documentOutfitPending() const {
        const auto st = docOutfitJob_.state();
        return st == DocumentOutfitJob::State::Building || st == DocumentOutfitJob::State::Ready;
    }
    void cancelDocumentOutfitBuild() { if (docOutfitJob_.busy()) { docOutfitJob_.requestCancel(); status_ = "Cancelling the outfit build"; } }
    // The combined garment as last assembled (parts: per-instance vertex / triangle ranges, inner-stage fits, notes).
    // Empty while the avatar still wears a garment of another document.
    const outfit::Result& outfitResult() const { static const outfit::Result none; return installedForDocument() ? outfitResult_ : none; }
    // Per-garment measurements of the last completed outfit fit (reporting only; no acceptance gate for outfits).
    const std::vector<outfit::InstanceMetrics>& outfitMetrics() const { static const std::vector<outfit::InstanceMetrics> none; return installedForDocument() ? outfitMetrics_ : none; }
    const std::vector<outfit::analysis::GarmentStretch>& outfitStretch() const { static const std::vector<outfit::analysis::GarmentStretch> none; return installedForDocument() ? outfitStretch_ : none; }
    const std::string& outfitPlanError() const { return outfitPlanError_; }
    bool outfitBuildBusy() const { return docOutfitJob_.busy(); }
    double lastDocumentOutfitBuildMs() const { return lastDocOutfitBuildMs_; }
    // The same body context the engine CLI passes to design commands (landmarks + A-pose joints).
    doc::DesignContext designContext() {
        ensureAPoseJoints();
        return doc::DesignContext{&character_.landmarks, &aPoseJoints_};
    }
    // ---- document lifecycle (phase 14) -------------------------------------------------------------------------
    // Every action that replaces the open document (New outfit / pattern / project, Open, switching to a registered
    // garment, the agent's document reload) or ends its life (closing the application) goes through replaceDocument(). With unsaved changes it does NOT replace:
    // it records a pending confirmation bound to the current document state and returns false with
    // "UNSAVED_CHANGES: ..."; the front end then asks Save / Discard / Cancel and calls resolvePendingReplacement().
    // A further replacement request while one is pending is refused ("CONFIRMATION_PENDING"); a decision taken after
    // the document changed (edit, undo, save, replacement) is refused as stale and replaces nothing.
    enum class ReplaceStatus { None, Replaced, Failed, NeedsConfirmation, ConfirmationPending, Cancelled, StaleConfirmation, SaveFailed, SavePathRequired };
    doc::lifecycle::DocStamp documentStamp() const { return {docGeneration_, docEpoch_}; }
    uint64_t documentGeneration() const { return docGeneration_; }
    uint64_t documentEpoch() const { return docEpoch_; }
    bool replacementPending() const { return guard_.hasPending(); }
    const doc::lifecycle::ReplacementGuard::Pending* pendingReplacement() const { return guard_.pending(); }
    bool pendingReplacementStale() const { return guard_.pendingStale(documentStamp()); }
    ReplaceStatus lastReplaceStatus() const { return lastReplaceStatus_; }
    // Unsaved changes worth protecting: an open document edited (or created) since it was last saved / opened.
    bool hasUnsavedChanges() const { return docDirty_ && !currentDoc_.documentId.empty(); }
    // Background outfit results discarded because the document had been replaced or changed construction since.
    uint64_t staleJobResultsDiscarded() const { return staleJobResults_; }
    uint64_t historyStepsReusingFit() const { return historyReuses_; }
    uint64_t historyStepsRebuilding() const { return historyRebuilds_; }
    // The build key of the document state the installed 3D garment was built from ("" = none / not document-built).
    const std::string& installedBuildKey() const { static const std::string none; return installedForDocument() ? installedKey_ : none; }
    std::string currentBuildKey() const { return doc::lifecycle::buildKey(currentDoc_); }
    // Test access (phase 14 lifecycle tests): hold a background build at a known point.
    void setDocumentJobTestHook(DocumentOutfitJob::TestHook hook) { docOutfitJob_.setTestHook(std::move(hook)); }
    void setFitTestHook(FitJob::TestHook hook) { fitJob_.setTestHook(std::move(hook)); }
    // Tests of the lifecycle (not of the cloth): changes the fit settings of fits started afterwards, e.g. to a few steps.
    void setFitTestSettings(std::function<void(FitSettings&)> f) { fitTestSettings_ = std::move(f); }

    bool replaceDocument(const std::string& action, const std::function<bool(std::string&)>& run, std::string& msg) {
        using A = doc::lifecycle::ReplacementGuard::Admit;
        switch (guard_.admit(action, documentStamp(), currentDoc_.revision, hasUnsavedChanges(), run)) {
            case A::Proceed: {
                const bool ok = run(msg);
                lastReplaceStatus_ = ok ? ReplaceStatus::Replaced : ReplaceStatus::Failed;
                return ok;
            }
            case A::NeedsConfirmation:
                lastReplaceStatus_ = ReplaceStatus::NeedsConfirmation;
                msg = "UNSAVED_CHANGES: '" + currentDoc_.name + "' (rev " + std::to_string(currentDoc_.revision) +
                      ") has unsaved changes. Save, discard or cancel before: " + action;
                return false;
            case A::AlreadyPending:
            default:
                lastReplaceStatus_ = ReplaceStatus::ConfirmationPending;
                msg = "CONFIRMATION_PENDING: answer the open 'Unsaved changes' question first (" +
                      (guard_.pending() ? guard_.pending()->action : std::string()) + "); nothing was replaced";
                return false;
        }
    }
    // Answers the pending confirmation. Save writes the open document to `savePath` (default: its own path) and then
    // replaces it; Discard replaces it without saving; Cancel keeps it. Returns true when the decision was carried out
    // (for Save / Discard: the replacement ran and succeeded). A save that fails or has no path keeps the question open.
    bool resolvePendingReplacement(doc::lifecycle::Choice choice, std::string& msg, const std::string& savePath = std::string()) {
        using doc::lifecycle::Choice;
        std::optional<doc::lifecycle::ReplacementGuard::Pending> p = guard_.take();
        if (!p) { msg = "NO_PENDING_CONFIRMATION: there is no open 'Unsaved changes' question"; return false; }
        if (choice == Choice::Cancel) {
            lastReplaceStatus_ = ReplaceStatus::Cancelled;
            msg = "Cancelled: " + p->action + ". The open document is unchanged";
            status_ = msg;
            return true;
        }
        if (p->stamp != documentStamp()) {
            lastReplaceStatus_ = ReplaceStatus::StaleConfirmation;
            msg = "STALE_CONFIRMATION: the document changed after the question was asked; nothing was replaced (" + p->action + ")";
            status_ = msg;
            return false;
        }
        std::string prefix = "Discarded unsaved changes. ";
        if (choice == Choice::Save) {
            const std::string path = !savePath.empty() ? savePath : docPath_;
            if (path.empty()) {
                guard_.restore(std::move(*p));
                lastReplaceStatus_ = ReplaceStatus::SavePathRequired;
                msg = "SAVE_PATH_REQUIRED: the document has never been saved; give a path to save it to";
                return false;
            }
            std::string sm;
            if (!saveProjectDocument(path, sm)) {
                p->stamp = documentStamp();   // unchanged by a failed save; keep the question bound to this state
                guard_.restore(std::move(*p));
                lastReplaceStatus_ = ReplaceStatus::SaveFailed;
                msg = "SAVE_FAILED: " + sm + ". Nothing was replaced";
                status_ = msg;
                return false;
            }
            prefix = sm + ". ";
        }
        std::string rm;
        const bool ok = p->run(rm);
        lastReplaceStatus_ = ok ? ReplaceStatus::Replaced : ReplaceStatus::Failed;
        msg = prefix + rm;
        status_ = msg;
        return ok;
    }

    // Replaces the open document with a new outfit built from library entries (each {"style", optional "name",
    // "fabric", "layer", "parameters"}), as document_create does in the engine CLI.
    bool newOutfitDocument(const std::string& name, const nlohmann::json& garments, std::string& msg, bool build = true) {
        return replaceDocument("New outfit '" + name + "'", [this, name, garments, build](std::string& m) {
            return newOutfitDocumentNow(name, garments, m, build);
        }, msg);
    }
    // Wraps the open single-garment document as the first garment of a new outfit (explicit; never automatic). Keeps
    // the content (nothing is lost), so it is not guarded; it is a new document identity (generation).
    bool wrapDocumentAsOutfit(std::string& msg) {
        if (currentDoc_.documentId.empty() || currentDoc_.garmentKind == "outfit") { msg = "Open a single-garment document first"; return false; }
        doc::GarmentDocument o;
        const doc::ValidationResult r = doc::wrapSingleGarmentAsOutfit(currentDoc_, o, "user", "desktop");
        if (!r.valid) { msg = r.errorCode + ": " + r.errorMessage; return false; }
        installReplacementDocument(std::move(o), std::string(), true);
        if (!rebuildFromDocument(true, msg)) return false;
        msg = "Wrapped as outfit '" + currentDoc_.name + "' (" + currentDoc_.documentId + ")";
        return true;
    }
    // The pattern was edited since the cloth was last built from it (the 3D garment shows the previous build).
    bool patternBuildStale() const { return patternBuildStale_; }
    size_t retiredDocuments() const { return retiredDocs_.size(); }   // replaced since the last frame (tests)
    // Why the open document's garment could not be constructed when it was last built ("" = it could).
    const std::string& buildError() const { return buildError_; }
    // Per-fabric index ranges of a custom pattern, drawn with each fabric's VISUAL material (render only).
    // texturePath: resolved fabric texture file (render-only; loaded on the GL thread by the viewport), empty = none.
    struct PatternRenderGroup { std::vector<uint32_t> indices; FabricRenderMaterial material; std::string fabricId; std::string instanceId; std::string texturePath; };
    const std::vector<PatternRenderGroup>& patternRenderGroups() const { return patternGroups_; }

    // New editable pattern document from a template (sized from this avatar's landmarks). "blank" starts empty.
    bool newPatternDocument(const std::string& templateName, const std::string& name, std::string& msg) {
        return replaceDocument("New pattern (" + templateName + ")", [this, templateName, name](std::string& m) {
            return newPatternDocumentNow(templateName, name, m);
        }, msg);
    }

    // New pattern document drafted from a design description (GarmentComposer.h): the compose_garment design command on an
    // empty pattern, built and fitted at once.
    bool newDesignedDocument(const nlohmann::json& design, const std::string& name, std::string& msg) {
        return replaceDocument("New garment from a design", [this, design, name](std::string& m) { return newDesignedDocumentNow(design, name, m); }, msg);
    }

    // THE desktop path for pattern / sewing / fabric / scene edits: the same doc::applyDesignCommand the engine CLI and
    // the agent tools call. Commits a new revision (undoable). rebuild = true re-builds and re-fits the cloth now;
    // otherwise the 3D garment is marked stale until buildPatternNow().
    bool applyDesignCommand(const nlohmann::json& command, std::string& msg, bool rebuild = false, bool dryRun = false) {
        if (currentDoc_.documentId.empty()) { msg = "No open document"; return false; }
        doc::GarmentDocument next = currentDoc_;
        const doc::DesignContext ctx = designContext();
        const doc::CommandResult r = doc::applyDesignCommand(next, command, dryRun, "user", "desktop", &ctx);
        lastCommandIssues_ = r.issues;
        if (!r.ok) { msg = r.errorCode + ": " + r.errorMessage; return false; }   // rejected: document, revision, dirty unchanged
        if (dryRun) { msg = "Preview: " + r.summary; return true; }
        const std::string keyBefore = currentBuildKey();
        docUndoStack_.push_back(currentDoc_);
        if (docUndoStack_.size() > 64) docUndoStack_.erase(docUndoStack_.begin());
        docRedoStack_.clear();
        setDocument(std::move(next));
        docDirty_ = true;
        ++docEpoch_;
        lastCreated_ = r.created;
        // Classified by what changed, not by the op name: a command that leaves the build key unchanged (rename,
        // visual fabric edit, scene, assigning a physically identical fabric, adding an unused fabric) is render-only.
        const std::string key = currentBuildKey();
        const bool renderOnly = key == keyBefore;
        if (renderOnly) refreshPatternRenderGroups();
        else outfitPlanError_.clear();   // a refused plan described the previous state
        refreshBuildState(key);
        msg = r.summary + " (rev " + std::to_string(currentDoc_.revision) + ")";
        if (rebuild && patternBuildStale_) return buildPatternNow(msg);
        return true;
    }
    bool buildPatternNow(std::string& msg) {
        std::string m;
        if (!rebuildFromDocument(true, m)) { msg = m; return false; }
        refreshBuildState(currentBuildKey());
        msg = "Built and fitting rev " + std::to_string(currentDoc_.revision) + " (" + currentDoc_.construction.fingerprintHex + ")";
        return true;
    }
    const std::vector<clo3d::pat::Issue>& lastCommandIssues() const { return lastCommandIssues_; }
    const nlohmann::json& lastCreated() const { return lastCreated_; }
    const doc::GarmentDocument& garmentDocument() const { return currentDoc_; }
    const doc::GarmentDocument& baselineDocument() const { return baselineDoc_; }
    bool documentDirty() const { return docDirty_; }
    const std::string& documentPath() const { return docPath_; }
    bool canUndoDocument() const { return !docUndoStack_.empty(); }
    bool canRedoDocument() const { return !docRedoStack_.empty(); }
    bool hasPreviousFitReport() const { return hasPreviousFitReport_; }
    const FitReport& previousFitReport() const { return previousFitReport_; }

    std::vector<doc::ParameterDelta> documentDiffFromBaseline() const {
        if (!hasActiveDocument() || baselineDoc_.documentId.empty()) return {};
        return doc::diffParameters(baselineDoc_, currentDoc_);
    }

    bool newProjectDocument(const std::string& docKind, const std::string& customName, std::string& msg) {
        if (!doc::isSupportedGarmentKind(docKind)) {
            msg = "Unsupported document garmentKind: " + docKind;
            return false;
        }
        return replaceDocument("New project (" + docKind + ")", [this, docKind, customName](std::string& m) {
            doc::GarmentDocument next = doc::createDefault(docKind, customName, "user", "desktop");
            next.simulation.quality = accurateCloth_ ? "accurate" : "interactive";
            next.simulation.substeps = accurateCloth_ ? 8 : 4;
            installReplacementDocument(std::move(next), std::string(), true);
            std::string bm;
            const bool built = rebuildFromDocument(true, bm);
            baselineDoc_ = currentDoc_;
            m = "Created new project '" + currentDoc_.name + "' (" + currentDoc_.documentId + ")" +
                (built ? std::string() : "; the garment could not be built: " + bm);
            return true;
        }, msg);
    }

    bool applyDocumentParameter(const std::string& param, const nlohmann::json& value, std::string& msg,
                                const std::string& actor = "user", const std::string& source = "desktop") {
        if (!hasActiveDocument()) {
            msg = "Current garment (" + std::string(garmentKindName(kind_)) + ") is not backed by a parametric GarmentDocument.";
            return false;
        }
        doc::GarmentDocument next = currentDoc_;
        doc::ParameterDelta delta{};
        const doc::ValidationResult vr = doc::setParameter(next, param, value, false, actor, source, &delta);
        if (!vr.valid) {
            msg = vr.errorCode + ": " + vr.errorMessage;
            return false;
        }
        // A parameter that cannot be built is rejected as a whole: document, history, dirty flag restored.
        std::vector<doc::GarmentDocument> redoBefore = docRedoStack_;
        const bool dirtyBefore = docDirty_;
        const bool trimmed = docUndoStack_.size() >= 32;
        doc::GarmentDocument trimmedFront = trimmed ? docUndoStack_.front() : doc::GarmentDocument{};
        docUndoStack_.push_back(currentDoc_);
        if (docUndoStack_.size() > 32) docUndoStack_.erase(docUndoStack_.begin());
        docRedoStack_.clear();
        setDocument(std::move(next));
        docDirty_ = true;
        ++docEpoch_;
        if (!rebuildFromDocument(true, msg)) {
            setDocument(std::move(docUndoStack_.back()));
            docUndoStack_.pop_back();
            if (trimmed) docUndoStack_.insert(docUndoStack_.begin(), std::move(trimmedFront));
            docRedoStack_ = std::move(redoBefore);
            docDirty_ = dirtyBefore;
            ++docEpoch_;
            refreshBuildState(currentBuildKey());
            return false;
        }
        msg = "Updated " + param + " (rev " + std::to_string(currentDoc_.revision) + ")";
        return true;
    }

    bool undoDocument(std::string& msg) {
        if (docUndoStack_.empty()) {
            msg = "Nothing to undo on GarmentDocument.";
            return false;
        }
        docRedoStack_.push_back(currentDoc_);
        setDocument(std::move(docUndoStack_.back()));
        docUndoStack_.pop_back();
        docDirty_ = true;
        ++docEpoch_;
        return afterHistoryStep("Reverted to document rev " + std::to_string(currentDoc_.revision), msg);
    }

    bool redoDocument(std::string& msg) {
        if (docRedoStack_.empty()) {
            msg = "Nothing to redo on GarmentDocument.";
            return false;
        }
        docUndoStack_.push_back(currentDoc_);
        setDocument(std::move(docRedoStack_.back()));
        docRedoStack_.pop_back();
        docDirty_ = true;
        ++docEpoch_;
        return afterHistoryStep("Reapplied document rev " + std::to_string(currentDoc_.revision), msg);
    }

    bool saveProjectDocument(const std::string& path, std::string& msg) {
        if (!hasActiveDocument()) {
            msg = "Current garment kind has no persistent GarmentDocument schema yet.";
            return false;
        }
        if (path.empty()) {
            msg = "Project save path is empty.";
            return false;
        }
        // A file this session did not itself read or write there in its present form (another project, or this one
        // changed since by the agent / engine CLI) is kept in <path>.history/ before it is written over.
        std::string kept, onDisk;
        const bool known = path == knownFilePath_ && doc::lifecycle::readBytes(path, onDisk) && onDisk == knownFileBytes_;
        if (!known) {
            std::string kerr;
            if (!doc::lifecycle::keepOverwrittenFile(path, kept, kerr)) {
                msg = "IO_ERROR: " + kerr + " (nothing was saved)";
                return false;
            }
        }
        const doc::ValidationResult sr = doc::saveToFile(path, currentDoc_);
        if (!sr.valid) {
            msg = sr.errorCode + ": " + sr.errorMessage;
            return false;
        }
        rememberFile(path);
        // Saving is synchronous on the main thread: the snapshot written is exactly the open document, and only that
        // state is marked saved (any later edit, undo or redo sets the dirty flag again).
        docPath_ = path;
        docDirty_ = false;
        ++docEpoch_;
        baselineDoc_ = currentDoc_;
        refreshPatternRenderGroups();   // relative texture references resolve against the new folder
        msg = "Saved document rev " + std::to_string(currentDoc_.revision) + " to " + path +
              (kept.empty() ? std::string() : " (a different file was there; it is kept as " + kept + ")");
        return true;
    }

    // Opens a document file in place of the open one (guarded). Atomic: the file is read and validated first; if that
    // fails nothing changes. Once valid, the document, its path, history and dirty state are replaced together; if
    // its garment then cannot be built, the document stays open (it is the file the user asked for) and the build
    // problem is reported (the 3D garment is marked out of date).
    bool openProjectDocument(const std::string& path, std::string& msg, bool startFitting = true) {
        {   // an unreadable / invalid file is refused before anything is asked or replaced
            doc::GarmentDocument probe;
            const doc::ValidationResult lr = doc::loadFromFile(path, probe);
            if (!lr.valid) {
                lastReplaceStatus_ = ReplaceStatus::Failed;
                msg = lr.errorCode + ": " + lr.errorMessage + " (nothing was replaced)";
                return false;
            }
        }
        // The file is read again when the replacement runs (after a possible question): if it became invalid in the
        // meantime, that replacement fails and the open document stays.
        return replaceDocument("Open " + path, [this, path, startFitting](std::string& m) {
            return openProjectDocumentNow(path, m, startFitting);
        }, msg);
    }

    void syncDocumentAppearance(bool customColor, const Vec3& color, float roughness, bool showDetails) {
        if (!hasActiveDocument()) return;
        auto& a = currentDoc_.appearance;
        const bool changed = a.customColor != customColor || a.color.x != color.x || a.color.y != color.y ||
                             a.color.z != color.z || a.roughness != roughness || a.showDetails != showDetails;
        if (!changed) return;
        a.customColor = customColor;
        a.color = color;
        a.roughness = roughness;
        a.showDetails = showDetails;
        docDirty_ = true;   // saved with the document (render-only: the fit is unaffected)
        ++docEpoch_;
    }

private:
    // A pose the avatar can be put in again: the frame of a clip, or the bind pose (clip < 0).
    struct HeldPose { int clip = -1; float seconds = 0.0f; };
    // Everything about the avatar, other than its pose, that the cloth is fitted against.
    struct BodyInputs {
        bool correctives = true, overlapCulling = true, overlay = false;
        std::array<glm::quat, kSmplJointCount> joints{};
        uint64_t contact = 0;   // footwear in contact with the cloth
        bool operator==(const BodyInputs& o) const {
            return correctives == o.correctives && overlapCulling == o.overlapCulling && overlay == o.overlay && contact == o.contact && (!overlay || joints == o.joints);
        }
    };
    // A built garment on its way to being installed.
    struct Candidate {
        GarmentKind kind = GarmentKind::FittedTee;
        FabricPresetId fabric = FabricPresetId::CottonJersey;
        std::shared_ptr<const AvatarGarment> garment;
        HeldPose pose;              // of fitCollider_
        outfit::Result outfit;      // multi-garment document
        OutfitBuild saree;          // saree outfit
        std::string name;
        bool settling = false;      // the installed garment itself, settled further (startFit)
    };

    BodyInputs bodyInputs() const {
        BodyInputs b;
        b.correctives = motion_.poseCorrectives();
        b.overlapCulling = collider_.overlapCulling();
        b.overlay = motion_.jointOverlayActive();
        if (b.overlay) b.joints = motion_.jointOverlay();
        b.contact = fitContactRevision_ ? fitContactRevision_() : 0;
        return b;
    }
    void holdPose(MotionController& m, const HeldPose& p) {
        if (p.clip < 0) { m.resetToRestPose(); return; }
        m.holdClipPose(p.clip);
        if (p.seconds > 0.0f) m.seek(p.seconds);
    }
    // Poses fitMotion_ / fitCollider_, the body garments are built and fitted on. The avatar moves only while it wears
    // nothing: then the fit itself is shown on it.
    void poseFitBody(const HeldPose& pose) {
        fitInputs_ = bodyInputs();
        fitMotion_.setPoseCorrectives(fitInputs_.correctives);
        if (fitInputs_.overlay) fitMotion_.setJointOverlay(fitInputs_.joints);
        else fitMotion_.clearJointOverlay();
        HeldPose own = pose;
        if (pose.clip > MotionController::kAPoseTrouserFitClip) {   // not one of the clips every controller has at the same index
            NamedClip clip;
            clip.name = motion_.clipName(static_cast<size_t>(pose.clip));
            clip.clip = motion_.clipData(static_cast<size_t>(pose.clip));
            own.clip = fitMotion_.addClip(std::move(clip));
        }
        holdPose(fitMotion_, own);
        fitMotion_.deformMesh(character_.renderMesh, fitBody_);
        fitCollider_ = collider_;
        fitCollider_.update(fitBody_.vertices);
        fitCollider_.snapToCurrent();
        fitPose_ = pose;
        if (!installed_) {
            holdPose(motion_, pose);
            heldClip_ = motion_.clipIndex();
            updateBody();
            collider_.snapToCurrent();
        }
    }
    template <class Job>
    static void stopJob(Job& job) { if (job.pending()) { job.cancel(); job.acknowledge(); } }
    // Whatever is being built or fitted is not wanted any more. Does not wait for it.
    void stopGarmentWork() {
        stopJob(outfitJob_);
        stopJob(docOutfitJob_);
        stopJob(fitJob_);
        settleWhenStill_ = false;
        if (installed_) pattern_ = installedGarment_->pattern;
    }
    void restartGarmentWork() {
        ++restartedWork_;
        fitInputs_ = bodyInputs();
        if (fitJob_.pending() && candidate_.settling) { startFit(); return; }
        std::string m;
        if (hasActiveDocument()) { if (!rebuildFromDocument(startFittingWhenBuilt_, m)) status_ = m; }
        else selectGarmentNow(kind_, true, requestedFabric_, false);
    }
    FitOwner documentOwner() const { return {docGeneration_, hasActiveDocument() ? currentBuildKey() : std::string(), currentDoc_.revision}; }
public:
    std::string documentLabel() const { return hasActiveDocument() ? currentDoc_.name : std::string(garmentKindName(kind_)); }
private:

    // The body is posed (poseFitBody) and the garment built on it: fit it on the worker, or install it as arranged.
    void startCandidate(Candidate c, bool startFitting) { startCandidate(std::move(c), startFitting, documentOwner()); }
    void startCandidate(Candidate c, bool startFitting, FitOwner owner, std::unique_ptr<GarmentSimulation> settle = nullptr) {
        c.pose = fitPose_;
        c.fabric = fabric_;
        c.name = documentLabel();
        pattern_ = c.garment->pattern;
        auto collider = std::make_unique<DeformableBodyCollider>(fitCollider_);
        if (!startFitting) {
            GarmentFitResult r;
            const auto t0 = std::chrono::steady_clock::now();
            r.sim = std::make_unique<GarmentSimulation>();
            r.sim->setupSewn(c.garment->sewn, *collider, c.garment->sim);
            r.setupMilliseconds = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            r.collider = std::move(collider);
            installCandidate(std::move(c), std::move(r), owner, false);
            return;
        }
        GarmentFitInput in;
        in.garment = c.garment;
        in.fit = c.garment->fit;
        if (fitTestSettings_) fitTestSettings_(in.fit);
        in.collider = std::move(collider);
        if (settle) {   // copied here: the installed simulation goes on
            settle->copyStateFrom(*garmentSim_, *in.collider);
            in.continueFrom = std::move(settle);
        }
        in.parts = c.outfit.parts;
        in.joints = fitMotion_.evaluation().jointPositions;
        if (fitContact_) in.attachContact = fitContact_(fitMotion_);
        in.live->wantCloth = !installed_;
        if (!installed_) {
            previewMesh_ = c.garment->sewn.placedMesh;
            previewSeen_ = 0;
        }
        candidate_ = std::move(c);
        fitJob_.start(std::move(in), std::move(owner));
        status_ = "Fitting: sewing seams around the avatar";
    }

    // Main thread, between frames: the avatar changes into the candidate. Everything about the previous garment is replaced here and only here.
    void installCandidate(Candidate&& c, GarmentFitResult&& r, const FitOwner& owner, bool fitted) {
        // The avatar goes to the pose the garment was fitted in. What the user was doing goes on from there: a motion chosen or playing starts from
        // this pose (crossfade), a running simulation continues with the new garment.
        const int clip = motion_.clipIndex();
        const bool chosen = clip != heldClip_, playing = motion_.playing();
        holdPose(motion_, c.pose);
        heldClip_ = motion_.clipIndex();
        lastPoseRevision_ = motion_.poseRevision();
        motion_.deformMesh(character_.renderMesh, bodyMesh_);
        collider_ = std::move(*r.collider);
        r.sim->rebindCollider(collider_);
        // The previous simulation lives until the next advance(): this frame's callers may still hold references into it.
        retiredSim_ = std::move(garmentSim_);
        garmentSim_ = std::move(r.sim);
        if (chosen) motion_.setClipIndex(clip);
        if (playing) motion_.setPlaying(true);

        const bool sameDocument = installed_ && installedGeneration_ == owner.generation;
        if (!sameDocument) hasPreviousFitReport_ = false;
        else if (hasFitReport_) { previousFitReport_ = fitReport_; hasPreviousFitReport_ = true; }
        installedGarment_ = c.garment;
        installedKind_ = c.kind;
        installedFabric_ = c.fabric;
        installedName_ = std::move(c.name);
        installedGeneration_ = owner.generation;
        installedKey_ = owner.buildKey;
        installed_ = true;
        ++installs_;
        outfitBuild_ = std::move(c.saree);
        outfitResult_ = std::move(c.outfit);
        outfitMetrics_ = std::move(r.metrics);
        outfitStretch_ = std::move(r.stretch);
        inspection_ = std::move(r.inspection);
        fitReport_ = fitted ? r.report : FitReport{};
        hasFitReport_ = fitted;
        setupMilliseconds_ = r.setupMilliseconds;
        pattern_ = installedGarment_->pattern;
        previewMesh_ = GarmentMesh{};
        if (fitted) garmentSim_->setSubsteps(accurateCloth_ ? 8 : 4);

        // Index ranges per layer, drawn with their own materials.
        blouseIndices_.clear(); sareeIndices_.clear(); petticoatIndices_.clear(); accessoryIndices_.clear();
        frockIndices_.clear(); tieIndices_.clear();
        diagnosticTris_.clear(); diagnostic_ = CollisionDiagnostic{};
        const auto& I = installedGarment_->sewn.flatMesh.indices;
        if (installedKind_ == GarmentKind::SchoolUniform) {
            // Frock (layer 0) and tie (layer 1) drawn with their own render materials.
            const auto& lay = installedGarment_->sewn.vertexLayer;
            for (size_t t = 0; t + 2 < I.size(); t += 3) {
                auto& dst = (I[t] < lay.size() && lay[I[t]] == 1) ? tieIndices_ : frockIndices_;
                dst.insert(dst.end(), {I[t], I[t + 1], I[t + 2]});
            }
        }
        if (installedKind_ == GarmentKind::SareeOutfit) {
            if (outfitBuild_.sareeVertices > 0 || outfitBuild_.accessoryVertices > 0)
                for (size_t t = 0; t + 2 < I.size(); t += 3) {
                    const uint8_t layer = outfitBuild_.layerOf(I[t]);
                    auto& dst = layer == 0 ? blouseIndices_ : layer == 1 ? petticoatIndices_ : layer == 2 ? sareeIndices_ : accessoryIndices_;
                    dst.insert(dst.end(), {I[t], I[t + 1], I[t + 2]});
                }
            outfit_.design.tuckedTopUntil = outfitBuild_.drape.tuckedTopUntil;
            syncAccessoryDesign();
        }
        patternGroups_.clear();
        refreshPatternRenderGroups();
        refreshBuildState(currentBuildKey());
    }
    void installLegacyShell() {
        const GarmentMesh shell = DefaultTShirtMesh::create();
        Candidate c;
        c.kind = GarmentKind::LegacyShell;
        c.name = garmentKindName(c.kind);
        c.garment = std::make_shared<const AvatarGarment>();
        poseFitBody(c.pose);
        GarmentFitResult r;
        r.collider = std::make_unique<DeformableBodyCollider>(fitCollider_);
        r.sim = std::make_unique<GarmentSimulation>();
        r.sim->setupPinned(shell, *r.collider, ClothSimSettings{}, 1.60f);
        r.sim->setSubsteps(accurateCloth_ ? 8 : 4);
        installCandidate(std::move(c), std::move(r), documentOwner(), false);
        gpuAvailable_ = gpuSolver_.init(shell, CLO3D_SHADER_DIR "/cloth");
        status_ = "Legacy shell: pinned above y = 1.60 m, bound to the body surface";
    }

    void pollFitJob() {
        using S = BackgroundJobState;
        const S st = fitJob_.state();
        if (st == S::Idle) return;
        if (st == S::Building) {
            if (!installed_ && fitJob_.live().fetch(previewMesh_, previewSeen_)) {}
            return;
        }
        // Ownership, as for the outfit build: a result is installed only into the document state it was fitted for.
        const FitOwner owner = fitJob_.owner();
        const std::string key = hasActiveDocument() ? currentBuildKey() : std::string();
        const bool current = owner.generation == docGeneration_ && owner.buildKey == key;
        Candidate c = std::move(candidate_);
        candidate_ = Candidate{};
        GarmentFitResult r;
        if (st == S::Ready && fitJob_.take(r) && current) {
            installLatencyMs_ = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - fitJob_.endedAt()).count();
            const FitReport f = r.report;
            const auto t0 = std::chrono::steady_clock::now();
            installCandidate(std::move(c), std::move(r), owner, true);
            installMs_ = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            char buffer[256];
            std::snprintf(buffer, sizeof(buffer), "Fitted in %d steps (%.1f s): max seam gap %.1f mm, %zu/%zu particles inside body",
                          f.steps, f.milliseconds / 1000.0, f.maxSeamGap * 1000.0f, f.penetration.penetrating, f.penetration.particles);
            status_ = buffer;
            return;
        }
        const std::string err = st == S::Ready ? std::string() : fitJob_.acknowledge();
        if (installed_) pattern_ = installedGarment_->pattern;
        previewMesh_ = GarmentMesh{};
        const std::string still = installed_ ? ". The avatar still wears '" + installedName_ + "'" : ". The avatar wears nothing";
        if (!current) {
            ++staleJobResults_;
            status_ = "Discarded a background fit of '" + c.name + "' rev " + std::to_string(owner.revision) + ": the document changed since it started" +
                      (st == S::Cancelled ? " (stopped)" : "");
        } else if (st == S::Cancelled) status_ = "Fit of '" + c.name + "' cancelled" + still;
        else status_ = "Fit of '" + c.name + "' failed: " + err + still;
        refreshBuildState(currentBuildKey());
    }
public:
    // ---- the final fit in the background (phase 16) ----
    // A garment is being built or fitted, or its result waits for the next frame.
    bool garmentWorkPending() const { return outfitJob_.pending() || docOutfitJob_.pending() || fitJob_.pending(); }
    // Stops it at its next safe point; the installed garment stays. The document is not changed.
    void cancelGarmentWork() {
        cancelOutfitBuild();
        cancelDocumentOutfitBuild();
        settleWhenStill_ = false;
        if (fitJob_.pending()) { fitJob_.requestCancel(); status_ = "Cancelling the fit"; }
    }
    const FitJob& fitJob() const { return fitJob_; }
    const std::string& fitTargetName() const { return candidate_.name; }
    bool fitSettles() const { return candidate_.settling; }   // the garment on the avatar itself, settled further
    // The running fit is for the document as it is now. Otherwise its result will be discarded, unless an undo returns to that state.
    bool fitMatchesDocument() const { return fitJob_.owner().generation == docGeneration_ && fitJob_.owner().buildKey == (hasActiveDocument() ? currentBuildKey() : std::string()); }
    // What the avatar wears. false = nothing yet.
    bool garmentInstalled() const { return installed_; }
    GarmentKind installedKind() const { return installedKind_; }
    const std::string& installedName() const { return installedName_; }
    // It belongs to the open document (or selected garment), possibly to an earlier state of it: patternBuildStale().
    bool installedForDocument() const { return installed_ && installedGeneration_ == docGeneration_; }
    uint64_t garmentInstalls() const { return installs_; }
    uint64_t garmentWorkRestarts() const { return restartedWork_; }
    double lastInstallMs() const { return installMs_; }                 // main-thread time of the last installation
    double lastInstallLatencyMs() const { return installLatencyMs_; }   // from the end of the fit to the start of the installation
    // The first garment, while it is fitted: the cloth as it is now. Null otherwise.
    const GarmentMesh* fitPreview() const { return !installed_ && fitting() && !previewMesh_.vertices.empty() ? &previewMesh_ : nullptr; }
    // Something else the cloth touches during a fit (footwear). `contact` is called on the main thread with the body in the fitting pose and returns what
    // to attach to the solver on the worker: it must own copies of everything it uses. `revision` changes whenever the result would.
    using FitContact = std::function<std::function<void(XPBDClothSolver&)>(const MotionController& fittingPose)>;
    void setFitContact(FitContact contact, std::function<uint64_t()> revision) { fitContact_ = std::move(contact); fitContactRevision_ = std::move(revision); }

    // ---- collision diagnostics (optional overlay; UNDER_BLOUSE_CLASSIFICATION_ANALYSIS.md) ----
    // The original "saree under the blouse" metric (same definition as cpp/fitting/tests/SareeMotionHarness.h: saree
    // particle within 3 cm of a blouse particle, more than 5 mm beneath it along that particle's body normal, and closer
    // to the body) and the supplemental classification of its members against the blouse surface.
    struct CollisionDiagnostic {
        size_t original = 0, crossing = 0, opening = 0, outside = 0, ambiguous = 0, boundaryVertices = 0;
        float deepestCrossingMm = 0.0f;
        GarmentDetails crossingMarkers, openingMarkers, outsideMarkers, boundaryMarkers;
    };
    bool& collisionDiagnostics() { return collisionDiagnostics_; }
    const CollisionDiagnostic& collisionDiagnostic() const { return diagnostic_; }
    void refreshCollisionDiagnostic() {
        diagnostic_ = CollisionDiagnostic{};
        if (!hasSaree()) return;
        const auto& P = garmentSim_->solver().positions;
        const SewnGarment& g = installedGarment_->sewn;
        const uint32_t nbl = static_cast<uint32_t>(outfitBuild_.blouseVertices), nb = static_cast<uint32_t>(outfitBuild_.sareeBase()),
                       ne = static_cast<uint32_t>(outfitBuild_.accessoryBase());
        if (diagnosticTris_.empty()) {
            const auto& I = g.flatMesh.indices;
            for (size_t t = 0; t + 2 < I.size(); t += 3) if (I[t] < nbl) diagnosticTris_.push_back({I[t], I[t + 1], I[t + 2]});
            diagnosticClassifier_.setup(diagnosticTris_);
            std::vector<uint32_t> seam;
            for (const auto& sp : g.sewing) if (sp.a < nbl && sp.b < nbl) { seam.push_back(sp.a); seam.push_back(sp.b); }
            diagnosticClassifier_.markInterior(seam);
            std::map<uint64_t, int> ec;
            for (const auto& t : diagnosticTris_) for (int k = 0; k < 3; ++k) { uint32_t a = t[k], b = t[(k + 1) % 3]; if (a > b) std::swap(a, b); ec[(uint64_t(a) << 32) | b]++; }
            std::vector<uint8_t> bnd(nbl, 0);
            for (const auto& [k, n] : ec) if (n == 1) { bnd[k >> 32] = 1; bnd[k & 0xffffffffu] = 1; }
            for (uint32_t v : seam) bnd[v] = 0;
            diagnosticBoundary_.clear();
            for (uint32_t v = 0; v < nbl; ++v) if (bnd[v]) diagnosticBoundary_.push_back(v);
        }
        std::vector<float> dist(ne, 1e9f);
        std::vector<Vec3> normal(ne, Vec3(0.0f));
        for (uint32_t i = 0; i < ne; ++i) {
            if (i >= nbl && i < nb) continue;
            const BodyContact c = collider_.closest(P[i]);
            if (c.found) { dist[i] = c.signedDistance; normal[i] = c.normal; }
        }
        for (uint32_t i = nb; i < ne; ++i) {
            bool bad = false;
            for (uint32_t b = 0; b < nbl && !bad; ++b)
                bad = glm::length(P[b] - P[i]) < 0.03f && glm::dot(P[i] - P[b], normal[b]) < -0.005f && dist[i] < dist[b];
            if (!bad) continue;
            ++diagnostic_.original;
            const LayerClassification lc = diagnosticClassifier_.classify(P[i], P, [&](const Vec3& q) {
                const BodyContact c = collider_.closest(q);
                return c.found ? c.normal : Vec3(0.0f);
            });
            switch (lc.relation) {
                case LayerRelation::Crossing:
                    ++diagnostic_.crossing; diagnostic_.crossingMarkers.addVertexDisc(i, 0.007f, 0.004f, 0);
                    diagnostic_.deepestCrossingMm = std::max(diagnostic_.deepestCrossingMm, -lc.signedDistance * 1000.0f);
                    break;
                case LayerRelation::Opening: ++diagnostic_.opening; diagnostic_.openingMarkers.addVertexDisc(i, 0.007f, 0.004f, 0); break;
                case LayerRelation::Outside: ++diagnostic_.outside; diagnostic_.outsideMarkers.addVertexDisc(i, 0.006f, 0.003f, 0); break;
                default: ++diagnostic_.ambiguous; diagnostic_.outsideMarkers.addVertexDisc(i, 0.004f, 0.003f, 0); break;
            }
        }
        for (uint32_t v : diagnosticBoundary_) diagnostic_.boundaryMarkers.addVertexDisc(v, 0.003f, 0.002f, 0);
        diagnostic_.boundaryVertices = diagnosticBoundary_.size();
    }

    // ---- background outfit build ----
    const OutfitBuildJob& outfitJob() const { return outfitJob_; }
    void cancelOutfitBuild() {
        if (!outfitJob_.busy()) return;
        outfitJob_.requestCancel();
        status_ = "Cancelling the outfit build";
    }
    bool& asyncOutfit() { return asyncOutfit_; }
    double lastOutfitBuildMs() const { return lastOutfitBuildMs_; }
    double lastOutfitSetupMs() const { return setupMilliseconds_; }

    void pollOutfitJob() {
        using S = OutfitBuildJob::State;
        const S st = outfitJob_.state();
        if (st == S::Ready) {
            Candidate c;
            if (!outfitJob_.take(c.saree)) return;
            lastOutfitBuildMs_ = outfitJob_.buildMilliseconds();
            c.kind = GarmentKind::SareeOutfit;
            c.garment = std::make_shared<const AvatarGarment>(c.saree.garment);
            startCandidate(std::move(c), startFittingWhenBuilt_);
            char buf[160];
            std::snprintf(buf, sizeof buf, "Outfit prepared in %.1f s (background); settling", lastOutfitBuildMs_ / 1000.0);
            status_ = buf;
        } else if (st == S::Failed || st == S::Cancelled) {
            const std::string err = outfitJob_.acknowledge();
            status_ = st == S::Cancelled ? "Outfit build cancelled" : "Saree outfit: " + err;
        }
    }

    // Settles the garment the avatar wears further, in the avatar's present pose. The garment keeps its cloth until that is done.
    void startFit() {
        if (!installed_ || installedKind_ == GarmentKind::LegacyShell) return;
        if (!installedForDocument() || patternBuildStale_) { resetGarment(); return; }
        stopGarmentWork();
        if (motion_.crossfading()) {   // between two poses: advance() starts it when the avatar has arrived
            settleWhenStill_ = true;
            status_ = "Settling the garment when the avatar is in its pose";
            return;
        }
        poseFitBody(HeldPose{motion_.inRestPose() ? -1 : motion_.clipIndex(), motion_.inRestPose() ? 0.0f : motion_.timeSeconds()});
        Candidate c;
        c.kind = installedKind_;
        c.garment = installedGarment_;
        c.outfit = outfitResult_;
        c.saree = outfitBuild_;
        c.settling = true;
        startCandidate(std::move(c), true, documentOwner(), std::make_unique<GarmentSimulation>());
        status_ = "Settling the garment";
    }

    // Re-fit: a document-backed garment is rebuilt from its open document (edits kept, nothing replaced); other
    // garments are rebuilt from their generator.
    void resetGarment() {
        if (hasActiveDocument()) {
            std::string m;
            if (!rebuildFromDocument(true, m)) status_ = m;
            refreshBuildState(currentBuildKey());
            return;
        }
        selectGarment(kind_, true, fabricOverride_ ? static_cast<int>(fabric_) : -1);
    }
    void setFabricPreset(FabricPresetId id) {
        if (kind_ == GarmentKind::SareeOutfit || kind_ == GarmentKind::SareeBlouse) {
            outfit_.fabric = id;
            rebuildOutfit(kind_ == GarmentKind::SareeOutfit);
            return;
        }
        if (hasActiveDocument()) {
            std::string msg;
            applyDocumentParameter("material.presetId", doc::fabricPresetIdToString(id), msg);
            status_ = msg;
            return;
        }
        fabricOverride_ = id != defaultFabricFor(kind_);
        selectGarment(kind_, true, fabricOverride_ ? static_cast<int>(id) : -1);
    }
    FabricPresetId fabricPreset() const { return fabric_; }
    // ---- saree outfit ----
    OutfitDefinition& outfit() { return outfit_; }
    const OutfitDefinition& outfit() const { return outfit_; }
    const OutfitBuild& outfitBuild() const { return outfitBuild_; }
    bool hasSaree() const { return installedKind_ == GarmentKind::SareeOutfit && outfitBuild_.sareeVertices > 0; }
    // ---- school uniform ----
    SchoolUniformConfig& uniformConfig() { return uniformConfig_; }
    const SchoolUniformConfig& uniformConfigView() const { return uniformConfig_; }
    SchoolUniformRenderStyle& uniformStyle() { return uniformStyle_; }
    const SchoolUniformRenderStyle& uniformStyleView() const { return uniformStyle_; }
    bool isSchoolUniform() const { return kind_ == GarmentKind::SchoolUniform; }
    const std::vector<uint32_t>& frockIndices() const { return frockIndices_; }
    const std::vector<uint32_t>& tieIndices() const { return tieIndices_; }
    double uniformBuildMs() const { return uniformBuildMs_; }
    bool hasPetticoat() const { return installedKind_ == GarmentKind::SareeOutfit && outfitBuild_.petticoatVertices > 0; }
    const std::vector<uint32_t>& blouseIndices() const { return blouseIndices_; }
    const std::vector<uint32_t>& sareeIndices() const { return sareeIndices_; }
    const std::vector<uint32_t>& petticoatIndices() const { return petticoatIndices_; }
    const std::vector<uint32_t>& accessoryIndices() const { return accessoryIndices_; }
    bool hasAccessory() const { return installedKind_ == GarmentKind::SareeOutfit && outfitBuild_.accessoryVertices > 0; }
    // The design is render-only: it can change at any time without rebuilding the cloth.
    SareeDesign& sareeDesign() { SareeOutfit::syncDesign(outfit_); return outfit_.design; }
    const SareeDesign& sareeDesignView() const { return outfit_.design; }
    // Accessory (dupatta / shawl) decoration: the same UV-anchored pattern engine, laid out on the accessory's
    // own fabric rectangle (border along both long edges, no pallu).
    SareeDesign& accessoryDesign() { syncAccessoryDesign(); return accessoryDesign_; }
    const SareeDesign& accessoryDesignView() const { return accessoryDesign_; }
    void syncAccessoryDesign() {
        const DrapedTextileDefinition td = DrapedTextileDefinition::of(outfit_.accessory);
        accessoryDesign_.length = td.fabric.length;
        accessoryDesign_.width = td.fabric.width;
        accessoryDesign_.palluStart = td.fabric.length;
        accessoryDesign_.tuckedTopUntil = 0.0f;
    }
    // Rebuild and re-fit with the current outfit definition (blouse / drape / fabric changes).
    void rebuildOutfit(bool sareeOn) {
        outfit_.includeSaree = sareeOn;
        selectGarment(sareeOn ? GarmentKind::SareeOutfit : GarmentKind::SareeBlouse, true, static_cast<int>(outfit_.fabric));
    }
    bool saveOutfit(const std::string& path, std::string& msg) const {
        if (!SareeOutfit::save(outfit_, path, msg)) return false;
        msg = "Saved " + path;
        return true;
    }
    // Installs a saree outfit definition and builds it. Replaces the open document WITHOUT asking: only for the `run` of a
    // guarded replacement (loadOutfit below, EditingContexts::loadOutfit, RecoverySession::restore).
    void installOutfitDefinition(const OutfitDefinition& d) {
        outfit_ = d;
        selectGarmentNow(d.includeSaree ? GarmentKind::SareeOutfit : GarmentKind::SareeBlouse, true, static_cast<int>(d.fabric));
    }
    // Opens recovered work as an UNSAVED document (same rule as above). `path`: the project file it belongs to, or "".
    // That file has not been read by this session, so saving over it keeps a copy of it first.
    void installRecoveredDocument(const doc::GarmentDocument& d, const std::string& path, std::string& msg) {
        installReplacementDocument(d, path, true);
        std::string bm;
        const bool built = rebuildFromDocument(true, bm);
        msg = "'" + currentDoc_.name + "' (rev " + std::to_string(currentDoc_.revision) + ")" +
              (built ? std::string() : "; the garment could not be built: " + bm);
    }
    // The open document's file as this session last read or wrote it ("" = never).
    const std::string& knownFileBytes() const {
        static const std::string none;
        return !docPath_.empty() && docPath_ == knownFilePath_ ? knownFileBytes_ : none;
    }
    bool loadOutfit(const std::string& path, std::string& msg) {
        OutfitDefinition d;
        if (!SareeOutfit::load(path, d, msg)) return false;
        // Replaces the open document (guarded): until the question is answered neither the document nor the current
        // saree definition changes, and the caller is not told that the file was loaded.
        return replaceDocument("Load saree outfit " + path, [this, d, path](std::string& m) {
            installOutfitDefinition(d);
            m = "Loaded " + path;
            return true;
        }, msg);
    }
    // The fabric of the garment on the avatar (fabricPreset(): the one selected).
    const FabricPreset& fabric() const { return FabricPresets::get(installed_ ? installedFabric_ : fabric_); }
    const ClothSimSettings& clothSettings() const { return installedGarment_->sim; }
    // Render-only details of the current garment (not simulated) and their meshes on the current cloth state.
    const GarmentDetails& details() const { return installedGarment_->details; }
    const GarmentDetails::Meshes& detailMeshes() const {
        const GarmentMesh& cloth = garmentSim_->renderMesh();
        installedGarment_->details.build(cloth.vertices, cloth.normals, detailMeshes_);
        return detailMeshes_;
    }

    // The final fit is running, or its result waits for the next frame.
    bool fitting() const { return fitJob_.pending(); }
    float fitProgress() const { return fitJob_.progress(); }   // steps done / the most it may take; a fit usually converges earlier
    // Of the garment on the avatar, if it belongs to the open document and nothing newer is being fitted.
    bool hasFitReport() const { return hasFitReport_ && installedForDocument() && !fitting(); }
    const FitReport& fitReport() const { return fitReport_; }
    // What is wrong with the fitted garment, and where (GarmentInspector.h). Meaningful while hasFitReport().
    const inspect::Report& inspection() const { return inspection_; }
    const std::string& status() const { return status_; }
    GarmentKind garmentKind() const { return kind_; }
    const Garment& pattern() const { return pattern_; }
    const SewnGarment& sewnGarment() const { return garmentSim_->garment(); }
    const GarmentSimulation& garmentSimulation() const { return *garmentSim_; }
    const ClothFrameMetrics& lastMeasuredFrame() const { return lastMeasured_; }

    // ---- character -----------------------------------------------------------------------------------------
    // Imports a BVH clip, retargets it to the rig and adds it to the clip library. Returns the clip index or -1.
    int importBvh(const std::string& path, float unitScale, std::string& message) {
        std::ifstream f(path, std::ios::binary);
        if (!f) { message = "cannot open " + path; return -1; }
        std::stringstream ss; ss << f.rdbuf();
        std::string name = path.substr(path.find_last_of("/\\") + 1);
        auto result = BvhImporter::importForRig(ss.str(), unitScale, character_.rig, name);
        if (!result.ok) { message = "BVH import failed: " + result.error; return -1; }
        const int index = motion_.addClip(std::move(result.clip));
        message = "Imported '" + name + "': " + std::to_string(result.motion.frameCount) + " frames, " +
                  std::to_string(result.mappedJoints) + "/24 joints mapped";
        return index;
    }

    const CharacterAsset& character() const { return character_; }
    MotionController& motion() { return motion_; }
    const MotionController& motion() const { return motion_; }
    const DeformableBodyCollider& collider() const { return collider_; }

    bool initialized() const { return initialized_; }
    bool gpuAvailable() const { return gpuAvailable_ && installedKind_ == GarmentKind::LegacyShell; }
    float lastStepMs() const { return lastStepMs_; }

    bool& isSimulating() { return isSimulating_; }
    bool& useGPUBackend() { return useGPUBackend_; }
    const bool& isSimulating() const { return isSimulating_; }
    const bool& useGPUBackend() const { return useGPUBackend_; }
    bool gpuPathActive() const { return installedKind_ == GarmentKind::LegacyShell && useGPUBackend_ && gpuAvailable_; }

    // Current garment surface (CPU path).
    GarmentMesh& clothMesh() { return clothView_ = garmentSim_->renderMesh(), clothView_; }
    const GarmentMesh& clothRenderMesh() const { return garmentSim_->renderMesh(); }
    const GarmentMesh& bodyMesh() const { return bodyMesh_; }
    XPBDClothSolver& cpuSolver() { return garmentSim_->solver(); }
    const XPBDClothSolver& cpuSolver() const { return garmentSim_->solver(); }
    GPUXPBDClothSolver& gpuSolver() { return gpuSolver_; }
    const GPUXPBDClothSolver& gpuSolver() const { return gpuSolver_; }

    size_t zdecnClipCount() const { return zdecnClips_; }

    // Comparison toggles: SMPL pose blend shapes and overlap-aware (outer hull) body collision.
    void setPoseCorrectives(bool enabled) { motion_.setPoseCorrectives(enabled); forceBodyUpdate_ = true; updateBody(); }
    bool poseCorrectives() const { return motion_.poseCorrectives(); }
    void setOverlapCulling(bool enabled) { collider_.setOverlapCulling(enabled); }
    bool overlapCulling() const { return collider_.overlapCulling(); }
    size_t culledBodyTriangles() const { return collider_.culledTriangles(); }

    // Cloth quality: 4 substeps (interactive, ~50 ms/frame for the tee) or 8 (accurate, ~110 ms/frame; validated
    // against every ZD_ECN motion in test_zdecn_motion_cloth).
    // Fitting always runs at 4 substeps (the validated fitting setup); the choice applies to the simulation of the installed garment.
    void setAccurateCloth(bool accurate) {
        accurateCloth_ = accurate;
        garmentSim_->setSubsteps(accurate ? 8 : 4);
        if (hasActiveDocument()) {
            const std::string q = accurate ? "accurate" : "interactive";
            if (currentDoc_.simulation.quality != q || currentDoc_.simulation.substeps != (accurate ? 8 : 4)) {
                currentDoc_.simulation.quality = q;
                currentDoc_.simulation.substeps = accurate ? 8 : 4;
                docDirty_ = true;   // a document setting (saved with it)
                ++docEpoch_;
                const std::string key = currentBuildKey();
                if (garmentWorkPending() && !jobBuildsKey(key)) restartGarmentWork();   // it was started for the other setting
                refreshBuildState(key);
            }
        }
    }
    bool accurateCloth() const { return accurateCloth_; }

private:
    // Adds every ZD_ECN generator clip (tools/export_zdecn_motions.py) to the motion library, named
    // "ZD-ECN <action>". Missing directory is not an error: the built-in clips remain available.
    void loadZdecnMotions(const std::string& dir) {
        for (const std::string& file : SmplMotionClip::listClips(dir)) {
            auto result = SmplMotionClip::load(dir + "/" + file, "ZD-ECN " + SmplMotionClip::displayName(file), character_.rig.restJoints);
            if (result.ok) { motion_.addClip(std::move(result.clip)); ++zdecnClips_; }
        }
    }

    void updateBody() {
        const uint64_t revision = motion_.poseRevision();
        if (revision != lastPoseRevision_ || forceBodyUpdate_) {
            forceBodyUpdate_ = false;
            motion_.deformMesh(character_.renderMesh, bodyMesh_);
            collider_.update(bodyMesh_.vertices);
            lastPoseRevision_ = revision;
            // Motion history is only meaningful while cloth is being simulated; otherwise do not sweep later.
            if (!isSimulating_) collider_.snapToCurrent();
        } else if (collider_.moving()) {
            collider_.snapToCurrent();
        }
    }

    // ---- document lifecycle helpers (phase 14) ----
    // Common start of every replacement: new document identity, pending questions obsolete, background work for the
    // previous document stopped. The avatar keeps the previous garment until one of the new document is installed.
    void beginReplacement() {
        ++docGeneration_;
        ++docEpoch_;
        guard_.reset();
        stopGarmentWork();
        outfitPlanError_.clear();
    }
    void installReplacementDocument(doc::GarmentDocument next, const std::string& path, bool dirty) {
        buildError_.clear();
        beginReplacement();
        setDocument(std::move(next));
        docUndoStack_.clear();
        docRedoStack_.clear();
        docPath_ = path;
        forgetFile();   // the file written for the previous document is another document's file now
        docDirty_ = dirty;
        kind_ = garmentKindForDocKind(currentDoc_.garmentKind);
        baselineDoc_ = currentDoc_;
        patternBuildStale_ = true;
    }
    bool newOutfitDocumentNow(const std::string& name, const nlohmann::json& garments, std::string& msg, bool build) {
        doc::GarmentDocument next;
        const doc::DesignContext ctx = designContext();
        const doc::CommandResult r = doc::createOutfitDocument(name, garments, next, &ctx, "user", "desktop");
        if (!r.ok) { msg = r.errorCode + ": " + r.errorMessage; return false; }   // nothing replaced
        next.simulation.quality = accurateCloth_ ? "accurate" : "interactive";
        next.simulation.substeps = accurateCloth_ ? 8 : 4;
        installReplacementDocument(std::move(next), std::string(), true);
        if (currentDoc_.instances.empty() || !build) {
            msg = "Created outfit '" + currentDoc_.name + "': add garments from the library, then Build & Fit";
            refreshPatternRenderGroups();
            return true;
        }
        std::string bm;
        if (!rebuildFromDocument(true, bm)) {
            msg = "Created outfit '" + currentDoc_.name + "'; the build was not started: " + bm;
            return true;
        }
        baselineDoc_ = currentDoc_;
        msg = bm;
        return true;
    }
    bool newDesignedDocumentNow(const nlohmann::json& design, const std::string& name, std::string& msg) {
        doc::GarmentDocument next;
        doc::ValidationResult cr = doc::createPatternDocument("blank", character_.landmarks, next, name.empty() ? "Designed garment" : name, "user", "desktop");
        if (!cr.valid) { msg = cr.errorCode + ": " + cr.errorMessage; return false; }
        doc::DesignContext ctx;
        ctx.landmarks = &character_.landmarks;
        const doc::CommandResult r = doc::applyDesignCommand(next, {{"op", "compose_garment"}, {"design", design}}, false, "user", "desktop", &ctx);
        if (!r.ok) { msg = r.errorCode + ": " + r.errorMessage; return false; }   // nothing replaced
        next.simulation.quality = accurateCloth_ ? "accurate" : "interactive";
        next.simulation.substeps = accurateCloth_ ? 8 : 4;
        next.simulation.selfCollision = next.simulation.pressedSeams = next.simulation.contactFriction = next.simulation.joinedSeams = next.simulation.movingFit = true;
        installReplacementDocument(std::move(next), std::string(), true);
        lastCreated_ = r.created;
        std::string bm;
        if (!rebuildFromDocument(true, bm)) { msg = r.summary + "; the garment could not be built: " + bm; return true; }
        msg = r.summary;
        return true;
    }
    bool newPatternDocumentNow(const std::string& templateName, const std::string& name, std::string& msg) {
        doc::GarmentDocument next;
        const doc::ValidationResult cr = doc::createPatternDocument(templateName, character_.landmarks, next, name, "user", "desktop");
        if (!cr.valid) { msg = cr.errorCode + ": " + cr.errorMessage; return false; }   // nothing replaced
        next.simulation.quality = accurateCloth_ ? "accurate" : "interactive";
        next.simulation.substeps = accurateCloth_ ? 8 : 4;
        installReplacementDocument(std::move(next), std::string(), true);
        if (currentDoc_.pattern.pieces.empty()) {
            msg = "Created empty pattern '" + currentDoc_.name + "': add pieces in the Pattern workspace, then Build & Fit";
            return true;
        }
        std::string bm;
        if (!rebuildFromDocument(true, bm)) {
            msg = "Created pattern '" + currentDoc_.name + "'; the garment could not be built: " + bm;
            return true;
        }
        baselineDoc_ = currentDoc_;
        msg = "Created pattern '" + currentDoc_.name + "' (" + currentDoc_.documentId + ")";
        return true;
    }
    // The bytes at `path` as this session last read or wrote them (see saveProjectDocument).
    void rememberFile(const std::string& path) {
        knownFilePath_ = path;
        if (!doc::lifecycle::readBytes(path, knownFileBytes_)) forgetFile();
    }
    void forgetFile() { knownFilePath_.clear(); knownFileBytes_.clear(); }
    bool openProjectDocumentNow(const std::string& path, std::string& msg, bool startFitting) {
        doc::GarmentDocument loaded;
        const doc::ValidationResult lr = doc::loadFromFile(path, loaded);
        if (!lr.valid) { msg = lr.errorCode + ": " + lr.errorMessage; return false; }   // nothing replaced
        installReplacementDocument(std::move(loaded), path, false);
        rememberFile(path);
        std::string bm;
        const bool built = rebuildFromDocument(startFitting, bm);
        baselineDoc_ = currentDoc_;
        msg = "Loaded '" + currentDoc_.name + "' (rev " + std::to_string(currentDoc_.revision) +
              (currentDoc_.metadata.migratedFromSchemaVersion == 1 ? ", migrated from schema v1" : "") + ")" +
              (built ? std::string() : "; the garment could not be built: " + bm);
        if (!built) status_ = msg;
        return true;
    }
    // A build or fit is under way (or finished, not yet installed) for exactly this document state.
    bool jobBuildsKey(const std::string& key) const {
        const auto builds = [&](const FitOwner& o) { return o.generation == docGeneration_ && o.buildKey == key; };
        const auto alive = [](const auto& job) { return (job.state() == BackgroundJobState::Building || job.state() == BackgroundJobState::Ready) && !job.cancelRequested(); };
        return (alive(docOutfitJob_) && builds(docOutfitJob_.owner())) || (alive(fitJob_) && builds(fitJob_.owner()));
    }
    bool installedMatches(const std::string& key) const { return installedForDocument() && !installedKey_.empty() && installedKey_ == key; }
    // The 3D garment is out of date unless it was built from this state or a build for it is under way.
    void refreshBuildState(const std::string& key) {
        if (!hasActiveDocument()) { patternBuildStale_ = !installedForDocument() && !garmentWorkPending(); return; }
        patternBuildStale_ = !(installedMatches(key) || jobBuildsKey(key));
    }
    // Undo / redo moved the document to another revision. If that revision builds the same garment as the one
    // installed (or being built), nothing is rebuilt: only the render groups are refreshed (names, colours, textures).
    // A build running for another state is stopped (its result could not be installed anyway). Otherwise the garment
    // is rebuilt from the document, as for any construction change.
    bool afterHistoryStep(const std::string& what, std::string& msg) {
        const std::string key = currentBuildKey();
        outfitPlanError_.clear();   // a refused plan described another state (a rebuild below re-plans)
        if (installedMatches(key) || jobBuildsKey(key)) {
            if (!jobBuildsKey(key)) {   // the garment on the avatar is right: a build or fit of another state is not needed
                if (docOutfitJob_.busy()) docOutfitJob_.requestCancel();
                if (fitJob_.busy()) fitJob_.requestCancel();
            }
            refreshPatternRenderGroups();
            refreshBuildState(key);
            ++historyReuses_;
            msg = what + " (no rebuild: the 3D garment already matches)";
            return true;
        }
        ++historyRebuilds_;
        std::string bm;
        if (!rebuildFromDocument(true, bm)) {
            msg = what + "; the garment could not be rebuilt: " + bm;
            status_ = msg;
            return true;   // the history step itself happened
        }
        refreshBuildState(key);
        msg = what;
        return true;
    }

    // `built`: the default document's garment, for its construction record.
    void syncNewDocumentForKind(GarmentKind kind, int fabric, const AvatarGarment& built) {
        const std::string dk = docKindForGarmentKind(kind);
        ++docGeneration_;   // a garment switch replaces the open document (selectGarment guards it)
        ++docEpoch_;
        guard_.reset();
        outfitPlanError_.clear();
        docUndoStack_.clear();
        docRedoStack_.clear();
        docPath_.clear();
        forgetFile();
        docDirty_ = false;
        if (dk.empty()) {
            setDocument(doc::GarmentDocument{});
            baselineDoc_ = doc::GarmentDocument{};
            return;
        }
        setDocument(doc::createDefault(dk, garmentKindName(kind), "user", "desktop"));
        if (fabric >= 0) {
            currentDoc_.material.presetId = doc::fabricPresetIdToString(static_cast<FabricPresetId>(fabric));
            currentDoc_.material.presetOverride =
                (static_cast<FabricPresetId>(fabric) != doc::defaultFabricPresetForKind(dk));
        }
        currentDoc_.simulation.quality = accurateCloth_ ? "accurate" : "interactive";
        currentDoc_.simulation.substeps = accurateCloth_ ? 8 : 4;
        const uint64_t fp = doc::computeSewnFingerprint(built.sewn);
        currentDoc_.construction.fingerprint = fp;
        currentDoc_.construction.fingerprintHex = doc::hex64(fp);
        currentDoc_.construction.panelCount = built.pattern.panels.size();
        currentDoc_.construction.seamCount = built.sewn.seamsBuilt;
        currentDoc_.construction.vertexCount = built.sewn.flatMesh.vertices.size();
        currentDoc_.construction.triangleCount = built.sewn.flatMesh.indices.size() / 3;
        currentDoc_.construction.panelNames.clear();
        for (const auto& p : built.pattern.panels) currentDoc_.construction.panelNames.push_back(p.name);
        if (!currentDoc_.revisionHistory.empty()) {
            currentDoc_.revisionHistory.back().fingerprintHex = currentDoc_.construction.fingerprintHex;
        }
        baselineDoc_ = currentDoc_;
    }

    bool rebuildFromDocument(bool startFitting, std::string& msg) {
        // Outfits plan first: a refused plan (e.g. NO_VISIBLE_GARMENTS) leaves the installed fit, its results and any
        // build under way untouched (phase 14).
        if (currentDoc_.garmentKind == "outfit") return rebuildOutfitDocument(startFitting, msg);
        // Built first: a garment that cannot be built leaves the installed one, and any work under way, untouched.
        kind_ = garmentKindForDocKind(currentDoc_.garmentKind);
        doc::parseFabricPresetId(currentDoc_.material.presetId, fabric_);
        fabricOverride_ = currentDoc_.material.presetOverride;
        accurateCloth_ = (currentDoc_.simulation.quality == "accurate");

        if (currentDoc_.garmentKind == "pattern" && currentDoc_.pattern.pieces.empty()) {
            msg = "NO_PIECES: the pattern has no pieces to build";
            status_ = msg;
            patternBuildStale_ = true;
            return false;
        }
        const int pose = currentDoc_.garmentKind == "pattern"
            ? (currentDoc_.pattern.fitPose == "a_pose" ? MotionController::kAPoseClip
               : currentDoc_.pattern.fitPose == "trouser_fit" ? MotionController::kTrouserFitClip
               : currentDoc_.pattern.fitPose == "a_pose+trouser_fit" ? MotionController::kAPoseTrouserFitClip : -1)
            : currentDoc_.garmentKind == "fitted_tee" ? fitPoseClipFor(GarmentKind::FittedTee)
            : currentDoc_.garmentKind == "aline_skirt" ? fitPoseClipFor(GarmentKind::Skirt)
            : fitPoseClipFor(kind_);
        const HeldPose poseBefore = fitPose_;
        const BodyInputs inputsBefore = fitInputs_;
        poseFitBody(HeldPose{pose});
        AvatarGarment built;
        buildError_.clear();
        const doc::ValidationResult br = doc::buildGarment(
            currentDoc_, character_.landmarks, fitMotion_.evaluation().jointPositions, built);
        if (!br.valid) {
            if (garmentWorkPending()) { poseFitBody(poseBefore); fitInputs_ = inputsBefore; }   // still the running one's
            msg = br.errorCode + ": " + br.errorMessage;
            status_ = msg;
            buildError_ = msg;
            refreshBuildState(currentBuildKey());
            return false;
        }
        stopGarmentWork();
        status_.clear();
        Candidate c;
        c.kind = kind_;
        c.garment = std::make_shared<const AvatarGarment>(std::move(built));
        startFittingWhenBuilt_ = startFitting;
        startCandidate(std::move(c), startFitting);
        refreshBuildState(currentBuildKey());
        return true;
    }

    // Groups the built garment's triangles by the fabric of their piece (vertexPanel -> piece order) and gives each
    // group that fabric's visual material. Render only: physical materials were set by doc::buildGarment.
    // While the avatar wears a garment of another document its groups stay as they are.
    void refreshPatternRenderGroups() {
        if (!installedForDocument()) return;
        patternGroups_.clear();
        if (installedKind_ != GarmentKind::CustomPattern) return;
        if (currentDoc_.garmentKind == "outfit") { refreshOutfitRenderGroups(); return; }
        if (currentDoc_.garmentKind != "pattern") {
            // Registered style document (no fabric library): one group with the document's own appearance (colour,
            // roughness) over the generator's mesh and its material preset's render look.
            const auto& I = installedGarment_->sewn.flatMesh.indices;
            if (I.empty()) return;
            PatternRenderGroup g;
            g.indices = I;
            if (!currentDoc_.fabrics.empty()) {
                setGroupMaterial(g, &currentDoc_.fabrics.front());
            } else {
                FabricPresetId pid = FabricPresetId::CottonJersey;
                doc::parseFabricPresetId(currentDoc_.material.presetId, pid);
                g.material = FabricPresets::renderMaterial(FabricPresets::get(pid), currentDoc_.appearance.color, currentDoc_.appearance.roughness);
            }
            patternGroups_.push_back(std::move(g));
            return;
        }
        const auto& I = installedGarment_->sewn.flatMesh.indices;
        const auto& vp = installedGarment_->sewn.vertexPanel;
        const auto& pieces = currentDoc_.pattern.pieces;
        auto fabricOf = [&](size_t piece) -> const doc::FabricEntry* {
            const std::string id = piece < pieces.size() && !pieces[piece].fabricId.empty() ? pieces[piece].fabricId
                                 : (currentDoc_.fabrics.empty() ? std::string() : currentDoc_.fabrics.front().id);
            for (const auto& f : currentDoc_.fabrics) if (f.id == id) return &f;
            return nullptr;
        };
        for (size_t t = 0; t + 2 < I.size(); t += 3) {
            const size_t piece = I[t] < vp.size() ? vp[I[t]] : 0;
            const doc::FabricEntry* f = fabricOf(piece);
            const std::string id = f ? f->id : std::string();
            auto it = std::find_if(patternGroups_.begin(), patternGroups_.end(), [&](const PatternRenderGroup& g) { return g.fabricId == id; });
            if (it == patternGroups_.end()) {
                PatternRenderGroup g;
                setGroupMaterial(g, f);
                patternGroups_.push_back(std::move(g));
                it = patternGroups_.end() - 1;
            }
            it->indices.insert(it->indices.end(), {I[t], I[t + 1], I[t + 2]});
        }
    }

    // Render material of a fabric (visual only: colour, roughness, sheen, optional texture reference). Physical
    // materials come from doc::buildGarment and are never touched here.
    void setGroupMaterial(PatternRenderGroup& g, const doc::FabricEntry* f) {
        g.fabricId = f ? f->id : std::string();
        FabricPresetId pid = FabricPresetId::CottonJersey;
        if (f) doc::parseFabricPresetId(f->physical.presetId, pid);
        g.material = FabricPresets::renderMaterial(FabricPresets::get(pid), f ? f->visual.color : Vec3(0.6f), f ? f->visual.roughness : 0.85f);
        if (f) g.material.sheen = f->visual.sheen;
        g.texturePath.clear();
        if (f && !f->visual.textureAsset.empty()) {
            const std::filesystem::path dir = docPath_.empty() ? std::filesystem::path() : std::filesystem::path(docPath_).parent_path();
            g.texturePath = texture::resolveReference(f->visual.textureAsset, dir).generic_string();
            g.material.textureScaleM = f->visual.textureScaleM;
            g.material.textureRotationRad = glm::radians(f->visual.textureRotationDeg);
        }
    }

    // Outfit: one group per (garment, fabric). Pattern garments map their pieces to fabrics (the piece's own fabric,
    // else the garment's); registered styles use the garment's fabric. Hidden garments are not in the build.
    void refreshOutfitRenderGroups() {
        const auto& I = installedGarment_->sewn.flatMesh.indices;
        const auto& vp = installedGarment_->sewn.vertexPanel;
        if (I.empty() || outfitResult_.parts.empty()) return;
        auto fabricById = [&](const std::string& id) -> const doc::FabricEntry* {
            for (const auto& f : currentDoc_.fabrics) if (f.id == id) return &f;
            return nullptr;
        };
        for (const auto& part : outfitResult_.parts) {
            const doc::GarmentInstance* inst = doc::findInstance(currentDoc_, part.instanceId);
            size_t panelBase = SIZE_MAX;
            for (size_t v = part.vertexBegin; v < part.vertexEnd && v < vp.size(); ++v) panelBase = std::min<size_t>(panelBase, vp[v]);
            const size_t firstGroup = patternGroups_.size();
            for (size_t t = part.triangleBegin; t < part.triangleEnd && 3 * t + 2 < I.size(); ++t) {
                std::string fid = inst ? inst->fabricId : std::string();
                if (inst && inst->garment.garmentKind == "pattern" && I[3 * t] < vp.size() && panelBase != SIZE_MAX) {
                    const size_t piece = vp[I[3 * t]] - panelBase;
                    const auto& pieces = inst->garment.pattern.pieces;
                    if (piece < pieces.size() && !pieces[piece].fabricId.empty()) fid = pieces[piece].fabricId;
                }
                auto it = std::find_if(patternGroups_.begin() + static_cast<std::ptrdiff_t>(firstGroup), patternGroups_.end(),
                                       [&](const PatternRenderGroup& g) { return g.fabricId == fid; });
                if (it == patternGroups_.end()) {
                    PatternRenderGroup g;
                    setGroupMaterial(g, fabricById(fid));
                    g.instanceId = part.instanceId;
                    patternGroups_.push_back(std::move(g));
                    it = patternGroups_.end() - 1;
                }
                it->indices.insert(it->indices.end(), {I[3 * t], I[3 * t + 1], I[3 * t + 2]});
            }
        }
    }

    void ensureAPoseJoints() {
        if (haveAPoseJoints_) return;
        MotionController aPose;
        aPose.initialize(character_.renderMesh, character_.rig);
        aPose.holdClipPose(MotionController::kAPoseClip);
        aPoseJoints_ = aPose.evaluation().jointPositions;
        haveAPoseJoints_ = true;
    }

    // Outfit document: plan on the main thread (each garment built from its own document, placement applied; ~0.2 s),
    // then the layered assembly (inner garments fitted alone) on DocumentOutfitJob; pollDocumentOutfitJob installs the
    // combined garment and starts the final fit.
    bool rebuildOutfitDocument(bool startFitting, std::string& msg) {
        ensureAPoseJoints();
        outfit::Plan plan = outfit::plan(currentDoc_, character_.landmarks, aPoseJoints_, &character_);
        if (!plan.ok) {
            msg = plan.errorCode + ": " + plan.errorMessage;
            status_ = msg;
            outfitPlanError_ = msg;
            patternBuildStale_ = true;
            return false;
        }
        // The plan is valid: from here on this build replaces whatever was built or being built.
        stopGarmentWork();
        kind_ = GarmentKind::CustomPattern;
        doc::parseFabricPresetId(currentDoc_.material.presetId, fabric_);
        fabricOverride_ = currentDoc_.material.presetOverride;
        accurateCloth_ = (currentDoc_.simulation.quality == "accurate");
        status_.clear();
        outfitPlanError_.clear();
        outfit::recordConstruction(currentDoc_, plan);
        if (plan.pose.composite) {
            // Composite outfit pose (e.g. a_pose+trouser_fit): one baked clip per distinct pose, reused across rebuilds.
            auto it = compositePoseClips_.find(plan.pose.name);
            if (it == compositePoseClips_.end())
                it = compositePoseClips_.emplace(plan.pose.name, motion_.addClip(outfit::compositePoseClip(plan.pose, character_.rig.restJoints))).first;
            poseFitBody(HeldPose{it->second});
        } else poseFitBody(HeldPose{plan.fitPoseClip});
        const size_t n = plan.parts.size();
        docOutfitJob_.start(std::move(plan), fitCollider_, DocumentOutfitJob::Owner{docGeneration_, currentBuildKey(), currentDoc_.revision});
        startFittingWhenBuilt_ = startFitting;
        msg = "Building outfit rev " + std::to_string(currentDoc_.revision) + " (" + std::to_string(n) + " garment" + (n == 1 ? "" : "s") +
              ") in the background";
        status_ = msg;
        return true;
    }

    void pollDocumentOutfitJob() {
        using S = DocumentOutfitJob::State;
        const S st = docOutfitJob_.state();
        if (st != S::Ready && st != S::Failed && st != S::Cancelled) return;
        // Ownership (phase 14): a result is installed only into the document state it was built for (same document
        // generation and build key). A rename during the build keeps the key; a replacement or a construction edit
        // makes the result stale: it is discarded and the 3D garment stays marked out of date.
        const DocumentOutfitJob::Owner owner = docOutfitJob_.owner();
        const std::string key = currentBuildKey();
        const bool current = owner.generation == docGeneration_ && owner.buildKey == key;
        if (!current) {
            const std::string err = st == S::Ready ? std::string() : docOutfitJob_.acknowledge();
            if (st == S::Ready) { outfit::Result discard; docOutfitJob_.take(discard); }
            ++staleJobResults_;
            status_ = "Discarded a background outfit build for rev " + std::to_string(owner.revision) +
                      ": the document changed since it started" + (st == S::Cancelled ? " (stopped)" : "");
            refreshBuildState(key);
            return;
        }
        if (st == S::Ready) {
            outfit::Result r;
            if (!docOutfitJob_.take(r)) return;
            lastDocOutfitBuildMs_ = docOutfitJob_.buildMilliseconds();
            Candidate c;
            c.kind = GarmentKind::CustomPattern;
            c.garment = std::make_shared<const AvatarGarment>(std::move(r.garment));
            for (auto& part : r.parts) part.garment = AvatarGarment{};   // the combined garment holds the geometry
            r.garment = AvatarGarment{};
            c.outfit = std::move(r);
            const size_t garments = c.outfit.parts.size(), particles = c.garment->sewn.flatMesh.vertices.size();
            startCandidate(std::move(c), startFittingWhenBuilt_, owner);
            refreshBuildState(key);
            char buf[200];
            std::snprintf(buf, sizeof buf, "Outfit assembled in %.1f s (%zu garments, %zu particles); final fit",
                          lastDocOutfitBuildMs_ / 1000.0, garments, particles);
            status_ = buf;
        } else if (st == S::Failed || st == S::Cancelled) {
            const std::string err = docOutfitJob_.acknowledge();
            status_ = st == S::Cancelled ? "Outfit build cancelled" : "Outfit: " + err;
            refreshBuildState(key);   // the installed garment (if built from this state) is still current
        }
    }

    CharacterAsset character_;
    GarmentMesh bodyMesh_;
    MotionController motion_;
    DeformableBodyCollider collider_;
    uint64_t lastPoseRevision_ = 0;
    size_t zdecnClips_ = 0;
    bool accurateCloth_ = false;
    bool forceBodyUpdate_ = false;

    GarmentKind kind_ = GarmentKind::FittedTee;
    FabricPresetId fabric_ = FabricPresetId::CottonJersey;
    bool fabricOverride_ = false;
    int requestedFabric_ = -1;                    // selectGarmentNow's argument, for building the same garment again
    // The garment on the avatar (see the class comment): replaced as a whole by installCandidate().
    std::shared_ptr<const AvatarGarment> installedGarment_ = std::make_shared<const AvatarGarment>();
    GarmentKind installedKind_ = GarmentKind::FittedTee;
    FabricPresetId installedFabric_ = FabricPresetId::CottonJersey;
    std::string installedName_;
    uint64_t installedGeneration_ = 0;            // document it belongs to
    bool installed_ = false;
    uint64_t installs_ = 0, restartedWork_ = 0;
    double installMs_ = 0.0, installLatencyMs_ = 0.0;
    mutable GarmentDetails::Meshes detailMeshes_;
    OutfitDefinition outfit_;
    OutfitBuild outfitBuild_;
    std::vector<uint32_t> blouseIndices_, sareeIndices_, petticoatIndices_, accessoryIndices_;
    OutfitBuildJob outfitJob_;
    SchoolUniformConfig uniformConfig_;
    SchoolUniformRenderStyle uniformStyle_;
    std::vector<uint32_t> frockIndices_, tieIndices_;
    double uniformBuildMs_ = 0.0;
    bool collisionDiagnostics_ = false;
    uint64_t diagnosticFrame_ = 0;
    CollisionDiagnostic diagnostic_;
    std::vector<LayerPenetrationClassifier::Tri> diagnosticTris_;
    std::vector<uint32_t> diagnosticBoundary_;
    LayerPenetrationClassifier diagnosticClassifier_;
    SareeDesign accessoryDesign_ = [] { SareeDesign d = SareeDesign::preset(SareePatternFamily::Geometric); d.borderWidth = 0.06f; return d; }();
    bool asyncOutfit_ = true, startFittingWhenBuilt_ = true;
    double lastOutfitBuildMs_ = 0.0, setupMilliseconds_ = 0.0;
    Garment pattern_;
    std::unique_ptr<GarmentSimulation> garmentSim_ = std::make_unique<GarmentSimulation>(), retiredSim_;
    // The candidate and the body it is built and fitted on.
    MotionController fitMotion_;
    GarmentMesh fitBody_;
    DeformableBodyCollider fitCollider_;
    HeldPose fitPose_;
    BodyInputs fitInputs_;
    int heldClip_ = 0;                            // the avatar's clip when it was last put in a fitting pose
    Candidate candidate_;
    bool settleWhenStill_ = false;
    FitJob fitJob_;
    std::function<void(FitSettings&)> fitTestSettings_;
    FitContact fitContact_;
    std::function<uint64_t()> fitContactRevision_;
    GarmentMesh previewMesh_;
    uint64_t previewSeen_ = 0;
    GarmentMesh clothView_;
    GPUXPBDClothSolver gpuSolver_;
    inspect::Report inspection_;
    std::string buildError_;
    FitReport fitReport_;
    FitReport previousFitReport_;
    bool hasFitReport_ = false;
    bool hasPreviousFitReport_ = false;
    doc::GarmentDocument currentDoc_;
    // Every replacement of the open document goes through here. A panel edits the document while it draws it, and goes on
    // reading the garment, piece or fabric it was at: what is replaced lives until the next frame (advance).
    std::list<doc::GarmentDocument> retiredDocs_;
    void setDocument(doc::GarmentDocument next) {
        retiredDocs_.push_back(std::move(currentDoc_));
        currentDoc_ = std::move(next);
    }
    doc::GarmentDocument baselineDoc_;
    std::vector<doc::GarmentDocument> docUndoStack_;
    std::vector<PatternRenderGroup> patternGroups_;
    DocumentOutfitJob docOutfitJob_;
    outfit::Result outfitResult_;
    std::vector<outfit::InstanceMetrics> outfitMetrics_;
    std::vector<outfit::analysis::GarmentStretch> outfitStretch_;   // per-garment stretch distribution and hotspots (phase 13)
    std::string outfitPlanError_;                                  // last refused outfit plan (typed code: reason)
    std::map<std::string, int> compositePoseClips_;                // composite outfit pose name -> baked clip
    double lastDocOutfitBuildMs_ = 0.0;
    std::array<Vec3, kSmplJointCount> aPoseJoints_{};
    bool haveAPoseJoints_ = false;
    bool patternBuildStale_ = false;
    std::vector<clo3d::pat::Issue> lastCommandIssues_;
    nlohmann::json lastCreated_ = nlohmann::json::object();
    std::vector<doc::GarmentDocument> docRedoStack_;
    std::string docPath_;
    std::string knownFilePath_, knownFileBytes_;   // the document file as last read / written by this session
    bool docDirty_ = false;
    // ---- document lifecycle (phase 14; OUTFIT_DOCUMENT_ARCHITECTURE.md section I) ----
    uint64_t docGeneration_ = 0;                 // +1 on every replacement (New, Open, wrap, garment switch)
    uint64_t docEpoch_ = 0;                      // +1 on every edit, undo, redo, save and replacement
    doc::lifecycle::ReplacementGuard guard_;     // the pending "unsaved changes" confirmation, if any
    ReplaceStatus lastReplaceStatus_ = ReplaceStatus::None;
    std::string installedKey_;                   // build key of the document state the installed cloth was built from
    uint64_t staleJobResults_ = 0;               // background results discarded because their owner was out of date
    uint64_t historyReuses_ = 0, historyRebuilds_ = 0;   // undo / redo steps that kept / rebuilt the installed fit
    ClothFrameMetrics lastFrame_;
    ClothFrameMetrics lastMeasured_;
    uint64_t frameCounter_ = 0;
    std::string status_;

    bool initialized_ = false;
    bool gpuAvailable_ = false;
    bool isSimulating_ = false;
    bool useGPUBackend_ = false;
    float lastStepMs_ = 0.0f;
};

} // namespace clo3d::ui
