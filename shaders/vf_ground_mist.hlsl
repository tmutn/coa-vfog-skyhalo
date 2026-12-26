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

float MistHash(float2 cell)
{
    return frac(sin(dot(cell, float2(127.1, 311.7))) * 43758.5453);
}

float MistBlend(float2 p)
{
    float2 cell = floor(p);
    float2 f = frac(p);
    f = f * f * (3.0 - 2.0 * f);
    float a = MistHash(cell);
    float b = MistHash(cell + float2(1, 0));
    float c = MistHash(cell + float2(0, 1));
    float d = MistHash(cell + float2(1, 1));
    return lerp(lerp(a, b, f.x), lerp(c, d, f.x), f.y);
}

float MistPatch(float2 worldXy)
{
    float2 p = worldXy * 0.04;
    float n = MistBlend(p) * 0.65 + MistBlend(p * 2.13 + 19.4) * 0.35;
    return smoothstep(0.58, 0.80, n);
}

float4 main(float2 pixelIndex : VPOS) : COLOR0
{
    float2 pixel = pixelIndex + 0.5;
    float depth = SampleDepth(sDepth, pixel);
    bool miss = IsSky(depth) || BeyondFarClip(depth);
    float3 viewPos = ViewRayAtUnitDepth(pixel) * LinearDepth(depth);
    float3 world = CameraPositionWorld() + ViewToWorldDirection(viewPos);
    world = lerp(world, CameraPositionWorld(), miss ? 1.0 : 0.0);
    float3 dwdx = ddx(world);
    float3 dwdy = ddy(world);
    if (miss)
        return float4(0, 0, 0, 0);

    float2 uv = (world.xy - cMistWindow.xy) * cMistWindow.z;
    float2 shift = float2(0, 0);
    if (uv.x > 0 && uv.y > 0 && uv.x < 1 && uv.y < 1)
    {
        float2 edgeUv = min(uv, float2(1, 1) - uv);
        float grip = saturate(min(edgeUv.x, edgeUv.y) * 8);
        float2 packed = tex2Dlod(sMistField, float4(uv, 0, 0)).rg;
        shift = (packed * 2.0 - 1.0) * 8.0 * grip;
    }

    float3 nrm = cross(dwdx, dwdy);
    float horiz = abs(nrm.z) * rsqrt(max(dot(nrm, nrm), 0.0001));
    float jump = dot(dwdx, dwdx) + dot(dwdy, dwdy);
    float ground = saturate((horiz - cMistLight.y) / 0.2);
    if (jump > 64.0)
        ground = 0;
    float3 eye = world - CameraPositionWorld();
    float eyeLen = length(eye);
    float rise = abs(eye.z) / max(eyeLen, 0.001);
    float thick = cMistWindow.w / max(rise, max(cMistLight.z, 0.05));
    float body = saturate(thick * 0.04);
    float reach = saturate(1.0 - max(eyeLen - 80.0, 0.0) / 80.0);
    float covered = MistPatch(world.xy + shift) * ground * body * reach;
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
