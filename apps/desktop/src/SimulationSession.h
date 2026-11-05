#pragma once

#include <chrono>
#include <memory>
#include <string>

#include "cpp/avatar/BvhImporter.h"
#include "cpp/avatar/SmplAsset.h"
#include "cpp/avatar/SmplMotionClip.h"
#include "cpp/avatar/MotionController.h"
#include "cpp/fitting/AvatarGarments.h"
#include "cpp/fitting/BlouseGarments.h"
#include "cpp/fitting/FabricPresets.h"
#include "cpp/fitting/TrouserGarments.h"
#include "cpp/fitting/SareeOutfit.h"
#include "cpp/fitting/OutfitBuildJob.h"
#include "cpp/fitting/BodyColliderSetup.h"
#include "cpp/garment/DefaultTShirtMesh.h"
#include "cpp/physics/GPUXPBDClothSolver.h"
#include "cpp/scene/DeformableBodyCollider.h"

namespace clo3d::ui {

// Owns simulation-domain state for the desktop application: the character (render mesh, rig, motion), the body
// collision proxy, the active garment and its cloth simulation. UI code inspects state through accessors; frame
// advancement, fitting and asset initialisation stay outside AppShell.
class SimulationSession {
public:
    bool initialize(std::string& error) {
        // The avatar is the SMPL neutral body exported by ZD_ECN (authored LBS weights + joint regressor).
        character_ = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
        if (!character_.ok) {
            error = "Avatar import failed: " + character_.error;
            return false;
        }
        bodyMesh_ = character_.renderMesh;
        motion_.initialize(character_.renderMesh, character_.rig);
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
        pollOutfitJob();
        if (outfitJob_.busy()) { updateBody(); return; }   // the fitting pose is held while the outfit is prepared
        if (!garmentSim_.fitActive()) motion_.advance(frameDt);
        updateBody();
        if (garmentSim_.fitActive()) {
            advanceFitting();
            return;
        }
        if (!isSimulating_) return;
        const auto start = std::chrono::steady_clock::now();
        if (kind_ == GarmentKind::LegacyShell && useGPUBackend_ && gpuAvailable_) {
            gpuSolver_.step(frameDt);
            gpuSolver_.computeNormalsGPU();
        } else {
            const bool measure = (++frameCounter_ % 15) == 0;
            const ClothFrameMetrics m = garmentSim_.step(frameDt, measure);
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
                return MotionController::kAPoseClip;
            case GarmentKind::Jeans: case GarmentKind::DenimShorts: return MotionController::kTrouserFitClip;
            default: return -1;
        }
    }
    // Fabric preset each garment is built with (estimated presets, FabricPresets.h).
    static FabricPresetId defaultFabricFor(GarmentKind kind) {
        switch (kind) {
            case GarmentKind::Jeans: case GarmentKind::DenimShorts: return FabricPresetId::Denim;
            case GarmentKind::Blouse: return FabricPresetId::WovenBlouse;
            case GarmentKind::SareeBlouse: case GarmentKind::SareeOutfit: return FabricPresetId::SilkLike;
            default: return FabricPresetId::CottonJersey;
        }
    }

