#pragma once

#include "config.h"
#include "illumination.h"

#include <string>

namespace
{
IlluminationLamp IlluminationTestLamp(float x, float red, float green, float blue)
{
    IlluminationLamp lamp = {};
    lamp.position[0] = x;
    lamp.colour[0] = red;
    lamp.colour[1] = green;
    lamp.colour[2] = blue;
    return lamp;
}

bool IlluminationSame(const float* got, float red, float green, float blue)
{
    return got[0] == red && got[1] == green && got[2] == blue;
}
}

void CheckIllumination(const std::wstring& outDir, const std::wstring& shippedIni)
{
    Check(IlluminationCell(0.0f) == 512, "world axis 0 is illumination cell 512");
    const float pinned = IlluminationCellCenter(512);
    Check(IlluminationCell(pinned) == 512, "the centre of cell 512 lands back in cell 512");
    Check(IlluminationCell(pinned - kIlluminationChunkYards) == 513,
          "one chunk toward decreasing X is the next cell");
    Check(IlluminationCell(IlluminationCellCenter(0)) == 0, "the centre of cell 0 lands in cell 0");
    Check(IlluminationCell(IlluminationCellCenter(1)) == 1, "the next cell centre is cell 1");

    const float none[3] = {};
    Check(IlluminationLampFactor(none, 4.0f) == 1.0f, "an all-zero falloff keeps the full lamp");
    const float negative[3] = {0.0f, -1.0f, 0.0f};
    Check(IlluminationLampFactor(negative, 2.0f) == 0.0f, "a non-positive denominator contributes nothing");
    const float constant[3] = {2.0f, 0.0f, 0.0f};
    Check(IlluminationLampFactor(constant, 0.0f) == 0.5f, "a constant falloff is one over that term");

    IlluminationLamp four[4] = {
        IlluminationTestLamp(1.0f, 1.0f, 0.0f, 0.0f),
        IlluminationTestLamp(2.0f, 0.0f, 1.0f, 0.0f),
        IlluminationTestLamp(3.0f, 0.0f, 0.0f, 1.0f),
        IlluminationTestLamp(4.0f, 0.25f, 0.5f, 0.75f),
    };
    int which[kIlluminationWinnerCount] = {};
    IlluminationWinners(four, 4, 0.0f, 0.0f, which);
    Check(which[0] == 0 && which[1] == 1 && which[2] == 2, "the three horizontally closest lamps win");
    const float world[3] = {};
    float missing[3] = {};
    IlluminationMissing(four, 4, world, which, missing);
    Check(IlluminationSame(missing, 0.25f, 0.5f, 0.75f), "the residual is the lamp that lost the trio");

    IlluminationWinners(four, 3, 0.0f, 0.0f, which);
    IlluminationMissing(four, 3, world, which, missing);
    Check(IlluminationSame(missing, 0.0f, 0.0f, 0.0f), "three lamps leave no residual");

    four[3] = IlluminationTestLamp(3.0f, 0.25f, 0.5f, 0.75f);
    IlluminationWinners(four, 4, 0.0f, 0.0f, which);
    Check(which[0] == 0 && which[1] == 1 && which[2] == 2, "a tie keeps the earlier lamp");
    IlluminationMissing(four, 4, world, which, missing);
    Check(IlluminationSame(missing, 0.25f, 0.5f, 0.75f), "the later tied lamp is the residual");

    IlluminationLamp farther[4] = {
        IlluminationTestLamp(5.0f, 1.0f, 0.0f, 0.0f),
        IlluminationTestLamp(4.0f, 0.0f, 1.0f, 0.0f),
        IlluminationTestLamp(3.0f, 0.0f, 0.0f, 1.0f),
        IlluminationTestLamp(1.0f, 0.25f, 0.5f, 0.75f),
    };
    IlluminationWinners(farther, 4, 0.0f, 0.0f, which);
    Check(which[0] == 3 && which[1] == 2 && which[2] == 1, "a closer later lamp takes a winner slot");

    float scale[3] = {};
    const float huge[3] = {100.0f, 0.0f, 0.0f};
    IlluminationScale(0.0f, huge, 0.05f, scale);
    Check(IlluminationSame(scale, 1.0f, 1.0f, 1.0f), "strength 0 leaves the scale at 1");
    IlluminationScale(1.0f, huge, kIlluminationDayFloor, scale);
    Check(IlluminationSame(scale, 5.0f, 1.0f, 1.0f), "a huge missing over day clamps the ratio at 4");
    const float dark[3] = {};
    Check(IlluminationDay(dark, dark) == kIlluminationDayFloor, "a black ambient and direct use the day floor");

    Config history = {};
    Config edited = history;
    edited.illumination = true;
    edited.illuminationStrength = 0.0f;
    edited.illuminationView = 1;
    Check(SameFogSettings(history, edited), "illumination settings leave the fog history alone");
    Check(!SameLiveSettings(history, edited), "illumination settings count as live edits");

    const std::wstring ini = outDir + L"\\illumination.ini";
    ConfigStore store;
    store.Load(NarrowPath(ini));
    Check(!store.Get().illumination && store.Get().illuminationStrength == 1.0f && store.Get().illuminationView == 0,
          "absent illumination keys stay off, at strength 1, scene view");
    WritePrivateProfileStringW(L"CoAVolFog", L"Illumination", L"2", ini.c_str());
    WritePrivateProfileStringW(L"CoAVolFog", L"IlluminationStrength", L"9", ini.c_str());
    WritePrivateProfileStringW(L"CoAVolFog", L"IlluminationView", L"4", ini.c_str());
    store.Load(NarrowPath(ini));
    Check(store.Get().illumination && store.Get().illuminationStrength == 2.0f && store.Get().illuminationView == 1,
          "Illumination=2 clamps on, and strength and view clamp to their tops");
    WritePrivateProfileStringW(L"CoAVolFog", L"IlluminationStrength", L"-1", ini.c_str());
    WritePrivateProfileStringW(L"CoAVolFog", L"IlluminationView", L"-3", ini.c_str());
    store.Load(NarrowPath(ini));
    Check(store.Get().illuminationStrength == 0.0f && store.Get().illuminationView == 0,
          "strength and view clamp up to 0");

    const std::string shipped = ReadText(shippedIni);
    Check(shipped.find("Illumination=0") != std::string::npos, "the shipped ini documents Illumination=0");
    Check(shipped.find("IlluminationStrength=1") != std::string::npos,
          "the shipped ini documents IlluminationStrength=1");
    Check(shipped.find("IlluminationView=0") != std::string::npos, "the shipped ini documents IlluminationView=0");
}
