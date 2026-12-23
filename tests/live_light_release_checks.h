#pragma once

#include "live_light_release.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

static constexpr uintptr_t kReleaseSceneA = 0x1000;
static constexpr uintptr_t kReleaseSceneB = 0x2000;
static constexpr uintptr_t kReleaseSpell = 0x20000;
static constexpr float kReleaseX = 5.0f;
static constexpr double kReleaseFrame = 0.016;

static LiveLightWalkResult ReleaseClean(uintptr_t scene)
{
    LiveLightWalkResult walk;
    walk.walk = LiveLightWalk::Clean;
    walk.scene = scene;
    return walk;
}

static void SeeColor(LiveLightWalkResult& walk, uintptr_t id, float x, float red, float green, float blue)
{
    SeenPointLight sample;
    sample.position[0] = x;
    sample.color[0] = red;
    sample.color[1] = green;
    sample.color[2] = blue;
    sample.attenuation[0] = 0.0f;
    sample.attenuation[1] = 0.7f;
    sample.attenuation[2] = 0.03f;
    sample.nativeId = id;
    walk.seen.push_back(sample);
}

static void See(LiveLightWalkResult& walk, uintptr_t id, float x, float peak)
{
    SeeColor(walk, id, x, peak, peak, peak);
}

static LocalLightInputs ReleaseRun(const LiveLightWalkResult& walk, int mapId, double seconds)
{
    LocalLightInputs live;
    const float camera[3] = {};
    AdvanceLiveLightTracks(live, walk, mapId, PointLightUpload{true, 1.0f}, camera, seconds);
    return live;
}

static const LocalPointLight* FindReleaseId(const LocalLightInputs& live, uintptr_t id)
{
    for (uint32_t i = 0; i < live.pointLightCount; ++i)
        if (live.pointLights[i].nativeId == id)
            return &live.pointLights[i];
    return nullptr;
}

static const LocalPointLight* FindReleaseX(const LocalLightInputs& live, float x)
{
    for (uint32_t i = 0; i < live.pointLightCount; ++i)
        if (LocalNear(live.pointLights[i].position[0], x))
            return &live.pointLights[i];
    return nullptr;
}

static float WhiteUpload(float peak)
{
    const float color[3] = {peak, peak, peak};
    float uploaded[3];
    engine::UploadedPointLightColor(color, PointLightUpload{true, 1.0f}, uploaded);
    return uploaded[0];
}

static float EasedPeak(float filtered, float sample, float dt)
{
    const float target = std::max(sample, 0.0f);
    if (target >= filtered)
        return target;
    if (!(dt > 0.0f))
        return filtered;
    const float blend = 1.0f - std::exp(-dt / kLiveLightReleaseSeconds);
    return filtered + (target - filtered) * blend;
}

static float ReleaseStep()
{
    return static_cast<float>(kReleaseFrame);
}

static void CheckRiseSnapsAndFallEases()
{
    const float step = ReleaseStep();
    ResetLiveLightTracks();
    LiveLightWalkResult rising = ReleaseClean(kReleaseSceneA);
    See(rising, kReleaseSpell, kReleaseX, 0.2f);
    ReleaseRun(rising, 0, 0.0);
    rising.seen[0].color[0] = 1.0f;
    rising.seen[0].color[1] = 1.0f;
    rising.seen[0].color[2] = 1.0f;
    const LocalLightInputs rose = ReleaseRun(rising, 0, kReleaseFrame);
    const LocalPointLight* bright = FindReleaseId(rose, kReleaseSpell);
    Check(rose.pointLightCount == 1 && bright && LocalNear(bright->uploadedColor[0], WhiteUpload(1.0f)),
          "a rising live light copies the new peak on that call");

    ResetLiveLightTracks();
    LiveLightWalkResult falling = ReleaseClean(kReleaseSceneA);
    See(falling, kReleaseSpell, kReleaseX, 1.0f);
    ReleaseRun(falling, 0, 0.0);
    falling.seen[0].color[0] = 0.2f;
    falling.seen[0].color[1] = 0.2f;
    falling.seen[0].color[2] = 0.2f;
    const LocalLightInputs fell = ReleaseRun(falling, 0, kReleaseFrame);
    const LocalPointLight* dim = FindReleaseId(fell, kReleaseSpell);
    const float eased = EasedPeak(1.0f, 0.2f, step);
    Check(dim && LocalNear(dim->uploadedColor[0], WhiteUpload(eased)) &&
              !LocalNear(dim->uploadedColor[0], WhiteUpload(0.2f)),
          "a falling live light eases across a 16 ms step while its address is still seen");
}

