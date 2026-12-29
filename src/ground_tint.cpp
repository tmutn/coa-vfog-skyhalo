#include "ground_tint.h"

#include "client_lights.h"
#include "config.h"
#include "log.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <unordered_map>
#include <vector>

static bool g_floorLampPassArmed = false;

void NoteFloorLampPassArmed(bool armed)
{
    g_floorLampPassArmed = armed;
}

bool FloorLampPassArmed()
{
    return g_floorLampPassArmed;
}

namespace
{
constexpr uintptr_t kTerrainSetVertexShader = 0x007D0050;
constexpr uintptr_t kTerrainVertexConstants = 0x00D250A0;
constexpr uintptr_t kTerrainPointSlots = kTerrainVertexConstants + 0x1C0;
constexpr uintptr_t kGxDevice = 0x00C5DF88;
constexpr int kTerrainConstantVectors = 0x25;
constexpr int kShaderConstantsSet = 0x118 / static_cast<int>(sizeof(void*));
constexpr unsigned char kCallRel32 = 0xE8;

constexpr uintptr_t kTerrainShaderSites[] = {0x007D2167, 0x007D235C, 0x007D25E7, 0x007D2781, 0x007D2F61, 0x007D3305};

using SetVertexShaderFn = void(__cdecl*)(void* renderChunk, int layerCount, int passArg);
using ShaderConstantsFn = void(__thiscall*)(void* device, int shaderType, int reg, const float* data, int count);

bool Finite3(const float* v)
{
    return std::isfinite(v[0]) && std::isfinite(v[1]) && std::isfinite(v[2]);
}

float Reach(const MapLight& light)
{
    if (!(light.radius > 0.0f) || !std::isfinite(light.radius))
        return 0.0f;
    return light.radius < kMapLightRadiusCap ? light.radius : kMapLightRadiusCap;
}

bool Closer(float distanceSquared, uint32_t index, float otherDistance, uint32_t otherIndex)
{
    if (distanceSquared < otherDistance)
        return true;
    if (distanceSquared > otherDistance)
        return false;
    return index < otherIndex;
}

void AttenuationOf(const MapLight& light, float out[3])
{
    const bool usable = std::isfinite(light.attenuation[0]) && std::isfinite(light.attenuation[1]) &&
                        std::isfinite(light.attenuation[2]);
    out[0] = usable ? light.attenuation[0] : kMapLightAttenuation0;
    out[1] = usable ? light.attenuation[1] : kMapLightAttenuation1;
    out[2] = usable ? light.attenuation[2] : kMapLightAttenuation2;
}

bool ColourOf(const MapLight& light, float tint, float out[3])
{
    bool any = false;
    for (int channel = 0; channel < 3; ++channel)
    {
        float value = std::isfinite(light.color[channel]) ? light.color[channel] * tint : 0.0f;
        if (value < 0.0f)
            value = 0.0f;
        if (value > kGroundTintCeiling)
            value = kGroundTintCeiling;
        out[channel] = value;
        any = any || value > 0.0f;
    }
    return any;
}

void WriteLamp(TerrainPointSlot& slot, const MapLight& light, const float camera[3], const float colour[3])
{
    slot.position[0] = light.position[0] - camera[0];
    slot.position[1] = light.position[1] - camera[1];
    slot.position[2] = light.position[2] - camera[2];
    slot.position[3] = 1.0f;
    slot.color[0] = colour[0];
    slot.color[1] = colour[1];
    slot.color[2] = colour[2];
    slot.color[3] = 0.0f;
    AttenuationOf(light, slot.attenuation);
    slot.attenuation[3] = 0.0f;
}

bool BytesAt(uintptr_t address, const unsigned char* expected, size_t count)
{
    return std::memcmp(reinterpret_cast<const void*>(address), expected, count) == 0;
}

bool TerrainShaderMatches()
{
    const unsigned char pushConstants[] = {0x68, 0xA0, 0x50, 0xD2, 0x00};
    const unsigned char subtractCamera[] = {0xD8, 0x25, 0x5C, 0x8F, 0xCD, 0x00};
    const unsigned char slotStride[] = {0x83, 0xC6, 0x30};
    const unsigned char ret[] = {0xC3};
    return BytesAt(0x007D02A2, pushConstants, sizeof(pushConstants)) &&
           BytesAt(0x007D00EC, subtractCamera, sizeof(subtractCamera)) &&
           BytesAt(0x007D0165, slotStride, sizeof(slotStride)) && BytesAt(0x007D02B3, ret, sizeof(ret));
}

bool RedirectCall(uintptr_t site, uintptr_t target)
{
    auto* bytes = reinterpret_cast<unsigned char*>(site);
    if (bytes[0] != kCallRel32)
        return false;
    const int32_t next = static_cast<int32_t>(target - (site + 5));
    DWORD old = 0;
    if (!VirtualProtect(bytes + 1, sizeof(next), PAGE_EXECUTE_READWRITE, &old))
        return false;
    std::memcpy(bytes + 1, &next, sizeof(next));
    VirtualProtect(bytes + 1, sizeof(next), old, &old);
    FlushInstructionCache(GetCurrentProcess(), bytes, 5);
    return true;
}

bool CallStillTargets(uintptr_t site, uintptr_t target)
{
    const auto* bytes = reinterpret_cast<const unsigned char*>(site);
    int32_t relative = 0;
    std::memcpy(&relative, bytes + 1, sizeof(relative));
    return bytes[0] == kCallRel32 && site + 5 + relative == target;
}

void NoteGroundTintFault()
{
    static bool logged = false;
    if (logged)
        return;
    logged = true;
    VF_LOG_ERROR("ground tint faulted and left this chunk on the client's terrain lights");
}

void UploadTerrainConstants(void* device)
{
    auto** vtable = *reinterpret_cast<void***>(device);
    auto set = reinterpret_cast<ShaderConstantsFn>(vtable[kShaderConstantsSet]);
    set(device, 0, 0, reinterpret_cast<const float*>(kTerrainVertexConstants), kTerrainConstantVectors);
}

void ClearTerrainPointLightsUnsafe()
{
    auto* slots = reinterpret_cast<TerrainPointSlot*>(kTerrainPointSlots);
    std::memset(slots, 0, sizeof(TerrainPointSlot) * static_cast<size_t>(kTerrainPointLightSlots));
    void* device = *reinterpret_cast<void**>(kGxDevice);
    if (device == nullptr)
        return;
    UploadTerrainConstants(device);
}

void GuardClearTerrainPointLights()
{
    __try
    {
        ClearTerrainPointLightsUnsafe();
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        NoteGroundTintFault();
    }
}

void ApplyGroundTint(void* chunk, int, int)
{
    const float tint = GlobalConfig().Get().groundTint;
    if (!(tint > 0.0f) || chunk == nullptr || !FloorLampPassArmed())
        return;
    GuardClearTerrainPointLights();
}

void __cdecl TerrainSetVertexShaderThunk(void* renderChunk, int layerCount, int passArg)
{
    reinterpret_cast<SetVertexShaderFn>(kTerrainSetVertexShader)(renderChunk, layerCount, passArg);
    ApplyGroundTint(renderChunk, layerCount, passArg);
}
}

