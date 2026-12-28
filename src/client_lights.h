#pragma once

#include "map_lights.h"

#include <cstdint>

constexpr uint32_t kTorchedLinkCap = 48;
constexpr float kShellClientDim = 0.25f;
static_assert(kProximityMapLights + kViewMapLights <= kTorchedLinkCap, "marked fog seats fit in the link list");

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
uint32_t GatherTorchedFileLinks(const MapLightSet& lights, const MapLightHold& hold, const float camera[3],
                                uint32_t* chosen, uint32_t capacity);
void NoteFileFogHold(const MapLightHold& hold);
float ClientNodeFogCutoff();

void TorchedFileShading(const float sourceColor[3], const float sourceAttenuation[3], float intensity, float reach,
                        float color[3], float attenuation[3]);
float ShellClientIntensity(float markedScale, bool shellSeat, bool dim);
bool FileFogShellSeat(const MapLightHold& hold, uint32_t index);

void SetClientLightClaims(const uint8_t* claimed, uint32_t count);
bool ClientLightClaimed(uint32_t index);

void SetClientLightNodes(const uintptr_t* nodes, uint32_t count);
bool ClientLightNode(uintptr_t nativeId);

void ClearClientFogCandidates();
bool NoteClientFogCandidate(const LocalPointLight& light);
uint32_t TakeClientFogCandidates(LocalPointLight* out, uint32_t capacity);

bool ClientLightPublishReady();
void NoteClientLightPublishReady(bool ready);
bool ClientLightCodeMatches();

void PublishDuskwoodClientLights();
void RefreshDuskwoodClientLights(void* scene);
void ReleaseDuskwoodClientLights(void* scene);
