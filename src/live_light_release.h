#pragma once

#include "engine_lights.h"

constexpr float kLiveLightReleaseSeconds = 0.50f;
constexpr float kLiveLightVelocityDampSeconds = 0.25f;
constexpr float kLiveLightIncumbentScale = 1.25f;
constexpr float kLiveLightStillSpeed = 1.0f;
constexpr float kLiveLightMaxSpeed = 80.0f;
constexpr float kLiveLightMaxDt = 0.10f;
constexpr float kLiveLightMinVelocityDt = 0.005f;
constexpr float kLiveLightHueFloor = 0.02f;
constexpr float kLiveLightSplitYards = 2.0f;
constexpr uintptr_t kLiveLightNativeIdFloor = 0x10000;
constexpr uint32_t kMaxLiveLightTracks = 32;

void ResetLiveLightTracks();
void AdvanceLiveLightTracks(LocalLightInputs& live, const LiveLightWalkResult& walk, int mapId,
                            const PointLightUpload& upload, const float camera[3], double seconds);
double LiveLightClockSeconds();
