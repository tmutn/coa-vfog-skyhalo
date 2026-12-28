#include "map_lights.h"

#include "client_lights.h"
#include "ground_tint.h"
#include "log.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

namespace
{
constexpr char kMagic[4] = {'V', 'M', 'L', '1'};
constexpr uint32_t kVersion = 1;
constexpr uint32_t kVersionWithRooms = 2;
constexpr uint32_t kMapLightInteriorFlag = 1u;

struct DiskRecord
{
    int32_t mapId;
    float position[3];
    float color[3];
    float attenuation[3];
    float radius;
};

struct DiskLight
{
    DiskRecord body;
    uint32_t flags;
};

struct DiskRoom
{
    int32_t mapId;
    float minCorner[3];
    float maxCorner[3];
    uint32_t pad;
};

static_assert(sizeof(DiskRecord) == 44, "map light record is 44 bytes");
static_assert(sizeof(DiskLight) == 48, "version 2 map light record is 48 bytes");
static_assert(sizeof(DiskRoom) == 32, "map light room box is 32 bytes");

bool Finite3(const float* v)
{
    return std::isfinite(v[0]) && std::isfinite(v[1]) && std::isfinite(v[2]);
}

bool UsableProjection(const float* p)
{
    return Finite3(p) && std::isfinite(p[5]) && std::isfinite(p[8]) && std::isfinite(p[9]) &&
           std::isfinite(p[10]) && std::isfinite(p[11]) && std::isfinite(p[14]) && std::isfinite(p[15]) &&
           std::fabs(p[11] - 1.0f) < 1.0e-3f && std::fabs(p[15]) < 1.0e-3f && std::fabs(p[0]) > 1.0e-4f &&
           std::fabs(p[5]) > 1.0e-4f;
}

float ViewNear(const float* proj)
{
    const float denom = 1.0f + proj[10];
    if (!(std::fabs(denom) > 1.0e-6f))
        return 0.2f;
    const float nearPlane = -proj[14] / denom;
    return nearPlane > 0.05f ? nearPlane : 0.2f;
}

void ViewOffset(const float* world, const float* camera, const float* view, float* out)
{
    const float delta[3] = {world[0] - camera[0], world[1] - camera[1], world[2] - camera[2]};
    for (int axis = 0; axis < 3; ++axis)
        out[axis] = delta[0] * view[axis] + delta[1] * view[4 + axis] + delta[2] * view[8 + axis];
}

bool PlaneKeeps(float nx, float ny, float nz, const float* center, float radius)
{
    const float length = std::sqrt(nx * nx + ny * ny + nz * nz);
    if (!(length > 1.0e-8f))
        return true;
    return nx * center[0] + ny * center[1] + nz * center[2] >= -radius * length;
}

bool SphereInView(const float* center, float radius, const float* proj, float farClip)
{
    if (!(radius > 0.0f) || !std::isfinite(radius) || !std::isfinite(farClip) || !(farClip > 1.0f))
        return false;
    const float nearPlane = ViewNear(proj);
    if (!(nearPlane < farClip))
        return false;
    if (center[2] + radius <= nearPlane || center[2] - radius >= farClip)
        return false;
    const float sx = proj[0];
    const float ox = proj[8];
    const float sy = proj[5];
    const float oy = proj[9];
    return PlaneKeeps(sx, 0.0f, ox + 1.0f, center, radius) &&
           PlaneKeeps(-sx, 0.0f, 1.0f - ox, center, radius) &&
           PlaneKeeps(0.0f, sy, oy + 1.0f, center, radius) &&
           PlaneKeeps(0.0f, -sy, 1.0f - oy, center, radius);
}

float ReachScore(float radius, float distance, float nearPlane)
{
    return radius / std::max(distance, nearPlane);
}

struct Candidate
{
    uint32_t index = 0;
    float score = 0.0f;
    float radius = 0.0f;
    float distance = 0.0f;
    int band = 0;
    bool incumbent = false;
    bool handoff = false;
};

bool BetterScore(const Candidate& a, const Candidate& b)
{
    if (a.score != b.score)
        return a.score > b.score;
    return a.index < b.index;
}

bool LiveIdHeld(const MapLightHold& hold, uintptr_t id);

void KeepLiveLightsInView(LocalLightInputs& lights, const FrameInputs& frame, const MapLightHold& hold)
{
    uint32_t kept = 0;
    for (uint32_t i = 0; i < lights.pointLightCount && i < kMaxLivePointLights; ++i)
    {
        float view[3];
        ViewOffset(lights.pointLights[i].position, frame.camPos, frame.cameraRelativeView, view);
        const float scale = LiveIdHeld(hold, lights.pointLights[i].nativeId) ? kMapLightIncumbentScale : 1.0f;
        if (!SphereInView(view, lights.pointLights[i].cutoff * scale, frame.glProjection, frame.farClip))
            continue;
        lights.pointLights[kept++] = lights.pointLights[i];
    }
    lights.pointLightCount = kept;
    lights.mapLightCount = 0;
}

struct FileFog
{
    float radius = 0.0f;
    float color[3] = {};
    float attenuation[3] = {};
    PointLightUpload upload;
};

float TorchedSpan(float reach)
{
    return std::isfinite(reach) && reach > 0.0f ? reach : 1.0f;
}

FileFog ShadeFileFog(const MapLight& source, const PointLightUpload& mapUpload, float fileEqualize,
                     float torchedReach, float mapIntensity)
{
    FileFog fog;
    fog.upload = mapUpload;
    std::memcpy(fog.color, source.color, sizeof(fog.color));
    std::memcpy(fog.attenuation, source.attenuation, sizeof(fog.attenuation));
    const float span = TorchedSpan(torchedReach);
    const float fogPower = std::isfinite(mapIntensity) && mapIntensity >= 0.0f ? mapIntensity : 1.0f;
    const float equalize = std::isfinite(fileEqualize) && fileEqualize > 0.0f ? fileEqualize : 0.0f;
    if (source.torch)
        TorchedFileShading(source.color, source.attenuation, equalize, span, fog.color, fog.attenuation);
    else
    {
        float kept[3];
        TorchedFileShading(source.color, source.attenuation, 1.0f, span, kept, fog.attenuation);
    }
    fog.upload.intensity = fogPower > 0.0f ? fogPower : 0.0f;
    fog.radius = kTorchedFogChord * span;
    return fog;
}

float DistanceSquared(const float* a, const float* b)
{
    const float dx = a[0] - b[0];
    const float dy = a[1] - b[1];
    const float dz = a[2] - b[2];
    return dx * dx + dy * dy + dz * dz;
}

void AppendMapLight(LocalLightInputs& lights, const MapLight& source, uint32_t index, const FileFog& fog,
                    const float* camera)
{
    if (lights.pointLightCount >= kMaxLocalPointLights)
        return;
    LocalPointLight& light = lights.pointLights[lights.pointLightCount];
    light = {};
    std::memcpy(light.position, source.position, sizeof(light.position));
    std::memcpy(light.color, fog.color, sizeof(light.color));
    std::memcpy(light.attenuation, fog.attenuation, sizeof(light.attenuation));
    engine::UploadedPointLightColor(light.color, fog.upload, light.uploadedColor);
    light.cutoff = fog.radius;
    light.enabled = 1;
    light.nativeId = index;
    const float yards = std::sqrt(DistanceSquared(source.position, camera));
    light.farStep = yards - fog.radius > kFarFogLodYards ? 1u : 0u;
    ++lights.pointLightCount;
    ++lights.mapLightCount;
}

void PublishChosen(LocalLightInputs& lights, const std::vector<Candidate>& chosen, const MapLightSet& file,
                   const PointLightUpload& upload, MapLightHold& hold, float fileEqualize, float torchedReach,
                   float mapIntensity, const float* camera)
{
    hold.count = 0;
    for (const Candidate& candidate : chosen)
    {
        if (hold.count >= kViewMapLights || lights.pointLightCount >= kMaxLocalPointLights)
            break;
        hold.index[hold.count++] = candidate.index;
        const MapLight& source = file.lights[candidate.index];
        const FileFog fog = ShadeFileFog(source, upload, fileEqualize, torchedReach, mapIntensity);
        AppendMapLight(lights, source, candidate.index, fog, camera);
    }
}

constexpr float kViewBandNearYards = 40.0f;
constexpr float kViewBandFarYards = 80.0f;

int ViewBand(float distance)
{
    if (distance < kViewBandNearYards)
        return 0;
    if (distance <= kViewBandFarYards)
        return 1;
    return 2;
}

bool AlreadySeated(const std::vector<Candidate>& placed, uint32_t index)
{
    for (const Candidate& kept : placed)
        if (kept.index == index)
            return true;
    return false;
}

std::vector<Candidate> SeatPinnedView(std::vector<Candidate> candidates)
{
    if (candidates.size() <= kViewMapLights)
        return candidates;
    std::vector<Candidate> bands[3];
    for (const Candidate& candidate : candidates)
        bands[candidate.band].push_back(candidate);
    const uint32_t share = kViewMapLights / 3;
    uint32_t base[3] = {};
    uint32_t quota[3] = {};
    uint32_t leftover = kViewMapLights;
    for (int band = 0; band < 3; ++band)
    {
        base[band] = static_cast<uint32_t>(std::min(bands[band].size(), static_cast<size_t>(share)));
        leftover -= base[band];
        quota[band] = base[band];
    }
    const int growOrder[3] = {2, 1, 0};
    for (int step = 0; step < 3; ++step)
    {
        const int band = growOrder[step];
        const uint32_t room = static_cast<uint32_t>(bands[band].size() - base[band]);
        const uint32_t extra = std::min(room, leftover);
        leftover -= extra;
        quota[band] += extra;
    }

    std::vector<Candidate> placed;
    std::vector<Candidate> handoffs;
    std::vector<Candidate> newcomers;
    placed.reserve(kViewMapLights);
    for (const Candidate& candidate : candidates)
    {
        if (candidate.incumbent)
            placed.push_back(candidate);
        else if (candidate.handoff)
            handoffs.push_back(candidate);
        else
            newcomers.push_back(candidate);
    }
    if (placed.size() > kViewMapLights)
    {
        std::sort(placed.begin(), placed.end(), BetterScore);
        placed.resize(kViewMapLights);
    }

    std::sort(newcomers.begin(), newcomers.end(), BetterScore);
    for (const Candidate& neu : newcomers)
    {
        int weakest = -1;
        for (int i = 0; i < static_cast<int>(placed.size()); ++i)
        {
            if (!placed[static_cast<size_t>(i)].incumbent || placed[static_cast<size_t>(i)].band != neu.band)
                continue;
            if (weakest < 0 || BetterScore(placed[static_cast<size_t>(weakest)], placed[static_cast<size_t>(i)]))
                weakest = i;
        }
        if (weakest < 0)
            continue;
        if (!(neu.score > placed[static_cast<size_t>(weakest)].score * kSameBandChallenge))
            continue;
        Candidate taken = neu;
        taken.incumbent = false;
        taken.handoff = false;
        placed[static_cast<size_t>(weakest)] = taken;
    }

    std::sort(handoffs.begin(), handoffs.end(), BetterScore);
    std::vector<Candidate> pending;
    for (const Candidate& hand : handoffs)
    {
        if (placed.size() < kViewMapLights)
            placed.push_back(hand);
        else
            pending.push_back(hand);
    }
    for (const Candidate& hand : pending)
    {
        int weakest = -1;
        for (int i = 0; i < static_cast<int>(placed.size()); ++i)
        {
            if (placed[static_cast<size_t>(i)].band != hand.band)
                continue;
            if (weakest < 0)
            {
                weakest = i;
                continue;
            }
            const float here = placed[static_cast<size_t>(i)].distance;
            const float held = placed[static_cast<size_t>(weakest)].distance;
            if (here > held || (here == held && placed[static_cast<size_t>(i)].index >
                                                  placed[static_cast<size_t>(weakest)].index))
                weakest = i;
        }
        if (weakest < 0)
            continue;
        if (!(hand.distance < placed[static_cast<size_t>(weakest)].distance))
            continue;
        Candidate taken = hand;
        taken.handoff = false;
        placed[static_cast<size_t>(weakest)] = taken;
    }

    std::vector<Candidate> pool[3];
    for (const Candidate& neu : newcomers)
    {
        if (!AlreadySeated(placed, neu.index))
            pool[neu.band].push_back(neu);
    }
    for (int band = 0; band < 3; ++band)
        std::sort(pool[band].begin(), pool[band].end(), BetterScore);
    uint32_t occupied[3] = {};
    for (const Candidate& kept : placed)
        if (kept.band >= 0 && kept.band < 3)
            ++occupied[kept.band];
    uint32_t holes = placed.size() >= kViewMapLights
                         ? 0u
                         : static_cast<uint32_t>(kViewMapLights - placed.size());
    for (int step = 0; step < 3 && holes > 0; ++step)
    {
        const int band = growOrder[step];
        const uint32_t room = quota[band] > occupied[band] ? quota[band] - occupied[band] : 0u;
        uint32_t take = std::min(room, holes);
        take = std::min(take, static_cast<uint32_t>(pool[band].size()));
        for (uint32_t n = 0; n < take; ++n)
            placed.push_back(pool[band][n]);
        occupied[band] += take;
        holes -= take;
    }
    if (placed.size() > kViewMapLights)
        placed.resize(kViewMapLights);
    return placed;
}

struct ProximityLamp
{
    uint32_t index = 0;
    float distanceSq = 0.0f;
    float radius = 0.0f;
};

bool CloserLamp(const ProximityLamp& a, const ProximityLamp& b)
{
    if (a.distanceSq != b.distanceSq)
        return a.distanceSq < b.distanceSq;
    return a.index < b.index;
}

struct LampFog
{
    bool usable = false;
    float radius = 0.0f;
    float distanceSq = 0.0f;
};

void SeatRadius(const std::vector<LampFog>& measured, const uint32_t* previous, uint32_t previousCount, int budget,
                std::vector<ProximityLamp>& staying, std::vector<uint32_t>& handoff)
{
    staying.clear();
    handoff.clear();
    if (budget < 0)
        budget = 0;
    if (budget > static_cast<int>(kProximityMapLights))
        budget = static_cast<int>(kProximityMapLights);
    std::vector<uint8_t> was(measured.size(), 0);
    for (uint32_t n = 0; n < previousCount; ++n)
        if (previous[n] < was.size())
            was[previous[n]] = 1;
    std::vector<ProximityLamp> entering;
    entering.reserve(measured.size());
    for (uint32_t index = 0; index < measured.size(); ++index)
    {
        const LampFog& fog = measured[index];
        if (!fog.usable || !(fog.radius > 0.0f))
            continue;
        const float stayRadius = fog.radius * kRadiusStayScale;
        ProximityLamp lamp;
        lamp.index = index;
        lamp.distanceSq = fog.distanceSq;
        lamp.radius = fog.radius;
        if (was[index] != 0 && fog.distanceSq <= stayRadius * stayRadius)
            staying.push_back(lamp);
        else if (fog.distanceSq <= fog.radius * fog.radius)
            entering.push_back(lamp);
    }
    std::sort(staying.begin(), staying.end(), CloserLamp);
    std::sort(entering.begin(), entering.end(), CloserLamp);
    if (static_cast<int>(staying.size()) > budget)
        staying.resize(static_cast<size_t>(budget));
    for (const ProximityLamp& lamp : entering)
    {
        if (static_cast<int>(staying.size()) >= budget)
            break;
        staying.push_back(lamp);
    }
    if (budget > 0 && static_cast<int>(staying.size()) == budget)
    {
        const float scaleSq = kMapLightIncumbentScale * kMapLightIncumbentScale;
        for (const ProximityLamp& neu : entering)
        {
            bool already = false;
            for (const ProximityLamp& kept : staying)
                already = already || kept.index == neu.index;
            if (already)
                continue;
            int farthest = 0;
            for (int i = 1; i < static_cast<int>(staying.size()); ++i)
                if (CloserLamp(staying[static_cast<size_t>(farthest)], staying[static_cast<size_t>(i)]))
                    farthest = i;
            if (!(neu.distanceSq * scaleSq < staying[static_cast<size_t>(farthest)].distanceSq))
                break;
            staying[static_cast<size_t>(farthest)] = neu;
        }
    }
    std::vector<uint8_t> now(measured.size(), 0);
    for (const ProximityLamp& lamp : staying)
        if (lamp.index < now.size())
            now[lamp.index] = 1;
    for (uint32_t n = 0; n < previousCount; ++n)
    {
        const uint32_t index = previous[n];
        if (index >= measured.size() || now[index] != 0 || !measured[index].usable)
            continue;
        handoff.push_back(index);
    }
}
}

