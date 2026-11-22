#pragma once
// Accessories state of the desktop application (ACCESSORIES_ARCHITECTURE.md).
// Independent of SimulationSession and FootwearSession: accessories do not alter garment patterns,
// footwear builds, or avatar joint clips. Rigid and skinned parts follow the avatar's pose,
// while the necklace chain is stepped dynamically with its own contacts.
#include "cpp/accessories/AccessoryFactory.h"
#include "cpp/accessories/AccessorySerializer.h"
#include "cpp/avatar/CharacterRig.h"
#include "cpp/avatar/MotionController.h"
#include "cpp/avatar/SmplAsset.h"
#include "cpp/rendering/AccessoriesRenderer.h"
#include <chrono>
#include <string>
#include <vector>

namespace clo3d::ui {

class AccessoriesSession {
public:
    struct Display {
        bool wireframe = false;
        bool showCollision = false;
        bool showTrackers = false;
        bool showTransparent = false;
    };

    bool initialize(const CharacterAsset& body) {
        body_ = &body;
        return true;
    }

    const CharacterAsset* character() const { return body_; }

    // ---- Selection & Outfit Management ----------------------------------------------------------------------
    const std::vector<AccessoryDefinition>& definitions() const { return definitions_; }
    const std::vector<WornAccessory>& worn() const { return worn_; }
    AccessoryDefinition& workingDefinition() { return workingDef_; }
    const AccessoryDefinition& workingDefinition() const { return workingDef_; }

    int selectedIndex() const { return selectedIndex_; }
    void setSelectedIndex(int idx) {
        if (idx >= 0 && idx < static_cast<int>(definitions_.size())) {
            selectedIndex_ = idx;
            workingDef_ = definitions_[idx];
        } else {
            selectedIndex_ = -1;
        }
    }

    void selectWorkingKind(AccessoryKind kind, AccessorySide side = AccessorySide::Left) {
        workingDef_ = AccessoryDefinition::make(kind, side);
    }

    void apply(const std::vector<AccessoryDefinition>& defs) {
        definitions_ = defs;
        if (!body_) return;
        if (definitions_.empty()) {
            worn_.clear();
            status_ = "No accessories";
            return;
        }

        const auto t0 = std::chrono::steady_clock::now();
        worn_ = AccessoryFactory::buildOutfit(definitions_, body_->renderMesh, body_->rig);
        const float ms = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t0).count();

        size_t okCount = 0;
        std::string firstError;
        for (const auto& w : worn_) {
            if (w.ok()) ++okCount;
            else if (firstError.empty()) firstError = w.assembly.error;
        }

        char buf[256];
        if (okCount == worn_.size()) {
            std::snprintf(buf, sizeof(buf), "%zu accessories ready (built in %.1f ms)", okCount, ms);
        } else {
            std::snprintf(buf, sizeof(buf), "%zu/%zu accessories ready; error: %s", okCount, worn_.size(), firstError.c_str());
        }
        status_ = buf;
    }

    void addWorkingItem() {
        std::string err = workingDef_.validate();
        if (!err.empty()) {
            status_ = "Validation failed: " + err;
            return;
        }
        definitions_.push_back(workingDef_);
        apply(definitions_);
        selectedIndex_ = static_cast<int>(definitions_.size()) - 1;
    }

    void updateSelectedItem() {
        if (selectedIndex_ < 0 || selectedIndex_ >= static_cast<int>(definitions_.size())) return;
        std::string err = workingDef_.validate();
        if (!err.empty()) {
            status_ = "Validation failed: " + err;
            return;
        }
        definitions_[selectedIndex_] = workingDef_;
        apply(definitions_);
    }

    void removeSelectedItem() {
        if (selectedIndex_ < 0 || selectedIndex_ >= static_cast<int>(definitions_.size())) return;
        definitions_.erase(definitions_.begin() + selectedIndex_);
        selectedIndex_ = -1;
        apply(definitions_);
    }

    void clear() {
        definitions_.clear();
        worn_.clear();
        selectedIndex_ = -1;
        status_ = "No accessories";
    }

