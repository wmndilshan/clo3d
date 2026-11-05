#pragma once
#include "../geometry/Mesh.h"
#include <fstream>
#include <string>

namespace clo3d {

class ObjExporter {
public:
    static bool exportObj(const std::string& path, const GarmentMesh& mesh) {
        std::ofstream file(path);
        if (!file.is_open()) return false;

        file << "# CLO3D Exporter\n";
        for (const auto& v : mesh.vertices) {
            file << "v " << v.x << " " << v.y << " " << v.z << "\n";
        }
        for (const auto& n : mesh.normals) {
            file << "vn " << n.x << " " << n.y << " " << n.z << "\n";
        }
        for (size_t i = 0; i < mesh.indices.size(); i += 3) {
            file << "f " << (mesh.indices[i] + 1) << " "
                 << (mesh.indices[i+1] + 1) << " "
                 << (mesh.indices[i+2] + 1) << "\n";
        }
        return true;
    }
};

} // namespace clo3d