TerrainSlotFill FillTerrainPointSlots(TerrainPointSlot slots[kTerrainPointLightSlots], const float chunkCenter[3],
                                      float chunkRadius, const float camera[3], int mapId, float tint,
                                      const MapLight* lights, uint32_t lightCount)
{
    TerrainSlotFill result = {false, false};
    if (slots == nullptr || !(tint > 0.0f) || !Finite3(chunkCenter) || !Finite3(camera))
        return result;
    if (!(chunkRadius > 0.0f) || !std::isfinite(chunkRadius))
        chunkRadius = 0.0f;

    int empty[kTerrainPointLightSlots];
    int emptyCount = 0;
    bool clientLight = false;
    for (int slot = 0; slot < kTerrainPointLightSlots; ++slot)
    {
        if (slots[slot].position[3] == 0.0f)
            empty[emptyCount++] = slot;
        else
            clientLight = true;
    }
    if (emptyCount == 0 || lights == nullptr || lightCount == 0)
        return result;

    struct Pick
    {
        float distanceSquared;
        uint32_t index;
    };
    Pick picks[kTerrainPointLightSlots];
    int pickCount = 0;
    for (uint32_t index = 0; index < lightCount; ++index)
    {
        const MapLight& light = lights[index];
        if (light.mapId != mapId || !Finite3(light.position))
            continue;
        const float reach = Reach(light);
        if (!(reach > 0.0f))
            continue;
        const float limit = reach + chunkRadius;
        const float dx = light.position[0] - chunkCenter[0];
        const float dy = light.position[1] - chunkCenter[1];
        const float dz = light.position[2] - chunkCenter[2];
        const float distanceSquared = dx * dx + dy * dy + dz * dz;
        if (distanceSquared > limit * limit)
            continue;
        float colour[3];
        if (!ColourOf(light, tint, colour))
            continue;
        int place = pickCount;
        while (place > 0 && Closer(distanceSquared, index, picks[place - 1].distanceSquared, picks[place - 1].index))
            --place;
        if (place == emptyCount)
            continue;
        if (pickCount < emptyCount)
            ++pickCount;
        for (int shift = pickCount - 1; shift > place; --shift)
            picks[shift] = picks[shift - 1];
        picks[place].distanceSquared = distanceSquared;
        picks[place].index = index;
    }

    for (int pick = 0; pick < pickCount; ++pick)
    {
        float colour[3];
        ColourOf(lights[picks[pick].index], tint, colour);
        WriteLamp(slots[empty[pick]], lights[picks[pick].index], camera, colour);
    }
    result.wrote = pickCount > 0;
    result.needsPointLightShader = result.wrote && !clientLight;
    return result;
}

