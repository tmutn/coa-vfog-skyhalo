#include "vf_common.hlsli"

float4 cLocalLightControl : register(c53);
sampler2D sDepth : register(s0);
sampler2D sSceneBeforeFog : register(s3);
sampler2D sLocalLights : register(s8);

static const float kSpillScale = 0.5;
static const float kSameSurfaceAbsoluteDepth = 0.5;
static const float kSameSurfaceRelativeDepth = 0.02;
static const float kFaceScale = 0.8;
static const float kFaceBias = 0.2;

float4 LocalLightParameter(int index)
{
    float texel = (index + 0.5) / 64.0;
    return tex2Dlod(sLocalLights, float4(texel, texel, texel, -texel));
}

float LocalLightCount()
{
    return cLocalLightControl.x;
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

float4 main(float2 lowResTexel : VPOS) : COLOR0
{
    float2 pixel = LowResTexelToFullPixel(lowResTexel);
    float own = ClampedDepth(pixel);
    [branch]
    if (IsSky(own) || BeyondFarClip(own))
        return float4(0, 0, 0, 0);

    float3 left = SurfacePoint(pixel, own, pixel + float2(-1, 0), ClampedDepth(pixel + float2(-1, 0)));
    float3 right = SurfacePoint(pixel, own, pixel + float2(1, 0), ClampedDepth(pixel + float2(1, 0)));
    float3 up = SurfacePoint(pixel, own, pixel + float2(0, -1), ClampedDepth(pixel + float2(0, -1)));
    float3 down = SurfacePoint(pixel, own, pixel + float2(0, 1), ClampedDepth(pixel + float2(0, 1)));
    float3 axis = cross(right - left, down - up);
    [branch]
    if (dot(axis, axis) <= 1e-20)
        return float4(0, 0, 0, 0);
    float3 normal = normalize(axis);
    float3 viewPos = ViewPosition(pixel, own);
    float2 sceneUv = (pixel - ViewportOrigin()) / ViewportSize();
    float3 scene = tex2Dlod(sSceneBeforeFog, float4(sceneUv, 0, 0)).rgb;
    float3 decoded = SpillInLinear() ? pow(max(scene, 0), 2.2) : max(scene, 0);
    float peak = max(decoded.r, max(decoded.g, decoded.b));
    float darkness = saturate(1 - peak);
    darkness *= darkness;
    float3 sum = 0;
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
        float3 direction = offset * rsqrt(max(dot(offset, offset), 1e-8));
        float face = saturate(dot(normal, direction) * kFaceScale + kFaceBias);
        sum += colour * (falloff * boundary) * face;
    }
    return float4(kSpillScale * sum * darkness, 1);
}
