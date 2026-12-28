#include "map_lights.h"

#include "client_lights.h"
#include "ground_tint.h"
#include "log.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <unordered_map>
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

bool YieldsToLive(const MapLight& source, const LocalLightInputs& live);

struct FileCandidate
{
    uint32_t index = 0;
    float distance = 0.0f;
    bool shell = false;
    bool admit = false;
    bool stay = false;
};

struct FileSeatPick
{
    uint32_t shell[kProximityMapLights] = {};
    uint32_t shellCount = 0;
    uint32_t view[kViewMapLights] = {};
    uint32_t viewCount = 0;
};

bool CloserCandidate(const FileCandidate& a, const FileCandidate& b)
{
    if (a.distance != b.distance)
        return a.distance < b.distance;
    return a.index < b.index;
}

bool WasViewSeat(const uint32_t* previous, uint32_t count, uint32_t index)
{
    for (uint32_t i = 0; i < count; ++i)
        if (previous[i] == index)
            return true;
    return false;
}

bool KeepFileSeat(const MapLightSet& lights, const LocalLightInputs& live, uint32_t index)
{
    return index < lights.lights.size() && !YieldsToLive(lights.lights[index], live);
}

bool ShellWon(const std::vector<FileCandidate>& shell, uint32_t index)
{
    for (const FileCandidate& candidate : shell)
        if (candidate.index == index)
            return true;
    return false;
}

constexpr float kDegreesToRadians = 0.01745329251994f;
constexpr float kFileSeatCellYards = 64.0f;
constexpr float kFileSeatCoordLimit = 10000000.0f;
constexpr int kFileSeatWindowCells = 96;

struct SeatCell
{
    int mapId = 0;
    int x = 0;
    int y = 0;
    bool operator==(const SeatCell& other) const
    {
        return mapId == other.mapId && x == other.x && y == other.y;
    }
};

struct SeatCellHash
{
    size_t operator()(const SeatCell& cell) const
    {
        size_t value = static_cast<size_t>(cell.mapId);
        value ^= static_cast<size_t>(cell.x) * 0x9E3779B1u;
        value ^= static_cast<size_t>(cell.y) * 0x85EBCA77u;
        return value;
    }
};

struct FileSeatIndex
{
    const MapLightSet* owner = nullptr;
    const MapLight* data = nullptr;
    uint32_t count = 0;
    uint32_t generation = 1;
    uint32_t builtGeneration = 0;
    std::unordered_map<SeatCell, std::vector<uint32_t>, SeatCellHash> cells;
    std::unordered_map<int, uint32_t> mapCounts;
};

FileSeatIndex& SeatIndex()
{
    static FileSeatIndex index;
    return index;
}

bool SeatCoord(float value, int& cell)
{
    if (!std::isfinite(value) || value < -kFileSeatCoordLimit || value > kFileSeatCoordLimit)
        return false;
    cell = static_cast<int>(std::floor(value / kFileSeatCellYards));
    return true;
}

bool SeatCellOf(float x, float y, int mapId, SeatCell& cell)
{
    cell.mapId = mapId;
    return SeatCoord(x, cell.x) && SeatCoord(y, cell.y);
}

void ClearFileSeatIndex()
{
    FileSeatIndex& index = SeatIndex();
    index.owner = nullptr;
    index.data = nullptr;
    index.count = 0;
    index.cells.clear();
    index.mapCounts.clear();
    ++index.generation;
}

void RebuildFileSeatIndex(const MapLightSet& lights)
{
    FileSeatIndex& index = SeatIndex();
    index.cells.clear();
    index.mapCounts.clear();
    index.owner = &lights;
    index.data = lights.lights.empty() ? nullptr : lights.lights.data();
    index.count = static_cast<uint32_t>(lights.lights.size());
    index.builtGeneration = index.generation;
    for (uint32_t lamp = 0; lamp < index.count; ++lamp)
    {
        const MapLight& light = lights.lights[lamp];
        if (light.mapId < 0)
            continue;
        index.mapCounts[light.mapId] += 1;
        SeatCell cell;
        if (!Finite3(light.position) || !SeatCellOf(light.position[0], light.position[1], light.mapId, cell))
            continue;
        index.cells[cell].push_back(lamp);
    }
}

void EnsureFileSeatIndex(const MapLightSet& lights)
{
    FileSeatIndex& index = SeatIndex();
    const MapLight* data = lights.lights.empty() ? nullptr : lights.lights.data();
    const auto count = static_cast<uint32_t>(lights.lights.size());
    const bool sameSet = index.owner == &lights && index.data == data && index.count == count;
    if (sameSet && index.builtGeneration == index.generation)
        return;
    RebuildFileSeatIndex(lights);
}

