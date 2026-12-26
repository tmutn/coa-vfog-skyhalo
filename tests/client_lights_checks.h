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

    MapLightSet crowd;
    for (int i = 1; i <= 50; ++i)
    {
        MapLight lamp = DuskLamp(0, static_cast<float>(i), 0.0f, 0.0f, false);
        lamp.torch = true;
        crowd.lights.push_back(lamp);
    }
    MapLight distant = DuskLamp(0, 61.0f, 0.0f, 0.0f, false);
    distant.torch = true;
    crowd.lights.push_back(distant);
    const float origin[3] = {};
    uint32_t chosen[kTorchedLinkCap];
    const uint32_t chosenCount = GatherTorchedFileLinks(crowd, 0, origin, chosen, kTorchedLinkCap);
    bool sawFortyNine = false;
    bool sawSixtyOne = false;
    float farthest = 0.0f;
    for (uint32_t i = 0; i < chosenCount; ++i)
    {
        const float x = crowd.lights[chosen[i]].position[0];
        if (x > farthest)
            farthest = x;
        sawFortyNine = sawFortyNine || x == 49.0f;
        sawSixtyOne = sawSixtyOne || x == 61.0f;
    }
    Check(chosenCount == kTorchedLinkCap && farthest == 48.0f && !sawFortyNine && !sawSixtyOne,
          "the nearest 48 marked lamps inside 60 yards are linked, and the 49th and the 61 yard lamp stay out");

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
    SelectSharedPointLights(blueView, true, true, one, blueUpload, blueHold, 8, 2.0f, 1.0f, 1.0f, 1.0f);
    const LocalPointLight* blueSeat = blueView.localLights.pointLightCount > 0 ? &blueView.localLights.pointLights[0]
                                                                               : nullptr;
    const float blueScale = 0.281f * 2.0f;
    Check(blueSeat != nullptr && blueSeat->cutoff == kTorchedFogChord && blueSeat->uploadedColor[0] == blueScale &&
              blueSeat->uploadedColor[1] == 0.774f * 2.0f && blueSeat->uploadedColor[2] == 0.933f * 2.0f &&
              MapLightRuntimeRadius(blue, blueUpload) == 40.0f,
          "intensity 2 doubles the blue lamp and the fog chord stays off the 40 yard grid");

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
    SelectSharedPointLights(equalized, true, true, medianSet, gammaUpload, equalHold, 8, 1.0f, 1.52f, 1.0f, 1.0f);
    const float lifted = 0.611f * 1.52f;
    const LocalPointLight* equalSeat =
        equalized.localLights.pointLightCount > 0 ? &equalized.localLights.pointLights[0] : nullptr;
    Check(equalSeat != nullptr && equalSeat->uploadedColor[0] == lifted && equalSeat->uploadedColor[1] == lifted &&
              equalSeat->uploadedColor[2] == lifted && equalSeat->cutoff == kTorchedFogChord,
          "equalize 1.52 lifts a marked peak of 0.611 before local intensity, and the fog chord stays 20 yards");
    float nodeColor[3] = {};
    float nodeAtten[3] = {};
    TorchedFileShading(median.color, median.attenuation, 1.52f, 1.0f, nodeColor, nodeAtten);
    Check(nodeColor[0] == lifted && nodeColor[1] == lifted && nodeColor[2] == lifted &&
              nodeAtten[1] == kMapLightAttenuation1,
          "the client node colour is the stored colour times 1.52 at intensity 1 and reach 1");
    FrameInputs localFog = DuskView(0);
    MapLightHold localHold;
    SelectSharedPointLights(localFog, true, true, medianSet, gammaUpload, localHold, 8, 1.0f, 1.52f, 1.0f, 2.0f);
    const LocalPointLight* localSeat =
        localFog.localLights.pointLightCount > 0 ? &localFog.localLights.pointLights[0] : nullptr;
    Check(localSeat != nullptr && localSeat->uploadedColor[0] == lifted * 2.0f,
          "local light intensity scales a marked lamp's fog after the equalized colour");

    MapLight plainBright = DuskLamp(0, 0.0f, 0.0f, 0.0f, false);
    plainBright.color[0] = 0.5f;
    plainBright.color[1] = 0.25f;
    plainBright.color[2] = 0.0f;
    MapLightSet plainBrightSet;
    plainBrightSet.lights.push_back(plainBright);
    FrameInputs doubled = DuskView(0);
    MapLightHold doubledHold;
    SelectSharedPointLights(doubled, true, true, plainBrightSet, gammaUpload, doubledHold, 8, 2.0f, 1.52f, 1.0f, 2.0f);
    const LocalPointLight* doubledSeat =
        doubled.localLights.pointLightCount > 0 ? &doubled.localLights.pointLights[0] : nullptr;
    const float plainRadius = MapLightRuntimeRadius(plainBright, gammaUpload);
    Check(doubledSeat != nullptr && doubledSeat->uploadedColor[0] == 0.5f * 2.0f &&
              doubledSeat->uploadedColor[1] == 0.25f * 2.0f && doubledSeat->uploadedColor[2] == 0.0f &&
              doubledSeat->cutoff == plainRadius,
          "an unmarked lamp at intensity 2 doubles and does not take equalize or local light intensity");

    MapLight plain = DuskLamp(0, 0.0f, 0.0f, 0.0f, false);
    plain.radius = 40.0f;
    MapLightSet plainSet;
    plainSet.lights.push_back(plain);
    FrameInputs stretched = DuskView(0);
    FrameInputs unchanged = DuskView(0);
    MapLightHold stretchHold;
    MapLightHold unchangedHold;
    SelectSharedPointLights(stretched, true, true, plainSet, {}, stretchHold, 8, 1.0f, 1.0f, 2.0f, 1.0f);
    SelectSharedPointLights(unchanged, true, false, plainSet, {}, unchangedHold, 8, 1.0f, 1.0f, 2.0f, 1.0f);
    const float stretchedCutoff =
        stretched.localLights.pointLightCount > 0 ? stretched.localLights.pointLights[0].cutoff : 0.0f;
    const float plainBase = MapLightRuntimeRadius(plain, {});
    Check(plainBase == 40.0f && stretchedCutoff == plainBase * 2.0f && unchanged.localLights.mapLightCount == 0 &&
              stretched.localLights.pointLights[0].attenuation[1] == kMapLightAttenuation1 / 2.0f,
          "reach 2 doubles an unmarked file fog radius, and file lights off upload no file seat");

    const Config saved = GlobalConfig().Get();
    Config reached = saved;
    reached.fileLights = true;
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
    fogCfg.fileLights = true;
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
    Check(seatView.localLights.pointLightCount == 1 && DuskSeated(seatView, pair[0].nativeId) &&
              !DuskSeated(seatView, pair[1].nativeId) &&
              seatView.localLights.pointLights[0].cutoff == kTorchedFogChord,
          "a lamp 22 yards ahead keeps a fog seat and a lamp behind the camera does not");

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
    bool rearBlocked = false;
    for (int i = 0; i < 16; ++i)
        rearBlocked = rearBlocked || DuskSeated(rearView, rearNodes[i].nativeId);
    Check(rearOffered && rearView.localLights.pointLightCount == 1 && DuskSeated(rearView, rearNodes[16].nativeId) &&
              !rearBlocked,
          "sixteen owned lamps outside the view leave the fog seat for the lamp in front");

    LocalPointLight held[16];
    uintptr_t heldIds[18];
    for (int i = 0; i < 15; ++i)
    {
        held[i] = OwnedFogNode(static_cast<float>(i), 8.0f, 1.0f, static_cast<uintptr_t>(0x32200 + i));
        heldIds[i] = held[i].nativeId;
    }
    held[15] = OwnedFogNode(0.0f, 22.0f, 1.0f, 0x3220F);
    heldIds[15] = held[15].nativeId;
    LocalPointLight mild = OwnedFogNode(0.0f, 22.0f, 1.1f, 0x33000);
    LocalPointLight strong = OwnedFogNode(0.0f, 22.0f, 1.3f, 0x33001);
    heldIds[16] = mild.nativeId;
    heldIds[17] = strong.nativeId;
    SetClientLightNodes(heldIds, 18);
    LocalPointLight under[17];
    LocalPointLight over[17];
    for (int i = 0; i < 16; ++i)
    {
        under[i] = held[i];
        over[i] = held[i];
    }
    under[16] = mild;
    over[16] = strong;
    FrameInputs fullView;
    MapLightHold ratioHold;
    Check(OfferOwnedNodes(held, 16), "sixteen in-view owned lamps are offered");
    SelectOwnedFrame(fullView, ratioHold);
    const bool filled = fullView.localLights.pointLightCount == kMaxLivePointLights &&
                        DuskSeated(fullView, held[15].nativeId);
    FrameInputs underView;
    Check(filled && OfferOwnedNodes(under, 17), "a milder newcomer is offered against the seated lamps");
    SelectOwnedFrame(underView, ratioHold);
    Check(underView.localLights.pointLightCount == kMaxLivePointLights && DuskSeated(underView, held[15].nativeId) &&
              !DuskSeated(underView, mild.nativeId),
          "an owned lamp already in view keeps its seat when the newcomer stays under 1.25 times its priority");
    FrameInputs overView;
    Check(OfferOwnedNodes(over, 17), "a brighter newcomer is offered against the seated lamps");
    SelectOwnedFrame(overView, ratioHold);
    Check(overView.localLights.pointLightCount == kMaxLivePointLights && DuskSeated(overView, strong.nativeId) &&
              !DuskSeated(overView, held[15].nativeId),
          "an owned lamp yields its seat when the newcomer is above 1.25 times its priority");

    LocalPointLight tracked = OwnedFogNode(0.0f, 22.0f, 1.0f, 0x32300);
    SetClientLightNodes(&tracked.nativeId, 1);
    FrameInputs trackedView;
    MapLightHold trackedHold;
    Check(OfferOwnedNodes(&tracked, 1), "a lamp 22 yards ahead is offered for a second frame");
    SelectOwnedFrame(trackedView, trackedHold);
    const bool trackedSeated = trackedView.localLights.pointLightCount == 1 &&
                               DuskSeated(trackedView, tracked.nativeId);
    tracked.position[2] = -40.0f;
    FrameInputs goneView;
    Check(trackedSeated && OfferOwnedNodes(&tracked, 1), "the same lamp is offered again from behind the camera");
    SelectOwnedFrame(goneView, trackedHold);
    Check(goneView.localLights.pointLightCount == 0 && !DuskSeated(goneView, tracked.nativeId),
          "an owned lamp that leaves the view is absent on the next frame");

    GlobalConfig().Override(savedFog);
    ClearClientFogCandidates();
    ClearDuskwoodClientState();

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

    Check(!Config().fileLights && Config().fileLightIntensity == 1.0f && Config().fileLightEqualize == 1.52f &&
              Config().torchedFileReach == 1.0f,
          "file lights default off at intensity 1, equalize 1.52, and reach 1");
    Config tuned;
    tuned.fileLights = true;
    Check(!SameFogSettings(Config(), tuned) && SettingChanges(Config(), tuned) == "FileLights 0 -> 1",
          "file lights default off, discard fog history, and log the change");
    tuned = Config();
    tuned.fileLightIntensity = 2.0f;
    Check(SettingChanges(Config(), tuned) == "FileLightIntensity 1 -> 2", "file light intensity logs its change");
    tuned = Config();
    tuned.fileLightEqualize = 3.0f;
    Check(SettingChanges(Config(), tuned) == "FileLightEqualize 1.52 -> 3", "file light equalize logs its change");
    tuned = Config();
    tuned.torchedFileReach = 0.5f;
    Check(SettingChanges(Config(), tuned) == "TorchedFileReach 1 -> 0.5", "torched file reach logs its change");
    const std::wstring duskIni = FullPath(outDir + L"\\duskwood-lights.ini");
    Check(CopyFileW(shippedIni.c_str(), duskIni.c_str(), FALSE) != FALSE, "shipped ini copied for file lights");
    const std::string shipped = ReadText(shippedIni);
    Check(shipped.find("FileLights=0") != std::string::npos &&
              shipped.find("FileLightIntensity=1") != std::string::npos &&
              shipped.find("FileLightEqualize=1.52") != std::string::npos &&
              shipped.find("TorchedFileReach=1") != std::string::npos,
          "the shipped ini documents the file light settings");
    ConfigStore store;
    store.Load(NarrowPath(duskIni));
    Check(!store.Get().fileLights && store.Get().fileLightIntensity == 1.0f &&
              store.Get().fileLightEqualize == 1.52f && store.Get().torchedFileReach == 1.0f,
          "FileLights=0 stays off at intensity 1, equalize 1.52, and reach 1");
    WritePrivateProfileStringW(L"CoAVolFog", L"FileLights", nullptr, duskIni.c_str());
    WritePrivateProfileStringW(L"CoAVolFog", L"FileLightIntensity", nullptr, duskIni.c_str());
    WritePrivateProfileStringW(L"CoAVolFog", L"FileLightEqualize", nullptr, duskIni.c_str());
    WritePrivateProfileStringW(L"CoAVolFog", L"TorchedFileReach", nullptr, duskIni.c_str());
    store.Load(NarrowPath(duskIni));
    Check(!store.Get().fileLights && store.Get().fileLightIntensity == 1.0f &&
              store.Get().fileLightEqualize == 1.52f && store.Get().torchedFileReach == 1.0f,
          "absent file light keys stay off at intensity 1, equalize 1.52, and reach 1");
    WritePrivateProfileStringW(L"CoAVolFog", L"MapLights", L"1", duskIni.c_str());
    store.Load(NarrowPath(duskIni));
    Check(store.Get().fileLights, "an absent FileLights key follows MapLights");
    WritePrivateProfileStringW(L"CoAVolFog", L"TorchedFileIntensity", L"2", duskIni.c_str());
    store.Load(NarrowPath(duskIni));
    Check(store.Get().fileLightIntensity == 2.0f, "an absent FileLightIntensity key follows TorchedFileIntensity");
    WritePrivateProfileStringW(L"CoAVolFog", L"FileLights", L"2", duskIni.c_str());
    WritePrivateProfileStringW(L"CoAVolFog", L"FileLightIntensity", L"9", duskIni.c_str());
    WritePrivateProfileStringW(L"CoAVolFog", L"FileLightEqualize", L"9", duskIni.c_str());
    WritePrivateProfileStringW(L"CoAVolFog", L"TorchedFileReach", L"9", duskIni.c_str());
    store.Load(NarrowPath(duskIni));
    Check(store.Get().fileLights && store.Get().fileLightIntensity == 4.0f && store.Get().fileLightEqualize == 8.0f &&
              store.Get().torchedFileReach == 2.0f,
          "FileLights=2 clamps on, intensity 9 clamps to 4, equalize 9 clamps to 8, and reach 9 clamps to 2");
    WritePrivateProfileStringW(L"CoAVolFog", L"TorchedFileReach", L"0", duskIni.c_str());
    store.Load(NarrowPath(duskIni));
    Check(store.Get().torchedFileReach == 0.25f, "TorchedFileReach=0 clamps to 0.25");
    ClearDuskwoodClientState();
}
