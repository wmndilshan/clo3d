#pragma once
// Footwear state of the desktop application. Independent of SimulationSession's garment state: it owns its own body collider,
// its own sock simulation and its own background job, so selecting footwear never re-fits a garment and no garment setting or
// collider changes because of footwear. Each frame it reads the avatar's current pose and skinned mesh.
//
//   Rigid and hybrid footwear: skinned from the pose every frame. There is nothing to simulate.
//   Socks: fitted in the bind pose on the worker, then placed in the current pose by their skin reference. Simulate runs the
//   cloth; while paused the sock is shown following the skin, and resuming continues the cloth from that state.
#include "cpp/avatar/MotionController.h"
#include "cpp/footwear/FootwearContact.h"
#include "cpp/footwear/FootwearSerializer.h"
#include "cpp/rendering/FootwearRenderer.h"
#include <chrono>

namespace clo3d::ui {

class FootwearSession {
public:
    struct Display {
        bool showLeft = true, showRight = true, wireframe = false, showCollision = false, showMeasurements = false, showSole = true;
    };

    bool initialize(const CharacterAsset& body) {
        body_ = &body;
        rigFeet_[0] = FootMeasurer::measure(body.renderMesh, body.rig, FootSide::Left);
        rigFeet_[1] = FootMeasurer::measure(body.renderMesh, body.rig, FootSide::Right);
        return buildBodyCollider(collider_, body, true);
    }

    // ---- selection ------------------------------------------------------------------------------------------------
    FootwearDefinition& definition() { return definition_; }
    const FootwearDefinition& definition() const { return definition_; }

    // Applies a definition: the construction runs in the background and replaces the current footwear when ready.
    void apply(const FootwearDefinition& def) {
        definition_ = def;
        display_.showLeft = def.showLeft;
        display_.showRight = def.showRight;
        if (!body_) return;
        if (!def.hasRigid() && !def.hasSock()) {
            job_.cancel(); if (job_.pending()) job_.acknowledge();
            build_ = FootwearBuild{};
            build_.definition = def;
            simulating_ = false;
            sockReady_ = false;
            pendingClear_ = true;
            ++contactRevision_;
            surfacesValid_ = false;
            if (garmentContact_) { garmentContact_->surfaces = {nullptr, nullptr}; garmentContact_->extraOutside = nullptr; }
            status_ = "No footwear";
            return;
        }
        job_.start(def, *body_);
        status_ = "Preparing footwear in the background";
    }
    void select(FootwearKind kind, SockStyle sock) { apply(FootwearDefinition::make(kind, sock)); }
    void cancelBuild() { job_.requestCancel(); }
    bool busy() const { return job_.busy(); }
    void setJobTestHook(FootwearBuildJob::TestHook hook) { job_.setTestHook(std::move(hook)); }
    float progress() const { return job_.progress(); }
    std::string phase() const { return job_.phase(); }
    const std::string& status() const { return status_; }

    // ---- simulation controls (socks) ---------------------------------------------------------------------------------
    bool hasSock() const { return sockReady_; }
    bool simulating() const { return simulating_; }
    void setAccurate(bool accurate) { accurate_ = accurate; if (sockReady_) sim_.setSubsteps(accurate ? 8 : 4); }
    bool accurate() const { return accurate_; }
    void simulate(const MotionController& motion, const GarmentMesh& body) {
        if (!sockReady_ || simulating_) return;
        // Continue the cloth from the displayed state, with the collider at the current pose and no velocity.
        collider_.update(body.vertices);
        collider_.snapToCurrent();
        const std::vector<Vec3>& shown = displayMesh_.vertices;
        auto& solver = sim_.solver();
        for (size_t i = 0; i < solver.positions.size() && i < shown.size(); ++i) {
            solver.positions[i] = shown[i];
            solver.prevPositions[i] = shown[i];
            solver.velocities[i] = Vec3(0.0f);
        }
        (void)motion;
        simulating_ = true;
    }
    void pause() { simulating_ = false; }
    // Back to the fitted state, following the current pose.
    void resetSock(const MotionController& motion) { simulating_ = false; poseSockDisplay(motion); }
    void refit() { apply(definition_); }

