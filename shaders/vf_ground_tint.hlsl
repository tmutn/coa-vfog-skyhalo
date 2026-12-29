#include "vf_common.hlsli"

float4 cGroundTintControl : register(c20);
float4 cGroundGridOrigin : register(c21);
float4 cFloorShade : register(c22);
sampler2D sDepth : register(s0);
sampler2D sScene : register(s1);
sampler2D sFloorLamps : register(s3);

float3 WorldAt(float2 pixel, float raw)
{
    float2 clamped = clamp(pixel, ViewportOrigin() + 0.5, ViewportLastPixelCentre());
    float3 view = ViewRayAtUnitDepth(clamped) * LinearDepth(raw);
    return CameraPositionWorld() + ViewToWorldDirection(view);
}

float SampleClampedDepth(float2 pixel)
{
    float2 clamped = clamp(pixel, ViewportOrigin() + 0.5, ViewportLastPixelCentre());
    return SampleDepth(sDepth, clamped);
}

float4 FloorTexel(int index)
{
    float texel = (index + 0.5) / 128.0;
    return tex2Dlod(sFloorLamps, float4(texel, texel, texel, -texel));
}

float3 FloorLampSum(float3 world, float count)
{
    float3 sum = 0;
    [loop]
    for (int i = 0; i < 32; ++i)
    {
        if (i >= count)
            break;
        float4 place = FloorTexel(i * 3);
        float3 colour = FloorTexel(i * 3 + 1).rgb;
        float3 falloff = FloorTexel(i * 3 + 2).xyz;
        float3 delta = world - place.xyz;
        float dist2 = max(dot(delta, delta), 0);
        float dist = sqrt(dist2);
        float denom = falloff.x + falloff.y * dist + falloff.z * dist2;
        denom = max(denom, 0.001);
        float weight = min(1.0 / denom, 8.0);
        sum += colour * weight;
    }
    return max(sum, 0);
}

float UpFacing(float3 world)
{
    float3 dx = ddx(world);
    float3 dy = ddy(world);
    float3 n = cross(dx, dy);
    float up = abs(n.z) * rsqrt(max(dot(n, n), 1e-6));
    return saturate((up - 0.4) / 0.35);
}

float4 main(float2 copyPixel : VPOS) : COLOR0
{
    float2 sceneUv = (copyPixel + 0.5) / ViewportSize();
    float3 scene = tex2Dlod(sScene, float4(sceneUv, 0, 0)).rgb;
    float2 worldPixel = ViewportOrigin() + copyPixel + 0.5;
    float raw = SampleClampedDepth(worldPixel);
    float tint = cGroundTintControl.x;
    bool linearLight = cGroundTintControl.y > 0.5;
    [branch]
    if (!(tint > 0) || IsSky(raw) || BeyondFarClip(raw))
        return float4(scene, 1);

    float3 world = WorldAt(worldPixel, raw);
    float3 fromCamera = world - CameraPositionWorld();
    float reach = length(fromCamera);
    float extent = cGroundGridOrigin.w;
    [branch]
    if (extent > 0 && reach > extent)
        return float4(scene, 1);

    float count = cFloorShade.w;
    if (!(count > 0))
        return float4(scene, 1);

    float3 decoded = linearLight ? pow(max(scene, 0), 2.2) : max(scene, 0);
    float3 lamps = FloorLampSum(world, count);
    float3 shade = max(cFloorShade.rgb, 0.03);
    float sceneY = dot(decoded, float3(0.30, 0.59, 0.11));
    float shadeY = max(dot(shade, float3(0.30, 0.59, 0.11)), 0.03);
    float cover = min(sceneY / shadeY, 1.0);
    float ground = UpFacing(world);
    float3 lit = decoded + tint * lamps * cover * ground;
    if (linearLight)
        lit = pow(max(lit, 0), 1.0 / 2.2);
    return float4(max(lit, 0), 1);
}
