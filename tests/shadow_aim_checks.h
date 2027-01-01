#pragma once

#include "shadow_aim.h"

#include <cmath>
#include <limits>

namespace
{
bool CloseTo(float actual, float expected)
{
    return std::fabs(actual - expected) <= 0.0001f;
}
}

void CheckShadowAim()
{
    float client[3] = {0.25f, -0.5f, 0.75f};
    float stored[3] = {9.0f, 9.0f, 9.0f};
    float axis[3] = {1.0f, 0.0f, 0.0f};
    Check(!ShadowAimDirection(client, axis, false, stored) && stored[0] == client[0] && stored[1] == client[1] &&
              stored[2] == client[2],
          "a disabled shadow aim copies the client direction");

    float zero[3] = {};
    stored[0] = 9.0f;
    stored[1] = 9.0f;
    stored[2] = 9.0f;
    Check(!ShadowAimDirection(client, zero, true, stored) && stored[0] == client[0] && stored[1] == client[1] &&
              stored[2] == client[2],
          "a zero direction leaves the client aim");

    float nanDirection[3] = {std::numeric_limits<float>::quiet_NaN(), 0.0f, 0.0f};
    stored[0] = 9.0f;
    Check(!ShadowAimDirection(client, nanDirection, true, stored) && stored[0] == client[0] &&
              stored[1] == client[1] && stored[2] == client[2],
          "a quiet NaN leaves the client aim");

    float infinite[3] = {std::numeric_limits<float>::infinity(), 0.0f, 0.0f};
    stored[0] = 9.0f;
    Check(!ShadowAimDirection(client, infinite, true, stored) && stored[0] == client[0] && stored[1] == client[1] &&
              stored[2] == client[2],
          "an infinite direction leaves the client aim");

    float tiny[3] = {1.0e-6f, 0.0f, 0.0f};
    stored[0] = 9.0f;
    Check(!ShadowAimDirection(client, tiny, true, stored) && stored[0] == client[0] && stored[1] == client[1] &&
              stored[2] == client[2],
          "a direction shorter than 1e-4 leaves the client aim");

    Check(ShadowAimDirection(client, axis, true, stored) && stored[0] == -1.0f && stored[1] == 0.0f &&
              stored[2] == 0.0f,
          "a unit direction is stored negated");
    const float length = std::sqrt(stored[0] * stored[0] + stored[1] * stored[1] + stored[2] * stored[2]);
    Check(CloseTo(length, 1.0f) && stored[0] != client[0],
          "the stored direction keeps unit length and differs from the client on the flipped axis");

    float lowSun[3] = {0.9958844f, 0.0f, 0.0906326f};
    Check(ShadowAimDirection(client, lowSun, true, stored) && CloseTo(stored[0], -0.9101983f) &&
              CloseTo(stored[1], 0.0f) && CloseTo(stored[2], -0.4141727f),
          "a 5.2 degree sun keeps the compass and steepens Z");

    float harborSun[3] = {0.9897762f, 0.0f, 0.1426289f};
    Check(ShadowAimDirection(client, harborSun, true, stored) && CloseTo(stored[0], -0.8113377f) &&
              CloseTo(stored[1], 0.0f) && CloseTo(stored[2], -0.5845777f),
          "an 8.2 degree sun keeps the compass and steepens Z");

    float highSun[3] = {0.8660254f, 0.0f, 0.5f};
    Check(ShadowAimDirection(client, highSun, true, stored) && stored[0] == -highSun[0] && stored[1] == 0.0f &&
              stored[2] == -0.5f,
          "a 30 degree sun stays the raw negated direction");

    float belowHorizon[3] = {0.9958844f, 0.0f, -0.0906326f};
    stored[0] = 9.0f;
    stored[1] = 9.0f;
    stored[2] = 9.0f;
    Check(!ShadowAimDirection(client, belowHorizon, true, stored) && stored[0] == client[0] &&
              stored[1] == client[1] && stored[2] == client[2],
          "a body below the horizon leaves the client aim");

    const float quiet = std::numeric_limits<float>::quiet_NaN();
    Check(!BodyBelowExteriorHorizon(0.0f) && !BodyBelowExteriorHorizon(0.0906326f) &&
              BodyBelowExteriorHorizon(-0.0906326f) && !BodyBelowExteriorHorizon(quiet),
          "only a negative height is below the exterior horizon");

    const uint32_t enables = 0x1F104F73u;
    TerrainShadowHold held = AdvanceTerrainShadowHold(enables, false, false, false);
    Check(held.flags == enables && !held.holding && !held.savedOn, "a body above the horizon leaves the shadow bit");
    held = AdvanceTerrainShadowHold(enables, false, false, true);
    Check(held.holding && held.savedOn && (held.flags & kTerrainShadowBit) == 0 &&
              (held.flags & ~kTerrainShadowBit) == (enables & ~kTerrainShadowBit),
          "a body below the horizon clears the terrain shadow bit and remembers it was on");
    const TerrainShadowHold still = AdvanceTerrainShadowHold(held.flags, held.holding, held.savedOn, true);
    Check(still.flags == held.flags && still.holding && still.savedOn,
          "a held shadow bit stays clear while the body remains below");
    const uint32_t rewritten = held.flags | kTerrainShadowBit;
    const TerrainShadowHold again = AdvanceTerrainShadowHold(rewritten, still.holding, still.savedOn, true);
    Check((again.flags & kTerrainShadowBit) == 0 && again.savedOn,
          "a shadow bit turned back on while held is cleared again");
    const TerrainShadowHold risen = AdvanceTerrainShadowHold(again.flags, again.holding, again.savedOn, false);
    Check(!risen.holding && !risen.savedOn && (risen.flags & kTerrainShadowBit) != 0 &&
              (risen.flags & ~kTerrainShadowBit) == (enables & ~kTerrainShadowBit),
          "a rising body restores the terrain shadow bit");
    const TerrainShadowHold wasOff = AdvanceTerrainShadowHold(enables & ~kTerrainShadowBit, false, false, true);
    const TerrainShadowHold riseOff = AdvanceTerrainShadowHold(wasOff.flags, wasOff.holding, wasOff.savedOn, false);
    Check(wasOff.holding && !wasOff.savedOn && (riseOff.flags & kTerrainShadowBit) == 0 && !riseOff.holding,
          "a shadow bit that was already off stays off when the body rises");
}