namespace
{
bool RejectMapLights(std::FILE* file, MapLightSet& out, const char* path)
{
    out.lights.clear();
    out.rooms.clear();
    ResetTorchedLinkGrid();
    if (file)
        std::fclose(file);
    VF_LOG_ERROR("map lights %s rejected", path);
    return false;
}

void KeepDiskLight(const DiskRecord& disk, uint32_t flags, MapLightSet& out)
{
    if (!Finite3(disk.position) || !Finite3(disk.color) || !Finite3(disk.attenuation) ||
        !std::isfinite(disk.radius) || !(disk.radius > 0.0f))
        return;
    if (disk.attenuation[0] == 0.0f && disk.attenuation[1] == 0.0f && disk.attenuation[2] == 0.0f)
        return;
    MapLight light;
    light.mapId = disk.mapId;
    std::memcpy(light.position, disk.position, sizeof(light.position));
    std::memcpy(light.color, disk.color, sizeof(light.color));
    std::memcpy(light.attenuation, disk.attenuation, sizeof(light.attenuation));
    light.radius = std::min(disk.radius, kMapLightRadiusCap);
    light.interior = (flags & kMapLightInteriorFlag) != 0;
    light.torch = (flags & kMapLightTorchFlag) != 0;
    out.lights.push_back(light);
}
}

