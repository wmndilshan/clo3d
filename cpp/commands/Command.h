#pragma once
#include "../core/AppState.h"
#include <memory>
#include <vector>
#include <string>

namespace clo3d {

class ICommand {
public:
    virtual ~ICommand() = default;
    virtual bool execute(AppState& state) = 0;
    virtual bool undo(AppState& state) = 0;
    virtual std::string describe() const = 0;
};

class CommandHistory {
public:
    void executeCommand(std::unique_ptr<ICommand> cmd, AppState& state) {
        if (cmd->execute(state)) {
            m_undoStack.push_back(std::move(cmd));
            m_redoStack.clear();
        }
    }

    bool undo(AppState& state) {
        if (m_undoStack.empty()) return false;
        auto cmd = std::move(m_undoStack.back());
        m_undoStack.pop_back();
        bool res = cmd->undo(state);
        m_redoStack.push_back(std::move(cmd));
        return res;
    }

    bool redo(AppState& state) {
        if (m_redoStack.empty()) return false;
        auto cmd = std::move(m_redoStack.back());
        m_redoStack.pop_back();
        bool res = cmd->execute(state);
        m_undoStack.push_back(std::move(cmd));
        return res;
    }

private:
    std::vector<std::unique_ptr<ICommand>> m_undoStack;
    std::vector<std::unique_ptr<ICommand>> m_redoStack;
};

} // namespace clo3d
