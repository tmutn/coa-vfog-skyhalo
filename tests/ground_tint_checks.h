#pragma once

#include "config.h"
#include "ground_tint.h"

#include <cmath>
#include <cstring>
#include <limits>
#include <string>
#include <vector>

namespace
{
MapLight GroundLamp(int mapId, float x, float y, float z, float red, float green, float blue, float radius,
                    bool interior)
{
    MapLight light;
    light.mapId = mapId;
    light.position[0] = x;
    light.position[1] = y;
    light.position[2] = z;
    light.color[0] = red;
    light.color[1] = green;
    light.color[2] = blue;
    light.attenuation[0] = kMapLightAttenuation0;
    light.attenuation[1] = kMapLightAttenuation1;
    light.attenuation[2] = kMapLightAttenuation2;
    light.radius = radius;
    light.interior = interior;
    return light;
}

void ClearTerrainSlots(TerrainPointSlot slots[kTerrainPointLightSlots])
{
    std::memset(slots, 0, sizeof(TerrainPointSlot) * kTerrainPointLightSlots);
}

bool CloseTo(float actual, float expected)
{
    return std::fabs(actual - expected) <= 0.0001f;
}

float GridChannel(const std::vector<float>& grid, int x, int y, int z, int channel)
{
    const int index = ((z * kLightGridCells + y) * kLightGridCells + x) * 4 + channel;
    return grid[static_cast<size_t>(index)];
}

LightGridSample GridLamp(float x, float y, float z, float red, float green, float blue, float radius)
{
    LightGridSample lamp = {};
    lamp.position[0] = x;
    lamp.position[1] = y;
    lamp.position[2] = z;
    lamp.color[0] = red;
    lamp.color[1] = green;
    lamp.color[2] = blue;
    lamp.radius = radius;
    return lamp;
}

bool SlotHolds(const TerrainPointSlot& slot, float x, float y, float z, float red, float green, float blue)
{
    return slot.position[0] == x && slot.position[1] == y && slot.position[2] == z && slot.position[3] == 1.0f &&
           slot.color[0] == red && slot.color[1] == green && slot.color[2] == blue && slot.color[3] == 0.0f &&
           slot.attenuation[0] == kMapLightAttenuation0 && slot.attenuation[1] == kMapLightAttenuation1 &&
           slot.attenuation[2] == kMapLightAttenuation2 && slot.attenuation[3] == 0.0f;
}

void CheckGroundTint(const std::wstring& outDir, const std::wstring& shippedIni)
{
    const float origin[3] = {0.0f, 0.0f, 0.0f};
    const float camera[3] = {1.0f, 1.0f, 1.0f};
    TerrainPointSlot slots[kTerrainPointLightSlots];
    ClearTerrainSlots(slots);
    slots[0].color[0] = 0.3f;
    const MapLight nearby = GroundLamp(0, 10.0f, 4.0f, 2.0f, 1.0f, 0.5f, 0.125f, 40.0f, false);
    TerrainSlotFill untouched = FillTerrainPointSlots(slots, origin, 10.0f, camera, 0, 0.0f, &nearby, 1);
    Check(!untouched.wrote && !untouched.needsPointLightShader && slots[0].color[0] == 0.3f &&
              slots[0].position[3] == 0.0f,
          "GroundTint 0 leaves the terrain slots untouched");

    ClearTerrainSlots(slots);
    TerrainSlotFill filled = FillTerrainPointSlots(slots, origin, 10.0f, camera, 0, 1.0f, &nearby, 1);
    Check(filled.wrote && filled.needsPointLightShader &&
              SlotHolds(slots[0], 9.0f, 3.0f, 1.0f, kGroundTintCeiling, kGroundTintCeiling, 0.125f) &&
              slots[1].position[3] == 0.0f,
          "one outdoor lamp fills the first empty terrain slot under the camera and under the colour cap");

    ClearTerrainSlots(slots);
    const MapLight dim = GroundLamp(0, 4.0f, 1.0f, 1.0f, 0.25f, 0.25f, 0.25f, 40.0f, false);
    TerrainSlotFill half = FillTerrainPointSlots(slots, origin, 10.0f, camera, 0, 0.5f, &dim, 1);
    Check(half.wrote && SlotHolds(slots[0], 3.0f, 0.0f, 0.0f, 0.125f, 0.125f, 0.125f),
          "GroundTint multiplies the file colour when that stays under the cap");

    ClearTerrainSlots(slots);
    TerrainSlotFill raised = FillTerrainPointSlots(slots, origin, 10.0f, camera, 0, 2.0f, &dim, 1);
    Check(raised.wrote && slots[0].color[0] == kGroundTintCeiling && slots[0].color[1] == kGroundTintCeiling &&
              slots[0].color[2] == kGroundTintCeiling,
          "GroundTint 2 still stops each channel at the cap");

    ClearTerrainSlots(slots);
    const MapLight indoors = GroundLamp(0, 2.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 40.0f, true);
    const MapLight otherMap = GroundLamp(1, 2.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 40.0f, false);
    const MapLight unlit = GroundLamp(0, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 40.0f, false);
    const MapLight noReach = GroundLamp(0, 2.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, false);
    MapLight broken = GroundLamp(0, 2.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 40.0f, false);
    broken.position[0] = std::numeric_limits<float>::quiet_NaN();
    const MapLight rejected[] = {indoors, otherMap, unlit, noReach, broken};
    TerrainSlotFill skipped = FillTerrainPointSlots(slots, origin, 10.0f, camera, 0, 1.0f, rejected, 5);
    Check(!skipped.wrote && slots[0].position[3] == 0.0f,
          "indoor lamps, other maps, dark lamps, zero reach, and a broken position stay out of the terrain slots");

    ClearTerrainSlots(slots);
    const MapLight distant = GroundLamp(0, 100.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 40.0f, false);
    const MapLight beyondCap = GroundLamp(0, 50.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 80.0f, false);
    const MapLight insideCap = GroundLamp(0, 30.0f, 0.0f, 0.0f, 0.125f, 0.0f, 0.0f, 80.0f, false);
    Check(!FillTerrainPointSlots(slots, origin, 0.0f, origin, 0, 1.0f, &distant, 1).wrote &&
              !FillTerrainPointSlots(slots, origin, 0.0f, origin, 0, 1.0f, &beyondCap, 1).wrote,
          "a lamp past its own radius, capped at 40, does not reach the chunk");
    TerrainSlotFill capped = FillTerrainPointSlots(slots, origin, 0.0f, origin, 0, 1.0f, &insideCap, 1);
    Check(capped.wrote && slots[0].position[0] == 30.0f && slots[0].color[0] == 0.125f,
          "a stored radius above 40 still lights a chunk inside the 40 yard cap");

    ClearTerrainSlots(slots);
    slots[0].position[3] = 1.0f;
    slots[0].color[0] = 0.5f;
    slots[1].position[3] = 1.0f;
    slots[1].color[1] = 0.5f;
    const MapLight third = GroundLamp(0, 6.0f, 0.0f, 0.0f, 0.125f, 0.0f, 0.0f, 40.0f, false);
    TerrainSlotFill spare = FillTerrainPointSlots(slots, origin, 10.0f, origin, 0, 1.0f, &third, 1);
    Check(spare.wrote && !spare.needsPointLightShader && slots[0].color[0] == 0.5f && slots[1].color[1] == 0.5f &&
              SlotHolds(slots[2], 6.0f, 0.0f, 0.0f, 0.125f, 0.0f, 0.0f),
          "client terrain lights keep their slots and a file lamp takes the empty one");

    ClearTerrainSlots(slots);
    slots[0].position[3] = 1.0f;
    slots[1].position[3] = 1.0f;
    slots[2].position[3] = 1.0f;
    const MapLight blocked = GroundLamp(0, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 40.0f, false);
    TerrainSlotFill full = FillTerrainPointSlots(slots, origin, 10.0f, origin, 0, 1.0f, &blocked, 1);
    Check(!full.wrote && !full.needsPointLightShader && slots[0].position[3] == 1.0f && slots[0].color[0] == 0.0f,
          "three client terrain lights leave no slot for a file lamp");

    ClearTerrainSlots(slots);
    const MapLight lamps[] = {
        GroundLamp(0, 20.0f, 0.0f, 0.0f, 0.125f, 0.0f, 0.0f, 40.0f, false),
        GroundLamp(0, 0.0f, 8.0f, 0.0f, 0.0f, 0.125f, 0.0f, 40.0f, false),
        GroundLamp(0, 0.0f, 0.0f, 12.0f, 0.0f, 0.0f, 0.125f, 40.0f, false),
    };
    TerrainSlotFill ordered = FillTerrainPointSlots(slots, origin, 10.0f, origin, 0, 1.0f, lamps, 3);
    Check(ordered.needsPointLightShader && slots[0].position[1] == 8.0f && slots[0].color[1] == 0.125f &&
              slots[1].position[2] == 12.0f && slots[1].color[2] == 0.125f && slots[2].position[0] == 20.0f &&
              slots[2].color[0] == 0.125f,
          "empty terrain slots take the nearest file lamps, nearest first");

    ClearTerrainSlots(slots);
    slots[1].position[3] = 1.0f;
    slots[2].position[3] = 1.0f;
    const MapLight ties[] = {
        GroundLamp(0, 10.0f, 0.0f, 0.0f, 0.125f, 0.0f, 0.0f, 40.0f, false),
        GroundLamp(0, 0.0f, 10.0f, 0.0f, 0.0f, 0.125f, 0.0f, 40.0f, false),
    };
    TerrainSlotFill tie = FillTerrainPointSlots(slots, origin, 10.0f, origin, 0, 1.0f, ties, 2);
    Check(tie.wrote && !tie.needsPointLightShader && slots[0].color[0] == 0.125f && slots[0].color[1] == 0.0f,
          "two lamps at the same distance keep the earlier file row");

    const float stand[3] = {0.0f, 0.0f, 0.0f};
    GroundTintLamp surface[kGroundTintSurfaceLamps];
    Check(SelectGroundTintLamps(nullptr, 4, stand, 0, &indoors, 1) == 0 &&
              SelectGroundTintLamps(surface, 0, stand, 0, &indoors, 1) == 0 &&
              SelectGroundTintLamps(surface, 4, stand, 0, &indoors, 1) == 0,
          "a missing output, no room, or an indoor lamp adds nothing to the surface tint");
    const MapLight street[] = {
        GroundLamp(0, 30.0f, 0.0f, 0.0f, 0.9f, 0.7f, 0.3f, 40.0f, false),
        GroundLamp(1, 2.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 40.0f, false),
        GroundLamp(0, 8.0f, 0.0f, 4.0f, 0.4f, 0.2f, 0.05f, 80.0f, false),
        GroundLamp(0, 130.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 80.0f, false),
    };
    const int closest = SelectGroundTintLamps(surface, 4, stand, 0, street, 4);
    Check(closest == 2 && surface[0].position[0] == 8.0f && surface[0].radius == kMapLightRadiusCap &&
              surface[0].color[0] == 0.4f && surface[0].attenuation[0] == kMapLightAttenuation0 &&
              surface[1].position[0] == 30.0f,
          "surface tint keeps outdoor lamps on this map, nearest first, with radius capped at 40");
    MapLight crowd[kGroundTintSurfaceLamps + 1];
    for (int i = 0; i < kGroundTintSurfaceLamps + 1; ++i)
        crowd[i] = GroundLamp(0, static_cast<float>(i + 1), 0.0f, 0.0f, 0.2f, 0.1f, 0.0f, 40.0f, false);
    const int kept = SelectGroundTintLamps(surface, 32, stand, 0, crowd, kGroundTintSurfaceLamps + 1);
    Check(kept == kGroundTintSurfaceLamps && surface[0].position[0] == 1.0f &&
              surface[kGroundTintSurfaceLamps - 1].position[0] == static_cast<float>(kGroundTintSurfaceLamps),
          "surface tint keeps the sixteen lamps nearest the camera");
    const MapLight farSide = GroundLamp(0, -6.0f, 0.0f, 0.0f, 0.5f, 0.4f, 0.2f, 40.0f, false);
    const MapLight farther = GroundLamp(0, 20.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 40.0f, false);
    const MapLight pair[] = {farther, farSide};
    const int sides = SelectGroundTintLamps(surface, 4, stand, 0, pair, 2);
    Check(sides == 2 && surface[0].position[0] == -6.0f && surface[1].position[0] == 20.0f,
          "surface tint keeps a lamp on the far side of the camera, nearest first");

    const float standOnCell[3] = {4.0f, 4.0f, 4.0f};
    std::vector<float> grid(static_cast<size_t>(kLightGridCells) * kLightGridCells * kLightGridCells * 4);
    float gridOrigin[3] = {};
    const LightGridSample home = GridLamp(4.0f, 4.0f, 4.0f, 1.0f, 0.0f, 0.0f, 32.0f);
    Check(FillLightGrid(grid.data(), standOnCell, 8.0f, &home, 1, 1.0f, 0.0f, 1.5f, 16.0f, gridOrigin) &&
              gridOrigin[0] == -128.0f && gridOrigin[1] == -128.0f && gridOrigin[2] == -128.0f &&
              CloseTo(GridChannel(grid, 16, 16, 16, 0), 1.0f) && CloseTo(GridChannel(grid, 17, 16, 16, 0), 0.75f),
          "a lamp paints its own cell and the next cell falls off across the pool");
    const LightGridSample pairLamps[] = {
        GridLamp(4.0f, 4.0f, 4.0f, 0.5f, 0.0f, 0.0f, 32.0f),
        GridLamp(4.0f, 4.0f, 4.0f, 0.25f, 0.0f, 0.0f, 32.0f),
    };
    Check(FillLightGrid(grid.data(), standOnCell, 8.0f, pairLamps, 2, 1.0f, 0.0f, 1.5f, 16.0f, gridOrigin) &&
              CloseTo(GridChannel(grid, 16, 16, 16, 0), 0.75f),
          "two lamps add their colours in the same cell");
    const LightGridSample bright[] = {
        GridLamp(4.0f, 4.0f, 4.0f, 1.0f, 0.0f, 0.0f, 32.0f),
        GridLamp(4.0f, 4.0f, 4.0f, 1.0f, 0.0f, 0.0f, 32.0f),
    };
    Check(FillLightGrid(grid.data(), standOnCell, 8.0f, bright, 2, 1.0f, 0.0f, 0.5f, 16.0f, gridOrigin) &&
              CloseTo(GridChannel(grid, 16, 16, 16, 0), 0.5f),
          "the ceiling stops a cell when two lamps would pass it");
    Check(FillLightGrid(grid.data(), standOnCell, 8.0f, &home, 1, 1.0f, 1.0f, 1.5f, 16.0f, gridOrigin) &&
              CloseTo(GridChannel(grid, 17, 16, 16, 0), 1.0f) && CloseTo(GridChannel(grid, 20, 16, 16, 0), 1.0f) &&
              CloseTo(GridChannel(grid, 21, 16, 16, 0), 0.0f),
          "flatness 1 keeps the pool even out to its edge");
    Check(FillLightGrid(grid.data(), standOnCell, 8.0f, &home, 1, 1.0f, 0.0f, 1.5f, 16.0f, gridOrigin) &&
              CloseTo(GridChannel(grid, 16, 16, 17, 0), 1.0f) && CloseTo(GridChannel(grid, 16, 16, 19, 0), 0.0f),
          "a lamp lights cells within its height window and leaves the cell past that window dark");
    float shifted[3] = {};
    float stepped[3] = {};
    const float still[3] = {7.9f, 4.0f, 4.0f};
    const float nextCell[3] = {8.0f, 4.0f, 4.0f};
    FillLightGrid(grid.data(), still, 8.0f, nullptr, 0, 1.0f, 0.0f, 1.5f, 16.0f, shifted);
    FillLightGrid(grid.data(), nextCell, 8.0f, nullptr, 0, 1.0f, 0.0f, 1.5f, 16.0f, stepped);
    Check(shifted[0] == -128.0f && stepped[0] == -120.0f,
          "the grid origin stays put inside a cell and steps by one cell at the boundary");

    const float gatherAt[3] = {0.0f, 0.0f, 0.0f};
    const MapLight outdoor = GroundLamp(0, 4.0f, 0.0f, 0.0f, 0.5f, 0.25f, 0.0f, 40.0f, false);
    const MapLight indoor = GroundLamp(0, 2.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 40.0f, true);
    const MapLight both[] = {indoor, outdoor};
    LightGridSample gathered[4];
    const PointLightUpload brightUpload = {false, 4.0f};
    const PointLightUpload unitUpload = {false, 1.0f};
    const int outsideCount = CollectLightGridSamples(gathered, 4, gatherAt, 0, false, nullptr, 0, both, 2, nullptr,
                                                     0, true, 80.0f, brightUpload);
    LightGridSample outsideSample = {};
    if (outsideCount == 1)
        outsideSample = gathered[0];
    const int unitCount = CollectLightGridSamples(gathered, 4, gatherAt, 0, false, nullptr, 0, &outdoor, 1, nullptr,
                                                  0, true, 80.0f, unitUpload);
    LightGridSample unitSample = {};
    if (unitCount == 1)
        unitSample = gathered[0];
    const int brightCount = CollectLightGridSamples(gathered, 4, gatherAt, 0, false, nullptr, 0, &outdoor, 1,
                                                    nullptr, 0, true, 80.0f, brightUpload);
    Check(outsideCount == 1 && outsideSample.position[0] == 4.0f && outsideSample.color[0] == 0.5f,
          "outside, an interior lamp stays out of the light grid");
    Check(brightCount == 1 && unitCount == 1 && gathered[0].color[0] == unitSample.color[0] &&
              gathered[0].radius == unitSample.radius && gathered[0].radius == kMapLightRadiusCap,
          "MapLightIntensity does not change a grid cell's colour or reach");
    MapLightRoomBox room = {};
    room.mapId = 0;
    room.minCorner[0] = room.minCorner[1] = room.minCorner[2] = -10.0f;
    room.maxCorner[0] = room.maxCorner[1] = room.maxCorner[2] = 10.0f;
    const int roomCount = CollectLightGridSamples(gathered, 4, gatherAt, 0, true, &room, 1, both, 2, nullptr, 0,
                                                  true, 80.0f, unitUpload);
    Check(roomCount == 1 && gathered[0].position[0] == 2.0f,
          "inside a room, the grid keeps that room's lamp and leaves the outdoor lamp out");
    LocalPointLight live = {};
    live.position[0] = 6.0f;
    live.color[0] = 0.25f;
    live.color[1] = 0.125f;
    live.cutoff = 18.0f;
    live.enabled = 1;
    const int withoutLive = CollectLightGridSamples(gathered, 4, gatherAt, 0, false, nullptr, 0, &outdoor, 1, &live,
                                                    1, false, 80.0f, unitUpload);
    const int withLive = CollectLightGridSamples(gathered, 4, gatherAt, 0, false, nullptr, 0, &outdoor, 1, &live, 1,
                                                 true, 80.0f, unitUpload);
    bool sawLive = false;
    bool sawFile = false;
    for (int i = 0; i < withLive; ++i)
    {
        sawLive = sawLive || (gathered[i].position[0] == 6.0f && gathered[i].radius == 18.0f &&
                              gathered[i].color[0] == 0.25f);
        sawFile = sawFile || gathered[i].position[0] == 4.0f;
    }
    Check(withoutLive == 1 && withLive == 2 && sawLive && sawFile,
          "live lights paint the grid only when Grid live lights is on");

    Check(Config().groundTint == 0.0f, "GroundTint defaults to 0");
    Check(Config().proximityLights == 8 && Config().groundCell == 8.0f && Config().groundPool == 1.0f &&
              Config().groundFlat == 0.8f && Config().groundCeiling == 0.5f && Config().groundExtent == 80.0f &&
              Config().groundHeight == 16.0f && Config().groundLive,
          "radius seats and the light grid use their testing defaults");
    const std::wstring tintIni = outDir + L"\\ground-tint.ini";
    WritePrivateProfileStringW(L"CoAVolFog", L"GroundTint", L"9", tintIni.c_str());
    ConfigStore store;
    store.Load(NarrowPath(tintIni));
    Check(store.Get().groundTint == 2.0f, "GroundTint=9 clamps to 2");
    WritePrivateProfileStringW(L"CoAVolFog", L"GroundTint", nullptr, tintIni.c_str());
    store.Load(NarrowPath(tintIni));
    Check(store.Get().groundTint == 0.0f, "an absent GroundTint key stays 0");
    WritePrivateProfileStringW(L"CoAVolFog", L"GroundCell", L"99", tintIni.c_str());
    WritePrivateProfileStringW(L"CoAVolFog", L"ProximityLights", L"9", tintIni.c_str());
    WritePrivateProfileStringW(L"CoAVolFog", L"GroundLive", L"0", tintIni.c_str());
    store.Load(NarrowPath(tintIni));
    Check(store.Get().groundCell == 16.0f && store.Get().proximityLights == 8 && !store.Get().groundLive,
          "GroundCell, ProximityLights, and GroundLive clamp into their ranges");
    WritePrivateProfileStringW(L"CoAVolFog", L"GroundCell", nullptr, tintIni.c_str());
    WritePrivateProfileStringW(L"CoAVolFog", L"ProximityLights", nullptr, tintIni.c_str());
    WritePrivateProfileStringW(L"CoAVolFog", L"GroundLive", nullptr, tintIni.c_str());
    store.Load(NarrowPath(tintIni));
    Check(store.Get().groundCell == 8.0f && store.Get().proximityLights == 8 && store.Get().groundLive,
          "absent grid keys keep the testing defaults");
    const std::string shipped = ReadText(shippedIni);
    Check(shipped.find("GroundTint=0") != std::string::npos, "the shipped ini documents GroundTint=0");
    Check(shipped.find("ProximityLights=8") != std::string::npos &&
              shipped.find("GroundCell=8") != std::string::npos && shipped.find("GroundPool=1") != std::string::npos &&
              shipped.find("GroundFlat=0.8") != std::string::npos &&
              shipped.find("GroundCeiling=0.5") != std::string::npos &&
              shipped.find("GroundExtent=80") != std::string::npos &&
              shipped.find("GroundHeight=16") != std::string::npos && shipped.find("GroundLive=1") != std::string::npos,
          "the shipped ini documents the radius seats and the light grid");
}
}