static void CheckHueHoldsThroughTheRelease()
{
    const float step = ReleaseStep();
    ResetLiveLightTracks();
    LiveLightWalkResult green = ReleaseClean(kReleaseSceneA);
    SeeColor(green, kReleaseSpell, kReleaseX, 0.0f, 1.0f, 0.0f);
    ReleaseRun(green, 0, 0.0);
    LiveLightWalkResult gone = ReleaseClean(kReleaseSceneA);
    const LocalLightInputs faded = ReleaseRun(gone, 0, kReleaseFrame);
    const LocalPointLight* ghost = FindReleaseId(faded, kReleaseSpell);
    const float peak = EasedPeak(1.0f, 0.0f, step);
    Check(ghost && LocalNear(ghost->uploadedColor[0], 0.0f) && LocalNear(ghost->uploadedColor[1], WhiteUpload(peak)),
          "a green light keeps its hue while the peak releases");

    ResetLiveLightTracks();
    LiveLightWalkResult linked = ReleaseClean(kReleaseSceneA);
    SeeColor(linked, kReleaseSpell, kReleaseX, 0.0f, 1.0f, 0.0f);
    ReleaseRun(linked, 0, 0.0);
    linked.seen[0].color[0] = 1.0f;
    linked.seen[0].color[1] = 1.0f;
    linked.seen[0].color[2] = 1.0f;
    const LocalLightInputs turned = ReleaseRun(linked, 0, kReleaseFrame);
    const LocalPointLight* white = FindReleaseId(turned, kReleaseSpell);
    Check(white && LocalNear(white->uploadedColor[0], WhiteUpload(1.0f)) &&
              LocalNear(white->uploadedColor[1], WhiteUpload(1.0f)),
          "a linked light takes the hue of a new bright sample");
}

static void CheckBlackSampleStillUploads()
{
    const float step = ReleaseStep();
    ResetLiveLightTracks();
    LiveLightWalkResult walk = ReleaseClean(kReleaseSceneA);
    See(walk, kReleaseSpell, kReleaseX, 1.0f);
    ReleaseRun(walk, 0, 0.0);
    walk.seen[0].color[0] = 0.0f;
    walk.seen[0].color[1] = 0.0f;
    walk.seen[0].color[2] = 0.0f;
    const LocalLightInputs live = ReleaseRun(walk, 0, kReleaseFrame);
    const LocalPointLight* light = FindReleaseId(live, kReleaseSpell);
    Check(live.pointLightCount == 1 && light && light->uploadedColor[0] > 0.5f &&
              LocalNear(light->uploadedColor[0], WhiteUpload(EasedPeak(1.0f, 0.0f, step))),
          "a seen light whose raw colour is black still uploads its filtered peak");
}

