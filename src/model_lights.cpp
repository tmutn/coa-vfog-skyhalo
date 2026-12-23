#include "model_lights.h"

#include "engine.h"
#include "log.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace
{
constexpr uintptr_t kClientImageBase = 0x00400000;
constexpr uintptr_t kWorldM2Scene = 0x00CD754C;
constexpr uintptr_t kSceneFrameStamp = 0x14;
constexpr uintptr_t kSceneBuckets = 0x24;
constexpr uintptr_t kModelLightRegister = 0x00834C70;
constexpr uintptr_t kModelLightRemove = 0x00834AB0;
constexpr uint32_t kPointLightBucketCount = 4096;
constexpr uint32_t kNativePointLightType = 1;

struct SceneLights
{
    uintptr_t scene = 0;
    uintptr_t buckets = 0;
    uint32_t frameStamp = 0;
    bool ok = false;
};

struct CodeSpan
{
    uintptr_t address;
    const unsigned char* bytes;
    size_t size;
};

ModelLightPool g_pool;

bool Finite3(const float values[3])
{
    for (int axis = 0; axis < 3; ++axis)
        if (!std::isfinite(values[axis]))
            return false;
    return true;
}

bool Readable(uintptr_t address, size_t size)
{
    return address >= 0x10000 && (address & 3) == 0 && size <= 0xFFF00000 - address;
}

bool ClientImage()
{
    const auto* base = reinterpret_cast<const unsigned char*>(GetModuleHandleA(nullptr));
    if (reinterpret_cast<uintptr_t>(base) != kClientImageBase)
        return false;
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew < 0 || dos->e_lfanew > 0x1000)
        return false;
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    return nt->Signature == IMAGE_NT_SIGNATURE && nt->FileHeader.TimeDateStamp == engine::kClientTimestamp &&
           nt->OptionalHeader.Magic == IMAGE_NT_OPTIONAL_HDR32_MAGIC;
}

bool SpanMatches(const CodeSpan& span)
{
    return std::memcmp(reinterpret_cast<const void*>(span.address), span.bytes, span.size) == 0;
}

bool GuardedModelLightBytes()
{
    const unsigned char registration[] = {0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x0C, 0x56, 0x8B,
                                          0xF1, 0x83, 0x7E, 0x60, 0x00};
    const unsigned char removal[] = {0x8B, 0x41, 0x64, 0x33, 0xD2, 0x3B, 0xC2, 0x56,
                                     0x74, 0x05, 0x8B, 0x71, 0x68, 0x89, 0x30};
    const unsigned char walk[] = {0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x20, 0x53, 0x8B, 0xD9, 0x56, 0x8B, 0x73, 0x20};
    const unsigned char buckets[] = {0x8B, 0x52, 0x24};
    const unsigned char head[] = {0x8B, 0x0C, 0x8A};
    const unsigned char stamp[] = {0x8B, 0x41, 0x04, 0x8B, 0x55, 0xFC, 0x3B, 0x42, 0x14};
    const unsigned char disable[] = {0x6A, 0x00, 0xE8, 0x9F, 0x71, 0x01, 0x00};
    const unsigned char offer[] = {0x51, 0x8B, 0xCF, 0xE8, 0x05, 0x6A, 0x01, 0x00};
    const CodeSpan spans[] = {
        {0x00834C70, registration, sizeof(registration)}, {0x00834AB0, removal, sizeof(removal)},
        {0x0081E400, walk, sizeof(walk)},                 {0x0081E526, buckets, sizeof(buckets)},
        {0x0081E530, head, sizeof(head)},                 {0x0081E53F, stamp, sizeof(stamp)},
        {0x0081E54A, disable, sizeof(disable)},           {0x0081E553, offer, sizeof(offer)},
    };
    if (!ClientImage())
        return false;
    for (const CodeSpan& span : spans)
        if (!SpanMatches(span))
            return false;
    return true;
}

bool ModelLightBytesMatch()
{
    static int state = 0;
    if (state != 0)
        return state == 1;
    bool image = false;
    bool matches = false;
    __try
    {
        image = ClientImage();
        matches = image && GuardedModelLightBytes();
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        image = true;
        matches = false;
    }
    if (image && !matches)
        VF_LOG_ERROR("model lights off: the client layout does not match");
    state = matches ? 1 : 2;
    return matches;
}

