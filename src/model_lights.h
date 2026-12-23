#pragma once

#include "live_light_release.h"

#include <cstddef>
#include <cstdint>

constexpr float kModelLightCellScale = 0.05f;
constexpr float kModelLightRangeMin = 1.0f;
constexpr float kModelLightRangeMax = 40.0f;
constexpr float kModelLightIntensityMax = 4.0f;

struct ModelLightPoint
{
    float position[3] = {};
    float color[3] = {};
    float attenuation[3] = {};
};

struct ModelLightRecord
{
    uintptr_t scene;
    uint32_t frameStamp;
    uint32_t type;
    float position[3];
    float viewPosition[3];
    float direction[3];
    float ambient[3];
    float color[3];
    float specular[3];
    float attenuation[3];
    uint32_t enabled;
    uintptr_t previousLink;
    uintptr_t next;
};

static_assert(sizeof(ModelLightRecord) == 0x6C, "client point light is 0x6C bytes");
static_assert(offsetof(ModelLightRecord, frameStamp) == 0x4, "frame stamp follows the scene");
static_assert(offsetof(ModelLightRecord, position) == 0xC, "world position");
static_assert(offsetof(ModelLightRecord, viewPosition) == 0x18, "view position");
static_assert(offsetof(ModelLightRecord, color) == 0x3C, "diffuse colour");
static_assert(offsetof(ModelLightRecord, attenuation) == 0x54, "attenuation");
static_assert(offsetof(ModelLightRecord, enabled) == 0x60, "enabled flag");
static_assert(offsetof(ModelLightRecord, previousLink) == 0x64, "previous link");
static_assert(offsetof(ModelLightRecord, next) == 0x68, "next link");

struct ModelLightPool
{
    ModelLightRecord records[kMaxLocalPointLights] = {};
    uint32_t count = 0;
    uintptr_t scene = 0;
    uintptr_t buckets = 0;
};

using ModelLightRegisterFn = bool (*)(ModelLightRecord* record);
using ModelLightRemoveFn = void (*)(ModelLightRecord* record);

int32_t ModelLightBucket(float x, float y);

uint32_t CollectModelLightPoints(const LocalPointLight* lights, uint32_t lightCount, uint32_t mapLightCount,
                                 const float camera[3], float range, float intensity, ModelLightPoint* out,
                                 uint32_t outCap);

uint32_t FillModelLightPool(ModelLightPool& pool, const ModelLightPoint* points, uint32_t pointCount, uintptr_t scene,
                            uintptr_t buckets, uint32_t frameStamp, ModelLightRegisterFn registerLight);

void ReleaseModelLightPool(ModelLightPool& pool, uintptr_t scene, uintptr_t buckets, ModelLightRemoveFn remove);

uint32_t PublishModelLightPoints(ModelLightPool& pool, bool enabled, const ModelLightPoint* points,
                                 uint32_t pointCount, uintptr_t scene, uintptr_t buckets, uint32_t frameStamp,
                                 ModelLightRegisterFn registerLight, ModelLightRemoveFn remove);

void ReleaseHeldModelLights();
void PublishSeatedModelLights(const LocalLightInputs& lights, const float camera[3], bool modelLights, float intensity,
                              float range);