    // ---- per frame ---------------------------------------------------------------------------------------------------
    void advance(float dt, MotionController& motion, const GarmentMesh& body) {
        job_.collect();
        poll(motion, body);
        const auto t0 = std::chrono::steady_clock::now();
        poseFootwear(motion);
        poseMs_ = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t0).count();
        const PoseEvaluation& eval = motion.evaluation();
        if (sockReady_) {
            if (simulating_) {
                collider_.update(body.vertices);
                const ClothFrameMetrics m = sim_.step(dt, (++frame_ % 15) == 0);
                lastStepMs_ = static_cast<float>(m.stepMilliseconds);
                if (!m.finite) { simulating_ = false; status_ = "Sock simulation produced non-finite positions; paused"; }
                if (m.penetration.particles > 0) lastClothMetrics_ = m;
                displayMesh_ = sim_.renderMesh();
            } else {
                poseSockDisplay(motion);
            }
        }
        updateMarkers(motion, body);
    }

    // Keeps a garment simulation in contact with the footwear (and any sock). GarmentSimulation installs its own hook whenever it is set up again, which
    // removes this one, so the session checks every frame. Without footwear the hook does nothing at all.
    void attachGarment(XPBDClothSolver& solver, MotionController& motion) {
        if (!collideGarments_ || !garmentContact_) return;
        if (!contactForGarments() || FootwearClothContact::installed(solver)) return;
        garmentContact_->refresh = [this, &motion]() { refreshSurfaces(motion); };
        FootwearClothContact::install(solver, garmentContact_);
    }
    bool& collideGarments() { return collideGarments_; }
    // For a garment fit on a worker (SimulationSession::setFitContact): the same contact on copies of the shoes and the sock, posed as the avatar in
    // `fitting`. Nothing in it refers to this session. Empty without footwear in contact.
    std::function<void(XPBDClothSolver&)> fitContact(const MotionController& fitting) const {
        if (!contactForGarments()) return {};
        struct Snapshot {
            FootwearAssembly assembly;
            std::array<FootwearContactSurfaces, 2> surfaces;
            DeformableBodyCollider sock;
            FootwearClothContact::State state;
        };
        auto s = std::make_shared<Snapshot>();
        s->state.thickness = garmentContact_->thickness;
        s->state.friction = garmentContact_->friction;
        s->state.nearMargin = garmentContact_->nearMargin;
        if (garmentContact_->surfaces[0]) {
            s->assembly = build_.assembly;
            poseAssembly(s->assembly, fitting);
            for (FootSide side : kFootSides) {
                const size_t i = static_cast<size_t>(side);
                s->surfaces[i].build(s->assembly.foot(side));
                s->surfaces[i].update(s->assembly.foot(side));
                s->surfaces[i].snap();
                s->state.surfaces[i] = &s->surfaces[i];
            }
        }
        if (garmentContact_->extraOutside) {
            s->sock = *sockSurface_;   // in the pose the live contact has it in
            s->state.extraOutside = &s->sock;
        }
        return [s](XPBDClothSolver& solver) { FootwearClothContact::install(solver, std::shared_ptr<FootwearClothContact::State>(s, &s->state)); };
    }
    // Changes whenever fitContact() would return something else for the same pose.
    uint64_t contactRevision() const { return contactForGarments() ? contactRevision_ : 0; }
    size_t jobWorkers() const { return job_.workers(); }
    const FootwearContactStats* garmentContactStats() const { return garmentContact_ ? &garmentContact_->stats : nullptr; }

    FootwearDrawState drawState() const {
        FootwearDrawState s;
        s.definition = &definition_;   // the working definition: appearance edits apply without a rebuild
        s.assembly = build_.assembly.ok && build_.definition.hasRigid() ? &build_.assembly : nullptr;
        s.sock = sockReady_ ? build_.sock.get() : nullptr;
        s.sockCloth = sockReady_ ? &displayMesh_ : nullptr;
        s.showLeft = display_.showLeft;
        s.showRight = display_.showRight;
        s.wireframe = display_.wireframe;
        s.showSole = display_.showSole;
        s.collisionMarkers = display_.showCollision ? &collisionMarkers_ : nullptr;
        s.measureMarkers = display_.showMeasurements ? &measureMarkers_ : nullptr;
        return s;
    }

