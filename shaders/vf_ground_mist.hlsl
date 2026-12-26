#include "vf_common.hlsli"

float4 cMistWindow : register(c79);
float4 cMistShade : register(c80);
float4 cMistLight : register(c81);
sampler2D sDepth : register(s0);
sampler2D sMistField : register(s1);
sampler2D sLocalLights : register(s8);

float4 MistTexel(int index)
{
    float texel = (index + 0.5) / 128.0;
    return tex2Dlod(sLocalLights, float4(texel, texel, texel, -texel));
}

float TopSwell(float2 worldXy)
{
    return sin(worldXy.x * 0.06) * sin(worldXy.y * 0.05) * 1.5;
}

float BandShare(float3 eye, float3 hit, float zLow, float zHigh)
{
    float thick = zHigh - zLow;
    if (thick <= 0.001)
        return 0;
    float lo = min(eye.z, hit.z);
    float hi = max(eye.z, hit.z);
    float span = hi - lo;
    float rayLength = length(hit - eye);
    if (span < 0.001)
    {
        if (!(lo >= zLow && hi <= zHigh))
            return 0;
        float weight = saturate((zHigh - lo) / thick);
        return saturate(saturate(rayLength / thick) * weight);
    }
    float a = max(lo, zLow);
    float b = min(hi, zHigh);
    if (b <= a)
        return 0;
    float path = saturate((b - a) / span * rayLength / thick);
    float weight = saturate((zHigh - 0.5 * (a + b)) / thick);
    return saturate(path * weight);
}

float4 main(float2 pixelIndex : VPOS) : COLOR0
{
    float2 pixel = pixelIndex + 0.5;
    float depth = SampleDepth(sDepth, pixel);
    if (IsSky(depth) || BeyondFarClip(depth))
        return float4(0, 0, 0, 0);
    float3 viewPos = ViewRayAtUnitDepth(pixel) * LinearDepth(depth);
    float3 eye = CameraPositionWorld();
    float3 world = eye + ViewToWorldDirection(viewPos);
    float2 uv = (world.xy - cMistWindow.xy) * cMistWindow.z;
    if (uv.x <= 0 || uv.y <= 0 || uv.x >= 1 || uv.y >= 1)
        return float4(0, 0, 0, 0);
    float4 rec = tex2Dlod(sMistField, float4(uv, 0, 0));
    if (rec.b < 0.5)
        return float4(0, 0, 0, 0);
    float2 edgeUv = min(uv, float2(1, 1) - uv);
    float edge = saturate(min(edgeUv.x, edgeUv.y) * 32);
    float crown = cMistWindow.w + TopSwell(world.xy) + rec.g;
    if (crown < 0.05)
        crown = 0.05;
    float covered = BandShare(eye, world, rec.r, rec.r + crown) * edge;
    if (covered <= 0)
        return float4(0, 0, 0, 0);

    float3 lit = cMistLight.w > 0.5 ? 0.0993001 : 0.35;
    float count = cMistLight.x;
    [loop]
    for (int i = 0; i < 40; ++i)
    {
        if (i >= count)
            break;
        float4 place = MistTexel(i * 3);
        float3 colour = MistTexel(i * 3 + 1).rgb;
        float3 atten = MistTexel(i * 3 + 2).xyz;
        float3 delta = place.xyz - viewPos;
        float dist2 = max(dot(delta, delta), 0);
        float dist = sqrt(dist2);
        float lamp = saturate((place.w - dist) * 4 / max(place.w, 0.001));
        float denom = max(atten.x, 1) + atten.y * dist + atten.z * dist2;
        lit += colour * (lamp / max(denom, 0.001));
    }

    float3 rgb = cMistShade.rgb * covered * lit;
    if (cMistLight.w > 0.5)
        rgb = pow(saturate(rgb), 1.0 / 2.2);
    return float4(min(rgb * cMistShade.w, float3(1, 1, 1)), 0);
}
