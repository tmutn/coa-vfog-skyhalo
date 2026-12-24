#include "vf_common.hlsli"

float4 cGroundTintControl : register(c20);
sampler2D sDepth : register(s0);
sampler2D sScene : register(s1);
sampler2D sGroundTintLamps : register(s2);

static const float kAddCeiling = 0.22;
static const float kGain = 2.2;
static const float kGainCeiling = 1.6;
static const float kBrightFloor = 0.45;
static const int kLampRegisters = 3;
static const int kLampCap = 16;

float3 WorldAt(float2 pixel, float raw)
{
    float2 clamped = clamp(pixel, ViewportOrigin() + 0.5, ViewportLastPixelCentre());
    float3 view = ViewRayAtUnitDepth(clamped) * LinearDepth(raw);
    return CameraPositionWorld() + ViewToWorldDirection(view);
}

float4 GroundTintTexel(int index)
{
    float texel = (index + 0.5) * cGroundTintControl.z;
    return tex2Dlod(sGroundTintLamps, float4(texel, texel, texel, -texel));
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
    int count = (int)cGroundTintControl.x;
    bool linearLight = cGroundTintControl.w > 0.5;
    [branch]
    if (count <= 0 || count > kLampCap || IsSky(raw) || BeyondFarClip(raw))
        return float4(scene, 1);

    float3 world = WorldAt(worldPixel, raw);
    float rawX = SampleClampedDepth(worldPixel + float2(1, 0));
    float rawY = SampleClampedDepth(worldPixel + float2(0, 1));
    bool flat = IsSky(rawX) || IsSky(rawY) || BeyondFarClip(rawX) || BeyondFarClip(rawY);
    float3 n = float3(0, 0, 1);
    if (!flat)
    {
        float3 wx = WorldAt(worldPixel + float2(1, 0), rawX);
        float3 wy = WorldAt(worldPixel + float2(0, 1), rawY);
        n = cross(wx - world, wy - world);
        float nLen = length(n);
        n = nLen > 1e-4 ? n / nLen : float3(0, 0, 1);
    }
    float3 toEye = CameraPositionWorld() - world;
    float eyeLen = length(toEye);
    if (eyeLen > 1e-4 && dot(n, toEye / eyeLen) < 0)
        n = -n;

    float3 sum = 0;
    [loop]
    for (int lamp = 0; lamp < count; ++lamp)
    {
        float4 place = GroundTintTexel(lamp * kLampRegisters);
        float4 colour = GroundTintTexel(lamp * kLampRegisters + 1);
        float4 attenuation = GroundTintTexel(lamp * kLampRegisters + 2);
        float3 delta = place.xyz - world;
        float d = length(delta);
        float radius = max(place.w, 1e-3);
        float boundary = saturate((radius - d) / radius);
        float denom = max(attenuation.x, 1) + attenuation.y * d + attenuation.z * d * d;
        float falloff = boundary / max(denom, 1e-3);
        float3 direction = d > 1e-4 ? delta / d : n;
        float facing = saturate(dot(n, direction) * 0.7 + 0.3);
        sum += max(colour.rgb, 0) * cGroundTintControl.y * falloff * facing;
    }

    float amount = max(sum.r, max(sum.g, sum.b));
    [branch]
    if (amount <= 0)
        return float4(scene, 1);

    float3 decoded = linearLight ? pow(max(scene, 0), 2.2) : max(scene, 0);
    float3 added = min(max(sum, 0), kAddCeiling);
    float peak = max(decoded.r, max(decoded.g, decoded.b));
    float headroom = saturate(1.0 - peak);
    float lift = saturate(kBrightFloor + (1.0 - kBrightFloor) * headroom);
    float gain = min(1.0 + amount * kGain * lift, kGainCeiling);
    float3 lit = decoded * gain + added * headroom;
    if (linearLight)
        lit = pow(max(lit, 0), 1.0 / 2.2);
    return float4(lit, 1);
}
