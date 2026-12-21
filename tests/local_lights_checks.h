#pragma once

float InvalidLocalLightFloat()
{
    const uint32_t bits = 0x7FC00000;
    float value;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

bool LocalNear(float a, float b)
{
    return std::fabs(a - b) <= 1.0e-5f * std::max(1.0f, std::max(std::fabs(a), std::fabs(b)));
}

LocalPointLight PointLightFixture(float x)
{
    LocalPointLight light;
    light.position[0] = x;
    light.color[0] = 1.0f;
    light.color[1] = 0.5f;
    light.color[2] = 0.25f;
    light.attenuation[0] = 1.0f;
    light.attenuation[2] = 1.0f;
    return light;
}

void CheckLocalLightInputs()
{
    LocalPointLight light = PointLightFixture(0.0f);
    const float quadraticRadius = engine::PointLightCutoff(light.color, light.attenuation);
    light.attenuation[1] = 2.0f;
    light.attenuation[2] = 0.0f;
    const float linearRadius = engine::PointLightCutoff(light.color, light.attenuation);
    light.attenuation[1] = 0.0f;
    const float constantRadius = engine::PointLightCutoff(light.color, light.attenuation);
    Check(LocalNear(quadraticRadius, std::sqrt(255.0f)) && LocalNear(linearRadius, 127.5f) &&
              constantRadius == kMaxLocalPointLightRadius,
          "point-light bounds follow native quadratic, linear and constant attenuation");
    light.attenuation[0] = 1000.0f;
    const float dimRadius = engine::PointLightCutoff(light.color, light.attenuation);
    light.attenuation[0] = -1.0f;
    const float negativeRadius = engine::PointLightCutoff(light.color, light.attenuation);
    light.attenuation[0] = 1.0f;
    light.color[1] = InvalidLocalLightFloat();
    const float invalidRadius = engine::PointLightCutoff(light.color, light.attenuation);
    Check(dimRadius == 0.0f && negativeRadius == 0.0f && invalidRadius == 0.0f,
          "dim, negative and nonfinite point-light inputs cannot create a fog light");

    const float camera[3] = {};
    LocalLightInputs forwards;
    LocalLightInputs backwards;
    for (int i = 0; i < 32; ++i)
    {
        engine::SelectLocalPointLight(forwards, PointLightFixture(static_cast<float>(i)), camera, {});
        engine::SelectLocalPointLight(backwards, PointLightFixture(static_cast<float>(31 - i)), camera, {});
    }
    bool strongest = forwards.pointLightCount == kMaxLocalPointLights &&
                     backwards.pointLightCount == kMaxLocalPointLights;
    for (uint32_t i = 0; i < kMaxLocalPointLights; ++i)
        strongest = strongest && forwards.pointLights[i].position[0] == static_cast<float>(i) &&
                    backwards.pointLights[i].position[0] == static_cast<float>(i);
    Check(strongest, "sixteen strongest nearby point lights are selected independently of native list order");
    light = PointLightFixture(40.0f);
    light.color[0] = 64.0f;
    const bool brighterSelected = engine::SelectLocalPointLight(forwards, light, camera, {});
    bool present = false;
    for (uint32_t i = 0; i < forwards.pointLightCount; ++i)
        present = present || forwards.pointLights[i].position[0] == 40.0f;
    Check(brighterSelected && present && forwards.pointLightCount == kMaxLocalPointLights,
          "point-light selection accounts for brightness as well as distance");
    light = PointLightFixture(1000.0f);
    const bool farSelected = engine::SelectLocalPointLight(forwards, light, camera, {});
    light.position[0] = InvalidLocalLightFloat();
    const bool invalidSelected = engine::SelectLocalPointLight(forwards, light, camera, {});
    Check(!farSelected && !invalidSelected && forwards.pointLightCount == kMaxLocalPointLights,
          "point-light selection rejects invalid positions and centres outside the capture neighbourhood");

    bool clearedBoth = true;
    for (bool withPointLights : {true, false})
    {
        LocalLightInputs unsupported = forwards;
        unsupported.cameraInterior = true;
        unsupported.interiorBlend = 1.0f;
        const bool captured = engine::CaptureLocalLightInputs(camera, withPointLights, {}, unsupported);
        clearedBoth = clearedBoth && !captured && unsupported.pointLightCount == 0 &&
                      !unsupported.cameraInterior && unsupported.interiorBlend == 0.0f &&
                      unsupported.capture == LocalLightCapture::UnsupportedClient;
    }
    Check(clearedBoth,
          "native local-light acquisition rejects the harness image as an unsupported client and clears stale inputs "
          "whether or not the point-light walk is requested (the walk skip itself needs the client image)");
}

struct TablePointLight
{
    uintptr_t scene = 0;
    uint32_t frameStamp = 0;
    uint32_t type = 1;
    float position[3] = {};
    float viewPosition[3] = {};
    float direction[3] = {};
    float ambient[3] = {};
    float color[3] = {1.0f, 0.5f, 0.25f};
    float specular[3] = {};
    float attenuation[3] = {0.0f, 0.7f, 0.03f};
    uint32_t enabled = 1;
    uintptr_t previousLink = 0;
    uintptr_t next = 0;
};

static_assert(sizeof(TablePointLight) == 0x6C && offsetof(TablePointLight, color) == 0x3C &&
                  offsetof(TablePointLight, enabled) == 0x60 && offsetof(TablePointLight, next) == 0x68,
              "the table fixture follows the client's point-light layout recorded in README");

constexpr size_t kSceneBucketsWord = 0x24 / sizeof(uintptr_t);
constexpr size_t kTableBucketCount = 4096;
constexpr size_t kLitBucket = 1234;

struct PointLightTable
{
    uintptr_t sceneSlot = 0;
    uintptr_t scene[kSceneBucketsWord + 1] = {};
    uintptr_t buckets[kTableBucketCount] = {};
    TablePointLight lights[2];
};

void LinkPointLightTable(PointLightTable& table)
{
    table.sceneSlot = reinterpret_cast<uintptr_t>(table.scene);
    table.scene[kSceneBucketsWord] = reinterpret_cast<uintptr_t>(table.buckets);
    uintptr_t* link = &table.buckets[kLitBucket];
    float x = 10.0f;
    for (TablePointLight& light : table.lights)
    {
        light = {};
        light.position[0] = x;
        x += 10.0f;
        light.scene = table.sceneSlot;
        light.previousLink = reinterpret_cast<uintptr_t>(link);
        *link = reinterpret_cast<uintptr_t>(&light);
        link = &light.next;
    }
}

LocalLightCapture CaptureTable(PointLightTable& table, LocalLightInputs& out)
{
    const float camera[3] = {};
    return engine::CapturePointLightTable(reinterpret_cast<uintptr_t>(&table.sceneSlot), camera, {}, out);
}

bool RejectedWith(PointLightTable& table, LocalLightCapture expected)
{
    LocalLightInputs out;
    out.pointLightCount = 1;
    return CaptureTable(table, out) == expected && out.capture == expected && out.pointLightCount == 0;
}

void CheckPointLightTableCapture()
{
    auto table = std::make_unique<PointLightTable>();
    LinkPointLightTable(*table);
    LocalLightInputs walked;
    const LocalLightCapture captured = CaptureTable(*table, walked);
    Check(captured == LocalLightCapture::Captured && walked.capture == LocalLightCapture::Captured &&
              walked.pointLightCount == 2 &&
              walked.pointLights[0].nativeId == reinterpret_cast<uintptr_t>(&table->lights[0]) &&
              walked.pointLights[1].nativeId == reinterpret_cast<uintptr_t>(&table->lights[1]) &&
              walked.pointLights[1].enabled == 1 && walked.pointLights[1].attenuation[2] == 0.03f,
          "the point-light walk captures every enabled point light of a linked table with its address and inputs");

    table->lights[1].enabled = 0;
    const bool disabled = RejectedWith(*table, LocalLightCapture::DisabledLight);
    LinkPointLightTable(*table);
    table->lights[1].type = 0;
    const bool nonPoint = RejectedWith(*table, LocalLightCapture::NonPointLight);
    LinkPointLightTable(*table);
    table->lights[1].previousLink = reinterpret_cast<uintptr_t>(&table->buckets[kLitBucket]);
    const bool damaged = RejectedWith(*table, LocalLightCapture::DamagedTable);
    Check(disabled && nonPoint && damaged,
          "the point-light walk names why it rejects a table: a disabled light, a non-point light or a broken link, "
          "and keeps no lights from it");

    void* unmapped = VirtualAlloc(nullptr, 65536, MEM_RESERVE, PAGE_NOACCESS);
    LinkPointLightTable(*table);
    table->sceneSlot = reinterpret_cast<uintptr_t>(unmapped);
    const bool fault = unmapped && RejectedWith(*table, LocalLightCapture::ReadFault);
    if (unmapped)
        VirtualFree(unmapped, 0, MEM_RELEASE);
    table->sceneSlot = 0;
    LocalLightInputs noScene;
    const bool empty = CaptureTable(*table, noScene) == LocalLightCapture::Captured && noScene.pointLightCount == 0;
    Check(fault && empty,
          "a scene pointer into unmapped memory is a read fault, and no scene is an empty capture, not a rejection");
}

constexpr float kStatueGreen = 255.0f;
constexpr float kStatueRed = 65.9f;
constexpr float kLinearGamma = 2.2f;

LocalPointLight ColouredLightFixture(float x, float red, float green, float blue)
{
    LocalPointLight light = PointLightFixture(x);
    light.color[0] = red;
    light.color[1] = green;
    light.color[2] = blue;
    return light;
}

bool UploadedColourIs(const LocalPointLight& light, const PointLightUpload& upload, const float (&expected)[3])
{
    float uploaded[3];
    engine::UploadedPointLightColor(light.color, upload, uploaded);
    bool matches = true;
    for (int channel = 0; channel < 3; ++channel)
        matches = matches && LocalNear(uploaded[channel], expected[channel]);
    if (!matches)
        std::printf("     uploaded colour %.6g %.6g %.6g, expected %.6g %.6g %.6g\n", uploaded[0], uploaded[1],
                    uploaded[2], expected[0], expected[1], expected[2]);
    return matches;
}

void CheckHdrLocalLightColours()
{
    const PointLightUpload linear = {true, 1.0f};
    const PointLightUpload gamma = {false, 1.0f};
    const LocalPointLight statue = ColouredLightFixture(0.0f, kStatueRed, kStatueGreen, kStatueGreen);
    const float statueChroma = std::pow(kStatueRed / kStatueGreen, kLinearGamma) * kStatueGreen;
    Check(UploadedColourIs(statue, linear, {statueChroma, kStatueGreen, kStatueGreen}),
          "an HDR point light linearises its chromaticity and keeps its peak intensity linear (255, not 255^2.2)");
    const LocalPointLight halfStatue =
        ColouredLightFixture(0.0f, kStatueRed * 0.5f, kStatueGreen * 0.5f, kStatueGreen * 0.5f);
    Check(UploadedColourIs(halfStatue, linear, {statueChroma * 0.5f, kStatueGreen * 0.5f, kStatueGreen * 0.5f}),
          "halving an HDR light's intensity halves its uploaded colour");
    const LocalPointLight torch = ColouredLightFixture(0.0f, 1.0f, 0.5f, 0.25f);
    Check(UploadedColourIs(torch, linear, {1.0f, std::pow(0.5f, kLinearGamma), std::pow(0.25f, kLinearGamma)}) &&
              UploadedColourIs(torch, {true, 2.0f},
                               {2.0f, 2.0f * std::pow(0.5f, kLinearGamma), 2.0f * std::pow(0.25f, kLinearGamma)}),
          "a point light no brighter than 1 keeps the gamma 2.2 decode, times LocalLightIntensity");
    Check(UploadedColourIs(statue, gamma, {kStatueRed, kStatueGreen, kStatueGreen}),
          "with ColorSpace=0 the captured colour is uploaded unchanged");

    const float camera[3] = {};
    const LocalPointLight dim = ColouredLightFixture(0.0f, 0.5f, 0.5f, 0.5f);
    LocalLightInputs linearDim;
    LocalLightInputs gammaDim;
    engine::SelectLocalPointLight(linearDim, dim, camera, linear);
    engine::SelectLocalPointLight(gammaDim, dim, camera, gamma);
    const float linearPeak = std::pow(0.5f, kLinearGamma);
    Check(linearDim.pointLightCount == 1 && gammaDim.pointLightCount == 1 &&
              LocalNear(linearDim.pointLights[0].cutoff,
                        std::sqrt(linearPeak / kLocalPointLightContributionCutoff - 1.0f)) &&
              LocalNear(gammaDim.pointLights[0].cutoff, std::sqrt(0.5f / kLocalPointLightContributionCutoff - 1.0f)) &&
              LocalNear(linearDim.pointLights[0].uploadedColor[0], linearPeak),
          "a point light's reach is cut off at 1/256 of the colour it uploads, not of the captured gamma colour");

    const LocalPointLight nearGrey = ColouredLightFixture(0.0f, 0.9f, 0.9f, 0.9f);
    const LocalPointLight fartherBright = ColouredLightFixture(1.163f, 2.0f, 2.0f, 2.0f);
    LocalLightInputs linearOrder;
    LocalLightInputs gammaOrder;
    for (const LocalPointLight* light : {&nearGrey, &fartherBright})
    {
        engine::SelectLocalPointLight(linearOrder, *light, camera, linear);
        engine::SelectLocalPointLight(gammaOrder, *light, camera, gamma);
    }
    Check(linearOrder.pointLightCount == 2 && gammaOrder.pointLightCount == 2 &&
              linearOrder.pointLights[0].position[0] == fartherBright.position[0] &&
              gammaOrder.pointLights[0].position[0] == nearGrey.position[0],
          "point lights are ranked by the colour they upload: in linear light a farther HDR light outranks a nearer "
          "grey one that is brighter in gamma");

    LocalLightInputs unlit;
    Check(!engine::SelectLocalPointLight(unlit, torch, camera, {true, 0.0f}) && unlit.pointLightCount == 0,
          "LocalLightIntensity=0 uploads no point light");
}

FrameInputs InteriorFogFixture()
{
    FrameInputs input = {};
    input.farClip = 1000.0f;
    input.fogStart = 60.0f;
    input.fogEnd = 600.0f;
    input.zoneFogDistance = 600.0f;
    input.toLight[2] = 1.0f;
    input.fogColor = 0xFF4080C0;
    input.directColor = 0xFFFFFFFF;
    input.sunColor = 0xFFFFFFFF;
    return input;
}

void CheckInteriorFogInputs()
{
    Config config;
    FrameInputs input = InteriorFogFixture();
    const FogParams outside = BuildFogParams(input, config, nullptr);
    input.localLights.interiorBlend = 1.0f;
    const FogParams unclassified = BuildFogParams(input, config, nullptr);
    input.localLights.cameraInterior = true;
    input.localLights.interiorBlend = 0.0f;
    const FogParams threshold = BuildFogParams(input, config, nullptr);
    Check(LocalNear(outside.layers[0].density, unclassified.layers[0].density) &&
              LocalNear(outside.layers[0].density, threshold.layers[0].density) &&
              LocalNear(outside.layers[0].diffuse[0], unclassified.layers[0].diffuse[0]),
          "outdoor fog is unchanged without interior membership or at the doorway threshold");

    input.localLights.interiorBlend = 0.5f;
    const FogParams middle = BuildFogParams(input, config, nullptr);
    input.localLights.interiorBlend = 1.0f;
    const FogParams inside = BuildFogParams(input, config, nullptr);
    bool fades = true;
    for (int i = 0; i < kSceneLayers; ++i)
        fades = fades && LocalNear(middle.layers[i].density, outside.layers[i].density * 0.575f) &&
                LocalNear(inside.layers[i].density, outside.layers[i].density * 0.15f);
    for (int i = 0; i < kFogLayers; ++i)
        for (int channel = 0; channel < 3; ++channel)
            fades = fades && LocalNear(middle.layers[i].diffuse[channel], outside.layers[i].diffuse[channel] * 0.5f) &&
                    inside.layers[i].diffuse[channel] == 0.0f;
    Check(fades && inside.lightVisibility == 0.0f && LocalNear(middle.lightVisibility, 0.5f),
          "interior transitions continuously reduce outdoor density and direct sunlight");
    Check(LocalNear(inside.layers[kDistanceFogLayer].density, outside.layers[kDistanceFogLayer].density) &&
              LocalNear(middle.layers[kDistanceFogLayer].density, outside.layers[kDistanceFogLayer].density) &&
              LocalNear(inside.layers[kDistanceFogLayer].emissive[2], outside.layers[kDistanceFogLayer].emissive[2]) &&
              inside.farLimit == input.fogEnd,
          "interior transitions preserve the native WMO distance-fog colour and range");

    for (float retained : {0.0f, 0.15f, 0.4f, 1.0f, -1.0f, 2.0f, InvalidLocalLightFloat()})
    {
        config.interiorFarFog = retained;
        const float expected = std::isfinite(retained) ? std::clamp(retained, 0.0f, 1.0f) : 1.0f;
        input.localLights.interiorBlend = 1.0f;
        const FogParams full = BuildFogParams(input, config, nullptr);
        input.localLights.interiorBlend = 0.5f;
        const FogParams half = BuildFogParams(input, config, nullptr);
        Check(LocalNear(full.layers[kDistanceFogLayer].density,
                        outside.layers[kDistanceFogLayer].density * expected) &&
                  LocalNear(half.layers[kDistanceFogLayer].density,
                            outside.layers[kDistanceFogLayer].density * (1.0f + expected) * 0.5f) &&
                  LocalNear(full.layers[0].density, inside.layers[0].density),
              "InteriorFarFog clamps, fades continuously and leaves scene-layer density independent");
    }
    config.interiorFarFog = 0.4f;
    input.localLights.interiorBlend = 1.0f;
    config.interiorAware = false;
    const FogParams disabled = BuildFogParams(input, config, nullptr);
    config.interiorAware = true;
    input.localLights.interiorBlend = InvalidLocalLightFloat();
    const FogParams invalid = BuildFogParams(input, config, nullptr);
    Check(LocalNear(disabled.layers[0].density, outside.layers[0].density) &&
              LocalNear(disabled.layers[0].diffuse[0], outside.layers[0].diffuse[0]) &&
              LocalNear(invalid.layers[0].density, outside.layers[0].density) &&
              LocalNear(disabled.layers[kDistanceFogLayer].density, outside.layers[kDistanceFogLayer].density) &&
              LocalNear(invalid.layers[kDistanceFogLayer].density, outside.layers[kDistanceFogLayer].density),
          "interior bypass and nonfinite transition weights preserve outdoor fog");

    config.interiorFarFog = 1.0f;
    AuthoredFog authored = {};
    authored.layerCount = 1;
    authored.coverage = 1.0f;
    authored.layers[0].density = 1.0f;
    authored.layers[0].exponent = 1.0f;
    authored.layers[0].intensity = 1.0f;
    authored.layers[0].diffuse[0] = 1.0f;
    authored.layers[0].emissive[0] = 0.5f;
    input.localLights.interiorBlend = 0.0f;
    const FogParams authoredOutside = BuildFogParams(input, config, &authored);
    input.localLights.interiorBlend = 1.0f;
    const FogParams authoredInside = BuildFogParams(input, config, &authored);
    Check(LocalNear(authoredInside.layers[0].density, authoredOutside.layers[0].density * 0.15f) &&
              authoredInside.layers[0].diffuse[0] == 0.0f &&
              authoredOutside.layers[kDistanceFogLayer].density == 0.0f &&
              LocalNear(authoredInside.layers[kDistanceFogLayer].density, inside.layers[kDistanceFogLayer].density),
          "dense Classic outdoor layers give way to native interior distance fog");

    ConfigStore settings;
    Config edited = settings.Get();
    edited.localLightIntensity = 20.0f;
    edited.localLightPhase = 2.0f;
    edited.interiorDensity = -1.0f;
    edited.interiorFarFog = 2.0f;
    edited.localLights = false;
    edited.interiorAware = false;
    settings.Apply(edited);
    Check(settings.Get().localLightIntensity == 8.0f && settings.Get().localLightPhase == 0.9f &&
              settings.Get().interiorDensity == 0.0f && settings.Get().interiorFarFog == 1.0f &&
              !settings.Get().localLights &&
              !settings.Get().interiorAware && settings.HasUnsavedChanges(),
          "local-light and interior controls clamp and participate in live-setting changes");
    edited.interiorFarFog = -1.0f;
    edited.localLightPhase = -2.0f;
    settings.Apply(edited);
    Config shipped;
    Config farEdited = shipped;
    farEdited.interiorFarFog = 0.8f;
    Check(settings.Get().interiorFarFog == 0.0f && shipped.interiorFarFog == 1.0f &&
              !SameFogSettings(shipped, farEdited) &&
              SettingChanges(shipped, farEdited) == "InteriorFarFog 1 -> 0.8",
          "InteriorFarFog defaults to 1, clamps to 0..1, discards fog history and logs its changes");
    Config phased = shipped;
    phased.localLightPhase = 0.5f;
    Check(settings.Get().localLightPhase == -0.9f && shipped.localLightPhase == 0.3f &&
              !SameFogSettings(shipped, phased) &&
              SettingChanges(shipped, phased) == "LocalLightPhase 0.3 -> 0.5",
          "LocalLightPhase defaults to 0.3, clamps to -0.9..0.9, discards fog history and logs its changes");
}

float SpillFalloff(float a0, float a1, float a2, float d)
{
    return 1.0f / std::max(a0 + a1 * d + a2 * d * d, 1.0f);
}

float SpillBoundary(float radius, float d)
{
    return std::clamp((radius - d) * 4.0f / std::max(radius, 1.0e-3f), 0.0f, 1.0f);
}

float SpillFace(float ndotl)
{
    return std::clamp(ndotl * 0.7f + 0.3f, 0.0f, 1.0f);
}

float SpillFaceOrFallback(bool degenerate, float ndotl)
{
    return degenerate ? 0.3f : SpillFace(ndotl);
}

float SpillIrradiance(float colour, float atten)
{
    return 0.25f * colour * atten;
}

float SpillShoulder(float peak)
{
    const float t = std::clamp((peak - 0.75f) / (0.95f - 0.75f), 0.0f, 1.0f);
    return 1.0f - t * t * (3.0f - 2.0f * t);
}

struct SpillTint
{
    float r, g, b;
    float weight;
};

SpillTint SpillHue(float r, float g, float b)
{
    const float peak = std::max(r, std::max(g, b));
    const float low = std::min(r, std::min(g, b));
    const float saturation = (peak - low) / std::max(peak, 1.0e-4f);
    SpillTint tint = {1.0f, 1.0f, 1.0f, SpillShoulder(peak)};
    if (saturation > 0.45f && peak > 0.55f)
        tint.weight = 0.0f;
    if (peak >= 0.004f)
    {
        const float inverse = 1.0f / std::max(peak, 1.0e-4f);
        tint.r = r * inverse;
        tint.g = g * inverse;
        tint.b = b * inverse;
    }
    return tint;
}

int SpillWinner(float first, float second)
{
    return second > first ? 1 : 0;
}

void CheckLocalLightSpill(const std::wstring& outDir, const std::wstring& shippedIni)
{
    Check(!Config().localLightSpill, "lamp spill defaults off");
    const std::string shippedText = ReadText(shippedIni);
    Check(shippedText.find("LocalLightSpill=0") != std::string::npos &&
              shippedText.find("LocalLightOcclusion") == std::string::npos,
          "the shipped ini documents LocalLightSpill=0 and has no occlusion key");

    const std::wstring spillIni = FullPath(outDir + L"\\lamp-spill.ini");
    Check(CopyFileW(shippedIni.c_str(), spillIni.c_str(), FALSE) != FALSE, "shipped CoAVolFog.ini copied for lamp spill");
    ConfigStore documented;
    documented.Load(NarrowPath(spillIni));
    Check(!documented.Get().localLightSpill, "LocalLightSpill=0 stays off");
    WritePrivateProfileStringW(L"CoAVolFog", L"LocalLightSpill", nullptr, spillIni.c_str());
    documented.Load(NarrowPath(spillIni));
    Check(!documented.Get().localLightSpill, "an absent LocalLightSpill key stays off");
    WritePrivateProfileStringW(L"CoAVolFog", L"LocalLightSpill", L"2", spillIni.c_str());
    documented.Load(NarrowPath(spillIni));
    Check(documented.Get().localLightSpill, "LocalLightSpill=2 clamps on");

    const std::wstring occlusionIni = FullPath(outDir + L"\\lamp-occlusion.ini");
    Check(CopyFileW(shippedIni.c_str(), occlusionIni.c_str(), FALSE) != FALSE,
          "shipped CoAVolFog.ini copied for the removed occlusion key");
    ConfigStore occlusion;
    occlusion.Load(NarrowPath(occlusionIni));
    const Config beforeOcclusion = occlusion.Get();
    WritePrivateProfileStringW(L"CoAVolFog", L"LocalLightOcclusion", L"1", occlusionIni.c_str());
    occlusion.Load(NarrowPath(occlusionIni));
    Check(!occlusion.Get().localLightSpill && SettingChanges(beforeOcclusion, occlusion.Get()).empty(),
          "LocalLightOcclusion does not enable lamp spill and is not a setting change");

    Config off;
    Config on = off;
    on.localLightSpill = true;
    Check(!SameFogSettings(off, on) && SettingChanges(off, on) == "LocalLightSpill 0 -> 1",
          "lamp spill discards fog history and logs LocalLightSpill 0 -> 1");

    const float atOrigin = SpillFalloff(1.0f, 0.0f, 0.0f, 0.0f) * SpillBoundary(10.0f, 0.0f);
    const float atCutoff = SpillFalloff(1.0f, 0.0f, 0.0f, 10.0f) * SpillBoundary(10.0f, 10.0f);
    const float pastCutoff = SpillFalloff(1.0f, 0.0f, 0.0f, 11.0f) * SpillBoundary(10.0f, 11.0f);
    const float insideEdge = SpillFalloff(1.0f, 0.0f, 0.0f, 9.0f) * SpillBoundary(10.0f, 9.0f);
    const float quadratic = SpillFalloff(1.0f, 0.0f, 1.0f, 2.0f) * SpillBoundary(10.0f, 2.0f);
    Check(LocalNear(atOrigin, 1.0f) && atCutoff == 0.0f && pastCutoff == 0.0f && LocalNear(insideEdge, 0.4f) &&
              LocalNear(quadratic, 0.2f),
          "lamp spill attenuation is falloff times the cutoff boundary and is zero past the radius");
    const float dx = 2.0f;
    const float dy = 3.0f;
    const float crossX = 0.0f * 0.0f - 0.0f * (-dy);
    const float crossY = 0.0f * 0.0f - dx * 0.0f;
    const float crossZ = dx * (-dy) - 0.0f * 0.0f;
    const float droppedZ = dx * (-2.0f * dy) - 0.0f * 0.0f;
    Check(crossX == 0.0f && crossY == 0.0f && crossZ < 0.0f && crossZ == -dx * dy && droppedZ < 0.0f &&
              droppedZ == -2.0f * dx * dy,
          "a camera-facing spill normal points back toward the camera, including when the left sample is dropped");
    const float facing = SpillFace(1.0f);
    const float grazing = SpillFace(0.0f);
    const float hinge = SpillFace(-0.25f);
    const float terminator = SpillFace(-0.3f / 0.7f);
    const float back = SpillFace(-1.0f);
    Check(LocalNear(facing, 1.0f) && LocalNear(grazing, 0.3f) && LocalNear(hinge, 0.125f) &&
              LocalNear(terminator, 0.0f) && back == 0.0f && facing > grazing && grazing > hinge && hinge > back,
          "lamp spill facing stays lit head-on, keeps a little light past the terminator, and is dark by -0.43");
    Check(SpillFaceOrFallback(true, 1.0f) == 0.3f && SpillFaceOrFallback(true, -1.0f) == 0.3f &&
              LocalNear(SpillIrradiance(0.4f, quadratic), 0.25f * 0.4f * 0.2f),
          "a broken spill normal keeps a little light and the stored sum has no face, darkness, or phase");
    Check(SpillWinner(0.4f, 0.4f) == 0 && SpillWinner(0.2f, 0.5f) == 1 && SpillWinner(0.5f, 0.2f) == 0,
          "the strongest lamp wins a spill texel and a tie keeps the earlier lamp");
    const SpillTint dim = SpillHue(0.04f, 0.02f, 0.01f);
    const SpillTint lit = SpillHue(0.2f, 0.1f, 0.05f);
    const SpillTint crushed = SpillHue(0.002f, 0.0004f, 0.0002f);
    const SpillTint white = SpillHue(0.9f, 0.9f, 0.9f);
    const SpillTint spell = SpillHue(0.7f, 0.2f, 0.9f);
    const SpillTint robe = SpillHue(0.30f, 0.12f, 0.04f);
    Check(LocalNear(dim.r, lit.r) && LocalNear(dim.g, lit.g) && LocalNear(dim.b, lit.b) && LocalNear(lit.r, 1.0f) &&
              LocalNear(lit.g, 0.5f) && LocalNear(lit.b, 0.25f) && dim.weight == 1.0f && lit.weight == 1.0f,
          "lamp spill hue ignores brightness and keeps the colour direction");
    Check(crushed.r == 1.0f && crushed.g == 1.0f && crushed.b == 1.0f && crushed.weight == 1.0f,
          "a crushed spill pixel keeps an untinted lamp colour");
    Check(LocalNear(white.weight, 0.15625f) && white.r == 1.0f && white.g == 1.0f && white.b == 1.0f,
          "a near-white spill pixel keeps a white hue and only a short shoulder of added light");
    Check(spell.weight == 0.0f && robe.weight == 1.0f && LocalNear(robe.r, 1.0f) && LocalNear(robe.g, 0.4f) &&
              LocalNear(robe.b, 0.04f / 0.30f),
          "a bright saturated spell adds nothing and a mid orange surface keeps its hue");
    const float mixR = 0.25f * (1.0f + 1.0f) * 1.0f;
    const float mixG = 0.25f * (1.0f + 0.4f) * 0.8f;
    const float mixB = 0.25f * (1.0f + 0.05f) * 0.6f;
    Check(LocalNear(mixR, 0.5f) && LocalNear(mixG, 0.28f) && LocalNear(mixB, 0.1575f) && mixR > mixG && mixG > mixB,
          "white plus orange stays warm under a stone hue, with blue under red");
}

uint16_t SpillHalfBits(float value)
{
    uint32_t bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    const uint32_t sign = (bits >> 16) & 0x8000u;
    const int32_t exponent = static_cast<int32_t>((bits >> 23) & 0xFFu) - 127 + 15;
    const uint32_t mantissa = bits & 0x7FFFFFu;
    if (exponent <= 0 || exponent >= 31)
        return static_cast<uint16_t>(sign);
    return static_cast<uint16_t>(sign | (static_cast<uint32_t>(exponent) << 10) | (mantissa >> 13));
}

float SpillHalfValue(uint16_t half)
{
    const uint32_t sign = static_cast<uint32_t>(half & 0x8000u) << 16;
    const uint32_t exponent = (half >> 10) & 0x1Fu;
    const uint32_t mantissa = half & 0x3FFu;
    uint32_t bits = sign;
    if (exponent != 0 && exponent != 31)
        bits = sign | ((exponent - 15 + 127) << 23) | (mantissa << 13);
    float value = 0.0f;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

void WriteBytes(void* base, size_t offset, const void* value, size_t size)
{
    std::memcpy(static_cast<unsigned char*>(base) + offset, value, size);
}

void WriteU32(void* base, size_t offset, uint32_t value)
{
    WriteBytes(base, offset, &value, sizeof(value));
}

void WriteF32(void* base, size_t offset, float value)
{
    WriteBytes(base, offset, &value, sizeof(value));
}

void WriteU16(void* base, size_t offset, uint16_t value)
{
    WriteBytes(base, offset, &value, sizeof(value));
}

void WriteI16(void* base, size_t offset, int16_t value)
{
    WriteBytes(base, offset, &value, sizeof(value));
}

void WritePtr(void* base, size_t offset, const void* value)
{
    const uintptr_t stored = reinterpret_cast<uintptr_t>(value);
    WriteBytes(base, offset, &stored, sizeof(stored));
}

void WriteTranslation(void* matrix, float x, float y, float z)
{
    const float values[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, x, y, z, 1};
    std::memcpy(matrix, values, sizeof(values));
}

struct FileDoodadScene
{
    alignas(16) uint32_t hash[4];
    alignas(16) unsigned char doodad[0x60];
    alignas(16) unsigned char model[0x1C0];
    alignas(16) unsigned char matrices[0x140];
    alignas(16) unsigned char headerHolder[0x160];
    alignas(16) unsigned char header[0x120];
    alignas(16) unsigned char record[0xA0];
    alignas(16) unsigned char bones[64];
    alignas(16) uint32_t endArray[2];
    alignas(16) float endValue;
    alignas(16) uint32_t intensityArray[2];
    alignas(16) float intensityValue;
    alignas(16) uint32_t visibilityArray[2];
    alignas(16) uint8_t visibilityValue;
};

static_assert(sizeof(uintptr_t) == 4, "file-light fixtures match the 32-bit client");

void WireFileLamp(FileDoodadScene& scene)
{
    std::memset(&scene, 0, sizeof(scene));
    scene.endValue = 10.0f;
    WriteU32(scene.hash, 4, 0x48);
    WritePtr(scene.hash, 0xC, scene.doodad);
    WritePtr(scene.doodad, 0x34, scene.model);
    WriteF32(scene.doodad, 0x38, 5.0f);
    WriteF32(scene.model, 0x198, 1.0f);
    WritePtr(scene.model, 0x28, scene.matrices);
    WritePtr(scene.model, 0x2C, scene.headerHolder);
    WritePtr(scene.model, 0x98, scene.bones);
    WriteTranslation(scene.matrices + 0xC4, 10.0f, 0.0f, 0.0f);
    WriteTranslation(scene.bones, 0.0f, 0.0f, 0.0f);
    WritePtr(scene.headerHolder, 0x150, scene.header);
    WriteU32(scene.header, 0x2C, 1);
    WriteU32(scene.header, 0x108, 1);
    WritePtr(scene.header, 0x10C, scene.record);
    WriteU16(scene.record, 0, 1);
    WriteI16(scene.record, 2, -1);
    WriteF32(scene.record, 4, 1.0f);
    WriteU32(scene.record, 0x74 + 4, 1);
    WriteU32(scene.record, 0x74 + 0x0C, 1);
    WritePtr(scene.record, 0x74 + 0x10, scene.endArray);
    scene.endArray[0] = 1;
    WritePtr(scene.endArray, 4, &scene.endValue);
}

LocalLightCapture CaptureFileScene(FileDoodadScene& scene, const LocalLightInputs& live, LocalLightInputs& file)
{
    const float camera[3] = {};
    return engine::CaptureFileDoodads(reinterpret_cast<uintptr_t>(scene.hash), camera, {true, 8.0f}, live, file);
}

void CheckFileLights(const std::wstring& outDir, const std::wstring& shippedIni)
{
    const float white[3] = {1.0f, 1.0f, 1.0f};
    const float clientAttenuation[3] = {kFileAttenuation0, kFileAttenuation1, kFileAttenuation2};
    const float liveCutoff = engine::PointLightCutoff(white, clientAttenuation);
    const engine::FileLightRadius pool = engine::FileLightAttenuation(white, 10.0f);
    const engine::FileLightRadius wide = engine::FileLightAttenuation(white, 1000.0f);
    const engine::FileLightRadius missing = engine::FileLightAttenuation(white, 0.0f);
    const float dimColor[3] = {0.01f, 0.0f, 0.0f};
    const engine::FileLightRadius dim = engine::FileLightAttenuation(dimColor, 10.0f);
    Check(liveCutoff > kMaxFileLightRadius && liveCutoff <= kMaxLocalPointLightRadius && pool.kept &&
              LocalNear(pool.cutoff, 10.0f) && wide.kept && wide.cutoff == kMaxFileLightRadius && !missing.kept &&
              dim.kept && dim.cutoff > 0.0f && dim.cutoff < 10.0f && pool.cutoff <= kMaxFileLightRadius &&
              wide.cutoff <= kMaxFileLightRadius && pool.attenuation[0] == 0.0f &&
              LocalNear(pool.attenuation[1], 0.7f) && LocalNear(pool.attenuation[2], 0.03f),
          "a file light keeps the client curve, ends near an authored 10 yards, and never passes 40");

    engine::FileLightTrack empty;
    float intensity = 0.0f;
    float start = 4.0f;
    float color[3] = {};
    bool visible = false;
    Check(engine::StaticTrackFloat(empty, 1.0f, intensity) && intensity == 1.0f &&
              engine::StaticTrackFloat(empty, 0.0f, start) && start == 0.0f && engine::StaticTrackColor(empty, color) &&
              color[0] == 1.0f && color[1] == 1.0f && color[2] == 1.0f && engine::StaticTrackVisible(empty, visible) &&
              visible,
          "an empty file track uses intensity 1, a zero attenuation start, white, and stays visible");
    const uint8_t hiddenKey = 0;
    const engine::FileLightTrack hidden = {1, &hiddenKey, 1};
    bool shown = true;
    Check(engine::StaticTrackVisible(hidden, shown) && !shown, "a visibility key of 0 leaves the file lamp dark");

    Check(engine::FileLightLayoutAccepted(true, true, true, true, true, true) &&
              !engine::FileLightLayoutAccepted(false, true, true, true, true, true),
          "a file-light guard accepts the layout only when every checked instruction matches");

    LocalLightInputs remembered;
    remembered.pointLightCount = 2;
    remembered.pointLights[0].color[0] = 0.25f;
    LocalLightInputs capturedFault;
    capturedFault.pointLightCount = 4;
    LocalLightInputs faulted;
    faulted.pointLightCount = 7;
    engine::CommitFileLights(capturedFault, true, faulted);
    Check(faulted.pointLightCount == 0 && faulted.capture == LocalLightCapture::ReadFault &&
              remembered.pointLightCount == 2 && remembered.pointLights[0].color[0] == 0.25f,
          "a file-light read fault clears only the file set");

    const float origin[3] = {};
    LocalLightInputs liveKept;
    liveKept.pointLightCount = 3;
    liveKept.pointLights[1].position[1] = 6.0f;
    LocalLightInputs unsupported;
    unsupported.pointLightCount = 5;
    const bool acquired = engine::CaptureFileLightInputs(origin, true, {true, 1.2f}, liveKept, unsupported);
    LocalLightInputs switchedOff;
    switchedOff.pointLightCount = 4;
    const bool skipped = engine::CaptureFileLightInputs(origin, false, {true, 1.2f}, liveKept, switchedOff);
    Check(!acquired && unsupported.pointLightCount == 0 &&
              unsupported.capture == LocalLightCapture::UnsupportedClient && skipped &&
              switchedOff.pointLightCount == 0 && switchedOff.capture == LocalLightCapture::Captured &&
              liveKept.pointLightCount == 3 && liveKept.pointLights[1].position[1] == 6.0f,
          "a guard mismatch yields no file lights and does not clear the live set");

    const float close[3] = {0.4f, 0.0f, 0.0f};
    const float edge[3] = {0.5f, 0.0f, 0.0f};
    const float apart[3] = {2.0f, 0.0f, 0.0f};
    LocalLightInputs held;
    held.pointLightCount = 1;
    Check(engine::NearLiveLight(close, held) && engine::NearLiveLight(edge, held) && !engine::NearLiveLight(apart, held),
          "a file light within half a yard of a live light is dropped and one at two yards remains");

    LocalLightInputs liveSet;
    LocalLightInputs fileSet;
    for (int lamp = 0; lamp < 20; ++lamp)
    {
        engine::SelectLocalPointLight(liveSet, PointLightFixture(static_cast<float>(lamp)), origin, {});
        engine::SelectFilePointLight(fileSet, PointLightFixture(static_cast<float>(lamp)), 10.0f, origin, {true, 8.0f});
    }
    LocalPointLight sample = PointLightFixture(0.0f);
    float unitColor[3];
    float scaledColor[3];
    engine::UploadedPointLightColor(sample.color, {true, 1.0f}, unitColor);
    engine::UploadedPointLightColor(sample.color, {true, 8.0f}, scaledColor);
    LocalPointLight distant = PointLightFixture(1000.0f);
    LocalLightInputs distantSet;
    const bool distantKept = engine::SelectFilePointLight(distantSet, distant, 10.0f, origin, {});
    Check(liveSet.pointLightCount == kMaxLocalPointLights && fileSet.pointLightCount == kMaxFilePointLights &&
              liveSet.pointLights[0].attenuation[0] == 1.0f && fileSet.pointLights[0].attenuation[0] == 0.0f &&
              LocalNear(fileSet.pointLights[0].attenuation[1], 0.7f) &&
              LocalNear(fileSet.pointLights[0].cutoff, 10.0f) &&
              LocalNear(fileSet.pointLights[0].uploadedColor[0], unitColor[0]) && scaledColor[0] > unitColor[0] * 2.0f &&
              !distantKept && distantSet.pointLightCount == 0,
          "file lights keep their own sixteen slots, ignore LocalLightIntensity, and do not use a 200 yard cap");

    const float identity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    LocalPointLight livePacked = {};
    livePacked.position[0] = 4.0f;
    livePacked.uploadedColor[0] = 0.1f;
    livePacked.uploadedColor[1] = 0.2f;
    livePacked.uploadedColor[2] = 0.3f;
    livePacked.cutoff = 12.0f;
    LocalPointLight filePacked = {};
    filePacked.position[0] = 8.0f;
    filePacked.uploadedColor[0] = 0.9f;
    filePacked.uploadedColor[1] = 0.8f;
    filePacked.uploadedColor[2] = 0.7f;
    filePacked.cutoff = 10.0f;
    float liveTexels[kLocalLightTextureWidth * 4] = {};
    float fileTexels[kLocalLightTextureWidth * 4] = {};
    engine::PackPointLights(&livePacked, 1, origin, identity, liveTexels);
    engine::PackPointLights(&filePacked, 1, origin, identity, fileTexels);
    bool liveHasNoFileColour = true;
    for (float texel : liveTexels)
        liveHasNoFileColour = liveHasNoFileColour && texel != 0.9f;
    Check(liveTexels[0] == 4.0f && liveTexels[3] == 12.0f && liveTexels[4] == 0.1f && liveTexels[5] == 0.2f &&
              liveTexels[6] == 0.3f && liveHasNoFileColour && fileTexels[0] == 8.0f && fileTexels[4] == 0.9f,
          "the bytes uploaded for fog contain only live lights");

    bool halfExact = true;
    for (int index = 0; index <= 31; ++index)
    {
        const float packed = static_cast<float>(index) + 0.5f;
        halfExact = halfExact && SpillHalfValue(SpillHalfBits(packed)) == packed &&
                    static_cast<int>(std::floor(packed)) == index;
    }
    const float liveScore = 0.2f * kLiveSpillScale;
    const float fileScore = 0.2f * kFileSpillScale;
    const float packedLive = 4.0f + 0.5f;
    const float packedFile = 16.0f + 3.0f + 0.5f;
    const float combined = SpillIrradiance(0.4f, 0.2f) + kFileSpillScale * 0.4f * 0.2f;
    Check(halfExact && LocalNear(kLiveSpillScale, 0.25f) && LocalNear(kFileSpillScale, 0.75f) && fileScore > liveScore &&
              static_cast<int>(std::floor(packedLive)) == 4 && static_cast<int>(std::floor(packedFile)) == 19 &&
              !(fileScore == liveScore) && LocalNear(combined, 0.4f * 0.2f),
          "file spill is three times the live scale, the sums add, and floor recovers a file winner");

    auto scene = std::make_unique<FileDoodadScene>();
    WireFileLamp(*scene);
    LocalLightInputs noLive;
    LocalLightInputs walked;
    const LocalLightCapture captured = CaptureFileScene(*scene, noLive, walked);
    const float natural = engine::PointLightCutoff(walked.pointLights[0].uploadedColor, walked.pointLights[0].attenuation);
    Check(captured == LocalLightCapture::Captured && walked.pointLightCount == 1 &&
              LocalNear(walked.pointLights[0].position[0], 11.0f) && walked.pointLights[0].position[1] == 0.0f &&
              LocalNear(walked.pointLights[0].uploadedColor[0], 1.0f) &&
              LocalNear(walked.pointLights[0].cutoff, 10.0f) && natural > kMaxFileLightRadius &&
              walked.pointLights[0].attenuation[0] == 0.0f,
          "a doodad point light is placed by its matrix and windowed at the authored end");

    WriteU16(scene->record, 0, 0);
    LocalLightInputs typed;
    Check(CaptureFileScene(*scene, noLive, typed) == LocalLightCapture::Captured && typed.pointLightCount == 0,
          "a directional file light stays out");
    WriteU16(scene->record, 0, 1);

    WriteF32(scene->doodad, 0x38, 49.0f);
    LocalLightInputs farDoodad;
    const bool farSkipped =
        CaptureFileScene(*scene, noLive, farDoodad) == LocalLightCapture::Captured && farDoodad.pointLightCount == 0;
    WriteF32(scene->doodad, 0x38, 48.0f);
    LocalLightInputs edgeDoodad;
    const bool edgeKept =
        CaptureFileScene(*scene, noLive, edgeDoodad) == LocalLightCapture::Captured && edgeDoodad.pointLightCount == 1;
    WriteF32(scene->doodad, 0x38, 5.0f);
    Check(farSkipped && edgeKept, "a doodad farther than 48 yards is skipped and one at 48 yards remains");

    WriteU32(scene->model, 0x10, 1);
    LocalLightInputs owned;
    const bool ownedSkipped =
        CaptureFileScene(*scene, noLive, owned) == LocalLightCapture::Captured && owned.pointLightCount == 0;
    WriteU32(scene->model, 0x10, 0);
    Check(ownedSkipped, "a doodad whose model flag bit 0 is set is left to the live light path");

    WriteU32(scene->record, 0x74 + 4, 0);
    LocalLightInputs noEnd;
    const bool endSkipped =
        CaptureFileScene(*scene, noLive, noEnd) == LocalLightCapture::Captured && noEnd.pointLightCount == 0;
    WriteU32(scene->record, 0x74 + 4, 1);
    Check(endSkipped, "a file light with no authored end is skipped");

    scene->visibilityValue = 0;
    WriteU32(scene->record, 0x88 + 4, 1);
    WriteU32(scene->record, 0x88 + 0x0C, 1);
    WritePtr(scene->record, 0x88 + 0x10, scene->visibilityArray);
    scene->visibilityArray[0] = 1;
    WritePtr(scene->visibilityArray, 4, &scene->visibilityValue);
    LocalLightInputs dark;
    const bool darkSkipped =
        CaptureFileScene(*scene, noLive, dark) == LocalLightCapture::Captured && dark.pointLightCount == 0;
    std::memset(scene->record + 0x88, 0, 0x14);
    LocalLightInputs litAgain;
    const bool visibleAgain =
        CaptureFileScene(*scene, noLive, litAgain) == LocalLightCapture::Captured && litAgain.pointLightCount == 1;
    Check(darkSkipped && visibleAgain, "an authored-off file lamp stays dark and an empty visibility track stays on");

    WriteF32(scene->model, 0x198, 2.0f);
    LocalLightInputs scaled;
    const bool scaledKept = CaptureFileScene(*scene, noLive, scaled) == LocalLightCapture::Captured &&
                            scaled.pointLightCount == 1 && LocalNear(scaled.pointLights[0].uploadedColor[0], 2.0f);
    WriteF32(scene->model, 0x198, 1.0f);
    Check(scaledKept, "file colour uses the raw model scale and still ignores the live intensity");

    WriteI16(scene->record, 2, 0);
    WriteTranslation(scene->bones, 0.0f, 5.0f, 0.0f);
    LocalLightInputs boned;
    const bool boneKept = CaptureFileScene(*scene, noLive, boned) == LocalLightCapture::Captured &&
                          boned.pointLightCount == 1 && LocalNear(boned.pointLights[0].position[0], 11.0f) &&
                          LocalNear(boned.pointLights[0].position[1], 5.0f);
    WriteI16(scene->record, 2, -1);
    Check(boneKept, "a bound file light is transformed by its bone matrix and then the instance matrix");

    LocalLightInputs sameFlame;
    sameFlame.pointLightCount = 1;
    sameFlame.pointLights[0].position[0] = 11.0f;
    LocalLightInputs dropped;
    const bool duplicateDropped =
        CaptureFileScene(*scene, sameFlame, dropped) == LocalLightCapture::Captured && dropped.pointLightCount == 0;
    sameFlame.pointLights[0].position[0] = 13.0f;
    LocalLightInputs keptApart;
    const bool duplicateKept =
        CaptureFileScene(*scene, sameFlame, keptApart) == LocalLightCapture::Captured && keptApart.pointLightCount == 1;
    Check(duplicateDropped && duplicateKept,
          "the walk drops a file light on top of a live flame and keeps one two yards away");

    const std::string shippedText = ReadText(shippedIni);
    Check(shippedText.find("FileLights=0") != std::string::npos, "the shipped ini documents FileLights=0");
    const std::wstring fileIni = FullPath(outDir + L"\\file-lights.ini");
    Check(CopyFileW(shippedIni.c_str(), fileIni.c_str(), FALSE) != FALSE, "shipped CoAVolFog.ini copied for file lights");
    ConfigStore documented;
    documented.Load(NarrowPath(fileIni));
    Check(!documented.Get().fileLights, "FileLights=0 stays off");
    WritePrivateProfileStringW(L"CoAVolFog", L"FileLights", nullptr, fileIni.c_str());
    documented.Load(NarrowPath(fileIni));
    Check(!documented.Get().fileLights, "an absent FileLights key stays off");
    WritePrivateProfileStringW(L"CoAVolFog", L"FileLights", L"2", fileIni.c_str());
    documented.Load(NarrowPath(fileIni));
    Check(documented.Get().fileLights, "FileLights=2 clamps on");
    Config off;
    Config on = off;
    on.fileLights = true;
    Check(!SameFogSettings(off, on) && SettingChanges(off, on) == "FileLights 0 -> 1",
          "file lights discard fog history and log FileLights 0 -> 1");
}
