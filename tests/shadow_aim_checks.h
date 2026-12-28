#pragma once

#include "shadow_aim.h"

#include <cmath>
#include <limits>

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
}
