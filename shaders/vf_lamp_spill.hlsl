#include "vf_common.hlsli"

float4 cLocalLightControl : register(c53);
float4 cFileLightControl : register(c54);
sampler2D sDepth : register(s0);
sampler2D sFileLights : register(s6);
sampler2D sLocalLights : register(s8);

static const float kSpillScale = 0.25;
static const float kFileSpillScale = 0.75;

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

float LocalLightCount()
{
    return cLocalLightControl.x;
}

float FileLightCount()
{
    return cFileLightControl.x;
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
    float3 liveSum = 0;
    float3 fileSum = 0;
    int winner = 0;
    int fileWinner = 0;
    float best = -1;
    [loop]
    for (int index = 0; index < LocalLightCount(); ++index)
    {
        float4 positionRadius = LocalLightParameter(index * 3);
        float3 colour = LocalLightParameter(index * 3 + 1).rgb;
        float3 attenuation = LocalLightParameter(index * 3 + 2).xyz;
        float3 offset = positionRadius.xyz - viewPos;
        float d = length(offset);
        float falloff = 1 / max(attenuation.x + attenuation.y * d + attenuation.z * d * d, 1);
        float boundary = saturate((positionRadius.w - d) * 4 / max(positionRadius.w, 1e-3));
        float atten = falloff * boundary;
        float score = max(colour.r, max(colour.g, colour.b)) * atten * kSpillScale;
        if (score > best)
        {
            best = score;
            winner = index;
            fileWinner = 0;
        }
        liveSum += colour * atten;
    }
    [loop]
    for (int fileIndex = 0; fileIndex < FileLightCount(); ++fileIndex)
    {
        float4 positionRadius = FileLightParameter(fileIndex * 3);
        float3 colour = FileLightParameter(fileIndex * 3 + 1).rgb;
        float3 attenuation = FileLightParameter(fileIndex * 3 + 2).xyz;
        float3 offset = positionRadius.xyz - viewPos;
        float d = length(offset);
        float falloff = 1 / max(attenuation.x + attenuation.y * d + attenuation.z * d * d, 1);
        float boundary = saturate((positionRadius.w - d) * 4 / max(positionRadius.w, 1e-3));
        float atten = falloff * boundary;
        float score = max(colour.r, max(colour.g, colour.b)) * atten * kFileSpillScale;
        if (score > best)
        {
            best = score;
            winner = fileIndex;
            fileWinner = 1;
        }
        fileSum += colour * atten;
    }
    [branch]
    if (all(liveSum == 0) && all(fileSum == 0))
        return float4(0, 0, 0, 0);
    float packed = fileWinner != 0 ? float(16 + winner) + 0.5 : float(winner) + 0.5;
    return float4(kSpillScale * liveSum + kFileSpillScale * fileSum, packed);
}
