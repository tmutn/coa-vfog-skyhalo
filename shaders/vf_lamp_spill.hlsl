#include "vf_common.hlsli"

float4 cLocalLightControl : register(c53);
sampler2D sDepth : register(s0);
sampler2D sSceneBeforeFog : register(s3);
sampler2D sLocalLights : register(s8);

static const float kSpillScale = 0.5;
static const float kSameSurfaceAbsoluteDepth = 0.5;
static const float kSameSurfaceRelativeDepth = 0.02;
static const float kPlanarCurvatureShare = 0.25;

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

float SecondDifference(float before, float own, float after)
{
    return abs(before + after - 2 * own);
}

float3 ViewPosition(float2 pixel, float raw)
{
    float2 clamped = clamp(pixel, ViewportOrigin() + 0.5, ViewportLastPixelCentre());
    return ViewRayAtUnitDepth(clamped) * LinearDepth(raw);
}

float4 main(float2 lowResTexel : VPOS) : COLOR0
{
    float2 pixel = LowResTexelToFullPixel(lowResTexel);
    float depth[3][3];
    [unroll] for (int y = 0; y < 3; y++)
        [unroll] for (int x = 0; x < 3; x++)
            depth[y][x] = ClampedDepth(pixel + float2(x - 1, y - 1));
    float own = depth[1][1];
    float nearest = own;
    float farthest = own;
    [unroll] for (int ny = 0; ny < 3; ny++)
        [unroll] for (int nx = 0; nx < 3; nx++)
        {
            nearest = min(nearest, depth[ny][nx]);
            farthest = max(farthest, depth[ny][nx]);
        }
    float curvature = max(max(SecondDifference(depth[1][0], own, depth[1][2]),
                              SecondDifference(depth[0][1], own, depth[2][1])),
                          max(SecondDifference(depth[0][0], own, depth[2][2]),
                              SecondDifference(depth[0][2], own, depth[2][0])));
    float nearestViewZ = LinearDepth(nearest);
    float farthestViewZ = LinearDepth(farthest);
    bool separated = farthestViewZ - nearestViewZ > max(kSameSurfaceAbsoluteDepth,
                                                        nearestViewZ * kSameSurfaceRelativeDepth);
    bool planar = curvature <= kPlanarCurvatureShare * (farthest - nearest);
    bool reject = IsSky(own) || BeyondFarClip(own) || !SameDepthClass(nearest, farthest) ||
                  (separated && !planar);
    [branch]
    if (reject)
        return float4(0, 0, 0, 0);

    float3 right = ViewPosition(pixel + float2(1, 0), depth[1][2]) -
                   ViewPosition(pixel + float2(-1, 0), depth[1][0]);
    float3 down = ViewPosition(pixel + float2(0, 1), depth[2][1]) -
                  ViewPosition(pixel + float2(0, -1), depth[0][1]);
    float3 axis = cross(right, down);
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
        float face = saturate(dot(normal, direction));
        sum += colour * (falloff * boundary) * face;
    }
    return float4(kSpillScale * sum * darkness, 1);
}
