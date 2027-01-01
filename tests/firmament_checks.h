#pragma once

#include <cmath>
#include <limits>

namespace
{
bool FirmamentClose(double actual, double expected)
{
    return std::fabs(actual - expected) <= 0.001;
}

::FirmamentDate FirmamentOn(int year, int month, int day, int hour, int minute)
{
    ::FirmamentDate date;
    date.year = year;
    date.month = month;
    date.day = day;
    date.hour = hour;
    date.minute = minute;
    return date;
}

bool Turned(const ::FirmamentDate& date, double minuteOfDay, float x, float y, float& outX, float& outY,
            double& minutes)
{
    return ::FirmamentMinutes(date, minuteOfDay, minutes) && ::TurnFirmamentOffset(x, y, minutes, outX, outY);
}
}

void CheckFirmament()
{
    const double rise = 371.0;
    const ::FirmamentDate first = FirmamentOn(0, 0, 0, 6, 11);
    const ::FirmamentDate second = FirmamentOn(0, 0, 1, 6, 11);
    const ::FirmamentDate third = FirmamentOn(0, 0, 2, 6, 11);
    float eastX = 9.0f;
    float eastY = 9.0f;
    float westX = 9.0f;
    float westY = 9.0f;
    float againX = 9.0f;
    float againY = 9.0f;
    double minutes = 0.0;
    Check(Turned(first, rise, 3.0f, 4.0f, eastX, eastY, minutes) && FirmamentClose(minutes, 371.0) &&
              FirmamentClose(eastX, 0.0) && FirmamentClose(eastY, -5.0),
          "sunrise on 1 January 2000 is east and keeps the horizontal length");
    Check(Turned(second, rise, 3.0f, 4.0f, westX, westY, minutes) && FirmamentClose(westX, 0.0) &&
              FirmamentClose(westY, 5.0),
          "sunrise on the next day is west");
    Check(Turned(third, rise, 3.0f, 4.0f, againX, againY, minutes) && FirmamentClose(againX, eastX) &&
              FirmamentClose(againY, eastY),
          "sunrise two days later matches the reference day");

    float noonX = 0.0f;
    float noonY = 0.0f;
    float nextNoonX = 0.0f;
    float nextNoonY = 0.0f;
    float thirdNoonX = 0.0f;
    float thirdNoonY = 0.0f;
    const ::FirmamentDate noon = FirmamentOn(0, 0, 0, 12, 0);
    Check(Turned(noon, 720.0, 8.0f, 8.0f, noonX, noonY, minutes) &&
              Turned(FirmamentOn(0, 0, 1, 12, 0), 720.0, 8.0f, 8.0f, nextNoonX, nextNoonY, minutes) &&
              Turned(FirmamentOn(0, 0, 2, 12, 0), 720.0, 8.0f, 8.0f, thirdNoonX, thirdNoonY, minutes),
          "noon on three dates produces a turn");
    const double opposed = static_cast<double>(noonX) * nextNoonX + static_cast<double>(noonY) * nextNoonY;
    const double matched = static_cast<double>(noonX) * thirdNoonX + static_cast<double>(noonY) * thirdNoonY;
    Check(FirmamentClose(opposed, -128.0) && FirmamentClose(matched, 128.0),
          "the same minute is half a turn away the next day and matches the day after");

    float repeatX = 0.0f;
    float repeatY = 0.0f;
    Check(::TurnFirmamentOffset(eastX, eastY, 371.0, repeatX, repeatY) && FirmamentClose(repeatX, eastX) &&
              FirmamentClose(repeatY, eastY),
          "turning an already turned offset at the same minute stays put");

    float laterX = 0.0f;
    float laterY = 0.0f;
    Check(Turned(first, rise + 1440.0, 3.0f, 4.0f, laterX, laterY, minutes) && FirmamentClose(laterX, westX) &&
              FirmamentClose(laterY, westY),
          "one free-running day on the same civil date is half a turn");
    float lapX = 0.0f;
    float lapY = 0.0f;
    Check(Turned(first, rise + 192.0, 3.0f, 4.0f, lapX, lapY, minutes) && FirmamentClose(lapX, eastX) &&
              FirmamentClose(lapY, eastY),
          "one lap of 192 minutes returns to the same offset");

    double chosen = 0.0;
    const float noonFraction = 720.0f / 1440.0f;
    Check(::FirmamentChooseMinute(371.0f, noonFraction, chosen) && FirmamentClose(chosen, 720.0),
          "a published minute 12 hours away uses that minute");
    Check(::FirmamentChooseMinute(371.0f + 1440.0f, rise / 1440.0f, chosen) && FirmamentClose(chosen, 371.0 + 1440.0),
          "a published fraction that matches the wrapped minute keeps the free-running total");

    double counted = 0.0;
    Check(::FirmamentMinutes(FirmamentOn(0, 1, 28, 0, 0), 0.0, counted) && FirmamentClose(counted, 59.0 * 1440.0),
          "29 February 2000 is day 59");
    Check(::FirmamentMinutes(FirmamentOn(1, 0, 0, 0, 0), 0.0, counted) && FirmamentClose(counted, 366.0 * 1440.0),
          "1 January 2001 is day 366");

    const float quiet = std::numeric_limits<float>::quiet_NaN();
    float keptX = 4.0f;
    float keptY = 5.0f;
    Check(!::FirmamentDateUsable(FirmamentOn(-1, 0, 0, 0, 0)) &&
              !::FirmamentDateUsable(FirmamentOn(1, 1, 28, 0, 0)) &&
              !::FirmamentDateUsable(FirmamentOn(0, 0, 0, -1, 0)) &&
              ::FirmamentDateUsable(FirmamentOn(31, 0, 0, 0, 0)) &&
              !::FirmamentDateUsable(FirmamentOn(32, 0, 0, 0, 0)) && !::FirmamentMinutes(first, quiet, minutes) &&
              !::TurnFirmamentOffset(quiet, 1.0f, 371.0, keptX, keptY) && keptX == 4.0f && keptY == 5.0f,
          "an unset date, 29 February 2001, or a quiet value leaves the offset alone");
    Check(::FirmamentElapsedMinutes(50, 0, 2.0f, 10.0f, false) == 10.0f, "an unstepped clock keeps its base minute");
    Check(FirmamentClose(::FirmamentElapsedMinutes(1000, 0, 1.0f, 3.0f, true), 4.0),
          "one second at unit speed adds one minute");
    Check(::FirmamentElapsedMinutes(0, 1000, 1.0f, 0.0f, true) > 1000.0f,
          "a wrapped tick count stays a positive minute span");
}
