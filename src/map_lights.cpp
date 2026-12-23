#include "map_lights.h"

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

struct DiskRecord
{
    int32_t mapId;
    float position[3];
    float color[3];
    float attenuation[3];
    float radius;
};

static_assert(sizeof(DiskRecord) == 44, "map light record is 44 bytes");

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

float ViewScore(float radius, float depth, float nearPlane)
{
    return radius / std::max(depth, nearPlane);
}

struct Candidate
{
    uint32_t index = 0;
    float score = 0.0f;
    float radius = 0.0f;
    float position[3] = {};
    float view[3] = {};
    int cell = -1;
    bool incumbent = false;
};

bool Stacked(const Candidate& candidate, const Candidate& chosen)
{
    const float dx = candidate.position[0] - chosen.position[0];
    const float dy = candidate.position[1] - chosen.position[1];
    const float dz = candidate.position[2] - chosen.position[2];
    const float limit = 0.5f * chosen.radius;
    return dx * dx + dy * dy + dz * dz < limit * limit;
}

bool StackedAgainst(const Candidate& candidate, const std::vector<Candidate>& chosen, int ignore)
{
    for (int i = 0; i < static_cast<int>(chosen.size()); ++i)
    {
        if (i == ignore)
            continue;
        if (Stacked(candidate, chosen[static_cast<size_t>(i)]))
            return true;
    }
    return false;
}

int GridColumns(uint32_t spare)
{
    int columns = 1;
    while (static_cast<uint32_t>(columns * columns) < spare)
        ++columns;
    return columns;
}

int CellOf(const float* view, const float* proj, int columns, int rows)
{
    float depth = view[2];
    if (!(std::fabs(depth) > 1.0e-3f))
        depth = std::copysign(1.0e-3f, depth == 0.0f ? 1.0f : depth);
    const float ndcX = std::clamp(view[0] / depth * proj[0] + proj[8], -1.0f, 1.0f);
    const float ndcY = std::clamp(view[1] / depth * proj[5] + proj[9], -1.0f, 1.0f);
    const int column = std::min(columns - 1, static_cast<int>((ndcX + 1.0f) * 0.5f * static_cast<float>(columns)));
    const int row = std::min(rows - 1, static_cast<int>((ndcY + 1.0f) * 0.5f * static_cast<float>(rows)));
    return row * columns + column;
}

bool BetterScore(const Candidate& a, const Candidate& b)
{
    if (a.score != b.score)
        return a.score > b.score;
    return a.index < b.index;
}

void KeepLiveLightsInView(LocalLightInputs& lights, const FrameInputs& frame)
{
    uint32_t kept = 0;
    for (uint32_t i = 0; i < lights.pointLightCount && i < kMaxLocalPointLights; ++i)
    {
        float view[3];
        ViewOffset(lights.pointLights[i].position, frame.camPos, frame.cameraRelativeView, view);
        if (!SphereInView(view, lights.pointLights[i].cutoff, frame.glProjection, frame.farClip))
            continue;
        lights.pointLights[kept++] = lights.pointLights[i];
    }
    lights.pointLightCount = kept;
    lights.mapLightCount = 0;
}

void AppendMapLight(LocalLightInputs& lights, const MapLight& source, uint32_t index, float radius,
                    const PointLightUpload& upload)
{
    if (lights.pointLightCount >= kMaxLocalPointLights)
        return;
    LocalPointLight& light = lights.pointLights[lights.pointLightCount];
    light = {};
    std::memcpy(light.position, source.position, sizeof(light.position));
    std::memcpy(light.color, source.color, sizeof(light.color));
    std::memcpy(light.attenuation, source.attenuation, sizeof(light.attenuation));
    engine::UploadedPointLightColor(light.color, upload, light.uploadedColor);
    light.cutoff = radius;
    light.enabled = 1;
    light.nativeId = index;
    ++lights.pointLightCount;
    ++lights.mapLightCount;
}

void PublishChosen(LocalLightInputs& lights, const std::vector<Candidate>& chosen, const MapLightSet& file,
                   const PointLightUpload& upload, MapLightHold& hold)
{
    hold.count = 0;
    for (const Candidate& candidate : chosen)
    {
        if (hold.count >= kMaxLocalPointLights || lights.pointLightCount >= kMaxLocalPointLights)
            break;
        hold.index[hold.count++] = candidate.index;
        AppendMapLight(lights, file.lights[candidate.index], candidate.index, candidate.radius, upload);
    }
}

