#include "ios_animations.hpp"
#include <algorithm>
#include <cmath>

namespace ios_anim {

static constexpr float kPi = 3.14159265358979323846f;

void SpringFloat::Update(float dt) {
    if (dt <= 0.0f) return;
    dt = std::min(dt, 0.05f);

    float omega = (2.0f * kPi) / std::max(response, 0.01f);
    float stiffness = omega * omega;
    float damping = 2.0f * dampingFraction * omega;

    // Sub-step for rock-solid stability
    constexpr int kSubSteps = 4;
    float subDt = dt / kSubSteps;
    for (int i = 0; i < kSubSteps; ++i) {
        float force = (target - value) * stiffness;
        float accel = force - velocity * damping;
        velocity += accel * subDt;
        value += velocity * subDt;
    }

    if (std::abs(target - value) < 0.0005f && std::abs(velocity) < 0.0005f) {
        value = target;
        velocity = 0.0f;
    }
}

float EaseOutExpo(float t) {
    t = Clamp01(t);
    return (t >= 1.0f) ? 1.0f : 1.0f - std::pow(2.0f, -10.0f * t);
}

float Clamp01(float v) {
    return std::max(0.0f, std::min(1.0f, v));
}

float Lerp(float a, float b, float t) {
    return a + (b - a) * t;
}

} // namespace ios_anim