uint32_t FileSeatMapCount(int mapId)
{
    if (mapId < 0)
        return 0;
    const FileSeatIndex& index = SeatIndex();
    const auto found = index.mapCounts.find(mapId);
    if (found == index.mapCounts.end())
        return 0;
    return found->second;
}

bool InverseViewDelta(const float* view, float vx, float vy, float vz, float* delta)
{
    const float a00 = view[0];
    const float a01 = view[4];
    const float a02 = view[8];
    const float a10 = view[1];
    const float a11 = view[5];
    const float a12 = view[9];
    const float a20 = view[2];
    const float a21 = view[6];
    const float a22 = view[10];
    const float c00 = a11 * a22 - a12 * a21;
    const float c01 = a12 * a20 - a10 * a22;
    const float c02 = a10 * a21 - a11 * a20;
    const float det = a00 * c00 + a01 * c01 + a02 * c02;
    if (!(std::fabs(det) > 1.0e-8f))
        return false;
    const float inv = 1.0f / det;
    const float i00 = c00 * inv;
    const float i01 = (a02 * a21 - a01 * a22) * inv;
    const float i02 = (a01 * a12 - a02 * a11) * inv;
    const float i10 = c01 * inv;
    const float i11 = (a00 * a22 - a02 * a20) * inv;
    const float i12 = (a02 * a10 - a00 * a12) * inv;
    const float i20 = c02 * inv;
    const float i21 = (a01 * a20 - a00 * a21) * inv;
    const float i22 = (a00 * a11 - a01 * a10) * inv;
    delta[0] = i00 * vx + i01 * vy + i02 * vz;
    delta[1] = i10 * vx + i11 * vy + i12 * vz;
    delta[2] = i20 * vx + i21 * vy + i22 * vz;
    return std::isfinite(delta[0]) && std::isfinite(delta[1]) && std::isfinite(delta[2]);
}

float ClampSeatCoord(float value)
{
    if (!std::isfinite(value))
        return 0.0f;
    if (value < -kFileSeatCoordLimit)
        return -kFileSeatCoordLimit;
    if (value > kFileSeatCoordLimit)
        return kFileSeatCoordLimit;
    return value;
}

void IncludePoint(float x, float y, float& minX, float& maxX, float& minY, float& maxY)
{
    if (!std::isfinite(x) || !std::isfinite(y))
        return;
    if (x < minX)
        minX = x;
    if (x > maxX)
        maxX = x;
    if (y < minY)
        minY = y;
    if (y > maxY)
        maxY = y;
}

void ExpandViewWindow(const FrameInputs& frame, float fogRadius, float& minX, float& maxX, float& minY, float& maxY)
{
    const float* proj = frame.glProjection;
    const float stayTan = std::tan(kFileViewStayDegrees * kDegreesToRadians);
    const float denom = 1.0f - stayTan;
    if (!(denom > 0.1f) || !(std::fabs(proj[0]) > 1.0e-4f) || !(std::fabs(proj[5]) > 1.0e-4f))
        return;
    if (!std::isfinite(frame.farClip) || !(frame.farClip > 1.0f))
        return;
    const float depth = (frame.farClip + fogRadius) / denom;
    const float admit = fogRadius + depth * stayTan;
    if (!std::isfinite(depth) || !std::isfinite(admit))
        return;
    const float x0 = -(proj[8] + 1.0f) / proj[0] * depth - admit;
    const float x1 = (1.0f - proj[8]) / proj[0] * depth + admit;
    const float y0 = -(proj[9] + 1.0f) / proj[5] * depth - admit;
    const float y1 = (1.0f - proj[9]) / proj[5] * depth + admit;
    const float xs[2] = {x0, x1};
    const float ys[2] = {y0, y1};
    for (float vx : xs)
    {
        for (float vy : ys)
        {
            float delta[3];
            if (!InverseViewDelta(frame.cameraRelativeView, vx, vy, depth, delta))
                continue;
            IncludePoint(frame.camPos[0] + delta[0], frame.camPos[1] + delta[1], minX, maxX, minY, maxY);
        }
    }
}