int SelectGroundTintLamps(GroundTintLamp* out, int capacity, const float camera[3], int mapId,
                          const MapLight* lights, uint32_t lightCount)
{
    if (out == nullptr || capacity <= 0 || !Finite3(camera) || lights == nullptr || lightCount == 0)
        return 0;
    const int limit = capacity < kGroundTintSurfaceLamps ? capacity : kGroundTintSurfaceLamps;
    struct Pick
    {
        float distanceSquared;
        uint32_t index;
    };
    Pick picks[kGroundTintSurfaceLamps];
    int pickCount = 0;
    for (uint32_t index = 0; index < lightCount; ++index)
    {
        const MapLight& light = lights[index];
        if (light.mapId != mapId || !Finite3(light.position))
            continue;
        const float reach = Reach(light);
        if (!(reach > 0.0f))
            continue;
        float colour[3];
        if (!ColourOf(light, 1.0f, colour))
            continue;
        const float horizon = reach + kGroundTintCameraMargin;
        const float dx = light.position[0] - camera[0];
        const float dy = light.position[1] - camera[1];
        const float dz = light.position[2] - camera[2];
        const float distanceSquared = dx * dx + dy * dy + dz * dz;
        if (distanceSquared > horizon * horizon)
            continue;
        int place = pickCount;
        while (place > 0 && Closer(distanceSquared, index, picks[place - 1].distanceSquared, picks[place - 1].index))
            --place;
        if (place == limit)
            continue;
        if (pickCount < limit)
            ++pickCount;
        for (int shift = pickCount - 1; shift > place; --shift)
            picks[shift] = picks[shift - 1];
        picks[place].distanceSquared = distanceSquared;
        picks[place].index = index;
    }
    for (int pick = 0; pick < pickCount; ++pick)
    {
        const MapLight& light = lights[picks[pick].index];
        GroundTintLamp& lamp = out[pick];
        std::memcpy(lamp.position, light.position, sizeof(lamp.position));
        lamp.radius = Reach(light);
        std::memcpy(lamp.color, light.color, sizeof(lamp.color));
        AttenuationOf(light, lamp.attenuation);
    }
    return pickCount;
}

