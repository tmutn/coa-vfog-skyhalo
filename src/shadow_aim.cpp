#include "shadow_aim.h"

#include <cmath>
#include <cstring>

constexpr float kShadowAimLowBandSin = 0.17364818f;
constexpr float kShadowAimSteepenScale = 5.0f;
constexpr float kShadowAimSteepenCap = -1.2f;

static void SteepenShadowAim(float ray[3])
{
    ray[2] *= kShadowAimSteepenScale;
    if (ray[2] < kShadowAimSteepenCap)
        ray[2] = kShadowAimSteepenCap;
    const float length = std::sqrt(ray[0] * ray[0] + ray[1] * ray[1] + ray[2] * ray[2]);
    ray[0] /= length;
    ray[1] /= length;
    ray[2] /= length;
}

bool BodyBelowExteriorHorizon(float toLightZ)
{
    return std::isfinite(toLightZ) && toLightZ < 0.0f;
}

TerrainShadowHold AdvanceTerrainShadowHold(uint32_t flags, bool holding, bool savedOn, bool bodyBelow)
{
    TerrainShadowHold out;
    out.flags = flags;
    if (bodyBelow)
    {
        if ((flags & kTerrainShadowBit) != 0)
            savedOn = true;
        out.flags = flags & ~kTerrainShadowBit;
        out.holding = true;
        out.savedOn = savedOn;
        return out;
    }
    if (holding && savedOn)
        out.flags = flags | kTerrainShadowBit;
    out.holding = false;
    out.savedOn = false;
    return out;
}

bool ShadowAimDirection(const float client[3], const float toLight[3], bool enabled, float out[3])
{
    if (out == nullptr)
        return false;
    const bool finite = toLight != nullptr && std::isfinite(toLight[0]) && std::isfinite(toLight[1]) &&
                        std::isfinite(toLight[2]);
    float length = 0.0f;
    if (finite)
        length = std::sqrt(toLight[0] * toLight[0] + toLight[1] * toLight[1] + toLight[2] * toLight[2]);
    const bool aim = enabled && finite && length >= kShadowAimMinLength;
    if (!aim)
    {
        if (client != nullptr)
            std::memcpy(out, client, sizeof(float) * 3);
        else
        {
            out[0] = 0.0f;
            out[1] = 0.0f;
            out[2] = 0.0f;
        }
        return false;
    }
    if (BodyBelowExteriorHorizon(toLight[2]))
    {
        if (client != nullptr)
            std::memcpy(out, client, sizeof(float) * 3);
        else
        {
            out[0] = 0.0f;
            out[1] = 0.0f;
            out[2] = 0.0f;
        }
        return false;
    }
    if (toLight[2] < kShadowAimLowBandSin * length)
    {
        float ray[3] = {-toLight[0] / length, -toLight[1] / length, -toLight[2] / length};
        SteepenShadowAim(ray);
        out[0] = ray[0];
        out[1] = ray[1];
        out[2] = ray[2];
        return true;
    }
    out[0] = -toLight[0];
    out[1] = -toLight[1];
    out[2] = -toLight[2];
    return true;
}