bool LoadMapLights(const std::string& path, MapLightSet& out)
{
    NotifyMapLightsReleased();
    out.lights.clear();
    out.rooms.clear();
    std::FILE* file = std::fopen(path.c_str(), "rb");
    if (!file)
    {
        VF_LOG_INFO("no map lights at %s", path.c_str());
        return false;
    }
    char magic[4] = {};
    uint32_t version = 0;
    uint32_t count = 0;
    const bool header = std::fread(magic, 1, 4, file) == 4 && std::fread(&version, 4, 1, file) == 1 &&
                        std::fread(&count, 4, 1, file) == 1;
    if (!header || std::memcmp(magic, kMagic, 4) != 0 || (version != kVersion && version != kVersionWithRooms))
        return RejectMapLights(file, out, path.c_str());
    uint32_t boxCount = 0;
    if (version == kVersionWithRooms && std::fread(&boxCount, 4, 1, file) != 1)
        return RejectMapLights(file, out, path.c_str());
    if (count > kMaxMapLightRecords || boxCount > kMaxMapLightRooms)
        return RejectMapLights(file, out, path.c_str());
    out.lights.reserve(count);
    for (uint32_t i = 0; i < count; ++i)
    {
        DiskRecord disk = {};
        uint32_t flags = 0;
        if (version == kVersionWithRooms)
        {
            DiskLight packed = {};
            if (std::fread(&packed, sizeof(packed), 1, file) != 1)
                return RejectMapLights(file, out, path.c_str());
            disk = packed.body;
            flags = packed.flags;
        }
        else if (std::fread(&disk, sizeof(disk), 1, file) != 1)
            return RejectMapLights(file, out, path.c_str());
        KeepDiskLight(disk, flags, out);
    }
    out.rooms.reserve(boxCount);
    for (uint32_t i = 0; i < boxCount; ++i)
    {
        DiskRoom disk = {};
        if (std::fread(&disk, sizeof(disk), 1, file) != 1)
            return RejectMapLights(file, out, path.c_str());
        if (!Finite3(disk.minCorner) || !Finite3(disk.maxCorner))
            return RejectMapLights(file, out, path.c_str());
        MapLightRoomBox box;
        box.mapId = disk.mapId;
        std::memcpy(box.minCorner, disk.minCorner, sizeof(box.minCorner));
        std::memcpy(box.maxCorner, disk.maxCorner, sizeof(box.maxCorner));
        for (int axis = 0; axis < 3; ++axis)
        {
            if (box.minCorner[axis] > box.maxCorner[axis])
            {
                const float swap = box.minCorner[axis];
                box.minCorner[axis] = box.maxCorner[axis];
                box.maxCorner[axis] = swap;
            }
        }
        out.rooms.push_back(box);
    }
    std::fclose(file);
    ResetTorchedLinkGrid();
    VF_LOG_INFO("map lights: %u records, %u rooms from %s", static_cast<unsigned>(out.lights.size()),
                static_cast<unsigned>(out.rooms.size()), path.c_str());
    return true;
}

