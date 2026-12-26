#include "map_lights.h"

#include "client_lights.h"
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
    bool incumbent = false;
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

FileFog ShadeFileFog(const MapLight& source, const PointLightUpload& mapUpload, float markedIntensity,
                     float fileEqualize, float torchedReach, float localIntensity, float unmarkedIntensity)
{
    FileFog fog;
    fog.upload = mapUpload;
    std::memcpy(fog.color, source.color, sizeof(fog.color));
    std::memcpy(fog.attenuation, source.attenuation, sizeof(fog.attenuation));
    const float span = TorchedSpan(torchedReach);
    const float brightness = std::isfinite(markedIntensity) && markedIntensity > 0.0f ? markedIntensity : 0.0f;
    const float plain =
        std::isfinite(unmarkedIntensity) && unmarkedIntensity >= 0.0f ? unmarkedIntensity : brightness;
    if (source.torch)
    {
        const float equalize = std::isfinite(fileEqualize) && fileEqualize > 0.0f ? fileEqualize : 0.0f;
        TorchedFileShading(source.color, source.attenuation, brightness * equalize, span, fog.color, fog.attenuation);
        fog.upload.intensity = std::isfinite(localIntensity) && localIntensity > 0.0f ? localIntensity : 0.0f;
        fog.radius = kTorchedFogChord * span;
        return fog;
    }
    float kept[3];
    TorchedFileShading(source.color, source.attenuation, 1.0f, span, kept, fog.attenuation);
    fog.upload.intensity = plain > 0.0f ? plain : 0.0f;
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
                   const PointLightUpload& upload, MapLightHold& hold, float markedIntensity, float fileEqualize,
                   float torchedReach, float localIntensity, float unmarkedIntensity, const float* camera)
{
    hold.count = 0;
    for (const Candidate& candidate : chosen)
    {
        if (hold.count >= kViewMapLights || lights.pointLightCount >= kMaxLocalPointLights)
            break;
        hold.index[hold.count++] = candidate.index;
        const MapLight& source = file.lights[candidate.index];
        const FileFog fog = ShadeFileFog(source, upload, markedIntensity, fileEqualize, torchedReach, localIntensity,
                                         unmarkedIntensity);
        AppendMapLight(lights, source, candidate.index, fog, camera);
    }
}

std::vector<Candidate> FillQuota(std::vector<Candidate> candidates, uint32_t spare)
{
    if (candidates.size() <= spare)
        return candidates;
    std::vector<Candidate> incumbents;
    std::vector<Candidate> newcomers;
    incumbents.reserve(candidates.size());
    newcomers.reserve(candidates.size());
    for (const Candidate& candidate : candidates)
        (candidate.incumbent ? incumbents : newcomers).push_back(candidate);
    std::sort(incumbents.begin(), incumbents.end(), BetterScore);
    std::sort(newcomers.begin(), newcomers.end(), BetterScore);
    std::vector<Candidate> chosen;
    chosen.reserve(spare);
    for (const Candidate& candidate : incumbents)
    {
        if (chosen.size() >= spare)
            break;
        chosen.push_back(candidate);
    }
    for (const Candidate& candidate : newcomers)
    {
        if (chosen.size() >= spare)
            break;
        chosen.push_back(candidate);
    }
    for (const Candidate& candidate : newcomers)
    {
        if (chosen.empty())
            break;
        bool already = false;
        for (const Candidate& kept : chosen)
            already = already || kept.index == candidate.index;
        if (already)
            continue;
        int weakest = 0;
        for (int i = 1; i < static_cast<int>(chosen.size()); ++i)
            if (BetterScore(chosen[static_cast<size_t>(weakest)], chosen[static_cast<size_t>(i)]))
                weakest = i;
        if (!(candidate.score > chosen[static_cast<size_t>(weakest)].score * kMapLightIncumbentScale))
            continue;
        chosen[static_cast<size_t>(weakest)] = candidate;
    }
    return chosen;
}

constexpr float kViewBandNearYards = 40.0f;
constexpr float kViewBandFarYards = 80.0f;

