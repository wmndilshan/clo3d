#pragma once
// The school uniform's settings as a file (phase 16; EDITING_LIFECYCLE_AND_RECOVERY.md): the garment configuration and
// the appearance shown in its panel.
//
//   {"format": "clo3d.school_uniform", "version": 1, "garment": {...}, "appearance": {...}}
//
// Reading: a missing field keeps the product default; a wrong type, a number that is not finite or an unknown choice
// refuses the whole file, and so does a newer version. Values are not limited to the sliders' ranges: the sliders accept
// typed values, and what can be saved can be loaded. A configuration that cannot be built is reported by the build.
//
// Not in the file: the frock's fabric. It is the general fabric choice of the Garment tab, copied into the configuration
// at every build (SimulationSession), not a setting of this panel.
#include "SchoolUniformGarments.h"
#include "../core/AtomicFile.h"
#include <cmath>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>

namespace clo3d {

struct SchoolUniformSettings {
    static constexpr int kVersion = 1;
    SchoolUniformConfig garment;
    SchoolUniformRenderStyle appearance;

    static nlohmann::json toJson(const SchoolUniformConfig& c, const SchoolUniformRenderStyle& s) {
        nlohmann::json g, a;
        SchoolUniformConfig cc = c;
        SchoolUniformRenderStyle ss = s;
        garmentFields(cc, [&](const char* k, auto& v) { g[k] = v; });
        g["collision"] = static_cast<int>(c.collision);
        g["tieFabric"] = static_cast<int>(c.tieFabric);
        appearanceFields(ss, [&](const char* k, auto& v) { a[k] = v; });
        for (auto& [k, v] : colours(ss)) a[k] = {v->x, v->y, v->z};
        return {{"format", "clo3d.school_uniform"}, {"version", kVersion}, {"garment", g}, {"appearance", a}};
    }
    // `out` keeps its frock fabric. On failure `out` is not changed.
    static bool fromJson(const nlohmann::json& j, SchoolUniformSettings& out, std::string& error) {
        try {
            if (!j.is_object() || j.value("format", std::string()) != "clo3d.school_uniform") throw std::runtime_error("not a school uniform settings file");
            const int version = j.value("version", 0);
            if (version < 1) throw std::runtime_error("the school uniform settings have no version");
            if (version > kVersion) throw std::runtime_error("school uniform settings version " + std::to_string(version) + " is newer than this build (" + std::to_string(kVersion) + ")");
            SchoolUniformSettings r;
            r.garment.frockFabric = out.garment.frockFabric;
            const nlohmann::json none = nlohmann::json::object();
            const nlohmann::json& g = j.contains("garment") ? j.at("garment") : none;
            const nlohmann::json& a = j.contains("appearance") ? j.at("appearance") : none;
            if (!g.is_object() || !a.is_object()) throw std::runtime_error("the school uniform settings are not an object");
            garmentFields(r.garment, [&](const char* k, auto& v) { read(g, k, v); });
            int collision = static_cast<int>(r.garment.collision), fabric = static_cast<int>(r.garment.tieFabric);
            choice(g, "collision", collision, 3);
            choice(g, "tieFabric", fabric, static_cast<int>(kFabricPresetCount));
            r.garment.collision = static_cast<SchoolUniformConfig::Collision>(collision);
            r.garment.tieFabric = static_cast<FabricPresetId>(fabric);
            appearanceFields(r.appearance, [&](const char* k, auto& v) { read(a, k, v); });
            choice(a, "tiePattern", r.appearance.tiePattern, 3);
            for (auto& [k, v] : colours(r.appearance)) {
                if (!a.contains(k)) continue;
                if (!a.at(k).is_array() || a.at(k).size() != 3) throw std::runtime_error(std::string("\"") + k + "\" is not a colour");
                v->x = number(a.at(k)[0], k); v->y = number(a.at(k)[1], k); v->z = number(a.at(k)[2], k);
            }
            out = r;
            return true;
        } catch (const std::exception& e) { error = e.what(); return false; }
    }
    static bool load(const std::string& path, SchoolUniformSettings& out, std::string& error) {
        std::string bytes;
        if (!readFileBytes(path, bytes)) { error = "cannot read " + path; return false; }
        const nlohmann::json j = nlohmann::json::parse(bytes, nullptr, false);
        if (j.is_discarded()) { error = path + " is not valid JSON"; return false; }
        return fromJson(j, out, error);
    }

private:
    // One list of fields for writing and reading.
    template <class F> static void garmentFields(SchoolUniformConfig& c, F f) {
        f("chestEase", c.chestEase); f("waistEase", c.waistEase); f("shoulderWidthDelta", c.shoulderWidthDelta);
        f("sleeveLength", c.sleeveLength); f("sleeveEase", c.sleeveEase); f("waistOffset", c.waistOffset);
        f("skirtLength", c.skirtLength); f("gather", c.gather); f("foldWave", c.foldWave); f("collarHeight", c.collarHeight);
        f("neckHalfWidth", c.neckHalfWidth); f("frontNeckDepth", c.frontNeckDepth); f("buttons", c.buttons);
        f("handContacts", c.handContacts); f("tieHeadContacts", c.tieHeadContacts); f("closedPlacket", c.closedPlacket);
        f("tie", c.tie); f("tieLength", c.tieLength); f("tieWidth", c.tieWidth); f("tieKnotWidth", c.tieKnotWidth);
        f("tieKnotLength", c.tieKnotLength); f("tieAngleDeg", c.tieAngleDeg); f("tieClip", c.tieClip); f("tieClipDepth", c.tieClipDepth);
    }
    template <class F> static void appearanceFields(SchoolUniformRenderStyle& s, F f) {
        f("frockRoughness", s.frockRoughness); f("weaveScaleMm", s.weaveScaleMm); f("weaveStrength", s.weaveStrength);
        f("tiePattern", s.tiePattern); f("tieStripeWidth", s.tieStripeWidth); f("tieStripePeriod", s.tieStripePeriod);
        f("tieRoughness", s.tieRoughness);
    }
    static std::array<std::pair<const char*, Vec3*>, 3> colours(SchoolUniformRenderStyle& s) {
        return {{{"frockColor", &s.frockColor}, {"tieColor", &s.tieColor}, {"tieStripeColor", &s.tieStripeColor}}};
    }
    static float number(const nlohmann::json& v, const char* k) {
        if (!v.is_number() || !std::isfinite(v.get<float>())) throw std::runtime_error(std::string("\"") + k + "\" is not a number");
        return v.get<float>();
    }
    static void read(const nlohmann::json& j, const char* k, float& v) { if (j.contains(k)) v = number(j.at(k), k); }
    static void read(const nlohmann::json& j, const char* k, int& v) {
        if (!j.contains(k)) return;
        if (!j.at(k).is_number_integer()) throw std::runtime_error(std::string("\"") + k + "\" is not a whole number");
        v = j.at(k).get<int>();
    }
    static void read(const nlohmann::json& j, const char* k, bool& v) {
        if (!j.contains(k)) return;
        if (!j.at(k).is_boolean()) throw std::runtime_error(std::string("\"") + k + "\" is not true or false");
        v = j.at(k).get<bool>();
    }
    static void choice(const nlohmann::json& j, const char* k, int& v, int count) {
        read(j, k, v);
        if (v < 0 || v >= count) throw std::runtime_error(std::string("\"") + k + "\" is not a known choice");
    }
};

} // namespace clo3d
