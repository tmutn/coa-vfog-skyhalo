#include "live_light_release.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace
{
struct Track
{
    uintptr_t id = 0;
    float peak = 0.0f;
    float hue[3] = {1.0f, 1.0f, 1.0f};
    float position[3] = {};
    float velocity[3] = {};
    float attenuation[3] = {};
    bool seenLast = false;
    bool uploaded = false;
    bool active = false;
    bool matched = false;
};

Track g_tracks[kMaxLiveLightTracks];
int g_mapId = 0;
uintptr_t g_scene = 0;
double g_lastSeconds = 0.0;
bool g_hasMap = false;
bool g_hasTime = false;

float PeakOf(const float color[3])
{
    return std::max(color[0], std::max(color[1], color[2]));
}

float Length(const float value[3])
{
    return std::sqrt(value[0] * value[0] + value[1] * value[1] + value[2] * value[2]);
}

float Distance(const float a[3], const float b[3])
{
    float delta[3];
    for (int axis = 0; axis < 3; ++axis)
        delta[axis] = a[axis] - b[axis];
    return Length(delta);
}

void ClampSpeed(float velocity[3])
{
    const float speed = Length(velocity);
    if (!(speed >= kLiveLightStillSpeed))
    {
        for (int axis = 0; axis < 3; ++axis)
            velocity[axis] = 0.0f;
        return;
    }
    if (speed > kLiveLightMaxSpeed)
    {
        const float scale = kLiveLightMaxSpeed / speed;
        for (int axis = 0; axis < 3; ++axis)
            velocity[axis] *= scale;
    }
}

void WriteHue(Track& track, const float color[3], float peak)
{
    if (!(peak > 0.0f))
        return;
    for (int channel = 0; channel < 3; ++channel)
        track.hue[channel] = std::max(color[channel], 0.0f) / peak;
}

float EasePeak(float filtered, float sample, float dt)
{
    const float target = std::max(sample, 0.0f);
    if (target >= filtered)
        return target;
    if (!(dt > 0.0f))
        return filtered;
    const float blend = 1.0f - std::exp(-dt / kLiveLightReleaseSeconds);
    return filtered + (target - filtered) * blend;
}

void ClearTracks()
{
    for (Track& track : g_tracks)
        track = {};
}

void Deactivate(Track& track)
{
    track = {};
}

int FindSeen(const LiveLightWalkResult& walk, uintptr_t id)
{
    for (uint32_t index = 0; index < walk.seen.size(); ++index)
        if (walk.seen[index].nativeId == id)
            return static_cast<int>(index);
    return -1;
}

Track* Dimmest(bool ghostsOnly, float& peak)
{
    Track* found = nullptr;
    peak = 0.0f;
    for (Track& track : g_tracks)
    {
        if (!track.active || (ghostsOnly && track.matched))
            continue;
        if (!found || track.peak < peak)
        {
            found = &track;
            peak = track.peak;
        }
    }
    return found;
}

Track* AddTrack(const SeenPointLight& sample, float peak)
{
    Track* slot = nullptr;
    for (Track& track : g_tracks)
    {
        if (!track.active)
        {
            slot = &track;
            break;
        }
    }
    if (!slot)
    {
        float dim = 0.0f;
        slot = Dimmest(true, dim);
        if (!slot || peak < dim)
        {
            float any = 0.0f;
            slot = Dimmest(false, any);
            if (!slot || peak < any)
                return nullptr;
        }
        Deactivate(*slot);
    }
    *slot = {};
    slot->active = true;
    slot->matched = true;
    slot->id = sample.nativeId;
    slot->peak = peak;
    WriteHue(*slot, sample.color, peak);
    std::memcpy(slot->position, sample.position, sizeof(slot->position));
    std::memcpy(slot->attenuation, sample.attenuation, sizeof(slot->attenuation));
    return slot;
}

void UpdateLinked(Track& track, const SeenPointLight& sample, float dt)
{
    const float peak = PeakOf(sample.color);
    if (dt >= kLiveLightMinVelocityDt)
    {
        for (int axis = 0; axis < 3; ++axis)
            track.velocity[axis] = (sample.position[axis] - track.position[axis]) / dt;
        ClampSpeed(track.velocity);
    }
    if (peak > kLiveLightHueFloor)
        WriteHue(track, sample.color, peak);
    track.peak = EasePeak(track.peak, peak, dt);
    std::memcpy(track.position, sample.position, sizeof(track.position));
    std::memcpy(track.attenuation, sample.attenuation, sizeof(track.attenuation));
    track.id = sample.nativeId;
}

void ReleaseTrack(Track& track, float dt)
{
    track.peak = EasePeak(track.peak, 0.0f, dt);
    if (Length(track.velocity) < kLiveLightStillSpeed)
    {
        for (int axis = 0; axis < 3; ++axis)
            track.velocity[axis] = 0.0f;
        return;
    }
    if (dt > 0.0f)
    {
        const float damp = std::exp(-dt / kLiveLightVelocityDampSeconds);
        for (int axis = 0; axis < 3; ++axis)
        {
            track.velocity[axis] *= damp;
            track.position[axis] += track.velocity[axis] * dt;
        }
        ClampSpeed(track.velocity);
    }
}

void StepTracks(const LiveLightWalkResult& walk, float dt)
{
    std::vector<uint8_t> taken(walk.seen.size(), 0);
    for (Track& track : g_tracks)
        track.matched = false;
    for (Track& track : g_tracks)
    {
        if (!track.active || !track.seenLast || track.id < kLiveLightNativeIdFloor)
            continue;
        const int index = FindSeen(walk, track.id);
        if (index < 0 || taken[static_cast<size_t>(index)])
            continue;
        const SeenPointLight& sample = walk.seen[static_cast<size_t>(index)];
        float predicted[3];
        for (int axis = 0; axis < 3; ++axis)
            predicted[axis] = track.position[axis] + track.velocity[axis] * dt;
        if (Distance(predicted, sample.position) > kLiveLightSplitYards)
            continue;
        taken[static_cast<size_t>(index)] = 1;
        track.matched = true;
        UpdateLinked(track, sample, dt);
    }
    for (Track& track : g_tracks)
    {
        if (track.active && !track.matched)
            ReleaseTrack(track, dt);
    }
    for (uint32_t index = 0; index < walk.seen.size(); ++index)
    {
        if (taken[index])
            continue;
        const SeenPointLight& sample = walk.seen[index];
        if (sample.nativeId < kLiveLightNativeIdFloor)
            continue;
        const float peak = PeakOf(sample.color);
        if (!(peak > 0.0f))
            continue;
        AddTrack(sample, peak);
    }
    for (Track& track : g_tracks)
    {
        if (!track.active)
            continue;
        track.seenLast = track.matched;
        if (!track.matched && track.peak <= 0.0001f)
            Deactivate(track);
    }
}

void PublishTracks(LocalLightInputs& live, const PointLightUpload& upload, const float camera[3])
{
    const float origin[3] = {};
    const float* view = camera ? camera : origin;
    bool wasUploaded[kMaxLiveLightTracks];
    for (uint32_t index = 0; index < kMaxLiveLightTracks; ++index)
        wasUploaded[index] = g_tracks[index].active && g_tracks[index].uploaded;
    live.pointLightCount = 0;
    live.mapLightCount = 0;
    for (uint32_t index = 0; index < kMaxLiveLightTracks; ++index)
    {
        Track& track = g_tracks[index];
        if (!track.active || track.id < kLiveLightNativeIdFloor)
            continue;
        LocalPointLight light;
        for (int channel = 0; channel < 3; ++channel)
            light.color[channel] = track.hue[channel] * track.peak;
        std::memcpy(light.position, track.position, sizeof(light.position));
        std::memcpy(light.attenuation, track.attenuation, sizeof(light.attenuation));
        light.nativeId = track.id;
        light.enabled = 1;
        light.priorityScale = wasUploaded[index] ? kLiveLightIncumbentScale : 1.0f;
        engine::SelectLocalPointLight(live, light, view, upload);
    }
    for (Track& track : g_tracks)
        track.uploaded = false;
    for (uint32_t slot = 0; slot < live.pointLightCount; ++slot)
    {
        const LocalPointLight& light = live.pointLights[slot];
        Track* best = nullptr;
        float bestDistance = 0.5f;
        for (Track& track : g_tracks)
        {
            if (!track.active || track.uploaded || track.id != light.nativeId)
                continue;
            const float distance = Distance(track.position, light.position);
            if (distance <= bestDistance)
            {
                best = &track;
                bestDistance = distance;
            }
        }
        if (best)
            best->uploaded = true;
    }
}

float CappedDt(double seconds)
{
    if (!g_hasTime)
        return 0.0f;
    double dt = seconds - g_lastSeconds;
    if (!(dt > 0.0))
        dt = 0.0;
    if (dt > kLiveLightMaxDt)
        dt = kLiveLightMaxDt;
    return static_cast<float>(dt);
}

void NoteTime(double seconds)
{
    g_lastSeconds = seconds;
    g_hasTime = true;
}
}

