#include "client_lights.h"

#include "config.h"
#include "log.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace
{
constexpr uintptr_t kWorldM2Scene = 0x00CD754C;
constexpr uintptr_t kCameraPosition = 0x00CD8F5C;
constexpr uintptr_t kCurrentMap = 0x00AB63BC;
constexpr uintptr_t kSceneFrameStamp = 0x14;
constexpr uint32_t kPointLightType = 1;

struct NativePointLight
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

static_assert(sizeof(NativePointLight) == 0x6C, "client point light is 0x6C bytes");
static_assert(offsetof(NativePointLight, position) == 0xC, "point position");
static_assert(offsetof(NativePointLight, color) == 0x3C, "point colour");
static_assert(offsetof(NativePointLight, attenuation) == 0x54, "point attenuation");
static_assert(offsetof(NativePointLight, enabled) == 0x60, "point enabled");
static_assert(offsetof(NativePointLight, previousLink) == 0x64, "point previous link");
static_assert(offsetof(NativePointLight, next) == 0x68, "point next link");

struct HeldClientLight
{
    uint32_t fileIndex = 0;
    NativePointLight* node = nullptr;
};

std::vector<uint8_t> g_claims;
std::vector<uintptr_t> g_nodes;
std::vector<HeldClientLight> g_held;
uintptr_t g_scene = 0;
bool g_publishReady = false;
bool g_stopped = false;
uint32_t g_loggedLinked = 0;
uint32_t g_loggedWaiting = 0;
float g_liveFarClip = 0.0f;
float (*g_readLiveFarClip)() = nullptr;

using LightFn = void(__thiscall*)(NativePointLight* light);

template <typename T>
T ReadValue(uintptr_t address)
{
    T value;
    std::memcpy(&value, reinterpret_cast<const void*>(address), sizeof(value));
    return value;
}

bool Finite3(const float value[3])
{
    return std::isfinite(value[0]) && std::isfinite(value[1]) && std::isfinite(value[2]);
}

bool UsablePointer(uintptr_t address)
{
    return address >= 0x10000 && (address & 3) == 0 && address < 0xFFF00000;
}

void LinkClientLight(NativePointLight* light)
{
    reinterpret_cast<LightFn>(kClientLightRegister)(light);
}

void UnlinkClientLight(NativePointLight* light)
{
    reinterpret_cast<LightFn>(kClientLightRemove)(light);
}

void RememberClaims()
{
    const auto count = static_cast<uint32_t>(GlobalMapLights().lights.size());
    g_claims.assign(count, 0);
    g_nodes.clear();
    uint32_t linked = 0;
    for (const HeldClientLight& held : g_held)
    {
        if (held.node == nullptr)
            continue;
        g_nodes.push_back(reinterpret_cast<uintptr_t>(held.node));
        if (held.node->previousLink == 0 || held.fileIndex >= count)
            continue;
        g_claims[held.fileIndex] = 1;
        ++linked;
    }
    if (linked == g_loggedLinked)
        return;
    g_loggedLinked = linked;
    VF_LOG_INFO("torched file lights: %u linked", static_cast<unsigned>(linked));
}

void UnlinkStillLinked()
{
    for (HeldClientLight& held : g_held)
    {
        if (held.node != nullptr && g_scene != 0 && held.node->previousLink != 0)
            UnlinkClientLight(held.node);
    }
}

void FreeHeldNodes()
{
    for (HeldClientLight& held : g_held)
    {
        std::free(held.node);
        held.node = nullptr;
    }
    g_held.clear();
    g_scene = 0;
    g_claims.clear();
    g_nodes.clear();
    g_loggedLinked = 0;
    g_loggedWaiting = 0;
}

void RetireAll(uintptr_t scene)
{
    if (scene != 0 && scene == g_scene)
        UnlinkStillLinked();
    const uint32_t linked = g_loggedLinked;
    FreeHeldNodes();
    if (linked != 0)
        VF_LOG_INFO("torched file lights: 0 linked");
}

void FillNode(NativePointLight* node, const MapLight& source, uintptr_t scene, uint32_t stamp, float intensity,
              float reach)
{
    std::memset(node, 0, sizeof(*node));
    node->scene = scene;
    node->frameStamp = stamp;
    node->type = kPointLightType;
    std::memcpy(node->position, source.position, sizeof(node->position));
    TorchedFileShading(source.color, source.attenuation, intensity, reach, node->color, node->attenuation);
    node->enabled = 1;
}

bool SameRecord(const NativePointLight* node, const MapLight& source)
{
    return std::memcmp(node->position, source.position, sizeof(node->position)) == 0;
}

void StopAfterFault()
{
    g_stopped = true;
    __try
    {
        UnlinkStillLinked();
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
    FreeHeldNodes();
    VF_LOG_ERROR("torched file lights stopped after an exception; those lamps stay unlinked");
}

bool ClientLightCodeMatchesUnsafe()
{
    const unsigned char registerBytes[] = {
        0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x0C, 0x56, 0x8B, 0xF1, 0x83, 0x7E, 0x60, 0x00};
    const unsigned char removeBytes[] = {0x8B, 0x41, 0x64, 0x33, 0xD2};
    const unsigned char gatherBytes[] = {0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x20};
    const unsigned char releaseBytes[] = {0x56, 0x8B, 0xF1, 0x83, 0x06, 0xFF};
    return std::memcmp(reinterpret_cast<const void*>(kClientLightRegister), registerBytes, sizeof(registerBytes)) ==
               0 &&
           std::memcmp(reinterpret_cast<const void*>(kClientLightRemove), removeBytes, sizeof(removeBytes)) == 0 &&
           std::memcmp(reinterpret_cast<const void*>(kClientLightGather), gatherBytes, sizeof(gatherBytes)) == 0 &&
           std::memcmp(reinterpret_cast<const void*>(kClientSceneRelease), releaseBytes, sizeof(releaseBytes)) == 0;
}

bool InsideRadius(const float position[3], const float camera[3], float radius)
{
    if (!(radius > 0.0f) || !Finite3(position) || !Finite3(camera))
        return false;
    const float dx = position[0] - camera[0];
    const float dy = position[1] - camera[1];
    const float dz = position[2] - camera[2];
    const float distanceSq = dx * dx + dy * dy + dz * dz;
    return std::isfinite(distanceSq) && distanceSq <= radius * radius;
}

void PublishUnsafe()
{
    const uintptr_t scene = ReadValue<uintptr_t>(kWorldM2Scene);
    if (!UsablePointer(scene))
    {
        if (!g_held.empty())
            RetireAll(0);
        return;
    }
    const Config& cfg = GlobalConfig().Get();
    if (!cfg.mapLights || !cfg.torchedFileLights)
    {
        if (!g_held.empty())
            RetireAll(scene);
        return;
    }
    if (g_scene != 0 && scene != g_scene)
        RetireAll(0);

    float camera[3];
    std::memcpy(camera, reinterpret_cast<const void*>(kCameraPosition), sizeof(camera));
    if (!Finite3(camera))
        return;
    const MapLightSet& lights = GlobalMapLights();
    const int32_t mapId = ReadValue<int32_t>(kCurrentMap);
    const float live = g_readLiveFarClip != nullptr ? g_readLiveFarClip() : 0.0f;
    if (live > 0.0f)
        g_liveFarClip = live;
    const float loadRadius = g_liveFarClip;
    const float stayRadius = FileLampStayRadius(loadRadius);
    std::vector<uint32_t> chosen(kFileLinkCap);
    std::vector<char> fresh(kFileLinkCap, 1);
    uint32_t waiting = 0;
    const uint32_t chosenCount = GatherFileLinksInBall(lights, mapId, camera, stayRadius, chosen.data(), kFileLinkCap,
                                                       &waiting);
    for (uint32_t i = 0; i < chosenCount; ++i)
        fresh[i] = true;
    if (waiting != g_loggedWaiting)
    {
        g_loggedWaiting = waiting;
        VF_LOG_INFO("torched file lights: %u past the link cap", static_cast<unsigned>(waiting));
    }

    std::vector<char> drop(g_held.size(), 1);
    for (uint32_t i = 0; i < g_held.size(); ++i)
    {
        HeldClientLight& held = g_held[i];
        if (held.node == nullptr || held.fileIndex >= lights.lights.size())
            continue;
        uint32_t match = chosenCount;
        for (uint32_t n = 0; n < chosenCount; ++n)
            if (chosen[n] == held.fileIndex)
                match = n;
        if (match == chosenCount)
            continue;
        if (!SameRecord(held.node, lights.lights[held.fileIndex]))
            continue;
        drop[i] = 0;
        fresh[match] = false;
    }
    for (uint32_t i = 0; i < g_held.size(); ++i)
    {
        NativePointLight* node = g_held[i].node;
        if (drop[i] && node != nullptr && node->previousLink != 0)
            UnlinkClientLight(node);
    }
    std::vector<HeldClientLight> keep;
    keep.reserve(g_held.size());
    for (uint32_t i = 0; i < g_held.size(); ++i)
    {
        if (drop[i])
        {
            std::free(g_held[i].node);
            g_held[i].node = nullptr;
            continue;
        }
        keep.push_back(g_held[i]);
    }
    g_held.swap(keep);
    g_scene = scene;

    const uint32_t stamp = ReadValue<uint32_t>(scene + kSceneFrameStamp);
    for (uint32_t n = 0; n < chosenCount; ++n)
    {
        if (!fresh[n])
            continue;
        const uint32_t index = chosen[n];
        if (index >= lights.lights.size())
            continue;
        if (!InsideRadius(lights.lights[index].position, camera, loadRadius))
            continue;
        auto* node = static_cast<NativePointLight*>(std::calloc(1, sizeof(NativePointLight)));
        if (node == nullptr)
            break;
        const float scale = FileLampLinkScale(lights.lights[index].torch, cfg.torchedFileIntensity,
                                              cfg.fileLightEqualize);
        FillNode(node, lights.lights[index], scene, stamp, scale, cfg.torchedFileReach);
        HeldClientLight held;
        held.fileIndex = index;
        held.node = node;
        g_held.push_back(held);
        LinkClientLight(node);
        if (node->previousLink != 0)
            continue;
        std::free(node);
        g_held.pop_back();
    }
    for (HeldClientLight& held : g_held)
    {
        if (held.node == nullptr || held.fileIndex >= lights.lights.size())
            continue;
        const MapLight& source = lights.lights[held.fileIndex];
        const float scale = FileLampLinkScale(source.torch, cfg.torchedFileIntensity, cfg.fileLightEqualize);
        TorchedFileShading(source.color, source.attenuation, scale, cfg.torchedFileReach, held.node->color,
                           held.node->attenuation);
    }
    RememberClaims();
}

void RefreshUnsafe(uintptr_t scene)
{
    if (scene == 0 || scene != g_scene)
        return;
    const uint32_t stamp = ReadValue<uint32_t>(scene + kSceneFrameStamp);
    for (HeldClientLight& held : g_held)
    {
        if (held.node == nullptr)
            continue;
        held.node->frameStamp = stamp;
        held.node->scene = scene;
        if (held.node->previousLink != 0)
            continue;
        held.node->enabled = 1;
        held.node->type = kPointLightType;
        LinkClientLight(held.node);
    }
    RememberClaims();
}

void ReleaseUnsafe(uintptr_t scene)
{
    if (g_held.empty() && g_scene == 0)
        return;
    if (scene != 0 && scene == g_scene)
        RetireAll(scene);
    else
        RetireAll(0);
}
}

void TorchedFileShading(const float sourceColor[3], const float sourceAttenuation[3], float intensity, float reach,
                        float color[3], float attenuation[3])
{
    const float scale = std::isfinite(intensity) && intensity > 0.0f ? intensity : 0.0f;
    const float span = std::isfinite(reach) && reach > 0.0f ? reach : 1.0f;
    const float spanSquared = span * span;
    for (int channel = 0; channel < 3; ++channel)
    {
        const float authored = std::isfinite(sourceColor[channel]) ? sourceColor[channel] : 0.0f;
        color[channel] = authored * scale;
        const float falloff = std::isfinite(sourceAttenuation[channel]) ? sourceAttenuation[channel] : 0.0f;
        if (channel == 0)
            attenuation[channel] = falloff;
        else if (channel == 1)
            attenuation[channel] = falloff / span;
        else
            attenuation[channel] = falloff / spanSquared;
    }
}

void NoteLiveFarClip(float farClip)
{
    g_liveFarClip = std::isfinite(farClip) && farClip > 0.0f ? farClip : 0.0f;
}

void BindLiveFarClipRead(float (*reader)())
{
    g_readLiveFarClip = reader;
}

bool DuskwoodClientLamp(const MapLight& light, int mapId, const float camera[3])
{
    if (light.mapId < 0 || mapId < 0 || light.mapId != mapId)
        return false;
    return InsideRadius(light.position, camera, g_liveFarClip);
}

float FileLampLinkScale(bool torch, float intensity, float equalize)
{
    if (!torch)
        return 1.0f;
    const float bright = std::isfinite(intensity) ? intensity : 0.0f;
    const float lift = std::isfinite(equalize) ? equalize : 0.0f;
    return bright * lift;
}

void SetClientLightClaims(const uint8_t* claimed, uint32_t count)
{
    if (claimed == nullptr || count == 0)
    {
        g_claims.clear();
        return;
    }
    g_claims.assign(claimed, claimed + count);
}

bool ClientLightClaimed(uint32_t index)
{
    return index < g_claims.size() && g_claims[index] != 0;
}

void SetClientLightNodes(const uintptr_t* nodes, uint32_t count)
{
    if (nodes == nullptr || count == 0)
    {
        g_nodes.clear();
        return;
    }
    g_nodes.assign(nodes, nodes + count);
}

bool ClientLightNode(uintptr_t nativeId)
{
    if (nativeId == 0)
        return false;
    for (uintptr_t id : g_nodes)
        if (id == nativeId)
            return true;
    return false;
}

bool ClientLightPublishReady()
{
    return g_publishReady;
}

void NoteClientLightPublishReady(bool ready)
{
    g_publishReady = ready;
}

bool ClientLightCodeMatches()
{
    __try
    {
        return ClientLightCodeMatchesUnsafe();
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

void PublishDuskwoodClientLights()
{
    if (!g_publishReady || g_stopped)
        return;
    __try
    {
        PublishUnsafe();
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        StopAfterFault();
    }
}

void RefreshDuskwoodClientLights(void* scene)
{
    if (!g_publishReady || g_stopped || scene == nullptr)
        return;
    __try
    {
        RefreshUnsafe(reinterpret_cast<uintptr_t>(scene));
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        StopAfterFault();
    }
}

void ReleaseDuskwoodClientLights(void* scene)
{
    if (!g_publishReady || g_stopped || scene == nullptr)
        return;
    __try
    {
        ReleaseUnsafe(reinterpret_cast<uintptr_t>(scene));
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        StopAfterFault();
    }
}
