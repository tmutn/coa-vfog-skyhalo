#include "vf_common.hlsli"

float4 cIllumination : register(c9);
float4 cIlluminationGrid : register(c10);
sampler2D sDepth : register(s0);
sampler2D sSceneColour : register(s1);
sampler2D sLamps : register(s2);

float3 GammaToLinear(float3 colour)
{
    return pow(max(colour, 0), 2.2);
}

float3 LinearToGamma(float3 colour)
{
    return pow(max(colour, 0), 1 / 2.2);
}

float4 LampTexel(int index, int row)
{
    float u = ((float)index * 3 + (float)row + 0.5) * cIlluminationGrid.w;
    return tex2Dlod(sLamps, float4(u, 0.5, 0, 0));
}

float LampFactor(float3 place, float3 colourFalloff, float3 world)
{
    float3 delta = world - place;
    float reach = length(delta);
    if (colourFalloff.x == 0 && colourFalloff.y == 0 && colourFalloff.z == 0)
        return 1;
    float denom = colourFalloff.x + colourFalloff.y * reach + colourFalloff.z * reach * reach;
    return denom > 1e-6 ? 1 / denom : 0;
}

float4 main(float2 pixelIndex : VPOS) : COLOR0
{
    float2 sceneUv = (pixelIndex - ViewportOrigin()) / ViewportSize();
    float4 stored = tex2Dlod(sSceneColour, float4(sceneUv, 0, 0));
    float depth = SampleDepth(sDepth, pixelIndex);
    bool addedView = cIllumination.y > 0.5;
    if (IsSky(depth) || BeyondFarClip(depth))
        return addedView ? float4(0, 0, 0, stored.a) : stored;

    float viewZ = LinearDepth(depth);
    float3 world = CameraPositionWorld() + ViewToWorldDirection(ViewRayAtUnitDepth(pixelIndex)) * viewZ;
    float chunk = cIlluminationGrid.y;
    float origin = cIlluminationGrid.z;
    float2 cell = floor((origin - world.xy) / chunk);
    float2 center = origin - (cell + 0.5) * chunk;
    int lampCount = (int)cIllumination.w;
    float rank0 = 1e20;
    float rank1 = 1e20;
    float rank2 = 1e20;
    int which0 = -1;
    int which1 = -1;
    int which2 = -1;
    [loop] for (int i = 0; i < 32; ++i)
    {
        if (i < lampCount)
        {
            float3 place = LampTexel(i, 0).xyz;
            float2 delta = place.xy - center;
            float span = dot(delta, delta);
            if (span < rank0)
            {
                rank2 = rank1;
                which2 = which1;
                rank1 = rank0;
                which1 = which0;
                rank0 = span;
                which0 = i;
            }
            else if (span < rank1)
            {
                rank2 = rank1;
                which2 = which1;
                rank1 = span;
                which1 = i;
            }
            else if (span < rank2)
            {
                rank2 = span;
                which2 = i;
            }
        }
    }

    float3 sum = 0;
    float3 kept = 0;
    [loop] for (int lamp = 0; lamp < 32; ++lamp)
    {
        if (lamp < lampCount)
        {
            float3 place = LampTexel(lamp, 0).xyz;
            float3 colour = LampTexel(lamp, 1).xyz;
            float3 falloff = LampTexel(lamp, 2).xyz;
            float3 term = colour * LampFactor(place, falloff, world);
            sum += term;
            if (lamp == which0 || lamp == which1 || lamp == which2)
                kept += term;
        }
    }

    float day = max(cIlluminationGrid.x, 0.05);
    float3 missing = max(sum - kept, 0);
    float3 ratio = cIllumination.x * missing / day;
    ratio = min(max(ratio, 0), 4);
    float3 scale = 1 + ratio;
    bool workSpace = cIllumination.z > 0.5;
    float3 work = workSpace ? GammaToLinear(stored.rgb) : stored.rgb;
    float3 scaled = work * scale;
    float3 encoded = workSpace ? LinearToGamma(scaled) : scaled;
    float3 addedWork = work * (scale - 1);
    float3 added = workSpace ? LinearToGamma(addedWork) : addedWork;
    float3 shown = addedView ? added : encoded;
    return float4(shown, stored.a);
}