bool InstallGroundTintHooks()
{
    if (!TerrainShaderMatches())
    {
        VF_LOG_ERROR("ground tint was not installed: terrain shader 0x%08X does not match this client",
                     static_cast<unsigned>(kTerrainSetVertexShader));
        return false;
    }
    const uintptr_t thunk = reinterpret_cast<uintptr_t>(&TerrainSetVertexShaderThunk);
    int patched = 0;
    for (uintptr_t site : kTerrainShaderSites)
    {
        if (!CallStillTargets(site, kTerrainSetVertexShader) || !RedirectCall(site, thunk))
        {
            for (int restore = 0; restore < patched; ++restore)
                RedirectCall(kTerrainShaderSites[restore], kTerrainSetVertexShader);
            VF_LOG_ERROR("ground tint call site 0x%08X does not match; hooks not installed",
                         static_cast<unsigned>(site));
            return false;
        }
        ++patched;
    }
    VF_LOG_INFO("ground tint hooks installed at %d terrain shader sites", patched);
    return true;
}

namespace
{
bool ColourContributes(const float* color)
{
    return std::isfinite(color[0]) && std::isfinite(color[1]) && std::isfinite(color[2]) &&
           (color[0] > 0.0f || color[1] > 0.0f || color[2] > 0.0f);
}

struct GridPick
{
    float distanceSq = 0.0f;
    uint32_t order = 0;
    LightGridSample sample;
};

bool EarlierPick(const GridPick& a, const GridPick& b)
{
    if (a.distanceSq != b.distanceSq)
        return a.distanceSq < b.distanceSq;
    return a.order < b.order;
}

int FirstCell(float lamp, float reach, float origin, float cell)
{
    const float edge = (lamp - reach - origin) / cell - 0.5f;
    int index = static_cast<int>(std::floor(edge));
    if (index < 0)
        index = 0;
    if (index > kLightGridCells)
        index = kLightGridCells;
    return index;
}

int LastCell(float lamp, float reach, float origin, float cell)
{
    const float edge = (lamp + reach - origin) / cell - 0.5f;
    int index = static_cast<int>(std::ceil(edge));
    if (index < 0)
        index = 0;
    if (index > kLightGridCells - 1)
        index = kLightGridCells - 1;
    return index;
}

void LightGridOrigin(const float camera[3], float cell, float origin[3])
{
    const float span = cell * static_cast<float>(kLightGridCells);
    for (int axis = 0; axis < 3; ++axis)
        origin[axis] = std::floor(camera[axis] / cell) * cell - span * 0.5f;
}

struct GroundTintBucketKey
{
    int32_t map = 0;
    int32_t x = 0;
    int32_t y = 0;
    bool operator==(const GroundTintBucketKey& other) const
    {
        return map == other.map && x == other.x && y == other.y;
    }
};

struct GroundTintBucketHash
{
    size_t operator()(const GroundTintBucketKey& key) const
    {
        size_t hash = static_cast<size_t>(static_cast<uint32_t>(key.map)) * 1315423911u;
        hash ^= static_cast<size_t>(static_cast<uint32_t>(key.x)) * 2654435761u;
        hash ^= static_cast<size_t>(static_cast<uint32_t>(key.y)) * 97531u;
        return hash;
    }
};

struct GroundTintIndex
{
    const MapLight* lights = nullptr;
    uint32_t count = 0;
    uint32_t generation = 0;
    bool linear = false;
    std::vector<float> radius;
    std::unordered_map<GroundTintBucketKey, std::vector<uint32_t>, GroundTintBucketHash> buckets;
};

uint32_t g_groundTintGeneration = 1;
GroundTintIndex g_groundTintIndex;

void EnsureGroundTintIndex(const MapLight* lights, uint32_t count, bool linear)
{
    const bool sameSet = g_groundTintIndex.lights == lights && g_groundTintIndex.count == count &&
                         g_groundTintIndex.generation == g_groundTintGeneration;
    if (sameSet && g_groundTintIndex.linear == linear && g_groundTintIndex.radius.size() == count)
        return;
    if (!sameSet || g_groundTintIndex.radius.size() != count)
    {
        g_groundTintIndex.buckets.clear();
        g_groundTintIndex.radius.assign(count, 0.0f);
        if (lights != nullptr)
        {
            g_groundTintIndex.buckets.reserve(count / 4 + 1);
            for (uint32_t index = 0; index < count; ++index)
            {
                const MapLight& light = lights[index];
                if (!Finite3(light.position))
                    continue;
                const int bucketX = static_cast<int>(std::floor(light.position[0] / kGroundTintIndexCell));
                const int bucketY = static_cast<int>(std::floor(light.position[1] / kGroundTintIndexCell));
                GroundTintBucketKey key;
                key.map = light.mapId;
                key.x = bucketX;
                key.y = bucketY;
                g_groundTintIndex.buckets[key].push_back(index);
            }
        }
        g_groundTintIndex.lights = lights;
        g_groundTintIndex.count = count;
        g_groundTintIndex.generation = g_groundTintGeneration;
    }
    const PointLightUpload reachUpload{linear, 1.0f, 0.0f};
    if (lights != nullptr)
    {
        for (uint32_t index = 0; index < count; ++index)
            g_groundTintIndex.radius[index] = MapLightRuntimeRadius(lights[index], reachUpload);
    }
    g_groundTintIndex.linear = linear;
}
}

