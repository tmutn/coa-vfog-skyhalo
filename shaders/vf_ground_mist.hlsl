#include "vf_common.hlsli"

float4 cMistWindow : register(c79);
float4 cMistShade : register(c80);
float4 cMistLight : register(c81);
sampler2D sDepth : register(s0);
sampler2D sMistField : register(s1);
sampler2D sSheet : register(s2);
sampler2D sLocalLights : register(s8);

float4 MistTexel(int index)
{
    float texel = (index + 0.5) / 128.0;
    return tex2Dlod(sLocalLights, float4(texel, texel, texel, -texel));
}

struct Gathered
{
    float4 rec;
    float weight;
};

Gathered GatherField(float2 uv)
{
    float2 grid = uv * 128.0 - 0.5;
    float2 base = floor(grid);
    float2 part = grid - base;
    float4 acc = 0;
    float wsum = 0;
    [unroll]
    for (int y = 0; y < 2; ++y)
    {
        [unroll]
        for (int x = 0; x < 2; ++x)
        {
            float2 tuv = (base + float2(x, y) + 0.5) / 128.0;
            float4 tap = tex2Dlod(sMistField, float4(tuv, 0, 0));
            float wx = x == 0 ? 1.0 - part.x : part.x;
            float wy = y == 0 ? 1.0 - part.y : part.y;
            float inside = tuv.x > 0.0 && tuv.y > 0.0 && tuv.x < 1.0 && tuv.y < 1.0 ? 1.0 : 0.0;
            float alive = tap.b >= 0.5 || tap.a > 0.0 ? 1.0 : 0.0;
            float keep = inside * alive * wx * wy;
            acc += tap * keep;
            wsum += keep;
        }
    }
    Gathered gathered;
    gathered.weight = wsum;
    gathered.rec = wsum > 0.0 ? acc / wsum : 0;
    return gathered;
}

Gathered GatherSheet(float2 uv)
{
    float2 grid = uv * 128.0 - 0.5;
    float2 base = floor(grid);
    float2 part = grid - base;
    float4 acc = 0;
    float wsum = 0;
    [unroll]
    for (int y = 0; y < 2; ++y)
    {
        [unroll]
        for (int x = 0; x < 2; ++x)
        {
            float2 tuv = (base + float2(x, y) + 0.5) / 128.0;
            float4 tap = tex2Dlod(sSheet, float4(tuv, 0, 0));
            float wx = x == 0 ? 1.0 - part.x : part.x;
            float wy = y == 0 ? 1.0 - part.y : part.y;
            float inside = tuv.x > 0.0 && tuv.y > 0.0 && tuv.x < 1.0 && tuv.y < 1.0 ? 1.0 : 0.0;
            float keep = inside * wx * wy;
            acc += tap * keep;
            wsum += keep;
        }
    }
    Gathered gathered;
    gathered.weight = wsum;
    gathered.rec = wsum > 0.0 ? acc / wsum : 0;
    return gathered;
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
    float2 edgeUv = min(uv, float2(1, 1) - uv);
    float edge = saturate(min(edgeUv.x, edgeUv.y) * 32);
    float4 rawRec = tex2Dlod(sMistField, float4(uv, 0, 0));
    Gathered gathered = GatherField(uv);
    bool filterOn = cMistLight.z > 0.5;
    float4 rec = filterOn ? gathered.rec : rawRec;
    if (filterOn)
    {
        if (gathered.weight <= 0.0)
            return float4(0, 0, 0, 0);
    }
    else if (rawRec.b < 0.5)
        return float4(0, 0, 0, 0);
    float floorZ = rec.r;
    float density = rec.a;
    float4 rawSheet = tex2Dlod(sSheet, float4(uv, 0, 0));
    Gathered sheet = GatherSheet(uv);
    float4 flow = filterOn ? sheet.rec : rawSheet;
    float above = world.z - floorZ;
    float onFloor = above <= 2.5 && above >= -1.5 ? 1.0 : 0.0;
    float amount = saturate(flow.r);
    float flowLen = sqrt(flow.g * flow.g + flow.b * flow.b);
    float wobble = sin(world.x * 0.2 + flow.g * 0.35 + flow.b * 0.35);
    float streak = lerp(1.0, 0.75 + 0.25 * wobble, saturate(flowLen * 0.25));
    float covered = onFloor * amount * density * streak * edge;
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

    float3 fog = cMistShade.rgb * lit;
    if (cMistLight.w > 0.5)
        fog = pow(saturate(fog), 1.0 / 2.2);
    float opacity = cMistShade.w * covered / (1.0 + cMistShade.w * covered);
    return float4(fog * opacity, opacity);
}
