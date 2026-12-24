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
    Check(DuskwoodClientLamp(post, 0, darkshire), "a Duskwood outdoor lamp joins the client list");
    const MapLight storm = DuskLamp(0, -8800.0f, 800.0f, 50.0f, false);
    const MapLight goldshire = DuskLamp(0, -9460.0f, 60.0f, 50.0f, false);
    const MapLight harbor = DuskLamp(0, -8050.0f, 1418.0f, 5.0f, false);
    const MapLight northHarbor = DuskLamp(0, -8500.0f, 1600.0f, 5.0f, false);
    const MapLight sentinel = DuskLamp(0, -10630.0f, 1040.0f, 50.0f, false);
    const MapLight lakeshire = DuskLamp(0, -9194.0f, -2313.0f, 50.0f, false);
    Check(DuskwoodClientLamp(storm, 0, darkshire) && DuskwoodClientLamp(goldshire, 0, darkshire) &&
              DuskwoodClientLamp(harbor, 0, darkshire) && DuskwoodClientLamp(northHarbor, 0, darkshire),
          "Stormwind, its harbor, and Goldshire join the client list");
    Check(!DuskwoodClientLamp(sentinel, 0, darkshire) && !DuskwoodClientLamp(lakeshire, 0, darkshire),
          "Sentinel Hill and Lakeshire stay off the client list");
    MapLight copy = post;
    copy.mapId = 4418;
    Check(!DuskwoodClientLamp(copy, 0, darkshire) && !DuskwoodClientLamp(post, 1, darkshire),
          "the other Azeroth copy and another map stay off the client list");
    const MapLight edge = DuskLamp(0, kDuskwoodMinX, kDuskwoodMaxY, 0.0f, false);
    const MapLight past = DuskLamp(0, -11000.0f, kDuskwoodMinY - 1.0f, 0.0f, false);
    Check(DuskwoodClientLamp(edge, 0, edge.position) && !DuskwoodClientLamp(past, 0, past.position),
          "the Duskwood box includes its far edges and excludes the next yard");
    const MapLight elwynnEdge = DuskLamp(0, kElwynnMinX, kElwynnMaxY, 0.0f, false);
    const MapLight pastElwynn = DuskLamp(0, kElwynnMinX - 1.0f, kElwynnMaxY, 0.0f, false);
    Check(DuskwoodClientLamp(elwynnEdge, 0, elwynnEdge.position) &&
              !DuskwoodClientLamp(pastElwynn, 0, pastElwynn.position),
          "the Elwynn box includes its far edge and excludes the next yard");
    const MapLight stormEdge = DuskLamp(0, kStormwindMinX, kStormwindMaxY, 0.0f, false);
    const MapLight pastStorm = DuskLamp(0, kStormwindMinX, kStormwindMaxY + 1.0f, 0.0f, false);
    Check(DuskwoodClientLamp(stormEdge, 0, stormEdge.position) && !DuskwoodClientLamp(pastStorm, 0, pastStorm.position),
          "the Stormwind box includes its far edge and excludes the next yard");

    const MapLight indoor = DuskLamp(0, darkshire[0], darkshire[1], darkshire[2], true);
    Check(DuskwoodClientLamp(indoor, 0, darkshire) && DuskwoodClientLamp(post, 0, darkshire),
          "an interior Duskwood lamp joins the client list with the outdoor lamps");
    const float stormCamera[3] = {-8800.0f, 800.0f, 20.0f};
    Check(DuskwoodClientLamp(post, 0, stormCamera),
          "a Duskwood lamp stays on the client list while the camera is in Stormwind");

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
    const int kept = CollectLightGridSamples(gathered, 4, gridCamera, 0, &file, 1, live, 2, true, 80.0f, {});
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
    const int all = CollectLightGridSamples(gathered, 4, gridCamera, 0, &file, 1, live, 2, true, 80.0f, {});
    Check(kept == 2 && sawFile && !sawOurs && sawTorch && all == 3,
          "the grid keeps the file lamp and a real torch, and drops the linked client node");

    const MapLight authored = DuskLamp(0, 0.0f, 0.0f, 0.0f, false);
    float shadedColor[3] = {};
    float shadedAttenuation[3] = {};
    TorchedFileShading(authored.color, authored.attenuation, 1.0f, 1.0f, shadedColor, shadedAttenuation);
    Check(shadedColor[0] == 1.0f && shadedColor[1] == 1.0f && shadedColor[2] == 1.0f &&
              shadedAttenuation[0] == kMapLightAttenuation0 && shadedAttenuation[1] == kMapLightAttenuation1 &&
              shadedAttenuation[2] == kMapLightAttenuation2,
          "intensity 1 and reach 1 keep the file colour and falloff");
    TorchedFileShading(authored.color, authored.attenuation, 2.0f, 1.0f, shadedColor, shadedAttenuation);
    Check(shadedColor[0] == 2.0f && shadedAttenuation[1] == kMapLightAttenuation1 &&
              shadedAttenuation[2] == kMapLightAttenuation2,
          "torched file intensity scales the colour and leaves the falloff");
    TorchedFileShading(authored.color, authored.attenuation, 1.0f, 2.0f, shadedColor, shadedAttenuation);
    Check(shadedColor[0] == 1.0f && shadedAttenuation[0] == kMapLightAttenuation0 &&
              shadedAttenuation[1] == kMapLightAttenuation1 / 2.0f &&
              shadedAttenuation[2] == kMapLightAttenuation2 / 4.0f,
          "torched file reach 2 stretches the falloff to twice the distance");
    TorchedFileShading(authored.color, authored.attenuation, 0.0f, 0.25f, shadedColor, shadedAttenuation);
    Check(shadedColor[0] == 0.0f && shadedAttenuation[1] == kMapLightAttenuation1 / 0.25f &&
              shadedAttenuation[2] == kMapLightAttenuation2 / (0.25f * 0.25f),
          "intensity 0 blacks the colour and reach 0.25 shortens the falloff");

    Check(Config().torchedFileLights && Config().torchedFileIntensity == 1.0f && Config().torchedFileReach == 1.0f,
          "torched file lights default on at intensity 1 and reach 1");
    Config tuned;
    tuned.torchedFileLights = false;
    Check(!SameFogSettings(Config(), tuned) && SettingChanges(Config(), tuned) == "TorchedFileLights 1 -> 0",
          "torched file lights default on, discard fog history, and log the change");
    tuned = Config();
    tuned.torchedFileIntensity = 2.0f;
    Check(SettingChanges(Config(), tuned) == "TorchedFileIntensity 1 -> 2",
          "torched file intensity logs its change");
    tuned = Config();
    tuned.torchedFileReach = 0.5f;
    Check(SettingChanges(Config(), tuned) == "TorchedFileReach 1 -> 0.5", "torched file reach logs its change");
    const std::wstring duskIni = FullPath(outDir + L"\\duskwood-lights.ini");
    Check(CopyFileW(shippedIni.c_str(), duskIni.c_str(), FALSE) != FALSE, "shipped ini copied for torched file lights");
    const std::string shipped = ReadText(shippedIni);
    Check(shipped.find("TorchedFileLights=1") != std::string::npos &&
              shipped.find("TorchedFileIntensity=1") != std::string::npos &&
              shipped.find("TorchedFileReach=1") != std::string::npos,
          "the shipped ini documents the torched file light settings");
    ConfigStore store;
    store.Load(NarrowPath(duskIni));
    Check(store.Get().torchedFileLights && store.Get().torchedFileIntensity == 1.0f &&
              store.Get().torchedFileReach == 1.0f,
          "TorchedFileLights=1 stays on at intensity 1 and reach 1");
    WritePrivateProfileStringW(L"CoAVolFog", L"TorchedFileLights", nullptr, duskIni.c_str());
    WritePrivateProfileStringW(L"CoAVolFog", L"TorchedFileIntensity", nullptr, duskIni.c_str());
    WritePrivateProfileStringW(L"CoAVolFog", L"TorchedFileReach", nullptr, duskIni.c_str());
    store.Load(NarrowPath(duskIni));
    Check(store.Get().torchedFileLights && store.Get().torchedFileIntensity == 1.0f &&
              store.Get().torchedFileReach == 1.0f,
          "absent torched file light keys stay on at intensity 1 and reach 1");
    WritePrivateProfileStringW(L"CoAVolFog", L"TorchedFileLights", L"0", duskIni.c_str());
    store.Load(NarrowPath(duskIni));
    Check(!store.Get().torchedFileLights, "TorchedFileLights=0 turns the client list off");
    WritePrivateProfileStringW(L"CoAVolFog", L"TorchedFileLights", L"2", duskIni.c_str());
    WritePrivateProfileStringW(L"CoAVolFog", L"TorchedFileIntensity", L"9", duskIni.c_str());
    WritePrivateProfileStringW(L"CoAVolFog", L"TorchedFileReach", L"9", duskIni.c_str());
    store.Load(NarrowPath(duskIni));
    Check(store.Get().torchedFileLights && store.Get().torchedFileIntensity == 4.0f &&
              store.Get().torchedFileReach == 2.0f,
          "TorchedFileLights=2 clamps on, intensity 9 clamps to 4, and reach 9 clamps to 2");
    WritePrivateProfileStringW(L"CoAVolFog", L"TorchedFileReach", L"0", duskIni.c_str());
    store.Load(NarrowPath(duskIni));
    Check(store.Get().torchedFileReach == 0.25f, "TorchedFileReach=0 clamps to 0.25");
    ClearDuskwoodClientState();
}
