#pragma once

#include "map_lights.h"

#include <cstdint>

constexpr float kDuskwoodMinX = -12800.0f;
constexpr float kDuskwoodMaxX = -10000.0f;
constexpr float kDuskwoodMinY = -2600.0f;
constexpr float kDuskwoodMaxY = 400.0f;
constexpr float kElwynnMinX = -10254.0f;
constexpr float kElwynnMaxX = -7939.0f;
constexpr float kElwynnMinY = -1935.0f;
constexpr float kElwynnMaxY = 1535.0f;
constexpr float kStormwindMinX = -9154.0f;
constexpr float kStormwindMaxX = -7995.0f;
constexpr float kStormwindMinY = -14.0f;
constexpr float kStormwindMaxY = 1722.0f;

constexpr uintptr_t kClientLightRegister = 0x00834C70;
constexpr uintptr_t kClientLightRemove = 0x00834AB0;
constexpr uintptr_t kClientLightGather = 0x0081E400;
constexpr uintptr_t kClientSceneReleaseSite = 0x007838EC;
constexpr uintptr_t kClientSceneRelease = 0x00823040;
constexpr uintptr_t kClientLightGatherSites[] = {
    0x00796727, 0x00798565, 0x007D0094, 0x007D0572, 0x007D50EA, 0x00831B58,
};
constexpr uint32_t kClientLightGatherSiteCount =
    sizeof(kClientLightGatherSites) / sizeof(kClientLightGatherSites[0]);

bool DuskwoodClientLamp(const MapLight& light, int mapId, const float camera[3]);

void TorchedFileShading(const float sourceColor[3], const float sourceAttenuation[3], float intensity, float reach,
                        float color[3], float attenuation[3]);

void SetClientLightClaims(const uint8_t* claimed, uint32_t count);
bool ClientLightClaimed(uint32_t index);

void SetClientLightNodes(const uintptr_t* nodes, uint32_t count);
bool ClientLightNode(uintptr_t nativeId);

bool ClientLightPublishReady();
void NoteClientLightPublishReady(bool ready);
bool ClientLightCodeMatches();

void PublishDuskwoodClientLights();
void RefreshDuskwoodClientLights(void* scene);
void ReleaseDuskwoodClientLights(void* scene);