    // Height of the floor under the footwear (0 without footwear). Socks lower it by their own thickness.
    float groundY() const {
        if (build_.definition.hasRigid() && build_.assembly.ok) return build_.assembly.groundY;
        if (sockReady_) return -(build_.definition.sockFit.clearance + 0.001f);
        return 0.0f;
    }

    Display& display() { return display_; }
    const FootwearBuild& build() const { return build_; }
    const FootMeasurements& measuredFoot(FootSide s) const { return rigFeet_[static_cast<size_t>(s)]; }
    const FootwearFootMetrics& liveMetrics(FootSide s) const { return liveMetrics_[static_cast<size_t>(s)]; }
    const ClothFrameMetrics& lastClothMetrics() const { return lastClothMetrics_; }
    float lastStepMs() const { return lastStepMs_; }
    float poseMs() const { return poseMs_; }

    bool saveDefinition(const std::string& path, std::string& msg) const {
        if (!FootwearSerializer::save(definition_, path, msg)) return false;
        msg = "Saved " + path;
        return true;
    }
    bool loadDefinition(const std::string& path, std::string& msg) {
        FootwearDefinition d;
        if (!FootwearSerializer::load(path, d, msg)) return false;
        apply(d);
        msg = "Loaded " + path;
        return true;
    }
    // Applies the footwear stored in an outfit file. A file without footwear (every older outfit) leaves the current footwear alone and is not an error;
    // an invalid footwear entry is reported and the current footwear stays.
    bool applyFromOutfit(const std::string& outfitPath, std::string& msg) {
        FootwearDefinition d;
        bool has = false;
        if (!FootwearSerializer::loadFromOutfit(outfitPath, d, has, msg)) return false;
        if (has) { apply(d); msg = "Footwear from " + outfitPath + ": " + d.name; }
        return true;
    }
    bool embedInOutfit(const std::string& outfitPath, std::string& msg) const {
        if (!FootwearSerializer::embedInOutfit(definition_, outfitPath, msg)) return false;
        msg = "Footwear added to " + outfitPath;
        return true;
    }

private:
    bool contactForGarments() const { return collideGarments_ && garmentContact_ && (garmentContact_->surfaces[0] != nullptr || garmentContact_->extraOutside != nullptr); }
    void poll(MotionController& motion, const GarmentMesh& body) {
        if (pendingClear_) { motion.clearJointOverlay(); pendingClear_ = false; }
        using S = FootwearBuildJob::State;
        const S st = job_.state();
        if (st == S::Ready) {
            FootwearBuild b;
            if (!job_.take(b)) return;
            install(std::move(b), motion, body);
        } else if (st == S::Failed || st == S::Cancelled) {
            const std::string err = job_.acknowledge();
            status_ = st == S::Cancelled ? "Footwear build cancelled" : "Footwear: " + err;
        }
    }

    void install(FootwearBuild&& b, MotionController& motion, const GarmentMesh& body) {
        build_ = std::move(b);
        simulating_ = false;
        sockReady_ = false;
        queries_ = {};
        queriesValid_ = false;
        // The pose this footwear was built for: applied to the avatar through the opt-in overlay, off for everything else.
        applyOverlay(motion);
        rebuildContact(motion);
        if (build_.fittedSock) {
            collider_.update(body.vertices);
            collider_.snapToCurrent();
            sim_.copyStateFrom(*build_.fittedSock, collider_);
            SockRetention::install(sim_, collider_, build_.sock->retention, build_.sock->sim.thickness);
            if (build_.definition.hasRigid()) installSockContact(body);
            sim_.setSubsteps(accurate_ ? 8 : 4);
            sockSurface_ = std::make_unique<DeformableBodyCollider>();
            GarmentMesh m = build_.fittedSock->renderMesh();
            m.indices = build_.sock->sewn.flatMesh.indices;
            m.computeNormals();
            if (sockSurface_->build(m)) { garmentContact_->extraOutside = sockSurface_.get(); }
            fittedPositions_ = build_.fittedSock->solver().positions;
            displayMesh_ = build_.fittedSock->renderMesh();
            build_.fittedSock.reset();
            build_.sockCollider.reset();
            sockReady_ = true;
            poseSockDisplay(motion);
        }
        char buf[200];
        std::snprintf(buf, sizeof buf, "%s ready: geometry %.0f ms, sock pattern %.0f ms, sock fit %.0f ms",
                      build_.definition.name.c_str(), build_.rigidMilliseconds, build_.sockBuildMilliseconds, build_.sockFitMilliseconds);
        status_ = buf;
        const FootwearPoseAdaptation& ad = build_.assembly.adaptation;
        std::printf("FOOTWEAR ready kind=%s ok=%d pose_foot=%d adaptation=%d ankle_deg=%.1f/%.1f overlay=%d\n", footwearKindKey(build_.definition.kind), build_.assembly.ok ? 1 : 0,
                    build_.definition.poseFoot ? 1 : 0, ad.active ? 1 : 0, glm::degrees(ad.angle[0]), glm::degrees(ad.angle[1]), motion.jointOverlayActive() ? 1 : 0);
        std::fflush(stdout);
    }