static void CheckAbsenceCoastsAndAStillLightStays()
{
    const float step = ReleaseStep();
    ResetLiveLightTracks();
    LiveLightWalkResult walk = ReleaseClean(kReleaseSceneA);
    See(walk, kReleaseSpell, kReleaseX, 1.0f);
    ReleaseRun(walk, 0, 0.0);
    walk.seen[0].position[0] = kReleaseX + 1.6f;
    const LocalLightInputs linked = ReleaseRun(walk, 0, kReleaseFrame);
    const LocalPointLight* moving = FindReleaseId(linked, kReleaseSpell);
    Check(linked.pointLightCount == 1 && moving && LocalNear(moving->position[0], kReleaseX + 1.6f),
          "a linked sample inside two yards keeps one track at the sample position");

    LiveLightWalkResult gone = ReleaseClean(kReleaseSceneA);
    const LocalLightInputs coast = ReleaseRun(gone, 0, kReleaseFrame * 2.0);
    const LocalPointLight* ghost = FindReleaseId(coast, kReleaseSpell);
    const float damp = std::exp(-step / kLiveLightVelocityDampSeconds);
    const float expected = (kReleaseX + 1.6f) + kLiveLightMaxSpeed * damp * step;
    Check(ghost && LocalNear(ghost->position[0], expected) &&
              LocalNear(ghost->uploadedColor[0], WhiteUpload(EasedPeak(1.0f, 0.0f, step))),
          "a missing address eases toward zero and coasts at the clamped speed");
    const LocalLightInputs slower = ReleaseRun(gone, 0, kReleaseFrame * 3.0);
    const LocalPointLight* later = FindReleaseId(slower, kReleaseSpell);
    Check(ghost && later && later->position[0] > ghost->position[0] &&
              (later->position[0] - ghost->position[0]) < (ghost->position[0] - (kReleaseX + 1.6f)),
          "damping makes the next absent frame travel a shorter distance");

    ResetLiveLightTracks();
    LiveLightWalkResult still = ReleaseClean(kReleaseSceneA);
    const float nudged = kReleaseX + 0.008f;
    See(still, kReleaseSpell, kReleaseX, 1.0f);
    ReleaseRun(still, 0, 0.0);
    still.seen[0].position[0] = nudged;
    ReleaseRun(still, 0, kReleaseFrame);
    LiveLightWalkResult absent = ReleaseClean(kReleaseSceneA);
    const LocalLightInputs stayed = ReleaseRun(absent, 0, kReleaseFrame * 2.0);
    const LocalPointLight* quiet = FindReleaseId(stayed, kReleaseSpell);
    Check(quiet && LocalNear(quiet->position[0], nudged),
          "a live light slower than one yard per second stays where the sample left it");
}

static void CheckTinyGapDoesNotDivideSpeed()
{
    ResetLiveLightTracks();
    const double t1 = kReleaseFrame;
    const double t2 = t1 + 0.0002;
    const double t3 = t2 + kReleaseFrame;
    const float coastDt = static_cast<float>(t3 - t2);
    LiveLightWalkResult walk = ReleaseClean(kReleaseSceneA);
    See(walk, kReleaseSpell, kReleaseX, 1.0f);
    ReleaseRun(walk, 0, 0.0);
    walk.seen[0].position[0] = kReleaseX + 1.6f;
    ReleaseRun(walk, 0, t1);
    const float crept = kReleaseX + 1.6f + 0.001f;
    walk.seen[0].position[0] = crept;
    const LocalLightInputs held = ReleaseRun(walk, 0, t2);
    const LocalPointLight* linked = FindReleaseId(held, kReleaseSpell);
    Check(held.pointLightCount == 1 && linked && LocalNear(linked->position[0], crept),
          "a gap under five milliseconds keeps the linked sample and does not split the track");
    LiveLightWalkResult gone = ReleaseClean(kReleaseSceneA);
    const LocalLightInputs coast = ReleaseRun(gone, 0, t3);
    const LocalPointLight* ghost = FindReleaseId(coast, kReleaseSpell);
    const float kept =
        crept + kLiveLightMaxSpeed * std::exp(-coastDt / kLiveLightVelocityDampSeconds) * coastDt;
    Check(ghost && LocalNear(ghost->position[0], kept),
          "a gap under five milliseconds does not replace the stored speed");
}

