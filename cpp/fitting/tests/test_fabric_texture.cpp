// Fabric textures (phase 12; PHASE_12_IMPLEMENTATION_REPORT.md, priority D). Render-only data:
//   1. Decoder (rendering/TextureImage.h): PNG fixtures produced by an independent encoder (Python zlib; stored, fixed
//      and dynamic Huffman blocks; RGB8, RGBA16, 4-bit palette with tRNS, 1-bit grey) decode to the expected pixels;
//      binary PPM decodes; corrupt / truncated / interlaced / oversized / unknown files and missing paths give typed
//      errors (never a crash).
//   2. Document references: a texture is a path (relative to the document's folder or absolute) to a .png / .ppm file;
//      '..' segments, other extensions and control characters are rejected (INVALID_TEXTURE_REFERENCE); the
//      reference, repeat size and rotation survive save / load; a missing file is not a document error.
//   3. Visual only: assigning, changing and removing a texture through update_fabric_visual leaves the built garment's
//      construction fingerprint and simulation settings bit-identical (pattern document; outfit with a pattern
//      garment and a registered style).
#include "fitting/PatternCommands.h"
#include "fitting/OutfitBuilder.h"
#include "rendering/TextureImage.h"
#include "avatar/MotionController.h"
#include "avatar/SmplAsset.h"
#include "core/TestCheck.h"
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>

#include "texture_fixtures.inc"

#ifndef CLO3D_ASSET_DIR
#error "CLO3D_ASSET_DIR must be defined by CMake"
#endif

using namespace clo3d;
using namespace clo3d::doc;