    void applyOverlay(MotionController& motion) {
        const FootwearPoseAdaptation& a = build_.assembly.adaptation;
        if (a.active && build_.definition.poseFoot) motion.setJointOverlay(a.overlay());
        else motion.clearJointOverlay();
    }

    void poseFootwear(MotionController& motion) {
        if (!build_.assembly.ok) return;
        const uint64_t rev = motion.poseRevision();
        if (rev == posedRevision_) return;
        posedRevision_ = rev;
        poseAssembly(build_.assembly, motion);
    }
    void poseAssembly(FootwearAssembly& assembly, const MotionController& motion) const {
        const FootwearPoseAdaptation& a = assembly.adaptation;
        if (a.active && !build_.definition.poseFoot) {
            // The mismatch view: the avatar's foot stays flat, the shoe keeps the shape it was built with.
            const SkeletonPose composed = a.compose(motion.currentPose());
            PoseEvaluation e;
            evaluatePose(motion.rig().restJoints, composed, e);
            assembly.pose(e, composed, motion.rig());
        } else if (motion.poseCorrectives()) {
            assembly.pose(motion.evaluation(), motion.currentPose(), motion.rig());
        } else {
            assembly.pose(motion.evaluation());
        }
    }

    // Called from inside a garment's first substep of a frame: the footwear for this frame's end pose, so contact does not lag a frame behind the body.
    void refreshSurfaces(MotionController& motion) {
        poseFootwear(motion);
        if (!surfacesValid_) return;
        for (FootSide s : kFootSides) surfaces_[static_cast<size_t>(s)].update(build_.assembly.foot(s));
    }

    void rebuildContact(MotionController& motion) {
        ++contactRevision_;
        surfacesValid_ = false;
        if (!garmentContact_) garmentContact_ = std::make_shared<FootwearClothContact::State>();
        garmentContact_->surfaces = {nullptr, nullptr};
        garmentContact_->extraOutside = nullptr;
        garmentContact_->thickness = 0.003f;
        if (!build_.definition.hasRigid() || !build_.assembly.ok) return;
        posedRevision_ = UINT64_MAX;
        poseFootwear(motion);
        for (FootSide s : kFootSides) {
            FootwearContactSurfaces& surf = surfaces_[static_cast<size_t>(s)];
            surf.build(build_.assembly.foot(s));
            surf.update(build_.assembly.foot(s));
            surf.snap();
            garmentContact_->surfaces[static_cast<size_t>(s)] = &surf;
        }
        surfacesValid_ = true;
    }

    void installSockContact(const GarmentMesh& body) {
        sockContact_ = std::make_shared<FootwearClothContact::State>();
        sockContact_->surfaces = {&surfaces_[0], &surfaces_[1]};
        sockContact_->outside = false;
        sockContact_->footbed = true;
        sockContact_->thickness = 0.001f;
        for (FootSide s : kFootSides) {
            const size_t i = static_cast<size_t>(s);
            sockContact_->contained[i] = particlesInsideShell(build_.assembly.foot(s), build_.fittedSock->solver().positions, build_.sock->sewn.vertexPanel, i, body, body_->rig);
        }
        FootwearClothContact::install(sim_.solver(), sockContact_);
    }

    void poseSockDisplay(const MotionController& motion) {
        const PoseEvaluation& eval = motion.evaluation();
        displayMesh_.vertices.resize(fittedPositions_.size());
        const auto& skin = build_.sock->skin;
        for (size_t i = 0; i < fittedPositions_.size(); ++i) displayMesh_.vertices[i] = skinPoint(eval, skin[i], fittedPositions_[i]);
        displayMesh_.computeNormals();
    }