    // Builds the garment for the avatar and starts fitting it in its fitting pose. Legacy shell garments have no
    // seams and are only pinned. `fabric`: preset override (default: the garment's own preset); a preset changes
    // the cloth's simulation parameters, so the garment is rebuilt and re-fitted.
    void selectGarment(GarmentKind kind, bool startFitting = true, int fabric = -1) {
        if (outfitJob_.busy() || outfitJob_.state() != OutfitBuildJob::State::Idle) { outfitJob_.cancel(); outfitJob_.acknowledge(); }
        kind_ = kind;
        if (kind == GarmentKind::SareeOutfit || kind == GarmentKind::SareeBlouse)
            fabric_ = fabric >= 0 ? static_cast<FabricPresetId>(fabric) : outfit_.fabric;
        else fabric_ = fabric >= 0 ? static_cast<FabricPresetId>(fabric) : defaultFabricFor(kind);
        if (kind != GarmentKind::SareeOutfit) outfitBuild_ = OutfitBuild{};
        isSimulating_ = false;
        const int pose = fitPoseClipFor(kind);
        if (pose >= 0) motion_.holdClipPose(pose);
        else motion_.resetToRestPose();
        updateBody();
        collider_.snapToCurrent();
        fitReport_ = FitReport{};
        hasFitReport_ = false;
        status_.clear();
        if (kind == GarmentKind::LegacyShell) {
            const GarmentMesh shell = DefaultTShirtMesh::create();
            garmentSim_.setupPinned(shell, collider_, ClothSimSettings{}, 1.60f);
            garmentSim_.setSubsteps(accurateCloth_ ? 8 : 4);
            gpuAvailable_ = gpuSolver_.init(shell, CLO3D_SHADER_DIR "/cloth");
            pattern_ = Garment{};
            avatarGarment_ = AvatarGarment{};
            status_ = "Legacy shell: pinned above y = 1.60 m, bound to the body surface";
            return;
        }
        const BodyLandmarks& L = character_.landmarks;
        const auto& joints = motion_.evaluation().jointPositions;
        switch (kind) {
            case GarmentKind::SetInSleeveTee: avatarGarment_ = AvatarGarments::setInSleeveTee(L, joints); break;
            case GarmentKind::Skirt: avatarGarment_ = AvatarGarments::skirt(L); break;
            case GarmentKind::RevisedSkirt: avatarGarment_ = AvatarGarments::circleSkirt(L, 0.5f); break;
            case GarmentKind::Jeans: avatarGarment_ = TrouserGarments::jeans(L); break;
            case GarmentKind::DenimShorts: avatarGarment_ = TrouserGarments::shorts(L); break;
            case GarmentKind::Blouse: avatarGarment_ = BlouseGarments::blouse(L, joints); break;
            case GarmentKind::SareeBlouse:
                avatarGarment_ = SareeBlouseGarments::build(L, joints, outfit_.blouse);
                FabricPresets::apply(FabricPresets::get(fabric_), avatarGarment_.sim);
                break;
            case GarmentKind::SareeOutfit: {
                outfit_.fabric = fabric_;
                SareeOutfit::syncDesign(outfit_);
                if (asyncOutfit_) {
                    // Background build (OutfitBuildJob): the blouse / petticoat fits and the drape run on a worker with
                    // its own copy of the posed collider; the saree blouse is shown, unfitted, until it is installed.
                    outfitJob_.start(L, joints, collider_, outfit_);
                    outfitBuildStartedFit_ = startFitting;
                    avatarGarment_ = SareeBlouseGarments::build(L, joints, outfit_.blouse);
                    blouseIndices_.clear(); sareeIndices_.clear(); petticoatIndices_.clear(); accessoryIndices_.clear();
                    pattern_ = avatarGarment_.pattern;
                    garmentSim_.setupSewn(avatarGarment_.sewn, collider_, avatarGarment_.sim);
                    status_ = "Preparing the outfit in the background";
                    return;
                }
                outfitBuild_ = SareeOutfit::build(L, joints, collider_, outfit_);
                if (!outfitBuild_.ok()) {
                    status_ = "Saree outfit: " + outfitBuild_.error;
                    outfitBuild_ = OutfitBuild{};
                    avatarGarment_ = SareeBlouseGarments::build(L, joints, outfit_.blouse);
                    break;
                }
                avatarGarment_ = outfitBuild_.garment;
                outfit_.design.tuckedTopUntil = outfitBuild_.drape.tuckedTopUntil;
                break;
            }
            default: avatarGarment_ = AvatarGarments::fittedTee(L); break;
        }
        // Only an explicit override changes the garment's validated simulation settings.
        if (fabric >= 0 && kind != GarmentKind::SareeOutfit && kind != GarmentKind::SareeBlouse)
            FabricPresets::apply(FabricPresets::get(fabric_), avatarGarment_.sim);
        installGarment(kind, startFitting);
    }

