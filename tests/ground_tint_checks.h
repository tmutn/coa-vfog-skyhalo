#pragma once

#include "config.h"
#include "ground_tint.h"

#include <cstring>
#include <limits>
#include <string>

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

    Check(Config().groundTint == 0.0f, "GroundTint defaults to 0");
    const std::wstring tintIni = outDir + L"\\ground-tint.ini";
    WritePrivateProfileStringW(L"CoAVolFog", L"GroundTint", L"9", tintIni.c_str());
    ConfigStore store;
    store.Load(NarrowPath(tintIni));
    Check(store.Get().groundTint == 2.0f, "GroundTint=9 clamps to 2");
    WritePrivateProfileStringW(L"CoAVolFog", L"GroundTint", nullptr, tintIni.c_str());
    store.Load(NarrowPath(tintIni));
    Check(store.Get().groundTint == 0.0f, "an absent GroundTint key stays 0");
    const std::string shipped = ReadText(shippedIni);
    Check(shipped.find("GroundTint=0") != std::string::npos, "the shipped ini documents GroundTint=0");
}
}