void NotifyMapLightsReleased()
{
    ++g_groundTintGeneration;
}

float GroundTintReach(float extent, float cell)
{
    const float slider = std::isfinite(extent) && extent > 0.0f ? extent : 0.0f;
    if (!(cell > 0.0f) || !std::isfinite(cell))
        return slider;
    const float face = static_cast<float>(kLightGridReachCells) * cell;
    return slider < face ? slider : face;
}

void GroundTintOrigin(const float camera[3], float cell, float origin[3])
{
    if (origin == nullptr)
        return;
    origin[0] = origin[1] = origin[2] = 0.0f;
    if (!(cell > 0.0f) || !std::isfinite(cell) || !Finite3(camera))
        return;
    LightGridOrigin(camera, cell, origin);
}

int CollectLightGridSamples(LightGridSample* out, int capacity, const float camera[3], int mapId,
                            const MapLight* lights, uint32_t lightCount, const LocalPointLight* live,
                            uint32_t liveCount, bool groundLive, float extent, const PointLightUpload& upload)
{
    if (out == nullptr || capacity <= 0 || !Finite3(camera))
        return 0;
    const float gather = extent > 0.0f ? extent : 0.0f;
    const float gatherSq = gather * gather;
    std::vector<GridPick> picks;
    auto consider = [&](const float* position, const float* color, float radius, uint32_t pickOrder) {
        if (!(radius > 0.0f) || !std::isfinite(radius) || !Finite3(position) || !ColourContributes(color))
            return;
        const float dx = position[0] - camera[0];
        const float dy = position[1] - camera[1];
        const float dz = position[2] - camera[2];
        const float distanceSq = dx * dx + dy * dy + dz * dz;
        if (distanceSq > gatherSq)
            return;
        GridPick pick;
        pick.distanceSq = distanceSq;
        pick.order = pickOrder;
        std::memcpy(pick.sample.position, position, sizeof(pick.sample.position));
        pick.sample.radius = radius;
        pick.sample.color[0] = color[0] > 0.0f ? color[0] : 0.0f;
        pick.sample.color[1] = color[1] > 0.0f ? color[1] : 0.0f;
        pick.sample.color[2] = color[2] > 0.0f ? color[2] : 0.0f;
        picks.push_back(pick);
    };
    if (lights != nullptr)
    {
        EnsureGroundTintIndex(lights, lightCount, upload.linear);
        const float cell = kGroundTintIndexCell;
        const int x0 = static_cast<int>(std::floor((camera[0] - gather) / cell));
        const int x1 = static_cast<int>(std::floor((camera[0] + gather) / cell));
        const int y0 = static_cast<int>(std::floor((camera[1] - gather) / cell));
        const int y1 = static_cast<int>(std::floor((camera[1] + gather) / cell));
        for (int bucketY = y0; bucketY <= y1; ++bucketY)
        {
            for (int bucketX = x0; bucketX <= x1; ++bucketX)
            {
                GroundTintBucketKey key;
                key.map = mapId;
                key.x = bucketX;
                key.y = bucketY;
                const auto found = g_groundTintIndex.buckets.find(key);
                if (found == g_groundTintIndex.buckets.end())
                    continue;
                for (uint32_t index : found->second)
                {
                    const MapLight& light = lights[index];
                    consider(light.position, light.color, g_groundTintIndex.radius[index], index);
                }
            }
        }
    }
    if (groundLive && live != nullptr)
    {
        for (uint32_t index = 0; index < liveCount; ++index)
        {
            const LocalPointLight& light = live[index];
            if (!light.enabled)
                continue;
            if (ClientLightNode(light.nativeId))
                continue;
            consider(light.position, light.color, light.cutoff, lightCount + index);
        }
    }
    std::sort(picks.begin(), picks.end(), EarlierPick);
    const int kept = static_cast<int>(picks.size()) < capacity ? static_cast<int>(picks.size()) : capacity;
    for (int i = 0; i < kept; ++i)
        out[i] = picks[static_cast<size_t>(i)].sample;
    return kept;
}

