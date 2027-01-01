#pragma once

#include <cstdint>

constexpr float kShadowAimMinLength = 1.0e-4f;
constexpr uint32_t kTerrainShadowBit = 0x40u;

struct TerrainShadowHold
{
    uint32_t flags = 0;
    bool holding = false;
    bool savedOn = false;
};

bool BodyBelowExteriorHorizon(float toLightZ);
TerrainShadowHold AdvanceTerrainShadowHold(uint32_t flags, bool holding, bool savedOn, bool bodyBelow);
bool ShadowAimDirection(const float client[3], const float toLight[3], bool enabled, float out[3]);
