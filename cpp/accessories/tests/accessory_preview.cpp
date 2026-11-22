// Visual review tool (not a CTest test): renders every accessory product on the SMPL avatar with the accessory-local software
// rasteriser (AccessoryPreview.h) into PNG files. Fixed cameras and scales per product so reviews are comparable between runs.
//   accessory_preview <output dir>
// Bind-pose views, one along-axis inspection of ring bores and strap loops with the body hidden, a lens-geometry inspection view with
// transparent parts in a flat labelled colour, and one upper-body frame per ZD_ECN clip (40 % into the clip) with all five accessories.
#include "AccessoryPreview.h"
#include "accessories/AccessoryLayering.h"
#include "avatar/MotionController.h"
#include "avatar/SmplAsset.h"
#include "avatar/SmplMotionClip.h"
#include "core/TestCheck.h"
#include <cstdio>
#include <filesystem>

using namespace clo3d;
using preview::Camera;
using preview::Image;

namespace {
const Vec3 kSkin(0.80f, 0.68f, 0.60f);
const Vec3 kInspect(0.20f, 0.55f, 0.85f);   // flat colour for transparent parts in inspection views only

struct Options { bool body = true; bool transparent = false; bool simulatedOnly = false; };

int written = 0;
std::string outDir;

void render(const std::string& name, const Camera& cam, const GarmentMesh* body, const std::vector<const WornAccessory*>& acc, Options o = {}) {
    Image img(640, 640, cam);
    if (body && o.body) img.draw(*body, {kSkin, false, 0.7f});
    for (const WornAccessory* w : acc)
        for (const AccessoryPart& p : w->assembly.parts) {
            const GarmentMesh& m = p.posed.vertices.empty() ? p.bind : p.posed;
            if (!p.renderable && !o.transparent) continue;
            preview::Shade s = preview::shadeFor(p.material);
            if (!p.renderable) s = {kInspect, false, 0.5f};
            img.draw(m, s);
        }
    const std::string path = outDir + "/" + name + ".png";
    CLO3D_CHECK(img.writePng(path));
    std::printf("wrote %s\n", path.c_str());
    ++written;
}
Vec3 centroid(const AccessoryPart& p) {
    const GarmentMesh& m = p.posed.vertices.empty() ? p.bind : p.posed;
    Vec3 c(0.0f);
    for (const Vec3& v : m.vertices) c += v;
    return c / static_cast<float>(std::max<size_t>(1, m.vertices.size()));
}
Camera look(const Vec3& target, const Vec3& dir, const Vec3& up, float half) { return Camera{target + glm::normalize(dir) * 1.0f, target, up, half}; }
}

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    outDir = argc > 1 ? argv[1] : "accessory_preview";
    std::filesystem::create_directories(outDir);
    const CharacterAsset body = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
    CLO3D_CHECK(body.ok);
    const GarmentMesh& B = body.renderMesh;
    auto build = [&](AccessoryDefinition d) { WornAccessory w = AccessoryFactory::build(d, B, body.rig); CLO3D_CHECK(w.ok()); return w; };
    using K = AccessoryKind; using S = AccessorySide;
    const WornAccessory specs = build(AccessoryDefinition::make(K::Spectacles));
    const WornAccessory watchL = build(AccessoryDefinition::make(K::Wristwatch, S::Left));
    const WornAccessory watchR = build(AccessoryDefinition::make(K::Wristwatch, S::Right));
    AccessoryDefinition sq = AccessoryDefinition::make(K::Wristwatch, S::Left); sq.watch.caseShape = WatchCaseShape::Square; sq.watch.caseDiameter = 0.034f;
    const WornAccessory watchSq = build(sq);
    std::vector<WornAccessory> rings;
    for (RingStyle st : {RingStyle::Plain, RingStyle::Signet, RingStyle::StoneSet}) { AccessoryDefinition d = AccessoryDefinition::make(K::Ring, S::Left); d.ring.style = st; rings.push_back(build(d)); }
    const WornAccessory ringR = build(AccessoryDefinition::make(K::Ring, S::Right));
    const WornAccessory neck = build(AccessoryDefinition::make(K::Necklace));
    AccessoryDefinition bd = AccessoryDefinition::make(K::Necklace); bd.necklace.style = NecklaceStyle::Beaded; bd.necklace.pendant = false; bd.necklace.length = 0.56f; bd.necklace.linkPitch = 0.008f; bd.necklace.wireRadius = 0.0015f;
    const WornAccessory beads = build(bd);
    const WornAccessory cap = build(AccessoryDefinition::make(K::Cap));
    const Vec3 X(1, 0, 0), Y(0, 1, 0), Z(0, 0, 1);

    // ---- spectacles ----
    const Vec3 sc(0.0f, 1.615f, 0.06f);
    render("spectacles_front", look(sc, Z, Y, 0.075f), &B, {&specs});
    render("spectacles_left", look(sc, X, Y, 0.085f), &B, {&specs});
    render("spectacles_top", look(sc, Y, -Z, 0.10f), &B, {&specs});
    render("spectacles_front_lens_inspection", look(sc, Z, Y, 0.075f), &B, {&specs}, {true, true});
    render("spectacles_alone_front", look(sc + Vec3(0, 0, 0.06f), Z, Y, 0.075f), nullptr, {&specs}, {false, false});
    // ---- watches ----
    for (const auto& [name, w] : std::vector<std::pair<std::string, const WornAccessory*>>{{"watch_left", &watchL}, {"watch_right", &watchR}, {"watch_left_square", &watchSq}}) {
        const Vec3 dc = centroid(*w->assembly.part("dial")), cc = centroid(*w->assembly.part("crown"));
        Vec3 e3 = cc - dc; e3.y = 0.0f; e3 = glm::normalize(e3);
        const Vec3 e12 = glm::normalize(glm::cross(Y, e3));
        render(name + "_top", look(dc, Y, e12, 0.035f), &B, {w});
        render(name + "_front", look(dc - Y * 0.01f, Z, Y, 0.04f), &B, {w});
        // Strap loop along the forearm, body hidden (continuity and buckle).
        render(name + "_strap_loop", look(dc - Y * 0.02f, glm::normalize(Vec3(dc.x > 0 ? 1.0f : -1.0f, 0.0f, 0.0f)), Y, 0.04f), nullptr, {w}, {false, false});
    }
    // ---- rings ----
    for (size_t i = 0; i < rings.size(); ++i) {
        const std::string style = ringStyleKey(static_cast<RingStyle>(i));
        const Vec3 c = rings[i].assembly.bindPoint("ring_centre"), ax = rings[i].assembly.bindPoint("ring_axis");
        render("ring_left_" + style + "_top", look(c, Y, -Z, 0.03f), &B, {&rings[i]});
        render("ring_left_" + style + "_side", look(c, Z, Y, 0.03f), &B, {&rings[i]});
        render("ring_left_" + style + "_bore", look(c, -ax, Y, 0.016f), nullptr, {&rings[i]}, {false, true});
    }
    render("ring_right_plain_top", look(ringR.assembly.bindPoint("ring_centre"), Y, -Z, 0.03f), &B, {&ringR});
    // ---- bangles (and the same-wrist stack with the watch, after layering resolution) ----
    {
        const WornAccessory bangleL = build(AccessoryDefinition::make(K::Bangle, S::Left));
        const Vec3 bc = bangleL.assembly.bindPoint("centre"), bax = bangleL.assembly.bindPoint("axis");
        render("bangle_left_top", look(bc, Y, -Z, 0.06f), &B, {&bangleL});
        render("bangle_left_front", look(bc, Z, Y, 0.06f), &B, {&bangleL});
        render("bangle_left_along_arm", look(bc, bax, Y, 0.06f), &B, {&bangleL});
        const std::vector<WornAccessory> stack = AccessoryLayering::buildOutfit({AccessoryDefinition::make(K::Wristwatch, S::Left), AccessoryDefinition::make(K::Bangle, S::Left)}, B, body.rig);
        render("watch_and_bangle_left_top", look(bc - bax * 0.01f, Y, -Z, 0.07f), &B, {&stack[0], &stack[1]});
        render("watch_and_bangle_left_front", look(bc - bax * 0.01f, Z, Y, 0.07f), &B, {&stack[0], &stack[1]});
    }
    // ---- necklaces ----
    const Vec3 nc(0.0f, 1.39f, 0.03f);
    render("necklace_front", look(nc, Z, Y, 0.13f), &B, {&neck});
    render("necklace_left", look(nc, X, Y, 0.13f), &B, {&neck});
    render("necklace_top", look(nc, Y, -Z, 0.13f), &B, {&neck});
    render("necklace_beaded_front", look(nc, Z, Y, 0.13f), &B, {&beads});
    // ---- cap ----
    const Vec3 cc(0.0f, 1.66f, 0.02f);
    render("cap_front", look(cc, Z, Y, 0.13f), &B, {&cap});
    render("cap_left", look(cc, X, Y, 0.13f), &B, {&cap});
    render("cap_back", look(cc, -Z, Y, 0.13f), &B, {&cap});
    render("cap_top", look(cc, Y, -Z, 0.13f), &B, {&cap});
    // ---- combined head accessories (shows the spectacles / cap interference) ----
    render("combined_head_front", look(Vec3(0.0f, 1.55f, 0.04f), Z, Y, 0.20f), &B, {&specs, &cap, &neck});
    render("combined_head_left", look(Vec3(0.0f, 1.55f, 0.04f), X, Y, 0.20f), &B, {&specs, &cap, &neck});
    render("combined_head_left_closeup", look(Vec3(0.0f, 1.62f, 0.0f), X, Y, 0.06f), &B, {&specs, &cap});

    // ---- motion: one frame per clip, 40 % into the clip, all five accessories ----
    const std::string dir = CLO3D_ASSET_DIR "/motions/zdecn";
    for (const std::string& file : SmplMotionClip::listClips(dir)) {
        auto loaded = SmplMotionClip::load(dir + "/" + file, SmplMotionClip::displayName(file), body.rig.restJoints);
        CLO3D_CHECK(loaded.ok);
        std::vector<WornAccessory> worn = {specs, watchL, ringR, neck, cap};
        MotionController motion;
        motion.initialize(B, body.rig);
        const int idx = motion.addClip(loaded.clip);
        motion.setCrossfadeSeconds(0.5f);
        motion.setClipIndex(idx);
        motion.setPlaying(true);
        GarmentMesh skinned = B;
        const float dt = 1.0f / 60.0f;
        const int frames = static_cast<int>((0.5f + 0.4f * loaded.clip.clip.durationSeconds()) / dt);
        for (int f = 0; f < frames; ++f) {
            motion.advance(dt);
            motion.deformMesh(B, skinned);
            for (WornAccessory& w : worn) w.update(motion.evaluation(), skinned.vertices, dt);
        }
        const PoseEvaluation& e = motion.evaluation();
        const Vec3 neckJ = e.jointPositions[kNeck];
        std::string key = file.substr(6, file.size() - 6 - 11);
        std::vector<const WornAccessory*> ptr;
        for (const WornAccessory& w : worn) ptr.push_back(&w);
        render("motion_" + key + "_upper_body", look(neckJ + Vec3(0.0f, 0.0f, 0.0f), Z, Y, 0.45f), &skinned, ptr);
        render("motion_" + key + "_head", look(e.jointPositions[kHead] + Vec3(0.0f, 0.08f, 0.0f), glm::normalize(Z + X * 0.6f), Y, 0.16f), &skinned, ptr);
    }
    std::printf("accessory_preview: %d images\n", written);
    return 0;
}
