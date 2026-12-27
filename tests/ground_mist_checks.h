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
    float playerOut[3] = {1.0f, 2.0f, 3.0f};
    Check(!engine::CaptureLocalPlayerPosition(playerOut) && playerOut[0] == 1.0f && playerOut[1] == 2.0f &&
              playerOut[2] == 3.0f,
          "the local player read stays off outside the 12340 client and leaves its output alone");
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

    Check(GroundMistHitWeight(80.0f, 80.0f, 8.0f) == 1.0f, "a hit on the floor is full");
    Check(GroundMistHitWeight(88.0f, 80.0f, 8.0f) == 0.0f, "a hit at the top of the band is clear");
    Check(GroundMistHitWeight(100.0f, 80.0f, 8.0f) == 0.0f, "a hit above the band contributes nothing");
    Check(GroundMistHitWeight(70.0f, 80.0f, 8.0f) == 1.0f, "a hit below the floor stays full");
    Check(GroundMistClear(0.0f) == 0.0f, "a resting wake clears nothing");
    Check(GroundMistClear(2.0f) == 0.0f, "a positive wake clears nothing");
    Check(GroundMistClear(-2.0f) == 1.0f, "a wake on the cap clears the cell");
    const float dentClear = GroundMistClear(-0.727804f);
    Check(std::fabs(dentClear - 0.363902f) < 0.001f, "the locked dent clears about 0.364 of the sheet");
    Check(GroundMistClear(-2.0f) > GroundMistClear(-1.0f) && GroundMistClear(-1.0f) > GroundMistClear(0.0f),
          "a deeper wake clears more of the sheet");
    const float keep = 1.0f - dentClear;
    Check(GroundMistHitWeight(50.0f, 50.0f, 2.0f) == 1.0f && GroundMistHitWeight(50.0f, 50.0f, 8.0f) == 1.0f &&
              std::fabs(keep - 0.636098f) < 0.001f,
          "a floor hit thins by the same fraction at height 2 and height 8");
    const float veil = GroundMistVeil(2.0f, 1.0f);
    Check(std::fabs(GroundMistVeil(0.45f, 1.0f) - 0.3103448f) < 0.002f && std::fabs(veil - (2.0f / 3.0f)) < 0.002f &&
              std::fabs(GroundMistVeil(4.0f, 1.0f) - 0.8f) < 0.002f && veil < 1.0f,
          "a full cell stays see-through at strength 0.45, 2, and 4");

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
    Check(std::fabs(dent + 0.727804f) < 1.0e-6f, "the locked eight-step dent stays -0.727804");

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
    climb.Pack(packed.data(), kGroundMistGrid * static_cast<int>(sizeof(float) * 4), 8.0f);
    int knownCells = 0;
    float packedFloor = 0.0f;
    for (int i = 0; i < kGroundMistGrid * kGroundMistGrid; ++i)
    {
        if (!(packed[static_cast<size_t>(i) * 4 + 2] > 0.5f))
            continue;
        ++knownCells;
        packedFloor = packed[static_cast<size_t>(i) * 4];
        Check(std::fabs(packed[static_cast<size_t>(i) * 4 + 1] - climb.WakeAt(1.0f, 1.0f)) < 0.001f,
              "a packed ground-mist texel keeps the wake beside the floor");
        Check(std::fabs(packed[static_cast<size_t>(i) * 4 + 3] - climb.DensityAt(1.0f, 1.0f, 8.0f)) < 0.001f,
              "a packed ground-mist texel stores density in alpha");
    }
    Check(knownCells == 1 && packedFloor == climbed, "the floor texture packs the known height and a known flag");

    GroundMistField inherit;
    inherit.Advance(MistDriveAt(0.0f, 0.0f, 0.05f));
    const GroundMistFloorHit quadHit = {1.0f, 1.0f, 40.0f};
    inherit.Observe(&quadHit, 1, 0.05f);
    Check(inherit.KnownAt(1.0f, 1.0f) && inherit.FloorAt(1.0f, 1.0f) == 40.0f && !inherit.KnownAt(3.0f, 1.0f) &&
              inherit.FilledAt(3.0f, 1.0f) && inherit.FilledFloorAt(3.0f, 1.0f) == 40.0f,
          "an unknown cell in the same terrain quad inherits that floor");
    Check(inherit.FloorAt(1.0f, 1.0f) == 40.0f, "a confirmed neighbour keeps its own floor");
    Check(!inherit.FilledAt(20.0f, 20.0f) && inherit.DensityAt(20.0f, 20.0f, 8.0f) == 0.0f,
          "a cell outside the stamped quad stores no density");
    inherit.Observe(nullptr, 0, 0.05f);
    Check(inherit.FilledFloorAt(3.0f, 1.0f) == 40.0f && inherit.FloorAt(1.0f, 1.0f) == 40.0f,
          "a frame with no samples leaves the fill in place");
    const GroundMistFloorHit snapped = {3.0f, 1.0f, 42.0f};
    inherit.Observe(&snapped, 1, 0.05f);
    Check(inherit.KnownAt(3.0f, 1.0f) && inherit.FloorAt(3.0f, 1.0f) == 42.0f && !inherit.FilledAt(3.0f, 1.0f),
          "the next real sample on a filled cell snaps to that median");

    const GroundMistFloorHit streets[4] = {{-1.0f, 1.0f, 50.0f},
                                            {3.0f, 1.0f, 50.0f},
                                            {1.0f, -1.0f, 50.0f},
                                            {1.0f, 3.0f, 50.0f}};
    GroundMistField raised;
    raised.Advance(MistDriveAt(0.0f, 0.0f, 0.05f));
    const GroundMistFloorHit roofFirst = {1.0f, 1.0f, 56.0f};
    raised.Observe(&roofFirst, 1, 0.05f);
    raised.Observe(streets, 4, 0.05f);
    const float streetDensity = raised.DensityAt(3.0f, 1.0f, 8.0f);
    const float roofDensity = raised.DensityAt(1.0f, 1.0f, 8.0f);
    Check(raised.FloorAt(3.0f, 1.0f) == 50.0f && raised.FloorAt(1.0f, 1.0f) == 56.0f && streetDensity > 0.99f &&
              roofDensity < 0.55f && roofDensity > 0.05f,
          "a 6-yard roof beside street floors does not raise the street density");
    std::vector<float> roofPacked(static_cast<size_t>(kGroundMistGrid * kGroundMistGrid * 4), 0.0f);
    raised.Pack(roofPacked.data(), kGroundMistGrid * static_cast<int>(sizeof(float) * 4), 8.0f);
    int thinCells = 0;
    for (int i = 0; i < kGroundMistGrid * kGroundMistGrid; ++i)
    {
        if (!(roofPacked[static_cast<size_t>(i) * 4 + 2] > 0.5f))
            continue;
        if (!(roofPacked[static_cast<size_t>(i) * 4] > 55.0f))
            continue;
        ++thinCells;
        Check(roofPacked[static_cast<size_t>(i) * 4 + 3] < 0.55f && roofPacked[static_cast<size_t>(i) * 4 + 3] > 0.05f,
              "a packed roof stores its thinned density in alpha");
    }
    Check(thinCells == 1, "the roof texel is the one confirmed cell above the street");

    GroundMistField rise;
    rise.Advance(MistDriveAt(0.0f, 0.0f, 0.05f));
    rise.Observe(streets, 4, 0.05f);
    const GroundMistFloorHit gentle = {1.0f, 1.0f, 52.0f};
    rise.Observe(&gentle, 1, 0.05f);
    const float riseDensity = rise.DensityAt(1.0f, 1.0f, 8.0f);
    Check(rise.FloorAt(1.0f, 1.0f) == 52.0f && rise.FloorAt(3.0f, 1.0f) == 50.0f && riseDensity > 0.6f &&
              riseDensity < 0.95f && riseDensity > roofDensity,
          "a 2-yard rise stays dense and thins smoothly");

    GroundMistField spikeField;
    spikeField.Advance(MistDriveAt(0.0f, 0.0f, 0.05f));
    const GroundMistFloorHit spikeFirst = {1.0f, 1.0f, 90.0f};
    spikeField.Observe(&spikeFirst, 1, 0.05f);
    spikeField.Observe(streets, 4, 0.05f);
    Check(spikeField.FloorAt(1.0f, 1.0f) == 90.0f && spikeField.FloorAt(3.0f, 1.0f) == 50.0f &&
              spikeField.DensityAt(3.0f, 1.0f, 8.0f) > 0.99f && spikeField.DensityAt(1.0f, 1.0f, 8.0f) < 0.05f,
          "a spike does not punch a hole through a confirmed floor");

    const float densityBefore = rise.DensityAt(3.0f, 1.0f, 8.0f);
    StepPlayer(rise, 0.0f, 0.0f, 1);
    for (int step = 0; step < 8; ++step)
        rise.Advance(MistDriveAt(0.2f * static_cast<float>(step + 1), 0.0f, 0.05f));
    Check(rise.WakeAt(0.8f, 0.0f) < -0.15f && std::fabs(rise.DensityAt(3.0f, 1.0f, 8.0f) - densityBefore) < 0.001f,
          "a wake leaves the stored density alone");

    GroundMistTap hole[4] = {};
    hole[0] = {50.0f, -2.0f, 1.0f, 1.0f};
    hole[1] = {50.0f, -2.0f, 1.0f, 1.0f};
    hole[2] = {50.0f, -2.0f, 1.0f, 1.0f};
    hole[3] = {0.0f, 0.0f, 0.0f, 0.0f};
    const float even[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    const GroundMistGathered kept = GroundMistGather(hole, even, true);
    Check(std::fabs(kept.wake - (-2.0f)) < 0.001f && kept.weight > 0.0f,
          "a gather skips an unknown tap and keeps the known wake");
    GroundMistTap blank[4] = {};
    Check(GroundMistGather(blank, even, true).weight == 0.0f, "an all-unknown gather stays uncovered");
    GroundMistTap gap[4] = {};
    gap[0] = {40.0f, 0.0f, 0.0f, 1.0f};
    Check(!GroundMistTapDraws(0.0f, 1.0f, false) && GroundMistGather(gap, even, false).weight == 0.0f &&
              GroundMistTapDraws(0.0f, 1.0f, true) && GroundMistGather(gap, even, true).floorZ == 40.0f,
          "filter off ignores filled density and draws only a confirmed cell");

    Check(GroundMistOnFloor(50.0f, 50.0f) == 1.0f && GroundMistOnFloor(52.4f, 50.0f) == 1.0f,
          "a hit within the floor gap stays on the sheet");
    Check(GroundMistOnFloor(53.0f, 50.0f) == 0.0f && GroundMistOnFloor(48.0f, 50.0f) == 0.0f,
          "a trunk above the floor gap is left out of the sheet");
    Check(std::fabs(GroundMistSheetCover(1.0f, 1.0f, 0.5f, 1.0f) - 0.5f) < 0.001f &&
              GroundMistSheetCover(0.0f, 1.0f, 1.0f, 1.0f) == 0.0f &&
              GroundMistSheetCover(1.0f, 0.0f, 1.0f, 1.0f) == 0.0f &&
              GroundMistSheetCover(1.0f, 2.0f, 1.0f, 1.0f) == 1.0f,
          "sheet cover follows the floor match, the carved height, and the density");
    float patchX = 0.0f;
    float patchY = 0.0f;
    float patchRest = 0.0f;
    float bareX = 0.0f;
    float bareY = 0.0f;
    bool foundBare = false;
    for (int iy = -40; iy <= 40 && (patchRest < 0.85f || !foundBare); ++iy)
    {
        for (int ix = -40; ix <= 40; ++ix)
        {
            const float sx = static_cast<float>(ix) * 2.0f;
            const float sy = static_cast<float>(iy) * 2.0f;
            const float rest = GroundMistPatch(sx, sy);
            if (rest > patchRest)
            {
                patchRest = rest;
                patchX = sx;
                patchY = sy;
            }
            if (!foundBare && rest == 0.0f)
            {
                foundBare = true;
                bareX = sx;
                bareY = sy;
            }
        }
    }
    Check(patchRest > 0.85f && foundBare && GroundMistPatch(patchX, patchY) == patchRest &&
              GroundMistPatch(bareX, bareY) == 0.0f,
          "the sheet rest is a world-locked patch with bare ground beside it");
    GroundMistField cloth;
    GroundMistDrive place = MistDriveAt(patchX, patchY, 0.05f);
    cloth.Advance(place);
    const float placed = cloth.SheetAt(patchX, patchY);
    Check(placed > 0.7f, "a fresh patch is fog rather than a full blanket");
    for (int step = 0; step < 8; ++step)
        cloth.Advance(place);
    Check(cloth.SheetAt(patchX, patchY) > placed - 0.2f, "a stationary player leaves the patch in place");
    GroundMistField walked;
    walked.Advance(place);
    const float beforeWalk = walked.SheetAt(patchX, patchY);
    for (int step = 0; step < 10; ++step)
        walked.Advance(MistDriveAt(patchX + 0.4f * static_cast<float>(step + 1), patchY, 0.05f));
    Check(walked.SheetAt(patchX + 1.0f, patchY) < beforeWalk * 0.55f,
          "a moving player clears the sheet under the path");
    Check(walked.SheetAt(patchX + 1.0f, patchY) < 0.05f, "the walked sheet stays below the old same-frame refill");
    const float endX = patchX + 4.0f;
    Check(walked.SheetAt(endX, patchY) == 0.0f, "the cell under the last step uploads an empty sheet");
    GroundMistField centered;
    centered.Advance(MistDriveAt(39.0f, 41.0f, 0.05f));
    centered.Advance(MistDriveAt(41.0f, 41.0f, 0.05f));
    Check(centered.SheetAt(41.0f, 41.0f) == 0.0f && std::fabs(centered.WakeAt(41.0f, 41.0f)) < 1.0e-6f,
          "a body on a cell center clears that sheet cell and leaves its wake alone");
    GroundMistField half;
    GroundMistDrive soft = MistDriveAt(39.0f, 41.0f, 0.05f);
    soft.stir = 0.5f;
    half.Advance(soft);
    soft.playerX = 41.0f;
    half.Advance(soft);
    const float halfFog = half.SheetAt(41.0f, 41.0f);
    Check(halfFog > 0.4f && halfFog < 0.6f, "stir 0.5 leaves about half the fog in the cell under the body");
    GroundMistField widened;
    GroundMistDrive hard = MistDriveAt(39.0f, 41.0f, 0.05f);
    hard.stir = 2.0f;
    widened.Advance(hard);
    hard.playerX = 41.0f;
    widened.Advance(hard);
    Check(widened.SheetAt(43.0f, 41.0f) == 0.0f, "stir 2 empties a cell two yards out");
    GroundMistField quiet;
    GroundMistDrive mute = MistDriveAt(39.0f, 41.0f, 0.05f);
    mute.stir = 0.0f;
    quiet.Advance(mute);
    const float untouched = quiet.SheetAt(41.0f, 41.0f);
    mute.playerX = 41.0f;
    quiet.Advance(mute);
    Check(std::fabs(quiet.SheetAt(41.0f, 41.0f) - untouched) < 0.001f, "stir 0 leaves the sheet where the body walks");
    GroundMistField jumpedSheet;
    GroundMistDrive fall = MistDriveAt(41.0f, 41.0f, 0.05f);
    fall.playerHasZ = true;
    fall.playerZ = 20.0f;
    jumpedSheet.Advance(fall);
    fall.playerZ = 22.0f;
    jumpedSheet.Advance(fall);
    fall.playerZ = 21.0f;
    jumpedSheet.Advance(fall);
    const float outsideStep = jumpedSheet.SheetAt(47.0f, 41.0f);
    fall.playerZ = 21.0f;
    jumpedSheet.Advance(fall);
    Check(outsideStep > 0.5f && jumpedSheet.SheetAt(41.0f, 41.0f) == 0.0f && jumpedSheet.SheetAt(47.0f, 41.0f) == 0.0f,
          "a stopped landing clears a wider disc than a step");
    GroundMistField slope;
    GroundMistDrive down = MistDriveAt(41.0f, 41.0f, 0.05f);
    down.playerHasZ = true;
    down.playerZ = 20.0f;
    slope.Advance(down);
    down.playerZ = 19.2f;
    slope.Advance(down);
    down.playerZ = 18.4f;
    slope.Advance(down);
    const float slopeSheet = slope.SheetAt(47.0f, 41.0f);
    down.playerZ = 18.4f;
    slope.Advance(down);
    Check(slopeSheet > 0.5f && std::fabs(slope.SheetAt(47.0f, 41.0f) - slopeSheet) < 0.05f,
          "a downhill stop leaves the sheet outside the step radius");
    std::vector<float> sheetPacked(static_cast<size_t>(kGroundMistGrid * kGroundMistGrid * 4), 0.0f);
    cloth.PackSheet(sheetPacked.data(), kGroundMistGrid * static_cast<int>(sizeof(float) * 4));
    const int cellX = static_cast<int>(std::floor((patchX - cloth.OriginX()) / kGroundMistTexel));
    const int cellY = static_cast<int>(std::floor((patchY - cloth.OriginY()) / kGroundMistTexel));
    const bool cellInside = cellX >= 0 && cellY >= 0 && cellX < kGroundMistGrid && cellY < kGroundMistGrid;
    float packedFog = -1.0f;
    if (cellInside)
        packedFog = sheetPacked[static_cast<size_t>(cellY * kGroundMistGrid + cellX) * 4];
    Check(cellInside && std::fabs(packedFog - cloth.SheetAt(patchX, patchY)) < 0.001f,
          "the uploaded sheet keeps the patch height in red");

    Check(!Config().interactiveGroundFog && Config().groundMistStrength == 0.45f &&
              Config().groundMistRadius == 5.0f && Config().groundMistHeight == 8.0f &&
              Config().groundMistDecay == 0.6f && Config().groundMistStir == 1.0f && Config().groundMistUnits == 24.0f,
          "interactive ground fog defaults off, with strength 0.45, radius 5, height 8, decay 0.6, stir 1, units 24");
    const std::string shippedText = ReadText(shippedIni);
    Check(shippedText.find("InteractiveGroundFog=0") != std::string::npos &&
              shippedText.find("GroundMistStrength=0.45") != std::string::npos,
          "the shipped ini documents InteractiveGroundFog=0 and GroundMistStrength=0.45");
    Check(Config().groundMistFilter && shippedText.find("GroundMistFilter=1") != std::string::npos,
          "ground mist filtering defaults on and the shipped ini documents it");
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
    const std::wstring bareIni = FullPath(outDir + L"\\ground-mist-bare.ini");
    Check(CopyFileW(shippedIni.c_str(), bareIni.c_str(), FALSE) != FALSE,
          "shipped ini copied for an absent filter key");
    Check(WritePrivateProfileStringW(L"CoAVolFog", L"GroundMistFilter", nullptr, bareIni.c_str()) != FALSE,
          "the filter key can be removed");
    Check(ReadText(bareIni).find("GroundMistFilter") == std::string::npos, "the bare ini has no GroundMistFilter key");
    ConfigStore bare;
    bare.Load(NarrowPath(bareIni));
    Check(bare.Get().groundMistFilter, "an absent GroundMistFilter key stays on");
    Config filteredOff;
    filteredOff.groundMistFilter = false;
    Check(SettingChanges(Config(), filteredOff) == "GroundMistFilter 1 -> 0", "ground mist filter logs its change");
}