static void CheckGhostRejectsItsOldAddress()
{
    const float step = ReleaseStep();
    ResetLiveLightTracks();
    LiveLightWalkResult walk = ReleaseClean(kReleaseSceneA);
    See(walk, kReleaseSpell, kReleaseX, 1.0f);
    ReleaseRun(walk, 0, 0.0);
    LiveLightWalkResult gone = ReleaseClean(kReleaseSceneA);
    ReleaseRun(gone, 0, kReleaseFrame);
    walk.seen[0].color[0] = 0.2f;
    walk.seen[0].color[1] = 0.2f;
    walk.seen[0].color[2] = 0.2f;
    const LocalLightInputs both = ReleaseRun(walk, 0, kReleaseFrame * 2.0);
    const float ghostPeak = EasedPeak(EasedPeak(1.0f, 0.0f, step), 0.0f, step);
    int ghosts = 0;
    int spawned = 0;
    bool placed = true;
    for (uint32_t i = 0; i < both.pointLightCount; ++i)
    {
        const LocalPointLight& light = both.pointLights[i];
        placed = placed && LocalNear(light.position[0], kReleaseX);
        if (LocalNear(light.uploadedColor[0], WhiteUpload(ghostPeak)))
            ++ghosts;
        if (LocalNear(light.uploadedColor[0], WhiteUpload(0.2f)))
            ++spawned;
    }
    Check(both.pointLightCount == 2 && ghosts == 1 && spawned == 1 && placed,
          "a reused address starts a new track and the ghost keeps its own peak and place");
}

static void CheckTwoYardSplit()
{
    const float step = ReleaseStep();
    ResetLiveLightTracks();
    LiveLightWalkResult walk = ReleaseClean(kReleaseSceneA);
    See(walk, kReleaseSpell, 0.0f, 1.0f);
    ReleaseRun(walk, 0, 0.0);
    walk.seen[0].position[0] = 10.0f;
    const LocalLightInputs split = ReleaseRun(walk, 0, kReleaseFrame);
    const LocalPointLight* oldLight = FindReleaseX(split, 0.0f);
    const LocalPointLight* spawned = FindReleaseX(split, 10.0f);
    const float eased = EasedPeak(1.0f, 0.0f, step);
    Check(split.pointLightCount == 2 && oldLight && spawned && oldLight->nativeId == kReleaseSpell &&
              spawned->nativeId == kReleaseSpell && LocalNear(oldLight->uploadedColor[0], WhiteUpload(eased)) &&
              LocalNear(spawned->uploadedColor[0], WhiteUpload(1.0f)),
          "a linked sample more than two yards from the prediction releases the old track and starts another");
}

static void CheckFileIndexesAreIgnored()
{
    ResetLiveLightTracks();
    LiveLightWalkResult walk = ReleaseClean(kReleaseSceneA);
    See(walk, 10, kReleaseX, 1.0f);
    const LocalLightInputs ignored = ReleaseRun(walk, 0, 0.0);
    Check(ignored.pointLightCount == 0, "a seen file index is not a live track");

    ResetLiveLightTracks();
    LocalLightInputs prefilled;
    prefilled.pointLightCount = 1;
    prefilled.mapLightCount = 1;
    prefilled.pointLights[0].nativeId = 3;
    prefilled.pointLights[0].position[0] = kReleaseX;
    prefilled.pointLights[0].color[0] = 1.0f;
    prefilled.pointLights[0].color[1] = 1.0f;
    prefilled.pointLights[0].color[2] = 1.0f;
    LiveLightWalkResult empty = ReleaseClean(kReleaseSceneA);
    const float camera[3] = {};
    const PointLightUpload upload{true, 1.0f};
    AdvanceLiveLightTracks(prefilled, empty, 0, upload, camera, 0.0);
    Check(prefilled.pointLightCount == 0, "a file light already in the upload is not adopted as a track");
    AdvanceLiveLightTracks(prefilled, empty, 0, upload, camera, kReleaseFrame);
    Check(prefilled.pointLightCount == 0, "the next empty walk uploads no adopted file light");
}

