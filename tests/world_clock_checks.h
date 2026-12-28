#pragma once

#include "world_clock.h"

#include <cmath>
#include <cstring>

namespace
{
CycleSample ClockSample(uint32_t milliseconds, float fraction, bool interior)
{
    CycleSample sample;
    sample.milliseconds = milliseconds;
    sample.fraction = fraction;
    sample.dayStart = 0.25f;
    sample.dayEnd = 0.75f;
    sample.ambient = 0xFF404858u;
    sample.direct = 0xFFD0C0A0u;
    sample.sun = 0xFFFFE0B0u;
    sample.interior = interior;
    return sample;
}

bool ClockText(const WorldClockStatus& status, const char* time, const char* storm, const char* interior)
{
    WorldClockText text;
    FormatWorldClock(status, text);
    return std::strcmp(text.time, time) == 0 && std::strcmp(text.storm, storm) == 0 &&
           std::strcmp(text.interior, interior) == 0;
}
}

void CheckWorldClock()
{
    WorldClockStatus waiting;
    Check(ClockText(waiting, "Time: waiting", "Storm: waiting", "Interior: waiting"),
          "before the first world sample the time, storm, and interior lines wait");

    CycleTracker tracker;
    const CycleSample noon = ClockSample(0, 0.5f, false);
    const CycleReading first = AdvanceCycle(tracker, noon);
    Check(first.kind == CycleKind::Day && std::fabs(first.progress - 0.5f) < 0.0001f,
          "midday inside the day window reads Day at 50%");
    const CycleReading held = AdvanceCycle(tracker, ClockSample(kCycleStoppedMs - 1, 0.5f, false));
    Check(held.kind == CycleKind::Day, "a fraction held for just under four seconds still reads Day");
    const CycleReading stopped = AdvanceCycle(tracker, ClockSample(kCycleStoppedMs, 0.5f, false));
    Check(stopped.kind == CycleKind::Static, "a fraction held for four seconds reads Static");

    CycleTracker moving;
    AdvanceCycle(moving, ClockSample(0, 0.5f, false));
    const CycleReading crawled = AdvanceCycle(moving, ClockSample(kCycleStoppedMs, 0.51f, false));
    Check(crawled.kind == CycleKind::Day,
          "a moving outdoor clock with fixed colours still reads Day after four seconds");
    CycleSample later = ClockSample(kCycleFixedLightMs, 0.6f, false);
    const CycleReading fixed = AdvanceCycle(moving, later);
    Check(fixed.kind == CycleKind::Static,
          "outdoor colours that stay put for a minute and a half, while the clock moves, read Static");

    CycleTracker indoors;
    AdvanceCycle(indoors, ClockSample(0, 0.5f, true));
    const CycleReading inn = AdvanceCycle(indoors, ClockSample(kCycleStoppedMs, 0.51f, true));
    Check(inn.kind == CycleKind::Static, "fixed colours inside read Static after four seconds of a moving clock");

    CycleTracker changed;
    AdvanceCycle(changed, ClockSample(0, 0.5f, false));
    CycleSample shifted = ClockSample(80000, 0.6f, false);
    shifted.sun = 0xFFFFC080u;
    const CycleReading fresh = AdvanceCycle(changed, shifted);
    Check(fresh.kind == CycleKind::Day, "a sun colour that changes keeps the outdoor line on Day");
    CycleSample soon = ClockSample(80000 + kCycleStoppedMs, 0.62f, false);
    soon.sun = shifted.sun;
    Check(AdvanceCycle(changed, soon).kind == CycleKind::Day,
          "the fixed-light wait starts again when a colour changes");
    CycleSample settled = ClockSample(80000 + kCycleFixedLightMs, 0.7f, false);
    settled.sun = shifted.sun;
    Check(AdvanceCycle(changed, settled).kind == CycleKind::Static,
          "the same new colour, held while the clock moves, reads Static after the outdoor wait");

    CycleTracker wrapped;
    AdvanceCycle(wrapped, ClockSample(0, 0.999f, false));
    const CycleReading midnight = AdvanceCycle(wrapped, ClockSample(kCycleStoppedMs, 0.001f, false));
    Check(midnight.kind == CycleKind::Night && midnight.progress > 0.4f && midnight.progress < 0.6f,
          "a clock that crosses midnight keeps moving and reads Night");

    CycleTracker across;
    const uint32_t beforeWrap = 0u - 1000u;
    AdvanceCycle(across, ClockSample(beforeWrap, 0.4f, false));
    const CycleReading afterWrap = AdvanceCycle(across, ClockSample(kCycleStoppedMs - 1000u, 0.4f, false));
    Check(afterWrap.kind == CycleKind::Static, "four stopped seconds across the clock wrap read Static");

    bool night = false;
    const float dayStart = DayWindowProgress(0.25f, 0.25f, 0.75f, &night);
    const float dayEnd = DayWindowProgress(0.75f, 0.25f, 0.75f, &night);
    const bool dayEndIsDay = !night;
    const float nightStart = DayWindowProgress(0.76f, 0.25f, 0.75f, &night);
    Check(std::fabs(dayStart) < 0.0001f && dayEndIsDay && std::fabs(dayEnd - 1.0f) < 0.0001f && night &&
              std::fabs(nightStart - 0.02f) < 0.0001f,
          "day progress runs from the start of the day window to its end, then night wraps past midnight");

    WorldClockStatus day;
    day.valid = true;
    day.kind = CycleKind::Day;
    day.progress = 0.64f;
    day.storm = 0.0f;
    Check(ClockText(day, "Time: Day, 64%", "Storm: clear", "Interior: outside"),
          "a clear outdoor day reads Day, clear, and outside");
    WorldClockStatus storm;
    storm.valid = true;
    storm.kind = CycleKind::Night;
    storm.progress = 0.2f;
    storm.storm = 0.374f;
    storm.interior = true;
    storm.interiorBlend = 0.4f;
    storm.wmoGroupCount = 1;
    storm.wmoGroup[0] = 7;
    Check(ClockText(storm, "Time: Night, 20%", "Storm: 37%", "Interior: 40%, group 7"),
          "night, a storm weight, and one interior group format on one line each");
    storm.wmoGroupCount = 2;
    storm.wmoGroup[1] = 12;
    Check(ClockText(storm, "Time: Night, 20%", "Storm: 37%", "Interior: 40%, groups 7, 12"),
          "two interior groups are listed together");
    WorldClockStatus still;
    still.valid = true;
    still.kind = CycleKind::Static;
    still.storm = 1.0f;
    Check(ClockText(still, "Time: Static", "Storm: 100%", "Interior: outside"),
          "Static names no percent, and a full storm reads 100%");
}
