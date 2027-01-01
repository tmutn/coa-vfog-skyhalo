#pragma once

#include <cstdint>

struct FirmamentDate
{
    int minute = 0;
    int hour = 0;
    int day = 0;
    int month = 0;
    int year = 0;
};

bool FirmamentDateUsable(const FirmamentDate& date);
float FirmamentElapsedMinutes(std::uint32_t tick, std::uint32_t stamp, float speed, float base, bool started);
bool FirmamentChooseMinute(float rawMinutes, float publishedFraction, double& minuteOfDay);
bool FirmamentMinutes(const FirmamentDate& date, double minuteOfDay, double& minutes);
bool TurnFirmamentOffset(float x, float y, double minutes, float& outX, float& outY);
