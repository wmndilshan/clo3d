#pragma once
#include "Command.h"
#include <vector>
#include <memory>
#include <string>

namespace clo3d {

class AITransaction : public ICommand {
public:
    std::string transactionId;
    std::string requestId;
    std::string description;

    void addCommand(std::unique_ptr<ICommand> cmd) {
        m_commands.push_back(std::move(cmd));
    }

    bool execute(AppState& state) override {
        for (auto& cmd : m_commands) {
            if (!cmd->execute(state)) {
                return false;
            }
        }
        state.incrementRevision();
        return true;
    }

    bool undo(AppState& state) override {
        for (auto it = m_commands.rbegin(); it != m_commands.rend(); ++it) {
            (*it)->undo(state);
        }
        state.incrementRevision();
        return true;
    }

    std::string describe() const override {
        return "AI Transaction [" + requestId + "]: " + description;
    }

    size_t commandCount() const { return m_commands.size(); }

private:
    std::vector<std::unique_ptr<ICommand>> m_commands;
};

} // namespace clo3d
