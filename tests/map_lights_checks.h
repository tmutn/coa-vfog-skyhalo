#pragma once

#include "map_lights.h"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace
{
struct MapDiskRecord
{
    int32_t mapId;
    float position[3];
    float color[3];
    float attenuation[3];
    float radius;
};

static_assert(sizeof(MapDiskRecord) == 44, "map light record is 44 bytes");

struct MapDiskLight
{
    MapDiskRecord body;
    uint32_t flags;
};

struct MapDiskRoom
{
    int32_t mapId;
    float minCorner[3];
    float maxCorner[3];
    uint32_t pad;
};

static_assert(sizeof(MapDiskLight) == 48, "version 2 map light record is 48 bytes");
static_assert(sizeof(MapDiskRoom) == 32, "map light room box is 32 bytes");

PointLightUpload MapUpload()
{
    return {false, 1.0f};
}

MapLight MapLamp(int mapId, float x, float y, float z, float radius)
{
    MapLight light;
    light.mapId = mapId;
    light.position[0] = x;
    light.position[1] = y;
    light.position[2] = z;
    light.color[0] = 1.0f;
    light.color[1] = 1.0f;
    light.color[2] = 1.0f;
    light.attenuation[0] = kMapLightAttenuation0;
    light.attenuation[1] = kMapLightAttenuation1;
    light.attenuation[2] = kMapLightAttenuation2;
    light.radius = radius;
    return light;
}

FrameInputs MapView(int mapId, float farClip)
{
    FrameInputs frame = {};
    frame.cameraRelativeView[0] = 1.0f;
    frame.cameraRelativeView[5] = 1.0f;
    frame.cameraRelativeView[10] = 1.0f;
    frame.cameraRelativeView[15] = 1.0f;
    frame.glProjection[0] = 1.0f;
    frame.glProjection[5] = 1.0f;
    frame.glProjection[10] = 0.0f;
    frame.glProjection[11] = 1.0f;
    frame.glProjection[14] = -0.5f;
    frame.glProjection[15] = 0.0f;
    frame.farClip = farClip;
    frame.mapId = mapId;
    return frame;
}

void AddLiveTorch(FrameInputs& frame, float x, float y, float z, float cutoff, uintptr_t nativeId)
{
    LocalPointLight& light = frame.localLights.pointLights[frame.localLights.pointLightCount];
    light = {};
    light.position[0] = x;
    light.position[1] = y;
    light.position[2] = z;
    light.color[0] = 1.0f;
    light.color[1] = 0.5f;
    light.color[2] = 0.25f;
    light.attenuation[0] = 1.0f;
    light.attenuation[2] = 1.0f;
    light.cutoff = cutoff;
    light.enabled = 1;
    light.nativeId = nativeId;
    ++frame.localLights.pointLightCount;
}

bool MapFile(const std::string& path, const std::vector<MapDiskRecord>& records)
{
    std::FILE* file = std::fopen(path.c_str(), "wb");
    if (!file)
        return false;
    const char magic[4] = {'V', 'M', 'L', '1'};
    const uint32_t version = 1;
    const uint32_t count = static_cast<uint32_t>(records.size());
    const bool wrote = std::fwrite(magic, 1, 4, file) == 4 && std::fwrite(&version, 4, 1, file) == 1 &&
                       std::fwrite(&count, 4, 1, file) == 1 &&
                       (count == 0 || std::fwrite(records.data(), sizeof(MapDiskRecord), count, file) == count);
    std::fclose(file);
    return wrote;
}

bool MapFileV2(const std::string& path, const std::vector<MapDiskLight>& lights, const std::vector<MapDiskRoom>& rooms)
{
    std::FILE* file = std::fopen(path.c_str(), "wb");
    if (!file)
        return false;
    const char magic[4] = {'V', 'M', 'L', '1'};
    const uint32_t version = 2;
    const uint32_t lightCount = static_cast<uint32_t>(lights.size());
    const uint32_t roomCount = static_cast<uint32_t>(rooms.size());
    const bool header = std::fwrite(magic, 1, 4, file) == 4 && std::fwrite(&version, 4, 1, file) == 1 &&
                        std::fwrite(&lightCount, 4, 1, file) == 1 && std::fwrite(&roomCount, 4, 1, file) == 1;
    const bool lightsFit =
        lightCount == 0 || std::fwrite(lights.data(), sizeof(MapDiskLight), lightCount, file) == lightCount;
    const bool roomsFit =
        roomCount == 0 || std::fwrite(rooms.data(), sizeof(MapDiskRoom), roomCount, file) == roomCount;
    const bool wrote = header && lightsFit && roomsFit;
    std::fclose(file);
    return wrote;
}

MapLightRoomBox RoomBox(int mapId, float minX, float minY, float minZ, float maxX, float maxY, float maxZ)
{
    MapLightRoomBox box;
    box.mapId = mapId;
    box.minCorner[0] = minX;
    box.minCorner[1] = minY;
    box.minCorner[2] = minZ;
    box.maxCorner[0] = maxX;
    box.maxCorner[1] = maxY;
    box.maxCorner[2] = maxZ;
    return box;
}

MapDiskRecord MapDisk(int mapId, float x, float y, float z, float radius, float red, float atten0)
{
    MapDiskRecord disk = {};
    disk.mapId = mapId;
    disk.position[0] = x;
    disk.position[1] = y;
    disk.position[2] = z;
    disk.color[0] = red;
    disk.color[1] = red;
    disk.color[2] = red;
    disk.attenuation[0] = atten0;
    disk.attenuation[1] = kMapLightAttenuation1;
    disk.attenuation[2] = kMapLightAttenuation2;
    disk.radius = radius;
    return disk;
}

bool UploadedNative(const FrameInputs& frame, uintptr_t nativeId)
{
    const uint32_t begin = frame.localLights.pointLightCount - frame.localLights.mapLightCount;
    for (uint32_t i = begin; i < frame.localLights.pointLightCount; ++i)
        if (frame.localLights.pointLights[i].nativeId == nativeId)
            return true;
    return false;
}

bool LiveNative(const FrameInputs& frame, uintptr_t nativeId)
{
    const uint32_t end = frame.localLights.pointLightCount - frame.localLights.mapLightCount;
    for (uint32_t i = 0; i < end; ++i)
        if (frame.localLights.pointLights[i].nativeId == nativeId)
            return true;
    return false;
}

void SelectMap(FrameInputs& frame, bool mapLights, const MapLightSet& lights, MapLightHold& hold)
{
    SelectSharedPointLights(frame, true, mapLights, lights, MapUpload(), hold, 0);
}

void SelectNear(FrameInputs& frame, bool mapLights, const MapLightSet& lights, MapLightHold& hold, int proximity)
{
    SelectSharedPointLights(frame, true, mapLights, lights, MapUpload(), hold, proximity);
}
}

