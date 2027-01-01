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

    const uint32_t sky[kFgiSkyBandCount] = {0x00111111u, 0xFF224466u, 0x00333333u,
                                            0x00444444u, 0x0055AABBu, 0x00666666u};
    uint32_t ambient = 1;
    uint32_t direct = 1;
    Check(FgiSkyPair(sky, kFgiSkyBandCount, ambient, direct) && ambient == 0x0055AABBu && direct == 0xFF224466u,
          "FGI Sky pair writes Sky smog as ambient and Sky middle as direct");
    uint32_t blackSmog[kFgiSkyBandCount];
    for (int i = 0; i < kFgiSkyBandCount; ++i)
        blackSmog[i] = sky[i];
    blackSmog[kFgiSkyAmbientBand] = 0xFF000000u;
    Check(!FgiSkyPair(blackSmog, kFgiSkyBandCount, ambient, direct) && ambient == 0x0055AABBu &&
              direct == 0xFF224466u,
          "a black Sky smog leaves the previous pair alone");
    uint32_t blackMiddle[kFgiSkyBandCount];
    for (int i = 0; i < kFgiSkyBandCount; ++i)
        blackMiddle[i] = sky[i];
    blackMiddle[kFgiSkyDirectBand] = 0u;
    Check(!FgiSkyPair(blackMiddle, kFgiSkyBandCount, ambient, direct), "a black Sky middle keeps the scaled fill");
    Check(!FgiSkyPair(nullptr, kFgiSkyBandCount, ambient, direct), "missing sky bands keep the scaled fill");
    Check(!FgiSkyPair(sky, kFgiSkyBandCount - 1, ambient, direct), "a short sky list keeps the scaled fill");

    Check(ChooseOutdoorFill(false, true, true, true) == OutdoorFill::SkyPair,
          "FGI Sky pair wins over the night scales");
    Check(ChooseOutdoorFill(false, true, false, true) == OutdoorFill::SkyPair, "FGI Sky pair runs while night is off");
    Check(ChooseOutdoorFill(false, false, true, true) == OutdoorFill::ScaledNight,
          "night scales run when FGI Sky pair is off");
    Check(ChooseOutdoorFill(false, false, false, true) == OutdoorFill::Client,
          "the client colours stay when the pair and the night fill are off");
    Check(ChooseOutdoorFill(true, true, true, true) == OutdoorFill::Client, "indoors keeps the client colours");
    Check(ChooseOutdoorFill(false, true, true, false) == OutdoorFill::ScaledNight,
          "a black band at night keeps the scaled fill");
    Check(ChooseOutdoorFill(false, true, false, false) == OutdoorFill::Client,
          "a black band in the day keeps the client colours");
    Check(Config().fgiSkyPair, "FGI Sky pair defaults on");
    Check(shipped.find("FgiSkyPair=1") != std::string::npos, "the shipped ini documents FgiSkyPair=1");
    WritePrivateProfileStringW(L"CoAVolFog", L"FgiSkyPair", L"0", ini.c_str());
    store.Load(NarrowPath(ini));
    Check(!store.Get().fgiSkyPair, "FgiSkyPair=0 loads off");
    WritePrivateProfileStringW(L"CoAVolFog", L"FgiSkyPair", L"2", ini.c_str());
    store.Load(NarrowPath(ini));
    Check(store.Get().fgiSkyPair, "FgiSkyPair=2 clamps on");
    WritePrivateProfileStringW(L"CoAVolFog", L"FgiSkyPair", nullptr, ini.c_str());
    store.Load(NarrowPath(ini));
    Check(store.Get().fgiSkyPair, "an absent FgiSkyPair key stays on");
}
