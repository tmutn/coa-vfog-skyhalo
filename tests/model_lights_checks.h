#pragma once

#include "model_lights.h"

#include <cstdint>

namespace
{
constexpr uintptr_t kModelLightTestScene = 0x20000;
constexpr uintptr_t kModelLightTestBuckets = 0x30000;
constexpr uint32_t kModelLightTestStamp = 0x11;

struct ModelLightCalls
{
    ModelLightRecord* registered[kMaxLocalPointLights] = {};
    uint32_t registerCount = 0;
    ModelLightRecord* removed[kMaxLocalPointLights] = {};
    uint32_t removeCount = 0;
};

ModelLightCalls g_modelLightCalls;

void ResetModelLightCalls()
{
    g_modelLightCalls = {};
}

bool NoteModelLightRegister(ModelLightRecord* record)
{
    if (g_modelLightCalls.registerCount < kMaxLocalPointLights)
        g_modelLightCalls.registered[g_modelLightCalls.registerCount] = record;
    ++g_modelLightCalls.registerCount;
    return true;
}

void NoteModelLightRemove(ModelLightRecord* record)
{
    if (g_modelLightCalls.removeCount < kMaxLocalPointLights)
        g_modelLightCalls.removed[g_modelLightCalls.removeCount] = record;
    ++g_modelLightCalls.removeCount;
    if (record && record->previousLink)
        *reinterpret_cast<uintptr_t*>(record->previousLink) = record->next;
}

LocalPointLight ModelFileLamp(float x, float y, float z, uintptr_t nativeId)
{
    LocalPointLight light = {};
    light.position[0] = x;
    light.position[1] = y;
    light.position[2] = z;
    light.color[0] = 0.5f;
    light.color[1] = 0.25f;
    light.color[2] = 0.125f;
    light.uploadedColor[0] = 9.0f;
    light.uploadedColor[1] = 9.0f;
    light.uploadedColor[2] = 9.0f;
    light.attenuation[0] = 0.0f;
    light.attenuation[1] = 0.7f;
    light.attenuation[2] = 0.03f;
    light.enabled = 1;
    light.nativeId = nativeId;
    return light;
}

void PlantModelLightLink(ModelLightRecord& record, uintptr_t& slot, uintptr_t next)
{
    slot = reinterpret_cast<uintptr_t>(&record);
    record.previousLink = reinterpret_cast<uintptr_t>(&slot);
    record.next = next;
    record.enabled = 1;
    record.scene = kModelLightTestScene;
    record.position[0] = 8.0f;
}

bool ModelColourIsStored(const ModelLightPoint& point)
{
    return point.color[0] == 1.0f && point.color[1] == 0.5f && point.color[2] == 0.25f && point.color[0] != 9.0f &&
           point.attenuation[1] == 0.7f && point.attenuation[2] == 0.03f;
}

bool FilledModelLights(const ModelLightPool& pool)
{
    if (pool.count != kMaxLocalPointLights || pool.scene != kModelLightTestScene)
        return false;
    if (pool.buckets != kModelLightTestBuckets)
        return false;
    for (uint32_t i = 0; i < kMaxLocalPointLights; ++i)
    {
        const ModelLightRecord& record = pool.records[i];
        if (record.frameStamp != kModelLightTestStamp || record.scene != kModelLightTestScene || record.type != 1 ||
            record.enabled != 1)
            return false;
        if (record.position[0] != static_cast<float>(i + 1))
            return false;
        if (record.viewPosition[0] != 0.0f || record.viewPosition[1] != 0.0f || record.viewPosition[2] != 0.0f)
            return false;
    }
    return pool.records[0].attenuation[1] == 0.7f && pool.records[0].attenuation[2] == 0.03f &&
           pool.records[0].color[0] == 0.5f;
}

uint32_t ModelLightCallTarget(uintptr_t nextInstruction, const unsigned char* displacement)
{
    const uint32_t relative = static_cast<uint32_t>(displacement[0]) | (static_cast<uint32_t>(displacement[1]) << 8) |
                              (static_cast<uint32_t>(displacement[2]) << 16) |
                              (static_cast<uint32_t>(displacement[3]) << 24);
    return static_cast<uint32_t>(nextInstruction) + relative;
}
}

