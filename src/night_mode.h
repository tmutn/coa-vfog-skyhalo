#pragma once

#include <cmath>
#include <cstdint>

constexpr float kNightAmbientScale = 0.40f;
constexpr float kNightDirectScale = 0.15f;
constexpr int kFgiSkyBandCount = 6;
constexpr int kFgiSkyAmbientBand = 4;
constexpr int kFgiSkyDirectBand = 1;

inline bool BodiesBelowGround(float sunZ, float moonZ)
{
    return std::isfinite(sunZ) && std::isfinite(moonZ) && sunZ < 0.0f && moonZ < 0.0f;
}

inline bool NightFillOn(bool enabled, bool forced, bool below, bool indoors)
{
    return enabled && (below || forced) && !indoors;
}

enum class NightFillChoice
{
    Automatic = 0,
    On = 1,
    Off = 2
};

inline NightFillChoice NightFillChoiceFrom(bool nightMode, bool forceNightMode)
{
    if (!nightMode)
        return NightFillChoice::Off;
    if (forceNightMode)
        return NightFillChoice::On;
    return NightFillChoice::Automatic;
}

inline void ApplyNightFillChoice(NightFillChoice choice, bool& nightMode, bool& forceNightMode)
{
    nightMode = choice != NightFillChoice::Off;
    forceNightMode = choice == NightFillChoice::On;
}

inline int ScaleNightChannel(int value, float scale)
{
    const int scaled = static_cast<int>(std::lround(value * scale));
    if (scaled < 0)
        return 0;
    if (scaled > 255)
        return 255;
    return scaled;
}

inline uint32_t ScaleNightColour(uint32_t argb, float scale)
{
    const uint32_t alpha = argb & 0xFF000000u;
    const int red = ScaleNightChannel(static_cast<int>((argb >> 16) & 0xFF), scale);
    const int green = ScaleNightChannel(static_cast<int>((argb >> 8) & 0xFF), scale);
    const int blue = ScaleNightChannel(static_cast<int>(argb & 0xFF), scale);
    return alpha | (static_cast<uint32_t>(red) << 16) | (static_cast<uint32_t>(green) << 8) |
           static_cast<uint32_t>(blue);
}

inline bool FgiSkyBandCarriesLight(uint32_t argb)
{
    return (argb & 0x00FFFFFFu) != 0u;
}

inline bool FgiSkyPair(const uint32_t* sky, int count, uint32_t& ambient, uint32_t& direct)
{
    if (sky == nullptr || count < kFgiSkyBandCount)
        return false;
    const uint32_t low = sky[kFgiSkyAmbientBand];
    const uint32_t high = sky[kFgiSkyDirectBand];
    if (!FgiSkyBandCarriesLight(low) || !FgiSkyBandCarriesLight(high))
        return false;
    ambient = low;
    direct = high;
    return true;
}

enum class OutdoorFill
{
    Client = 0,
    ScaledNight = 1,
    SkyPair = 2
};

inline OutdoorFill ChooseOutdoorFill(bool indoors, bool fgiSkyPair, bool nightFill, bool skyPairUsable)
{
    if (indoors)
        return OutdoorFill::Client;
    if (fgiSkyPair && skyPairUsable)
        return OutdoorFill::SkyPair;
    if (nightFill)
        return OutdoorFill::ScaledNight;
    return OutdoorFill::Client;
}
