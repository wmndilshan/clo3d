#pragma once
// The measured side of a fabric (phase 19, docs/engineering/FABRIC_MEASUREMENTS.md): load a laboratory record, see for every
// number the simulation uses whether it was measured, derived or estimated, and pull simulated strips beside the readings.
// Shared by the Fabrics tab and the pattern workspace; every change is the design command set_fabric_measurement.
#include "fitting/GarmentDocument.h"
#include "fitting/MeasuredFabric.h"
#include <imgui.h>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

namespace clo3d::ui {

// "estimated", or where the numbers come from: "measured, record unverified (TRI_KES_...)".
inline std::string fabricOrigin(const doc::FabricPhysical& p) {
    if (!p.measurement.is_object()) return "estimated";
    const std::string id = p.measurement.value("specimen_id", std::string("record"));
    return (p.provenanceStatus == doc::MaterialProvenanceStatus::Synthetic ? "synthetic test record (" : "measured, record unverified (") + id + ")";
}

class MeasuredFabricSection {
public:
    // run: executes a design command. The record is read here, so a wrong path or a broken file is told before anything changes.
    void render(const doc::FabricEntry& f, const std::function<void(const nlohmann::json&)>& execute) {
        nlohmann::json command;   // run last: it may replace the fabric this function is drawing
        auto run = [&](const nlohmann::json& c) { command = c; };
        ImGui::PushID("measured_fabric");
        if (key_ != f.id + f.physical.presetId + f.physical.measurement.dump()) refresh(f);
        ImGui::TextWrapped("Origin: %s", fabricOrigin(f.physical).c_str());
        if (!f.physical.measurement.is_object()) {
            ImGui::PushTextWrapPos(0.0f);
            ImGui::TextDisabled("Every value is a preset estimate. A laboratory record replaces the values it has.");
            ImGui::PopTextWrapPos();
        } else if (ImGui::BeginTable("##values", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
            for (const auto& p : fabric_.properties) {
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                std::string name = p.name;
                for (char& c : name) if (c == '_') c = ' ';
                ImGui::TextUnformatted(name.c_str());
                ImGui::TableNextColumn();
                ImGui::Text("%.4g %s", static_cast<double>(p.value), p.unit.c_str());
                ImGui::TableNextColumn();
                ImGui::TextColored(p.source == "estimated" ? ImVec4(0.90f, 0.62f, 0.25f, 1.0f) : ImVec4(0.40f, 0.75f, 0.50f, 1.0f), "%s", p.source.c_str());
                if (ImGui::IsItemHovered() && !p.note.empty()) ImGui::SetTooltip("%s", p.note.c_str());
            }
            ImGui::EndTable();
            for (const auto& w : fabric_.warnings) ImGui::TextWrapped("- %s", w.c_str());
        }
        if (ImGui::BeginCombo("##records", "Load a record of the library")) {
            for (const auto& r : measured::library()) if (ImGui::Selectable((r.name + "##" + r.id).c_str())) load(f, r.path, run);
            ImGui::EndCombo();
        }
        ImGui::SetNextItemWidth(-90.0f);
        ImGui::InputText("Record file", path_, sizeof path_);
        if (ImGui::Button("Load record file") && path_[0]) load(f, path_, run);
        if (f.physical.measurement.is_object()) {
            if (ImGui::Button("Compare with the readings")) {
                const auto c = measured::check(record_, fabric_);
                char b[200];
                std::snprintf(b, sizeof b, "Simulated strips against %d readings: at most %.0f %% apart. This tests the numbers, not a garment.",
                              c["compared"].get<int>(), 100.0 * c["worst_relative_error"].get<double>());
                message_ = b;
            }
            ImGui::SameLine();
            if (ImGui::Button("Back to the preset")) run({{"op", "set_fabric_measurement"}, {"fabric", f.id}, {"record", nullptr}});
        }
        if (!message_.empty()) ImGui::TextWrapped("%s", message_.c_str());
        ImGui::PopID();
        if (!command.is_null()) execute(command);
    }

private:
    std::string key_, message_;
    char path_[512] = {};
    FabricSpecimenRecord record_;
    measured::Fabric fabric_;

    void refresh(const doc::FabricEntry& f) {
        key_ = f.id + f.physical.presetId + f.physical.measurement.dump();
        message_.clear();
        if (!f.physical.measurement.is_object()) return;
        ValidationResult issues;
        FabricPresetId pid{};
        doc::parseFabricPresetId(f.physical.presetId, pid);
        record_ = {};
        if (FabricMeasurementParser::parseJSON(f.physical.measurement.dump(), record_, issues)) fabric_ = measured::resolve(record_, FabricPresets::get(pid));
    }
    void load(const doc::FabricEntry& f, const std::string& path, const std::function<void(const nlohmann::json&)>& run) {
        std::string error;
        const nlohmann::json record = measured::readRecord(path, error);
        message_ = error;
        if (error.empty()) run({{"op", "set_fabric_measurement"}, {"fabric", f.id}, {"record", record}});
    }
};

}   // namespace clo3d::ui
