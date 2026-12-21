#include "vf_common.hlsli"

float4 cLocalLightControl : register(c53);
sampler2D sDepth : register(s0);
sampler2D sSceneBeforeFog : register(s3);
sampler2D sLampSpill : register(s5);
sampler2D sFileLights : register(s6);
sampler2D sLocalLights : register(s8);

static const float kSameSurfaceAbsoluteDepth = 0.5;
static const float kSameSurfaceRelativeDepth = 0.02;
static const float kFaceScale = 0.7;
static const float kFaceBias = 0.3;
static const float kHueMinPeak = 0.004;
static const float kShoulderStart = 0.75;
static const float kShoulderEnd = 0.95;
static const float kEmissivePeak = 0.55;
static const float kEmissiveSaturation = 0.45;

float4 LocalLightParameter(float index)
{
    float texel = (index + 0.5) / 64.0;
    return tex2Dlod(sLocalLights, float4(texel, texel, texel, -texel));
}

float4 FileLightParameter(float index)
{
    float texel = (index + 0.5) / 64.0;
    return tex2Dlod(sFileLights, float4(texel, texel, texel, -texel));
}

bool SpillInLinear()
{
    return cLocalLightControl.w > 0.5;
}

bool SameDepthClass(float depth, float tapDepth)
{
    return IsSky(depth) == IsSky(tapDepth) && BeyondFarClip(depth) == BeyondFarClip(tapDepth);
}

float ClampedDepth(float2 pixel)
{
    return SampleDepth(sDepth, clamp(pixel, ViewportOrigin() + 0.5, ViewportLastPixelCentre()));
}

float3 ViewPosition(float2 pixel, float raw)
{
    float2 clamped = clamp(pixel, ViewportOrigin() + 0.5, ViewportLastPixelCentre());
    return ViewRayAtUnitDepth(clamped) * LinearDepth(raw);
}

bool SameSurface(float centerRaw, float tapRaw)
{
    if (!SameDepthClass(centerRaw, tapRaw))
        return false;
    float centerZ = LinearDepth(centerRaw);
    float tapZ = LinearDepth(tapRaw);
    float nearZ = min(centerZ, tapZ);
    return abs(centerZ - tapZ) <= max(kSameSurfaceAbsoluteDepth, nearZ * kSameSurfaceRelativeDepth);
}

float3 SurfacePoint(float2 pixel, float raw, float2 neighborPixel, float neighborRaw)
{
    float3 center = ViewPosition(pixel, raw);
    return SameSurface(raw, neighborRaw) ? ViewPosition(neighborPixel, neighborRaw) : center;
}

float4 main(float2 copyPixel : VPOS) : COLOR0
{
    float2 sceneUv = (copyPixel + 0.5) / ViewportSize();
    float3 scene = tex2Dlod(sSceneBeforeFog, float4(sceneUv, 0, 0)).rgb;
    float4 kept = float4(scene, 1);
    float2 worldPixel = ViewportOrigin() + copyPixel + 0.5;
    float2 lowTexel = floor(FullPixelToLowResTexel(worldPixel));
    float raw = SampleDepth(sDepth, worldPixel);
    bool outside = any(lowTexel < 0) || any(lowTexel >= LowResSize());
    [branch]
    if (outside || IsSky(raw) || BeyondFarClip(raw))
        return kept;
    float centerRaw = SampleDepth(sDepth, LowResTexelToFullPixel(lowTexel));
    float viewZ = LinearDepth(raw);
    float centerZ = LinearDepth(centerRaw);
    float nearZ = min(viewZ, centerZ);
    bool aligned = SameDepthClass(raw, centerRaw) &&
                   abs(viewZ - centerZ) <= max(kSameSurfaceAbsoluteDepth, nearZ * kSameSurfaceRelativeDepth);
    [branch]
    if (!aligned)
        return kept;
    float4 spill = tex2Dlod(sLampSpill, float4((lowTexel + 0.5) * LowResTexelSize(), 0, 0));
    [branch]
    if (all(spill.rgb == 0))
        return kept;

    float3 left = SurfacePoint(worldPixel, raw, worldPixel + float2(-1, 0), ClampedDepth(worldPixel + float2(-1, 0)));
    float3 right = SurfacePoint(worldPixel, raw, worldPixel + float2(1, 0), ClampedDepth(worldPixel + float2(1, 0)));
    float3 up = SurfacePoint(worldPixel, raw, worldPixel + float2(0, -1), ClampedDepth(worldPixel + float2(0, -1)));
    float3 down = SurfacePoint(worldPixel, raw, worldPixel + float2(0, 1), ClampedDepth(worldPixel + float2(0, 1)));
    float3 axis = cross(right - left, down - up);
    float3 viewPos = ViewPosition(worldPixel, raw);
    float winner = floor(spill.a);
    float4 positionRadius;
    [branch]
    if (winner >= 16.0)
        positionRadius = FileLightParameter((winner - 16.0) * 3.0);
    else
        positionRadius = LocalLightParameter(winner * 3.0);
    float3 offset = positionRadius.xyz - viewPos;
    float3 direction = offset * rsqrt(max(dot(offset, offset), 1e-8));
    float face = dot(axis, axis) <= 1e-20 ? kFaceBias
                                          : saturate(dot(normalize(axis), direction) * kFaceScale + kFaceBias);
    [branch]
    if (face == 0)
        return kept;

    float3 decoded = SpillInLinear() ? pow(max(scene, 0), 2.2) : max(scene, 0);
    float peak = max(decoded.r, max(decoded.g, decoded.b));
    float lowChannel = min(decoded.r, min(decoded.g, decoded.b));
    float saturation = (peak - lowChannel) / max(peak, 1e-4);
    float weight = 1 - smoothstep(kShoulderStart, kShoulderEnd, peak);
    if (saturation > kEmissiveSaturation && peak > kEmissivePeak)
        weight = 0;
    [branch]
    if (weight == 0)
        return kept;
    float3 hue = peak < kHueMinPeak ? float3(1, 1, 1) : decoded / max(peak, 1e-4);
    float3 added = hue * spill.rgb * face * weight;
    if (SpillInLinear())
        return float4(pow(max(decoded + added, 0), 1.0 / 2.2), 1);
    return float4(decoded + added, 1);
}