void CheckMapLights(const std::wstring& outDir, const std::wstring& shippedIni)
{
    Check(!Config().fileLights && Config().fileLightIntensity == 1.0f && Config().fileLightEqualize == 1.52f,
          "file lights default off at intensity 1 and equalize 1.52");
    const std::string shippedText = ReadText(shippedIni);
    Check(shippedText.find("FileLights=0") != std::string::npos &&
              shippedText.find("FileLightIntensity=1") != std::string::npos &&
              shippedText.find("FileLightEqualize=1.52") != std::string::npos,
          "the shipped ini documents FileLights=0, FileLightIntensity=1 and FileLightEqualize=1.52");

    const std::wstring mapIni = FullPath(outDir + L"\\map-lights.ini");
    Check(CopyFileW(shippedIni.c_str(), mapIni.c_str(), FALSE) != FALSE, "shipped CoAVolFog.ini copied for map lights");
    ConfigStore documented;
    documented.Load(NarrowPath(mapIni));
    Check(!documented.Get().fileLights && documented.Get().fileLightIntensity == 1.0f &&
              documented.Get().fileLightEqualize == 1.52f,
          "FileLights=0 stays off at intensity 1 and equalize 1.52");
    WritePrivateProfileStringW(L"CoAVolFog", L"FileLights", nullptr, mapIni.c_str());
    documented.Load(NarrowPath(mapIni));
    Check(!documented.Get().fileLights, "an absent FileLights key stays off when MapLights is also absent");
    WritePrivateProfileStringW(L"CoAVolFog", L"MapLights", L"2", mapIni.c_str());
    documented.Load(NarrowPath(mapIni));
    Check(documented.Get().fileLights, "an absent FileLights key follows MapLights, and 2 clamps on");
    WritePrivateProfileStringW(L"CoAVolFog", L"FileLights", L"0", mapIni.c_str());
    documented.Load(NarrowPath(mapIni));
    Check(!documented.Get().fileLights, "FileLights=0 stays off while MapLights=2 is still present");
    WritePrivateProfileStringW(L"CoAVolFog", L"FileLightIntensity", nullptr, mapIni.c_str());
    WritePrivateProfileStringW(L"CoAVolFog", L"TorchedFileIntensity", L"2", mapIni.c_str());
    documented.Load(NarrowPath(mapIni));
    Check(documented.Get().fileLightIntensity == 2.0f, "an absent FileLightIntensity key follows TorchedFileIntensity");
    WritePrivateProfileStringW(L"CoAVolFog", L"TorchedFileIntensity", nullptr, mapIni.c_str());
    WritePrivateProfileStringW(L"CoAVolFog", L"MapLightIntensity", L"3", mapIni.c_str());
    documented.Load(NarrowPath(mapIni));
    Check(documented.Get().fileLightIntensity == 3.0f,
          "with FileLightIntensity and TorchedFileIntensity absent, MapLightIntensity is used");
    WritePrivateProfileStringW(L"CoAVolFog", L"FileLightIntensity", L"9", mapIni.c_str());
    documented.Load(NarrowPath(mapIni));
    Check(documented.Get().fileLightIntensity == 4.0f, "FileLightIntensity=9 clamps to 4");
    WritePrivateProfileStringW(L"CoAVolFog", L"FileLightEqualize", L"9", mapIni.c_str());
    documented.Load(NarrowPath(mapIni));
    Check(documented.Get().fileLightEqualize == 8.0f, "FileLightEqualize=9 clamps to 8");
    WritePrivateProfileStringW(L"CoAVolFog", L"FileLightEqualize", nullptr, mapIni.c_str());
    documented.Load(NarrowPath(mapIni));
    Check(documented.Get().fileLightEqualize == 1.52f, "an absent FileLightEqualize key stays 1.52");
    Config off;
    Config on = off;
    on.fileLights = true;
    Check(!SameFogSettings(off, on) && SettingChanges(off, on) == "FileLights 0 -> 1",
          "file lights discard fog history and log FileLights 0 -> 1");
    Config brighter;
    brighter.fileLightIntensity = 2.0f;
    Check(!SameFogSettings(Config(), brighter) && SettingChanges(Config(), brighter) == "FileLightIntensity 1 -> 2",
          "FileLightIntensity defaults to 1, discards fog history and logs its change");

    const std::string missingPath = NarrowPath(FullPath(outDir + L"\\missing-maplights.bin"));
    MapLightSet missing;
    MapLight planted = MapLamp(0, 0.0f, 0.0f, 20.0f, 10.0f);
    missing.lights.push_back(planted);
    Check(!LoadMapLights(missingPath, missing) && missing.lights.empty(),
          "a missing maplights.bin leaves the caller with an empty set");
    FrameInputs liveOnly = MapView(0, 1000.0f);
    AddLiveTorch(liveOnly, 0.0f, 0.0f, 20.0f, 15.0f, 7);
    MapLightHold hold;
    SelectMap(liveOnly, true, missing, hold);
    Check(liveOnly.localLights.pointLightCount == 1 && liveOnly.localLights.mapLightCount == 0 &&
              LiveNative(liveOnly, 7),
          "a missing file leaves the live light that is already in view");

    std::vector<MapDiskRecord> stored;
    stored.push_back(MapDisk(0, 0.0f, 0.0f, 30.0f, 10.0f, 1.0f, 0.0f));
    stored.push_back(MapDisk(0, 4.0f, 0.0f, 30.0f, 500.0f, 1.0f, 0.0f));
    stored.push_back(MapDisk(0, 8.0f, 0.0f, 30.0f, 10.0f, 1.0f, 0.0f));
    stored.back().attenuation[0] = 0.0f;
    stored.back().attenuation[1] = 0.0f;
    stored.back().attenuation[2] = 0.0f;
    stored.push_back(MapDisk(0, 12.0f, 0.0f, 30.0f, 0.0f, 1.0f, 0.0f));
    const std::string storedPath = NarrowPath(FullPath(outDir + L"\\stored-maplights.bin"));
    MapLightSet loaded;
    Check(MapFile(storedPath, stored) && LoadMapLights(storedPath, loaded) && loaded.lights.size() == 2,
          "a zero attenuation and a non-positive radius are dropped on load");
    Check(loaded.lights[0].radius == 10.0f && loaded.lights[1].radius == kMapLightRadiusCap,
          "a scaled end of 10 stays 10 and a scaled end of 500 is stored as 40");
    const float whiteCutoff = engine::PointLightCutoff(loaded.lights[0].color, loaded.lights[0].attenuation);
    const float runtimeTen = MapLightRuntimeRadius(loaded.lights[0], MapUpload());
    const float runtimeCap = MapLightRuntimeRadius(loaded.lights[1], MapUpload());
    Check(whiteCutoff >= loaded.lights[0].radius && runtimeTen == 10.0f && runtimeCap == kMapLightRadiusCap,
          "PointLightCutoff of a white lamp and (0, 0.7, 0.03) keeps the stored radius");
    MapLight dim = loaded.lights[0];
    dim.color[0] = 0.01f;
    dim.color[1] = 0.0f;
    dim.color[2] = 0.0f;
    dim.radius = 10.0f;
    const float dimCutoff = engine::PointLightCutoff(dim.color, dim.attenuation);
    const float dimRuntime = MapLightRuntimeRadius(dim, {false, 1.0f});
    Check(dimCutoff > 0.0f && dimCutoff < dim.radius && dimRuntime == dimCutoff,
          "a dim lamp uses PointLightCutoff when that is smaller than the stored radius");
    const float quietReach = MapLightRuntimeRadius(loaded.lights[0], {false, 0.25f});
    Check(quietReach == runtimeTen, "file light intensity does not change a map lamp's reach");
    MapLightSet scaledSet;
    scaledSet.lights.push_back(MapLamp(0, 0.0f, 0.0f, 800.0f, 10.0f));
    FrameInputs half = MapView(0, 1000.0f);
    FrameInputs full = MapView(0, 1000.0f);
    MapLightHold halfHold;
    MapLightHold fullHold;
    SelectSharedPointLights(half, true, true, scaledSet, {false, 4.0f}, halfHold, 0, 0.5f, 1.52f);
    SelectSharedPointLights(full, true, true, scaledSet, {false, 4.0f}, fullHold, 0, 1.0f, 1.52f);
    Check(half.localLights.mapLightCount == 1 && full.localLights.mapLightCount == 1 &&
              half.localLights.pointLights[0].cutoff == full.localLights.pointLights[0].cutoff &&
              half.localLights.pointLights[0].uploadedColor[0] == 0.5f &&
              full.localLights.pointLights[0].uploadedColor[0] == 1.0f,
          "FileLightIntensity scales an unmarked lamp and equalize 1.52 does not");

    std::vector<MapDiskRecord> rejected;
    rejected.push_back(MapDisk(0, 0.0f, 0.0f, 1.0f, 10.0f, 1.0f, 0.0f));
    const std::string badPath = NarrowPath(FullPath(outDir + L"\\bad-maplights.bin"));
    Check(MapFile(badPath, rejected), "bad map light fixture written");
    std::FILE* bad = std::fopen(badPath.c_str(), "r+b");
    Check(bad != nullptr && std::fseek(bad, 0, SEEK_SET) == 0 && std::fwrite("NOPE", 1, 4, bad) == 4, "bad magic written");
    if (bad)
        std::fclose(bad);
    MapLightSet badSet;
    badSet.lights.push_back(planted);
    Check(!LoadMapLights(badPath, badSet) && badSet.lights.empty(), "a bad magic rejects the file");

    MapLightSet world;
    world.lights.push_back(MapLamp(0, 0.0f, 0.0f, 800.0f, 10.0f));
    world.lights.push_back(MapLamp(1, 0.0f, 0.0f, 800.0f, 10.0f));
    world.lights.push_back(MapLamp(-1, 0.0f, 0.0f, 800.0f, 10.0f));
    FrameInputs eastern = MapView(0, 1000.0f);
    MapLightHold easternHold;
    SelectMap(eastern, true, world, easternHold);
    Check(eastern.localLights.mapLightCount == 1 && UploadedNative(eastern, 0) && !UploadedNative(eastern, 1) &&
              !UploadedNative(eastern, 2) && eastern.localLights.mapRecordCount == 1,
          "a camera on map 0 uploads that map's lamp and skips the other map and a row with no map id");

    MapLightSet reach;
    reach.lights.push_back(MapLamp(0, 0.0f, 0.0f, 800.0f, 10.0f));
    reach.lights.push_back(MapLamp(0, 0.0f, 0.0f, -100.0f, 10.0f));
    reach.lights.push_back(MapLamp(0, 0.0f, 0.0f, 1020.0f, 10.0f));
    reach.lights.push_back(MapLamp(0, 0.0f, 0.0f, 1005.0f, 10.0f));
    reach.lights.push_back(MapLamp(0, 0.0f, 0.0f, 999.0f, 10.0f));
    FrameInputs reachFrame = MapView(0, 1000.0f);
    MapLightHold reachHold;
    SelectMap(reachFrame, true, reach, reachHold);
    Check(reachFrame.localLights.mapLightCount == 3 && UploadedNative(reachFrame, 0) &&
              !UploadedNative(reachFrame, 1) && !UploadedNative(reachFrame, 2) && UploadedNative(reachFrame, 3) &&
              UploadedNative(reachFrame, 4),
          "a ball that still crosses the far plane fills a slot; one that starts beyond it stays out");

    MapLightSet graze;
    graze.lights.push_back(MapLamp(0, 30.0f, 0.0f, 10.0f, 40.0f));
    graze.lights.push_back(MapLamp(0, 12.5f, 0.0f, 10.0f, 40.0f));
    graze.lights.push_back(MapLamp(0, 11.0f, 0.0f, 10.0f, 40.0f));
    graze.lights.push_back(MapLamp(0, 8.0f, 0.0f, 10.0f, 40.0f));
    graze.lights.push_back(MapLamp(0, 80.0f, 0.0f, 10.0f, 40.0f));
    FrameInputs grazeFrame = MapView(0, 1000.0f);
    MapLightHold grazeHold;
    SelectMap(grazeFrame, true, graze, grazeHold);
    Check(grazeFrame.localLights.mapLightCount == 4 && UploadedNative(grazeFrame, 0) &&
              UploadedNative(grazeFrame, 1) && UploadedNative(grazeFrame, 2) && UploadedNative(grazeFrame, 3) &&
              !UploadedNative(grazeFrame, 4),
          "a 40-yard ball that still meets the view is kept, and one that misses the view stays out");

    MapLightSet tunnel;
    tunnel.lights.push_back(MapLamp(0, -4.0f, 0.0f, 12.0f, 40.0f));
    tunnel.lights.push_back(MapLamp(0, 4.0f, 0.0f, 12.0f, 40.0f));
    for (int i = 0; i < 20; ++i)
        tunnel.lights.push_back(MapLamp(0, 40.0f, static_cast<float>(i), 10.0f, 40.0f));
    tunnel.lights.push_back(MapLamp(0, 200.0f, 0.0f, 10.0f, 40.0f));
    FrameInputs tunnelFrame = MapView(0, 1000.0f);
    MapLightHold tunnelHold;
    SelectMap(tunnelFrame, true, tunnel, tunnelHold);
    Check(tunnelFrame.localLights.mapLightCount == 16 && UploadedNative(tunnelFrame, 0) &&
              UploadedNative(tunnelFrame, 1) && !UploadedNative(tunnelFrame, 22),
          "tunnel brackets keep their seats, covering balls fill the rest, and a miss stays out");

    MapLightSet spread;
    const float cell[4] = {-75.0f, -25.0f, 25.0f, 75.0f};
    for (float y : cell)
        for (float x : cell)
            spread.lights.push_back(MapLamp(0, x, y, 100.0f, 10.0f));
    spread.lights.push_back(MapLamp(0, -67.0f, -75.0f, 100.0f, 8.0f));
    FrameInputs spreadFrame = MapView(0, 1000.0f);
    MapLightHold spreadHold;
    SelectMap(spreadFrame, true, spread, spreadHold);
    bool columns = true;
    for (float x : cell)
    {
        bool found = false;
        for (uint32_t i = 0; i < spreadFrame.localLights.mapLightCount; ++i)
        {
            const uint32_t index = spreadFrame.localLights.pointLightCount - spreadFrame.localLights.mapLightCount + i;
            found = found || spreadFrame.localLights.pointLights[index].position[0] == x;
        }
        columns = columns && found;
    }
    Check(spreadFrame.localLights.mapLightCount == 16 && columns && !UploadedNative(spreadFrame, 16),
          "seventeen spread lamps upload sixteen and the dropped lamp is not an entire edge");

    MapLightSet pairOnly;
    pairOnly.lights.push_back(MapLamp(0, 0.0f, 0.0f, 80.0f, 10.0f));
    pairOnly.lights.push_back(MapLamp(0, 0.0f, 0.0f, 80.0f, 10.0f));
    FrameInputs pairFrame = MapView(0, 1000.0f);
    MapLightHold pairHold;
    SelectMap(pairFrame, true, pairOnly, pairHold);
    Check(pairFrame.localLights.mapLightCount == 2 && UploadedNative(pairFrame, 0) && UploadedNative(pairFrame, 1),
          "two lamps on the same point both upload when they fit in the sixteen");

    MapLightSet crowded;
    crowded.lights.push_back(MapLamp(0, -75.0f, -75.0f, 100.0f, 10.0f));
    crowded.lights.push_back(MapLamp(0, -75.0f, -75.0f, 100.0f, 10.0f));
    for (int i = 1; i < 16; ++i)
    {
        const float x = cell[i % 4];
        const float y = cell[i / 4];
        crowded.lights.push_back(MapLamp(0, x, y, 100.0f, 10.0f));
    }
    FrameInputs crowdedFrame = MapView(0, 1000.0f);
    MapLightHold crowdedHold;
    SelectMap(crowdedFrame, true, crowded, crowdedHold);
    Check(crowdedFrame.localLights.mapLightCount == 16 && UploadedNative(crowdedFrame, 0) &&
              UploadedNative(crowdedFrame, 1) && !UploadedNative(crowdedFrame, 16),
          "sixteen seats keep the nearer lamps, and the later lamp at the far corner waits");

    FrameInputs room = MapView(0, 1000.0f);
    for (int i = 0; i < 12; ++i)
        AddLiveTorch(room, static_cast<float>(i - 6) * 3.0f, 0.0f, 20.0f, 15.0f, static_cast<uintptr_t>(100 + i));
    MapLightSet roomLights;
    roomLights.lights.push_back(MapLamp(0, -60.0f, -60.0f, 100.0f, 10.0f));
    roomLights.lights.push_back(MapLamp(0, -60.0f, -60.0f, 100.0f, 12.0f));
    roomLights.lights.push_back(MapLamp(0, 60.0f, -60.0f, 100.0f, 10.0f));
    roomLights.lights.push_back(MapLamp(0, -60.0f, 60.0f, 100.0f, 10.0f));
    roomLights.lights.push_back(MapLamp(0, 60.0f, -60.0f, 100.0f, 9.0f));
    MapLightHold roomHold;
    SelectMap(room, true, roomLights, roomHold);
    const bool roomFirst = room.localLights.pointLightCount == 16 && room.localLights.mapLightCount == 4 &&
                           UploadedNative(room, 0) && UploadedNative(room, 1) && UploadedNative(room, 2) &&
                           UploadedNative(room, 3) && !UploadedNative(room, 4);
    room = MapView(0, 1000.0f);
    for (int i = 0; i < 12; ++i)
        AddLiveTorch(room, static_cast<float>(i - 6) * 3.0f, 0.0f, 20.0f, 15.0f, static_cast<uintptr_t>(100 + i));
    SelectMap(room, true, roomLights, roomHold);
    Check(roomFirst && room.localLights.mapLightCount == 4 && UploadedNative(room, 0) && !UploadedNative(room, 4),
          "four spare seats keep the stronger lamps, and that incumbent keeps its seat");

    FrameInputs pile = MapView(0, 1000.0f);
    for (int i = 0; i < 14; ++i)
        AddLiveTorch(pile, static_cast<float>(i - 7) * 3.0f, 0.0f, 20.0f, 15.0f, static_cast<uintptr_t>(400 + i));
    MapLightSet pileLights;
    pileLights.lights.push_back(MapLamp(0, 10.0f, 0.0f, 80.0f, 10.0f));
    pileLights.lights.push_back(MapLamp(0, 10.0f, 0.0f, 80.0f, 10.0f));
    pileLights.lights.push_back(MapLamp(0, 10.0f, 0.0f, 80.0f, 10.0f));
    MapLightHold pileHold;
    pileHold.mapId = 0;
    pileHold.count = 3;
    pileHold.index[0] = 0;
    pileHold.index[1] = 1;
    pileHold.index[2] = 2;
    SelectMap(pile, true, pileLights, pileHold);
    Check(pile.localLights.mapLightCount == 2 && UploadedNative(pile, 0) && UploadedNative(pile, 1),
          "two spare seats keep the earlier incumbents");

    FrameInputs signedCell = MapView(0, 1000.0f);
    for (int i = 0; i < 14; ++i)
        AddLiveTorch(signedCell, static_cast<float>(i - 7) * 3.0f, 0.0f, 20.0f, 15.0f,
                     static_cast<uintptr_t>(500 + i));
    MapLightSet signedLights;
    signedLights.lights.push_back(MapLamp(0, 0.8f, 0.0f, -0.4f, 15.0f));
    signedLights.lights.push_back(MapLamp(0, -15.0f, 0.0f, 40.0f, 12.0f));
    signedLights.lights.push_back(MapLamp(0, 15.0f, 0.0f, 40.0f, 12.0f));
    signedLights.lights.push_back(MapLamp(0, 8.0f, 0.0f, -2.0f, 15.0f));
    MapLightHold signedHold;
    SelectMap(signedCell, true, signedLights, signedHold);
    Check(signedCell.localLights.mapLightCount == 2 && UploadedNative(signedCell, 0) &&
              UploadedNative(signedCell, 3) && !UploadedNative(signedCell, 1) && !UploadedNative(signedCell, 2),
          "two spare seats keep the two lamps closest to the camera");

    FrameInputs turned = MapView(0, 1000.0f);
    MapLightSet turnedLights;
    turnedLights.lights.push_back(MapLamp(0, 0.0f, 0.0f, -10.0f, 40.0f));
    turnedLights.lights.push_back(MapLamp(0, 0.0f, 0.0f, 10.0f, 40.0f));
    turnedLights.lights.push_back(MapLamp(0, 0.0f, 0.0f, -80.0f, 40.0f));
    for (int i = 0; i < 16; ++i)
        turnedLights.lights.push_back(MapLamp(0, static_cast<float>(i - 8) * 8.0f, 0.0f, 50.0f, 10.0f));
    MapLightHold turnedHold;
    SelectMap(turned, true, turnedLights, turnedHold);
    Check(turned.localLights.mapLightCount == 16 && UploadedNative(turned, 0) && UploadedNative(turned, 1) &&
              !UploadedNative(turned, 2),
          "a lamp behind the camera stays while its ball covers the view, and one beyond that ball stays out");

    FrameInputs sticky = MapView(0, 1000.0f);
    for (int i = 0; i < 15; ++i)
        AddLiveTorch(sticky, static_cast<float>(i - 7) * 3.0f, 0.0f, 20.0f, 15.0f, static_cast<uintptr_t>(200 + i));
    MapLightSet stickyLights;
    stickyLights.lights.push_back(MapLamp(0, 0.0f, 0.0f, 100.0f, 10.0f));
    MapLightHold stickyHold;
    SelectMap(sticky, true, stickyLights, stickyHold);
    const bool firstHeld = sticky.localLights.mapLightCount == 1 && UploadedNative(sticky, 0) && stickyHold.count == 1;
    sticky = MapView(0, 1000.0f);
    for (int i = 0; i < 15; ++i)
        AddLiveTorch(sticky, static_cast<float>(i - 7) * 3.0f, 0.0f, 20.0f, 15.0f, static_cast<uintptr_t>(200 + i));
    stickyLights.lights.push_back(MapLamp(0, 0.0f, 0.0f, 100.0f, 11.0f));
    SelectMap(sticky, true, stickyLights, stickyHold);
    const bool littleStays = sticky.localLights.mapLightCount == 1 && UploadedNative(sticky, 0) &&
                             !UploadedNative(sticky, 1);
    sticky = MapView(0, 1000.0f);
    for (int i = 0; i < 15; ++i)
        AddLiveTorch(sticky, static_cast<float>(i - 7) * 3.0f, 0.0f, 20.0f, 15.0f, static_cast<uintptr_t>(200 + i));
    stickyLights.lights[1].radius = 13.0f;
    SelectMap(sticky, true, stickyLights, stickyHold);
    Check(firstHeld && littleStays && sticky.localLights.mapLightCount == 1 && UploadedNative(sticky, 1) &&
              !UploadedNative(sticky, 0),
          "an incumbent map lamp stays against a radius of 11 and drops when the newcomer reaches 13");

    FrameInputs moved = MapView(0, 1000.0f);
    AddLiveTorch(moved, 0.0f, 0.0f, 20.0f, 15.0f, 9);
    MapLightSet movedLights;
    movedLights.lights.push_back(MapLamp(0, 30.0f, 0.0f, 80.0f, 10.0f));
    MapLightHold movedHold;
    SelectMap(moved, true, movedLights, movedHold);
    const bool bothSeen = LiveNative(moved, 9) && UploadedNative(moved, 0);
    moved = MapView(0, 1000.0f);
    AddLiveTorch(moved, 0.0f, 0.0f, -100.0f, 10.0f, 9);
    SelectMap(moved, true, movedLights, movedHold);
    Check(bothSeen && !LiveNative(moved, 9) && UploadedNative(moved, 0),
          "a live torch does not stick after it leaves the view, and the map lamp does");

    FrameInputs behind = MapView(0, 1000.0f);
    for (int i = 0; i < 16; ++i)
        AddLiveTorch(behind, static_cast<float>(i - 8) * 4.0f, 0.0f, -80.0f, 10.0f, static_cast<uintptr_t>(300 + i));
    MapLightSet ahead;
    ahead.lights.push_back(MapLamp(0, 0.0f, 0.0f, 800.0f, 10.0f));
    MapLightHold behindHold;
    SelectMap(behind, true, ahead, behindHold);
    Check(behind.localLights.pointLightCount == 1 && behind.localLights.mapLightCount == 1 &&
              UploadedNative(behind, 0),
          "sixteen live torches behind the camera upload none of those torches, and a map lamp in front uses a slot");

    const float camera[3] = {};
    LocalPointLight dimTorch = PointLightFixture(4.0f);
    dimTorch.position[2] = 12.0f;
    dimTorch.color[0] = 0.2f;
    dimTorch.color[1] = 0.2f;
    dimTorch.color[2] = 0.2f;
    LocalPointLight bright = PointLightFixture(0.0f);
    bright.position[2] = 12.0f;
    bright.color[0] = 1.0f;
    bright.color[1] = 1.0f;
    bright.color[2] = 1.0f;
    LocalPointLight back = PointLightFixture(0.0f);
    back.position[0] = 0.0f;
    back.position[2] = -30.0f;
    FrameInputs ordered = MapView(0, 1000.0f);
    const PointLightUpload upload = MapUpload();
    Check(engine::SelectLocalPointLight(ordered.localLights, dimTorch, camera, upload) &&
              engine::SelectLocalPointLight(ordered.localLights, bright, camera, upload) &&
              engine::SelectLocalPointLight(ordered.localLights, back, camera, upload) &&
              ordered.localLights.pointLightCount == 3,
          "today's priority accepts the bright torch, the dim torch and the torch behind the camera");
    MapLightHold orderHold;
    SelectMap(ordered, false, MapLightSet{}, orderHold);
    Check(ordered.localLights.pointLightCount == 2 && ordered.localLights.mapLightCount == 0 &&
              ordered.localLights.pointLights[0].color[0] == 1.0f &&
              ordered.localLights.pointLights[1].color[0] == 0.2f,
          "one torch inside the frustum stays, ordered by today's priority, and the torch behind it does not");

    FrameInputs indoors = MapView(0, 1000.0f);
    indoors.localLights.cameraInterior = true;
    indoors.localLights.interiorBlend = 1.0f;
    MapLightSet indoorLights;
    indoorLights.lights.push_back(MapLamp(0, 0.0f, 0.0f, 40.0f, 10.0f));
    MapLightHold indoorHold;
    SelectMap(indoors, true, indoorLights, indoorHold);
    Check(indoors.localLights.mapLightCount == 1 && UploadedNative(indoors, 0),
          "a lamp in the frustum is uploaded when the camera is indoors");

    FrameInputs closed = MapView(0, 1000.0f);
    AddLiveTorch(closed, 0.0f, 0.0f, 20.0f, 15.0f, 4);
    MapLightHold closedHold;
    closedHold.count = 3;
    SelectSharedPointLights(closed, false, true, indoorLights, upload, closedHold, 0);
    Check(closed.localLights.pointLightCount == 0 && closed.localLights.mapLightCount == 0 && closedHold.count == 0,
          "LocalLights=0 uploads nothing");

    FrameInputs flaggedOff = MapView(0, 1000.0f);
    AddLiveTorch(flaggedOff, 0.0f, 0.0f, 20.0f, 15.0f, 5);
    MapLightHold offHold;
    SelectMap(flaggedOff, false, indoorLights, offHold);
    Check(flaggedOff.localLights.pointLightCount == 1 && flaggedOff.localLights.mapLightCount == 0 &&
              flaggedOff.localLights.mapRecordCount == 1 && LiveNative(flaggedOff, 5) && offHold.count == 0,
          "FileLights=0 uploads only the live light that passes the frustum");

    FrameInputs open = MapView(0, 1000.0f);
    open.glProjection[11] = 0.0f;
    AddLiveTorch(open, 0.0f, 0.0f, -100.0f, 10.0f, 6);
    MapLightHold openHold;
    openHold.count = 2;
    SelectMap(open, true, indoorLights, openHold);
    Check(open.localLights.pointLightCount == 1 && open.localLights.mapLightCount == 0 && LiveNative(open, 6) &&
              openHold.count == 0,
          "an unusable projection keeps the live set and adds no map lights");

    std::vector<MapDiskLight> versioned;
    MapDiskLight interiorRow = {};
    interiorRow.body = MapDisk(0, 1.0f, 2.0f, 3.0f, 10.0f, 0.5f, 0.0f);
    interiorRow.flags = 1;
    MapDiskLight outdoorRow = {};
    outdoorRow.body = MapDisk(0, 4.0f, 5.0f, 6.0f, 12.0f, 1.0f, 0.0f);
    outdoorRow.flags = 2;
    versioned.push_back(interiorRow);
    versioned.push_back(outdoorRow);
    MapDiskRoom storedRoom = {};
    storedRoom.mapId = 4;
    storedRoom.minCorner[0] = 7.0f;
    storedRoom.minCorner[1] = 8.0f;
    storedRoom.minCorner[2] = 9.0f;
    storedRoom.maxCorner[0] = 1.0f;
    storedRoom.maxCorner[1] = 2.0f;
    storedRoom.maxCorner[2] = 3.0f;
    const std::string versionPath = NarrowPath(FullPath(outDir + L"\\versioned-maplights.bin"));
    MapLightSet versionedSet;
    versionedSet.lights.push_back(planted);
    Check(MapFileV2(versionPath, versioned, {storedRoom}) && LoadMapLights(versionPath, versionedSet) &&
              versionedSet.lights.size() == 2 && versionedSet.rooms.size() == 1 && versionedSet.lights[0].interior &&
              !versionedSet.lights[1].interior && versionedSet.lights[0].radius == 10.0f &&
              versionedSet.lights[1].radius == 12.0f && versionedSet.rooms[0].mapId == 4 &&
              versionedSet.rooms[0].minCorner[0] == 1.0f && versionedSet.rooms[0].maxCorner[0] == 7.0f &&
              versionedSet.rooms[0].minCorner[2] == 3.0f && versionedSet.rooms[0].maxCorner[2] == 9.0f,
          "version 2 keeps the interior bit and orders the room corners");
    Check(versionedSet.lights[1].torch && !versionedSet.lights[0].torch,
          "version 2 keeps the torch mark on flags 2 and leaves flags 1 clear");

    const std::string countedPath = NarrowPath(FullPath(outDir + L"\\counted-maplights.bin"));
    std::FILE* counted = std::fopen(countedPath.c_str(), "wb");
    const char magic[4] = {'V', 'M', 'L', '1'};
    const uint32_t version = 2;
    const uint32_t noLights = 0;
    const uint32_t tooManyRooms = 70000;
    Check(counted != nullptr && std::fwrite(magic, 1, 4, counted) == 4 && std::fwrite(&version, 4, 1, counted) == 1 &&
              std::fwrite(&noLights, 4, 1, counted) == 1 && std::fwrite(&tooManyRooms, 4, 1, counted) == 1,
          "oversized room count written");
    if (counted)
        std::fclose(counted);
    MapLightSet countedSet;
    countedSet.lights.push_back(planted);
    countedSet.rooms.push_back(RoomBox(0, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f));
    Check(!LoadMapLights(countedPath, countedSet) && countedSet.lights.empty() && countedSet.rooms.empty(),
          "a room count above 65536 rejects the file");

    const std::string raisedPath = NarrowPath(FullPath(outDir + L"\\raised-maplights.bin"));
    std::vector<MapDiskLight> raised(8193);
    for (MapDiskLight& row : raised)
        row.body = MapDisk(0, 1.0f, 2.0f, 3.0f, 10.0f, 1.0f, 0.0f);
    MapLightSet raisedSet;
    Check(MapFileV2(raisedPath, raised, {}) && LoadMapLights(raisedPath, raisedSet) &&
              raisedSet.lights.size() == raised.size(),
          "a file past the old 8192 record ceiling still loads");

    const std::string hugePath = NarrowPath(FullPath(outDir + L"\\huge-maplights.bin"));
    std::FILE* huge = std::fopen(hugePath.c_str(), "wb");
    const uint32_t tooManyLights = kMaxMapLightRecords + 1;
    const uint32_t noRooms = 0;
    Check(huge != nullptr && std::fwrite(magic, 1, 4, huge) == 4 && std::fwrite(&version, 4, 1, huge) == 1 &&
              std::fwrite(&tooManyLights, 4, 1, huge) == 1 && std::fwrite(&noRooms, 4, 1, huge) == 1,
          "oversized light count written");
    if (huge)
        std::fclose(huge);
    MapLightSet hugeSet;
    hugeSet.lights.push_back(planted);
    Check(!LoadMapLights(hugePath, hugeSet) && hugeSet.lights.empty(),
          "a light count above the record ceiling rejects the file");

    uint32_t nanBits = 0x7fc00000u;
    float nanValue = 0.0f;
    std::memcpy(&nanValue, &nanBits, sizeof(nanValue));
    MapDiskRoom brokenRoom = {};
    brokenRoom.mapId = 0;
    brokenRoom.minCorner[0] = nanValue;
    brokenRoom.maxCorner[0] = 1.0f;
    brokenRoom.maxCorner[1] = 1.0f;
    brokenRoom.maxCorner[2] = 1.0f;
    const std::string brokenPath = NarrowPath(FullPath(outDir + L"\\broken-maplights.bin"));
    MapLightSet brokenSet;
    brokenSet.lights.push_back(planted);
    Check(MapFileV2(brokenPath, {outdoorRow}, {brokenRoom}) && !LoadMapLights(brokenPath, brokenSet) &&
              brokenSet.lights.empty() && brokenSet.rooms.empty(),
          "a non-finite room box rejects the file");

    FrameInputs street = MapView(0, 1000.0f);
    MapLightSet streetLights;
    streetLights.lights.push_back(MapLamp(0, 0.0f, 0.0f, 40.0f, 10.0f));
    streetLights.lights.push_back(MapLamp(0, 0.0f, 0.0f, 80.0f, 10.0f));
    streetLights.lights[0].interior = true;
    MapLightHold streetHold;
    SelectMap(street, true, streetLights, streetHold);
    Check(street.localLights.mapLightCount == 2 && UploadedNative(street, 1) && UploadedNative(street, 0),
          "an interior file lamp in view is seated with the outdoor lamp");

    FrameInputs streetLive = MapView(0, 1000.0f);
    AddLiveTorch(streetLive, 0.0f, 0.0f, 30.0f, 15.0f, 11);
    AddLiveTorch(streetLive, 0.0f, 0.0f, 80.0f, 15.0f, 12);
    MapLightSet streetRooms;
    streetRooms.rooms.push_back(RoomBox(0, -10.0f, -10.0f, 20.0f, 10.0f, 10.0f, 40.0f));
    MapLightHold streetLiveHold;
    SelectMap(streetLive, true, streetRooms, streetLiveHold);
    Check(streetLive.localLights.pointLightCount == 2 && LiveNative(streetLive, 12) && LiveNative(streetLive, 11),
          "a live torch inside a room box stays with the torch in the street");

    FrameInputs tower = MapView(0, 1000.0f);
    tower.localLights.cameraInterior = true;
    for (int i = 0; i < 14; ++i)
        AddLiveTorch(tower, static_cast<float>(i - 7) * 3.0f, 0.0f, 20.0f, 15.0f, static_cast<uintptr_t>(800 + i));
    MapLightSet towerLights;
    towerLights.lights.push_back(MapLamp(0, 0.0f, 0.0f, -30.0f, 40.0f));
    towerLights.lights.push_back(MapLamp(0, 0.0f, 2.0f, -30.0f, 40.0f));
    towerLights.lights.push_back(MapLamp(0, 0.0f, 0.0f, 8.0f, 40.0f));
    towerLights.lights.push_back(MapLamp(0, 0.0f, 0.0f, 200.0f, 40.0f));
    towerLights.lights[0].interior = true;
    towerLights.lights[1].interior = true;
    towerLights.lights[3].interior = true;
    towerLights.rooms.push_back(RoomBox(0, -50.0f, -50.0f, -50.0f, 50.0f, 50.0f, 50.0f));
    towerLights.rooms.push_back(RoomBox(0, -10.0f, -10.0f, 180.0f, 10.0f, 10.0f, 220.0f));
    MapLightHold towerHold;
    SelectMap(tower, true, towerLights, towerHold);
    Check(tower.localLights.pointLightCount == 16 && tower.localLights.mapLightCount == 2 &&
              UploadedNative(tower, 0) && UploadedNative(tower, 2) && !UploadedNative(tower, 1) &&
              !UploadedNative(tower, 3),
          "a lamp behind the camera whose ball meets the view shares the spare seats with the nearer lamp in "
          "front, and the farther lamps wait");

    FrameInputs nearest = MapView(0, 1000.0f);
    nearest.localLights.cameraInterior = true;
    for (int i = 0; i < 15; ++i)
        AddLiveTorch(nearest, static_cast<float>(i - 7) * 3.0f, 0.0f, 20.0f, 15.0f, static_cast<uintptr_t>(900 + i));
    MapLightSet nearestLights;
    nearestLights.lights.push_back(MapLamp(0, 0.0f, 0.0f, -5.0f, 40.0f));
    nearestLights.lights.push_back(MapLamp(0, 0.0f, 0.0f, -20.0f, 40.0f));
    nearestLights.lights[0].interior = true;
    nearestLights.lights[1].interior = true;
    nearestLights.rooms.push_back(RoomBox(0, -40.0f, -40.0f, -40.0f, 40.0f, 40.0f, 40.0f));
    MapLightHold nearestHold;
    SelectMap(nearest, true, nearestLights, nearestHold);
    Check(nearest.localLights.pointLightCount == 16 && nearest.localLights.mapLightCount == 1 &&
              UploadedNative(nearest, 0) && !UploadedNative(nearest, 1),
          "with fifteen live lights seated, the nearer lamp whose ball meets the view takes the spare seat");

    FrameInputs unmatched = MapView(0, 1000.0f);
    unmatched.localLights.cameraInterior = true;
    MapLightSet unmatchedLights;
    unmatchedLights.lights.push_back(MapLamp(0, 0.0f, 0.0f, 40.0f, 10.0f));
    unmatchedLights.lights[0].interior = true;
    MapLightHold unmatchedHold;
    SelectMap(unmatched, true, unmatchedLights, unmatchedHold);
    Check(unmatched.localLights.mapLightCount == 1 && UploadedNative(unmatched, 0),
          "inside, with no room box around the camera, an interior torch in view is seated");

    FrameInputs stacked = MapView(0, 1000.0f);
    stacked.localLights.cameraInterior = true;
    MapLightSet stackedLights;
    stackedLights.lights.push_back(MapLamp(0, 0.0f, 0.0f, 0.0f, 40.0f));
    stackedLights.lights.push_back(MapLamp(0, 0.0f, 0.0f, 10.0f, 10.0f));
    stackedLights.lights.push_back(MapLamp(0, 0.0f, 0.0f, 80.0f, 10.0f));
    stackedLights.lights[0].interior = true;
    stackedLights.rooms.push_back(RoomBox(0, -5.0f, -5.0f, -5.0f, 5.0f, 5.0f, 5.0f));
    MapLightHold stackedHold;
    SelectMap(stacked, true, stackedLights, stackedHold);
    Check(stacked.localLights.mapLightCount == 3 && UploadedNative(stacked, 0) && UploadedNative(stacked, 1) &&
              UploadedNative(stacked, 2),
          "an interior lamp whose ball meets the view is seated with the outdoor lamps in view");

    FrameInputs posts = MapView(0, 1000.0f);
    MapLightSet postLights;
    for (int i = 0; i < 9; ++i)
        postLights.lights.push_back(MapLamp(0, 0.0f, 0.0f, static_cast<float>(i) * 2.0f, 40.0f));
    MapLightHold postHold;
    SelectNear(posts, true, postLights, postHold, 8);
    bool nearestEight = posts.localLights.mapLightCount == 9 && posts.localLights.pointLightCount == 9 &&
                        postHold.count == 1 && postHold.index[0] == 8 && UploadedNative(posts, 8);
    for (int i = 0; i < 8; ++i)
        nearestEight = nearestEight && UploadedNative(posts, static_cast<uintptr_t>(i));
    Check(nearestEight, "eight lamps whose reach covers the camera are seated first, and the ninth takes a spare "
                        "regular seat");

    postLights.lights.pop_back();
    FrameInputs onlyEight = MapView(0, 1000.0f);
    MapLightHold onlyHold;
    SelectNear(onlyEight, true, postLights, onlyHold, 8);
    bool once = onlyEight.localLights.mapLightCount == 8 && onlyHold.count == 0;
    for (int i = 0; i < 8; ++i)
        once = once && UploadedNative(onlyEight, static_cast<uintptr_t>(i));
    Check(once, "eight covering lamps fill the radius seats and are not copied into the regular seats");

    FrameInputs fullSeats = MapView(0, 1000.0f);
    for (int i = 0; i < 16; ++i)
        AddLiveTorch(fullSeats, 30.0f, static_cast<float>(i), 10.0f, 20.0f, static_cast<uintptr_t>(100 + i));
    MapLightSet fullSeatLights;
    for (int i = 0; i < 9; ++i)
        fullSeatLights.lights.push_back(MapLamp(0, 0.0f, static_cast<float>(i), 0.0f, 40.0f));
    MapLightHold fullSeatHold;
    SelectNear(fullSeats, true, fullSeatLights, fullSeatHold, 8);
    bool seatsKept = fullSeats.localLights.pointLightCount == kMaxLocalPointLights &&
                     fullSeats.localLights.mapLightCount == 8 && fullSeatHold.count == 0 &&
                     !UploadedNative(fullSeats, 8);
    for (int i = 0; i < 16; ++i)
        seatsKept = seatsKept && LiveNative(fullSeats, static_cast<uintptr_t>(100 + i));
    for (int i = 0; i < 8; ++i)
        seatsKept = seatsKept && UploadedNative(fullSeats, static_cast<uintptr_t>(i));
    Check(seatsKept, "sixteen live lights keep the regular seats, eight radius lamps still upload, and the ninth "
                     "waits");

    FrameInputs outside = MapView(0, 1000.0f);
    MapLightSet indoorPosts;
    indoorPosts.lights.push_back(MapLamp(0, 0.0f, 0.0f, 0.0f, 40.0f));
    indoorPosts.lights[0].interior = true;
    indoorPosts.lights.push_back(MapLamp(0, 5.0f, 0.0f, 0.0f, 40.0f));
    MapLightHold outsideHold;
    SelectNear(outside, true, indoorPosts, outsideHold, 8);
    Check(outside.localLights.mapLightCount == 2 && UploadedNative(outside, 1) && UploadedNative(outside, 0) &&
              outsideHold.count == 0,
          "an interior lamp whose reach covers the camera takes a radius seat with the outdoor lamp");

    FrameInputs inside = MapView(0, 1000.0f);
    inside.localLights.cameraInterior = true;
    MapLightSet roomPosts;
    roomPosts.lights.push_back(MapLamp(0, 0.0f, 0.0f, 0.0f, 40.0f));
    roomPosts.lights[0].interior = true;
    roomPosts.lights.push_back(MapLamp(0, 0.0f, 0.0f, 6.0f, 40.0f));
    roomPosts.rooms.push_back(RoomBox(0, -20.0f, -20.0f, -20.0f, 20.0f, 20.0f, 20.0f));
    MapLightHold insideHold;
    SelectNear(inside, true, roomPosts, insideHold, 8);
    Check(inside.localLights.mapLightCount == 2 && UploadedNative(inside, 0) && UploadedNative(inside, 1) &&
              insideHold.count == 0,
          "inside a room, the indoor lamp and the outdoor lamp both take radius seats");

    FrameInputs bare = MapView(0, 1000.0f);
    bare.localLights.cameraInterior = true;
    MapLightSet bareLights;
    bareLights.lights.push_back(MapLamp(0, 0.0f, 0.0f, 0.0f, 40.0f));
    bareLights.lights[0].interior = true;
    bareLights.lights.push_back(MapLamp(0, 4.0f, 0.0f, 0.0f, 40.0f));
    MapLightHold bareHold;
    SelectNear(bare, true, bareLights, bareHold, 8);
    Check(bare.localLights.mapLightCount == 2 && bareHold.count == 0 && UploadedNative(bare, 0) &&
              UploadedNative(bare, 1),
          "inside, with no room box, an interior lamp and an outdoor lamp can both take radius seats");

    FrameInputs missed = MapView(0, 1000.0f);
    MapLightSet missedLights;
    missedLights.lights.push_back(MapLamp(0, 0.0f, 0.0f, -50.0f, 10.0f));
    MapLightHold missedHold;
    SelectNear(missed, true, missedLights, missedHold, 8);
    Check(missed.localLights.mapLightCount == 0 && missedHold.count == 0,
          "a lamp whose ball ends before the camera is left out of both sets");

    FrameInputs rearView = MapView(0, 1000.0f);
    for (int i = 0; i < 16; ++i)
        AddLiveTorch(rearView, 0.0f, 0.0f, 20.0f, 15.0f, static_cast<uintptr_t>(200 + i));
    MapLightSet rear;
    rear.lights.push_back(MapLamp(0, 0.0f, 0.0f, -10.0f, 40.0f));
    MapLightHold rearHold;
    SelectNear(rearView, true, rear, rearHold, 8);
    Check(rearView.localLights.pointLightCount == 17 && rearView.localLights.mapLightCount == 1 &&
              UploadedNative(rearView, 0) && rearHold.count == 0,
          "a lamp behind the camera whose reach covers the camera keeps a radius seat when the regular seats are full");

    FrameInputs blocked = MapView(0, 1000.0f);
    for (int i = 0; i < 16; ++i)
        AddLiveTorch(blocked, 0.0f, 0.0f, 20.0f, 15.0f, static_cast<uintptr_t>(300 + i));
    MapLightHold blockedHold;
    SelectNear(blocked, true, rear, blockedHold, 0);
    Check(blocked.localLights.pointLightCount == 16 && blocked.localLights.mapLightCount == 0,
          "zero radius seats leave a covering lamp out when the sixteen regular seats are full");

    FrameInputs switchedOff = MapView(0, 1000.0f);
    MapLightHold switchedHold;
    SelectNear(switchedOff, false, postLights, switchedHold, 8);
    Check(switchedOff.localLights.mapLightCount == 0 && switchedHold.count == 0,
          "map lights off leaves the radius seats empty");

    FrameInputs spell = MapView(0, 1000.0f);
    AddLiveTorch(spell, 0.0f, 0.0f, 0.0f, 40.0f, 7);
    MapLightSet spellLights;
    spellLights.lights.push_back(MapLamp(0, 3.0f, 0.0f, 0.0f, 40.0f));
    MapLightHold spellHold;
    SelectNear(spell, true, spellLights, spellHold, 8);
    Check(spell.localLights.pointLightCount == 2 && spell.localLights.mapLightCount == 1 && LiveNative(spell, 7) &&
              UploadedNative(spell, 0),
          "a live light keeps its regular seat and does not take a radius seat");
}