float FloorLampWeight(float distance, const float attenuation[3])
{
    if (!(distance >= 0.0f) || !std::isfinite(distance) || attenuation == nullptr)
        return 0.0f;
    const float constant = std::isfinite(attenuation[0]) ? attenuation[0] : 0.0f;
    const float slope = std::isfinite(attenuation[1]) ? attenuation[1] : 0.0f;
    const float curve = std::isfinite(attenuation[2]) ? attenuation[2] : 0.0f;
    float denom = constant + slope * distance + curve * distance * distance;
    if (!(denom > kFloorLampDenomFloor))
        denom = kFloorLampDenomFloor;
    float weight = 1.0f / denom;
    if (weight > kFloorLampWeightCap)
        weight = kFloorLampWeightCap;
    return weight;
}

float FloorLampShadeReach(const GroundTintLamp* lamps, int count, const float camera[3])
{
    if (lamps == nullptr || count <= 0 || !Finite3(camera))
        return 0.0f;
    float reach = 0.0f;
    for (int index = 0; index < count; ++index)
    {
        const GroundTintLamp& lamp = lamps[index];
        if (!Finite3(lamp.position))
            return 0.0f;
        const float cutoff = engine::PointLightCutoff(lamp.color, lamp.attenuation);
        if (!(cutoff > 0.0f) || !std::isfinite(cutoff) || cutoff >= kMaxLocalPointLightRadius)
            return 0.0f;
        const float dx = lamp.position[0] - camera[0];
        const float dy = lamp.position[1] - camera[1];
        const float dz = lamp.position[2] - camera[2];
        const float edge = std::sqrt(dx * dx + dy * dy + dz * dz) + cutoff + 1.0f;
        if (edge > reach)
            reach = edge;
    }
    return reach;
}

bool HeldLamp(const float position[3], const LocalPointLight* live, uint32_t liveCount)
{
    if (live == nullptr || !Finite3(position))
        return false;
    const float match = kFileLiveYieldYards * kFileLiveYieldYards;
    for (uint32_t index = 0; index < liveCount; ++index)
    {
        if (!live[index].enabled || !Finite3(live[index].position))
            continue;
        const float dx = position[0] - live[index].position[0];
        const float dy = position[1] - live[index].position[1];
        const float dz = position[2] - live[index].position[2];
        if (dx * dx + dy * dy + dz * dz <= match)
            return true;
    }
    return false;
}

