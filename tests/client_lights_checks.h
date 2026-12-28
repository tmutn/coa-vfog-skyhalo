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

LocalPointLight OwnedFogNode(float x, float z, float peak, uintptr_t id)
{
    LocalPointLight light = {};
    light.position[0] = x;
    light.position[2] = z;
    light.color[0] = peak;
    light.color[1] = peak;
    light.color[2] = peak;
    light.attenuation[0] = kMapLightAttenuation0;
    light.attenuation[1] = kMapLightAttenuation1;
    light.attenuation[2] = kMapLightAttenuation2;
    light.enabled = 1;
    light.nativeId = id;
    return light;
}

bool OfferOwnedNodes(const LocalPointLight* lights, int count)
{
    ClearClientFogCandidates();
    const float camera[3] = {};
    bool offered = true;
    for (int i = 0; i < count; ++i)
        offered = offered && engine::OfferClientFogNode(lights[i], camera, {});
    return offered;
}

void SelectOwnedFrame(FrameInputs& frame, MapLightHold& hold)
{
    frame = DuskView(0);
    SelectSharedPointLights(frame, true, true, MapLightSet{}, {}, hold, 0);
}
}

void CheckDuskwoodClientLights(const std::wstring& outDir, const std::wstring& shippedIni)
{
    ClearDuskwoodClientState();
    const float darkshire[3] = {-10560.0f, -1200.0f, 50.0f};
    MapLight post = DuskLamp(0, darkshire[0], darkshire[1], darkshire[2], false);
    post.torch = true;
    Check(DuskwoodClientLamp(post, 0, darkshire), "a marked lamp joins the client list");
    MapLight clear = post;
    clear.torch = false;
    const MapLight auberdine = DuskLamp(1, 6422.0f, 515.0f, 20.0f, false);
    MapLight markedFar = auberdine;
    markedFar.torch = true;
    Check(DuskwoodClientLamp(markedFar, 1, auberdine.position) && !DuskwoodClientLamp(clear, 0, darkshire),
          "a marked lamp outside the old rectangles is eligible and a clear lamp inside Duskwood is not");
    MapLight copy = post;
    copy.mapId = 4418;
    Check(!DuskwoodClientLamp(copy, 0, darkshire) && !DuskwoodClientLamp(post, 1, darkshire),
          "the other Azeroth copy and another map stay off the client list");
    MapLight indoor = DuskLamp(0, darkshire[0], darkshire[1], darkshire[2], true);
    indoor.torch = true;
    Check(DuskwoodClientLamp(indoor, 0, darkshire) && DuskwoodClientLamp(post, 0, darkshire),
          "an interior marked lamp joins the client list with the outdoor lamps");
    const float stormCamera[3] = {-8800.0f, 800.0f, 20.0f};
    Check(DuskwoodClientLamp(post, 0, stormCamera),
          "a marked lamp stays eligible while the camera is in Stormwind");

    const Config linkSaved = GlobalConfig().Get();
    Config linkCfg = linkSaved;
    linkCfg.mapLights = true;
    linkCfg.torchedFileLights = false;
    GlobalConfig().Override(linkCfg);
    const float linkCamera[3] = {};

    MapLightSet quietSet;
    MapLight quietLamp = DuskLamp(0, 0.0f, 0.0f, 10.0f, false);
    quietLamp.torch = true;
    quietSet.lights.push_back(quietLamp);
    FrameInputs quietView = DuskView(0);
    MapLightHold quietHold;
    SelectSharedPointLights(quietView, true, true, quietSet, {}, quietHold, 8);
    uint32_t quietChosen[kTorchedLinkCap] = {};
    const uint32_t quietCount = GatherTorchedFileLinks(quietSet, quietHold, linkCamera, quietChosen, kTorchedLinkCap);
    Check(quietView.localLights.mapLightCount == 1 && quietCount == 0,
          "map lights on and torched file lights off still upload fog, and the client list stays empty");

    linkCfg.torchedFileLights = true;
    GlobalConfig().Override(linkCfg);
    MapLightSet markedSet;
    MapLight markedNear = DuskLamp(0, 0.0f, 0.0f, 10.0f, false);
    markedNear.torch = true;
    MapLight unmarkedNear = DuskLamp(0, 0.0f, 0.0f, 12.0f, false);
    MapLight markedSixty = DuskLamp(0, 0.0f, 0.0f, 61.0f, false);
    markedSixty.torch = true;
    MapLight farSeat = DuskLamp(0, 0.0f, 0.0f, 150.0f, false);
    farSeat.torch = true;
    markedSet.lights.push_back(markedNear);
    markedSet.lights.push_back(unmarkedNear);
    markedSet.lights.push_back(markedSixty);
    markedSet.lights.push_back(farSeat);
    FrameInputs markedView = DuskView(0);
    MapLightHold markedHold;
    SelectSharedPointLights(markedView, true, true, markedSet, {}, markedHold, 8);
    uint32_t markedChosen[kTorchedLinkCap] = {};
    const uint32_t markedCount =
        GatherTorchedFileLinks(markedSet, markedHold, linkCamera, markedChosen, kTorchedLinkCap);
    bool sawMarkedNear = false;
    bool sawUnmarked = false;
    bool sawSixty = false;
    bool sawHundredFifty = false;
    for (uint32_t i = 0; i < markedCount; ++i)
    {
        sawMarkedNear = sawMarkedNear || markedChosen[i] == 0;
        sawUnmarked = sawUnmarked || markedChosen[i] == 1;
        sawSixty = sawSixty || markedChosen[i] == 2;
        sawHundredFifty = sawHundredFifty || markedChosen[i] == 3;
    }
    Check(markedView.localLights.mapLightCount == 4 && markedCount == 3 && sawMarkedNear && !sawUnmarked && sawSixty &&
              sawHundredFifty,
          "marked fog seats are linked, including 61 and 150 yards, and an unmarked seat stays off");

    MapLightSet quotaSet;
    for (int i = 0; i < 8; ++i)
    {
        MapLight lamp = DuskLamp(0, static_cast<float>(i) * 0.2f, 0.0f, -5.0f, false);
        lamp.torch = true;
        quotaSet.lights.push_back(lamp);
    }
    for (int i = 0; i < 20; ++i)
    {
        MapLight lamp = DuskLamp(0, static_cast<float>(i) * 0.2f, 0.0f, 50.0f, false);
        lamp.torch = true;
        quotaSet.lights.push_back(lamp);
    }
    for (int i = 0; i < 10; ++i)
    {
        MapLight lamp = DuskLamp(0, static_cast<float>(i) * 0.2f, 0.0f, 150.0f, false);
        lamp.torch = true;
        quotaSet.lights.push_back(lamp);
    }
    FrameInputs quotaView = DuskView(0);
    MapLightHold quotaHold;
    SelectSharedPointLights(quotaView, true, true, quotaSet, {}, quotaHold, 8);
    uint32_t quotaChosen[kTorchedLinkCap] = {};
    const uint32_t quotaCount = GatherTorchedFileLinks(quotaSet, quotaHold, linkCamera, quotaChosen, kTorchedLinkCap);
    bool sawFarSeat = false;
    bool sawDroppedFar = false;
    for (uint32_t i = 0; i < quotaCount; ++i)
    {
        sawFarSeat = sawFarSeat || quotaChosen[i] == 28;
        sawDroppedFar = sawDroppedFar || quotaChosen[i] == 37;
    }
    const bool quotaMatch = quotaCount == quotaHold.radiusCount + quotaHold.count;
    Check(quotaView.localLights.mapLightCount == 32 && quotaHold.radiusCount == 8 && quotaHold.count == 24 &&
              quotaCount == 32 && quotaCount <= kTorchedLinkCap && quotaMatch && sawFarSeat && !sawDroppedFar,
          "every marked fog seat is linked, including a far-quota lamp, and the link list stays within 48");
    GlobalConfig().Override(linkSaved);

    MapLight blue = DuskLamp(0, 0.0f, 0.0f, 0.0f, false);
    blue.torch = true;
    blue.radius = 40.0f;
    blue.color[0] = 0.281f;
    blue.color[1] = 0.774f;
    blue.color[2] = 0.933f;
    MapLightSet one;
    one.lights.push_back(blue);
    FrameInputs blueView = DuskView(0);
    PointLightUpload blueUpload;
    blueUpload.linear = false;
    blueUpload.intensity = 4.0f;
    MapLightHold blueHold;
    SelectSharedPointLights(blueView, true, true, one, blueUpload, blueHold, 8, 1.0f, 1.0f, 2.0f);
    const LocalPointLight* blueSeat = blueView.localLights.pointLightCount > 0 ? &blueView.localLights.pointLights[0]
                                                                               : nullptr;
    const float blueScale = 0.281f * 2.0f;
    Check(blueSeat != nullptr && blueSeat->cutoff == kTorchedFogChord && blueSeat->uploadedColor[0] == blueScale &&
              blueSeat->uploadedColor[1] == 0.774f * 2.0f && blueSeat->uploadedColor[2] == 0.933f * 2.0f &&
              MapLightRuntimeRadius(blue, blueUpload) == 40.0f,
          "map light intensity 2 doubles the blue lamp and the fog chord stays off the 40 yard grid");

    MapLight median = DuskLamp(0, 0.0f, 0.0f, 0.0f, false);
    median.torch = true;
    median.color[0] = 0.611f;
    median.color[1] = 0.611f;
    median.color[2] = 0.611f;
    MapLightSet medianSet;
    medianSet.lights.push_back(median);
    FrameInputs equalized = DuskView(0);
    MapLightHold equalHold;
    PointLightUpload gammaUpload;
    gammaUpload.linear = false;
    gammaUpload.intensity = 4.0f;
    SelectSharedPointLights(equalized, true, true, medianSet, gammaUpload, equalHold, 8, 1.52f, 1.0f);
    const float lifted = 0.611f * 1.52f;
    const LocalPointLight* equalSeat =
        equalized.localLights.pointLightCount > 0 ? &equalized.localLights.pointLights[0] : nullptr;
    Check(equalSeat != nullptr && equalSeat->uploadedColor[0] == lifted && equalSeat->uploadedColor[1] == lifted &&
              equalSeat->uploadedColor[2] == lifted && equalSeat->cutoff == kTorchedFogChord,
          "equalize 1.52 lifts a marked peak of 0.611, and the fog chord stays 20 yards");
    float nodeColor[3] = {};
    float nodeAtten[3] = {};
    TorchedFileShading(median.color, median.attenuation, 1.52f, 1.0f, nodeColor, nodeAtten);
    Check(nodeColor[0] == lifted && nodeColor[1] == lifted && nodeColor[2] == lifted &&
              nodeAtten[1] == kMapLightAttenuation1,
          "the client node colour is the stored colour times 1.52 at intensity 1 and reach 1");
    FrameInputs localFog = DuskView(0);
    MapLightHold localHold;
    SelectSharedPointLights(localFog, true, true, medianSet, gammaUpload, localHold, 8, 1.52f, 1.0f, 2.0f);
    const LocalPointLight* localSeat =
        localFog.localLights.pointLightCount > 0 ? &localFog.localLights.pointLights[0] : nullptr;
    Check(localSeat != nullptr && localSeat->uploadedColor[0] == lifted * 2.0f,
          "map light intensity scales a marked lamp's fog after equalize");

    MapLight plainBright = DuskLamp(0, 0.0f, 0.0f, 0.0f, false);
    plainBright.color[0] = 0.5f;
    plainBright.color[1] = 0.25f;
    plainBright.color[2] = 0.0f;
    MapLightSet plainBrightSet;
    plainBrightSet.lights.push_back(plainBright);
    FrameInputs doubled = DuskView(0);
    MapLightHold doubledHold;
    SelectSharedPointLights(doubled, true, true, plainBrightSet, gammaUpload, doubledHold, 8, 1.52f, 1.0f, 2.0f);
    const LocalPointLight* doubledSeat =
        doubled.localLights.pointLightCount > 0 ? &doubled.localLights.pointLights[0] : nullptr;
    Check(doubledSeat != nullptr && doubledSeat->uploadedColor[0] == 0.5f * 2.0f &&
              doubledSeat->uploadedColor[1] == 0.25f * 2.0f && doubledSeat->uploadedColor[2] == 0.0f &&
              doubledSeat->cutoff == kTorchedFogChord,
          "map light intensity 2 doubles an unmarked lamp and equalize stays off it");

    MapLight plain = DuskLamp(0, 0.0f, 0.0f, 0.0f, false);
    plain.radius = 40.0f;
    MapLightSet plainSet;
    plainSet.lights.push_back(plain);
    FrameInputs stretched = DuskView(0);
    FrameInputs unchanged = DuskView(0);
    MapLightHold stretchHold;
    MapLightHold unchangedHold;
    SelectSharedPointLights(stretched, true, true, plainSet, {}, stretchHold, 8, 1.0f, 2.0f);
    SelectSharedPointLights(unchanged, true, false, plainSet, {}, unchangedHold, 8, 1.0f, 2.0f);
    const float stretchedCutoff =
        stretched.localLights.pointLightCount > 0 ? stretched.localLights.pointLights[0].cutoff : 0.0f;
    const float plainBase = MapLightRuntimeRadius(plain, {});
    Check(plainBase == 40.0f && stretched.localLights.pointLightCount == 1 &&
              stretchedCutoff == kTorchedFogChord * 2.0f && unchanged.localLights.mapLightCount == 0 &&
              stretched.localLights.pointLights[0].attenuation[1] == kMapLightAttenuation1 / 2.0f,
          "reach 2 makes an unmarked fog ball 40 yards, the grid radius stays 40, and map lights off upload nothing");

    const Config saved = GlobalConfig().Get();
    Config reached = saved;
    reached.mapLights = true;
    reached.torchedFileReach = 2.0f;
    GlobalConfig().Override(reached);
    LocalPointLight owned = {};
    owned.position[0] = 10.0f;
    owned.color[0] = owned.color[1] = owned.color[2] = 1.0f;
    owned.attenuation[0] = kMapLightAttenuation0;
    owned.attenuation[1] = kMapLightAttenuation1;
    owned.attenuation[2] = kMapLightAttenuation2;
    owned.enabled = 1;
    owned.nativeId = 0x30000;
    SetClientLightNodes(&owned.nativeId, 1);
    LocalLightInputs captured;
    const float captureCam[3] = {};
    Check(engine::SelectLocalPointLight(captured, owned, captureCam, {}) && captured.pointLightCount == 1 &&
              captured.pointLights[0].cutoff == kTorchedFogChord * 2.0f,
          "reach 2 doubles the fog chord of a captured node we own");
    owned.position[0] = 41.0f;
    LocalLightInputs outside;
    Check(engine::SelectLocalPointLight(outside, owned, captureCam, {}) && outside.pointLightCount == 1 &&
              outside.pointLights[0].cutoff == kTorchedFogChord * 2.0f,
          "a captured node 41 yards out keeps the doubled fog chord");
    GlobalConfig().Override(saved);
    ClearDuskwoodClientState();

    const Config savedFog = GlobalConfig().Get();
    Config fogCfg = savedFog;
    fogCfg.mapLights = true;
    fogCfg.torchedFileReach = 1.0f;
    GlobalConfig().Override(fogCfg);
    ClearClientFogCandidates();

    LocalPointLight pair[2] = {OwnedFogNode(0.0f, 22.0f, 1.0f, 0x32000), OwnedFogNode(0.0f, -40.0f, 1.0f, 0x32001)};
    const uintptr_t pairIds[] = {pair[0].nativeId, pair[1].nativeId};
    SetClientLightNodes(pairIds, 2);
    FrameInputs seatView;
    MapLightHold seatHold;
    Check(OfferOwnedNodes(pair, 2), "an owned lamp in front and one behind the camera are both offered");
    SelectOwnedFrame(seatView, seatHold);
    Check(seatView.localLights.pointLightCount == 0 && seatView.localLights.mapLightCount == 0,
          "an offered client node does not take a fog seat");

    LocalPointLight rearNodes[17];
    uintptr_t rearIds[17];
    for (int i = 0; i < 16; ++i)
    {
        rearNodes[i] = OwnedFogNode(static_cast<float>(i), -40.0f, 1.0f, static_cast<uintptr_t>(0x32400 + i));
        rearIds[i] = rearNodes[i].nativeId;
    }
    rearNodes[16] = OwnedFogNode(0.0f, 22.0f, 1.0f, 0x32420);
    rearIds[16] = rearNodes[16].nativeId;
    SetClientLightNodes(rearIds, 17);
    FrameInputs rearView;
    MapLightHold rearHold;
    const bool rearOffered = OfferOwnedNodes(rearNodes, 17);
    SelectOwnedFrame(rearView, rearHold);
    Check(rearOffered && rearView.localLights.pointLightCount == 0 && rearView.localLights.mapLightCount == 0,
          "seventeen offered client nodes still leave the fog seats empty");

    GlobalConfig().Override(savedFog);
    ClearClientFogCandidates();
    ClearDuskwoodClientState();

    MapLightSet set;
    set.lights.push_back(DuskLamp(0, 0.0f, 0.0f, 4.0f, false));
    set.lights.push_back(DuskLamp(0, 0.0f, 0.0f, 10.0f, false));
    const uint8_t linked[] = {1, 0};
    SetClientLightClaims(linked, 2);
    FrameInputs claimed = DuskView(0);
    MapLightHold claimedHold;
    SelectSharedPointLights(claimed, true, true, set, {}, claimedHold, 0);
    Check(DuskSeated(claimed, 0) && DuskSeated(claimed, 1) && claimed.localLights.mapLightCount == 2,
          "a linked file lamp keeps a fog seat with the other lamp");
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
    Check(DuskSeated(radius, 0) && DuskSeated(radius, 1) && radius.localLights.mapLightCount == 2 &&
              radiusHold.count == 0,
          "a linked lamp keeps a radius seat with the other lamp");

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

    Check(!Config().mapLights && Config().torchedFileLights && Config().torchedFileIntensity == 1.0f &&
              Config().mapLightIntensity == 1.0f && Config().fileLightEqualize == 1.52f &&
              Config().torchedFileReach == 1.0f && !Config().shellClientDim,
          "map lights default off, torched file lights on, both intensities 1, equalize 1.52, reach 1, and the "
          "around-you dim off");
    Config tuned;
    tuned.mapLights = true;
    Check(!SameFogSettings(Config(), tuned) && SettingChanges(Config(), tuned) == "MapLights 0 -> 1",
          "map lights default off, discard fog history, and log the change");
    tuned = Config();
    tuned.torchedFileIntensity = 2.0f;
    Check(SettingChanges(Config(), tuned) == "TorchedFileIntensity 1 -> 2",
          "torched file intensity logs its change");
    tuned = Config();
    tuned.mapLightIntensity = 2.0f;
    Check(SettingChanges(Config(), tuned) == "MapLightIntensity 1 -> 2", "map light intensity logs its change");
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
    tuned.shellClientDim = true;
    Check(SettingChanges(Config(), tuned) == "ShellClientDim 0 -> 1", "the around-you dim logs its change");
    const std::wstring duskIni = FullPath(outDir + L"\\duskwood-lights.ini");
    Check(CopyFileW(shippedIni.c_str(), duskIni.c_str(), FALSE) != FALSE, "shipped ini copied for file lights");
    const std::string shipped = ReadText(shippedIni);
    Check(shipped.find("MapLights=0") != std::string::npos &&
              shipped.find("TorchedFileLights=1") != std::string::npos &&
              shipped.find("TorchedFileIntensity=1") != std::string::npos &&
              shipped.find("MapLightIntensity=1") != std::string::npos &&
              shipped.find("FileLightEqualize=1.52") != std::string::npos &&
              shipped.find("TorchedFileReach=1") != std::string::npos &&
              shipped.find("ShellClientDim=0") != std::string::npos,
          "the shipped ini documents the file light settings");
    ConfigStore store;
    store.Load(NarrowPath(duskIni));
    Check(!store.Get().mapLights && store.Get().torchedFileLights && store.Get().torchedFileIntensity == 1.0f &&
              store.Get().mapLightIntensity == 1.0f && store.Get().fileLightEqualize == 1.52f &&
              store.Get().torchedFileReach == 1.0f,
          "MapLights=0 stays off, torched file lights stay on, both intensities are 1, equalize is 1.52, reach is 1");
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
    WritePrivateProfileStringW(L"CoAVolFog", L"MapLightIntensity", nullptr, duskIni.c_str());
    WritePrivateProfileStringW(L"CoAVolFog", L"FileLightIntensity", L"2", duskIni.c_str());
    store.Load(NarrowPath(duskIni));
    Check(store.Get().torchedFileIntensity == 2.0f && store.Get().mapLightIntensity == 2.0f,
          "absent intensity keys follow FileLightIntensity");
    WritePrivateProfileStringW(L"CoAVolFog", L"TorchedFileIntensity", L"9", duskIni.c_str());
    WritePrivateProfileStringW(L"CoAVolFog", L"MapLightIntensity", L"9", duskIni.c_str());
    WritePrivateProfileStringW(L"CoAVolFog", L"FileLightEqualize", L"9", duskIni.c_str());
    WritePrivateProfileStringW(L"CoAVolFog", L"TorchedFileReach", L"9", duskIni.c_str());
    store.Load(NarrowPath(duskIni));
    Check(store.Get().torchedFileIntensity == 4.0f && store.Get().mapLightIntensity == 4.0f &&
              store.Get().fileLightEqualize == 8.0f && store.Get().torchedFileReach == 2.0f,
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
    WritePrivateProfileStringW(L"CoAVolFog", L"ShellClientDim", nullptr, duskIni.c_str());
    store.Load(NarrowPath(duskIni));
    Check(!store.Get().shellClientDim, "an absent ShellClientDim key stays off");
    WritePrivateProfileStringW(L"CoAVolFog", L"ShellClientDim", L"2", duskIni.c_str());
    store.Load(NarrowPath(duskIni));
    Check(store.Get().shellClientDim, "ShellClientDim=2 clamps on");

    MapLightHold none;
    MapLightHold seats;
    seats.radiusCount = 1;
    seats.radiusIndex[0] = 2;
    seats.count = 1;
    seats.index[0] = 5;
    Check(!FileFogShellSeat(none, 0) && FileFogShellSeat(seats, 2) && !FileFogShellSeat(seats, 5),
          "only a filled around-you seat is dimmed, and an empty set leaves lamp 0 alone");
    MapLight lamp = DuskLamp(0, 0.0f, 0.0f, 0.0f, false);
    float dimmed[3] = {};
    float full[3] = {};
    float atten[3] = {};
    const float marked = 1.52f;
    TorchedFileShading(lamp.color, lamp.attenuation, ShellClientIntensity(marked, true, true), 1.0f, dimmed, atten);
    TorchedFileShading(lamp.color, lamp.attenuation, ShellClientIntensity(marked, false, true), 1.0f, full, atten);
    Check(dimmed[0] == marked * kShellClientDim && dimmed[1] == marked * kShellClientDim &&
              dimmed[2] == marked * kShellClientDim && full[0] == marked && full[1] == marked && full[2] == marked &&
              atten[1] == kMapLightAttenuation1,
          "an around-you seat hands the client a quarter of the marked colour and a view seat keeps it all");
    TorchedFileShading(lamp.color, lamp.attenuation, ShellClientIntensity(marked, true, false), 1.0f, full, atten);
    Check(full[0] == marked && ShellClientIntensity(-1.0f, true, true) == 0.0f,
          "the dim off leaves the around-you colour, and a negative scale hands the client black");

    const Config dimSaved = GlobalConfig().Get();
    Config dimOn = dimSaved;
    dimOn.mapLights = true;
    dimOn.shellClientDim = true;
    GlobalConfig().Override(dimOn);
    MapLight markedLamp = DuskLamp(0, 0.0f, 0.0f, 4.0f, false);
    markedLamp.torch = true;
    MapLightSet dimFogSet;
    dimFogSet.lights.push_back(markedLamp);
    ResetFileSeatIndex();
    FrameInputs dimFog = DuskView(0);
    MapLightHold dimFogHold;
    SelectSharedPointLights(dimFog, true, true, dimFogSet, {}, dimFogHold, 8, 1.52f, 1.0f, 1.0f);
    dimOn.shellClientDim = false;
    GlobalConfig().Override(dimOn);
    ResetFileSeatIndex();
    FrameInputs fullFog = DuskView(0);
    MapLightHold fullFogHold;
    SelectSharedPointLights(fullFog, true, true, dimFogSet, {}, fullFogHold, 8, 1.52f, 1.0f, 1.0f);
    GlobalConfig().Override(dimSaved);
    const float dimColour =
        dimFog.localLights.pointLightCount > 0 ? dimFog.localLights.pointLights[0].uploadedColor[0] : 0.0f;
    const float fullColour =
        fullFog.localLights.pointLightCount > 0 ? fullFog.localLights.pointLights[0].uploadedColor[0] : 0.0f;
    Check(dimColour > 0.0f && dimColour == fullColour,
          "dimming an around-you lamp leaves that lamp's fog colour unchanged");
    ClearDuskwoodClientState();
    ResetFileSeatIndex();
}
