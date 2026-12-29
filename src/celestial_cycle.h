#pragma once

#include <cmath>

namespace celestial
{

constexpr float kBodyRadius = 12.0f;
constexpr float kInvPi = 0.3183098861837907f;
constexpr float kQuarterTurn = 0.78539816339744830962f;
constexpr float kDegreesToRadians = 0.01745329251994329577f;
constexpr float kActiveSunBegin = 0.201388896f;
constexpr float kActiveSunEnd = 0.923611104f;

struct CycleSample
{
    float sunZ = 0.0f;
    float moonZ = 0.0f;
    float toLight[3] = {};
    bool moon = false;
};

struct ArcKey
{
    float time;
    float radians;
};

constexpr ArcKey kSunArcKeys[] = {
    {0.229166672f, 100.0f * kDegreesToRadians}, {0.496527791f, 5.0f * kDegreesToRadians},
    {0.5f, 5.0f * kDegreesToRadians},           {0.503472209f, 5.0f * kDegreesToRadians},
    {0.895833313f, 100.0f * kDegreesToRadians},
};

constexpr ArcKey kMoonArcKeys[] = {
    {0.0f, 35.0f * kDegreesToRadians},           {0.00347222225f, 35.0f * kDegreesToRadians},
    {0.166666672f, 100.0f * kDegreesToRadians},  {0.916666687f, 100.0f * kDegreesToRadians},
    {0.996527791f, 35.0f * kDegreesToRadians},
};

constexpr int kSunArcCount = static_cast<int>(sizeof(kSunArcKeys) / sizeof(kSunArcKeys[0]));
constexpr int kMoonArcCount = static_cast<int>(sizeof(kMoonArcKeys) / sizeof(kMoonArcKeys[0]));

struct BodyPlace
{
    float xyz[3];
};

inline float FoldDay(float dayFraction)
{
    const float wrapped = std::fmod(dayFraction, 1.0f);
    return std::fmod(wrapped + 1.0f, 1.0f);
}

inline void SplitReduced(float value, float& fraction, int& whole)
{
    whole = static_cast<int>(std::trunc(value));
    if (!(value > 0.0f))
        --whole;
    fraction = value - static_cast<float>(whole);
}

inline float SignedPoly(float fraction, int whole)
{
    float shaped = 1.0f - fraction * fraction * (6.0f - 4.0f * fraction);
    if ((static_cast<unsigned>(whole) & 1u) != 0u)
        shaped = -shaped;
    return shaped;
}

inline float ClientSin(float angle)
{
    float fraction = 0.0f;
    int whole = 0;
    SplitReduced(angle * kInvPi - 0.5f, fraction, whole);
    return SignedPoly(fraction, whole);
}

inline float ClientCos(float angle)
{
    float fraction = 0.0f;
    int whole = 0;
    SplitReduced(angle * kInvPi, fraction, whole);
    return SignedPoly(fraction, whole);
}

inline float LerpArc(const ArcKey* keys, int count, float time)
{
    int next = 0;
    for (int index = 0; index < count; ++index)
    {
        if (!(keys[index].time < time))
        {
            next = index;
            break;
        }
    }
    const int previous = (next + count - 1) % count;
    float span = keys[next].time - keys[previous].time;
    float along = time - keys[previous].time;
    if (span <= 0.0f)
    {
        span += 1.0f;
        if (along < 0.0f)
            along += 1.0f;
    }
    const float blend = span == 0.0f ? 0.0f : along / span;
    return keys[previous].radians + blend * (keys[next].radians - keys[previous].radians);
}

inline BodyPlace PlaceBody(float angle)
{
    const float sinAngle = ClientSin(angle);
    const float cosAngle = ClientCos(angle);
    const float sinBearing = ClientSin(kQuarterTurn);
    const float cosBearing = ClientCos(kQuarterTurn);
    const float rawX = cosBearing * sinAngle;
    const float rawY = sinBearing * sinAngle;
    const float rawZ = cosAngle;
    const float length = std::sqrt(rawX * rawX + rawY * rawY + rawZ * rawZ);
    const float scale = length > 0.0f ? kBodyRadius / length : 0.0f;
    BodyPlace placed;
    placed.xyz[0] = rawX * scale;
    placed.xyz[1] = rawY * scale;
    placed.xyz[2] = rawZ * scale;
    return placed;
}

inline void CopyUnit(const BodyPlace& placed, float out[3])
{
    const float length = std::sqrt(placed.xyz[0] * placed.xyz[0] + placed.xyz[1] * placed.xyz[1] +
                                   placed.xyz[2] * placed.xyz[2]);
    const float scale = length > 0.0f ? 1.0f / length : 0.0f;
    out[0] = placed.xyz[0] * scale;
    out[1] = placed.xyz[1] * scale;
    out[2] = placed.xyz[2] * scale;
}

inline CycleSample EvaluateCycle(float dayFraction)
{
    const float folded = FoldDay(dayFraction);
    const BodyPlace sun = PlaceBody(LerpArc(kSunArcKeys, kSunArcCount, folded));
    const BodyPlace moonBody = PlaceBody(LerpArc(kMoonArcKeys, kMoonArcCount, folded));
    const bool sunActive = folded >= kActiveSunBegin && folded <= kActiveSunEnd;
    CycleSample taken;
    taken.sunZ = sun.xyz[2];
    taken.moonZ = moonBody.xyz[2];
    CopyUnit(sunActive ? sun : moonBody, taken.toLight);
    taken.moon = !sunActive;
    return taken;
}

}