int CollectFloorLamps(GroundTintLamp* out, int capacity, const float camera[3], int mapId,
                      const MapLight* lights, uint32_t lightCount, const LocalPointLight* live,
                      uint32_t liveCount, bool groundLive, float extent, float markedScale, float reach)
{
    if (out == nullptr || capacity <= 0 || !Finite3(camera))
        return 0;
    if (capacity > kFloorLampSlots)
        capacity = kFloorLampSlots;
    const float gather = extent > 0.0f && std::isfinite(extent) ? extent : 0.0f;
    const float gatherSq = gather * gather;
    struct FloorPick
    {
        float distanceSq = 0.0f;
        uint32_t order = 0;
        GroundTintLamp lamp;
    };
    std::vector<FloorPick> picks;
    auto consider = [&](const float* position, const float* color, const float* attenuation, uint32_t order) {
        if (!Finite3(position) || !ColourContributes(color) || attenuation == nullptr)
            return;
        if (!std::isfinite(attenuation[0]) || !std::isfinite(attenuation[1]) || !std::isfinite(attenuation[2]))
            return;
        const float dx = position[0] - camera[0];
        const float dy = position[1] - camera[1];
        const float dz = position[2] - camera[2];
        const float distanceSq = dx * dx + dy * dy + dz * dz;
        if (distanceSq > gatherSq)
            return;
        FloorPick pick;
        pick.distanceSq = distanceSq;
        pick.order = order;
        std::memcpy(pick.lamp.position, position, sizeof(pick.lamp.position));
        pick.lamp.radius = 0.0f;
        std::memcpy(pick.lamp.color, color, sizeof(pick.lamp.color));
        std::memcpy(pick.lamp.attenuation, attenuation, sizeof(pick.lamp.attenuation));
        picks.push_back(pick);
    };
    if (groundLive && live != nullptr)
    {
        for (uint32_t index = 0; index < liveCount; ++index)
        {
            const LocalPointLight& light = live[index];
            if (!light.enabled)
                continue;
            consider(light.position, light.color, light.attenuation, index);
        }
    }
    if (lights != nullptr)
    {
        const PointLightUpload upload{false, 1.0f, 0.0f};
        EnsureGroundTintIndex(lights, lightCount, upload.linear);
        const float cell = kGroundTintIndexCell;
        const int x0 = static_cast<int>(std::floor((camera[0] - gather) / cell));
        const int x1 = static_cast<int>(std::floor((camera[0] + gather) / cell));
        const int y0 = static_cast<int>(std::floor((camera[1] - gather) / cell));
        const int y1 = static_cast<int>(std::floor((camera[1] + gather) / cell));
        for (int bucketY = y0; bucketY <= y1; ++bucketY)
        {
            for (int bucketX = x0; bucketX <= x1; ++bucketX)
            {
                GroundTintBucketKey key;
                key.map = mapId;
                key.x = bucketX;
                key.y = bucketY;
                const auto found = g_groundTintIndex.buckets.find(key);
                if (found == g_groundTintIndex.buckets.end())
                    continue;
                for (uint32_t index : found->second)
                {
                    const MapLight& light = lights[index];
                    if (groundLive && HeldLamp(light.position, live, liveCount))
                        continue;
                    float colour[3];
                    float attenuation[3];
                    if (light.torch)
                        TorchedFileShading(light.color, light.attenuation, markedScale, reach, colour, attenuation);
                    else
                    {
                        std::memcpy(colour, light.color, sizeof(colour));
                        std::memcpy(attenuation, light.attenuation, sizeof(attenuation));
                    }
                    consider(light.position, colour, attenuation, lightCount + index);
                }
            }
        }
    }
    std::sort(picks.begin(), picks.end(), [](const FloorPick& a, const FloorPick& b) {
        if (a.distanceSq != b.distanceSq)
            return a.distanceSq < b.distanceSq;
        return a.order < b.order;
    });
    const int kept = static_cast<int>(picks.size()) < capacity ? static_cast<int>(picks.size()) : capacity;
    for (int i = 0; i < kept; ++i)
        out[i] = picks[static_cast<size_t>(i)].lamp;
    return kept;
}

