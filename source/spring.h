#pragma once
#include <cmath>

struct Spring {
    float x = 0, v = 0, to = 0;
    Spring(float start = 0) : x(start), to(start) {}
    bool step(float dt, float k, float c) {
        if (x == to && v == 0) return false;
        for (float t = dt; t > 0; t -= 1.f / 240) {
            float h = t < 1.f / 240 ? t : 1.f / 240;
            v += (k * (to - x) - c * v) * h;
            x += v * h;
        }
        if (std::fabs(to - x) < .002f && std::fabs(v) < .02f) { x = to; v = 0; }
        return true;
    }
};
