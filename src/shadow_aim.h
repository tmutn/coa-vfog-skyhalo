#pragma once

constexpr float kShadowAimMinLength = 1.0e-4f;

bool ShadowAimDirection(const float client[3], const float toLight[3], bool enabled, float out[3]);