std::vector<Candidate> SeatViewBands(std::vector<Candidate> candidates)
{
    if (candidates.size() <= kViewMapLights)
        return candidates;
    std::vector<Candidate> nearBand;
    std::vector<Candidate> midBand;
    std::vector<Candidate> farBand;
    for (const Candidate& candidate : candidates)
    {
        if (candidate.distance < kViewBandNearYards)
            nearBand.push_back(candidate);
        else if (candidate.distance <= kViewBandFarYards)
            midBand.push_back(candidate);
        else
            farBand.push_back(candidate);
    }
    const uint32_t share = kViewMapLights / 3;
    const auto base = [share](const std::vector<Candidate>& band) {
        return static_cast<uint32_t>(std::min(band.size(), static_cast<size_t>(share)));
    };
    const uint32_t baseNear = base(nearBand);
    const uint32_t baseMid = base(midBand);
    const uint32_t baseFar = base(farBand);
    uint32_t leftover = kViewMapLights - baseNear - baseMid - baseFar;
    const auto grow = [&leftover](const std::vector<Candidate>& band, uint32_t taken) {
        const uint32_t room = static_cast<uint32_t>(band.size() - taken);
        const uint32_t extra = std::min(room, leftover);
        leftover -= extra;
        return taken + extra;
    };
    const uint32_t farQuota = grow(farBand, baseFar);
    const uint32_t midQuota = grow(midBand, baseMid);
    const uint32_t nearQuota = grow(nearBand, baseNear);
    std::vector<Candidate> chosen;
    chosen.reserve(kViewMapLights);
    const auto append = [&chosen](std::vector<Candidate> band, uint32_t quota) {
        const std::vector<Candidate> kept = FillQuota(std::move(band), quota);
        chosen.insert(chosen.end(), kept.begin(), kept.end());
    };
    append(std::move(farBand), farQuota);
    append(std::move(midBand), midQuota);
    append(std::move(nearBand), nearQuota);
    return chosen;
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
                             float markedIntensity, float fileEqualize, float torchedReach, float localIntensity,
                             float unmarkedIntensity)
{
    if (!localLights)
    {
        frame.localLights.pointLightCount = 0;
        frame.localLights.mapLightCount = 0;
        frame.localLights.mapRecordCount = 0;
        hold.count = 0;
        hold.liveCount = 0;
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
    }
    if (!UsableProjection(frame.glProjection) || !Finite3(frame.camPos))
    {
        hold.count = 0;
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
        return;
    }

    const float nearPlane = ViewNear(frame.glProjection);
    int budget = proximityLights;
    if (budget < 0)
        budget = 0;
    if (budget > static_cast<int>(kProximityMapLights))
        budget = static_cast<int>(kProximityMapLights);

    std::vector<ProximityLamp> covering;
    covering.reserve(lights.lights.size());
    for (uint32_t index = 0; index < lights.lights.size(); ++index)
    {
        const MapLight& source = lights.lights[index];
        if (source.mapId < 0 || source.mapId != frame.mapId)
            continue;
        if (YieldsToLive(source, frame.localLights))
            continue;
        const FileFog fog = ShadeFileFog(source, upload, markedIntensity, fileEqualize, torchedReach, localIntensity,
                                         unmarkedIntensity);
        if (!(fog.radius > 0.0f))
            continue;
        const float distanceSq = DistanceSquared(source.position, frame.camPos);
        if (distanceSq > fog.radius * fog.radius)
            continue;
        ProximityLamp lamp;
        lamp.index = index;
        lamp.distanceSq = distanceSq;
        lamp.radius = fog.radius;
        covering.push_back(lamp);
    }
    std::sort(covering.begin(), covering.end(), CloserLamp);
    if (static_cast<int>(covering.size()) > budget)
        covering.resize(static_cast<size_t>(budget));

    std::vector<uint8_t> seated(lights.lights.size(), 0);
    for (const ProximityLamp& lamp : covering)
        seated[lamp.index] = 1;

    std::vector<uint8_t> incumbent(lights.lights.size(), 0);
    for (uint32_t i = 0; i < hold.count; ++i)
        if (hold.index[i] < lights.lights.size())
            incumbent[hold.index[i]] = 1;

    std::vector<Candidate> candidates;
    candidates.reserve(lights.lights.size());
    for (uint32_t index = 0; index < lights.lights.size(); ++index)
    {
        if (seated[index])
            continue;
        const MapLight& source = lights.lights[index];
        if (source.mapId < 0 || source.mapId != frame.mapId)
            continue;
        if (YieldsToLive(source, frame.localLights))
            continue;
        const FileFog fog = ShadeFileFog(source, upload, markedIntensity, fileEqualize, torchedReach, localIntensity,
                                         unmarkedIntensity);
        const float radius = fog.radius;
        if (!(radius > 0.0f))
            continue;
        float view[3];
        ViewOffset(source.position, frame.camPos, frame.cameraRelativeView, view);
        const float admit = incumbent[index] ? radius * kMapLightIncumbentScale : radius;
        if (!SphereInView(view, admit, frame.glProjection, frame.farClip))
            continue;
        const float distance = std::sqrt(view[0] * view[0] + view[1] * view[1] + view[2] * view[2]);
        Candidate candidate;
        candidate.index = index;
        candidate.score = ReachScore(radius, distance, nearPlane);
        candidate.radius = radius;
        candidate.distance = distance;
        candidate.incumbent = incumbent[index] != 0;
        candidates.push_back(candidate);
    }
    const std::vector<Candidate> chosen = SeatViewBands(std::move(candidates));
    PublishChosen(frame.localLights, chosen, lights, upload, hold, markedIntensity, fileEqualize, torchedReach,
                  localIntensity, unmarkedIntensity, frame.camPos);
    for (const ProximityLamp& lamp : covering)
    {
        const MapLight& source = lights.lights[lamp.index];
        const FileFog fog = ShadeFileFog(source, upload, markedIntensity, fileEqualize, torchedReach, localIntensity,
                                         unmarkedIntensity);
        AppendMapLight(frame.localLights, source, lamp.index, fog, frame.camPos);
    }
}
