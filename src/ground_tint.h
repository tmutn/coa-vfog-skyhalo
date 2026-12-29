#pragma once

#include "map_lights.h"

#include <cstdint>

constexpr int kTerrainPointLightSlots = 3;
constexpr int kGroundTintSurfaceLamps = 16;
constexpr int kGroundTintLampTexels = kGroundTintSurfaceLamps * 3;
constexpr int kFloorLampSlots = 32;
constexpr int kFloorLampTexels = kFloorLampSlots * 3;
constexpr float kFloorLampWeightCap = 8.0f;
constexpr float kFloorLampDenomFloor = 1.0e-3f;
constexpr float kGroundTintCeiling = 0.22f;
constexpr float kGroundTintCameraMargin = 80.0f;
static_assert(kFloorLampTexels <= static_cast<int>(kLocalLightTextureWidth),
              "floor lamps fit the light texture");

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

struct GroundTintLamp
{
    float position[3];
    float radius;
    float color[3];
    float attenuation[3];
};

TerrainSlotFill FillTerrainPointSlots(TerrainPointSlot slots[kTerrainPointLightSlots], const float chunkCenter[3],
                                      float chunkRadius, const float camera[3], int mapId, float tint,
                                      const MapLight* lights, uint32_t lightCount);

int SelectGroundTintLamps(GroundTintLamp* out, int capacity, const float camera[3], int mapId,
                          const MapLight* lights, uint32_t lightCount);

float FloorLampWeight(float distance, const float attenuation[3]);
float FloorLampShadeReach(const GroundTintLamp* lamps, int count, const float camera[3]);
int CollectFloorLamps(GroundTintLamp* out, int capacity, const float camera[3], int mapId,
                      const MapLight* lights, uint32_t lightCount, const LocalPointLight* live,
                      uint32_t liveCount, bool groundLive, float extent, float markedScale, float reach);
void NoteFloorLampPassArmed(bool armed);
bool FloorLampPassArmed();

bool InstallGroundTintHooks();

constexpr int kLightGridCells = 64;
constexpr int kLightGridSampleCap = 544;
constexpr int kLightGridReachCells = kLightGridCells / 2 - 1;
constexpr float kGroundTintIndexCell = 64.0f;

float GroundTintReach(float extent, float cell);
void GroundTintOrigin(const float camera[3], float cell, float origin[3]);
void NotifyMapLightsReleased();

struct LightGridSample
{
    float position[3];
    float radius;
    float color[3];
};

int CollectLightGridSamples(LightGridSample* out, int capacity, const float camera[3], int mapId,
                            const MapLight* lights, uint32_t lightCount, const LocalPointLight* live,
                            uint32_t liveCount, bool groundLive, float extent, const PointLightUpload& upload);

bool FillLightGrid(float* cells, const float camera[3], float cellSize, const LightGridSample* samples,
                   int sampleCount, float poolScale, float flatness, float ceiling, float height, float origin[3]);
