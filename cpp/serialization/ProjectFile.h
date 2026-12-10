#pragma once
#include "../garment/Garment.h"
#include <nlohmann/json.hpp>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace clo3d {

using json = nlohmann::json;

class ProjectFile {
public:
    // Legacy CAD-level v1 save (kept for compatibility; full garment design
    // projects use clo3d::doc::GarmentDocument schemaVersion 2).
    static bool save(const std::string& path, const Garment& garment) {
        if (path.empty()) return false;
        json j;
        j["schemaVersion"] = garment.schemaVersion;
        j["name"] = garment.name;
        const std::string tmp = path + ".tmp";
        {
            std::ofstream file(tmp, std::ios::binary | std::ios::trunc);
            if (!file.is_open()) return false;
            file << j.dump(4) << "\n";
            file.flush();
            if (!file.good()) return false;
        }
        std::error_code ec;
        std::filesystem::remove(path, ec);
        std::filesystem::rename(tmp, path, ec);
        return !ec;
    }

    static bool inspectSchemaVersion(const std::string& path, int& outVersion, std::string& outName) {
        std::ifstream file(path, std::ios::binary);
        if (!file.is_open()) return false;
        try {
            json j = json::parse(file);
            if (!j.is_object() || !j.contains("schemaVersion") || !j["schemaVersion"].is_number_integer()) return false;
            outVersion = j["schemaVersion"].get<int>();
            outName = j.value("name", std::string());
            return true;
        } catch (...) {
            return false;
        }
    }
};

} // namespace clo3d
