#include "vf_common.hlsli"

float4 cFloorGrid : register(c82);
sampler2D sDepth : register(s0);

static const float kGroundVote = 0.5;
static const float kEdgeGap = 64.0;

float3 WorldOf(float2 pixel, float depth)
{
    float3 viewPos = ViewRayAtUnitDepth(pixel) * LinearDepth(depth);
    return CameraPositionWorld() + ViewToWorldDirection(viewPos);
}

float4 main(float2 texel : VPOS) : COLOR0
{
    float2 pixel = ViewportOrigin() + (texel + 0.5) * cFloorGrid.x * ViewportSize();
    float depth = SampleDepth(sDepth, pixel);
    if (IsSky(depth) || BeyondFarClip(depth))
        return float4(0, 0, 0, 0);
    float2 rightPx = pixel + float2(2, 0);
    float2 upPx = pixel + float2(0, 2);
    float3 centre = WorldOf(pixel, depth);
    float3 right = WorldOf(rightPx, SampleDepth(sDepth, rightPx));
    float3 up = WorldOf(upPx, SampleDepth(sDepth, upPx));
    float3 across = right - centre;
    float3 along = up - centre;
    float3 nrm = cross(across, along);
    float horiz = abs(nrm.z) * rsqrt(max(dot(nrm, nrm), 0.0001));
    float gap = dot(across, across) + dot(along, along);
    if (horiz < kGroundVote || gap > kEdgeGap)
        return float4(0, 0, 0, 0);
    return float4(centre.x, centre.y, centre.z, 1);
}
