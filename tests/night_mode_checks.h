#pragma once

#include "config.h"
#include "night_mode.h"

#include <cmath>
#include <limits>
#include <string>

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
    Check(Config().nightMode, "night mode defaults on");
    Check(!NightFillOn(false, true, true, false), "night mode off keeps the client fill");
    Check(NightFillOn(true, true, false, false), "force darkens while the bodies are up");
    Check(!NightFillOn(true, true, true, true), "indoors keeps the client fill");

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
    Check(shipped.find("NightMode=1") != std::string::npos, "the shipped ini documents NightMode=1");
    WritePrivateProfileStringW(L"CoAVolFog", L"NightMode", L"0", ini.c_str());
    store.Load(NarrowPath(ini));
    Check(!store.Get().nightMode, "NightMode=0 loads off");
    WritePrivateProfileStringW(L"CoAVolFog", L"NightMode", nullptr, ini.c_str());
    store.Load(NarrowPath(ini));
    Check(store.Get().nightMode, "an absent NightMode key stays on");

    Check(NightFillChoiceFrom(true, false) == NightFillChoice::Automatic, "night on and force off is Automatic");
    Check(NightFillChoiceFrom(true, true) == NightFillChoice::On, "night on and force on is On");
    Check(NightFillChoiceFrom(false, true) == NightFillChoice::Off, "night off is Off even when force is on");
    bool night = false;
    bool force = true;
    ApplyNightFillChoice(NightFillChoice::Automatic, night, force);
    Check(night && !force, "Automatic stores night on and force off");
    ApplyNightFillChoice(NightFillChoice::On, night, force);
    Check(night && force, "On stores both on");
    ApplyNightFillChoice(NightFillChoice::Off, night, force);
    Check(!night && !force, "Off stores both clear");
}