void GatherFileLampCandidates(const MapLightSet& lights, const FrameInputs& frame, float fogRadius,
                              const uint32_t* previousView, uint32_t previousViewCount,
                              std::vector<FileCandidate>& out)
{
    out.clear();
    EnsureFileSeatIndex(lights);
    if (frame.mapId < 0 || !Finite3(frame.camPos) || !(fogRadius > 0.0f))
        return;
    const float pad = fogRadius > kFileShellPadYards ? fogRadius : kFileShellPadYards;
    const float shellLimit = fogRadius + pad;
    float minX = frame.camPos[0] - shellLimit;
    float maxX = frame.camPos[0] + shellLimit;
    float minY = frame.camPos[1] - shellLimit;
    float maxY = frame.camPos[1] + shellLimit;
    ExpandViewWindow(frame, fogRadius, minX, maxX, minY, maxY);
    minX = ClampSeatCoord(minX);
    maxX = ClampSeatCoord(maxX);
    minY = ClampSeatCoord(minY);
    maxY = ClampSeatCoord(maxY);
    int cellMinX = 0;
    int cellMaxX = 0;
    int cellMinY = 0;
    int cellMaxY = 0;
    int cameraX = 0;
    int cameraY = 0;
    if (!SeatCoord(frame.camPos[0], cameraX) || !SeatCoord(frame.camPos[1], cameraY))
        return;
    if (!SeatCoord(minX, cellMinX) || !SeatCoord(maxX, cellMaxX) || !SeatCoord(minY, cellMinY) ||
        !SeatCoord(maxY, cellMaxY))
        return;
    if (cellMinX < cameraX - kFileSeatWindowCells)
        cellMinX = cameraX - kFileSeatWindowCells;
    if (cellMaxX > cameraX + kFileSeatWindowCells)
        cellMaxX = cameraX + kFileSeatWindowCells;
    if (cellMinY < cameraY - kFileSeatWindowCells)
        cellMinY = cameraY - kFileSeatWindowCells;
    if (cellMaxY > cameraY + kFileSeatWindowCells)
        cellMaxY = cameraY + kFileSeatWindowCells;
    const float admitTan = std::tan(kFileViewAdmitDegrees * kDegreesToRadians);
    const float stayTan = std::tan(kFileViewStayDegrees * kDegreesToRadians);
    const FileSeatIndex& index = SeatIndex();
    for (int cellY = cellMinY; cellY <= cellMaxY; ++cellY)
    {
        for (int cellX = cellMinX; cellX <= cellMaxX; ++cellX)
        {
            SeatCell cell;
            cell.mapId = frame.mapId;
            cell.x = cellX;
            cell.y = cellY;
            const auto found = index.cells.find(cell);
            if (found == index.cells.end())
                continue;
            for (uint32_t lampIndex : found->second)
            {
                if (lampIndex >= lights.lights.size())
                    continue;
                const MapLight& source = lights.lights[lampIndex];
                if (source.mapId != frame.mapId || !Finite3(source.position))
                    continue;
                const float dx = source.position[0] - frame.camPos[0];
                const float dy = source.position[1] - frame.camPos[1];
                const float dz = source.position[2] - frame.camPos[2];
                const float distanceSq = dx * dx + dy * dy + dz * dz;
                if (!std::isfinite(distanceSq))
                    continue;
                float view[3];
                ViewOffset(source.position, frame.camPos, frame.cameraRelativeView, view);
                FileCandidate candidate;
                candidate.index = lampIndex;
                candidate.distance = std::sqrt(distanceSq);
                candidate.shell = candidate.distance <= shellLimit;
                if (Finite3(view) && view[2] > 0.0f)
                {
                    const bool incumbent = WasViewSeat(previousView, previousViewCount, lampIndex);
                    candidate.admit =
                        SphereInView(view, fogRadius + view[2] * admitTan, frame.glProjection, frame.farClip);
                    if (incumbent)
                        candidate.stay =
                            SphereInView(view, fogRadius + view[2] * stayTan, frame.glProjection, frame.farClip);
                }
                if (!candidate.shell && !candidate.admit && !candidate.stay)
                    continue;
                out.push_back(candidate);
            }
        }
    }
}