    void updateMarkers(const MotionController& motion, const GarmentMesh& body) {
        const bool rigid = build_.definition.hasRigid() && build_.assembly.ok;
        if (display_.showMeasurements) {
            measureMarkers_.clear();
            const PoseEvaluation& eval = motion.evaluation();
            for (const FootMeasurements& m : rigFeet_) {
                const SkinInfluences rear = FootwearAttachment::segmented(m, 0.0f);
                const SkinInfluences fore = FootwearAttachment::segmented(m, m.length);
                measureMarkers_.push_back(skinPoint(eval, rear, m.frame.toWorld(Vec3(0.0f))));
                measureMarkers_.push_back(skinPoint(eval, fore, m.frame.toWorld(Vec3(m.toeTipLocal.x, 0.0f, m.length))));
                measureMarkers_.push_back(skinPoint(eval, fore, m.frame.toWorld(m.toePostLocal)));
                measureMarkers_.push_back(eval.jointPositions[m.ankleJoint]);
                measureMarkers_.push_back(eval.jointPositions[m.footJoint]);
                for (float s : {-1.0f, 1.0f}) {
                    const FootStation st = m.stationAt(m.ballLocal.z);
                    measureMarkers_.push_back(skinPoint(eval, fore, m.frame.toWorld(Vec3(s > 0.0f ? st.maxX : st.minX, 0.5f * (st.topY + st.bottomY), m.ballLocal.z))));
                }
            }
        }
        if (!display_.showCollision) return;
        collisionMarkers_.clear();
        if (rigid) {
            if (!queriesValid_) {
                for (FootSide s : kFootSides) FootwearCollision::buildQuery(queries_[static_cast<size_t>(s)], build_.assembly.foot(s), body_->renderMesh, body_->rig);
                queriesValid_ = true;
            }
            for (FootSide s : kFootSides) {
                const size_t i = static_cast<size_t>(s);
                const FootwearFootBuild& f = build_.assembly.foot(s);
                liveMetrics_[i] = FootwearCollision::measure(queries_[i], f, body.vertices, body_->rig, motion.evaluation());
                for (const FootwearPart& p : f.parts) {
                    if (p.renderOnly() || p.region == FootwearRegion::ToePost) continue;
                    for (const Vec3& v : p.posed.vertices) {
                        const BodyContact c = queries_[i].leg.closest(v);
                        if (c.found && c.signedDistance < 0.0f) collisionMarkers_.push_back(v);
                    }
                }
            }
        }
        if (sockReady_) {
            for (const Vec3& v : displayMesh_.vertices) {
                const BodyContact c = collider_.closest(v);
                if (c.found && c.signedDistance < 0.0f) collisionMarkers_.push_back(v);
            }
        }
    }

    const CharacterAsset* body_ = nullptr;
    std::array<FootMeasurements, 2> rigFeet_;
    FootwearDefinition definition_;
    FootwearBuild build_;
    FootwearBuildJob job_;
    DeformableBodyCollider collider_;
    GarmentSimulation sim_;
    std::vector<Vec3> fittedPositions_;
    GarmentMesh displayMesh_;
    bool sockReady_ = false, simulating_ = false, accurate_ = false;
    uint64_t frame_ = 0;
    float lastStepMs_ = 0.0f, poseMs_ = 0.0f;
    ClothFrameMetrics lastClothMetrics_;
    Display display_;
    std::string status_ = "No footwear";
    std::array<FootwearCollision::FootQuery, 2> queries_;
    bool queriesValid_ = false;
    std::array<FootwearFootMetrics, 2> liveMetrics_;
    std::vector<Vec3> collisionMarkers_, measureMarkers_;
    std::array<FootwearContactSurfaces, 2> surfaces_;
    bool surfacesValid_ = false, collideGarments_ = true, pendingClear_ = false;
    std::shared_ptr<FootwearClothContact::State> garmentContact_, sockContact_;
    std::unique_ptr<DeformableBodyCollider> sockSurface_;
    uint64_t posedRevision_ = UINT64_MAX;
    uint64_t contactRevision_ = 0;
};

} // namespace clo3d::ui
