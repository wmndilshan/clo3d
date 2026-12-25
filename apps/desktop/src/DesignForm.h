#pragma once
// The choices a garment can be designed from (GarmentComposer.h), as form fields: the pattern workspace makes and updates a
// garment with them, the outfit workspace adds one to the outfit.
#include "cpp/fitting/GarmentComposer.h"
#include "cpp/ui_test/ImGuiTestHooks.h"
#include <imgui.h>
#include <algorithm>
#include <string>

namespace clo3d::ui {

class DesignForm {
public:
    void fields() {
        ImGui::PushItemWidth(150.0f);
        if (choice("Garment", "type", dType_)) legEase(nlohmann::json::object());
        const std::string type = compose::choices().at("type")[static_cast<size_t>(dType_)];
        if (type == "top" || type == "dress" || type == "jumpsuit") {
            choice("Neckline", "neckline", dNeck_);
            choice("Shoulders", "shoulders", dShoulders_);
            choice("Left sleeve", "sleeve_left", dSleeveL_);
            choice("Right sleeve", "sleeve_right", dSleeveR_);
            choice("Cuffs", "cuffs", dCuffs_);
            choice("Collar", "collar", dCollar_);
            choice("Bust darts", "bust_dart", dBust_);
            ImGui::SliderFloat("Chest ease", &dChest_, 0.0f, 0.4f, "%.2f");
        }
        ImGui::SliderFloat("Waist ease", &dWaist_, 0.0f, 0.6f, "%.2f");
        ImGui::SliderFloat("Hip ease", &dHip_, 0.0f, 0.4f, "%.2f");
        if (type == "skirt" || type == "dress") {
            ImGui::SliderFloat("Skirt length (m)", &dLength_, 0.25f, 1.1f, "%.2f");
            ImGui::SliderFloat("Extra hem width (m)", &dFlare_, 0.0f, 2.0f, "%.2f");
            choice("Waist darts", "darts", dDarts_);
            ImGui::SliderFloat("Gathers at the waist (x)", &dGather_, 1.0f, 1.5f, "%.2f");
        }
        if (type == "trousers" || type == "jumpsuit") {
            ImGui::SliderFloat("Inseam (m)", &dInseam_, 0.05f, 0.8f, "%.2f");
            if (choice("Leg shape", "leg_shape", dLegShape_)) legEase(nlohmann::json::object());
            ImGui::SliderFloat("Leg ease", &dLeg_, 0.08f, 0.6f, "%.2f");
            ImGui::SliderFloat("Seat rise (m)", &dSeat_, 0.0f, 0.08f, "%.2f");
        }
        if (type == "jumpsuit") ImGui::SliderFloat("Extra torso length (m)", &dTorso_, 0.0f, 0.12f, "%.2f");
        if (type == "skirt" || type == "trousers") { choice("Waist height", "waist_height", dHeight_); choice("Waist finish", "waist_finish", dFinish_); }
        choice("Opening", "closure", dClosure_);
        ImGui::Combo("Cloth", &dFabric_, fabrics(), kFabricCount);
        ImGui::ColorEdit3("Colour", dColor_, ImGuiColorEditFlags_NoInputs);
        ImGui::PopItemWidth();
    }
    nlohmann::json json() const {
        auto pick = [](const char* key, int i) { return compose::choices().at(key)[static_cast<size_t>(i)]; };
        nlohmann::json j = {{"type", pick("type", dType_)}, {"waist_ease", dWaist_}, {"fabric", fabrics()[dFabric_]}, {"color", {dColor_[0], dColor_[1], dColor_[2]}}};
        const std::string type = j["type"];
        if (type == "top" || type == "dress" || type == "jumpsuit") {
            j["neckline"] = pick("neckline", dNeck_); j["shoulders"] = pick("shoulders", dShoulders_); j["chest_ease"] = dChest_;
            j["cuffs"] = pick("cuffs", dCuffs_); j["collar"] = pick("collar", dCollar_); j["bust_dart"] = pick("bust_dart", dBust_);
            j["sleeve_left"] = pick("sleeve_left", dSleeveL_); j["sleeve_right"] = pick("sleeve_right", dSleeveR_);
        }
        j["hip_ease"] = dHip_;
        if (type == "skirt" || type == "dress") { j["length"] = dLength_; j["flare"] = dFlare_; j["darts"] = pick("darts", dDarts_); j["gather"] = dGather_; }
        if (type == "trousers" || type == "jumpsuit") { j["inseam"] = dInseam_; j["leg_ease"] = dLeg_; j["seat_rise"] = dSeat_; if (dInseam_ >= 0.70f) j["leg_shape"] = pick("leg_shape", dLegShape_); }
        if (type == "skirt" || type == "trousers") { j["waist_height"] = pick("waist_height", dHeight_); j["waist_finish"] = pick("waist_finish", dFinish_); }
        j["closure"] = pick("closure", dClosure_);
        if (type == "jumpsuit") j["torso_ease"] = dTorso_;
        return j;
    }
    void load(const nlohmann::json& j) {
        *this = DesignForm();   // what the design does not say is the default, not what was open before
        auto find = [&](const char* key, int& i) {
            if (!j.contains(key)) return;
            const auto& c = compose::choices().at(key);
            const auto it = std::find(c.begin(), c.end(), j[key].get<std::string>());
            if (it != c.end()) i = static_cast<int>(it - c.begin());
        };
        auto num = [&](const char* key, float& v) { if (j.contains(key)) v = j[key].get<float>(); };
        find("type", dType_); find("neckline", dNeck_); find("shoulders", dShoulders_); find("sleeve_left", dSleeveL_); find("sleeve_right", dSleeveR_);
        find("cuffs", dCuffs_); find("collar", dCollar_); find("darts", dDarts_); find("waist_height", dHeight_); find("waist_finish", dFinish_); find("closure", dClosure_); find("bust_dart", dBust_); find("leg_shape", dLegShape_);
        num("gather", dGather_); num("seat_rise", dSeat_);
        num("length", dLength_); num("inseam", dInseam_); num("flare", dFlare_); num("chest_ease", dChest_); num("waist_ease", dWaist_); num("hip_ease", dHip_); num("leg_ease", dLeg_); num("torso_ease", dTorso_);
        legEase(j);
        if (j.contains("fabric")) for (int i = 0; i < kFabricCount; ++i) if (j["fabric"] == fabrics()[i]) dFabric_ = i;
        if (j.contains("color")) for (int i = 0; i < 3; ++i) dColor_[i] = j["color"][static_cast<size_t>(i)].get<float>();
    }

private:
    int dType_ = 1, dNeck_ = 1, dShoulders_ = 0, dSleeveL_ = 0, dSleeveR_ = 0;
    int dCuffs_ = 0, dCollar_ = 0, dDarts_ = 0, dHeight_ = 0, dFinish_ = 0, dClosure_ = 0, dBust_ = 0, dLegShape_ = 0;
    float dGather_ = 1.0f, dSeat_ = 0.04f;
    float dLength_ = 0.55f, dInseam_ = 0.10f, dFlare_ = 0.30f, dChest_ = 0.08f, dWaist_ = 0.08f, dHip_ = 0.08f, dLeg_ = 0.16f, dTorso_ = 0.04f;
    float dColor_[3] = {0.20f, 0.32f, 0.55f};
    int dFabric_ = 2;
    // The ease a pair of legs gets when `j` gives none: the composer's own rule (compose::parse).
    void legEase(const nlohmann::json& j) {
        const std::string type = compose::choices().at("type")[static_cast<size_t>(dType_)];
        if (type != "trousers" && type != "jumpsuit") { if (!j.contains("hip_ease")) dHip_ = 0.08f; return; }
        nlohmann::json ask = {{"type", type}, {"inseam", dInseam_}};
        if (dInseam_ >= 0.70f) ask["leg_shape"] = compose::choices().at("leg_shape")[static_cast<size_t>(dLegShape_)];
        for (const char* k : {"leg_ease", "hip_ease", "torso_ease"}) if (j.contains(k)) ask[k] = j[k];
        compose::Design d;
        std::string error;
        if (compose::parse(ask, d, error)) { dLeg_ = d.legEase; dHip_ = d.hipEase; dTorso_ = d.torsoEase; }
    }
    static bool choice(const char* label, const char* key, int& index) {
        const auto& c = compose::choices().at(key);
        bool changed = false;
        const ImVec2 p = ImGui::GetCursorScreenPos();   // for UI automation: BeginCombo reports no label to the test hooks
        uitest::noteItem(label, p, ImVec2(p.x + ImGui::CalcItemWidth(), p.y + ImGui::GetFrameHeight()));
        if (ImGui::BeginCombo(label, c[static_cast<size_t>(index)].c_str())) {
            for (int i = 0; i < static_cast<int>(c.size()); ++i) if (ImGui::Selectable(c[static_cast<size_t>(i)].c_str(), i == index)) { index = i; changed = true; }
            ImGui::EndCombo();
        }
        return changed;
    }
    static const char* const* fabrics() {
        static const char* ids[] = {"cotton_jersey", "denim", "woven_blouse", "silk_like", "cotton_saree", "synthetic_saree",
                                    "cotton_petticoat", "zari_border", "school_cotton", "tie_woven"};
        return ids;
    }
    static constexpr int kFabricCount = 10;
};

}   // namespace clo3d::ui
