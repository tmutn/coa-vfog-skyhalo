#pragma once

#include "client_lights.h"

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

bool ChosenIndex(const uint32_t* chosen, uint32_t count, uint32_t index)
{
    for (uint32_t i = 0; i < count; ++i)
        if (chosen[i] == index)
            return true;
    return false;
}
}

void CheckDuskwoodClientLights(const std::wstring& outDir, const std::wstring& shippedIni)
{
    SetClientLightClaims(nullptr, 0);
    SetClientLightNodes(nullptr, 0);
    NoteLiveFarClip(20.0f);
    const float origin[3] = {};
    MapLight marked = DuskLamp(0, 0.0f, 0.0f, 0.0f, false);
    marked.torch = true;
    MapLight unmarked = DuskLamp(0, 1.0f, 0.0f, 0.0f, false);
    MapLight behind = DuskLamp(0, 0.0f, 0.0f, -10.0f, false);
    MapLight past = DuskLamp(0, 0.0f, 0.0f, -21.0f, false);
    past.torch = true;
    MapLight other = marked;
    other.mapId = 1;
    MapLight indoor = DuskLamp(0, 0.0f, 0.0f, 0.0f, true);
    Check(DuskwoodClientLamp(marked, 0, origin) && DuskwoodClientLamp(unmarked, 0, origin) &&
              DuskwoodClientLamp(behind, 0, origin) && DuskwoodClientLamp(indoor, 0, origin),
          "a marked lamp and an unmarked lamp inside the live far clip are both chosen, including behind the camera");
    Check(!DuskwoodClientLamp(past, 0, origin) && !DuskwoodClientLamp(other, 0, origin) &&
              !DuskwoodClientLamp(marked, 1, origin),
          "a lamp past the live far clip, and a lamp on another map, stay off the client list");

    const Config saved = GlobalConfig().Get();
    Config linked = saved;
    linked.mapLights = true;
    linked.torchedFileLights = true;
    linked.torchedFileReach = 1.0f;
    GlobalConfig().Override(linked);
    NoteLiveFarClip(1167.0f);
    MapLight thirty = DuskLamp(0, 30.0f, 0.0f, 0.0f, false);
    thirty.torch = true;
    MapLight mile = DuskLamp(0, 1000.0f, 0.0f, 0.0f, false);
    MapLight beyond = DuskLamp(0, 1300.0f, 0.0f, 0.0f, false);
    MapLight held = DuskLamp(0, 1180.0f, 0.0f, 0.0f, false);
    Check(DuskwoodClientLamp(thirty, 0, origin) && DuskwoodClientLamp(mile, 0, origin) &&
              !DuskwoodClientLamp(beyond, 0, origin),
          "reach 1 registers a lamp out to the live far clip");
    linked.torchedFileReach = 2.0f;
    GlobalConfig().Override(linked);
    Check(DuskwoodClientLamp(thirty, 0, origin) && DuskwoodClientLamp(mile, 0, origin) &&
              !DuskwoodClientLamp(beyond, 0, origin) && !DuskwoodClientLamp(held, 0, origin) &&
              FileLampStayRadius(1167.0f) > 1180.0f,
          "reach stretches the disk, and a lamp already linked can stay one chunk past the clip");
    linked.torchedFileReach = 1.0f;
    GlobalConfig().Override(linked);

    MapLightSet ball;
    MapLight rear = DuskLamp(0, 0.0f, 0.0f, -8.0f, false);
    rear.torch = true;
    MapLight front = DuskLamp(0, 0.0f, 0.0f, 6.0f, false);
    MapLight distant = DuskLamp(0, 0.0f, 0.0f, 30.0f, false);
    distant.torch = true;
    MapLight otherMap = DuskLamp(1, 0.0f, 0.0f, 0.0f, false);
    otherMap.torch = true;
    ball.lights.push_back(rear);
    ball.lights.push_back(front);
    ball.lights.push_back(distant);
    ball.lights.push_back(otherMap);
    uint32_t chosen[8] = {};
    uint32_t waiting = 99;
    const uint32_t count =
        GatherFileLinksInBall(ball, 0, origin, FileLampBall(1.0f), chosen, 8, &waiting);
    Check(count == 2 && waiting == 0 && chosen[0] == 1 && chosen[1] == 0 && !ChosenIndex(chosen, count, 2) &&
              !ChosenIndex(chosen, count, 3),
          "the nearest marked and unmarked lamps are chosen, and a lamp past the ball stays out");

    Config lightsOff = linked;
    lightsOff.mapLights = false;
    GlobalConfig().Override(lightsOff);
    Check(GatherFileLinksInBall(ball, 0, origin, FileLampBall(1.0f), chosen, 8, &waiting) == 0,
          "MapLights off chooses none");
    lightsOff.mapLights = true;
    lightsOff.torchedFileLights = false;
    GlobalConfig().Override(lightsOff);
    Check(GatherFileLinksInBall(ball, 0, origin, FileLampBall(1.0f), chosen, 8, &waiting) == 0,
          "TorchedFileLights off chooses none");
    GlobalConfig().Override(linked);

    MapLightSet crowd;
    for (int i = 0; i < 129; ++i)
        crowd.lights.push_back(DuskLamp(0, static_cast<float>(128 - i), 0.0f, 0.0f, false));
    constexpr uint32_t kTrim = 128;
    uint32_t kept[kTrim] = {};
    uint32_t extra = 0;
    const uint32_t keptCount = GatherFileLinksInBall(crowd, 0, origin, 200.0f, kept, kTrim, &extra);
    bool nearestFirst = keptCount == kTrim && extra == 1 && kept[0] == 128 && kept[127] == 1;
    for (uint32_t i = 0; i < keptCount; ++i)
        nearestFirst = nearestFirst && kept[i] != 0;
    Check(nearestFirst, "129 lamps inside the radius keep the nearest 128");
    MapLightSet view;
    for (int i = 0; i < 200; ++i)
        view.lights.push_back(DuskLamp(0, static_cast<float>(i), 0.0f, 0.0f, false));
    std::vector<uint32_t> viewKept(kFileLinkCap);
    uint32_t viewWaiting = 99;
    const uint32_t viewCount =
        GatherFileLinksInBall(view, 0, origin, 1167.0f, viewKept.data(), kFileLinkCap, &viewWaiting);
    Check(viewCount == 200 && viewWaiting == 0, "the live far clip keeps every lamp inside it");

    MapLight glow = DuskLamp(0, 0.0f, 0.0f, 0.0f, false);
    glow.torch = true;
    glow.color[0] = glow.color[1] = glow.color[2] = 0.5f;
    const float markedScale = FileLampLinkScale(true, 3.5f, 1.52f);
    const float plainScale = FileLampLinkScale(false, 3.5f, 1.52f);
    float markedColor[3] = {};
    float plainColor[3] = {};
    float linkAtten[3] = {};
    TorchedFileShading(glow.color, glow.attenuation, markedScale, 1.5f, markedColor, linkAtten);
    TorchedFileShading(glow.color, glow.attenuation, plainScale, 1.5f, plainColor, linkAtten);
    Check(markedScale == 3.5f * 1.52f && plainScale == 1.0f && markedColor[0] == 0.5f * markedScale &&
              plainColor[0] == 0.5f && plainColor[1] == 0.5f && plainColor[2] == 0.5f,
          "a marked colour uses intensity times equalize and an unmarked colour is the authored colour");
    GlobalConfig().Override(saved);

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

    Check(!Config().mapLights && Config().torchedFileLights && Config().torchedFileIntensity == 1.0f &&
              Config().fileLightEqualize == 1.52f && Config().torchedFileReach == 1.0f && Config().shadowAim,
          "map lights default off, torched file lights on, intensity 1, equalize 1.52, reach 1, and the "
          "exterior shadow aim on");
    Config tuned;
    tuned.mapLights = true;
    Check(!SameFogSettings(Config(), tuned) && SettingChanges(Config(), tuned) == "MapLights 0 -> 1",
          "map lights default off, discard fog history, and log the change");
    tuned = Config();
    tuned.torchedFileIntensity = 2.0f;
    Check(SettingChanges(Config(), tuned) == "TorchedFileIntensity 1 -> 2", "torched file intensity logs its change");
    tuned = Config();
    tuned.fileLightEqualize = 3.0f;
    Check(SettingChanges(Config(), tuned) == "FileLightEqualize 1.52 -> 3", "file light equalize logs its change");
    tuned = Config();
    tuned.torchedFileReach = 0.5f;
    Check(SettingChanges(Config(), tuned) == "TorchedFileReach 1 -> 0.5", "torched file reach logs its change");
    tuned = Config();
    tuned.torchedFileLights = false;
    Check(SettingChanges(Config(), tuned) == "TorchedFileLights 1 -> 0", "torched file lights log their change");
    tuned = Config();
    tuned.shadowAim = false;
    Check(SettingChanges(Config(), tuned) == "ShadowAim 1 -> 0" && !SameFogSettings(Config(), tuned),
          "exterior shadow aim logs its change and discards fog history");
    const std::wstring duskIni = FullPath(outDir + L"\\duskwood-lights.ini");
    Check(CopyFileW(shippedIni.c_str(), duskIni.c_str(), FALSE) != FALSE, "shipped ini copied for file lights");
    const std::string shipped = ReadText(shippedIni);
    Check(shipped.find("MapLights=0") != std::string::npos &&
              shipped.find("TorchedFileLights=1") != std::string::npos &&
              shipped.find("TorchedFileIntensity=1") != std::string::npos &&
              shipped.find("MapLightIntensity") == std::string::npos &&
              shipped.find("FileLightEqualize=1.52") != std::string::npos &&
              shipped.find("TorchedFileReach=1") != std::string::npos &&
              shipped.find("ShadowAim=1") != std::string::npos &&
              shipped.find("ProximityLights") == std::string::npos &&
              shipped.find("ShellClientDim") == std::string::npos,
          "the shipped ini documents the file light settings and the exterior shadow aim");
    ConfigStore store;
    store.Load(NarrowPath(duskIni));
    Check(!store.Get().mapLights && store.Get().torchedFileLights && store.Get().torchedFileIntensity == 1.0f &&
              store.Get().fileLightEqualize == 1.52f && store.Get().torchedFileReach == 1.0f && store.Get().shadowAim,
          "MapLights=0 stays off, torched file lights stay on, intensity is 1, equalize is 1.52, reach is 1, and "
          "the exterior shadow aim stays on");
    WritePrivateProfileStringW(L"CoAVolFog", L"MapLights", nullptr, duskIni.c_str());
    store.Load(NarrowPath(duskIni));
    Check(!store.Get().mapLights, "an absent MapLights key stays off when FileLights is also absent");
    WritePrivateProfileStringW(L"CoAVolFog", L"FileLights", L"2", duskIni.c_str());
    store.Load(NarrowPath(duskIni));
    Check(store.Get().mapLights, "an absent MapLights key follows FileLights, and 2 clamps on");
    WritePrivateProfileStringW(L"CoAVolFog", L"MapLights", L"0", duskIni.c_str());
    store.Load(NarrowPath(duskIni));
    Check(!store.Get().mapLights, "MapLights=0 stays off while FileLights=2 is still present");
    WritePrivateProfileStringW(L"CoAVolFog", L"TorchedFileIntensity", nullptr, duskIni.c_str());
    WritePrivateProfileStringW(L"CoAVolFog", L"FileLightIntensity", L"2", duskIni.c_str());
    store.Load(NarrowPath(duskIni));
    Check(store.Get().torchedFileIntensity == 2.0f, "an absent TorchedFileIntensity follows FileLightIntensity");
    WritePrivateProfileStringW(L"CoAVolFog", L"TorchedFileIntensity", L"9", duskIni.c_str());
    WritePrivateProfileStringW(L"CoAVolFog", L"FileLightEqualize", L"9", duskIni.c_str());
    WritePrivateProfileStringW(L"CoAVolFog", L"TorchedFileReach", L"9", duskIni.c_str());
    store.Load(NarrowPath(duskIni));
    Check(store.Get().torchedFileIntensity == 4.0f && store.Get().fileLightEqualize == 8.0f &&
              store.Get().torchedFileReach == 2.0f,
          "intensity 9 clamps to 4, equalize 9 clamps to 8, and reach 9 clamps to 2");
    WritePrivateProfileStringW(L"CoAVolFog", L"FileLightEqualize", nullptr, duskIni.c_str());
    store.Load(NarrowPath(duskIni));
    Check(store.Get().fileLightEqualize == 1.52f, "an absent FileLightEqualize key stays 1.52");
    WritePrivateProfileStringW(L"CoAVolFog", L"TorchedFileReach", L"0", duskIni.c_str());
    store.Load(NarrowPath(duskIni));
    Check(store.Get().torchedFileReach == 0.25f, "TorchedFileReach=0 clamps to 0.25");
    WritePrivateProfileStringW(L"CoAVolFog", L"TorchedFileLights", nullptr, duskIni.c_str());
    store.Load(NarrowPath(duskIni));
    Check(store.Get().torchedFileLights, "an absent TorchedFileLights key stays on");
    WritePrivateProfileStringW(L"CoAVolFog", L"ShadowAim", nullptr, duskIni.c_str());
    store.Load(NarrowPath(duskIni));
    Check(store.Get().shadowAim, "an absent ShadowAim key stays on");
    WritePrivateProfileStringW(L"CoAVolFog", L"ShadowAim", L"0", duskIni.c_str());
    store.Load(NarrowPath(duskIni));
    Check(!store.Get().shadowAim, "ShadowAim=0 loads off");
    WritePrivateProfileStringW(L"CoAVolFog", L"ShadowAim", L"2", duskIni.c_str());
    store.Load(NarrowPath(duskIni));
    Check(store.Get().shadowAim, "ShadowAim=2 clamps on");
    SetClientLightNodes(nullptr, 0);
    NoteLiveFarClip(0.0f);
    ResetFileSeatIndex();
}
