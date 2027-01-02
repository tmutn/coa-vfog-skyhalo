#pragma once

#include "engine.h"

#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

constexpr uint32_t kMaxMapLightRecords = 1048576;
constexpr uint32_t kMaxMapLightRooms = 65536;
constexpr float kMapLightRadiusCap = 40.0f;
constexpr float kMapLightAttenuation0 = 0.0f;
constexpr float kMapLightAttenuation1 = 0.7f;
constexpr float kMapLightAttenuation2 = 0.03f;
constexpr float kTorchedFogChord = 20.0f;
constexpr uint32_t kMapLightTorchFlag = 2u;

struct MapLight
{
    int32_t mapId = -1;
    float position[3] = {};
    float color[3] = {};
    float attenuation[3] = {kMapLightAttenuation0, kMapLightAttenuation1, kMapLightAttenuation2};
    float radius = 0.0f;
    bool interior = false;
    bool torch = false;
};

struct MapLightRoomBox
{
    int32_t mapId = -1;
    float minCorner[3] = {};
    float maxCorner[3] = {};
};

struct MapLightSet
{
    std::vector<MapLight> lights;
    std::vector<MapLightRoomBox> rooms;
};

struct MapLightHold
{
    int mapId = -1;
};

inline float FileLampBall(float reach)
{
    const float span = std::isfinite(reach) && reach > 0.0f ? reach : 1.0f;
    return kTorchedFogChord * span;
}

bool LoadMapLights(const std::string& path, MapLightSet& out);
MapLightSet& GlobalMapLights();
void ResetFileSeatIndex();

float MapLightRuntimeRadius(const MapLight& light, const PointLightUpload& upload);

uint32_t GatherFileLinksInBall(const MapLightSet& lights, int mapId, const float camera[3], float radius,
                               uint32_t* chosen, uint32_t capacity, uint32_t* waiting);

constexpr uint32_t kMappedLightMarkerCap = 256;
constexpr float kMapLightMarkerRadius = 6.0f;

uint32_t CollectNearestMappedLights(const MapLightSet& lights, int mapId, const float camera[3], float radius,
                                    uint32_t* chosen, uint32_t capacity);

void SelectSharedPointLights(FrameInputs& frame, bool localLights, bool mapLights, const MapLightSet& lights,
                             MapLightHold& hold);
