#include "world_clock.h"

#include "engine.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

static_assert(kClockSkyBands == kSkyColorCount, "sky chips match the client bands");
static_assert(kNotedWmoGroups >= 1, "the interior line can name a group");

namespace
{
float WrapDelta(float later, float earlier)
{
    float delta = later - earlier;
    if (delta > 0.5f)
        delta -= 1.0f;
    if (delta < -0.5f)
        delta += 1.0f;
    return delta < 0.0f ? -delta : delta;
}

int Percent(float unit)
{
    const float clamped = std::isfinite(unit) ? std::clamp(unit, 0.0f, 1.0f) : 0.0f;
    return static_cast<int>(std::lround(clamped * 100.0f));
}

CycleTracker g_tracker;
WorldClockStatus g_status;
}

float DayWindowProgress(float fraction, float dayStart, float dayEnd, bool* night)
{
    const float along = std::isfinite(fraction) ? std::clamp(fraction, 0.0f, 1.0f) : 0.0f;
    const bool window = std::isfinite(dayStart) && std::isfinite(dayEnd) && dayEnd > dayStart;
    if (!window)
    {
        *night = true;
        return along;
    }
    if (along >= dayStart && along <= dayEnd)
    {
        *night = false;
        return std::clamp((along - dayStart) / (dayEnd - dayStart), 0.0f, 1.0f);
    }
    *night = true;
    const float span = (1.0f - dayEnd) + dayStart;
    if (!(span > 0.0f))
        return 0.0f;
    const float nightAlong = along > dayEnd ? along - dayEnd : (1.0f - dayEnd) + along;
    return std::clamp(nightAlong / span, 0.0f, 1.0f);
}

CycleReading AdvanceCycle(CycleTracker& tracker, const CycleSample& sample)
{
    bool night = false;
    CycleReading reading;
    reading.progress = DayWindowProgress(sample.fraction, sample.dayStart, sample.dayEnd, &night);
    reading.kind = night ? CycleKind::Night : CycleKind::Day;
    if (!std::isfinite(sample.fraction))
        return reading;
    if (!tracker.started)
    {
        tracker.started = true;
        tracker.fractionStillSince = sample.milliseconds;
        tracker.stillFraction = sample.fraction;
        tracker.coloursStillSince = sample.milliseconds;
        tracker.ambient = sample.ambient;
        tracker.direct = sample.direct;
        tracker.sun = sample.sun;
        tracker.fractionAtColours = sample.fraction;
        tracker.fractionMoved = false;
        return reading;
    }
    if (WrapDelta(sample.fraction, tracker.stillFraction) > kCycleFractionMove)
    {
        tracker.fractionStillSince = sample.milliseconds;
        tracker.stillFraction = sample.fraction;
    }
    const bool sameColours =
        sample.ambient == tracker.ambient && sample.direct == tracker.direct && sample.sun == tracker.sun;
    if (!sameColours)
    {
        tracker.coloursStillSince = sample.milliseconds;
        tracker.ambient = sample.ambient;
        tracker.direct = sample.direct;
        tracker.sun = sample.sun;
        tracker.fractionAtColours = sample.fraction;
        tracker.fractionMoved = false;
    }
    else if (WrapDelta(sample.fraction, tracker.fractionAtColours) > kCycleFractionMove)
        tracker.fractionMoved = true;

    const uint32_t still = sample.milliseconds - tracker.fractionStillSince;
    const uint32_t colours = sample.milliseconds - tracker.coloursStillSince;
    const bool stopped = still >= kCycleStoppedMs;
    const uint32_t fixedNeed = sample.interior ? kCycleStoppedMs : kCycleFixedLightMs;
    const bool fixed = tracker.fractionMoved && colours >= fixedNeed;
    if (stopped || fixed)
        reading.kind = CycleKind::Static;
    return reading;
}

void FormatWorldClock(const WorldClockStatus& status, WorldClockText& text)
{
    if (!status.valid)
    {
        std::snprintf(text.time, sizeof text.time, "Time: waiting");
        std::snprintf(text.storm, sizeof text.storm, "Storm: waiting");
        std::snprintf(text.interior, sizeof text.interior, "Interior: waiting");
        return;
    }
    if (status.kind == CycleKind::Static)
        std::snprintf(text.time, sizeof text.time, "Time: Static");
    else
    {
        const char* name = status.kind == CycleKind::Night ? "Night" : "Day";
        std::snprintf(text.time, sizeof text.time, "Time: %s, %d%%", name, Percent(status.progress));
    }
    const int storm = Percent(status.storm);
    if (storm <= 0)
        std::snprintf(text.storm, sizeof text.storm, "Storm: clear");
    else
        std::snprintf(text.storm, sizeof text.storm, "Storm: %d%%", storm);
    if (!status.interior)
    {
        std::snprintf(text.interior, sizeof text.interior, "Interior: outside");
        return;
    }
    const int blend = Percent(status.interiorBlend);
    const uint32_t count = status.wmoGroupCount < kNotedWmoGroups ? status.wmoGroupCount : kNotedWmoGroups;
    if (count == 0)
    {
        std::snprintf(text.interior, sizeof text.interior, "Interior: %d%%", blend);
        return;
    }
    char list[80] = {};
    size_t used = 0;
    for (uint32_t i = 0; i < count; ++i)
    {
        const int wrote =
            std::snprintf(list + used, sizeof list - used, "%s%u", i == 0 ? "" : ", ", status.wmoGroup[i]);
        if (wrote < 0 || static_cast<size_t>(wrote) >= sizeof list - used)
            break;
        used += static_cast<size_t>(wrote);
    }
    const char* label = count == 1 ? "group" : "groups";
    std::snprintf(text.interior, sizeof text.interior, "Interior: %d%%, %s %s", blend, label, list);
}

void NoteWorldClock(const CycleSample& sample, float storm, const uint32_t sky[kClockSkyBands], float interiorBlend,
                    const uint32_t* groups, uint32_t groupCount)
{
    if (!std::isfinite(sample.fraction) || !std::isfinite(sample.dayStart) || !std::isfinite(sample.dayEnd) ||
        sky == nullptr)
        return;
    const CycleReading reading = AdvanceCycle(g_tracker, sample);
    WorldClockStatus status;
    status.valid = true;
    status.kind = reading.kind;
    status.progress = reading.progress;
    status.storm = std::isfinite(storm) ? std::clamp(storm, 0.0f, 1.0f) : 0.0f;
    std::memcpy(status.sky, sky, sizeof status.sky);
    status.interior = sample.interior;
    status.interiorBlend = std::isfinite(interiorBlend) ? std::clamp(interiorBlend, 0.0f, 1.0f) : 0.0f;
    if (sample.interior && groups != nullptr)
    {
        const uint32_t count = groupCount < kNotedWmoGroups ? groupCount : kNotedWmoGroups;
        for (uint32_t i = 0; i < count; ++i)
            status.wmoGroup[i] = groups[i];
        status.wmoGroupCount = count;
    }
    g_status = status;
}

WorldClockStatus LastWorldClock()
{
    return g_status;
}
