#include "shadow_aim.h"

#include <cmath>
#include <cstring>

bool ShadowAimDirection(const float client[3], const float toLight[3], bool enabled, float out[3])
{
    if (out == nullptr)
        return false;
    const bool finite = toLight != nullptr && std::isfinite(toLight[0]) && std::isfinite(toLight[1]) &&
                        std::isfinite(toLight[2]);
    float length = 0.0f;
    if (finite)
        length = std::sqrt(toLight[0] * toLight[0] + toLight[1] * toLight[1] + toLight[2] * toLight[2]);
    const bool aim = enabled && finite && length >= kShadowAimMinLength;
    if (!aim)
    {
        if (client != nullptr)
            std::memcpy(out, client, sizeof(float) * 3);
        else
        {
            out[0] = 0.0f;
            out[1] = 0.0f;
            out[2] = 0.0f;
        }
        return false;
    }
    out[0] = -toLight[0];
    out[1] = -toLight[1];
    out[2] = -toLight[2];
    return true;
}