void CheckModelLights(const std::wstring& outDir, const std::wstring& shippedIni)
{
    Check(!Config().modelLights && Config().modelLightIntensity == 1.0f && Config().modelLightRange == 12.0f,
          "model lights default off at intensity 1 and range 12");
    const std::string shippedText = ReadText(shippedIni);
    Check(shippedText.find("ModelLights=0") != std::string::npos &&
              shippedText.find("ModelLightIntensity=1") != std::string::npos &&
              shippedText.find("ModelLightRange=12") != std::string::npos,
          "the shipped ini documents ModelLights=0, ModelLightIntensity=1, and ModelLightRange=12");

    const std::wstring modelIni = FullPath(outDir + L"\\model-lights.ini");
    Check(CopyFileW(shippedIni.c_str(), modelIni.c_str(), FALSE) != FALSE,
          "shipped CoAVolFog.ini copied for model lights");
    ConfigStore documented;
    documented.Load(NarrowPath(modelIni));
    Check(!documented.Get().modelLights && documented.Get().modelLightIntensity == 1.0f &&
              documented.Get().modelLightRange == 12.0f,
          "ModelLights=0 stays off at intensity 1 and range 12");
    WritePrivateProfileStringW(L"CoAVolFog", L"ModelLights", nullptr, modelIni.c_str());
    documented.Load(NarrowPath(modelIni));
    Check(!documented.Get().modelLights, "an absent ModelLights key stays off");
    WritePrivateProfileStringW(L"CoAVolFog", L"ModelLightRange", L"0", modelIni.c_str());
    documented.Load(NarrowPath(modelIni));
    Check(documented.Get().modelLightRange == 1.0f, "ModelLightRange=0 clamps to 1");
    WritePrivateProfileStringW(L"CoAVolFog", L"ModelLightRange", L"80", modelIni.c_str());
    documented.Load(NarrowPath(modelIni));
    Check(documented.Get().modelLightRange == 40.0f, "ModelLightRange=80 clamps to 40");
    WritePrivateProfileStringW(L"CoAVolFog", L"ModelLightRange", nullptr, modelIni.c_str());
    documented.Load(NarrowPath(modelIni));
    Check(documented.Get().modelLightRange == 12.0f, "an absent ModelLightRange key stays 12");
    WritePrivateProfileStringW(L"CoAVolFog", L"ModelLightIntensity", L"9", modelIni.c_str());
    documented.Load(NarrowPath(modelIni));
    Check(documented.Get().modelLightIntensity == 4.0f, "ModelLightIntensity=9 clamps to 4");
    WritePrivateProfileStringW(L"CoAVolFog", L"ModelLightIntensity", L"-1", modelIni.c_str());
    documented.Load(NarrowPath(modelIni));
    Check(documented.Get().modelLightIntensity == 0.0f, "ModelLightIntensity=-1 clamps to 0");
    Config off;
    Config on = off;
    on.modelLights = true;
    Check(!SameFogSettings(off, on) && SettingChanges(off, on) == "ModelLights 0 -> 1",
          "model lights discard fog history and log ModelLights 0 -> 1");
    Config brighter;
    brighter.modelLightIntensity = 2.0f;
    Check(!SameFogSettings(Config(), brighter) && SettingChanges(Config(), brighter) == "ModelLightIntensity 1 -> 2",
          "ModelLightIntensity defaults to 1 and discards fog history");
    Config wider;
    wider.modelLightRange = 20.0f;
    Check(!SameFogSettings(Config(), wider) && SettingChanges(Config(), wider) == "ModelLightRange 12 -> 20",
          "ModelLightRange defaults to 12 and discards fog history");

    const float camera[3] = {0.0f, 0.0f, 0.0f};
    ModelLightPoint gathered[kMaxLocalPointLights];
    const LocalPointLight atRange = ModelFileLamp(12.0f, 0.0f, 0.0f, 1);
    const LocalPointLight outside = ModelFileLamp(13.0f, 0.0f, 0.0f, 1);
    Check(CollectModelLightPoints(&atRange, 1, 1, camera, 12.0f, 2.0f, gathered, kMaxLocalPointLights) == 1 &&
              gathered[0].position[0] == 12.0f && ModelColourIsStored(gathered[0]),
          "a file lamp at 12 yards is published and intensity 2 doubles its stored colour");
    Check(CollectModelLightPoints(&outside, 1, 1, camera, 12.0f, 2.0f, gathered, kMaxLocalPointLights) == 0,
          "the same lamp at 13 yards is not published");
    Check(CollectModelLightPoints(&atRange, 1, 1, camera, 12.0f, 0.0f, gathered, kMaxLocalPointLights) == 0,
          "intensity 0 publishes nothing");
    const LocalPointLight liveId = ModelFileLamp(0.0f, 0.0f, 0.0f, kLiveLightNativeIdFloor);
    Check(CollectModelLightPoints(&liveId, 1, 1, camera, 12.0f, 1.0f, gathered, kMaxLocalPointLights) == 0,
          "a live id at 0x10000 is not published");
    LocalPointLight row[3];
    row[0] = ModelFileLamp(0.0f, 0.0f, 0.0f, 4);
    row[1] = ModelFileLamp(1.0f, 0.0f, 0.0f, 8);
    row[2] = ModelFileLamp(2.0f, 0.0f, 0.0f, kLiveLightNativeIdFloor);
    const uint32_t fromFile =
        CollectModelLightPoints(row, 3, 2, camera, 12.0f, 2.0f, gathered, kMaxLocalPointLights);
    Check(fromFile == 1 && gathered[0].position[0] == 1.0f && ModelColourIsStored(gathered[0]),
          "only an id below 0x10000 in the file slice is published, and uploaded colour is not used");

    Check(ModelLightBucket(-8530.0f, 413.0f) == 1302, "Stormwind (-8530, 413) hashes to bucket 1302");
    Check(ModelLightBucket(-8510.0f, 413.0f) == 1303, "twenty yards east crosses into bucket 1303");
    Check(ModelLightBucket(-8530.0f, 433.0f) == 1366, "twenty yards north crosses into bucket 1366");

    ModelLightPoint many[kMaxLocalPointLights + 1] = {};
    for (uint32_t i = 0; i < kMaxLocalPointLights + 1; ++i)
        many[i].position[0] = static_cast<float>(i + 1);
    many[0].color[0] = 0.5f;
    many[0].attenuation[1] = 0.7f;
    many[0].attenuation[2] = 0.03f;
    ModelLightPool pool;
    const uint32_t filled = FillModelLightPool(pool, many, kMaxLocalPointLights + 1, kModelLightTestScene,
                                               kModelLightTestBuckets, kModelLightTestStamp, nullptr);
    Check(filled == kMaxLocalPointLights && FilledModelLights(pool),
          "sixteen lamps fill the pool with stamp 0x11, and the seventeenth is not written");

    ModelLightPool dirty;
    dirty.records[0].previousLink = 0x51;
    dirty.records[0].next = 0x52;
    ModelLightPoint one = {};
    one.position[0] = 4.0f;
    one.color[0] = 0.2f;
    one.attenuation[1] = 0.7f;
    ResetModelLightCalls();
    const uint32_t skipped = FillModelLightPool(dirty, &one, 1, kModelLightTestScene, kModelLightTestBuckets,
                                                kModelLightTestStamp, NoteModelLightRegister);
    const bool dirtyKept = dirty.records[0].previousLink == 0x51 && dirty.records[0].next == 0x52;
    const bool nextSlot =
        skipped == 1 && g_modelLightCalls.registerCount == 1 && g_modelLightCalls.registered[0] == &dirty.records[1];
    const bool cleanRecord = dirtyKept && g_modelLightCalls.registered[0] != &dirty.records[0] &&
                             dirty.records[1].position[0] == 4.0f &&
                             dirty.records[1].frameStamp == kModelLightTestStamp &&
                             dirty.records[1].viewPosition[0] == 0.0f;
    Check(nextSlot && cleanRecord, "a record whose link fields are set is not registered, and those fields stay");

    ModelLightPool refused;
    uintptr_t refusedSlot = 0;
    refused.scene = kModelLightTestScene;
    refused.buckets = kModelLightTestBuckets;
    PlantModelLightLink(refused.records[0], refusedSlot, 0x44);
    const uintptr_t plantedSlot = refusedSlot;
    ResetModelLightCalls();
    ReleaseModelLightPool(refused, 0x40000, kModelLightTestBuckets, NoteModelLightRemove);
    Check(g_modelLightCalls.removeCount == 0 && refusedSlot == plantedSlot,
          "unlink is refused when the stored scene differs, and the fake bucket stays");

    ModelLightPool foreign;
    uintptr_t foreignSlot = 0x1111;
    foreign.scene = kModelLightTestScene;
    foreign.buckets = kModelLightTestBuckets;
    foreign.records[0].previousLink = reinterpret_cast<uintptr_t>(&foreignSlot);
    foreign.records[0].next = 0x44;
    foreign.records[0].enabled = 1;
    ResetModelLightCalls();
    ReleaseModelLightPool(foreign, kModelLightTestScene, kModelLightTestBuckets, NoteModelLightRemove);
    Check(g_modelLightCalls.removeCount == 0 && foreignSlot == 0x1111,
          "unlink is refused when previousLink does not point back at the record");

    ModelLightPool otherBuckets;
    uintptr_t otherSlot = 0;
    otherBuckets.scene = kModelLightTestScene;
    otherBuckets.buckets = kModelLightTestBuckets;
    PlantModelLightLink(otherBuckets.records[0], otherSlot, 0x44);
    const uintptr_t otherPlanted = otherSlot;
    ResetModelLightCalls();
    ReleaseModelLightPool(otherBuckets, kModelLightTestScene, 0x50000, NoteModelLightRemove);
    Check(g_modelLightCalls.removeCount == 0 && otherSlot == otherPlanted,
          "unlink is refused when the bucket table differs, and the fake bucket stays");

    ModelLightPool accepted;
    uintptr_t acceptedSlot = 0;
    accepted.scene = kModelLightTestScene;
    accepted.buckets = kModelLightTestBuckets;
    PlantModelLightLink(accepted.records[0], acceptedSlot, 0x44);
    ResetModelLightCalls();
    ReleaseModelLightPool(accepted, kModelLightTestScene, kModelLightTestBuckets, NoteModelLightRemove);
    Check(g_modelLightCalls.removeCount == 1 && g_modelLightCalls.removed[0] == &accepted.records[0] &&
              acceptedSlot == 0x44 && accepted.records[0].position[0] == 8.0f,
          "a matching scene and back-pointer calls remove once, writes the fake bucket, and keeps the position");

    ModelLightPool held;
    uintptr_t heldSlots[kMaxLocalPointLights] = {};
    held.scene = kModelLightTestScene;
    held.buckets = kModelLightTestBuckets;
    held.count = kMaxLocalPointLights;
    ModelLightPoint replacements[kMaxLocalPointLights] = {};
    replacements[0].position[0] = 99.0f;
    for (uint32_t i = 0; i < kMaxLocalPointLights; ++i)
        PlantModelLightLink(held.records[i], heldSlots[i], 0x70 + i);
    ResetModelLightCalls();
    const uint32_t published =
        PublishModelLightPoints(held, false, replacements, kMaxLocalPointLights, kModelLightTestScene,
                                kModelLightTestBuckets, kModelLightTestStamp, NoteModelLightRegister,
                                NoteModelLightRemove);
    bool unlinked = published == 0 && g_modelLightCalls.registerCount == 0 &&
                    g_modelLightCalls.removeCount == kMaxLocalPointLights && held.count == 0;
    for (uint32_t i = 0; i < kMaxLocalPointLights; ++i)
        unlinked = unlinked && heldSlots[i] == 0x70 + i && held.records[i].previousLink == 0 &&
                   held.records[i].next == 0 && held.records[i].position[0] == 8.0f;
    Check(unlinked, "ModelLights off publishes nothing and unlinks a pool that was full");

    const unsigned char walk[] = {0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x20, 0x53, 0x8B, 0xD9, 0x56, 0x8B, 0x73, 0x20};
    const unsigned char buckets[] = {0x8B, 0x52, 0x24};
    const unsigned char head[] = {0x8B, 0x0C, 0x8A};
    const unsigned char stamp[] = {0x8B, 0x41, 0x04, 0x8B, 0x55, 0xFC, 0x3B, 0x42, 0x14};
    const unsigned char disable[] = {0x6A, 0x00, 0xE8, 0x9F, 0x71, 0x01, 0x00};
    const unsigned char offer[] = {0x51, 0x8B, 0xCF, 0xE8, 0x05, 0x6A, 0x01, 0x00};
    Check(sizeof(walk) == 13 && walk[0] == 0x55 && buckets[2] == 0x24 && head[0] == 0x8B && stamp[2] == 0x04 &&
              stamp[8] == 0x14,
          "0x81E400 walks scene+0x24 and compares the light stamp at +4 with the scene stamp at +0x14");
    const bool disableLands = ModelLightCallTarget(0x81E551, disable + 3) == 0x8356F0;
    const bool offerLands = ModelLightCallTarget(0x81E55B, offer + 4) == 0x834F60;
    Check(disableLands && offerLands,
          "0x81E400 disables a stale stamp through 0x8356F0 and offers the lamp through 0x834F60");
}
