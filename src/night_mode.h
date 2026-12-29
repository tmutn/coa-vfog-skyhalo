#pragma once

#include <cmath>
#include <cstdint>

constexpr float kNightAmbientScale = 0.40f;
constexpr float kNightDirectScale = 0.15f;

inline bool BodiesBelowGround(float sunZ, float moonZ)
{
    return std::isfinite(sunZ) && std::isfinite(moonZ) && sunZ < 0.0f && moonZ < 0.0f;
}

constexpr float kNightBandTop = 2.083778f;

inline float NightWeight(float sunZ, float moonZ)
{
    if (!std::isfinite(sunZ) || !std::isfinite(moonZ))
        return 0.0f;
    if (sunZ < 0.0f && moonZ < 0.0f)
        return 1.0f;
    const float raised = sunZ > moonZ ? sunZ : moonZ;
    if (raised >= kNightBandTop)
        return 0.0f;
    if (!(raised > 0.0f))
        return 1.0f;
    const float along = 1.0f - raised / kNightBandTop;
    return along * along * (3.0f - 2.0f * along);
}

inline float NightAmbientFactor(float weight)
{
    return 1.0f - 0.60f * weight;
}

inline float NightDirectFactor(float weight)
{
    return 1.0f - 0.85f * weight;
}

inline int ScaleNightChannel(int value, float scale)
{
    const int scaled = static_cast<int>(std::lround(value * scale));
    if (scaled < 0)
        return 0;
    if (scaled > 255)
        return 255;
    return scaled;
}

inline uint32_t ScaleNightColour(uint32_t argb, float scale)
{
    const uint32_t alpha = argb & 0xFF000000u;
    const int red = ScaleNightChannel(static_cast<int>((argb >> 16) & 0xFF), scale);
    const int green = ScaleNightChannel(static_cast<int>((argb >> 8) & 0xFF), scale);
    const int blue = ScaleNightChannel(static_cast<int>(argb & 0xFF), scale);
    return alpha | (static_cast<uint32_t>(red) << 16) | (static_cast<uint32_t>(green) << 8) |
           static_cast<uint32_t>(blue);
}