    // Main thread: index ranges per outfit layer (drawn with their own materials), simulation setup, fitting.
    void installGarment(GarmentKind kind, bool startFitting) {
        blouseIndices_.clear(); sareeIndices_.clear(); petticoatIndices_.clear(); accessoryIndices_.clear();
        if (kind == GarmentKind::SareeOutfit && (outfitBuild_.sareeVertices > 0 || outfitBuild_.accessoryVertices > 0)) {
            const auto& I = avatarGarment_.sewn.flatMesh.indices;
            for (size_t t = 0; t + 2 < I.size(); t += 3) {
                const uint8_t layer = outfitBuild_.layerOf(I[t]);
                auto& dst = layer == 0 ? blouseIndices_ : layer == 1 ? petticoatIndices_ : layer == 2 ? sareeIndices_ : accessoryIndices_;
                dst.insert(dst.end(), {I[t], I[t + 1], I[t + 2]});
            }
        }
        if (kind == GarmentKind::SareeOutfit) syncAccessoryDesign();
        pattern_ = avatarGarment_.pattern;
        const auto t0 = std::chrono::steady_clock::now();
        garmentSim_.setupSewn(avatarGarment_.sewn, collider_, avatarGarment_.sim);
        setupMilliseconds_ = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        if (startFitting) startFit();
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
            OutfitBuild b;
            if (!outfitJob_.take(b)) return;
            lastOutfitBuildMs_ = outfitJob_.buildMilliseconds();
            outfitBuild_ = std::move(b);
            avatarGarment_ = outfitBuild_.garment;
            outfit_.design.tuckedTopUntil = outfitBuild_.drape.tuckedTopUntil;
            syncAccessoryDesign();
            installGarment(GarmentKind::SareeOutfit, outfitBuildStartedFit_);
            char buf[160];
            std::snprintf(buf, sizeof buf, "Outfit prepared in %.1f s (background), simulation set up in %.0f ms; settling",
                          lastOutfitBuildMs_ / 1000.0, setupMilliseconds_);
            status_ = buf;
        } else if (st == S::Failed || st == S::Cancelled) {
            const std::string err = outfitJob_.acknowledge();
            status_ = st == S::Cancelled ? "Outfit build cancelled" : "Saree outfit: " + err;
            outfitBuild_ = OutfitBuild{};
        }
    }

    void startFit() {
        if (kind_ == GarmentKind::LegacyShell) return;
        isSimulating_ = false;
        garmentSim_.beginFit(avatarGarment_.fit);
        status_ = "Fitting: sewing seams around the avatar";
    }

