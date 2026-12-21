#pragma once

#include <cstdint>

constexpr uint32_t kMaxLocalPointLights = 16;
constexpr uint32_t kMaxFilePointLights = 16;
constexpr uint32_t kLocalLightTextureWidth = 64;
static_assert(kMaxLocalPointLights * 3 <= kLocalLightTextureWidth,
              "each selected point light occupies three texels");
static_assert(kMaxFilePointLights * 3 <= kLocalLightTextureWidth,
              "each file point light occupies three texels");
constexpr float kLocalPointLightContributionCutoff = 1.0f / 256.0f;
constexpr float kMaxLocalPointLightRadius = 200.0f;
constexpr float kLocalLightGamma = 2.2f;
constexpr float kLiveSpillScale = 0.25f;
constexpr float kFileSpillScale = 0.75f;
constexpr float kFileAttenuation0 = 0.0f;
constexpr float kFileAttenuation1 = 0.7f;
constexpr float kFileAttenuation2 = 0.03f;
constexpr float kMaxFileLightRadius = 40.0f;
constexpr float kFileLightCullYards = 48.0f;
constexpr float kFileLightDuplicateYards = 0.5f;

struct PointLightUpload
{
    bool linear = true;
    float intensity = 1.0f;
};

struct LocalPointLight
{
    float position[3] = {};
    float color[3] = {};
    float attenuation[3] = {};
    float uploadedColor[3] = {};
    float cutoff = 0.0f;
    uint32_t enabled = 1;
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
    float interiorBlend = 0.0f;
    bool cameraInterior = false;
    LocalLightCapture capture = LocalLightCapture::Captured;
};

namespace engine
{
void UploadedPointLightColor(const float captured[3], const PointLightUpload& upload, float uploaded[3]);
float PointLightCutoff(const float color[3], const float attenuation[3]);
bool SelectLocalPointLight(LocalLightInputs& out, const LocalPointLight& light, const float cameraPosition[3],
                           const PointLightUpload& upload);
const char* LocalLightCaptureName(LocalLightCapture capture);
LocalLightCapture CapturePointLightTable(uintptr_t sceneSlot, const float cameraPosition[3],
                                         const PointLightUpload& upload, LocalLightInputs& out);
bool CaptureLocalLightInputs(const float cameraPosition[3], bool withPointLights, const PointLightUpload& upload,
                             LocalLightInputs& out);

struct FileLightTrack
{
    uint32_t timestampCount = 0;
    const void* values = nullptr;
    uint32_t valueCount = 0;
};

struct FileLightRadius
{
    float attenuation[3] = {kFileAttenuation0, kFileAttenuation1, kFileAttenuation2};
    float cutoff = 0.0f;
    bool kept = false;
};

bool StaticTrackVisible(const FileLightTrack& track, bool& visible);
bool StaticTrackFloat(const FileLightTrack& track, float fallback, float& out);
bool StaticTrackColor(const FileLightTrack& track, float out[3]);
FileLightRadius FileLightAttenuation(const float uploadedColor[3], float authoredEnd);
bool NearLiveLight(const float position[3], const LocalLightInputs& live);
bool FileLightLayoutAccepted(bool hashImmediate, bool firstCreateSite, bool secondCreateSite, bool doodadPosition,
                             bool flagTest, bool listInsert);
void CommitFileLights(const LocalLightInputs& captured, bool readFault, LocalLightInputs& file);
bool SelectFilePointLight(LocalLightInputs& out, const LocalPointLight& light, float authoredEnd,
                          const float cameraPosition[3], const PointLightUpload& upload);
void PackPointLights(const LocalPointLight* lights, uint32_t count, const float camera[3], const float view[16],
                     float* texels);
LocalLightCapture CaptureFileDoodads(uintptr_t hashObject, const float cameraPosition[3], const PointLightUpload& upload,
                                     const LocalLightInputs& live, LocalLightInputs& out);
bool CaptureFileLightInputs(const float cameraPosition[3], bool withFileLights, const PointLightUpload& upload,
                            const LocalLightInputs& live, LocalLightInputs& file);
}
