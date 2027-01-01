#pragma once

#include "config.h"
#include "night_mode.h"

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
    uint32_t ambient = 0;
    uint32_t direct = 0;
    OutdoorAmbience(OutdoorFill::ClientPlusSky, 0xFF010203u, 0x00040302u, sky, ambient, direct);
    Check(ambient == 0xFF56ACBEu && direct == 0x00264768u,
          "FGI Sky pair adds Sky smog onto ambient and Sky middle onto direct");
    OutdoorAmbience(OutdoorFill::ScaledNightPlusSky, 0xFF804020u, 0x00FFFFFFu, sky, ambient, direct);
    Check(ambient == 0xFF88C4C8u && direct == 0x00486A8Cu,
          "night keeps 0.40 ambient and 0.15 direct, then adds the sky pair");
    OutdoorAmbience(OutdoorFill::Client, 0xFF804020u, 0x00FFFFFFu, sky, ambient, direct);
    Check(ambient == 0xFF804020u && direct == 0x00FFFFFFu, "the client fill does not add the sky pair");
    OutdoorAmbience(OutdoorFill::ScaledNight, 0xFF804020u, 0x00FFFFFFu, sky, ambient, direct);
    Check(ambient == 0xFF331A0Du && direct == 0x00262626u, "night scales do not add the sky pair");
    Check(ContributeSkyColour(0xAB010203u, 0xFF000001u) == 0xAB010204u, "the added sky keeps the base alpha");
    Check(ContributeSkyColour(0xEEF0F0F0u, 0x00101020u) == 0xEEFFFFFFu, "an added channel stops at 255");
    Check(FgiSkyPairUsable(sky, kFgiSkyBandCount), "Sky smog and Sky middle carry the pair");
    uint32_t blackSmog[kFgiSkyBandCount];
    for (int i = 0; i < kFgiSkyBandCount; ++i)
        blackSmog[i] = sky[i];
    blackSmog[kFgiSkyAmbientBand] = 0xFF000000u;
    Check(!FgiSkyPairUsable(blackSmog, kFgiSkyBandCount), "a black Sky smog skips the pair");
    uint32_t blackMiddle[kFgiSkyBandCount];
    for (int i = 0; i < kFgiSkyBandCount; ++i)
        blackMiddle[i] = sky[i];
    blackMiddle[kFgiSkyDirectBand] = 0u;
    Check(!FgiSkyPairUsable(blackMiddle, kFgiSkyBandCount), "a black Sky middle skips the pair");
    Check(!FgiSkyPairUsable(nullptr, kFgiSkyBandCount), "missing sky bands skip the pair");
    Check(!FgiSkyPairUsable(sky, kFgiSkyBandCount - 1), "a short sky list skips the pair");

    Check(ChooseOutdoorFill(false, true, true, true) == OutdoorFill::ScaledNightPlusSky,
          "FGI Sky pair adds onto the night scales");
    Check(ChooseOutdoorFill(false, true, false, true) == OutdoorFill::ClientPlusSky,
          "FGI Sky pair adds onto the client colours while night is off");
    Check(ChooseOutdoorFill(false, false, true, true) == OutdoorFill::ScaledNight,
          "night scales run when FGI Sky pair is off");
    Check(ChooseOutdoorFill(false, false, false, true) == OutdoorFill::Client,
          "the client colours stay when the pair and the night fill are off");
    Check(ChooseOutdoorFill(true, true, true, true) == OutdoorFill::Client, "indoors keeps the client colours");
    Check(ChooseOutdoorFill(false, true, true, false) == OutdoorFill::ScaledNight,
          "a black band at night keeps the scaled fill");
    Check(ChooseOutdoorFill(false, true, false, false) == OutdoorFill::Client,
          "a black band in the day keeps the client colours");
    Check(FgiSkyPairScale(1.0f, 1.0f) == 1.0f, "intensity 1 and a band scale of 1 keep the whole band");
    Check(FgiSkyPairScale(2.0f, 0.5f) == 1.0f, "intensity and the band scale multiply");
    Check(FgiSkyPairScale(0.0f, 4.0f) == 0.0f, "intensity 0 adds none of the band");
    OutdoorAmbience(OutdoorFill::ClientPlusSky, 0xFF010203u, 0x00040302u, sky, ambient, direct,
                    FgiSkyPairScale(2.0f, 0.5f), FgiSkyPairScale(2.0f, 0.5f));
    Check(ambient == 0xFF56ACBEu && direct == 0x00264768u, "a scale of 1 matches the full-band pair");
    OutdoorAmbience(OutdoorFill::ClientPlusSky, 0xFF010203u, 0x00040302u, sky, ambient, direct, 0.5f, 0.0f);
    Check(ambient == 0xFF2C5761u && direct == 0x00040302u, "half Sky smog adds onto ambient and direct stays");
    Check(Config().fgiSkyPair, "FGI Sky pair defaults on");
    Check(Config().fgiSkyPairIntensity == 1.0f, "FGI Sky intensity defaults to 1");
    Check(Config().fgiSkyPairAmbient == 1.0f, "FGI Sky ambient defaults to 1");
    Check(Config().fgiSkyPairDirect == 1.0f, "FGI Sky direct defaults to 1");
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
    Check(shipped.find("FgiSkyPairIntensity=1") != std::string::npos, "the shipped ini documents intensity 1");
    Check(shipped.find("FgiSkyPairAmbient=1") != std::string::npos, "the shipped ini documents ambient 1");
    Check(shipped.find("FgiSkyPairDirect=1") != std::string::npos, "the shipped ini documents direct 1");
    WritePrivateProfileStringW(L"CoAVolFog", L"FgiSkyPairIntensity", L"0", ini.c_str());
    store.Load(NarrowPath(ini));
    Check(store.Get().fgiSkyPairIntensity == 0.0f, "FgiSkyPairIntensity=0 loads off the addition");
    WritePrivateProfileStringW(L"CoAVolFog", L"FgiSkyPairIntensity", L"5", ini.c_str());
    store.Load(NarrowPath(ini));
    Check(store.Get().fgiSkyPairIntensity == 4.0f, "FgiSkyPairIntensity=5 clamps to 4");
    WritePrivateProfileStringW(L"CoAVolFog", L"FgiSkyPairIntensity", nullptr, ini.c_str());
    store.Load(NarrowPath(ini));
    Check(store.Get().fgiSkyPairIntensity == 1.0f, "an absent FgiSkyPairIntensity stays at 1");
    WritePrivateProfileStringW(L"CoAVolFog", L"FgiSkyPairAmbient", L"0.25", ini.c_str());
    store.Load(NarrowPath(ini));
    Check(store.Get().fgiSkyPairAmbient == 0.25f, "FgiSkyPairAmbient loads its scale");
    WritePrivateProfileStringW(L"CoAVolFog", L"FgiSkyPairDirect", L"2", ini.c_str());
    store.Load(NarrowPath(ini));
    Check(store.Get().fgiSkyPairDirect == 2.0f && store.Get().fgiSkyPairAmbient == 0.25f,
          "FgiSkyPairDirect loads without clearing ambient");
}
