#include "vf_common.hlsli"

float4 cLocalLightControl : register(c53);
sampler2D sDepth : register(s0);
sampler2D sSceneBeforeFog : register(s3);
sampler2D sLampSpill : register(s5);

static const float kSameSurfaceAbsoluteDepth = 0.5;
static const float kSameSurfaceRelativeDepth = 0.02;
static const float kSurfaceLift = 4.0;
static const float kSurfaceLiftMax = 2.0;

bool SameDepthClass(float depth, float tapDepth)
{
    return IsSky(depth) == IsSky(tapDepth) && BeyondFarClip(depth) == BeyondFarClip(tapDepth);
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
    float3 spill = tex2Dlod(sLampSpill, float4((lowTexel + 0.5) * LowResTexelSize(), 0, 0)).rgb;
    [branch]
    if (all(spill == 0))
        return kept;
    float3 decoded = cLocalLightControl.w > 0.5 ? pow(max(scene, 0), 2.2) : max(scene, 0);
    float peak = max(decoded.r, max(decoded.g, decoded.b));
    float shade = saturate(1.0 - peak);
    shade *= shade;
    float extra = min(shade * kSurfaceLift * max(spill.r, max(spill.g, spill.b)), kSurfaceLiftMax);
    float3 emitted = shade * spill;
    float3 lit = decoded * (1.0 + extra) + emitted;
    if (cLocalLightControl.w > 0.5)
        return float4(pow(max(lit, 0), 1.0 / 2.2), 1);
    return float4(lit, 1);
}
