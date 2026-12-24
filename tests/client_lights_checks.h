#pragma once

#include "client_lights.h"
#include "ground_tint.h"

#include <cstdint>
#include <string>

namespace
{
MapLight DuskLamp(int mapId, float x, float y, float z, bool interior)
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
    light.radius = 40.0f;
    light.interior = interior;
    return light;
}

MapLightRoomBox DuskRoom(int mapId, float minX, float minY, float minZ, float maxX, float maxY, float maxZ)
{
    MapLightRoomBox box = {};
    box.mapId = mapId;
    box.minCorner[0] = minX;
    box.minCorner[1] = minY;
    box.minCorner[2] = minZ;
    box.maxCorner[0] = maxX;
    box.maxCorner[1] = maxY;
    box.maxCorner[2] = maxZ;
    return box;
}

FrameInputs DuskView(int mapId)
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
    frame.farClip = 1000.0f;
    frame.mapId = mapId;
    return frame;
}

bool DuskSeated(const FrameInputs& frame, uintptr_t nativeId)
{
    for (uint32_t i = 0; i < frame.localLights.pointLightCount; ++i)
        if (frame.localLights.pointLights[i].nativeId == nativeId)
            return true;
    return false;
}

void ClearDuskwoodClientState()
{
    SetClientLightClaims(nullptr, 0);
    SetClientLightNodes(nullptr, 0);
}
}