    // Propagate material / color changes to active worn items without rebuilding geometry
    void syncAppearance() {
        if (selectedIndex_ >= 0 && selectedIndex_ < static_cast<int>(definitions_.size()) &&
            selectedIndex_ < static_cast<int>(worn_.size())) {
            definitions_[selectedIndex_].primary = workingDef_.primary;
            definitions_[selectedIndex_].secondary = workingDef_.secondary;
            definitions_[selectedIndex_].tertiary = workingDef_.tertiary;
            definitions_[selectedIndex_].visible = workingDef_.visible;
            worn_[selectedIndex_].definition.primary = workingDef_.primary;
            worn_[selectedIndex_].definition.secondary = workingDef_.secondary;
            worn_[selectedIndex_].definition.tertiary = workingDef_.tertiary;
            worn_[selectedIndex_].definition.visible = workingDef_.visible;
            // Update part material slots
            auto& parts = worn_[selectedIndex_].assembly.parts;
            for (auto& p : parts) {
                if (p.name == "tertiary" || p.name == "dial" || p.name == "hands") {
                    p.material = workingDef_.tertiary;
                } else if (p.name == "secondary" || p.name == "lens" || p.name == "lenses" || p.name == "nose_pads" ||
                           p.name == "strap" || p.name == "buckle" || p.name == "keeper" ||
                           p.name == "stone" || p.name == "brim" || p.name == "visor" || p.name == "button" || p.name == "pendant") {
                    p.material = workingDef_.secondary;
                } else {
                    p.material = workingDef_.primary;
                }
                // Maintain renderability guard: transparent parts must not be rendered opaque
                if (p.name == "lenses" || p.name == "lens" || p.name == "stone") {
                    p.renderable = !AccessoryMaterials::get(p.material.material).transparent;
                }
            }
        }
    }

    // ---- Per-Frame Animation & Simulation -------------------------------------------------------------------
    void advance(float dt, MotionController& motion, const GarmentMesh& body) {
        if (worn_.empty()) return;
        const auto t0 = std::chrono::steady_clock::now();
        const PoseEvaluation& eval = motion.evaluation();
        for (WornAccessory& w : worn_) {
            w.update(eval, body.vertices, dt);
        }
        poseMs_ = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t0).count();
    }

    AccessoryDrawState drawState() const {
        AccessoryDrawState s;
        s.worn = &worn_;
        s.wireframe = display_.wireframe;
        s.showCollision = display_.showCollision;
        s.showTrackers = display_.showTrackers;
        s.showTransparent = display_.showTransparent;
        return s;
    }

    Display& display() { return display_; }
    const Display& display() const { return display_; }
    const std::string& status() const { return status_; }
    float poseMs() const { return poseMs_; }

    // ---- Persistence ----------------------------------------------------------------------------------------
    bool saveDefinitions(const std::string& path, std::string& msg) const {
        if (!AccessorySerializer::save(definitions_, path, msg)) return false;
        msg = "Saved " + std::to_string(definitions_.size()) + " accessories to " + path;
        return true;
    }

    bool loadDefinitions(const std::string& path, std::string& msg) {
        AccessoryLoadResult r = AccessorySerializer::load(path);
        if (!r.ok) { msg = r.error; return false; }
        apply(r.items);
        msg = "Loaded " + std::to_string(r.items.size()) + " accessories from " + path;
        return true;
    }

    bool embedInOutfit(const std::string& outfitPath, std::string& msg) const {
        if (!AccessorySerializer::embedInOutfit(definitions_, outfitPath, msg)) return false;
        msg = "Accessories added to " + outfitPath;
        return true;
    }

    bool applyFromOutfit(const std::string& outfitPath, std::string& msg) {
        AccessoryLoadResult r = AccessorySerializer::loadFromOutfit(outfitPath);
        if (!r.ok) { msg = r.error; return false; }
        if (!r.items.empty()) {
            apply(r.items);
            msg = "Accessories from " + outfitPath + ": " + std::to_string(r.items.size()) + " items";
        }
        return true;
    }

private:
    const CharacterAsset* body_ = nullptr;
    std::vector<AccessoryDefinition> definitions_;
    std::vector<WornAccessory> worn_;
    AccessoryDefinition workingDef_ = AccessoryDefinition::make(AccessoryKind::Spectacles);
    int selectedIndex_ = -1;
    Display display_;
    std::string status_ = "No accessories";
    float poseMs_ = 0.0f;
};

} // namespace clo3d::ui
