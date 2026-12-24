#pragma once

#include "map_lights.h"

#include <cstdint>

constexpr int kTerrainPointLightSlots = 3;
constexpr float kGroundTintCeiling = 0.22f;

struct TerrainPointSlot
{
    float position[4];
    float color[4];
    float attenuation[4];
};

static_assert(sizeof(TerrainPointSlot) == 0x30, "terrain point light slot is 48 bytes");

struct TerrainSlotFill
{
    bool wrote;
    bool needsPointLightShader;
};

TerrainSlotFill FillTerrainPointSlots(TerrainPointSlot slots[kTerrainPointLightSlots], const float chunkCenter[3],
                                      float chunkRadius, const float camera[3], int mapId, float tint,
                                      const MapLight* lights, uint32_t lightCount);

bool InstallGroundTintHooks();
