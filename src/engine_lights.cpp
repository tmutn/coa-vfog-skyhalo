#include "engine_lights.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>

namespace
{
constexpr uintptr_t kClientImageBase = 0x00400000;
constexpr uint32_t kClientTimestamp = 0x4C2452FE;
constexpr uintptr_t kWorldM2Scene = 0x00CD754C;
constexpr uintptr_t kScenePointLightBuckets = 0x24;
constexpr uint32_t kPointLightBucketCount = 4096;
constexpr uint32_t kMaxPointLightBucketNodes = 512;
constexpr uint32_t kMaxPointLightNodes = 8192;
constexpr uint32_t kNativePointLightType = 1;
constexpr float kMaxWorldCoordinate = 1000000.0f;
constexpr float kMaxLightComponent = 10000.0f;
constexpr float kMaxUploadedLightComponent = 1000000.0f;
constexpr float kMaxAttenuationCoefficient = 1000000.0f;
constexpr uintptr_t kCameraWmoInstance = 0x00CD87A4;
constexpr uintptr_t kCameraWmoGroupCount = 0x00CDB0D8;
constexpr uintptr_t kCameraWmoGroupIds = 0x00CDB0DC;
constexpr uintptr_t kCameraInteriorFogBlend = 0x00D38B9C;
constexpr uintptr_t kWmoInstanceRoot = 0xF4;
constexpr uintptr_t kWmoRootLoaded = 0x1E0;
constexpr uintptr_t kWmoRootGroupCount = 0x1F4;
constexpr uintptr_t kWmoRootGroups = 0x1F8;
constexpr uintptr_t kWmoGroupLoaded = 0x198;
constexpr uintptr_t kWmoGroupFlags = 0x30;
constexpr uint32_t kWmoExteriorFogFlags = 0x48;
constexpr uint32_t kMaxCameraWmoGroups = 64;
constexpr uint32_t kMaxWmoGroups = 4096;

struct NativePointLight
{
    uintptr_t scene;
    uint32_t frameStamp;
    uint32_t type;
    float position[3];
    float viewPosition[3];
    float direction[3];
    float ambient[3];
    float color[3];
    float specular[3];
    float attenuation[3];
    uint32_t enabled;
    uintptr_t previousLink;
    uintptr_t next;
};

static_assert(sizeof(NativePointLight) == 0x6C);
static_assert(offsetof(NativePointLight, position) == 0xC);
static_assert(offsetof(NativePointLight, color) == 0x3C);
static_assert(offsetof(NativePointLight, attenuation) == 0x54);
static_assert(offsetof(NativePointLight, enabled) == 0x60);
static_assert(offsetof(NativePointLight, next) == 0x68);

template <typename T>
T Read(uintptr_t address)
{
    T value;
    std::memcpy(&value, reinterpret_cast<const void*>(address), sizeof(value));
    return value;
}

bool ValidPointer(uintptr_t address, size_t size)
{
    return address >= 0x10000 && !(address & 3) && address < 0xFFF00000 && size <= 0xFFF00000 - address;
}

bool ValidVector(const float values[3], float minimum, float maximum)
{
    for (int i = 0; i < 3; ++i)
        if (!std::isfinite(values[i]) || values[i] < minimum || values[i] > maximum)
            return false;
    return true;
}

double SquaredDistance(const float a[3], const float b[3])
{
    double result = 0.0;
    for (int i = 0; i < 3; ++i)
    {
        const double delta = static_cast<double>(a[i]) - b[i];
        result += delta * delta;
    }
    return result;
}

float PeakColor(const float color[3])
{
    return std::max(color[0], std::max(color[1], color[2]));
}

float LinearChannel(float channel, float peak)
{
    const float gammaChannel = std::max(channel, 0.0f);
    if (peak <= 1.0f)
        return std::pow(gammaChannel, kLocalLightGamma);
    return std::pow(gammaChannel / peak, kLocalLightGamma) * peak;
}

double LightPriority(const LocalPointLight& light, const float cameraPosition[3])
{
    const double distanceSquared = SquaredDistance(light.position, cameraPosition);
    const double denominator = light.attenuation[0] + light.attenuation[1] * std::sqrt(distanceSquared) +
                               light.attenuation[2] * distanceSquared;
    return PeakColor(light.uploadedColor) / std::max(denominator, 1.0);
}

bool Precedes(const LocalPointLight& a, const LocalPointLight& b, const float cameraPosition[3])
{
    const double aPriority = LightPriority(a, cameraPosition);
    const double bPriority = LightPriority(b, cameraPosition);
    if (aPriority != bPriority)
        return aPriority > bPriority;
    for (int i = 0; i < 3; ++i)
        if (a.position[i] != b.position[i])
            return a.position[i] < b.position[i];
    for (int i = 0; i < 3; ++i)
        if (a.color[i] != b.color[i])
            return a.color[i] > b.color[i];
    for (int i = 0; i < 3; ++i)
        if (a.attenuation[i] != b.attenuation[i])
            return a.attenuation[i] < b.attenuation[i];
    return false;
}

template <size_t Size>
bool Matches(uintptr_t address, const unsigned char (&expected)[Size])
{
    return std::memcmp(reinterpret_cast<const void*>(address), expected, Size) == 0;
}

bool SupportedLayoutUnsafe()
{
    const auto* base = reinterpret_cast<const unsigned char*>(GetModuleHandleA(nullptr));
    if (reinterpret_cast<uintptr_t>(base) != kClientImageBase)
        return false;
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew < 0 || dos->e_lfanew > 0x1000)
        return false;
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->FileHeader.TimeDateStamp != kClientTimestamp ||
        nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR32_MAGIC)
        return false;
    const unsigned char sceneLoad[] = {0x8B, 0x3D, 0x4C, 0x75, 0xCD, 0x00};
    const unsigned char pointTypeAndBuckets[] = {
        0x83, 0x7E, 0x08, 0x01, 0x0F, 0x85, 0xC6, 0x00, 0x00, 0x00, 0x83, 0x78, 0x24, 0x00};
    const unsigned char pointLinks[] = {0x8D, 0x0C, 0xB8, 0x89, 0x4E, 0x64, 0x8B, 0x09, 0x8B, 0x56, 0x64};
    const unsigned char attenuationUpload[] = {
        0xD9, 0x40, 0x54, 0xD9, 0x5D, 0xD0, 0xD9, 0x40, 0x58, 0xD9, 0x5D, 0xD4, 0xD9, 0x40, 0x5C};
    const unsigned char interiorBlendStore[] = {0xD9, 0x15, 0x9C, 0x8B, 0xD3, 0x00};
    const unsigned char cameraGroups[] = {0x8B, 0x0D, 0xDC, 0xB0, 0xCD, 0x00, 0x8B, 0x14, 0xB1};
    const unsigned char interiorFlags[] = {0xF6, 0x40, 0x30, 0x48, 0x75, 0x23};
    const unsigned char loadedGroups[] = {
        0x83, 0xB9, 0xE0, 0x01, 0x00, 0x00, 0x00, 0x74, 0x19, 0x8B, 0x45, 0x08,
        0x8B, 0x84, 0x81, 0xF8, 0x01, 0x00, 0x00};
    return Matches(0x004F90EC, sceneLoad) && Matches(0x00834C8D, pointTypeAndBuckets) &&
           Matches(0x00834D3C, pointLinks) && Matches(0x00835539, attenuationUpload) &&
           Matches(0x007F1931, interiorBlendStore) && Matches(0x007A11B0, cameraGroups) &&
           Matches(0x007A11C7, interiorFlags) && Matches(0x007AEA83, loadedGroups);
}

