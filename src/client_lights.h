#pragma once

#include "map_lights.h"

#include <cstdint>

constexpr uint32_t kFileLinkCap = 8192;
constexpr float kFileLoadChunkYards = 100.0f / 3.0f;

inline float FileLampStayRadius(float farClip)
{
    if (!std::isfinite(farClip) || !(farClip > 0.0f))
        return 0.0f;
    return farClip + kFileLoadChunkYards;
}

constexpr uintptr_t kClientLightRegister = 0x00834C70;
constexpr uintptr_t kClientLightRemove = 0x00834AB0;
constexpr uintptr_t kClientLightGather = 0x0081E400;
constexpr uintptr_t kTerrainLightApply = 0x007A9160;
constexpr uintptr_t kTerrainLightApplySite = 0x00796753;
constexpr uint32_t kTerrainShadeSlots = 3;
constexpr uintptr_t kClientSceneReleaseSite = 0x007838EC;
constexpr uintptr_t kClientSceneRelease = 0x00823040;
constexpr uintptr_t kClientLightGatherSites[] = {
    0x00796727, 0x00798565, 0x007D0094, 0x007D0572, 0x007D50EA, 0x00831B58,
};
constexpr uint32_t kClientLightGatherSiteCount =
    sizeof(kClientLightGatherSites) / sizeof(kClientLightGatherSites[0]);

void NoteLiveFarClip(float farClip);
void BindLiveFarClipRead(float (*reader)());
bool DuskwoodClientLamp(const MapLight& light, int mapId, const float camera[3]);
float FileLampLinkScale(bool torch, float intensity, float equalize);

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
void RankTerrainBatch(void* query);

struct RankProbeLamp
{
    float position[3] = {};
    float color[3] = {};
    float attenuation[3] = {};
    uint32_t linked = 0;
    uint32_t owned = 0;
    uint32_t offered = 0;
};

struct RankProbeBatch
{
    uint32_t count = 0;
    uint32_t index[4] = {UINT32_MAX, UINT32_MAX, UINT32_MAX, UINT32_MAX};
    float centerDistanceSq[4] = {};
    float contact[4] = {};
    float radius = 0.0f;
    float fog = 0.0f;
};

void ProbeTerrainRank(const RankProbeLamp* lamps, uint32_t lampCount, const float center[3], float radius,
                      RankProbeBatch* out);
