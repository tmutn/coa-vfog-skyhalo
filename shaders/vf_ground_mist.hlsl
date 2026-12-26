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

float4 main(float2 pixelIndex : VPOS) : COLOR0
{
    float2 pixel = pixelIndex + 0.5;
    float depth = SampleDepth(sDepth, pixel);
    if (IsSky(depth) || BeyondFarClip(depth))
        return float4(0, 0, 0, 0);

    float3 viewPos = ViewRayAtUnitDepth(pixel) * LinearDepth(depth);
    float3 world = CameraPositionWorld() + ViewToWorldDirection(viewPos);
    float2 uv = (world.xy - cMistWindow.xy) * cMistWindow.z;
    float2 edgeUv = min(uv, float2(1, 1) - uv);
    float windowFade = saturate(min(edgeUv.x, edgeUv.y) * 8);
    if (windowFade <= 0)
        return float4(0, 0, 0, 0);

    float density = tex2Dlod(sMistField, float4(uv, 0, 0)).r;
    float above = max(world.z - cMistLight.y, 0);
    float below = max(cMistLight.y - world.z, 0);
    float heightFade = saturate(1 - above / max(cMistWindow.w, 0.001));
    float belowFade = saturate(1 - below / max(cMistLight.z, 0.001));
    float covered = heightFade * belowFade * windowFade * density;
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
        float reach = saturate((place.w - dist) * 4 / max(place.w, 0.001));
        float denom = max(atten.x, 1) + atten.y * dist + atten.z * dist2;
        lit += colour * (reach / max(denom, 0.001));
    }

    float3 rgb = cMistShade.rgb * covered * lit;
    if (cMistLight.w > 0.5)
        rgb = pow(saturate(rgb), 1.0 / 2.2);
    return float4(min(rgb * cMistShade.w, float3(1, 1, 1)), 0);
}