bool SupportedLayout()
{
    __try
    {
        return SupportedLayoutUnsafe();
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

LocalLightCapture NativeLightRejection(const NativePointLight& native, uintptr_t scene, uintptr_t previousLink)
{
    if (native.scene != scene || native.previousLink != previousLink)
        return LocalLightCapture::DamagedTable;
    if (native.type != kNativePointLightType)
        return LocalLightCapture::NonPointLight;
    if (!native.enabled)
        return LocalLightCapture::DisabledLight;
    return LocalLightCapture::Captured;
}

LocalLightCapture CapturePointLightsUnsafe(uintptr_t sceneSlot, const float cameraPosition[3],
                                           const PointLightUpload& upload, LocalLightInputs& out)
{
    const uintptr_t scene = Read<uintptr_t>(sceneSlot);
    if (!scene)
        return LocalLightCapture::Captured;
    if (!ValidPointer(scene, kScenePointLightBuckets + sizeof(uintptr_t)))
        return LocalLightCapture::DamagedTable;
    const uintptr_t buckets = Read<uintptr_t>(scene + kScenePointLightBuckets);
    if (!buckets)
        return LocalLightCapture::Captured;
    if (!ValidPointer(buckets, kPointLightBucketCount * sizeof(uintptr_t)))
        return LocalLightCapture::DamagedTable;
    uint32_t nodeCount = 0;
    for (uint32_t bucket = 0; bucket < kPointLightBucketCount; ++bucket)
    {
        uintptr_t previousLink = buckets + bucket * sizeof(uintptr_t);
        uintptr_t address = Read<uintptr_t>(previousLink);
        uint32_t bucketNodes = 0;
        while (address)
        {
            if (++bucketNodes > kMaxPointLightBucketNodes || ++nodeCount > kMaxPointLightNodes ||
                !ValidPointer(address, sizeof(NativePointLight)))
                return LocalLightCapture::DamagedTable;
            const NativePointLight native = Read<NativePointLight>(address);
            const LocalLightCapture rejection = NativeLightRejection(native, scene, previousLink);
            if (rejection != LocalLightCapture::Captured)
                return rejection;
            LocalPointLight light;
            std::memcpy(light.position, native.position, sizeof(light.position));
            std::memcpy(light.color, native.color, sizeof(light.color));
            std::memcpy(light.attenuation, native.attenuation, sizeof(light.attenuation));
            light.enabled = native.enabled;
            light.nativeId = address;
            engine::SelectLocalPointLight(out, light, cameraPosition, upload);
            previousLink = address + offsetof(NativePointLight, next);
            address = native.next;
        }
    }
    const bool unchanged =
        Read<uintptr_t>(sceneSlot) == scene && Read<uintptr_t>(scene + kScenePointLightBuckets) == buckets;
    return unchanged ? LocalLightCapture::Captured : LocalLightCapture::TableChanged;
}

bool CaptureInteriorUnsafe(LocalLightInputs& out)
{
    const uintptr_t instance = Read<uintptr_t>(kCameraWmoInstance);
    const uint32_t count = Read<uint32_t>(kCameraWmoGroupCount);
    if (!instance || !count)
        return true;
    if (count > kMaxCameraWmoGroups || !ValidPointer(instance, kWmoInstanceRoot + sizeof(uintptr_t)))
        return false;
    const uintptr_t root = Read<uintptr_t>(instance + kWmoInstanceRoot);
    if (!ValidPointer(root, kWmoRootGroups) || !Read<uint32_t>(root + kWmoRootLoaded))
        return false;
    const uint32_t groupCount = Read<uint32_t>(root + kWmoRootGroupCount);
    const uintptr_t ids = Read<uintptr_t>(kCameraWmoGroupIds);
    if (!groupCount || groupCount > kMaxWmoGroups || !ValidPointer(ids, count * sizeof(uint32_t)) ||
        !ValidPointer(root, kWmoRootGroups + groupCount * sizeof(uintptr_t)))
        return false;
    for (uint32_t i = 0; i < count; ++i)
    {
        const uint32_t groupId = Read<uint32_t>(ids + i * sizeof(uint32_t));
        if (groupId >= groupCount)
            return false;
        const uintptr_t group = Read<uintptr_t>(root + kWmoRootGroups + groupId * sizeof(uintptr_t));
        if (!ValidPointer(group, kWmoGroupLoaded + sizeof(uint32_t)))
            return false;
        if ((Read<uint32_t>(group + kWmoGroupLoaded) & 1) &&
            !(Read<uint32_t>(group + kWmoGroupFlags) & kWmoExteriorFogFlags))
            out.cameraInterior = true;
    }
    const float weight = Read<float>(kCameraInteriorFogBlend);
    if (out.cameraInterior && std::isfinite(weight))
        out.interiorBlend = std::clamp(weight, 0.0f, 1.0f);
    return Read<uintptr_t>(kCameraWmoInstance) == instance && Read<uint32_t>(kCameraWmoGroupCount) == count &&
           Read<uintptr_t>(kCameraWmoGroupIds) == ids;
}

LocalLightCapture CaptureInputsUnsafe(const float cameraPosition[3], bool withPointLights,
                                      const PointLightUpload& upload, LocalLightInputs& out)
{
    const LocalLightCapture points = withPointLights
                                         ? CapturePointLightsUnsafe(kWorldM2Scene, cameraPosition, upload, out)
                                         : LocalLightCapture::Captured;
    if (points != LocalLightCapture::Captured)
        return points;
    return CaptureInteriorUnsafe(out) ? LocalLightCapture::Captured : LocalLightCapture::InteriorRejected;
}

LocalLightCapture CaptureInputsGuarded(const float cameraPosition[3], bool withPointLights,
                                       const PointLightUpload& upload, LocalLightInputs& out)
{
    __try
    {
        return CaptureInputsUnsafe(cameraPosition, withPointLights, upload, out);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return LocalLightCapture::ReadFault;
    }
}

LocalLightCapture CapturePointLightTableGuarded(uintptr_t sceneSlot, const float cameraPosition[3],
                                                const PointLightUpload& upload, LocalLightInputs& out)
{
    __try
    {
        return CapturePointLightsUnsafe(sceneSlot, cameraPosition, upload, out);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return LocalLightCapture::ReadFault;
    }
}

constexpr uintptr_t kDoodadHash = 0x00D2545C;
constexpr uintptr_t kDoodadModel = 0x34;
constexpr uintptr_t kDoodadPosition = 0x38;
constexpr uintptr_t kModelFlags = 0x10;
constexpr uintptr_t kModelMatrix = 0x28;
constexpr uintptr_t kModelHeaderHolder = 0x2C;
constexpr uintptr_t kModelBones = 0x98;
constexpr uintptr_t kModelScale = 0x198;
constexpr uintptr_t kHeaderInHolder = 0x150;
constexpr uintptr_t kHeaderBoneCount = 0x2C;
constexpr uintptr_t kHeaderLightCount = 0x108;
constexpr uintptr_t kHeaderLights = 0x10C;
constexpr uintptr_t kWorldMatrixOffset = 0xC4;
constexpr uint32_t kFileLightStride = 0x9C;
constexpr uint32_t kMaxFileLightsPerModel = 8;
constexpr uint32_t kMaxFileDoodads = 4096;
constexpr uint32_t kMaxFileBones = 1024;
constexpr uint32_t kMaxDoodadLinkOffset = 0x400;
constexpr uintptr_t kLightColorTrack = 0x38;
constexpr uintptr_t kLightIntensityTrack = 0x4C;
constexpr uintptr_t kLightAttenStartTrack = 0x60;
constexpr uintptr_t kLightAttenEndTrack = 0x74;
constexpr uintptr_t kLightVisibilityTrack = 0x88;
constexpr uint32_t kTrackBytes = 0x14;
constexpr uint32_t kModelReadable = 0x19C;
constexpr uint32_t kHeaderReadable = 0x110;

void TransformFilePoint(const float point[3], const float matrix[16], float out[3])
{
    float transformed[3];
    transformed[0] = matrix[0] * point[0] + matrix[4] * point[1] + matrix[8] * point[2] + matrix[12];
    transformed[1] = matrix[1] * point[0] + matrix[5] * point[1] + matrix[9] * point[2] + matrix[13];
    transformed[2] = matrix[2] * point[0] + matrix[6] * point[1] + matrix[10] * point[2] + matrix[14];
    std::memcpy(out, transformed, sizeof(transformed));
}

bool ReadMatrix(uintptr_t address, float matrix[16])
{
    if (!ValidPointer(address, sizeof(float) * 16))
        return false;
    std::memcpy(matrix, reinterpret_cast<const void*>(address), sizeof(float) * 16);
    for (int element = 0; element < 16; ++element)
        if (!std::isfinite(matrix[element]))
            return false;
    return true;
}

bool LoadTrack(uintptr_t track, uint32_t stride, engine::FileLightTrack& out)
{
    out = {};
    if (!ValidPointer(track, kTrackBytes))
        return false;
    out.timestampCount = Read<uint32_t>(track + 4);
    if (out.timestampCount == 0)
        return true;
    const uint32_t arrays = Read<uint32_t>(track + 0x0C);
    const uintptr_t arrayPointer = Read<uintptr_t>(track + 0x10);
    if (arrays == 0 || !ValidPointer(arrayPointer, 8))
        return false;
    const uint32_t count = Read<uint32_t>(arrayPointer);
    const uintptr_t data = Read<uintptr_t>(arrayPointer + 4);
    if (count == 0 || stride == 0 || !ValidPointer(data, stride))
        return false;
    out.valueCount = count;
    out.values = reinterpret_cast<const void*>(data);
    return true;
}

bool FileLightPosition(uintptr_t model, uintptr_t header, int16_t bone, const float local[3], float world[3])
{
    const uintptr_t matrixBase = Read<uintptr_t>(model + kModelMatrix);
    if (!matrixBase)
        return false;
    float worldMatrix[16];
    if (!ReadMatrix(matrixBase + kWorldMatrixOffset, worldMatrix))
        return false;
    if (bone < -1)
        return false;
    if (bone == -1)
    {
        TransformFilePoint(local, worldMatrix, world);
        return true;
    }
    const uint32_t boneCount = Read<uint32_t>(header + kHeaderBoneCount);
    if (boneCount == 0 || boneCount > kMaxFileBones || static_cast<uint32_t>(bone) >= boneCount)
        return false;
    const uintptr_t bones = Read<uintptr_t>(model + kModelBones);
    if (!bones)
        return false;
    float boneMatrix[16];
    if (!ReadMatrix(bones + static_cast<uintptr_t>(bone) * 64, boneMatrix))
        return false;
    float skinned[3];
    TransformFilePoint(local, boneMatrix, skinned);
    TransformFilePoint(skinned, worldMatrix, world);
    return true;
}

void ConsiderFileRecord(uintptr_t model, uintptr_t header, uintptr_t record, float scale, const float cameraPosition[3],
                        const PointLightUpload& upload, const LocalLightInputs& live, LocalLightInputs& out)
{
    if (!ValidPointer(record, kFileLightStride))
        return;
    if (Read<uint16_t>(record) != kNativePointLightType)
        return;
    const int16_t bone = Read<int16_t>(record + 2);
    float local[3];
    std::memcpy(local, reinterpret_cast<const void*>(record + 4), sizeof(local));
    if (!ValidVector(local, -kMaxWorldCoordinate, kMaxWorldCoordinate))
        return;
    engine::FileLightTrack visibility;
    if (!LoadTrack(record + kLightVisibilityTrack, sizeof(uint8_t), visibility))
        return;
    bool visible = false;
    if (!engine::StaticTrackVisible(visibility, visible) || !visible)
        return;
    engine::FileLightTrack colorTrack;
    engine::FileLightTrack intensityTrack;
    engine::FileLightTrack startTrack;
    engine::FileLightTrack endTrack;
    if (!LoadTrack(record + kLightColorTrack, sizeof(float) * 3, colorTrack) ||
        !LoadTrack(record + kLightIntensityTrack, sizeof(float), intensityTrack) ||
        !LoadTrack(record + kLightAttenStartTrack, sizeof(float), startTrack) ||
        !LoadTrack(record + kLightAttenEndTrack, sizeof(float), endTrack))
        return;
    if ((startTrack.timestampCount == 0 && endTrack.timestampCount == 0) || endTrack.timestampCount == 0)
        return;
    float color[3];
    float intensity = 1.0f;
    float start = 0.0f;
    float end = 0.0f;
    if (!engine::StaticTrackColor(colorTrack, color) || !engine::StaticTrackFloat(intensityTrack, 1.0f, intensity) ||
        !engine::StaticTrackFloat(startTrack, 0.0f, start) || !engine::StaticTrackFloat(endTrack, 0.0f, end))
        return;
    if (!std::isfinite(start) || !std::isfinite(intensity) || intensity < 0.0f)
        return;
    for (int channel = 0; channel < 3; ++channel)
        color[channel] *= intensity * scale;
    if (!ValidVector(color, 0.0f, kMaxLightComponent))
        return;
    float world[3];
    if (!FileLightPosition(model, header, bone, local, world))
        return;
    if (engine::NearLiveLight(world, live))
        return;
    LocalPointLight light;
    std::memcpy(light.position, world, sizeof(light.position));
    std::memcpy(light.color, color, sizeof(light.color));
    light.enabled = 1;
    light.nativeId = record;
    engine::SelectFilePointLight(out, light, end, cameraPosition, upload);
}

void ConsiderFileDoodad(uintptr_t doodad, const float cameraPosition[3], const PointLightUpload& upload,
                        const LocalLightInputs& live, LocalLightInputs& out)
{
    const uintptr_t model = Read<uintptr_t>(doodad + kDoodadModel);
    if (!model || !ValidPointer(model, kModelReadable))
        return;
    if ((Read<uint32_t>(model + kModelFlags) & 1u) != 0)
        return;
    const float scale = Read<float>(model + kModelScale);
    if (!std::isfinite(scale) || scale < 0.0f || scale > kMaxLightComponent)
        return;
    const uintptr_t holder = Read<uintptr_t>(model + kModelHeaderHolder);
    if (!ValidPointer(holder, kHeaderInHolder + sizeof(uintptr_t)))
        return;
    const uintptr_t header = Read<uintptr_t>(holder + kHeaderInHolder);
    if (!ValidPointer(header, kHeaderReadable))
        return;
    const uint32_t lightCount = Read<uint32_t>(header + kHeaderLightCount);
    const uintptr_t lights = Read<uintptr_t>(header + kHeaderLights);
    if (lightCount == 0 || !lights)
        return;
    const uint32_t limit = std::min(lightCount, kMaxFileLightsPerModel);
    for (uint32_t index = 0; index < limit; ++index)
        ConsiderFileRecord(model, header, lights + static_cast<uintptr_t>(index) * kFileLightStride, scale,
                           cameraPosition, upload, live, out);
}

LocalLightCapture CaptureFileDoodadsUnsafe(uintptr_t hashObject, const float cameraPosition[3],
                                           const PointLightUpload& upload, const LocalLightInputs& live,
                                           LocalLightInputs& out)
{
    if (!ValidPointer(hashObject, 0x10))
        return LocalLightCapture::DamagedTable;
    const uint32_t offset = Read<uint32_t>(hashObject + 4);
    if (offset == 0 || offset > kMaxDoodadLinkOffset || (offset & 3u) != 0)
        return LocalLightCapture::DamagedTable;
    uintptr_t doodad = Read<uintptr_t>(hashObject + 0xC);
    uint32_t seen = 0;
    while (doodad)
    {
        const uint32_t needed = std::max(offset + 8u, static_cast<uint32_t>(kDoodadPosition + sizeof(float) * 3));
        if (++seen > kMaxFileDoodads || !ValidPointer(doodad, needed))
            break;
        const uintptr_t next = Read<uintptr_t>(doodad + offset + 4);
        float place[3];
        std::memcpy(place, reinterpret_cast<const void*>(doodad + kDoodadPosition), sizeof(place));
        const double reach = static_cast<double>(kFileLightCullYards) * kFileLightCullYards;
        if (ValidVector(place, -kMaxWorldCoordinate, kMaxWorldCoordinate) &&
            SquaredDistance(place, cameraPosition) <= reach)
            ConsiderFileDoodad(doodad, cameraPosition, upload, live, out);
        doodad = next;
    }
    return LocalLightCapture::Captured;
}

bool SupportedFileLayoutUnsafe()
{
    const auto* base = reinterpret_cast<const unsigned char*>(GetModuleHandleA(nullptr));
    if (reinterpret_cast<uintptr_t>(base) != kClientImageBase)
        return false;
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew < 0 || dos->e_lfanew > 0x1000)
        return false;
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->FileHeader.TimeDateStamp != kClientTimestamp ||
        nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR32_MAGIC)
        return false;
    const unsigned char hashImmediate[] = {0xB9, 0x5C, 0x54, 0xD2, 0x00};
    const unsigned char modelStore[] = {0x89, 0x46, 0x34};
    const unsigned char modelFlag[] = {0x81, 0x48, 0x10, 0x00, 0x80, 0x00, 0x00};
    const unsigned char doodadPosition[] = {0x89, 0x4E, 0x38};
    const unsigned char flagTest[] = {0x8B, 0x4B, 0x10, 0xF6, 0xC1, 0x01, 0x0F, 0x84, 0x6D, 0x05, 0x00, 0x00};
    const unsigned char listInsert[] = {0x53, 0x8D, 0x4F, 0x04, 0xE8, 0xA9, 0x02, 0xF2, 0xFF};
    const unsigned char constructorAtten[] = {0xD9, 0x58, 0x54, 0x89, 0x08, 0xD9, 0x05, 0xC0, 0x2E, 0x9E, 0x00};
    const bool firstCreate = Matches(0x007BF0C2, modelStore) && Matches(0x007BF0C7, modelFlag);
    const bool secondCreate = Matches(0x007BEED5, modelStore) && Matches(0x007BEEDA, modelFlag);
    return engine::FileLightLayoutAccepted(Matches(0x007BEF53, hashImmediate), firstCreate, secondCreate,
                                           Matches(0x007BEFC6, doodadPosition), Matches(0x00828A0C, flagTest),
                                           Matches(0x007BEAAE, listInsert)) &&
           Matches(0x00834A7C, constructorAtten);
}

