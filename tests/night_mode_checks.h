#pragma once

#include "config.h"
#include "night_mode.h"

#include <cmath>
#include <limits>
#include <string>

namespace
{
bool WeightClose(float value, float goal)
{
    return std::fabs(value - goal) <= 0.0001f;
}
}

void CheckNightMode(const std::wstring& outDir, const std::wstring& shippedIni)
{
    Check(!BodiesBelowGround(0.2f, -0.4f), "one body above the ground keeps the day");
    Check(!BodiesBelowGround(0.0f, -0.4f), "a body on the horizon plane is not under the ground");
    Check(BodiesBelowGround(-0.05f, -1.0f), "both bodies under the ground are night");
    const float missing = std::numeric_limits<float>::quiet_NaN();
    Check(!BodiesBelowGround(missing, -1.0f), "a missing elevation is not night");
    Check(ScaleNightColour(0xFF804020u, kNightAmbientScale) == 0xFF331A0Du,
          "night ambient keeps the hue and takes 0.40 of each channel");
    Check(ScaleNightColour(0x00FFFFFFu, kNightDirectScale) == 0x00262626u,
          "night direct keeps a clear alpha and takes 0.15 of each channel");
    Check(!Config().forceNightMode, "force night mode defaults off");

    const std::wstring ini = outDir + L"\\night-mode.ini";
    WritePrivateProfileStringW(L"CoAVolFog", L"ForceNightMode", L"1", ini.c_str());
    ConfigStore store;
    store.Load(NarrowPath(ini));
    Check(store.Get().forceNightMode, "ForceNightMode=1 loads on");
    WritePrivateProfileStringW(L"CoAVolFog", L"ForceNightMode", L"2", ini.c_str());
    store.Load(NarrowPath(ini));
    Check(store.Get().forceNightMode, "ForceNightMode=2 clamps on");
    WritePrivateProfileStringW(L"CoAVolFog", L"ForceNightMode", nullptr, ini.c_str());
    store.Load(NarrowPath(ini));
    Check(!store.Get().forceNightMode, "an absent ForceNightMode key stays off");
    const std::string shipped = ReadText(shippedIni);
    Check(shipped.find("ForceNightMode=0") != std::string::npos, "the shipped ini documents ForceNightMode=0");
    Check(Config().autoNight, "auto-night defaults on");
    WritePrivateProfileStringW(L"CoAVolFog", L"AutoNight", L"0", ini.c_str());
    store.Load(NarrowPath(ini));
    Check(!store.Get().autoNight, "AutoNight=0 loads off");
    WritePrivateProfileStringW(L"CoAVolFog", L"AutoNight", L"2", ini.c_str());
    store.Load(NarrowPath(ini));
    Check(store.Get().autoNight, "AutoNight=2 clamps on");
    WritePrivateProfileStringW(L"CoAVolFog", L"AutoNight", nullptr, ini.c_str());
    store.Load(NarrowPath(ini));
    Check(store.Get().autoNight, "an absent AutoNight key stays on");
    Check(shipped.find("AutoNight=1") != std::string::npos, "the shipped ini documents AutoNight=1");
    Check(NightWeight(2.083778f, -1.0f) == 0.0f && NightWeight(-1.0f, 2.083778f) == 0.0f,
          "the 10 degree band edge has no night weight");
    Check(NightWeight(0.0f, -1.0f) == 1.0f && NightWeight(-1.0f, 0.0f) == 1.0f,
          "a body on the horizon has a full night weight");
    Check(NightWeight(-1.0f, -1.0f) == 1.0f, "both bodies under the ground have a full night weight");
    Check(NightWeight(missing, -1.0f) == 0.0f, "a missing elevation has no night weight");
    Check(WeightClose(NightWeight(1.041889f, -1.0f), 0.5f), "the middle of the band is half weight");
    Check(ScaleNightColour(0xFF804020u, NightAmbientFactor(0.5f)) == 0xFF5A2D16u,
          "half weight ambient is 0xFF5A2D16");
    Check(ScaleNightColour(0xFF804020u, NightAmbientFactor(1.0f)) == 0xFF331A0Du,
          "full weight ambient stays 0xFF331A0D");
    Check(ScaleNightColour(0x00FFFFFFu, NightDirectFactor(1.0f)) == 0x00262626u,
          "full weight direct stays 0x00262626");
}