static void CheckDirtyAndMissingHoldTheSeat()
{
    const float step = ReleaseStep();
    ResetLiveLightTracks();
    LiveLightWalkResult walk = ReleaseClean(kReleaseSceneA);
    See(walk, kReleaseSpell, kReleaseX, 1.0f);
    ReleaseRun(walk, 0, 0.0);
    LiveLightWalkResult dirty;
    dirty.walk = LiveLightWalk::Dirty;
    dirty.scene = kReleaseSceneB;
    See(dirty, kReleaseSpell, kReleaseX, 0.2f);
    const LocalLightInputs held = ReleaseRun(dirty, 0, 1.0);
    const LocalPointLight* frozen = FindReleaseId(held, kReleaseSpell);
    Check(held.pointLightCount == 1 && frozen && LocalNear(frozen->uploadedColor[0], WhiteUpload(1.0f)),
          "a dirty walk restores the previous seat and leaves the stored peak unchanged");
    walk.seen[0].color[0] = 0.2f;
    walk.seen[0].color[1] = 0.2f;
    walk.seen[0].color[2] = 0.2f;
    const LocalLightInputs next = ReleaseRun(walk, 0, 1.0 + kReleaseFrame);
    const LocalPointLight* eased = FindReleaseId(next, kReleaseSpell);
    const float oneStep = EasedPeak(1.0f, 0.2f, step);
    Check(eased && LocalNear(eased->uploadedColor[0], WhiteUpload(oneStep)) &&
              !LocalNear(eased->uploadedColor[0], WhiteUpload(EasedPeak(1.0f, 0.2f, kLiveLightMaxDt))),
          "the clean frame after a dirty gap eases by that frame only");

    ResetLiveLightTracks();
    LiveLightWalkResult established = ReleaseClean(kReleaseSceneA);
    See(established, kReleaseSpell, kReleaseX, 1.0f);
    ReleaseRun(established, 0, 0.0);
    LiveLightWalkResult missing;
    missing.walk = LiveLightWalk::Missing;
    const LocalLightInputs restored = ReleaseRun(missing, 0, 1.0);
    const LocalPointLight* same = FindReleaseId(restored, kReleaseSpell);
    Check(restored.pointLightCount == 1 && same && LocalNear(same->uploadedColor[0], WhiteUpload(1.0f)),
          "a missing table restores the previous seat and leaves the stored peak unchanged");
    LiveLightWalkResult ended = ReleaseClean(kReleaseSceneA);
    const LocalLightInputs released = ReleaseRun(ended, 0, 1.0 + kReleaseFrame);
    const LocalPointLight* tail = FindReleaseId(released, kReleaseSpell);
    Check(released.pointLightCount == 1 && tail &&
              LocalNear(tail->uploadedColor[0], WhiteUpload(EasedPeak(1.0f, 0.0f, step))),
          "an empty walk on the same scene after a gap releases the light by one frame");

    ResetLiveLightTracks();
    ReleaseRun(established, 0, 0.0);
    ReleaseRun(missing, 0, 1.0);
    LiveLightWalkResult other = ReleaseClean(kReleaseSceneB);
    const LocalLightInputs cleared = ReleaseRun(other, 0, 1.0 + kReleaseFrame);
    Check(cleared.pointLightCount == 0,
          "a missing table keeps the scene, so the next clean walk on another scene drops the old tracks");
}

static void CheckMapAndSceneChangesClear()
{
    ResetLiveLightTracks();
    LiveLightWalkResult walk = ReleaseClean(kReleaseSceneA);
    See(walk, kReleaseSpell, kReleaseX, 1.0f);
    ReleaseRun(walk, 0, 0.0);
    LiveLightWalkResult empty = ReleaseClean(kReleaseSceneA);
    const LocalLightInputs left = ReleaseRun(empty, 1, kReleaseFrame);
    Check(left.pointLightCount == 0, "a map change drops the previous zone's live lights");
    See(empty, kReleaseSpell, kReleaseX, 0.2f);
    const LocalLightInputs arrived = ReleaseRun(empty, 1, kReleaseFrame * 2.0);
    const LocalPointLight* spawned = FindReleaseId(arrived, kReleaseSpell);
    Check(arrived.pointLightCount == 1 && spawned && LocalNear(spawned->uploadedColor[0], WhiteUpload(0.2f)),
          "the first sample on the new map is a new track at that sample's peak");

    ResetLiveLightTracks();
    ReleaseRun(walk, 0, 0.0);
    LiveLightWalkResult rebuilt = ReleaseClean(kReleaseSceneB);
    const LocalLightInputs dropped = ReleaseRun(rebuilt, 0, kReleaseFrame);
    Check(dropped.pointLightCount == 0, "a clean walk with a new scene pointer drops the previous tracks");
}