void ChooseMapLights(LocalLightInputs& lights, const std::vector<Candidate>& candidates, uint32_t spare,
                     const MapLightSet& file, const PointLightUpload& upload, const float* proj, MapLightHold& hold)
{
    if (candidates.size() <= spare)
    {
        PublishChosen(lights, candidates, file, upload, hold);
        return;
    }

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
    std::vector<Candidate> stackedIncumbents;
    for (const Candidate& candidate : incumbents)
    {
        if (chosen.size() >= spare)
            break;
        if (StackedAgainst(candidate, chosen, -1))
        {
            stackedIncumbents.push_back(candidate);
            continue;
        }
        chosen.push_back(candidate);
    }

    std::vector<Candidate> stackedNewcomers;
    if (chosen.size() < spare && !newcomers.empty())
    {
        const uint32_t open = spare - static_cast<uint32_t>(chosen.size());
        const int columns = GridColumns(open);
        const int rows = (static_cast<int>(open) + columns - 1) / columns;
        std::vector<int> cellTaken(static_cast<size_t>(columns * rows), 0);
        std::vector<Candidate> deferred;
        for (Candidate candidate : newcomers)
        {
            if (chosen.size() >= spare)
                break;
            candidate.cell = CellOf(candidate.view, proj, columns, rows);
            if (StackedAgainst(candidate, chosen, -1) || cellTaken[static_cast<size_t>(candidate.cell)])
            {
                deferred.push_back(candidate);
                continue;
            }
            cellTaken[static_cast<size_t>(candidate.cell)] = 1;
            chosen.push_back(candidate);
        }
        for (const Candidate& candidate : deferred)
        {
            if (chosen.size() >= spare)
                break;
            if (StackedAgainst(candidate, chosen, -1))
            {
                stackedNewcomers.push_back(candidate);
                continue;
            }
            chosen.push_back(candidate);
        }
    }
    for (const Candidate& candidate : stackedIncumbents)
    {
        if (chosen.size() >= spare)
            break;
        chosen.push_back(candidate);
    }
    for (const Candidate& candidate : stackedNewcomers)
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
        if (StackedAgainst(candidate, chosen, weakest))
            continue;
        chosen[static_cast<size_t>(weakest)] = candidate;
    }

    PublishChosen(lights, chosen, file, upload, hold);
}
}

bool LoadMapLights(const std::string& path, MapLightSet& out)
{
    out.lights.clear();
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
    if (!header || std::memcmp(magic, kMagic, 4) != 0 || version != kVersion || count > kMaxMapLightRecords)
    {
        std::fclose(file);
        VF_LOG_ERROR("map lights %s rejected", path.c_str());
        return false;
    }
    out.lights.reserve(count);
    for (uint32_t i = 0; i < count; ++i)
    {
        DiskRecord disk = {};
        if (std::fread(&disk, sizeof(disk), 1, file) != 1)
        {
            out.lights.clear();
            std::fclose(file);
            VF_LOG_ERROR("map lights %s truncated", path.c_str());
            return false;
        }
        if (!Finite3(disk.position) || !Finite3(disk.color) || !Finite3(disk.attenuation) ||
            !std::isfinite(disk.radius) || !(disk.radius > 0.0f))
            continue;
        if (disk.attenuation[0] == 0.0f && disk.attenuation[1] == 0.0f && disk.attenuation[2] == 0.0f)
            continue;
        MapLight light;
        light.mapId = disk.mapId;
        std::memcpy(light.position, disk.position, sizeof(light.position));
        std::memcpy(light.color, disk.color, sizeof(light.color));
        std::memcpy(light.attenuation, disk.attenuation, sizeof(light.attenuation));
        light.radius = std::min(disk.radius, kMapLightRadiusCap);
        out.lights.push_back(light);
    }
    std::fclose(file);
    VF_LOG_INFO("map lights: %u records from %s", static_cast<unsigned>(out.lights.size()), path.c_str());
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

void SelectSharedPointLights(FrameInputs& frame, bool localLights, bool mapLights, const MapLightSet& lights,
                             const PointLightUpload& upload, MapLightHold& hold)
{
    if (!localLights)
    {
        frame.localLights.pointLightCount = 0;
        frame.localLights.mapLightCount = 0;
        frame.localLights.mapRecordCount = 0;
        hold.count = 0;
        return;
    }
    frame.localLights.mapLightCount = 0;
    frame.localLights.mapRecordCount = 0;
    if (hold.mapId != frame.mapId)
    {
        hold.mapId = frame.mapId;
        hold.count = 0;
    }
    if (!UsableProjection(frame.glProjection) || !Finite3(frame.camPos))
    {
        hold.count = 0;
        return;
    }
    KeepLiveLightsInView(frame.localLights, frame);
    for (const MapLight& light : lights.lights)
    {
        if (light.mapId < 0 || light.mapId != frame.mapId)
            continue;
        ++frame.localLights.mapRecordCount;
    }
    if (!mapLights || frame.localLights.pointLightCount >= kMaxLocalPointLights)
    {
        hold.count = 0;
        return;
    }

    const float nearPlane = ViewNear(frame.glProjection);
    std::vector<uint8_t> incumbent(lights.lights.size(), 0);
    for (uint32_t i = 0; i < hold.count; ++i)
        if (hold.index[i] < lights.lights.size())
            incumbent[hold.index[i]] = 1;

    std::vector<Candidate> candidates;
    candidates.reserve(lights.lights.size());
    for (uint32_t index = 0; index < lights.lights.size(); ++index)
    {
        const MapLight& source = lights.lights[index];
        if (source.mapId < 0 || source.mapId != frame.mapId)
            continue;
        const float radius = MapLightRuntimeRadius(source, upload);
        float view[3];
        ViewOffset(source.position, frame.camPos, frame.cameraRelativeView, view);
        if (!SphereInView(view, kMapLightViewRadius, frame.glProjection, frame.farClip))
            continue;
        Candidate candidate;
        candidate.index = index;
        candidate.score = ViewScore(radius, view[2], nearPlane);
        candidate.radius = radius;
        std::memcpy(candidate.position, source.position, sizeof(candidate.position));
        std::memcpy(candidate.view, view, sizeof(candidate.view));
        candidate.incumbent = incumbent[index] != 0;
        candidates.push_back(candidate);
    }
    const uint32_t spare = kMaxLocalPointLights - frame.localLights.pointLightCount;
    ChooseMapLights(frame.localLights, candidates, spare, lights, upload, frame.glProjection, hold);
}
