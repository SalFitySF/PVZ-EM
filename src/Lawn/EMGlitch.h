#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace em {
// Deterministic horizontal thin-line mosaic & scanline tear parameters
// for Gold Magnet's electromagnetic interference click feedback.
struct GoldGlitch {
    static constexpr int duration = 32;
    static constexpr int sliceTop = -24;
    static constexpr int sliceBottom = 92;
    static constexpr int sliceLeft = -18;
    static constexpr int sliceRight = 98;
    static constexpr int rowHeight = 2;

    static constexpr uint32_t hash(uint32_t x) {
        x ^= x >> 16;
        x *= 0x7feb352du;
        x ^= x >> 15;
        x *= 0x846ca68bu;
        x ^= x >> 16;
        return x;
    }

    // 0 at click start, 1 at end.
    static constexpr float progress(int remaining) {
        return std::clamp(1.f - float(remaining) / float(duration), 0.f, 1.f);
    }

    // Punchy burst on click, crackling sustain, then crisp snap-back.
    static constexpr float envelope(int remaining) {
        if (remaining <= 0) return 0.f;
        float t = progress(remaining);
        if (t < 0.18f) return 1.f;
        if (t < 0.68f) return 1.f - 0.25f * ((t - 0.18f) / 0.50f);
        float u = std::clamp((t - 0.68f) / 0.32f, 0.f, 1.f);
        return 0.75f * (1.f - u * u * (3.f - 2.f * u));
    }

    // Cohesive horizontal interference patch sweeping vertically over the plant.
    static float patchWeight(int y, int remaining) {
        float t = progress(remaining);
        float center = 14.f + 46.f * t;
        float halfSpan = 42.f - 18.f * t;
        float dist = std::abs(float(y) - center);
        if (dist <= halfSpan) return 1.f;
        float tail = std::clamp(1.f - (dist - halfSpan) / 26.f, 0.f, 1.f);
        return 0.18f + 0.82f * tail * tail;
    }

    // Horizontal scanline tear offset (in pixels) for a 2px strip.
    static int rowShift(int rowIndex, int remaining, uint32_t seed, int direction) {
        float env = envelope(remaining);
        if (env <= 0.02f) return 0;
        int y = sliceTop + rowIndex * rowHeight;
        float weight = env * patchWeight(y, remaining);
        uint32_t phase = uint32_t((duration - remaining) / 2);
        uint32_t h = hash(seed ^ (phase * 0x9e3779b9u) ^ (uint32_t(rowIndex) * 0x85ebca6bu));
        if ((h & 255u) >= uint32_t(weight * 120.f)) return 0;
        int mag = 2 + int((h >> 8) % 5u);
        int sign = ((h >> 16) & 3u) == 0 ? -direction : direction;
        if (progress(remaining) > 0.35f) sign = ((h >> 16) & 1u) ? 1 : -1;
        return int(std::lround(sign * mag * (0.45f + 0.55f * env)));
    }
};
}
