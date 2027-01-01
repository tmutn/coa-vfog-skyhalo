#pragma once

#include <cmath>
#include <cstdint>

constexpr float kNightAmbientScale = 0.40f;
constexpr float kNightDirectScale = 0.15f;
constexpr int kFgiSkyBandCount = 6;
static_assert(kFgiSkyBandCount == 6, "the pair reads six client sky bands");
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

inline bool FgiSkyPairUsable(const uint32_t* sky, int count)
{
    if (sky == nullptr || count < kFgiSkyBandCount)
        return false;
    return FgiSkyBandCarriesLight(sky[kFgiSkyAmbientBand]) && FgiSkyBandCarriesLight(sky[kFgiSkyDirectBand]);
}

inline int AddColourChannel(int base, int extra)
{
    const int sum = base + extra;
    if (sum < 0)
        return 0;
    if (sum > 255)
        return 255;
    return sum;
}

inline uint32_t ContributeSkyColour(uint32_t base, uint32_t sky)
{
    const uint32_t alpha = base & 0xFF000000u;
    const int red = AddColourChannel(static_cast<int>((base >> 16) & 0xFF), static_cast<int>((sky >> 16) & 0xFF));
    const int green = AddColourChannel(static_cast<int>((base >> 8) & 0xFF), static_cast<int>((sky >> 8) & 0xFF));
    const int blue = AddColourChannel(static_cast<int>(base & 0xFF), static_cast<int>(sky & 0xFF));
    return alpha | (static_cast<uint32_t>(red) << 16) | (static_cast<uint32_t>(green) << 8) |
           static_cast<uint32_t>(blue);
}

enum class OutdoorFill
{
    Client = 0,
    ScaledNight = 1,
    ClientPlusSky = 2,
    ScaledNightPlusSky = 3
};

inline OutdoorFill ChooseOutdoorFill(bool indoors, bool fgiSkyPair, bool nightFill, bool skyPairUsable)
{
    if (indoors)
        return OutdoorFill::Client;
    if (fgiSkyPair && skyPairUsable)
        return nightFill ? OutdoorFill::ScaledNightPlusSky : OutdoorFill::ClientPlusSky;
    if (nightFill)
        return OutdoorFill::ScaledNight;
    return OutdoorFill::Client;
}

inline float FgiSkyPairScale(float intensity, float bandScale)
{
    return intensity * bandScale;
}

inline void OutdoorAmbience(OutdoorFill fill, uint32_t originalAmbient, uint32_t originalDirect, const uint32_t* sky,
                            uint32_t& ambient, uint32_t& direct, float ambientScale = 1.0f, float directScale = 1.0f)
{
    ambient = originalAmbient;
    direct = originalDirect;
    if (fill == OutdoorFill::ScaledNight || fill == OutdoorFill::ScaledNightPlusSky)
    {
        ambient = ScaleNightColour(originalAmbient, kNightAmbientScale);
        direct = ScaleNightColour(originalDirect, kNightDirectScale);
    }
    if (sky != nullptr && (fill == OutdoorFill::ClientPlusSky || fill == OutdoorFill::ScaledNightPlusSky))
    {
        ambient = ContributeSkyColour(ambient, ScaleNightColour(sky[kFgiSkyAmbientBand], ambientScale));
        direct = ContributeSkyColour(direct, ScaleNightColour(sky[kFgiSkyDirectBand], directScale));
    }
}
