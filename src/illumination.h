#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

constexpr int kIlluminationLampCap = 32;
constexpr int kIlluminationWinnerCount = 3;
constexpr int kIlluminationTextureWidth = 128;
constexpr float kIlluminationAdtYards = 533.33333f;
constexpr float kIlluminationChunkYards = kIlluminationAdtYards / 16.0f;
constexpr float kIlluminationMapOrigin = 32.0f * kIlluminationAdtYards;
constexpr float kIlluminationScaleClamp = 4.0f;
constexpr float kIlluminationDayFloor = 0.05f;
constexpr float kIlluminationDenomEpsilon = 1.0e-6f;

static_assert(kIlluminationLampCap * 3 <= kIlluminationTextureWidth,
              "each illumination lamp occupies three texels");

enum class IlluminationCapture : uint32_t
{
    Captured,
    UnsupportedClient,
    DamagedTable,
    TableChanged,
    ReadFault,
};

struct IlluminationLamp
{
    float position[3] = {};
    float colour[3] = {};
    float attenuation[3] = {};
};

struct IlluminationLampSet
{
    IlluminationLamp lamps[kIlluminationLampCap] = {};
    uint32_t count = 0;
    IlluminationCapture capture = IlluminationCapture::Captured;
};

inline const char* IlluminationCaptureName(IlluminationCapture capture)
{
    switch (capture)
    {
    case IlluminationCapture::Captured:
        return "captured";
    case IlluminationCapture::UnsupportedClient:
        return "client code differs from build 12340";
    case IlluminationCapture::DamagedTable:
        return "damaged light table";
    case IlluminationCapture::TableChanged:
        return "table changed during the walk";
    case IlluminationCapture::ReadFault:
        return "read fault";
    }
    return "unknown";
}

inline float IlluminationLuminance(const float colour[3])
{
    return 0.2126f * colour[0] + 0.7152f * colour[1] + 0.0722f * colour[2];
}

inline int IlluminationCell(float axis)
{
    return static_cast<int>(std::floor((kIlluminationMapOrigin - axis) / kIlluminationChunkYards));
}

inline float IlluminationCellCenter(int cell)
{
    return kIlluminationMapOrigin - (static_cast<float>(cell) + 0.5f) * kIlluminationChunkYards;
}

inline float IlluminationLampFactor(const float attenuation[3], float distance)
{
    if (attenuation[0] == 0.0f && attenuation[1] == 0.0f && attenuation[2] == 0.0f)
        return 1.0f;
    const float denom = attenuation[0] + attenuation[1] * distance + attenuation[2] * distance * distance;
    if (!(denom > kIlluminationDenomEpsilon))
        return 0.0f;
    return 1.0f / denom;
}

inline float IlluminationDistance(const float from[3], const float to[3])
{
    const float dx = from[0] - to[0];
    const float dy = from[1] - to[1];
    const float dz = from[2] - to[2];
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

inline void IlluminationWinners(const IlluminationLamp* lamps, int count, float centerX, float centerY,
                                int which[kIlluminationWinnerCount])
{
    float span[kIlluminationWinnerCount] = {};
    for (int slot = 0; slot < kIlluminationWinnerCount; ++slot)
        which[slot] = -1;
    const int used = std::min(std::max(count, 0), kIlluminationLampCap);
    for (int index = 0; index < used; ++index)
    {
        const float dx = lamps[index].position[0] - centerX;
        const float dy = lamps[index].position[1] - centerY;
        const float here = dx * dx + dy * dy;
        int slot = 0;
        while (slot < kIlluminationWinnerCount && which[slot] >= 0 && !(here < span[slot]))
            ++slot;
        if (slot == kIlluminationWinnerCount)
            continue;
        for (int shift = kIlluminationWinnerCount - 1; shift > slot; --shift)
        {
            which[shift] = which[shift - 1];
            span[shift] = span[shift - 1];
        }
        which[slot] = index;
        span[slot] = here;
    }
}

inline void IlluminationMissing(const IlluminationLamp* lamps, int count, const float world[3],
                                const int which[kIlluminationWinnerCount], float missing[3])
{
    float sum[3] = {};
    float kept[3] = {};
    const int used = std::min(std::max(count, 0), kIlluminationLampCap);
    for (int index = 0; index < used; ++index)
    {
        const float factor = IlluminationLampFactor(lamps[index].attenuation,
                                                    IlluminationDistance(lamps[index].position, world));
        const bool winner = which[0] == index || which[1] == index || which[2] == index;
        for (int channel = 0; channel < 3; ++channel)
        {
            const float term = lamps[index].colour[channel] * factor;
            sum[channel] += term;
            if (winner)
                kept[channel] += term;
        }
    }
    for (int channel = 0; channel < 3; ++channel)
        missing[channel] = std::max(sum[channel] - kept[channel], 0.0f);
}

inline float IlluminationDay(const float ambient[3], const float direct[3])
{
    const float day = IlluminationLuminance(ambient) + 0.5f * IlluminationLuminance(direct);
    return std::max(day, kIlluminationDayFloor);
}

inline void IlluminationScale(float strength, const float missing[3], float day, float scale[3])
{
    const float safeDay = std::max(day, kIlluminationDayFloor);
    const float used = std::max(strength, 0.0f);
    for (int channel = 0; channel < 3; ++channel)
    {
        const float ratio = used * std::max(missing[channel], 0.0f) / safeDay;
        scale[channel] = 1.0f + std::min(std::max(ratio, 0.0f), kIlluminationScaleClamp);
    }
}

namespace engine
{
bool CaptureIlluminationLamps(const float camera[3], IlluminationLampSet& out);
}
