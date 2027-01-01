#include "firmament.h"

#include <cmath>

constexpr double kFirmamentLapMinutes = 192.0;
constexpr double kFirmamentSunriseMinute = 371.0;
constexpr double kFirmamentMinutesPerDay = 1440.0;
constexpr double kFirmamentOverrideMinutes = 30.0;
constexpr double kPi = 3.14159265358979323846;

int DaysInMonth(int year, int month)
{
    static const int kDays[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (month == 2)
    {
        const bool leap = year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
        return leap ? 29 : 28;
    }
    return kDays[month - 1];
}

int DaysFromCivil(int year, int month, int day)
{
    year -= month <= 2;
    const int era = (year >= 0 ? year : year - 399) / 400;
    const unsigned yoe = static_cast<unsigned>(year - era * 400);
    const unsigned shifted = static_cast<unsigned>(month > 2 ? month - 3 : month + 9);
    const unsigned doy = (153u * shifted + 2u) / 5u + static_cast<unsigned>(day) - 1u;
    const unsigned doe = yoe * 365u + yoe / 4u - yoe / 100u + doy;
    return era * 146097 + static_cast<int>(doe) - 719468;
}

int DayIndex(const FirmamentDate& date)
{
    const int year = 2000 + date.year;
    const int month = date.month + 1;
    const int day = date.day + 1;
    return DaysFromCivil(year, month, day) - DaysFromCivil(2000, 1, 1);
}

bool FirmamentDateUsable(const FirmamentDate& date)
{
    if (date.year < 0 || date.year > 31 || date.month < 0 || date.month > 11 || date.day < 0 || date.day > 30)
        return false;
    if (date.hour < 0 || date.hour > 23 || date.minute < 0 || date.minute > 59)
        return false;
    return date.day + 1 <= DaysInMonth(2000 + date.year, date.month + 1);
}

float FirmamentElapsedMinutes(std::uint32_t tick, std::uint32_t stamp, float speed, float base, bool started)
{
    if (!started)
        return base;
    const std::int32_t delta = static_cast<std::int32_t>(tick - stamp);
    float span = static_cast<float>(delta);
    if (delta < 0)
        span += 4294967296.0f;
    return span * 0.001f * speed + base;
}

static double WrapFirmamentRaw(double raw)
{
    if (!(raw > kFirmamentMinutesPerDay))
        return raw;
    double wrapped = std::fmod(raw, kFirmamentMinutesPerDay);
    if (wrapped == 0.0)
        return kFirmamentMinutesPerDay;
    if (wrapped < 0.0)
        wrapped += kFirmamentMinutesPerDay;
    return wrapped;
}

bool FirmamentChooseMinute(float rawMinutes, float publishedFraction, double& minuteOfDay)
{
    if (!std::isfinite(rawMinutes) || !std::isfinite(publishedFraction))
        return false;
    double published = publishedFraction;
    if (published < 0.0)
        published = 0.0;
    if (published > 1.0)
        published = 1.0;
    const double publishedMinutes = published * kFirmamentMinutesPerDay;
    const double raw = rawMinutes;
    if (std::fabs(WrapFirmamentRaw(raw) - publishedMinutes) > kFirmamentOverrideMinutes)
        minuteOfDay = publishedMinutes;
    else
        minuteOfDay = raw;
    return true;
}

bool FirmamentMinutes(const FirmamentDate& date, double minuteOfDay, double& minutes)
{
    if (!FirmamentDateUsable(date) || !std::isfinite(minuteOfDay))
        return false;
    minutes = static_cast<double>(DayIndex(date)) * kFirmamentMinutesPerDay + minuteOfDay;
    return true;
}

bool TurnFirmamentOffset(float x, float y, double minutes, float& outX, float& outY)
{
    if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(minutes))
        return false;
    const double radius = std::sqrt(static_cast<double>(x) * x + static_cast<double>(y) * y);
    if (!std::isfinite(radius))
        return false;
    double lap = (minutes - kFirmamentSunriseMinute) / kFirmamentLapMinutes;
    lap = std::fmod(lap, 1.0);
    if (lap < 0.0)
        lap += 1.0;
    const double bearing = lap * (2.0 * kPi) + kPi * 0.5;
    const float turnedX = static_cast<float>(radius * std::cos(bearing));
    const float turnedY = static_cast<float>(-radius * std::sin(bearing));
    if (!std::isfinite(turnedX) || !std::isfinite(turnedY))
        return false;
    outX = turnedX;
    outY = turnedY;
    return true;
}