MapLightSet& GlobalMapLights()
{
    static MapLightSet set;
    return set;
}

float MapLightRuntimeRadius(const MapLight& light, const PointLightUpload& upload)
{
    PointLightUpload reach = upload;
    reach.intensity = 1.0f;
    float uploaded[3];
    engine::UploadedPointLightColor(light.color, reach, uploaded);
    const float cutoff = engine::PointLightCutoff(uploaded, light.attenuation);
    if (!(cutoff > 0.0f) || !(light.radius > 0.0f))
        return 0.0f;
    return std::min(light.radius, cutoff);
}

namespace
{
bool LiveIdHeld(const MapLightHold& hold, uintptr_t id)
{
    if (id == 0)
        return false;
    for (uint32_t i = 0; i < hold.liveCount && i < kMaxLivePointLights; ++i)
        if (hold.liveId[i] == id)
            return true;
    return false;
}

struct LiveRank
{
    const std::vector<LocalPointLight>* pool;
    const float* camera;

    bool operator()(uint32_t a, uint32_t b) const
    {
        return engine::Precedes((*pool)[a], (*pool)[b], camera);
    }
};

void RememberLiveSeats(MapLightHold& hold, const LocalLightInputs& lights)
{
    hold.liveCount = 0;
    const uint32_t live = std::min(lights.pointLightCount, kMaxLivePointLights);
    for (uint32_t i = 0; i < live; ++i)
    {
        const uintptr_t id = lights.pointLights[i].nativeId;
        if (id == 0 || hold.liveCount >= kMaxLivePointLights)
            continue;
        bool seen = false;
        for (uint32_t j = 0; j < hold.liveCount; ++j)
            seen = seen || hold.liveId[j] == id;
        if (!seen)
            hold.liveId[hold.liveCount++] = id;
    }
}

bool YieldsToLive(const MapLight& source, const LocalLightInputs& live)
{
    if (source.torch)
        return false;
    const float limit = kFileLiveYieldYards * kFileLiveYieldYards;
    const uint32_t count = std::min(live.pointLightCount, kClientFogLights);
    for (uint32_t i = 0; i < count; ++i)
        if (DistanceSquared(source.position, live.pointLights[i].position) <= limit)
            return true;
    return false;
}

void SeatLiveFog(LocalLightInputs& lights, const FrameInputs& frame, MapLightHold& hold)
{
    ClearClientFogCandidates();
    std::vector<LocalPointLight> pool;
    pool.reserve(kMaxLivePointLights);
    for (uint32_t i = 0; i < lights.pointLightCount && i < kMaxLivePointLights; ++i)
    {
        lights.pointLights[i].farStep = 0;
        pool.push_back(lights.pointLights[i]);
    }

    std::vector<uint32_t> chosen;
    chosen.reserve(kClientFogLights);
    const LiveRank rank{&pool, frame.camPos};
    if (pool.size() <= kClientFogLights)
    {
        for (uint32_t i = 0; i < static_cast<uint32_t>(pool.size()); ++i)
            chosen.push_back(i);
    }
    else
    {
        std::vector<uint32_t> incumbents;
        std::vector<uint32_t> newcomers;
        incumbents.reserve(pool.size());
        newcomers.reserve(pool.size());
        for (uint32_t i = 0; i < static_cast<uint32_t>(pool.size()); ++i)
            (LiveIdHeld(hold, pool[i].nativeId) ? incumbents : newcomers).push_back(i);
        std::sort(incumbents.begin(), incumbents.end(), rank);
        std::sort(newcomers.begin(), newcomers.end(), rank);
        for (uint32_t index : incumbents)
        {
            if (chosen.size() >= kClientFogLights)
                break;
            chosen.push_back(index);
        }
        for (uint32_t index : newcomers)
        {
            if (chosen.size() >= kClientFogLights)
                break;
            chosen.push_back(index);
        }
        for (uint32_t index : newcomers)
        {
            if (chosen.empty())
                break;
            bool already = false;
            for (uint32_t kept : chosen)
                already = already || kept == index;
            if (already)
                continue;
            uint32_t weakest = 0;
            for (uint32_t n = 1; n < static_cast<uint32_t>(chosen.size()); ++n)
                if (engine::Precedes(pool[chosen[weakest]], pool[chosen[n]], frame.camPos))
                    weakest = n;
            const double challenger = engine::LightPriority(pool[index], frame.camPos);
            const double seated = engine::LightPriority(pool[chosen[weakest]], frame.camPos);
            if (!(challenger > seated * static_cast<double>(kMapLightIncumbentScale)))
                continue;
            chosen[weakest] = index;
        }
    }

    std::sort(chosen.begin(), chosen.end(), rank);
    lights.pointLightCount = 0;
    for (uint32_t index : chosen)
    {
        if (lights.pointLightCount >= kClientFogLights)
            break;
        lights.pointLights[lights.pointLightCount++] = pool[index];
    }
    RememberLiveSeats(hold, lights);
}
}

