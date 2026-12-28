#pragma once

#include "engine_lights.h"

#include <cstdint>

constexpr int kClockSkyBands = 6;
constexpr uint32_t kCycleStoppedMs = 4000;
constexpr uint32_t kCycleFixedLightMs = 90000;
constexpr float kCycleFractionMove = 1.0e-6f;

struct CycleSample
{
    uint32_t milliseconds = 0;
    float fraction = 0.0f;
    float dayStart = 0.0f;
    float dayEnd = 0.0f;
    uint32_t ambient = 0;
    uint32_t direct = 0;
    uint32_t sun = 0;
    bool interior = false;
};

enum class CycleKind
{
    Day,
    Night,
    Static,
};

struct CycleReading
{
    CycleKind kind = CycleKind::Day;
    float progress = 0.0f;
};

struct CycleTracker
{
    bool started = false;
    uint32_t fractionStillSince = 0;
    float stillFraction = 0.0f;
    uint32_t coloursStillSince = 0;
    uint32_t ambient = 0;
    uint32_t direct = 0;
    uint32_t sun = 0;
    float fractionAtColours = 0.0f;
    bool fractionMoved = false;
};

struct WorldClockStatus
{
    bool valid = false;
    CycleKind kind = CycleKind::Day;
    float progress = 0.0f;
    float storm = 0.0f;
    uint32_t sky[kClockSkyBands] = {};
    bool interior = false;
    float interiorBlend = 0.0f;
    uint32_t wmoGroupCount = 0;
    uint32_t wmoGroup[kNotedWmoGroups] = {};
};

struct WorldClockText
{
    char time[64] = {};
    char storm[32] = {};
    char interior[128] = {};
};

float DayWindowProgress(float fraction, float dayStart, float dayEnd, bool* night);
CycleReading AdvanceCycle(CycleTracker& tracker, const CycleSample& sample);
void FormatWorldClock(const WorldClockStatus& status, WorldClockText& text);

void NoteWorldClock(const CycleSample& sample, float storm, const uint32_t sky[kClockSkyBands], float interiorBlend,
                    const uint32_t* groups, uint32_t groupCount);
WorldClockStatus LastWorldClock();
