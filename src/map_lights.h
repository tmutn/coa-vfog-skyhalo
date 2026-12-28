#pragma once

#include "engine.h"

#include <cstdint>
#include <string>
#include <vector>

constexpr uint32_t kMaxMapLightRecords = 1048576;
constexpr uint32_t kMaxMapLightRooms = 65536;
constexpr float kMapLightRadiusCap = 40.0f;
constexpr float kMapLightAttenuation0 = 0.0f;
constexpr float kMapLightAttenuation1 = 0.7f;
constexpr float kMapLightAttenuation2 = 0.03f;
constexpr float kMapLightIncumbentScale = 1.25f;
constexpr float kFileShellPadYards = 20.0f;
constexpr float kFileViewAdmitDegrees = 8.0f;
constexpr float kFileViewStayDegrees = 12.0f;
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
    uint32_t count = 0;
    uint32_t index[kMaxLocalPointLights] = {};
    uint32_t radiusCount = 0;
    uint32_t radiusIndex[kProximityMapLights] = {};
    uint32_t liveCount = 0;
    uintptr_t liveId[kMaxLivePointLights] = {};
};

bool LoadMapLights(const std::string& path, MapLightSet& out);
MapLightSet& GlobalMapLights();
void ResetFileSeatIndex();

float MapLightRuntimeRadius(const MapLight& light, const PointLightUpload& upload);

void SelectSharedPointLights(FrameInputs& frame, bool localLights, bool mapLights, const MapLightSet& lights,
                             const PointLightUpload& upload, MapLightHold& hold, int proximityLights,
                             float fileEqualize = 1.0f, float torchedReach = 1.0f, float mapIntensity = 1.0f);