SceneLights ReadSceneLights()
{
    SceneLights out;
    __try
    {
        const uintptr_t scene = *reinterpret_cast<const uintptr_t*>(kWorldM2Scene);
        if (!Readable(scene, kSceneBuckets + sizeof(uintptr_t)))
            return out;
        const uintptr_t buckets = *reinterpret_cast<const uintptr_t*>(scene + kSceneBuckets);
        if (buckets && !Readable(buckets, kPointLightBucketCount * sizeof(uintptr_t)))
            return out;
        out.scene = scene;
        out.buckets = buckets;
        out.frameStamp = *reinterpret_cast<const uint32_t*>(scene + kSceneFrameStamp);
        out.ok = true;
        return out;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return {};
    }
}

void DropLinks(ModelLightPool& pool)
{
    for (ModelLightRecord& record : pool.records)
    {
        record.previousLink = 0;
        record.next = 0;
        record.enabled = 0;
        record.scene = 0;
    }
    pool.count = 0;
    pool.scene = 0;
    pool.buckets = 0;
}

void RemoveClientLight(ModelLightRecord* record)
{
    __try
    {
        reinterpret_cast<void(__thiscall*)(ModelLightRecord*)>(kModelLightRemove)(record);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        record->previousLink = 0;
        record->next = 0;
    }
}

bool RegisterClientLight(ModelLightRecord* record)
{
    __try
    {
        reinterpret_cast<void(__thiscall*)(ModelLightRecord*)>(kModelLightRegister)(record);
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        record->previousLink = 0;
        record->next = 0;
        record->enabled = 0;
        return false;
    }
}

void NoteModelLightCount(uint32_t count, bool enabled)
{
    static uint32_t last = 0;
    static bool known = false;
    if (!enabled)
    {
        if (known && last != 0)
        {
            last = 0;
            VF_LOG_INFO("model lights: 0");
        }
        return;
    }
    if (!known || last != count)
    {
        known = true;
        last = count;
        VF_LOG_INFO("model lights: %u", count);
    }
}

int32_t ScaledCell(float coordinate)
{
    const float scaled = coordinate * kModelLightCellScale;
    if (!std::isfinite(scaled))
        return 0;
    if (scaled >= 2147483647.0f)
        return 2147483647;
    if (scaled <= -2147483648.0f)
        return static_cast<int32_t>(-2147483647 - 1);
    return static_cast<int32_t>(scaled);
}
}

int32_t ModelLightBucket(float x, float y)
{
    const int32_t cellX = ScaledCell(x) & 63;
    const int32_t cellY = ScaledCell(y) & 63;
    return (cellY << 6) + cellX;
}

uint32_t CollectModelLightPoints(const LocalPointLight* lights, uint32_t lightCount, uint32_t mapLightCount,
                                 const float camera[3], float range, float intensity, ModelLightPoint* out,
                                 uint32_t outCap)
{
    if (!lights || !out || !camera || outCap == 0 || lightCount == 0 || mapLightCount == 0)
        return 0;
    if (!(intensity > 0.0f) || !std::isfinite(intensity) || !(range > 0.0f) || !std::isfinite(range))
        return 0;
    if (!Finite3(camera))
        return 0;
    const uint32_t slice = std::min(mapLightCount, lightCount);
    const uint32_t begin = lightCount - slice;
    const double limit = static_cast<double>(range) * static_cast<double>(range);
    uint32_t written = 0;
    for (uint32_t index = begin; index < lightCount && written < outCap; ++index)
    {
        const LocalPointLight& light = lights[index];
        if (light.nativeId >= kLiveLightNativeIdFloor)
            continue;
        if (!Finite3(light.position) || !Finite3(light.color) || !Finite3(light.attenuation))
            continue;
        double distance = 0.0;
        for (int axis = 0; axis < 3; ++axis)
        {
            const double delta = static_cast<double>(light.position[axis]) - camera[axis];
            distance += delta * delta;
        }
        if (!(distance <= limit))
            continue;
        ModelLightPoint point = {};
        std::memcpy(point.position, light.position, sizeof(point.position));
        std::memcpy(point.attenuation, light.attenuation, sizeof(point.attenuation));
        bool finite = true;
        for (int axis = 0; axis < 3; ++axis)
        {
            point.color[axis] = light.color[axis] * intensity;
            finite = finite && std::isfinite(point.color[axis]);
        }
        if (!finite)
            continue;
        out[written++] = point;
    }
    return written;
}