bool FillLightGrid(float* cells, const float camera[3], float cellSize, const LightGridSample* samples,
                   int sampleCount, float poolScale, float flatness, float ceiling, float height, float origin[3])
{
    if (origin != nullptr)
        origin[0] = origin[1] = origin[2] = 0.0f;
    if (cells == nullptr || origin == nullptr || !(cellSize > 0.0f) || !std::isfinite(cellSize) || !Finite3(camera))
        return false;
    LightGridOrigin(camera, cellSize, origin);
    const int cellsPerAxis = kLightGridCells;
    const int texelCount = cellsPerAxis * cellsPerAxis * cellsPerAxis;
    std::memset(cells, 0, static_cast<size_t>(texelCount) * 4 * sizeof(float));
    if (samples == nullptr || sampleCount <= 0)
        return false;
    float flat = flatness;
    if (flat < 0.0f)
        flat = 0.0f;
    if (flat > 1.0f)
        flat = 1.0f;
    const float cap = ceiling > 0.0f ? ceiling : 0.0f;
    const float band = height > 0.0f ? height : 0.0f;
    const float scale = poolScale > 0.0f ? poolScale : 0.0f;
    for (int sampleIndex = 0; sampleIndex < sampleCount; ++sampleIndex)
    {
        const LightGridSample& lamp = samples[sampleIndex];
        const float pool = lamp.radius * scale;
        if (!(pool > 0.0f) || !Finite3(lamp.position))
            continue;
        const int x0 = FirstCell(lamp.position[0], pool, origin[0], cellSize);
        const int x1 = LastCell(lamp.position[0], pool, origin[0], cellSize);
        const int y0 = FirstCell(lamp.position[1], pool, origin[1], cellSize);
        const int y1 = LastCell(lamp.position[1], pool, origin[1], cellSize);
        const int z0 = FirstCell(lamp.position[2], band, origin[2], cellSize);
        const int z1 = LastCell(lamp.position[2], band, origin[2], cellSize);
        for (int z = z0; z <= z1; ++z)
        {
            const float cz = origin[2] + (static_cast<float>(z) + 0.5f) * cellSize;
            const float dz = cz - lamp.position[2];
            if (std::fabs(dz) > band)
                continue;
            for (int y = y0; y <= y1; ++y)
            {
                const float cy = origin[1] + (static_cast<float>(y) + 0.5f) * cellSize;
                const float dy = cy - lamp.position[1];
                for (int x = x0; x <= x1; ++x)
                {
                    const float cx = origin[0] + (static_cast<float>(x) + 0.5f) * cellSize;
                    const float dx = cx - lamp.position[0];
                    const float horizontal = std::sqrt(dx * dx + dy * dy);
                    if (horizontal > pool)
                        continue;
                    const float peak = 1.0f - horizontal / pool;
                    const float weight = peak + (1.0f - peak) * flat;
                    float* texel = cells + ((z * cellsPerAxis + y) * cellsPerAxis + x) * 4;
                    texel[0] += lamp.color[0] * weight;
                    texel[1] += lamp.color[1] * weight;
                    texel[2] += lamp.color[2] * weight;
                }
            }
        }
    }
    bool lit = false;
    for (int i = 0; i < texelCount; ++i)
    {
        float* texel = cells + i * 4;
        for (int channel = 0; channel < 3; ++channel)
        {
            if (texel[channel] < 0.0f)
                texel[channel] = 0.0f;
            if (texel[channel] > cap)
                texel[channel] = cap;
        }
        lit = lit || texel[0] > 0.0f || texel[1] > 0.0f || texel[2] > 0.0f;
    }
    return lit;
}