    void resetGarment() { selectGarment(kind_, true, fabricOverride_ ? static_cast<int>(fabric_) : -1); }
    void setFabricPreset(FabricPresetId id) {
        if (kind_ == GarmentKind::SareeOutfit || kind_ == GarmentKind::SareeBlouse) {
            outfit_.fabric = id;
            rebuildOutfit(kind_ == GarmentKind::SareeOutfit);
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
    bool hasSaree() const { return kind_ == GarmentKind::SareeOutfit && outfitBuild_.sareeVertices > 0; }
    bool hasPetticoat() const { return kind_ == GarmentKind::SareeOutfit && outfitBuild_.petticoatVertices > 0; }
    const std::vector<uint32_t>& blouseIndices() const { return blouseIndices_; }
    const std::vector<uint32_t>& sareeIndices() const { return sareeIndices_; }
    const std::vector<uint32_t>& petticoatIndices() const { return petticoatIndices_; }
    const std::vector<uint32_t>& accessoryIndices() const { return accessoryIndices_; }
    bool hasAccessory() const { return kind_ == GarmentKind::SareeOutfit && outfitBuild_.accessoryVertices > 0; }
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
    bool loadOutfit(const std::string& path, std::string& msg) {
        OutfitDefinition d;
        if (!SareeOutfit::load(path, d, msg)) return false;
        outfit_ = d;
        msg = "Loaded " + path;
        rebuildOutfit(outfit_.includeSaree);
        return true;
    }
    const FabricPreset& fabric() const { return FabricPresets::get(fabric_); }
    const ClothSimSettings& clothSettings() const { return avatarGarment_.sim; }
    // Render-only details of the current garment (not simulated) and their meshes on the current cloth state.
    const GarmentDetails& details() const { return avatarGarment_.details; }
    const GarmentDetails::Meshes& detailMeshes() const {
        const GarmentMesh& cloth = garmentSim_.renderMesh();
        avatarGarment_.details.build(cloth.vertices, cloth.normals, detailMeshes_);
        return detailMeshes_;
    }

    bool fitting() const { return garmentSim_.fitActive(); }
    float fitProgress() const { return garmentSim_.fitProgress(); }
    bool hasFitReport() const { return hasFitReport_; }
    const FitReport& fitReport() const { return fitReport_; }
    const std::string& status() const { return status_; }
    GarmentKind garmentKind() const { return kind_; }
    const Garment& pattern() const { return pattern_; }
    const SewnGarment& sewnGarment() const { return garmentSim_.garment(); }
    const GarmentSimulation& garmentSimulation() const { return garmentSim_; }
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
    bool gpuAvailable() const { return gpuAvailable_ && kind_ == GarmentKind::LegacyShell; }
    float lastStepMs() const { return lastStepMs_; }

    bool& isSimulating() { return isSimulating_; }
    bool& useGPUBackend() { return useGPUBackend_; }
    const bool& isSimulating() const { return isSimulating_; }
    const bool& useGPUBackend() const { return useGPUBackend_; }
    bool gpuPathActive() const { return kind_ == GarmentKind::LegacyShell && useGPUBackend_ && gpuAvailable_; }

    // Current garment surface (CPU path).
    GarmentMesh& clothMesh() { return clothView_ = garmentSim_.renderMesh(), clothView_; }
    const GarmentMesh& clothRenderMesh() const { return garmentSim_.renderMesh(); }
    const GarmentMesh& bodyMesh() const { return bodyMesh_; }
    XPBDClothSolver& cpuSolver() { return garmentSim_.solver(); }
    const XPBDClothSolver& cpuSolver() const { return garmentSim_.solver(); }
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
    // Fitting always runs at 4 substeps (the validated fitting setup); the choice applies once fitting ends.
    void setAccurateCloth(bool accurate) { accurateCloth_ = accurate; if (!garmentSim_.fitActive()) garmentSim_.setSubsteps(accurate ? 8 : 4); }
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

    void advanceFitting() {
        const auto start = std::chrono::steady_clock::now();
        bool more = true;
        // Time-boxed so the UI stays responsive while the seams visibly close.
        while (more && std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - start).count() < 30.0f)
            more = garmentSim_.advanceFit(1);
        lastStepMs_ = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - start).count();
        if (!more) {
            fitReport_ = garmentSim_.finishFit();
            garmentSim_.setSubsteps(accurateCloth_ ? 8 : 4);
            hasFitReport_ = true;
            char buffer[256];
            std::snprintf(buffer, sizeof(buffer), "Fitted in %d steps (%.1f s): max seam gap %.1f mm, %zu/%zu particles inside body",
                          fitReport_.steps, fitReport_.milliseconds / 1000.0, fitReport_.maxSeamGap * 1000.0f,
                          fitReport_.penetration.penetrating, fitReport_.penetration.particles);
            status_ = buffer;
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
    AvatarGarment avatarGarment_;
    mutable GarmentDetails::Meshes detailMeshes_;
    OutfitDefinition outfit_;
    OutfitBuild outfitBuild_;
    std::vector<uint32_t> blouseIndices_, sareeIndices_, petticoatIndices_, accessoryIndices_;
    OutfitBuildJob outfitJob_;
    SareeDesign accessoryDesign_ = [] { SareeDesign d = SareeDesign::preset(SareePatternFamily::Geometric); d.borderWidth = 0.06f; return d; }();
    bool asyncOutfit_ = true, outfitBuildStartedFit_ = true;
    double lastOutfitBuildMs_ = 0.0, setupMilliseconds_ = 0.0;
    Garment pattern_;
    GarmentSimulation garmentSim_;
    GarmentMesh clothView_;
    GPUXPBDClothSolver gpuSolver_;
    FitReport fitReport_;
    bool hasFitReport_ = false;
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
