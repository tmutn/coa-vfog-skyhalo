#pragma once

#include "config.h"
#include "ground_mist.h"

#include <cmath>
#include <string>

namespace
{
GroundMistDrive MistDriveAt(float x, float y, float dt)
{
    GroundMistDrive drive;
    drive.enabled = true;
    drive.inZone = true;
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

    GroundMistField settled;
    Check(settled.Advance(MistDriveAt(0.0f, 0.0f, 0.05f)) && settled.Active(),
          "the first step places a settled ground-mist field");
    Check(settled.DensityAt(0.0f, 0.0f) > 0.95f, "a settled field is foggy at the player");
    Check(settled.DensityAt(1000.0f, 1000.0f) == 0.0f, "a sample outside the ground-mist window is empty");

    GroundMistField carved;
    StepPlayer(carved, 0.0f, 0.0f, 1);
    for (int step = 0; step < 8; ++step)
        carved.Advance(MistDriveAt(0.2f * static_cast<float>(step + 1), 0.0f, 0.05f));
    Check(carved.DensityAt(0.4f, 0.0f) < 0.5f, "a moving player carves the ground mist below half");

    const float hole = carved.DensityAt(0.4f, 0.0f);
    carved.Advance(MistDriveAt(30.0f, 0.0f, 0.05f));
    Check(carved.DensityAt(0.4f, 0.0f) < hole + 0.15f, "scrolling keeps a carved hole on its world position");

    for (int step = 0; step < 80; ++step)
        carved.Advance(MistDriveAt(30.0f, 0.0f, 0.05f));
    Check(carved.DensityAt(0.4f, 0.0f) > 0.8f, "the ground mist refills after the player stops carving it");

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
    Check(units.DensityAt(10.2f, 0.0f) < 0.95f, "the first unit step carves the ground mist");
    for (int step = 1; step < 12; ++step)
    {
        unit.x = 10.0f + 0.2f * static_cast<float>(step + 1);
        units.Advance(unitDrive);
    }
    Check(units.DensityAt(unit.x, 0.0f) < 0.75f, "a nearby unit carves the ground mist");
    Check(units.DensityAt(0.0f, 0.0f) > 0.9f, "a stationary player does not carve the ground mist");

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
    Check(skipped.DensityAt(1.0f, 0.0f) > 0.9f, "a unit within two yards of the player is not stirred twice");

    GroundMistField off;
    GroundMistDrive disabled = MistDriveAt(0.0f, 0.0f, 0.05f);
    disabled.enabled = false;
    Check(!off.Advance(disabled) && !off.Active(), "a disabled ground-mist step does not run");
    off.Advance(MistDriveAt(0.0f, 0.0f, 0.05f));
    Check(!off.Advance(disabled) && !off.Active() && off.DensityAt(0.0f, 0.0f) == 0.0f,
          "turning ground mist off clears the field");

    unsigned char packed[kGroundMistGrid * kGroundMistGrid * 4] = {};
    settled.Pack(packed, kGroundMistGrid * 4);
    Check(packed[2] > 200, "the packed ground-mist texture stores density in red");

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
