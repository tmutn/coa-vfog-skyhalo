#pragma once

#include "config.h"
#include "ground_mist.h"

#include <cmath>
#include <string>
#include <vector>

namespace
{
GroundMistDrive MistDriveAt(float x, float y, float dt)
{
    GroundMistDrive drive;
    drive.enabled = true;
    drive.inZone = true;
    drive.playerValid = true;
    drive.strength = 1.0f;
    drive.radius = 5.0f;
    drive.decay = 0.6f;
    drive.stir = 1.0f;
    drive.dt = dt;
    drive.playerX = x;
    drive.playerY = y;
    return drive;
}

void StepPlayer(GroundMistField& field, float x, float y, int steps)
{
    for (int i = 0; i < steps; ++i)
        field.Advance(MistDriveAt(x, y, 0.05f));
}
}

void CheckGroundMist(const std::wstring& outDir, const std::wstring& shippedIni)
{
    Check(GroundMistZone(0, -9477.0f, 53.0f), "Goldshire is inside the Elwynn ground-mist zone");
    Check(!GroundMistZone(0, -9276.0f, -2206.0f), "Lakeshire is outside every ground-mist zone");
    Check(GroundMistZone(0, 2247.0f, 289.0f), "Brill is inside the Tirisfal ground-mist zone");
    Check(GroundMistZone(1, 6400.0f, 400.0f), "a Darkshore sample is inside the ground-mist zone");
    Check(GroundMistZone(0, -10616.0f, -516.0f), "Duskwood's centre is a ground-mist zone");
    Check(GroundMistZone(0, -3525.0f, -2457.0f), "Wetlands' centre is a ground-mist zone");
    Check(GroundMistZone(0, 266.0f, 1350.0f), "Silverpine's centre is a ground-mist zone");
    Check(GroundMistZone(0, -10566.0f, 1266.0f), "Westfall's centre is a ground-mist zone");
    Check(GroundMistZone(0, -10385.0f, -3369.0f), "the Swamp of Sorrows' centre is a ground-mist zone");
    Check(GroundMistZone(0, -1333.0f, -2666.0f), "Arathi's centre is a ground-mist zone");
    Check(GroundMistZone(0, -666.0f, -533.0f), "Hillsbrad's centre is a ground-mist zone");
    Check(GroundMistZone(0, -13295.0f, -970.0f), "Stranglethorn's centre is a ground-mist zone");
    Check(GroundMistZone(0, 1933.0f, -1733.0f), "the Western Plaguelands' centre is a ground-mist zone");
    Check(GroundMistZone(0, 2360.0f, -4302.0f), "the Eastern Plaguelands' centre is a ground-mist zone");
    Check(GroundMistZone(1, -3783.0f, -3599.0f), "Dustwallow's centre is a ground-mist zone");
    Check(GroundMistZone(1, -1984.0f, -521.0f), "Mulgore's centre is a ground-mist zone");
    Check(GroundMistZone(1, 0.0f, 0.0f), "a Barrens sample is a ground-mist zone");
    Check(GroundMistZone(1, -7199.0f, -1316.0f), "Un'Goro's centre is a ground-mist zone");
    Check(GroundMistZone(1, 2750.0f, -1183.0f), "Ashenvale's centre is a ground-mist zone");
    Check(!GroundMistZone(0, -8574.0f, 854.0f), "Stormwind is excluded from the Elwynn ground-mist zone");
    Check(!GroundMistZone(0, 1557.0f, 393.0f), "Undercity is excluded from the Tirisfal ground-mist zone");
    Check(!GroundMistZone(1, 1500.0f, -4200.0f), "Orgrimmar's overlap is excluded from the Barrens ground-mist zone");
    Check(!GroundMistZone(1, -9477.0f, 53.0f), "an Elwynn point on Kalimdor is outside the ground-mist zones");

    Check(GroundMistInteriorWeight(true, true, 1.0f) == 1.0f, "a full interior weights the ground mist off");
    Check(GroundMistInteriorWeight(true, true, 0.25f) == 0.25f, "a partial interior keeps its blend");
    Check(GroundMistInteriorWeight(false, true, 1.0f) == 0.0f, "interior-unaware fog leaves the ground mist outdoors");
    Check(GroundMistInteriorWeight(true, false, 1.0f) == 0.0f, "an outdoor camera leaves the ground mist at full");

    Check(GroundMistBandShare(100.0f, 110.0f, 80.0f, 88.0f, 20.0f) == 0.0f,
          "a segment above the ground-mist band contributes nothing");
    const float crossed = GroundMistBandShare(100.0f, 80.0f, 80.0f, 88.0f, 20.0f);
    Check(crossed > 0.49f && crossed < 0.51f, "a full crossing keeps the average of the ground-up ramp");
    const float topClip = GroundMistBandShare(100.0f, 87.0f, 80.0f, 88.0f, 13.0f);
    Check(topClip < 0.02f, "a one-yard clip at the top of the band stays faint");
    const float floorClip = GroundMistBandShare(81.0f, 80.0f, 80.0f, 88.0f, 1.0f);
    Check(floorClip > 0.10f && floorClip < 0.14f, "a one-yard clip at the floor carries more");
    Check(GroundMistBandShare(80.0f, 80.0f, 80.0f, 88.0f, 40.0f) > 0.99f,
          "a horizontal segment on the floor fills");
    const float midBand = GroundMistBandShare(84.0f, 84.0f, 80.0f, 88.0f, 40.0f);
    Check(midBand > 0.49f && midBand < 0.51f, "a horizontal segment halfway up the band is half");
    Check(GroundMistBandShare(88.0f, 88.0f, 80.0f, 88.0f, 40.0f) == 0.0f,
          "a horizontal segment on the top of the band contributes nothing");
    Check(GroundMistBandShare(100.0f, 100.0f, 80.0f, 88.0f, 40.0f) == 0.0f,
          "a horizontal segment above the band contributes nothing");

    GroundMistField settled;
    Check(settled.Advance(MistDriveAt(0.0f, 0.0f, 0.05f)) && settled.Active(),
          "the first step places a resting ground-mist field");
    Check(settled.WakeAt(0.0f, 0.0f) == 0.0f, "a resting field has no wake");
    Check(settled.WakeAt(1000.0f, 1000.0f) == 0.0f, "a wake outside the ground-mist window is zero");
    Check(!settled.KnownAt(0.0f, 0.0f), "unseen ground draws no mist");
    settled.Advance(MistDriveAt(0.0f, 0.0f, 0.05f));
    Check(std::fabs(settled.WakeAt(0.0f, 0.0f)) < 0.001f, "a stationary player leaves the layer still");

    GroundMistField pushed;
    StepPlayer(pushed, 0.0f, 0.0f, 1);
    for (int step = 0; step < 8; ++step)
        pushed.Advance(MistDriveAt(0.2f * static_cast<float>(step + 1), 0.0f, 0.05f));
    const float dent = pushed.WakeAt(0.8f, 0.0f);
    Check(dent < -0.15f, "a moving player dents the ground mist");

    pushed.Advance(MistDriveAt(30.0f, 0.0f, 0.05f));
    Check(pushed.WakeAt(0.8f, 0.0f) < dent * 0.5f, "scrolling keeps a wake on its world cell");

    for (int step = 0; step < 80; ++step)
        pushed.Advance(MistDriveAt(30.0f, 0.0f, 0.05f));
    Check(std::fabs(pushed.WakeAt(0.8f, 0.0f)) < 0.1f, "the wake settles after the player stops");

    GroundMistMover unit = {};
    unit.guid = 7;
    unit.x = 10.0f;
    unit.y = 0.0f;
    unit.radius = 1.0f;
    GroundMistField units;
    GroundMistDrive unitDrive = MistDriveAt(0.0f, 0.0f, 0.05f);
    unitDrive.movers = &unit;
    unitDrive.moverCount = 1;
    units.Advance(unitDrive);
    unit.x = 10.2f;
    units.Advance(unitDrive);
    Check(units.WakeAt(10.2f, 0.0f) < -0.01f, "the first unit step dents the ground mist");
    for (int step = 1; step < 12; ++step)
    {
        unit.x = 10.0f + 0.2f * static_cast<float>(step + 1);
        units.Advance(unitDrive);
    }
    Check(units.WakeAt(unit.x, 0.0f) < -0.15f, "a nearby unit dents the ground mist");
    Check(std::fabs(units.WakeAt(0.0f, 0.0f)) < 0.05f, "a stationary player leaves the layer still");

    GroundMistMover close = {};
    close.guid = 9;
    close.x = 1.0f;
    close.y = 0.0f;
    close.radius = 1.0f;
    GroundMistField skipped;
    GroundMistDrive closeDrive = MistDriveAt(0.0f, 0.0f, 0.05f);
    closeDrive.movers = &close;
    closeDrive.moverCount = 1;
    skipped.Advance(closeDrive);
    for (int step = 0; step < 8; ++step)
    {
        close.x = 1.0f + 0.05f * static_cast<float>(step + 1);
        skipped.Advance(closeDrive);
    }
    Check(std::fabs(skipped.WakeAt(1.0f, 0.0f)) < 0.05f, "a unit within two yards of the player is not stirred twice");

    GroundMistField camera;
    camera.Advance(MistDriveAt(0.0f, 0.0f, 0.05f));
    GroundMistDrive jumped = MistDriveAt(40.0f, 0.0f, 0.05f);
    jumped.playerValid = false;
    camera.Advance(jumped);
    Check(std::fabs(camera.WakeAt(0.0f, 0.0f)) < 0.001f && std::fabs(camera.WakeAt(40.0f, 0.0f)) < 0.001f,
          "a camera move does not dent the ground mist");

    GroundMistField floors;
    floors.Advance(MistDriveAt(0.0f, 0.0f, 0.05f));
    const GroundMistFloorHit votes[3] = {{1.0f, 1.0f, 10.0f}, {1.0f, 1.0f, 80.0f}, {1.0f, 1.0f, 12.0f}};
    floors.Observe(votes, 3, 0.05f);
    Check(floors.KnownAt(1.0f, 1.0f) && floors.FloorAt(1.0f, 1.0f) == 12.0f,
          "one odd sample does not set the ground-mist floor");
    const GroundMistFloorHit neighbors[4] = {{-1.0f, 1.0f, 50.0f},
                                              {3.0f, 1.0f, 50.0f},
                                              {1.0f, -1.0f, 50.0f},
                                              {1.0f, 3.0f, 50.0f}};
    GroundMistField pit;
    pit.Advance(MistDriveAt(0.0f, 0.0f, 0.05f));
    pit.Observe(neighbors, 4, 0.05f);
    const GroundMistFloorHit spike = {1.0f, 1.0f, 0.0f};
    pit.Observe(&spike, 1, 0.05f);
    Check(!pit.KnownAt(1.0f, 1.0f), "a floor far below its neighbours is ignored");
    GroundMistField roof;
    roof.Advance(MistDriveAt(0.0f, 0.0f, 0.05f));
    roof.Observe(neighbors, 4, 0.05f);
    const GroundMistFloorHit canopy = {1.0f, 1.0f, 56.0f};
    roof.Observe(&canopy, 1, 0.05f);
    Check(roof.KnownAt(1.0f, 1.0f) && roof.FloorAt(1.0f, 1.0f) == 50.0f,
          "an unseen cell beside known ground keeps that low floor");
    const GroundMistFloorHit street = {1.0f, 1.0f, 50.0f};
    roof.Observe(&street, 1, 0.05f);
    roof.Observe(&canopy, 1, 0.05f);
    Check(roof.FloorAt(1.0f, 1.0f) == 50.0f, "a roof sample does not lift a stored floor");
    GroundMistField stepUp;
    stepUp.Advance(MistDriveAt(0.0f, 0.0f, 0.05f));
    stepUp.Observe(neighbors, 4, 0.05f);
    const GroundMistFloorHit step = {1.0f, 1.0f, 52.0f};
    stepUp.Observe(&step, 1, 0.05f);
    Check(stepUp.KnownAt(1.0f, 1.0f) && stepUp.FloorAt(1.0f, 1.0f) == 52.0f,
          "a step within three yards of the neighbours is stored");

    GroundMistField climb;
    climb.Advance(MistDriveAt(0.0f, 0.0f, 0.05f));
    const GroundMistFloorHit low = {1.0f, 1.0f, 50.0f};
    climb.Observe(&low, 1, 0.05f);
    const GroundMistFloorHit high = {1.0f, 1.0f, 70.0f};
    climb.Observe(&high, 1, 0.05f);
    const float climbed = climb.FloorAt(1.0f, 1.0f);
    Check(climbed > 50.0f && climbed < 52.0f, "one step climbs a stored floor by less than two yards");

    GroundMistField drop;
    drop.Advance(MistDriveAt(0.0f, 0.0f, 0.05f));
    drop.Observe(&high, 1, 0.05f);
    drop.Observe(&low, 1, 0.05f);
    const float dropped = drop.FloorAt(1.0f, 1.0f);
    Check(dropped < 68.0f && dropped > 60.0f, "one step drops a stored floor faster than it climbs");

    GroundMistField scrolled;
    scrolled.Advance(MistDriveAt(0.0f, 0.0f, 0.05f));
    scrolled.Observe(&low, 1, 0.05f);
    scrolled.Advance(MistDriveAt(40.0f, 0.0f, 0.05f));
    Check(scrolled.KnownAt(1.0f, 1.0f) && scrolled.FloorAt(1.0f, 1.0f) == 50.0f,
          "scrolling keeps a floor on its world cell");

    GroundMistField off;
    GroundMistDrive disabled = MistDriveAt(0.0f, 0.0f, 0.05f);
    disabled.enabled = false;
    Check(!off.Advance(disabled) && !off.Active(), "a disabled ground-mist step does not run");
    off.Advance(MistDriveAt(0.0f, 0.0f, 0.05f));
    off.Observe(&low, 1, 0.05f);
    Check(off.KnownAt(1.0f, 1.0f), "a seen floor is stored while ground mist is on");
    Check(!off.Advance(disabled) && !off.Active() && !off.KnownAt(1.0f, 1.0f) && off.WakeAt(1.0f, 1.0f) == 0.0f,
          "turning ground mist off clears the field");

    std::vector<float> packed(static_cast<size_t>(kGroundMistGrid * kGroundMistGrid * 4));
    climb.Pack(packed.data(), kGroundMistGrid * static_cast<int>(sizeof(float) * 4));
    int knownCells = 0;
    float packedFloor = 0.0f;
    for (int i = 0; i < kGroundMistGrid * kGroundMistGrid; ++i)
    {
        if (!(packed[static_cast<size_t>(i) * 4 + 2] > 0.5f))
            continue;
        ++knownCells;
        packedFloor = packed[static_cast<size_t>(i) * 4];
        Check(packed[static_cast<size_t>(i) * 4 + 3] == 1.0f, "a packed ground-mist texel keeps a full alpha");
    }
    Check(knownCells == 1 && packedFloor == climbed, "the floor texture packs the known height and a known flag");

    Check(!Config().interactiveGroundFog && Config().groundMistStrength == 0.45f &&
              Config().groundMistRadius == 5.0f && Config().groundMistHeight == 8.0f &&
              Config().groundMistDecay == 0.6f && Config().groundMistStir == 1.0f && Config().groundMistUnits == 24.0f,
          "interactive ground fog defaults off, with strength 0.45, radius 5, height 8, decay 0.6, stir 1, units 24");
    const std::string shippedText = ReadText(shippedIni);
    Check(shippedText.find("InteractiveGroundFog=0") != std::string::npos &&
              shippedText.find("GroundMistStrength=0.45") != std::string::npos,
          "the shipped ini documents InteractiveGroundFog=0 and GroundMistStrength=0.45");
    Config tuned;
    tuned.interactiveGroundFog = true;
    Check(!SameFogSettings(Config(), tuned) && SettingChanges(Config(), tuned) == "InteractiveGroundFog 0 -> 1",
          "interactive ground fog discards fog history and logs its change");
    Config stronger;
    stronger.groundMistStrength = 1.0f;
    Check(SettingChanges(Config(), stronger) == "GroundMistStrength 0.45 -> 1",
          "ground mist strength logs its change");
    Config wide;
    wide.groundMistUnits = 0.0f;
    Check(SettingChanges(Config(), wide) == "GroundMistUnits 24 -> 0", "ground mist unit range logs its change");

    const std::wstring mistIni = FullPath(outDir + L"\\ground-mist.ini");
    Check(CopyFileW(shippedIni.c_str(), mistIni.c_str(), FALSE) != FALSE,
          "shipped CoAVolFog.ini copied for ground mist");
    WritePrivateProfileStringW(L"CoAVolFog", L"GroundMistStrength", L"9", mistIni.c_str());
    WritePrivateProfileStringW(L"CoAVolFog", L"GroundMistDecay", L"0", mistIni.c_str());
    ConfigStore loaded;
    loaded.Load(NarrowPath(mistIni));
    Check(loaded.Get().groundMistStrength == 4.0f && loaded.Get().groundMistDecay == 0.05f,
          "GroundMistStrength=9 clamps to 4 and GroundMistDecay=0 clamps to 0.05");
}
