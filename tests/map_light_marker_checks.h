#pragma once

#include "config.h"
#include "fog_model.h"
#include "map_lights.h"

#include <string>

void CheckMapLightMarkers(const std::wstring& outDir, const std::wstring& shippedIni)
{
    float proj[16] = {};
    proj[0] = 1.0f;
    proj[5] = 1.0f;
    float pixelX = -1.0f;
    float pixelY = -1.0f;
    const float ahead[3] = {0.0f, 0.0f, 1.0f};
    Check(ProjectViewToPixel(ahead, proj, 0.0f, 0.0f, 200.0f, 100.0f, pixelX, pixelY) && pixelX == 100.0f &&
              pixelY == 50.0f,
          "a light straight ahead projects to the centre, the same way the sun marker does");
    const float right[3] = {1.0f, 0.0f, 1.0f};
    Check(ProjectViewToPixel(right, proj, 0.0f, 0.0f, 200.0f, 100.0f, pixelX, pixelY) && pixelX == 200.0f &&
              pixelY == 50.0f,
          "a light to the right projects to the right edge");
    const float behind[3] = {0.0f, 0.0f, -1.0f};
    Check(!ProjectViewToPixel(behind, proj, 0.0f, 0.0f, 200.0f, 100.0f, pixelX, pixelY),
          "a light behind the camera draws no circle");
    const float onPlane[3] = {0.0f, 0.0f, kViewInFrontZ};
    Check(!ProjectViewToPixel(onPlane, proj, 0.0f, 0.0f, 200.0f, 100.0f, pixelX, pixelY),
          "a light on the in-front threshold draws no circle");
    Check(!ProjectViewToPixel(nullptr, proj, 0.0f, 0.0f, 200.0f, 100.0f, pixelX, pixelY),
          "a missing view draws no circle");
    Check(kMapLightMarkerRadius == 6.0f, "a mapped light marker is the same 6px circle as the sun marker");
    Check(MarkerPixelOnScreen(100.0f, 50.0f, 0.0f, 0.0f, 200.0f, 100.0f, kMapLightMarkerRadius),
          "a circle in the view is drawn");
    Check(MarkerPixelOnScreen(-6.0f, 50.0f, 0.0f, 0.0f, 200.0f, 100.0f, kMapLightMarkerRadius),
          "a circle that overlaps the edge is drawn");
    Check(!MarkerPixelOnScreen(-7.0f, 50.0f, 0.0f, 0.0f, 200.0f, 100.0f, kMapLightMarkerRadius),
          "a circle fully past the edge is skipped");

    const Config saved = GlobalConfig().Get();
    Config lightsOff = saved;
    lightsOff.mapLights = false;
    lightsOff.torchedFileLights = false;
    GlobalConfig().Override(lightsOff);
    MapLightSet marks;
    MapLight farther;
    farther.mapId = 0;
    farther.position[0] = 30.0f;
    MapLight closer;
    closer.mapId = 0;
    closer.position[0] = 10.0f;
    MapLight otherMap;
    otherMap.mapId = 2;
    otherMap.position[0] = 5.0f;
    marks.lights.push_back(farther);
    marks.lights.push_back(closer);
    marks.lights.push_back(otherMap);
    const float camera[3] = {};
    uint32_t chosen[8] = {};
    uint32_t waiting = 99;
    const uint32_t kept =
        CollectNearestMappedLights(marks, 0, camera, 40.0f, chosen, 8);
    Check(kept == 2 && chosen[0] == 1 && chosen[1] == 0, "mapped markers keep the nearest file lamps");
    Check(CollectNearestMappedLights(marks, 0, camera, 40.0f, chosen, 1) == 1 && chosen[0] == 1,
          "the marker list keeps the nearest lamp when it is full");
    Check(GatherFileLinksInBall(marks, 0, camera, 40.0f, chosen, 8, &waiting) == 0,
          "registration still links nothing while map lights are off");
    GlobalConfig().Override(saved);
    ResetFileSeatIndex();

    Check(!Config().mapLightMarkers, "map light markers default off");
    const std::wstring ini = outDir + L"\\map-light-markers.ini";
    WritePrivateProfileStringW(L"CoAVolFog", L"MapLightMarkers", L"1", ini.c_str());
    ConfigStore store;
    store.Load(NarrowPath(ini));
    Check(store.Get().mapLightMarkers, "MapLightMarkers=1 loads on");
    WritePrivateProfileStringW(L"CoAVolFog", L"MapLightMarkers", L"2", ini.c_str());
    store.Load(NarrowPath(ini));
    Check(store.Get().mapLightMarkers, "MapLightMarkers=2 clamps on");
    WritePrivateProfileStringW(L"CoAVolFog", L"MapLightMarkers", nullptr, ini.c_str());
    store.Load(NarrowPath(ini));
    Check(!store.Get().mapLightMarkers, "an absent MapLightMarkers key stays off");
    const std::string shipped = ReadText(shippedIni);
    Check(shipped.find("MapLightMarkers=0") != std::string::npos, "the shipped ini documents MapLightMarkers=0");
    Check(shipped.find("NightMode=") == std::string::npos, "the shipped ini has no NightMode key");
    Check(shipped.find("ForceNightMode=") == std::string::npos, "the shipped ini has no ForceNightMode key");
    Check(shipped.find("FgiSkyPair") == std::string::npos, "the shipped ini has no FGI Sky pair key");
    Check(shipped.find("InteractiveGroundFog=") == std::string::npos,
          "the shipped ini has no interactive ground fog key");
    Check(shipped.find("GroundMist") == std::string::npos, "the shipped ini has no ground mist key");
}