void ResetLiveLightTracks()
{
    ClearTracks();
    g_mapId = 0;
    g_scene = 0;
    g_lastSeconds = 0.0;
    g_hasMap = false;
    g_hasTime = false;
}

void AdvanceLiveLightTracks(LocalLightInputs& live, const LiveLightWalkResult& walk, int mapId,
                            const PointLightUpload& upload, const float camera[3], double seconds)
{
    if (!g_hasMap)
    {
        g_hasMap = true;
        g_mapId = mapId;
    }
    else if (mapId != g_mapId)
    {
        ClearTracks();
        g_mapId = mapId;
        g_scene = 0;
    }
    const bool hold = walk.walk != LiveLightWalk::Clean;
    if (!hold && g_scene != 0 && walk.scene != 0 && walk.scene != g_scene)
    {
        ClearTracks();
        g_scene = walk.scene;
    }
    if (hold)
    {
        PublishTracks(live, upload, camera);
        NoteTime(seconds);
        return;
    }
    g_scene = walk.scene;
    StepTracks(walk, CappedDt(seconds));
    PublishTracks(live, upload, camera);
    NoteTime(seconds);
}

double LiveLightClockSeconds()
{
    static const double frequency = [] {
        LARGE_INTEGER freq;
        QueryPerformanceFrequency(&freq);
        return static_cast<double>(freq.QuadPart);
    }();
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    return frequency > 0.0 ? static_cast<double>(now.QuadPart) / frequency : 0.0;
}
