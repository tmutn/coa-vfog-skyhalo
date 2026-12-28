#pragma once

#include <cstdint>

constexpr uint32_t kMaxLivePointLights = 16;
constexpr uint32_t kClientFogLights = 8;
constexpr uint32_t kViewMapLights = 24;
constexpr uint32_t kProximityMapLights = 8;
constexpr uint32_t kMaxLocalPointLights = kClientFogLights + kViewMapLights + kProximityMapLights;
constexpr uint32_t kLocalLightTextureWidth = 128;
constexpr float kFarFogLodYards = 80.0f;
constexpr float kFileLiveYieldYards = 2.0f;
constexpr uint32_t kFileViewNearSeats = 16;
constexpr uint32_t kFileViewFarSeats = 8;
constexpr uint32_t kNotedWmoGroups = 4;
static_assert(kMaxLocalPointLights * 3 <= kLocalLightTextureWidth,
              "each selected point light occupies three texels");
static_assert(kFileViewNearSeats + kFileViewFarSeats == kViewMapLights, "view seats split near and far");
static_assert(kProximityMapLights + kViewMapLights == 32u, "file fog seats stay within the march");
constexpr float kLocalPointLightContributionCutoff = 1.0f / 256.0f;
constexpr float kMaxLocalPointLightRadius = 200.0f;
constexpr float kLocalLightGamma = 2.2f;

struct PointLightUpload
{
    bool linear = true;
    float intensity = 1.0f;
    float scatterPhase = 0.0f;
};

struct LocalPointLight
{
    float position[3] = {};
    float color[3] = {};
    float attenuation[3] = {};
    float uploadedColor[3] = {};
    float cutoff = 0.0f;
    float scatterPhase = 0.0f;
    uint32_t enabled = 1;
    uint32_t farStep = 0;
    uintptr_t nativeId = 0;
};

enum class LocalLightCapture : uint32_t
{
    Captured,
    UnsupportedClient,
    CameraOutOfRange,
    DamagedTable,
    DisabledLight,
    NonPointLight,
    TableChanged,
    ReadFault,
    InteriorRejected,
};

struct LocalLightInputs
{
    LocalPointLight pointLights[kMaxLocalPointLights] = {};
    uint32_t pointLightCount = 0;
    uint32_t mapLightCount = 0;
    uint32_t mapRecordCount = 0;
    float interiorBlend = 0.0f;
    bool cameraInterior = false;
    uint32_t wmoGroupCount = 0;
    uint32_t wmoGroup[kNotedWmoGroups] = {};
    LocalLightCapture capture = LocalLightCapture::Captured;
};

namespace engine
{
void UploadedPointLightColor(const float captured[3], const PointLightUpload& upload, float uploaded[3]);
float PointLightCutoff(const float color[3], const float attenuation[3]);
double LightPriority(const LocalPointLight& light, const float cameraPosition[3]);
bool Precedes(const LocalPointLight& a, const LocalPointLight& b, const float cameraPosition[3]);
bool SelectLocalPointLight(LocalLightInputs& out, const LocalPointLight& light, const float cameraPosition[3],
                           const PointLightUpload& upload);
bool OfferClientFogNode(const LocalPointLight& light, const float cameraPosition[3], const PointLightUpload& upload);
const char* LocalLightCaptureName(LocalLightCapture capture);
LocalLightCapture CapturePointLightTable(uintptr_t sceneSlot, const float cameraPosition[3],
                                         const PointLightUpload& upload, LocalLightInputs& out);
bool CaptureLocalLightInputs(const float cameraPosition[3], bool withPointLights, const PointLightUpload& upload,
                             LocalLightInputs& out);
bool CameraInteriorBlocksShadowAim();
}
