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
#include <unordered_map>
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
std::vector<LocalPointLight> g_fogCandidates;
std::vector<HeldClientLight> g_held;
uintptr_t g_scene = 0;
bool g_publishReady = false;
bool g_stopped = false;
uint32_t g_loggedLinked = 0;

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
    VF_LOG_ERROR("torched file lights stopped after an exception; those lamps stay on the file seats");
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
    const int mapId = ReadValue<int>(kCurrentMap);
    const MapLightSet& lights = GlobalMapLights();
    uint32_t chosen[kTorchedLinkCap];
    const uint32_t chosenCount = GatherTorchedFileLinks(lights, mapId, camera, chosen, kTorchedLinkCap);
    std::vector<uint8_t> wanted(lights.lights.size(), 0);
    for (uint32_t i = 0; i < chosenCount; ++i)
        wanted[chosen[i]] = 1;

    std::vector<char> drop(g_held.size(), 1);
    for (uint32_t i = 0; i < g_held.size(); ++i)
    {
        HeldClientLight& held = g_held[i];
        if (held.node == nullptr || held.fileIndex >= wanted.size() || wanted[held.fileIndex] != 1)
            continue;
        if (!SameRecord(held.node, lights.lights[held.fileIndex]))
            continue;
        drop[i] = 0;
        wanted[held.fileIndex] = 2;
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
    const float markedScale = cfg.torchedFileIntensity * cfg.fileLightEqualize;
    for (uint32_t index = 0; index < wanted.size(); ++index)
    {
        if (wanted[index] != 1)
            continue;
        auto* node = static_cast<NativePointLight*>(std::calloc(1, sizeof(NativePointLight)));
        if (node == nullptr)
            break;
        FillNode(node, lights.lights[index], scene, stamp, markedScale, cfg.torchedFileReach);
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
        TorchedFileShading(lights.lights[held.fileIndex].color, lights.lights[held.fileIndex].attenuation, markedScale,
                           cfg.torchedFileReach, held.node->color, held.node->attenuation);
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

bool DuskwoodClientLamp(const MapLight& light, int mapId, const float camera[3])
{
    return light.torch && light.mapId >= 0 && mapId >= 0 && light.mapId == mapId && Finite3(light.position) &&
           Finite3(camera);
}

namespace
{
constexpr float kLinkCell = 64.0f;

struct LinkCell
{
    int mapId = 0;
    int x = 0;
    int y = 0;
    int z = 0;
    bool operator==(const LinkCell& other) const
    {
        return mapId == other.mapId && x == other.x && y == other.y && z == other.z;
    }
};

struct LinkCellHash
{
    size_t operator()(const LinkCell& cell) const
    {
        size_t value = static_cast<size_t>(cell.mapId);
        value ^= static_cast<size_t>(cell.x) * 0x9E3779B1u;
        value ^= static_cast<size_t>(cell.y) * 0x85EBCA77u;
        value ^= static_cast<size_t>(cell.z) * 0xC2B2AE3Du;
        return value;
    }
};

struct LinkGrid
{
    const MapLight* data = nullptr;
    uint32_t count = 0;
    std::unordered_map<LinkCell, std::vector<uint32_t>, LinkCellHash> cells;
};

int CellCoord(float value)
{
    return static_cast<int>(std::floor(value / kLinkCell));
}

LinkGrid& TorchGrid()
{
    static LinkGrid grid;
    return grid;
}

void ResetTorchGrid()
{
    LinkGrid& grid = TorchGrid();
    grid.data = nullptr;
    grid.count = 0;
    grid.cells.clear();
}

void EnsureTorchGrid(const MapLightSet& lights)
{
    LinkGrid& grid = TorchGrid();
    const MapLight* data = lights.lights.empty() ? nullptr : lights.lights.data();
    const auto count = static_cast<uint32_t>(lights.lights.size());
    if (grid.data == data && grid.count == count)
        return;
    grid.cells.clear();
    grid.data = data;
    grid.count = count;
    for (uint32_t index = 0; index < count; ++index)
    {
        const MapLight& light = lights.lights[index];
        if (!light.torch || !Finite3(light.position))
            continue;
        LinkCell cell;
        cell.mapId = light.mapId;
        cell.x = CellCoord(light.position[0]);
        cell.y = CellCoord(light.position[1]);
        cell.z = CellCoord(light.position[2]);
        grid.cells[cell].push_back(index);
    }
}

struct LinkPick
{
    float distanceSq = 0.0f;
    uint32_t index = 0;
};

bool CloserPick(const LinkPick& a, const LinkPick& b)
{
    if (a.distanceSq != b.distanceSq)
        return a.distanceSq < b.distanceSq;
    return a.index < b.index;
}
}

uint32_t GatherTorchedFileLinks(const MapLightSet& lights, int mapId, const float camera[3], uint32_t* chosen,
                                uint32_t capacity)
{
    if (chosen == nullptr || capacity == 0 || !Finite3(camera))
        return 0;
    EnsureTorchGrid(lights);
    const float limit = kTorchedLinkSearch * kTorchedLinkSearch;
    const int cx = CellCoord(camera[0]);
    const int cy = CellCoord(camera[1]);
    const int cz = CellCoord(camera[2]);
    std::vector<LinkPick> picks;
    const LinkGrid& grid = TorchGrid();
    for (int dx = -1; dx <= 1; ++dx)
    {
        for (int dy = -1; dy <= 1; ++dy)
        {
            for (int dz = -1; dz <= 1; ++dz)
            {
                LinkCell cell;
                cell.mapId = mapId;
                cell.x = cx + dx;
                cell.y = cy + dy;
                cell.z = cz + dz;
                const auto found = grid.cells.find(cell);
                if (found == grid.cells.end())
                    continue;
                for (uint32_t index : found->second)
                {
                    if (index >= lights.lights.size())
                        continue;
                    const MapLight& light = lights.lights[index];
                    if (!DuskwoodClientLamp(light, mapId, camera))
                        continue;
                    const float ox = light.position[0] - camera[0];
                    const float oy = light.position[1] - camera[1];
                    const float oz = light.position[2] - camera[2];
                    const float distanceSq = ox * ox + oy * oy + oz * oz;
                    if (distanceSq > limit)
                        continue;
                    LinkPick pick;
                    pick.distanceSq = distanceSq;
                    pick.index = index;
                    picks.push_back(pick);
                }
            }
        }
    }
    const uint32_t keep = std::min(capacity, std::min(kTorchedLinkCap, static_cast<uint32_t>(picks.size())));
    std::partial_sort(picks.begin(), picks.begin() + keep, picks.end(), CloserPick);
    for (uint32_t i = 0; i < keep; ++i)
        chosen[i] = picks[i].index;
    return keep;
}

void ResetTorchedLinkGrid()
{
    ResetTorchGrid();
}

float ClientNodeFogCutoff()
{
    const Config& cfg = GlobalConfig().Get();
    if (!cfg.mapLights)
        return 0.0f;
    const float span = std::isfinite(cfg.torchedFileReach) && cfg.torchedFileReach > 0.0f ? cfg.torchedFileReach : 1.0f;
    return kTorchedFogChord * span;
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

void ClearClientFogCandidates()
{
    g_fogCandidates.clear();
}

bool NoteClientFogCandidate(const LocalPointLight& light)
{
    if (g_fogCandidates.size() >= kTorchedLinkCap)
        return false;
    g_fogCandidates.push_back(light);
    return true;
}

uint32_t TakeClientFogCandidates(LocalPointLight* out, uint32_t capacity)
{
    const uint32_t count = std::min(capacity, static_cast<uint32_t>(g_fogCandidates.size()));
    for (uint32_t i = 0; i < count; ++i)
        out[i] = g_fogCandidates[i];
    g_fogCandidates.clear();
    return count;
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