uint32_t FillModelLightPool(ModelLightPool& pool, const ModelLightPoint* points, uint32_t pointCount, uintptr_t scene,
                            uintptr_t buckets, uint32_t frameStamp, ModelLightRegisterFn registerLight)
{
    if (!points || scene == 0)
        return 0;
    uint32_t written = 0;
    uint32_t slot = 0;
    for (uint32_t index = 0; index < pointCount; ++index)
    {
        while (slot < kMaxLocalPointLights &&
               (pool.records[slot].previousLink != 0 || pool.records[slot].next != 0))
            ++slot;
        if (slot >= kMaxLocalPointLights)
            break;
        ModelLightRecord& record = pool.records[slot++];
        record = {};
        record.scene = scene;
        record.frameStamp = frameStamp;
        record.type = kNativePointLightType;
        record.enabled = 1;
        std::memcpy(record.position, points[index].position, sizeof(record.position));
        std::memcpy(record.color, points[index].color, sizeof(record.color));
        std::memcpy(record.attenuation, points[index].attenuation, sizeof(record.attenuation));
        if (registerLight && !registerLight(&record))
            break;
        ++written;
    }
    pool.count = written;
    if (written > 0)
    {
        pool.scene = scene;
        pool.buckets = buckets;
    }
    return written;
}

void ReleaseModelLightPool(ModelLightPool& pool, uintptr_t scene, uintptr_t buckets, ModelLightRemoveFn remove)
{
    const bool samePlace = pool.scene != 0 && pool.scene == scene && pool.buckets == buckets;
    for (ModelLightRecord& record : pool.records)
    {
        const bool linked = record.previousLink != 0 || record.next != 0;
        const uintptr_t self = reinterpret_cast<uintptr_t>(&record);
        if (linked && samePlace && record.previousLink != 0 &&
            *reinterpret_cast<const uintptr_t*>(record.previousLink) == self)
        {
            if (remove)
                remove(&record);
        }
        record.previousLink = 0;
        record.next = 0;
        record.enabled = 0;
        record.scene = 0;
    }
    pool.count = 0;
    pool.scene = 0;
    pool.buckets = 0;
}

uint32_t PublishModelLightPoints(ModelLightPool& pool, bool enabled, const ModelLightPoint* points,
                                 uint32_t pointCount, uintptr_t scene, uintptr_t buckets, uint32_t frameStamp,
                                 ModelLightRegisterFn registerLight, ModelLightRemoveFn remove)
{
    ReleaseModelLightPool(pool, scene, buckets, remove);
    if (!enabled || scene == 0 || pointCount == 0 || !points)
        return 0;
    return FillModelLightPool(pool, points, pointCount, scene, buckets, frameStamp, registerLight);
}

void ReleaseHeldModelLights()
{
    if (!ModelLightBytesMatch())
    {
        DropLinks(g_pool);
        return;
    }
    const SceneLights scene = ReadSceneLights();
    __try
    {
        ReleaseModelLightPool(g_pool, scene.ok ? scene.scene : 0, scene.ok ? scene.buckets : 0, RemoveClientLight);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        DropLinks(g_pool);
    }
}

void PublishSeatedModelLights(const LocalLightInputs& lights, const float camera[3], bool modelLights, float intensity,
                              float range)
{
    if (!modelLights)
    {
        NoteModelLightCount(0, false);
        return;
    }
    if (lights.capture != LocalLightCapture::Captured || !ModelLightBytesMatch())
    {
        NoteModelLightCount(0, true);
        return;
    }
    const SceneLights scene = ReadSceneLights();
    if (!scene.ok)
    {
        NoteModelLightCount(0, true);
        return;
    }
    ModelLightPoint points[kMaxLocalPointLights];
    const uint32_t count = CollectModelLightPoints(lights.pointLights, lights.pointLightCount, lights.mapLightCount,
                                                   camera, range, intensity, points, kMaxLocalPointLights);
    const uint32_t written =
        FillModelLightPool(g_pool, points, count, scene.scene, scene.buckets, scene.frameStamp, RegisterClientLight);
    if (written > 0)
    {
        const SceneLights after = ReadSceneLights();
        if (after.ok && after.scene == scene.scene)
            g_pool.buckets = after.buckets;
    }
    NoteModelLightCount(written, true);
}