static void CheckClockEdges()
{
    const float step = ReleaseStep();
    ResetLiveLightTracks();
    LiveLightWalkResult walk = ReleaseClean(kReleaseSceneA);
    See(walk, kReleaseSpell, kReleaseX, 1.0f);
    ReleaseRun(walk, 0, 0.0);
    walk.seen[0].color[0] = 0.2f;
    walk.seen[0].color[1] = 0.2f;
    walk.seen[0].color[2] = 0.2f;
    const LocalLightInputs fell = ReleaseRun(walk, 0, kReleaseFrame);
    const LocalPointLight* eased = FindReleaseId(fell, kReleaseSpell);
    const float held = EasedPeak(1.0f, 0.2f, step);
    const LocalLightInputs back = ReleaseRun(walk, 0, kReleaseFrame * 0.5);
    const LocalPointLight* stuck = FindReleaseId(back, kReleaseSpell);
    Check(eased && stuck && LocalNear(stuck->uploadedColor[0], eased->uploadedColor[0]) &&
              LocalNear(stuck->uploadedColor[0], WhiteUpload(held)),
          "a clock that steps backwards contributes no release");

    ResetLiveLightTracks();
    LiveLightWalkResult bright = ReleaseClean(kReleaseSceneA);
    See(bright, kReleaseSpell, kReleaseX, 1.0f);
    ReleaseRun(bright, 0, 0.0);
    LiveLightWalkResult gone = ReleaseClean(kReleaseSceneA);
    const LocalLightInputs capped = ReleaseRun(gone, 0, 5.0);
    const LocalPointLight* light = FindReleaseId(capped, kReleaseSpell);
    Check(light && LocalNear(light->uploadedColor[0], WhiteUpload(EasedPeak(1.0f, 0.0f, kLiveLightMaxDt))),
          "a hitch longer than a tenth of a second releases by that cap");
}

static void CheckIncumbentKeepsItsSeat()
{
    constexpr uintptr_t kIncumbent = 0x21000;
    constexpr uintptr_t kNewcomer = 0x22000;
    constexpr int kFillers = 15;
    LiveLightWalkResult seated = ReleaseClean(kReleaseSceneA);
    See(seated, kIncumbent, kReleaseX, 1.0f);
    for (int i = 0; i < kFillers; ++i)
        See(seated, static_cast<uintptr_t>(0x30000 + i), kReleaseX, 2.0f);

    ResetLiveLightTracks();
    const LocalLightInputs first = ReleaseRun(seated, 0, 0.0);
    Check(first.pointLightCount == kMaxLocalPointLights, "the seat fixture uploads all sixteen lights");
    LiveLightWalkResult low = seated;
    See(low, kNewcomer, kReleaseX, 1.2f);
    const LocalLightInputs kept = ReleaseRun(low, 0, kReleaseFrame);
    Check(FindReleaseId(kept, kIncumbent) && !FindReleaseId(kept, kNewcomer),
          "an uploaded light keeps its seat against a newcomer below 1.25 times its priority");

    ResetLiveLightTracks();
    ReleaseRun(seated, 0, 0.0);
    LiveLightWalkResult high = seated;
    See(high, kNewcomer, kReleaseX, 1.3f);
    const LocalLightInputs taken = ReleaseRun(high, 0, kReleaseFrame);
    Check(FindReleaseId(taken, kNewcomer) && !FindReleaseId(taken, kIncumbent),
          "a newcomer above 1.25 times the uploaded light's priority takes that seat");
}

void CheckLiveLightRelease()
{
    CheckRiseSnapsAndFallEases();
    CheckHueHoldsThroughTheRelease();
    CheckBlackSampleStillUploads();
    CheckAbsenceCoastsAndAStillLightStays();
    CheckTinyGapDoesNotDivideSpeed();
    CheckGhostRejectsItsOldAddress();
    CheckTwoYardSplit();
    CheckFileIndexesAreIgnored();
    CheckDirtyAndMissingHoldTheSeat();
    CheckMapAndSceneChangesClear();
    CheckClockEdges();
    CheckIncumbentKeepsItsSeat();
    ResetLiveLightTracks();
}
