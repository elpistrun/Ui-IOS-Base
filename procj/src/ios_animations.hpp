#pragma once

namespace ios_anim {

// SwiftUI-style spring: response (duration feel in seconds) & dampingFraction (0.0 = bouncy, 1.0 = critically damped)
struct SpringFloat {
    float value = 0.0f;
    float target = 0.0f;
    float velocity = 0.0f;
    float response = 0.35f;
    float dampingFraction = 0.78f;

    void Reset(float v) {
        value = v;
        target = v;
        velocity = 0.0f;
    }

    void Update(float dt);
};

struct SpringVec2 {
    SpringFloat x;
    SpringFloat y;

    void Configure(float response, float dampingFraction) {
        x.response = y.response = response;
        x.dampingFraction = y.dampingFraction = dampingFraction;
    }

    void Reset(float vx, float vy) {
        x.Reset(vx);
        y.Reset(vy);
    }

    void SetTarget(float tx, float ty) {
        x.target = tx;
        y.target = ty;
    }

    void Update(float dt) {
        x.Update(dt);
        y.Update(dt);
    }
};

float EaseOutExpo(float t);
float Clamp01(float v);
float Lerp(float a, float b, float t);

} // namespace ios_anim