void AssignFileFogSeats(const std::vector<FileCandidate>& candidates, int budget, const MapLightSet& lights,
                        const LocalLightInputs& live, FileSeatPick& pick)
{
    pick = {};
    if (budget < 0)
        budget = 0;
    if (budget > static_cast<int>(kProximityMapLights))
        budget = static_cast<int>(kProximityMapLights);
    std::vector<FileCandidate> shell;
    for (const FileCandidate& candidate : candidates)
        if (candidate.shell)
            shell.push_back(candidate);
    std::sort(shell.begin(), shell.end(), CloserCandidate);
    if (static_cast<int>(shell.size()) > budget)
        shell.resize(static_cast<size_t>(budget));
    std::vector<FileCandidate> closeSeats;
    std::vector<FileCandidate> farSeats;
    for (const FileCandidate& candidate : candidates)
    {
        if (ShellWon(shell, candidate.index))
            continue;
        if (!(candidate.admit || candidate.stay))
            continue;
        if (candidate.distance < kFarFogLodYards)
            closeSeats.push_back(candidate);
        else
            farSeats.push_back(candidate);
    }
    std::sort(closeSeats.begin(), closeSeats.end(), CloserCandidate);
    std::sort(farSeats.begin(), farSeats.end(), CloserCandidate);
    uint32_t closeTake = static_cast<uint32_t>(
        std::min(closeSeats.size(), static_cast<size_t>(kFileViewNearSeats)));
    uint32_t farTake =
        static_cast<uint32_t>(std::min(farSeats.size(), static_cast<size_t>(kFileViewFarSeats)));
    uint32_t spare = kViewMapLights - closeTake - farTake;
    if (spare > 0 && closeSeats.size() > closeTake)
    {
        const uint32_t extra = static_cast<uint32_t>(
            std::min(closeSeats.size() - closeTake, static_cast<size_t>(spare)));
        closeTake += extra;
        spare -= extra;
    }
    if (spare > 0 && farSeats.size() > farTake)
    {
        const uint32_t extra =
            static_cast<uint32_t>(std::min(farSeats.size() - farTake, static_cast<size_t>(spare)));
        farTake += extra;
    }
    for (const FileCandidate& candidate : shell)
    {
        if (pick.shellCount >= kProximityMapLights)
            break;
        if (!KeepFileSeat(lights, live, candidate.index))
            continue;
        pick.shell[pick.shellCount++] = candidate.index;
    }
    for (uint32_t i = 0; i < closeTake && pick.viewCount < kViewMapLights; ++i)
    {
        if (!KeepFileSeat(lights, live, closeSeats[i].index))
            continue;
        pick.view[pick.viewCount++] = closeSeats[i].index;
    }
    for (uint32_t i = 0; i < farTake && pick.viewCount < kViewMapLights; ++i)
    {
        if (!KeepFileSeat(lights, live, farSeats[i].index))
            continue;
        pick.view[pick.viewCount++] = farSeats[i].index;
    }
}
}

void ResetFileSeatIndex()
{
    ClearFileSeatIndex();
}

namespace
{
bool RejectMapLights(std::FILE* file, MapLightSet& out, const char* path)
{
    out.lights.clear();
    out.rooms.clear();
    ResetFileSeatIndex();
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
        ResetFileSeatIndex();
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
    ResetFileSeatIndex();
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
        NoteFileFogHold(hold);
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
        NoteFileFogHold(hold);
        return;
    }
    KeepLiveLightsInView(frame.localLights, frame, hold);
    SeatLiveFog(frame.localLights, frame, hold);
    EnsureFileSeatIndex(lights);
    frame.localLights.mapRecordCount = FileSeatMapCount(frame.mapId);
    if (!mapLights)
    {
        hold.count = 0;
        hold.radiusCount = 0;
        NoteFileFogHold(hold);
        return;
    }

    int budget = proximityLights;
    if (budget < 0)
        budget = 0;
    if (budget > static_cast<int>(kProximityMapLights))
        budget = static_cast<int>(kProximityMapLights);
    uint32_t previousView[kViewMapLights] = {};
    uint32_t previousViewCount = hold.count;
    if (previousViewCount > kViewMapLights)
        previousViewCount = kViewMapLights;
    for (uint32_t i = 0; i < previousViewCount; ++i)
        previousView[i] = hold.index[i];

    const float fogRadius = kTorchedFogChord * TorchedSpan(torchedReach);
    std::vector<FileCandidate> candidates;
    GatherFileLampCandidates(lights, frame, fogRadius, previousView, previousViewCount, candidates);
    FileSeatPick pick;
    AssignFileFogSeats(candidates, budget, lights, frame.localLights, pick);
    hold.radiusCount = 0;
    hold.count = 0;
    for (uint32_t n = 0; n < pick.shellCount; ++n)
    {
        const uint32_t index = pick.shell[n];
        hold.radiusIndex[hold.radiusCount++] = index;
        const MapLight& source = lights.lights[index];
        const FileFog fog = ShadeFileFog(source, upload, fileEqualize, torchedReach, mapIntensity);
        AppendMapLight(frame.localLights, source, index, fog, frame.camPos);
    }
    for (uint32_t n = 0; n < pick.viewCount; ++n)
    {
        const uint32_t index = pick.view[n];
        hold.index[hold.count++] = index;
        const MapLight& source = lights.lights[index];
        const FileFog fog = ShadeFileFog(source, upload, fileEqualize, torchedReach, mapIntensity);
        AppendMapLight(frame.localLights, source, index, fog, frame.camPos);
    }
    NoteFileFogHold(hold);
}