bool SupportedFileLayout()
{
    __try
    {
        return SupportedFileLayoutUnsafe();
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

LocalLightCapture CaptureFileDoodadsGuarded(uintptr_t hashObject, const float cameraPosition[3],
                                            const PointLightUpload& upload, const LocalLightInputs& live,
                                            LocalLightInputs& out)
{
    __try
    {
        return CaptureFileDoodadsUnsafe(hashObject, cameraPosition, upload, live, out);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return LocalLightCapture::ReadFault;
    }
}
}

namespace engine
{
void UploadedPointLightColor(const float captured[3], const PointLightUpload& upload, float uploaded[3])
{
    const float peak = PeakColor(captured);
    for (int channel = 0; channel < 3; ++channel)
        uploaded[channel] = (upload.linear ? LinearChannel(captured[channel], peak)
                                           : std::max(captured[channel], 0.0f)) * upload.intensity;
}

float PointLightCutoff(const float color[3], const float attenuation[3])
{
    if (!ValidVector(color, 0.0f, kMaxUploadedLightComponent) ||
        !ValidVector(attenuation, 0.0f, kMaxAttenuationCoefficient))
        return 0.0f;
    const double peak = PeakColor(color);
    const double target = peak / kLocalPointLightContributionCutoff;
    if (peak <= 0.0 || target <= std::max(static_cast<double>(attenuation[0]), 1.0))
        return 0.0f;
    const double remaining = target - attenuation[0];
    double radius = kMaxLocalPointLightRadius;
    if (attenuation[2] > 0.0f)
    {
        const double linear = attenuation[1];
        radius = 2.0 * remaining /
                 (linear + std::sqrt(linear * linear + 4.0 * attenuation[2] * remaining));
    }
    else if (attenuation[1] > 0.0f)
        radius = remaining / attenuation[1];
    return static_cast<float>(std::min(radius, static_cast<double>(kMaxLocalPointLightRadius)));
}

bool SelectLocalPointLight(LocalLightInputs& out, const LocalPointLight& light, const float cameraPosition[3],
                           const PointLightUpload& upload)
{
    if (out.pointLightCount > kMaxLocalPointLights ||
        !ValidVector(cameraPosition, -kMaxWorldCoordinate, kMaxWorldCoordinate) ||
        !ValidVector(light.position, -kMaxWorldCoordinate, kMaxWorldCoordinate) ||
        !ValidVector(light.color, 0.0f, kMaxLightComponent) || !std::isfinite(upload.intensity) ||
        upload.intensity < 0.0f)
        return false;
    LocalPointLight candidate = light;
    UploadedPointLightColor(candidate.color, upload, candidate.uploadedColor);
    candidate.cutoff = PointLightCutoff(candidate.uploadedColor, candidate.attenuation);
    const double limit = candidate.cutoff + kMaxLocalPointLightRadius;
    if (candidate.cutoff <= 0.0f || SquaredDistance(candidate.position, cameraPosition) > limit * limit)
        return false;
    uint32_t index = 0;
    while (index < out.pointLightCount && !Precedes(candidate, out.pointLights[index], cameraPosition))
        ++index;
    if (index == kMaxLocalPointLights)
        return false;
    const uint32_t count = std::min(out.pointLightCount + 1, kMaxLocalPointLights);
    for (uint32_t i = count - 1; i > index; --i)
        out.pointLights[i] = out.pointLights[i - 1];
    out.pointLights[index] = candidate;
    out.pointLightCount = count;
    return true;
}

const char* LocalLightCaptureName(LocalLightCapture capture)
{
    switch (capture)
    {
    case LocalLightCapture::Captured:
        return "captured";
    case LocalLightCapture::UnsupportedClient:
        return "client code differs from build 12340";
    case LocalLightCapture::CameraOutOfRange:
        return "camera position out of range";
    case LocalLightCapture::DamagedTable:
        return "damaged light table";
    case LocalLightCapture::DisabledLight:
        return "disabled light in the table";
    case LocalLightCapture::NonPointLight:
        return "non-point light in the table";
    case LocalLightCapture::TableChanged:
        return "table changed during the walk";
    case LocalLightCapture::ReadFault:
        return "read fault";
    case LocalLightCapture::InteriorRejected:
        return "camera interior groups rejected";
    }
    return "unknown";
}

LocalLightCapture CapturePointLightTable(uintptr_t sceneSlot, const float cameraPosition[3],
                                         const PointLightUpload& upload, LocalLightInputs& out)
{
    LocalLightInputs captured;
    const LocalLightCapture result = CapturePointLightTableGuarded(sceneSlot, cameraPosition, upload, captured);
    out = result == LocalLightCapture::Captured ? captured : LocalLightInputs{};
    out.capture = result;
    return result;
}

bool CaptureLocalLightInputs(const float cameraPosition[3], bool withPointLights, const PointLightUpload& upload,
                             LocalLightInputs& out)
{
    out = {};
    static const bool supported = SupportedLayout();
    if (!supported)
        out.capture = LocalLightCapture::UnsupportedClient;
    else if (!ValidVector(cameraPosition, -kMaxWorldCoordinate, kMaxWorldCoordinate))
        out.capture = LocalLightCapture::CameraOutOfRange;
    else
    {
        LocalLightInputs captured;
        const LocalLightCapture result = CaptureInputsGuarded(cameraPosition, withPointLights, upload, captured);
        if (result == LocalLightCapture::Captured)
            out = captured;
        out.capture = result;
    }
    return out.capture == LocalLightCapture::Captured;
}

bool StaticTrackVisible(const FileLightTrack& track, bool& visible)
{
    if (track.timestampCount == 0)
    {
        visible = true;
        return true;
    }
    if (!track.values || track.valueCount == 0)
        return false;
    uint8_t key = 0;
    std::memcpy(&key, track.values, sizeof(key));
    visible = key != 0;
    return true;
}

bool StaticTrackFloat(const FileLightTrack& track, float fallback, float& out)
{
    if (track.timestampCount == 0)
    {
        out = fallback;
        return true;
    }
    if (!track.values || track.valueCount == 0)
        return false;
    float value = 0.0f;
    std::memcpy(&value, track.values, sizeof(value));
    if (!std::isfinite(value))
        return false;
    out = value;
    return true;
}

bool StaticTrackColor(const FileLightTrack& track, float out[3])
{
    if (track.timestampCount == 0)
    {
        out[0] = 1.0f;
        out[1] = 1.0f;
        out[2] = 1.0f;
        return true;
    }
    if (!track.values || track.valueCount == 0)
        return false;
    std::memcpy(out, track.values, sizeof(float) * 3);
    return std::isfinite(out[0]) && std::isfinite(out[1]) && std::isfinite(out[2]);
}

FileLightRadius FileLightAttenuation(const float uploadedColor[3], float authoredEnd)
{
    FileLightRadius result;
    if (!std::isfinite(authoredEnd) || authoredEnd <= 0.0f)
        return result;
    const float natural = PointLightCutoff(uploadedColor, result.attenuation);
    const float capped = std::min(natural, std::min(authoredEnd, kMaxFileLightRadius));
    if (!(capped > 0.0f))
        return result;
    result.cutoff = capped;
    result.kept = true;
    return result;
}

bool NearLiveLight(const float position[3], const LocalLightInputs& live)
{
    if (!ValidVector(position, -kMaxWorldCoordinate, kMaxWorldCoordinate))
        return false;
    const double limit = static_cast<double>(kFileLightDuplicateYards) * kFileLightDuplicateYards;
    const uint32_t count = std::min(live.pointLightCount, kMaxLocalPointLights);
    for (uint32_t index = 0; index < count; ++index)
        if (ValidVector(live.pointLights[index].position, -kMaxWorldCoordinate, kMaxWorldCoordinate) &&
            SquaredDistance(position, live.pointLights[index].position) <= limit)
            return true;
    return false;
}

bool FileLightLayoutAccepted(bool hashImmediate, bool firstCreateSite, bool secondCreateSite, bool doodadPosition,
                             bool flagTest, bool listInsert)
{
    return hashImmediate && firstCreateSite && secondCreateSite && doodadPosition && flagTest && listInsert;
}

void CommitFileLights(const LocalLightInputs& captured, bool readFault, LocalLightInputs& file)
{
    if (readFault)
    {
        file = {};
        file.capture = LocalLightCapture::ReadFault;
        return;
    }
    file = captured;
}

bool SelectFilePointLight(LocalLightInputs& out, const LocalPointLight& light, float authoredEnd,
                          const float cameraPosition[3], const PointLightUpload& upload)
{
    if (out.pointLightCount > kMaxFilePointLights ||
        !ValidVector(cameraPosition, -kMaxWorldCoordinate, kMaxWorldCoordinate) ||
        !ValidVector(light.position, -kMaxWorldCoordinate, kMaxWorldCoordinate) ||
        !ValidVector(light.color, 0.0f, kMaxLightComponent))
        return false;
    PointLightUpload forced = upload;
    forced.intensity = 1.0f;
    LocalPointLight candidate = light;
    UploadedPointLightColor(candidate.color, forced, candidate.uploadedColor);
    const FileLightRadius radius = FileLightAttenuation(candidate.uploadedColor, authoredEnd);
    std::memcpy(candidate.attenuation, radius.attenuation, sizeof(candidate.attenuation));
    candidate.cutoff = radius.cutoff;
    if (!radius.kept)
        return false;
    const double limit = static_cast<double>(candidate.cutoff) + kFileLightCullYards;
    if (SquaredDistance(candidate.position, cameraPosition) > limit * limit)
        return false;
    uint32_t index = 0;
    while (index < out.pointLightCount && !Precedes(candidate, out.pointLights[index], cameraPosition))
        ++index;
    if (index == kMaxFilePointLights)
        return false;
    const uint32_t count = std::min(out.pointLightCount + 1, kMaxFilePointLights);
    for (uint32_t slot = count - 1; slot > index; --slot)
        out.pointLights[slot] = out.pointLights[slot - 1];
    out.pointLights[index] = candidate;
    out.pointLightCount = count;
    return true;
}

void PackPointLights(const LocalPointLight* lights, uint32_t count, const float camera[3], const float view[16],
                     float* texels)
{
    if (!lights || !camera || !view || !texels)
        return;
    const uint32_t packed = std::min(count, kMaxLocalPointLights);
    for (uint32_t index = 0; index < packed; ++index)
    {
        const LocalPointLight& light = lights[index];
        const float relative[3] = {light.position[0] - camera[0], light.position[1] - camera[1],
                                   light.position[2] - camera[2]};
        float position[3];
        for (int axis = 0; axis < 3; ++axis)
            position[axis] = relative[0] * view[axis] + relative[1] * view[4 + axis] + relative[2] * view[8 + axis];
        float* texel = texels + index * 12;
        texel[0] = position[0];
        texel[1] = position[1];
        texel[2] = position[2];
        texel[3] = light.cutoff;
        texel[4] = light.uploadedColor[0];
        texel[5] = light.uploadedColor[1];
        texel[6] = light.uploadedColor[2];
        texel[7] = 0.0f;
        texel[8] = light.attenuation[0];
        texel[9] = light.attenuation[1];
        texel[10] = light.attenuation[2];
        texel[11] = 0.0f;
    }
}

LocalLightCapture CaptureFileDoodads(uintptr_t hashObject, const float cameraPosition[3], const PointLightUpload& upload,
                                     const LocalLightInputs& live, LocalLightInputs& out)
{
    PointLightUpload forced = upload;
    forced.intensity = 1.0f;
    LocalLightInputs captured;
    const LocalLightCapture result =
        CaptureFileDoodadsGuarded(hashObject, cameraPosition, forced, live, captured);
    CommitFileLights(captured, result == LocalLightCapture::ReadFault, out);
    if (result != LocalLightCapture::ReadFault)
        out.capture = result;
    return out.capture;
}

bool CaptureFileLightInputs(const float cameraPosition[3], bool withFileLights, const PointLightUpload& upload,
                            const LocalLightInputs& live, LocalLightInputs& file)
{
    if (!withFileLights)
    {
        file = {};
        file.capture = LocalLightCapture::Captured;
        return true;
    }
    static const bool supported = SupportedFileLayout();
    if (!supported)
    {
        file = {};
        file.capture = LocalLightCapture::UnsupportedClient;
        return false;
    }
    if (!ValidVector(cameraPosition, -kMaxWorldCoordinate, kMaxWorldCoordinate))
    {
        file = {};
        file.capture = LocalLightCapture::CameraOutOfRange;
        return false;
    }
    return CaptureFileDoodads(kDoodadHash, cameraPosition, upload, live, file) == LocalLightCapture::Captured;
}
}
