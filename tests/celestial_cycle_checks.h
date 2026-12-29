#pragma once

#include "celestial_cycle.h"

#include <cmath>
#include <cstdio>

namespace
{
bool CelestialWithin(float actual, float expected, float tolerance)
{
    return std::fabs(actual - expected) <= tolerance;
}

bool CelestialLightMatches(const float left[3], const float right[3], float tolerance)
{
    return CelestialWithin(left[0], right[0], tolerance) && CelestialWithin(left[1], right[1], tolerance) &&
           CelestialWithin(left[2], right[2], tolerance);
}

float CelestialHeight(float dayFraction, bool useSun)
{
    const celestial::CycleSample taken = celestial::EvaluateCycle(dayFraction);
    return useSun ? taken.sunZ : taken.moonZ;
}

float CelestialHorizonMinute(float lowDay, float highDay, bool useSun)
{
    float low = lowDay;
    float high = highDay;
    float lowZ = CelestialHeight(low, useSun);
    float highZ = CelestialHeight(high, useSun);
    for (int step = 0; step < 48; ++step)
    {
        const float middle = 0.5f * (low + high);
        const float middleZ = CelestialHeight(middle, useSun);
        if ((lowZ <= 0.0f) == (middleZ <= 0.0f))
        {
            low = middle;
            lowZ = middleZ;
        }
        else
        {
            high = middle;
            highZ = middleZ;
        }
    }
    const float delta = highZ - lowZ;
    const float blend = delta == 0.0f ? 0.0f : (0.0f - lowZ) / delta;
    return (low + blend * (high - low)) * 1440.0f;
}
}

void CheckCelestialCycle()
{
    const celestial::CycleSample noon = celestial::EvaluateCycle(0.5f);
    std::printf("     celestial noon sun Z %.3f moon Z %.3f active %s\n", noon.sunZ, noon.moonZ,
                noon.moon ? "moon" : "sun");
    Check(CelestialWithin(noon.sunZ, 11.961f, 0.01f) && CelestialWithin(noon.moonZ, -2.055f, 0.01f) && !noon.moon,
          "noon fraction 0.5 has sun Z within 0.01 of 11.961, moon Z within 0.01 of -2.055, and the sun active");

    const celestial::CycleSample midnight = celestial::EvaluateCycle(0.0f);
    const celestial::CycleSample nextMidnight = celestial::EvaluateCycle(1.0f);
    std::printf("     celestial midnight sun Z %.3f moon Z %.3f, next sun Z %.3f moon Z %.3f\n", midnight.sunZ,
                midnight.moonZ, nextMidnight.sunZ, nextMidnight.moonZ);
    const bool midnightHeights = CelestialWithin(midnight.sunZ, -2.055f, 0.01f) &&
                                 CelestialWithin(midnight.moonZ, 9.964f, 0.01f) && midnight.moon &&
                                 CelestialWithin(nextMidnight.sunZ, -2.055f, 0.01f) &&
                                 CelestialWithin(nextMidnight.moonZ, 9.964f, 0.01f) && nextMidnight.moon;
    const bool midnightSame = CelestialWithin(midnight.sunZ, nextMidnight.sunZ, 1.0e-4f) &&
                              CelestialWithin(midnight.moonZ, nextMidnight.moonZ, 1.0e-4f) &&
                              CelestialLightMatches(midnight.toLight, nextMidnight.toLight, 1.0e-4f);
    Check(midnightHeights && midnightSame,
          "fraction 0 and fraction 1 have sun Z within 0.01 of -2.055, moon Z within 0.01 of 9.964, the moon "
          "active, and match within 1e-4");

    const celestial::CycleSample shared = celestial::EvaluateCycle(300.0f / 1440.0f);
    std::printf("     celestial 300/1440 sun Z %.3f moon Z %.3f\n", shared.sunZ, shared.moonZ);
    Check(CelestialWithin(shared.sunZ, -2.055f, 0.01f) && CelestialWithin(shared.moonZ, -2.055f, 0.01f) &&
              CelestialWithin(shared.sunZ, shared.moonZ, 1.0e-4f),
          "fraction 300/1440 has sun Z and moon Z within 0.01 of -2.055 and within 1e-4 of each other");

    const float sunRise = CelestialHorizonMinute(0.23f, 0.40f, true);
    const float sunSet = CelestialHorizonMinute(0.70f, 0.90f, true);
    const float moonSet = CelestialHorizonMinute(0.02f, 0.16f, false);
    const float moonRise = CelestialHorizonMinute(0.92f, 0.99f, false);
    std::printf("     celestial horizon minutes sun rise %.2f set %.2f, moon set %.2f rise %.2f\n", sunRise, sunSet,
                moonSet, moonRise);
    Check(std::fabs(sunRise - 371.0f) <= 2.0f, "the sun rises within 2 minutes of 371");
    Check(std::fabs(sunSet - 1231.0f) <= 2.0f, "the sun sets within 2 minutes of 1231");
    Check(std::fabs(moonSet - 204.0f) <= 2.0f, "the moon sets within 2 minutes of 204");
    Check(std::fabs(moonRise - 1338.0f) <= 2.0f, "the moon rises within 2 minutes of 1338");
}
