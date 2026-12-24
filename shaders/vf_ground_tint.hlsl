#include "vf_common.hlsli"

float4 cGroundTintControl : register(c20);
float4 cGroundGridOrigin : register(c21);
sampler2D sDepth : register(s0);
sampler2D sScene : register(s1);
sampler3D sGroundGrid : register(s2);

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

    float cell = max(cGroundTintControl.z, 1e-3);
    float cells = max(cGroundTintControl.w, 1);
    float3 uv = (world - cGroundGridOrigin.xyz) / (cell * cells);
    [branch]
    if (uv.x < 0 || uv.y < 0 || uv.z < 0 || uv.x > 1 || uv.y > 1 || uv.z > 1)
        return float4(scene, 1);

    float3 grid = max(tex3Dlod(sGroundGrid, float4(uv, 0)).rgb, 0);
    [branch]
    if (grid.r + grid.g + grid.b <= 0)
        return float4(scene, 1);

    float3 decoded = linearLight ? pow(max(scene, 0), 2.2) : max(scene, 0);
    float3 lit = decoded * (1 + tint * grid);
    if (linearLight)
        lit = pow(max(lit, 0), 1.0 / 2.2);
    return float4(lit, 1);
}
