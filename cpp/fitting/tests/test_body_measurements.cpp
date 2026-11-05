// Measurement-driven garment regeneration (BodyMeasurements.h): measurements of the SMPL body, synthetic profiles
// (bind mesh scaled and re-measured), and pattern dimensions of the saree blouse and petticoat following the
// measurements + ease. Synthetic profiles test regeneration only; fitting is validated on the SMPL body only.
#include "core/TestCheck.h"
#include "avatar/SmplAsset.h"
#include "fitting/BodyMeasurements.h"
#include "fitting/PetticoatGarments.h"
#include "fitting/SareeBlouseGarments.h"
#include <cstdio>

using namespace clo3d;

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    const CharacterAsset body = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
    CLO3D_CHECK(body.ok);
    const BodyMeasurements base = BodyMeasurements::fromLandmarks(body.landmarks);
    std::printf("METRIC smpl bust=%.3f natural_waist=%.3f waistband=%.3f hip=%.3f shoulder_width=%.3f upper_arm=%.3f thigh=%.3f inseam=%.3f torso=%.3f\n",
                base.bust, base.naturalWaist, base.waistband, base.hip, base.shoulderWidth, base.upperArm, base.thigh, base.inseam, base.torsoLength);
    CLO3D_CHECK(base.bust > 0.6f && base.bust < 1.4f && base.hip > base.naturalWaist && base.inseam > 0.6f && base.torsoLength > 0.2f);
    int checked = 0;
    for (const auto& [girth, height] : std::vector<std::pair<float, float>>{{0.92f, 1.0f}, {1.08f, 1.0f}, {1.0f, 0.95f}, {1.10f, 1.04f}}) {
        const BodyLandmarks L = scaledLandmarks(body.renderMesh, body.rig, girth, height);
        CLO3D_CHECK(L.valid);
        const BodyMeasurements m = BodyMeasurements::fromLandmarks(L);
        // Girths scale with the girth factor (hull perimeters of scaled sections), lengths with the height factor.
        const float rb = m.bust / base.bust, rh = m.hip / base.hip, rw = m.waistband / base.waistband, ri = m.inseam / base.inseam;
        std::printf("METRIC synthetic girth=%.2f height=%.2f bust_ratio=%.3f hip_ratio=%.3f waistband_ratio=%.3f inseam_ratio=%.3f shoulder=%.3f\n",
                    girth, height, rb, rh, rw, ri, m.shoulderWidth);
        CLO3D_CHECK(std::abs(rb - girth) < 0.03f && std::abs(rh - girth) < 0.03f && std::abs(rw - girth) < 0.04f && std::abs(ri - height) < 0.02f);
        // Saree blouse: pattern chest girth = bust x (1 + ease) + the collision allowance, for every fit type.
        for (BlouseFit fit : {BlouseFit::Fitted, BlouseFit::Regular, BlouseFit::Relaxed}) {
            SareeBlouseConfig c;
            c.fit = fit;
            const SareeBlouseParameters p = SareeBlouseGarments::parameters(L, c);
            const SareeBlouseParameters p0 = SareeBlouseGarments::parameters(body.landmarks, c);
            const float allowance = 2.0f * 3.14159265f * 0.008f;
            const float expect = 4.0f * p.base.armpitX, measured = m.bust * (1.0f + c.effectiveChestEase()) + allowance;
            std::printf("METRIC blouse girth=%.2f fit=%d pattern_chest=%.3f expected=%.3f smpl_pattern_chest=%.3f\n", girth, static_cast<int>(fit), expect,
                        measured, 4.0f * p0.base.armpitX);
            CLO3D_CHECK(std::abs(expect - measured) < 1e-3f);
            ++checked;
        }
        // Petticoat: band girth = column girth at its waist seam (band top 2 cm above the tuck line, band 4 cm).
        const float tuckY = L.waistBandY;
        AvatarGarment pc = PetticoatGarments::build(L, tuckY, tuckY - 0.95f * height);
        CLO3D_CHECK(pc.sewn.seamsBuilt == 6 && pc.sewn.warnings.empty());
        const drape::BodyColumn col(L, tuckY, tuckY - 0.95f * height + 0.04f, PetticoatConfig{}.clearance);
        float bandWidth = 0.0f;
        for (const Panel& panel : pc.pattern.panels)
            if (panel.name == "Waistband Front")
                for (const Edge& e : panel.semanticEdges) if (e.name == "Band Bottom") bandWidth = e.curve->length();
        const PetticoatConfig pcfg;
        const float seamY = tuckY + pcfg.bandAboveTuck - pcfg.bandHeight;   // the band is cut to the girth it is sewn to
        std::printf("METRIC petticoat girth=%.2f band_girth=%.3f column_girth_at_seam=%.3f\n", girth, 2.0f * bandWidth, col.section(seamY).perimeter);
        CLO3D_CHECK(std::abs(2.0f * bandWidth - col.section(seamY).perimeter) < 0.005f);
        ++checked;
    }
    std::printf("METRIC regenerated_patterns=%d\n", checked);
    std::printf("PASS: body measurements and measurement-driven patterns\n");
    return 0;
}
