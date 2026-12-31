#pragma once

#include "client_lights.h"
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
    SelectSharedPointLights(frame, true, mapLights, lights, hold);
}
}

void CheckMapLights(const std::wstring& outDir, const std::wstring& shippedIni)
{
    Check(!Config().mapLights && Config().torchedFileLights && Config().torchedFileIntensity == 1.0f &&
              Config().fileLightEqualize == 1.52f,
          "map lights default off, torched file lights on, intensity 1, and equalize 1.52");
    const std::string shippedText = ReadText(shippedIni);
    Check(shippedText.find("MapLights=0") != std::string::npos &&
              shippedText.find("TorchedFileIntensity=1") != std::string::npos &&
              shippedText.find("MapLightIntensity") == std::string::npos &&
              shippedText.find("ProximityLights") == std::string::npos &&
              shippedText.find("FileLightEqualize=1.52") != std::string::npos,
          "the shipped ini documents MapLights=0, intensity 1, and FileLightEqualize=1.52");

    const std::wstring mapIni = FullPath(outDir + L"\\map-lights.ini");
    Check(CopyFileW(shippedIni.c_str(), mapIni.c_str(), FALSE) != FALSE, "shipped CoAVolFog.ini copied for map lights");
    ConfigStore documented;
    documented.Load(NarrowPath(mapIni));
    Check(!documented.Get().mapLights && documented.Get().torchedFileIntensity == 1.0f &&
              documented.Get().fileLightEqualize == 1.52f,
          "MapLights=0 stays off at intensity 1 and equalize 1.52");
    WritePrivateProfileStringW(L"CoAVolFog", L"MapLights", nullptr, mapIni.c_str());
    documented.Load(NarrowPath(mapIni));
    Check(!documented.Get().mapLights, "an absent MapLights key stays off when FileLights is also absent");
    WritePrivateProfileStringW(L"CoAVolFog", L"FileLights", L"2", mapIni.c_str());
    documented.Load(NarrowPath(mapIni));
    Check(documented.Get().mapLights, "an absent MapLights key follows FileLights, and 2 clamps on");
    WritePrivateProfileStringW(L"CoAVolFog", L"MapLights", L"0", mapIni.c_str());
    documented.Load(NarrowPath(mapIni));
    Check(!documented.Get().mapLights, "MapLights=0 stays off while FileLights=2 is still present");
    WritePrivateProfileStringW(L"CoAVolFog", L"TorchedFileIntensity", nullptr, mapIni.c_str());
    WritePrivateProfileStringW(L"CoAVolFog", L"FileLightIntensity", L"2", mapIni.c_str());
    documented.Load(NarrowPath(mapIni));
    Check(documented.Get().torchedFileIntensity == 2.0f, "an absent TorchedFileIntensity follows FileLightIntensity");
    WritePrivateProfileStringW(L"CoAVolFog", L"FileLightIntensity", nullptr, mapIni.c_str());
    WritePrivateProfileStringW(L"CoAVolFog", L"TorchedFileIntensity", L"9", mapIni.c_str());
    WritePrivateProfileStringW(L"CoAVolFog", L"MapLightIntensity", L"9", mapIni.c_str());
    documented.Load(NarrowPath(mapIni));
    Check(documented.Get().torchedFileIntensity == 4.0f,
          "TorchedFileIntensity=9 clamps to 4 and a leftover MapLightIntensity key is ignored");
    WritePrivateProfileStringW(L"CoAVolFog", L"FileLightEqualize", L"9", mapIni.c_str());
    documented.Load(NarrowPath(mapIni));
    Check(documented.Get().fileLightEqualize == 8.0f, "FileLightEqualize=9 clamps to 8");
    WritePrivateProfileStringW(L"CoAVolFog", L"FileLightEqualize", nullptr, mapIni.c_str());
    documented.Load(NarrowPath(mapIni));
    Check(documented.Get().fileLightEqualize == 1.52f, "an absent FileLightEqualize key stays 1.52");
    Config off;
    Config on = off;
    on.mapLights = true;
    Check(!SameFogSettings(off, on) && SettingChanges(off, on) == "MapLights 0 -> 1",
          "map lights discard fog history and log MapLights 0 -> 1");
    Config brighter;
    brighter.torchedFileIntensity = 2.0f;
    Check(!SameFogSettings(Config(), brighter) && SettingChanges(Config(), brighter) == "TorchedFileIntensity 1 -> 2",
          "TorchedFileIntensity defaults to 1, discards fog history and logs its change");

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

    const float camera[3] = {};
    LocalLightInputs ranked;
    LocalPointLight behind = {};
    behind.position[2] = -30.0f;
    behind.color[0] = behind.color[1] = behind.color[2] = 4.0f;
    behind.attenuation[0] = 1.0f;
    behind.enabled = 1;
    behind.nativeId = 3;
    LocalPointLight ahead = {};
    ahead.position[2] = 2.0f;
    ahead.color[0] = ahead.color[1] = ahead.color[2] = 0.05f;
    ahead.attenuation[0] = 1.0f;
    ahead.enabled = 1;
    ahead.nativeId = 4;
    Check(engine::SelectLocalPointLight(ranked, ahead, camera, {}) &&
              engine::SelectLocalPointLight(ranked, behind, camera, {}) && ranked.pointLightCount == 2 &&
              ranked.pointLights[0].nativeId == 3,
          "a strong light behind the camera beats a dim light in front");

    LocalLightInputs eight;
    for (int i = 0; i < 8; ++i)
    {
        LocalPointLight light = {};
        light.position[0] = static_cast<float>(i);
        light.color[0] = light.color[1] = light.color[2] = 1.0f;
        light.attenuation[0] = 1.0f;
        light.enabled = 1;
        light.nativeId = static_cast<uintptr_t>(20 + i);
        engine::SelectLocalPointLight(eight, light, camera, {});
    }
    LocalPointLight ninth = {};
    ninth.position[0] = 40.0f;
    ninth.color[0] = ninth.color[1] = ninth.color[2] = 0.05f;
    ninth.attenuation[0] = 1.0f;
    ninth.enabled = 1;
    ninth.nativeId = 90;
    bool ninthOut = !engine::SelectLocalPointLight(eight, ninth, camera, {}) && eight.pointLightCount == 8;
    for (uint32_t i = 0; i < eight.pointLightCount; ++i)
        ninthOut = ninthOut && eight.pointLights[i].nativeId != 90;
    Check(ninthOut, "a ninth weaker light stays out of the eight");

    FrameInputs fileFrame = MapView(0, 1000.0f);
    AddLiveTorch(fileFrame, 0.0f, 0.0f, 5.0f, 15.0f, 9);
    MapLightSet fileSet;
    fileSet.lights.push_back(MapLamp(0, 2.0f, 0.0f, 0.0f, 10.0f));
    MapLightHold fileHold;
    SelectMap(fileFrame, true, fileSet, fileHold);
    Check(fileFrame.localLights.pointLightCount == 1 && fileFrame.localLights.mapLightCount == 0 &&
              fileFrame.localLights.mapRecordCount == 1 && LiveNative(fileFrame, 9),
          "a file lamp does not increase mapLightCount or the fog upload");
    SelectSharedPointLights(fileFrame, false, true, fileSet, fileHold);
    Check(fileFrame.localLights.pointLightCount == 0 && fileFrame.localLights.mapLightCount == 0 &&
              fileFrame.localLights.mapRecordCount == 0,
          "local lights off leaves the fog upload empty");

    const uintptr_t ownedId = 0x41000;
    SetClientLightNodes(&ownedId, 1);
    LocalPointLight owned = {};
    owned.position[0] = 1.0f;
    owned.color[0] = owned.color[1] = owned.color[2] = 8.0f;
    owned.attenuation[0] = 1.0f;
    owned.enabled = 1;
    owned.nativeId = ownedId;
    LocalPointLight plain = owned;
    plain.nativeId = 0x41001;
    plain.color[0] = plain.color[1] = plain.color[2] = 0.2f;
    plain.position[0] = 4.0f;
    LocalLightInputs ownedInputs;
    Check(!engine::SelectLocalPointLight(ownedInputs, owned, camera, {}) &&
              engine::SelectLocalPointLight(ownedInputs, plain, camera, {}) && ownedInputs.pointLightCount == 1 &&
              ownedInputs.pointLights[0].nativeId == plain.nativeId,
          "a node this DLL registered is not one of the eight");
    SetClientLightNodes(nullptr, 0);
    ResetFileSeatIndex();
}