namespace {

uint64_t fnv(const std::vector<uint8_t>& b) {
    uint64_t h = 0xcbf29ce484222325ull;
    for (uint8_t x : b) h = (h ^ x) * 0x100000001b3ull;
    return h;
}

void fixCrc(std::vector<uint8_t>& png, size_t chunkPos) {
    const uint32_t len = texture::detail::be32(&png[chunkPos]);
    const uint32_t c = texture::detail::crc32(&png[chunkPos + 4], 4 + len) ^ 0xFFFFFFFFu;
    png[chunkPos + 8 + len] = static_cast<uint8_t>(c >> 24);
    png[chunkPos + 9 + len] = static_cast<uint8_t>(c >> 16);
    png[chunkPos + 10 + len] = static_cast<uint8_t>(c >> 8);
    png[chunkPos + 11 + len] = static_cast<uint8_t>(c);
}

void writeFile(const std::filesystem::path& p, const std::vector<uint8_t>& b) {
    std::ofstream o(p, std::ios::binary);
    o.write(reinterpret_cast<const char*>(b.data()), static_cast<std::streamsize>(b.size()));
}

// Everything the simulation reads from a built garment that a fabric's appearance could conceivably reach.
struct SimSignature {
    uint64_t fingerprint = 0;
    float density = 0, stretch = 0, bending = 0, friction = 0, thickness = 0, wale = 0, course = 0, shear = 0;
    int substeps = 0, iterations = 0;
    size_t materials = 0;
    bool operator==(const SimSignature& o) const {
        return fingerprint == o.fingerprint && density == o.density && stretch == o.stretch && bending == o.bending && friction == o.friction &&
               thickness == o.thickness && wale == o.wale && course == o.course && shear == o.shear && substeps == o.substeps &&
               iterations == o.iterations && materials == o.materials;
    }
};
SimSignature signature(const AvatarGarment& g) {
    SimSignature s;
    s.fingerprint = computeSewnFingerprint(g.sewn);
    s.density = g.sim.density;
    s.stretch = g.sim.stretchStiffness;
    s.bending = g.sim.bendingStiffness;
    s.friction = g.sim.friction;
    s.thickness = g.sim.thickness;
    s.wale = g.sim.stretchWale;
    s.course = g.sim.stretchCourse;
    s.shear = g.sim.shearStiffness;
    s.substeps = g.sim.substeps;
    s.iterations = g.sim.iterations;
    s.materials = g.sim.materials.size();
    return s;
}

}   // namespace

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    const std::filesystem::path tmp = std::filesystem::temp_directory_path() / "clo3d_test_fabric_texture";
    std::filesystem::create_directories(tmp / "textures");

    // ---- 1. decoder ----
    for (const auto& fx : kPngFixtures) {
        const std::vector<uint8_t> bytes(fx.data, fx.data + fx.size);
        texture::Image img;
        const texture::LoadResult r = texture::decodeImage(bytes, img);
        std::printf("PNG %-14s %s %dx%d fnv=%016llx\n", fx.name, r.ok ? "ok" : r.code.c_str(), img.width, img.height,
                    static_cast<unsigned long long>(fnv(img.rgba)));
        CLO3D_CHECK(r.ok);
        CLO3D_CHECK(img.width == fx.width && img.height == fx.height);
        CLO3D_CHECK(fnv(img.rgba) == fx.rgbaFnv);
    }
    {
        const auto& fx = kPngFixtures[0];
        const std::vector<uint8_t> good(fx.data, fx.data + fx.size);
        texture::Image img;
        // CRC mismatch
        std::vector<uint8_t> b = good;
        b[20] ^= 0x01;
        texture::LoadResult r = texture::decodeImage(b, img);
        CLO3D_CHECK(!r.ok && r.code == "TEXTURE_CORRUPT");
        // truncated
        b.assign(good.begin(), good.begin() + static_cast<std::ptrdiff_t>(good.size() / 2));
        r = texture::decodeImage(b, img);
        CLO3D_CHECK(!r.ok && r.code == "TEXTURE_CORRUPT");
        // interlaced (IHDR byte 12 of the chunk data; CRC recomputed so only the flag differs)
        b = good;
        b[8 + 8 + 12] = 1;
        fixCrc(b, 8);
        r = texture::decodeImage(b, img);
        CLO3D_CHECK(!r.ok && r.code == "TEXTURE_UNSUPPORTED");
        // oversized dimensions
        b = good;
        b[8 + 8 + 0] = 0x00; b[8 + 8 + 1] = 0x01; b[8 + 8 + 2] = 0x00; b[8 + 8 + 3] = 0x00;   // width 65536
        fixCrc(b, 8);
        r = texture::decodeImage(b, img);
        CLO3D_CHECK(!r.ok && r.code == "TEXTURE_TOO_LARGE");
        // corrupt DEFLATE data with valid chunk CRCs: every single-byte change in the IDAT payload is either decoded or refused
        size_t idat = 8;
        while (std::memcmp(&good[idat + 4], "IDAT", 4) != 0) idat += 12 + texture::detail::be32(&good[idat]);
        const uint32_t idatLen = texture::detail::be32(&good[idat]);
        size_t refused = 0, identical = 0;
        texture::Image ref;
        CLO3D_CHECK(texture::decodeImage(good, ref).ok);
        for (uint32_t k = 0; k < idatLen; ++k) {
            b = good;
            b[idat + 8 + k] ^= 0x5A;
            fixCrc(b, idat);
            r = texture::decodeImage(b, img);
            if (!r.ok) { CLO3D_CHECK(r.code == "TEXTURE_CORRUPT"); ++refused; continue; }
            // A change that still decodes can only touch bits that do not affect the data (the zlib header's
            // informational FLEVEL bits when the FCHECK test happens to pass, or DEFLATE padding): the Adler-32 trailer
            // guarantees the pixels are the original ones. Never different pixels without an error.
            CLO3D_CHECK(img.width == ref.width && img.height == ref.height && img.rgba == ref.rgba);
            std::printf("  byte %u changed, decoded identically\n", k);
            ++identical;
        }
        std::printf("IDAT single-byte corruptions: %u, refused %zu, decoded identically %zu\n", idatLen, refused, identical);
        CLO3D_CHECK(refused + identical == idatLen && identical <= 2);
        // unknown format, missing file
        r = texture::decodeImage({'G', 'I', 'F', '8', '9', 'a', 0, 0}, img);
        CLO3D_CHECK(!r.ok && r.code == "TEXTURE_UNSUPPORTED");
        r = texture::loadFile(tmp / "does_not_exist.png", img);
        CLO3D_CHECK(!r.ok && r.code == "TEXTURE_MISSING");
        // PPM
        std::vector<uint8_t> ppm = {'P', '6', '\n', '#', ' ', 'c', '\n', '2', ' ', '1', '\n', '2', '5', '5', '\n', 10, 20, 30, 200, 210, 220};
        r = texture::decodeImage(ppm, img);
        CLO3D_CHECK(r.ok && img.width == 2 && img.height == 1);
        CLO3D_CHECK(img.rgba[0] == 10 && img.rgba[2] == 30 && img.rgba[3] == 255 && img.rgba[4] == 200 && img.rgba[6] == 220);
        ppm.pop_back();
        r = texture::decodeImage(ppm, img);
        CLO3D_CHECK(!r.ok && r.code == "TEXTURE_CORRUPT");
        // file round trip through loadFile
        writeFile(tmp / "textures" / "check.png", good);
        r = texture::loadFile(tmp / "textures" / "check.png", img);
        CLO3D_CHECK(r.ok && img.width == fx.width);
    }

    // ---- 2. references in documents ----
    {
        std::string why;
        CLO3D_CHECK(!textureReferenceIssue("", why));
        CLO3D_CHECK(!textureReferenceIssue("textures/check.png", why));
        CLO3D_CHECK(!textureReferenceIssue("Check.PNG", why));
        CLO3D_CHECK(!textureReferenceIssue("weave.ppm", why));
        CLO3D_CHECK(!textureReferenceIssue((tmp / "textures" / "check.png").generic_string(), why));
        CLO3D_CHECK(textureReferenceIssue("../outside.png", why));
        CLO3D_CHECK(textureReferenceIssue("textures/../../x.png", why));
        CLO3D_CHECK(textureReferenceIssue("textures\\..\\x.png", why));
        CLO3D_CHECK(textureReferenceIssue("photo.jpg", why));
        CLO3D_CHECK(textureReferenceIssue("textures/no_extension", why));
        CLO3D_CHECK(textureReferenceIssue(std::string("a\x01.png"), why));
        CLO3D_CHECK(textureReferenceIssue(std::string(600, 'a') + ".png", why));
    }

    const CharacterAsset body = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
    CLO3D_CHECK(body.ok);
    MotionController aPose;
    aPose.initialize(body.renderMesh, body.rig);
    aPose.holdClipPose(MotionController::kAPoseClip);
    const auto J = aPose.evaluation().jointPositions;
    const BodyLandmarks& L = body.landmarks;
    const DesignContext ctx{&L, &J};

    auto run = [&](GarmentDocument& d, const nlohmann::json& c) { return applyDesignCommand(d, c, false, "test", "test", &ctx); };

    // A registered-style single-garment document has no fabric library (its look is `appearance`); fabric
    // textures live in pattern and outfit documents.
    CLO3D_CHECK(createDefault("fitted_tee").fabrics.empty());

    // ---- 3. visual only: pattern document (A-line template; fabric library) ----
    {
        GarmentDocument d;
        CLO3D_CHECK(createPatternDocument("aline_skirt", L, d, "Textured skirt", "test", "test").valid);
        CLO3D_CHECK(!d.fabrics.empty());
        AvatarGarment g0;
        CLO3D_CHECK(buildGarment(d, L, J, g0).valid);
        const SimSignature before = signature(g0);
        const std::string fid = d.fabrics.front().id;
        CLO3D_CHECK(run(d, {{"op", "update_fabric_visual"}, {"fabric", fid}, {"textureAsset", "textures/check.png"}, {"textureScaleM", 0.04}, {"textureRotationDeg", 30}}).ok);
        CommandResult bad = run(d, {{"op", "update_fabric_visual"}, {"fabric", fid}, {"textureAsset", "../escape.png"}});
        CLO3D_CHECK(!bad.ok && bad.errorCode == "INVALID_TEXTURE_REFERENCE");
        bad = run(d, {{"op", "update_fabric_visual"}, {"fabric", fid}, {"textureScaleM", 5.0}});
        CLO3D_CHECK(!bad.ok && bad.errorCode == "OUT_OF_RANGE");
        CLO3D_CHECK(d.fabrics.front().visual.textureAsset == "textures/check.png");   // atomic: rejected edits changed nothing
        AvatarGarment g1;
        CLO3D_CHECK(buildGarment(d, L, J, g1).valid);
        CLO3D_CHECK(signature(g1) == before);
        // save / load keeps the reference (not the image)
        const std::string path = (tmp / "skirt_textured.clo3d.json").string();
        CLO3D_CHECK(saveToFile(path, d).valid);
        GarmentDocument back;
        CLO3D_CHECK(loadFromFile(path, back).valid);
        CLO3D_CHECK(back.fabrics.front().visual.textureAsset == "textures/check.png");
        CLO3D_CHECK(std::abs(back.fabrics.front().visual.textureScaleM - 0.04f) < 1e-6f && std::abs(back.fabrics.front().visual.textureRotationDeg - 30.0f) < 1e-5f);
        CLO3D_CHECK(std::filesystem::file_size(path) < 64 * 1024);   // no embedded image data
        const auto tex = texture::resolveReference(back.fabrics.front().visual.textureAsset, std::filesystem::path(path).parent_path());
        texture::Image img;
        CLO3D_CHECK(texture::loadFile(tex, img).ok);
        // a missing file is a render-time condition, not a document error
        CLO3D_CHECK(run(d, {{"op", "update_fabric_visual"}, {"fabric", fid}, {"textureAsset", "textures/missing.png"}}).ok);
        CLO3D_CHECK(validate(d).valid);
        CLO3D_CHECK(run(d, {{"op", "update_fabric_visual"}, {"fabric", fid}, {"textureAsset", nullptr}}).ok);
        CLO3D_CHECK(d.fabrics.front().visual.textureAsset.empty());
        AvatarGarment g2;
        CLO3D_CHECK(buildGarment(d, L, J, g2).valid);
        CLO3D_CHECK(signature(g2) == before);
        std::printf("PATTERN aline_skirt fingerprint %016llx unchanged by texture edits\n", static_cast<unsigned long long>(before.fingerprint));
    }

    // ---- 3b. visual only: outfit (pattern skirt + registered tee) ----
    {
        GarmentDocument o;
        const CommandResult cr = createOutfitDocument("Textured outfit", nlohmann::json::array({{{"style", "pattern"}, {"template", "aline_skirt"}, {"layer", 0}},
                                                                                                 {{"style", "fitted_tee"}, {"layer", 1}}}), o, &ctx, "test", "test");
        CLO3D_CHECK(cr.ok);
        outfit::Plan p0 = outfit::plan(o, L, J);
        CLO3D_CHECK(p0.ok && p0.parts.size() == 2);
        CLO3D_CHECK(run(o, {{"op", "create_fabric"}, {"name", "Printed"}, {"physicalPreset", "cotton_jersey"}, {"textureAsset", "textures/check.png"}}).ok);
        const std::string printed = o.fabrics.back().id;
        // Assigning a fabric with the SAME physical preset as before: construction and simulation unchanged.
        // No fabric assigned: the tee uses its style's default preset (the effective preset of its component document).
        CLO3D_CHECK(findInstance(o, "g2")->fabricId.empty());
        CLO3D_CHECK(componentDocument(o, *findInstance(o, "g2")).material.presetId == "cotton_jersey");
        CLO3D_CHECK(run(o, {{"op", "assign_garment_fabric"}, {"instance", "g2"}, {"fabric", printed}}).ok);
        CLO3D_CHECK(run(o, {{"op", "update_fabric_visual"}, {"fabric", printed}, {"textureScaleM", 0.02}, {"textureRotationDeg", -45}}).ok);
        outfit::Plan p1 = outfit::plan(o, L, J);
        CLO3D_CHECK(p1.ok && p1.parts.size() == 2);
        for (size_t k = 0; k < 2; ++k) {
            CLO3D_CHECK(p1.parts[k].constructionFingerprint == p0.parts[k].constructionFingerprint);
            CLO3D_CHECK(signature(p1.parts[k].garment) == signature(p0.parts[k].garment));
        }
        std::printf("OUTFIT texture assignment: per-garment construction and simulation settings unchanged (%016llx, %016llx)\n",
                    static_cast<unsigned long long>(p1.parts[0].constructionFingerprint), static_cast<unsigned long long>(p1.parts[1].constructionFingerprint));
        const std::string path = (tmp / "outfit_textured.clo3d.json").string();
        CLO3D_CHECK(saveToFile(path, o).valid);
        GarmentDocument back;
        CLO3D_CHECK(loadFromFile(path, back).valid);
        CLO3D_CHECK(toJson(back).dump() == toJson(o).dump());
    }

    // ---- 3c. a fabric reference in a JSON document that escapes its folder is rejected on load ----
    {
        GarmentDocument d = createDefault("pattern");
        nlohmann::json j = toJson(d);
        j["fabrics"][0]["visual"]["textureAsset"] = "../../secret.png";
        GarmentDocument back;
        const doc::ValidationResult r = fromJson(j, back);
        CLO3D_CHECK(!r.valid && r.errorCode == "INVALID_TEXTURE_REFERENCE");
    }

    std::printf("test_fabric_texture: OK\n");
    return 0;
}
