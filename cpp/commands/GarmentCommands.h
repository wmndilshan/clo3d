#pragma once
#include "../garment/Garment.h"
#include "../geometry/Triangulation.h"
#include "Command.h"
#include <string>

namespace clo3d {

class CreateGarmentCommand : public ICommand {
public:
    std::string garmentName;
    Garment previousGarment;

    explicit CreateGarmentCommand(std::string name) : garmentName(std::move(name)) {}

    bool execute(AppState& state) override {
        previousGarment = state.activeGarment;
        state.activeGarment = Garment();
        state.activeGarment.id = GarmentId{101};
        state.activeGarment.name = garmentName;
        state.incrementRevision();
        return true;
    }

    bool undo(AppState& state) override {
        state.activeGarment = previousGarment;
        state.incrementRevision();
        return true;
    }

    std::string describe() const override { return "Create Garment: " + garmentName; }
};

class CreatePanelCommand : public ICommand {
public:
    Panel panelToCreate;

    explicit CreatePanelCommand(Panel panel) : panelToCreate(std::move(panel)) {}

    bool execute(AppState& state) override {
        if (!panelToCreate.mesh.has_value()) {
            panelToCreate.mesh = Triangulation::triangulatePolygon(panelToCreate.boundary);
        }
        state.activeGarment.panels.push_back(panelToCreate);
        state.incrementRevision();
        return true;
    }

    bool undo(AppState& state) override {
        if (!state.activeGarment.panels.empty()) {
            state.activeGarment.panels.pop_back();
        }
        state.incrementRevision();
        return true;
    }

    std::string describe() const override { return "Create Panel: " + panelToCreate.name; }
};

class CreateSeamCommand : public ICommand {
public:
    Seam seamToCreate;

    explicit CreateSeamCommand(Seam seam) : seamToCreate(std::move(seam)) {}

    bool execute(AppState& state) override {
        state.activeGarment.seams.push_back(seamToCreate);
        state.incrementRevision();
        return true;
    }

    bool undo(AppState& state) override {
        if (!state.activeGarment.seams.empty()) {
            state.activeGarment.seams.pop_back();
        }
        state.incrementRevision();
        return true;
    }

    std::string describe() const override { return "Create Seam"; }
};

} // namespace clo3d
