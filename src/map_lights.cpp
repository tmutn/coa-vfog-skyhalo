#include "map_lights.h"

#include "config.h"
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
constexpr float kFileSeatCellYards = 64.0f;
constexpr float kFileSeatCoordLimit = 10000000.0f;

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
struct NearFileLamp
{
    uint32_t index = 0;
    float distanceSq = 0.0f;
};

bool CloserFileLamp(const NearFileLamp& a, const NearFileLamp& b)
{
    if (a.distanceSq != b.distanceSq)
        return a.distanceSq < b.distanceSq;
    return a.index < b.index;
}
}

static uint32_t GatherNearestFileLamps(const MapLightSet& lights, int mapId, const float camera[3], float radius,
                                      uint32_t* chosen, uint32_t capacity, uint32_t* waiting, bool registration)
{
    if (waiting != nullptr)
        *waiting = 0;
    if (chosen == nullptr || capacity == 0 || mapId < 0 || !Finite3(camera) || !std::isfinite(radius) ||
        !(radius > 0.0f))
        return 0;
    if (registration)
    {
        const Config& cfg = GlobalConfig().Get();
        if (!cfg.mapLights || !cfg.torchedFileLights)
            return 0;
    }
    EnsureFileSeatIndex(lights);
    int cameraX = 0;
    int cameraY = 0;
    if (!SeatCoord(camera[0], cameraX) || !SeatCoord(camera[1], cameraY))
        return 0;
    const int span = static_cast<int>(std::ceil(radius / kFileSeatCellYards)) + 1;
    const float limit = radius * radius;
    std::vector<NearFileLamp> found;
    const FileSeatIndex& index = SeatIndex();
    for (int cellY = cameraY - span; cellY <= cameraY + span; ++cellY)
    {
        for (int cellX = cameraX - span; cellX <= cameraX + span; ++cellX)
        {
            SeatCell cell;
            cell.mapId = mapId;
            cell.x = cellX;
            cell.y = cellY;
            const auto listed = index.cells.find(cell);
            if (listed == index.cells.end())
                continue;
            for (uint32_t lampIndex : listed->second)
            {
                if (lampIndex >= lights.lights.size())
                    continue;
                const MapLight& source = lights.lights[lampIndex];
                if (source.mapId != mapId || !Finite3(source.position))
                    continue;
                const float dx = source.position[0] - camera[0];
                const float dy = source.position[1] - camera[1];
                const float dz = source.position[2] - camera[2];
                const float distanceSq = dx * dx + dy * dy + dz * dz;
                if (!std::isfinite(distanceSq) || distanceSq > limit)
                    continue;
                found.push_back({lampIndex, distanceSq});
            }
        }
    }
    std::sort(found.begin(), found.end(), CloserFileLamp);
    const uint32_t total = static_cast<uint32_t>(found.size());
    const uint32_t keep = total < capacity ? total : capacity;
    for (uint32_t i = 0; i < keep; ++i)
        chosen[i] = found[i].index;
    if (waiting != nullptr)
        *waiting = total - keep;
    return keep;
}

uint32_t GatherFileLinksInBall(const MapLightSet& lights, int mapId, const float camera[3], float radius,
                               uint32_t* chosen, uint32_t capacity, uint32_t* waiting)
{
    return GatherNearestFileLamps(lights, mapId, camera, radius, chosen, capacity, waiting, true);
}

uint32_t CollectNearestMappedLights(const MapLightSet& lights, int mapId, const float camera[3], float radius,
                                    uint32_t* chosen, uint32_t capacity)
{
    return GatherNearestFileLamps(lights, mapId, camera, radius, chosen, capacity, nullptr, false);
}

void SelectSharedPointLights(FrameInputs& frame, bool localLights, bool mapLights, const MapLightSet& lights,
                             MapLightHold& hold)
{
    frame.localLights.mapLightCount = 0;
    if (!localLights)
    {
        frame.localLights.pointLightCount = 0;
        frame.localLights.mapRecordCount = 0;
        hold = {};
        return;
    }
    if (!mapLights)
    {
        frame.localLights.mapRecordCount = 0;
        hold = {};
        return;
    }
    EnsureFileSeatIndex(lights);
    hold.mapId = frame.mapId;
    frame.localLights.mapRecordCount = FileSeatMapCount(frame.mapId);
}
