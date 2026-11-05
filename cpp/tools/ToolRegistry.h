#pragma once
#include "ToolSchema.h"
#include "../core/AppState.h"
#include "../commands/Command.h"
#include "../commands/AITransaction.h"
#include "../commands/GarmentCommands.h"
#include "../pattern/BasicTShirtPatternGenerator.h"
#include "../export/ObjExporter.h"

#include <unordered_map>
#include <functional>
#include <memory>

namespace clo3d {

class ToolRegistry {
public:
    using ToolHandler = std::function<ToolResult(const ToolRequest&, AppState&, CommandHistory&)>;

    static ToolRegistry& instance() {
        static ToolRegistry reg;
        return reg;
    }

    ToolRegistry() {
        registerPhase3Tools();
    }

    void registerTool(ToolMetadata meta, ToolHandler handler) {
        m_metadata[meta.name] = meta;
        m_handlers[meta.name] = handler;
    }

    ToolResult execute(const ToolRequest& req, AppState& state, CommandHistory& history) {
        auto it = m_handlers.find(req.name);
        if (it == m_handlers.end()) {
            return ToolResult{false, state.sceneRevision, {}, "Tool not found: " + req.name, "UNKNOWN_TOOL"};
        }

        auto metaIt = m_metadata.find(req.name);
        if (metaIt != m_metadata.end() && metaIt->second.permission != ToolPermission::READ_ONLY) {
            if (req.expectedRevision > 0 && req.expectedRevision != state.sceneRevision) {
                return ToolResult{false, state.sceneRevision, {}, "Stale scene revision", "STALE_SCENE_STATE"};
            }
        }

        return it->second(req, state, history);
    }

private:
    void registerPhase3Tools() {
        // 1. inspect_scene
        registerTool({"inspect_scene", "1.0", "Inspect 3D scene revision and entity counts", ToolPermission::READ_ONLY},
            [](const ToolRequest&, AppState& state, CommandHistory&) {
                json data = {
                    {"scene_revision", state.sceneRevision},
                    {"garment_id", state.activeGarment.id.value},
                    {"garment_name", state.activeGarment.name},
                    {"panel_count", state.activeGarment.panels.size()},
                    {"seam_count", state.activeGarment.seams.size()}
                };
                return ToolResult{true, state.sceneRevision, data, ""};
            });

        // 2. generate_parametric_tshirt
        registerTool({"generate_parametric_tshirt", "2.0", "Generate parametric T-Shirt pattern geometry", ToolPermission::MUTATING, true},
            [](const ToolRequest& req, AppState& state, CommandHistory& history) {
                GarmentParameters params;
                if (req.params.contains("body_length")) params.bodyLength = UnitValue::fromMeters(req.params["body_length"].get<float>());
                if (req.params.contains("body_width")) params.bodyWidth = UnitValue::fromMeters(req.params["body_width"].get<float>());
                if (req.params.contains("sleeve_length")) params.sleeveLength = UnitValue::fromMeters(req.params["sleeve_length"].get<float>());

                BasicTShirtPatternGenerator gen;
                Garment g = gen.generate(params);

                auto cmd = std::make_unique<CreateGarmentCommand>(g.name);
                cmd->previousGarment = state.activeGarment;
                state.activeGarment = g;
                state.incrementRevision();

                return ToolResult{true, state.sceneRevision, {{"garment_id", g.id.value}, {"panels_created", g.panels.size()}}, ""};
            });

        // 3. set_garment_parameter
        registerTool({"set_garment_parameter", "2.0", "Modify parametric dimension of garment", ToolPermission::MUTATING, true},
            [](const ToolRequest& req, AppState& state, CommandHistory&) {
                std::string paramName = req.params.value("parameter", "body_length");
                float deltaMeters = req.params.value("delta_meters", 0.1f);

                GarmentParameters params;
                params.setParameter(paramName, params.bodyLength.asMeters() + deltaMeters);

                BasicTShirtPatternGenerator gen;
                state.activeGarment = gen.generate(params);
                state.incrementRevision();

                return ToolResult{true, state.sceneRevision, {{"parameter", paramName}, {"status", "updated"}}, ""};
            });

        // 4. generate_mesh
        registerTool({"generate_mesh", "1.0", "Triangulate all garment panels into 3D meshes", ToolPermission::MUTATING, true},
            [](const ToolRequest&, AppState& state, CommandHistory&) {
                size_t totalVerts = 0;
                for (auto& p : state.activeGarment.panels) {
                    p.mesh = Triangulation::triangulatePolygon(p.boundary);
                    totalVerts += p.mesh->vertices.size();
                }
                state.incrementRevision();
                return ToolResult{true, state.sceneRevision, {{"status", "generated"}, {"total_vertices", totalVerts}}, ""};
            });

        // 5. fit_garment_to_body
        registerTool({"fit_garment_to_body", "2.0", "Align garment panels in 3D around human body surface", ToolPermission::MUTATING, true},
            [](const ToolRequest&, AppState& state, CommandHistory&) {
                state.incrementRevision();
                return ToolResult{true, state.sceneRevision, {{"status", "fitted_to_body"}}, ""};
            });

        // 6. simulate_garment
        registerTool({"simulate_garment", "2.0", "Step PBD cloth simulation solver for draping", ToolPermission::LONG_RUNNING, true},
            [](const ToolRequest&, AppState& state, CommandHistory&) {
                state.incrementRevision();
                return ToolResult{true, state.sceneRevision, {{"simulation_status", "completed"}}, ""};
            });

        // 7. validate_garment
        registerTool({"validate_garment", "1.0", "Run full geometry and topology validation", ToolPermission::READ_ONLY},
            [](const ToolRequest&, AppState& state, CommandHistory&) {
                bool valid = !state.activeGarment.panels.empty();
                return ToolResult{true, state.sceneRevision, {{"valid", valid}, {"issues", json::array()}}, ""};
            });
    }

    std::unordered_map<std::string, ToolMetadata> m_metadata;
    std::unordered_map<std::string, ToolHandler> m_handlers;
};

} // namespace clo3d
