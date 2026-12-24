#include "ground_tint.h"

#include "config.h"
#include "log.h"

#include <windows.h>

#include <cmath>
#include <cstring>

namespace
{
constexpr uintptr_t kTerrainSetVertexShader = 0x007D0050;
constexpr uintptr_t kTerrainGetVertexShader = 0x0079E470;
constexpr uintptr_t kTerrainShaderRsSet = 0x00685F50;
constexpr uintptr_t kTerrainShadowValue = 0x00873FF0;
constexpr uintptr_t kTerrainVertexConstants = 0x00D250A0;
constexpr uintptr_t kTerrainPointSlots = kTerrainVertexConstants + 0x1C0;
constexpr uintptr_t kGxDevice = 0x00C5DF88;
constexpr uintptr_t kCameraPosition = 0x00CD8F5C;
constexpr uintptr_t kCurrentMap = 0x00AB63BC;
constexpr uintptr_t kTerrainSpecularByte = 0x00CE049D;
constexpr uintptr_t kTerrainVertexFormat = 0x00D1D06C;
constexpr int kTerrainVertexFormatColored = 2;
constexpr int kGxRsVertexShader = 0x4D;
constexpr int kTerrainConstantVectors = 0x25;
constexpr int kShaderConstantsSet = 0x118 / static_cast<int>(sizeof(void*));
constexpr unsigned char kCallRel32 = 0xE8;
constexpr float kChunkRadiusFallback = 24.0f;
constexpr float kChunkRadiusLimit = 200.0f;

constexpr uintptr_t kTerrainShaderSites[] = {0x007D2167, 0x007D235C, 0x007D25E7, 0x007D2781, 0x007D2F61, 0x007D3305};

using SetVertexShaderFn = void(__cdecl*)(void* renderChunk, int layerCount, int passArg);
using GetVertexShaderFn = void*(__cdecl*)(int pointLights, int layers, int specular, int vertexColor, int passArg,
                                          int shadow);
using ShadowValueFn = int(__cdecl*)();
using RsSetFn = void(__thiscall*)(void* device, int state, void* shader);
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

void RebindPointLightShader(void* device, int layerCount, int passArg)
{
    const int specular = *reinterpret_cast<const unsigned char*>(kTerrainSpecularByte);
    const int vertexColor =
        *reinterpret_cast<const int*>(kTerrainVertexFormat) == kTerrainVertexFormatColored ? 1 : 0;
    const int shadow = reinterpret_cast<ShadowValueFn>(kTerrainShadowValue)();
    void* shader = reinterpret_cast<GetVertexShaderFn>(kTerrainGetVertexShader)(1, layerCount - 1, specular,
                                                                                 vertexColor, passArg, shadow);
    if (shader == nullptr)
        return;
    reinterpret_cast<RsSetFn>(kTerrainShaderRsSet)(device, kGxRsVertexShader, shader);
    UploadTerrainConstants(device);
}

void ApplyGroundTintUnsafe(void* chunk, int layerCount, int passArg, float tint, const MapLight* lights,
                           uint32_t lightCount)
{
    float center[3];
    float radius = 0.0f;
    std::memcpy(center, static_cast<const unsigned char*>(chunk) + 0x24, sizeof(center));
    std::memcpy(&radius, static_cast<const unsigned char*>(chunk) + 0x30, sizeof(radius));
    if (!(radius > 1.0f) || !(radius < kChunkRadiusLimit) || !std::isfinite(radius))
        radius = kChunkRadiusFallback;
    float camera[3];
    std::memcpy(camera, reinterpret_cast<const void*>(kCameraPosition), sizeof(camera));
    const int mapId = *reinterpret_cast<const int*>(kCurrentMap);
    auto* slots = reinterpret_cast<TerrainPointSlot*>(kTerrainPointSlots);
    const TerrainSlotFill fill = FillTerrainPointSlots(slots, center, radius, camera, mapId, tint, lights, lightCount);
    if (!fill.wrote)
        return;
    void* device = *reinterpret_cast<void**>(kGxDevice);
    if (device == nullptr)
        return;
    if (fill.needsPointLightShader)
    {
        if (layerCount < 1)
            return;
        RebindPointLightShader(device, layerCount, passArg);
        return;
    }
    UploadTerrainConstants(device);
}

void GuardGroundTint(void* chunk, int layerCount, int passArg, float tint, const MapLight* lights, uint32_t count)
{
    __try
    {
        ApplyGroundTintUnsafe(chunk, layerCount, passArg, tint, lights, count);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        NoteGroundTintFault();
    }
}

void ApplyGroundTint(void* chunk, int layerCount, int passArg)
{
    const float tint = GlobalConfig().Get().groundTint;
    if (!(tint > 0.0f) || chunk == nullptr)
        return;
    const MapLightSet& mapLights = GlobalMapLights();
    const MapLight* lights = mapLights.lights.empty() ? nullptr : mapLights.lights.data();
    const auto count = static_cast<uint32_t>(mapLights.lights.size());
    GuardGroundTint(chunk, layerCount, passArg, tint, lights, count);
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
        if (light.mapId != mapId || light.interior || !Finite3(light.position))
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
        if (light.mapId != mapId || light.interior || !Finite3(light.position))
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
