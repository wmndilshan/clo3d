#pragma once
#include "../garment/Garment.h"
#include <nlohmann/json.hpp>
#include <fstream>

namespace clo3d {

using json = nlohmann::json;

class ProjectFile {
public:
    static bool save(const std::string& path, const Garment& garment) {
        json j;
        j["schemaVersion"] = garment.schemaVersion;
        j["name"] = garment.name;
        std::ofstream file(path);
        if (!file.is_open()) return false;
        file << j.dump(4);
        return true;
    }
};

} // namespace clo3d
