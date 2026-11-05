#pragma once
// Body measurements for garment sizing (docs/engineering/PHASE_FINAL_IMPLEMENTATION_REPORT.md, Workstream H).
//
// The pattern generators are sized from BodyLandmarks (measured on the avatar mesh: hull girths, joint positions,
// trunk / leg girth profiles). BodyMeasurements names the tape measurements they use, so a garment definition is
// regenerated from measurements + explicit ease rather than from hard-coded dimensions:
//   body measurement (BodyMeasurements)  ->  garment ease (GarmentEase / per-garment config)  ->  pattern dimensions
//   (generators)  ->  fitting offsets (arrangement clearances)  ->  material behaviour (fabric presets).
// Only one validated measurement profile exists (the SMPL neutral body of the project). scaledLandmarks() builds
// synthetic profiles by scaling the bind mesh (girth: x and z about the body axis; height: y) and re-measuring it;
// they test that pattern dimensions follow the measurements. They are NOT a validated size grading: fitting and
// simulation are validated on the SMPL body only.
#include "../avatar/BodyLandmarks.h"
#include "../avatar/CharacterRig.h"

namespace clo3d {

struct BodyMeasurements {
    float bust = 0.0f;            // chest girth at the armpit level (hull)
    float naturalWaist = 0.0f;    // minimum trunk girth between the waistband and the chest
    float waistband = 0.0f;       // girth at the skirt / petticoat waistband line
    float hip = 0.0f;             // max girth within 25 cm below the waistband
    float shoulderWidth = 0.0f;   // shoulder joint to shoulder joint
    float upperArm = 0.0f;        // upper-arm girth (2 pi x mean radius)
    float thigh = 0.0f;           // thigh girth 5 cm below the crotch
    float inseam = 0.0f;          // crotch height above the floor
    float torsoLength = 0.0f;     // neck base to natural waist
    // Not measured by the landmark extractor: neck girth (the blouse neckline uses the neck base height and the
    // shoulder geometry).

    static BodyMeasurements fromLandmarks(const BodyLandmarks& L) {
        BodyMeasurements m;
        m.bust = L.chestCircumference;
        m.naturalWaist = L.naturalWaistGirth;
        m.waistband = L.waistGirth;
        m.hip = L.hipGirth;
        m.shoulderWidth = 2.0f * std::abs(L.leftShoulder.x);
        m.upperArm = 2.0f * 3.14159265f * L.upperArmRadius;
        m.thigh = L.leftLeg.girthAt(L.crotchY - 0.05f);
        m.inseam = L.crotchY;
        m.torsoLength = L.neckBaseY - L.naturalWaistY;
        return m;
    }
};

// Ease = garment girth / body girth - 1 at each measurement (garments keep their own defaults; this is the shared
// vocabulary for a measurement-driven definition).
struct GarmentEase {
    float bust = 0.06f, waist = 0.06f, hip = 0.04f, upperArm = 0.10f;
};

// Synthetic measurement profile: the bind mesh and joints scaled (girth about the vertical body axis through the
// pelvis, height from the floor) and re-measured. Test fixture only (see header).
inline BodyLandmarks scaledLandmarks(const GarmentMesh& bind, const CharacterRig& rig, float girth, float height) {
    GarmentMesh m = bind;
    CharacterRig r = rig;
    const Vec3 axis = rig.restJoints[kPelvis];
    auto scale = [&](Vec3 p) { return Vec3(axis.x + (p.x - axis.x) * girth, p.y * height, axis.z + (p.z - axis.z) * girth); };
    for (Vec3& p : m.vertices) p = scale(p);
    for (Vec3& j : r.restJoints) j = scale(j);
    m.computeNormals();
    return BodyLandmarks::measure(m, r);
}

} // namespace clo3d
