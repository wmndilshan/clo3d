#include "avatar/Animation.h"
#include <cstdio>
#include <cmath>

int main() {
    clo3d::AnimationClip clip(2.0f);
    clo3d::AnimationTransform a;
    clo3d::AnimationTransform b;
    b.translation = clo3d::Vec3(2.0f, 0.0f, 0.0f);
    b.rotation = glm::angleAxis(glm::half_pi<float>(), clo3d::Vec3(0.0f, 1.0f, 0.0f));
    clip.channel(0).addKeyframe(0.0f, a);
    clip.channel(0).addKeyframe(2.0f, b);

    const auto midpoint = clip.evaluate(0, 1.0f);
    if (std::abs(midpoint.translation.x - 1.0f) > 1e-5f) {
        std::fprintf(stderr, "translation interpolation failed\n");
        return 1;
    }
    const float rotationLength = glm::length(midpoint.rotation);
    if (std::abs(rotationLength - 1.0f) > 1e-5f) {
        std::fprintf(stderr, "quaternion interpolation lost normalization\n");
        return 1;
    }

    clo3d::AnimationPlayer player;
    player.setClip(&clip);
    player.setPlaying(true);
    player.setSpeed(2.0f);
    player.advance(0.75f);
    if (std::abs(player.timeSeconds() - 1.5f) > 1e-5f) {
        std::fprintf(stderr, "playback speed evaluation failed\n");
        return 1;
    }
    player.advance(0.5f);
    if (std::abs(player.timeSeconds() - 0.5f) > 1e-5f) {
        std::fprintf(stderr, "looping evaluation failed\n");
        return 1;
    }
    std::puts("PASS: quaternion animation interpolation and deterministic playback");
    return 0;
}