void CheckDuskwoodClientLights(const std::wstring& outDir, const std::wstring& shippedIni)
{
    ClearDuskwoodClientState();
    const float darkshire[3] = {-10560.0f, -1200.0f, 50.0f};
    const MapLight post = DuskLamp(0, darkshire[0], darkshire[1], darkshire[2], false);
    Check(DuskwoodClientLamp(post, 0, darkshire, false, nullptr, 0),
          "a Duskwood outdoor lamp joins the client list");
    const MapLight storm = DuskLamp(0, -8800.0f, 800.0f, 50.0f, false);
    const MapLight goldshire = DuskLamp(0, -9460.0f, 60.0f, 50.0f, false);
    const MapLight sentinel = DuskLamp(0, -10630.0f, 1040.0f, 50.0f, false);
    Check(!DuskwoodClientLamp(storm, 0, darkshire, false, nullptr, 0) &&
              !DuskwoodClientLamp(goldshire, 0, darkshire, false, nullptr, 0) &&
              !DuskwoodClientLamp(sentinel, 0, darkshire, false, nullptr, 0),
          "Stormwind, Goldshire, and Sentinel Hill stay off the client list");
    MapLight copy = post;
    copy.mapId = 4418;
    Check(!DuskwoodClientLamp(copy, 0, darkshire, false, nullptr, 0) &&
              !DuskwoodClientLamp(post, 1, darkshire, false, nullptr, 0),
          "the other Azeroth copy and another map stay off the client list");
    const MapLight edge = DuskLamp(0, kDuskwoodMinX, kDuskwoodMaxY, 0.0f, false);
    const MapLight past = DuskLamp(0, kDuskwoodMaxX, kDuskwoodMaxY + 1.0f, 0.0f, false);
    Check(DuskwoodClientLamp(edge, 0, edge.position, false, nullptr, 0) &&
              !DuskwoodClientLamp(past, 0, past.position, false, nullptr, 0),
          "the Duskwood box includes its far edges and excludes the next yard");

    const MapLight indoor = DuskLamp(0, darkshire[0], darkshire[1], darkshire[2], true);
    Check(!DuskwoodClientLamp(indoor, 0, darkshire, false, nullptr, 0),
          "outside, an interior Duskwood lamp stays off the client list");
    const MapLightRoomBox room = DuskRoom(0, -10600.0f, -1300.0f, 0.0f, -10500.0f, -1100.0f, 100.0f);
    Check(DuskwoodClientLamp(indoor, 0, darkshire, true, &room, 1) &&
              !DuskwoodClientLamp(post, 0, darkshire, true, &room, 1),
          "inside its room, only that room's Duskwood lamp joins the client list");
    Check(DuskwoodClientLamp(indoor, 0, darkshire, true, nullptr, 0) &&
              DuskwoodClientLamp(post, 0, darkshire, true, nullptr, 0),
          "inside, with no room box, interior and outdoor Duskwood lamps both join");
    const MapLightRoomBox stormRoom = DuskRoom(0, -8900.0f, 700.0f, 0.0f, -8700.0f, 900.0f, 100.0f);
    const float stormCamera[3] = {-8800.0f, 800.0f, 20.0f};
    Check(!DuskwoodClientLamp(post, 0, stormCamera, true, &stormRoom, 1),
          "inside another room, a Duskwood outdoor lamp leaves the client list");

    MapLightSet set;
    set.lights.push_back(DuskLamp(0, 0.0f, 0.0f, 0.0f, false));
    set.lights.push_back(DuskLamp(0, 0.0f, 0.0f, 10.0f, false));
    const uint8_t linked[] = {1, 0};
    SetClientLightClaims(linked, 2);
    FrameInputs claimed = DuskView(0);
    MapLightHold claimedHold;
    SelectSharedPointLights(claimed, true, true, set, {}, claimedHold, 0);
    Check(!DuskSeated(claimed, 0) && DuskSeated(claimed, 1) && claimed.localLights.mapLightCount == 1,
          "a linked file lamp leaves the fog seats and the other lamp keeps one");
    ClearDuskwoodClientState();
    FrameInputs open = DuskView(0);
    MapLightHold openHold;
    SelectSharedPointLights(open, true, true, set, {}, openHold, 0);
    Check(DuskSeated(open, 0) && DuskSeated(open, 1) && open.localLights.mapLightCount == 2,
          "with nothing linked, both file lamps keep fog seats");
    SetClientLightClaims(linked, 2);
    FrameInputs radius = DuskView(0);
    MapLightHold radiusHold;
    SelectSharedPointLights(radius, true, true, set, {}, radiusHold, 8);
    Check(!DuskSeated(radius, 0) && DuskSeated(radius, 1) && radius.localLights.mapLightCount == 1,
          "a linked lamp is left out of the radius seats as well");

    const MapLight file = DuskLamp(0, 4.0f, 0.0f, 0.0f, false);
    LocalPointLight ours = {};
    ours.position[0] = 6.0f;
    ours.color[0] = 0.25f;
    ours.cutoff = 18.0f;
    ours.enabled = 1;
    ours.nativeId = 0x20000;
    LocalPointLight torch = {};
    torch.position[0] = 8.0f;
    torch.color[0] = 0.5f;
    torch.cutoff = 18.0f;
    torch.enabled = 1;
    torch.nativeId = 7;
    const LocalPointLight live[2] = {ours, torch};
    const float gridCamera[3] = {};
    LightGridSample gathered[4];
    const uint8_t fileClaim[] = {1};
    SetClientLightClaims(fileClaim, 1);
    SetClientLightNodes(&ours.nativeId, 1);
    const int kept = CollectLightGridSamples(gathered, 4, gridCamera, 0, false, nullptr, 0, &file, 1, live, 2, true,
                                             80.0f, {});
    bool sawFile = false;
    bool sawOurs = false;
    bool sawTorch = false;
    for (int i = 0; i < kept; ++i)
    {
        sawFile = sawFile || gathered[i].position[0] == 4.0f;
        sawOurs = sawOurs || gathered[i].position[0] == 6.0f;
        sawTorch = sawTorch || (gathered[i].position[0] == 8.0f && gathered[i].color[0] == 0.5f);
    }
    ClearDuskwoodClientState();
    const int all = CollectLightGridSamples(gathered, 4, gridCamera, 0, false, nullptr, 0, &file, 1, live, 2, true,
                                            80.0f, {});
    Check(kept == 2 && sawFile && !sawOurs && sawTorch && all == 3,
          "the grid keeps the file lamp and a real torch, and drops the linked client node");

    Check(Config().duskwoodLights, "Duskwood lights default on");
    Config tuned;
    tuned.duskwoodLights = false;
    Check(!SameFogSettings(Config(), tuned) && SettingChanges(Config(), tuned) == "DuskwoodLights 1 -> 0",
          "Duskwood lights default on, discard fog history, and log the change");
    const std::wstring duskIni = FullPath(outDir + L"\\duskwood-lights.ini");
    Check(CopyFileW(shippedIni.c_str(), duskIni.c_str(), FALSE) != FALSE, "shipped ini copied for Duskwood lights");
    const std::string shipped = ReadText(shippedIni);
    Check(shipped.find("DuskwoodLights=1") != std::string::npos, "the shipped ini documents DuskwoodLights=1");
    ConfigStore store;
    store.Load(NarrowPath(duskIni));
    Check(store.Get().duskwoodLights, "DuskwoodLights=1 stays on");
    WritePrivateProfileStringW(L"CoAVolFog", L"DuskwoodLights", nullptr, duskIni.c_str());
    store.Load(NarrowPath(duskIni));
    Check(store.Get().duskwoodLights, "an absent DuskwoodLights key stays on");
    WritePrivateProfileStringW(L"CoAVolFog", L"DuskwoodLights", L"0", duskIni.c_str());
    store.Load(NarrowPath(duskIni));
    Check(!store.Get().duskwoodLights, "DuskwoodLights=0 turns the client list off");
    WritePrivateProfileStringW(L"CoAVolFog", L"DuskwoodLights", L"2", duskIni.c_str());
    store.Load(NarrowPath(duskIni));
    Check(store.Get().duskwoodLights, "DuskwoodLights=2 clamps on");
    ClearDuskwoodClientState();
}