void SelectSharedPointLights(FrameInputs& frame, bool localLights, bool mapLights, const MapLightSet& lights,
                             const PointLightUpload& upload, MapLightHold& hold, int proximityLights,
                             float fileEqualize, float torchedReach, float mapIntensity)
{
    if (!localLights)
    {
        frame.localLights.pointLightCount = 0;
        frame.localLights.mapLightCount = 0;
        frame.localLights.mapRecordCount = 0;
        hold.count = 0;
        hold.liveCount = 0;
        hold.radiusCount = 0;
        ClearClientFogCandidates();
        return;
    }
    frame.localLights.mapLightCount = 0;
    frame.localLights.mapRecordCount = 0;
    if (hold.mapId != frame.mapId)
    {
        hold.mapId = frame.mapId;
        hold.count = 0;
        hold.liveCount = 0;
        hold.radiusCount = 0;
    }
    if (!UsableProjection(frame.glProjection) || !Finite3(frame.camPos))
    {
        hold.count = 0;
        hold.radiusCount = 0;
        ClearClientFogCandidates();
        return;
    }
    KeepLiveLightsInView(frame.localLights, frame, hold);
    SeatLiveFog(frame.localLights, frame, hold);
    for (const MapLight& light : lights.lights)
    {
        if (light.mapId < 0 || light.mapId != frame.mapId)
            continue;
        ++frame.localLights.mapRecordCount;
    }
    if (!mapLights)
    {
        hold.count = 0;
        hold.radiusCount = 0;
        return;
    }

    const float nearPlane = ViewNear(frame.glProjection);
    int budget = proximityLights;
    if (budget < 0)
        budget = 0;
    if (budget > static_cast<int>(kProximityMapLights))
        budget = static_cast<int>(kProximityMapLights);

    std::vector<uint32_t> previousView(hold.index, hold.index + hold.count);
    std::vector<uint32_t> previousRadius(hold.radiusIndex, hold.radiusIndex + hold.radiusCount);
    std::vector<LampFog> measured(lights.lights.size());
    for (uint32_t index = 0; index < lights.lights.size(); ++index)
    {
        const MapLight& source = lights.lights[index];
        if (source.mapId < 0 || source.mapId != frame.mapId)
            continue;
        if (YieldsToLive(source, frame.localLights))
            continue;
        const FileFog fog = ShadeFileFog(source, upload, fileEqualize, torchedReach, mapIntensity);
        if (!(fog.radius > 0.0f))
            continue;
        measured[index].usable = true;
        measured[index].radius = fog.radius;
        measured[index].distanceSq = DistanceSquared(source.position, frame.camPos);
    }

    std::vector<ProximityLamp> covering;
    std::vector<uint32_t> handoff;
    SeatRadius(measured, previousRadius.data(), static_cast<uint32_t>(previousRadius.size()), budget, covering,
               handoff);
    std::vector<uint8_t> inRadius(lights.lights.size(), 0);
    std::vector<uint8_t> wasView(lights.lights.size(), 0);
    std::vector<uint8_t> wasHandoff(lights.lights.size(), 0);
    for (const ProximityLamp& lamp : covering)
        if (lamp.index < inRadius.size())
            inRadius[lamp.index] = 1;
    for (uint32_t index : previousView)
        if (index < wasView.size())
            wasView[index] = 1;
    for (uint32_t index : handoff)
        if (index < wasHandoff.size())
            wasHandoff[index] = 1;

    std::vector<Candidate> candidates;
    candidates.reserve(lights.lights.size());
    for (uint32_t index = 0; index < lights.lights.size(); ++index)
    {
        if (inRadius[index] != 0 || !measured[index].usable)
            continue;
        const MapLight& source = lights.lights[index];
        const float radius = measured[index].radius;
        const bool fromView = wasView[index] != 0;
        const bool fromHandoff = wasHandoff[index] != 0 && !fromView;
        float view[3];
        ViewOffset(source.position, frame.camPos, frame.cameraRelativeView, view);
        const float admit = fromView || fromHandoff ? radius * kMapLightIncumbentScale : radius;
        if (!SphereInView(view, admit, frame.glProjection, frame.farClip))
            continue;
        const float distance = std::sqrt(view[0] * view[0] + view[1] * view[1] + view[2] * view[2]);
        Candidate candidate;
        candidate.index = index;
        candidate.score = ReachScore(radius, distance, nearPlane);
        candidate.radius = radius;
        candidate.distance = distance;
        candidate.band = ViewBand(distance);
        candidate.incumbent = fromView;
        candidate.handoff = fromHandoff;
        candidates.push_back(candidate);
    }
    const std::vector<Candidate> chosen = SeatPinnedView(std::move(candidates));
    PublishChosen(frame.localLights, chosen, lights, upload, hold, fileEqualize, torchedReach, mapIntensity,
                  frame.camPos);
    hold.radiusCount = static_cast<uint32_t>(covering.size());
    for (uint32_t i = 0; i < hold.radiusCount && i < kProximityMapLights; ++i)
        hold.radiusIndex[i] = covering[i].index;
    for (const ProximityLamp& lamp : covering)
    {
        const MapLight& source = lights.lights[lamp.index];
        const FileFog fog = ShadeFileFog(source, upload, fileEqualize, torchedReach, mapIntensity);
        AppendMapLight(frame.localLights, source, lamp.index, fog, frame.camPos);
    }
}
