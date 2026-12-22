#include "vf_common.hlsli"

float4 cLocalLightControl : register(c53);
sampler2D sDepth : register(s0);
sampler2D sLocalLights : register(s8);

static const float kSpillScale = 0.5;

float4 LocalLightParameter(int index)
{
    float texel = (index + 0.5) / 64.0;
    return tex2Dlod(sLocalLights, float4(texel, texel, texel, -texel));
}

float LocalLightCount()
{
    return cLocalLightControl.x;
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

float4 main(float2 lowResTexel : VPOS) : COLOR0
{
    float2 pixel = LowResTexelToFullPixel(lowResTexel);
    float own = ClampedDepth(pixel);
    [branch]
    if (IsSky(own) || BeyondFarClip(own))
        return float4(0, 0, 0, 0);

    float3 viewPos = ViewPosition(pixel, own);
    float3 sum = 0;
    [loop]
    for (int index = 0; index < LocalLightCount(); ++index)
    {
        float4 positionRadius = LocalLightParameter(index * 3);
        float3 colour = LocalLightParameter(index * 3 + 1).rgb;
        float3 attenuation = LocalLightParameter(index * 3 + 2).xyz;
        float3 offset = positionRadius.xyz - viewPos;
        float d = length(offset);
        float falloff = 1 / (max(attenuation.x, 1) + attenuation.y * d + attenuation.z * d * d);
        float boundary = saturate((positionRadius.w - d) * 4 / max(positionRadius.w, 1e-3));
        sum += colour * (falloff * boundary);
    }
    return float4(kSpillScale * sum, 1);
}
