#include "engine_actors.h"

#include "log.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>

namespace
{
constexpr uintptr_t kClientImageBase = 0x00400000;
constexpr uint32_t kClientTimestamp = 0x4C2452FE;
constexpr uintptr_t kClientConnection = 0x00C79CE0;
constexpr uintptr_t kLocalPlayerGuid = 0x00BD07A8;
constexpr uintptr_t kLocalPlayerGuidLoad = 0x00518D50;
constexpr uintptr_t kConnectionObjectManager = 0x2ED0;
constexpr uintptr_t kObjectManagerSize = 0xD8;
constexpr uintptr_t kManagerVisibleLinkOffset = 0xA4;
constexpr uintptr_t kManagerVisibleHead = 0xA8;
constexpr uintptr_t kManagerVisibleFirst = 0xAC;
constexpr uint32_t kVisibleListLinkOffset = 0x38;
constexpr uintptr_t kListEndMarker = 1;
constexpr uint32_t kMaxVisibleObjects = 4096;
constexpr uintptr_t kObjectDescriptors = 0x08;
constexpr uintptr_t kObjectGuid = 0x30;
constexpr uintptr_t kObjectPreviousLink = kVisibleListLinkOffset;
constexpr uintptr_t kObjectNext = kVisibleListLinkOffset + sizeof(uintptr_t);
constexpr uintptr_t kObjectWorldEntity = 0xB8;
constexpr uintptr_t kDescriptorTypeMask = 0x08;
constexpr uint32_t kUnitTypeBit = 0x8;
constexpr uintptr_t kUnitMovement = 0xD8;
constexpr uintptr_t kUnitMovementBlock = 0x788;
constexpr uintptr_t kUnitTransportGuid = 0x790;
constexpr uintptr_t kUnitPosition = 0x798;
constexpr uintptr_t kUnitMovementFlags = 0x7CC;
constexpr uintptr_t kUnitCollisionRadius = 0x850;
constexpr uintptr_t kUnitCollisionHeight = 0x854;
constexpr uintptr_t kUnitSize = kUnitCollisionHeight + sizeof(float);
constexpr uint32_t kSwimmingMovementFlag = 0x200000;
constexpr uintptr_t kEntityWorldPosition = 0x6C;
constexpr uintptr_t kEntityLiquidFlags = 0x7C;
constexpr uintptr_t kEntityLiquidSurface = 0x80;
constexpr uintptr_t kEntitySize = 0xC0;
constexpr uint32_t kEntityLiquidFound = 0x20;
constexpr uint32_t kEntitySurfaceCrossesBody = 0x100;
constexpr float kMaxWorldCoordinate = 100000.0f;
constexpr float kMaxCollisionRadius = 50.0f;
constexpr float kMaxCollisionHeight = 100.0f;
constexpr float kMinClientRippleDepthLimit = 1.0f;
constexpr float kClientRippleDepthLimitPerHeight = 2.0f;
constexpr size_t kMaxGuardBytes = 20;

struct GuardBytes
{
    const char* name;
    uintptr_t address;
    size_t size;
    unsigned char bytes[kMaxGuardBytes];
};

const GuardBytes kWaterContactLayout[] = {
    {"object manager store", 0x004D77A9, 12, {0x8B, 0x0D, 0xE0, 0x9C, 0xC7, 0x00, 0x89, 0x81, 0xD0, 0x2E, 0x00, 0x00}},
    {"visible list first object", 0x004D4B44, 14,
     {0x8B, 0x86, 0x08, 0x00, 0x00, 0x00, 0x05, 0xA8, 0x00, 0x00, 0x00, 0x8B, 0x40, 0x04}},
    {"visible list next object", 0x004D4B80, 18,
     {0x8B, 0x86, 0x08, 0x00, 0x00, 0x00, 0x05, 0xA4, 0x00, 0x00, 0x00, 0x8B, 0x00, 0x03, 0xC3, 0x8B, 0x58, 0x04}},
    {"visible list link offset", 0x004D6193, 5, {0xBA, 0x38, 0x00, 0x00, 0x00}},
    {"visible list link offset store", 0x004D6233, 6, {0x89, 0x96, 0xA4, 0x00, 0x00, 0x00}},
    {"object guid", 0x004D4B6D, 6, {0x8B, 0x4B, 0x34, 0x8B, 0x43, 0x30}},
    {"object type mask", 0x004D4DF1, 9, {0x8B, 0x48, 0x08, 0x8B, 0x55, 0x10, 0x85, 0x51, 0x08}},
    {"unit movement block", 0x0073F67A, 12, {0x8D, 0x86, 0x88, 0x07, 0x00, 0x00, 0x89, 0x86, 0xD8, 0x00, 0x00, 0x00}},
    {"unit position", 0x006E6F13, 9, {0x8B, 0x89, 0xD8, 0x00, 0x00, 0x00, 0x8B, 0x51, 0x10}},
    {"unit transport guid", 0x006E6F70, 12, {0x8B, 0x81, 0x90, 0x07, 0x00, 0x00, 0x8B, 0x91, 0x94, 0x07, 0x00, 0x00}},
    {"unit swimming flag", 0x00730DA2, 8, {0x8B, 0x40, 0x44, 0xA9, 0x00, 0x00, 0x20, 0x00}},
    {"unit collision radius store", 0x006E95AF, 6, {0xD9, 0x9E, 0xC8, 0x00, 0x00, 0x00}},
    {"unit collision height store", 0x006E95CE, 6, {0xD9, 0x9E, 0xCC, 0x00, 0x00, 0x00}},
    {"unit ripple depth limit", 0x0071CC28, 10, {0xD9, 0x86, 0x54, 0x08, 0x00, 0x00, 0xDC, 0xC0, 0xD9, 0xE8}},
    {"object world entity store", 0x007438B0, 6, {0x89, 0x86, 0xB8, 0x00, 0x00, 0x00}},
    {"entity liquid surface", 0x0077F1EA, 12, {0xF6, 0x40, 0x7C, 0x20, 0x74, 0x27, 0xD9, 0x80, 0x80, 0x00, 0x00, 0x00}},
    {"entity liquid body crossing", 0x0077F230, 12,
     {0x8B, 0x48, 0x7C, 0x8B, 0x55, 0x0C, 0xC1, 0xE9, 0x08, 0x83, 0xE1, 0x01}},
    {"entity world position store", 0x007803BD, 12,
     {0x89, 0x79, 0x6C, 0xD8, 0x65, 0xBC, 0x89, 0x59, 0x70, 0x89, 0x51, 0x74}},
};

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

bool FiniteWithin(float value, float minimum, float maximum)
{
    return std::isfinite(value) && value >= minimum && value <= maximum;
}

bool PlausibleContact(const WaterContact& c)
{
    for (float axis : c.position)
        if (!FiniteWithin(axis, -kMaxWorldCoordinate, kMaxWorldCoordinate))
            return false;
    return FiniteWithin(c.surface, -kMaxWorldCoordinate, kMaxWorldCoordinate) && c.radius > 0.0f &&
           FiniteWithin(c.radius, 0.0f, kMaxCollisionRadius) && c.height > 0.0f &&
           FiniteWithin(c.height, 0.0f, kMaxCollisionHeight) && WaterContactDepth(c) < ClientRippleDepthLimit(c.height);
}

double SquaredGroundDistance(const WaterContact& c, const float centre[3])
{
    const double dx = static_cast<double>(c.position[0]) - centre[0];
    const double dy = static_cast<double>(c.position[1]) - centre[1];
    return dx * dx + dy * dy;
}

bool Precedes(const WaterContact& a, const WaterContact& b, const float centre[3])
{
    const double aDistance = SquaredGroundDistance(a, centre);
    const double bDistance = SquaredGroundDistance(b, centre);
    if (aDistance != bDistance)
        return aDistance < bDistance;
    return a.guid < b.guid;
}

bool LayoutMatchesUnsafe()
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
    for (const GuardBytes& guard : kWaterContactLayout)
        if (std::memcmp(reinterpret_cast<const void*>(guard.address), guard.bytes, guard.size) != 0)
        {
            VF_LOG_ERROR("water contacts: the client's %s at 0x%08X differs from the 12340 client; ripples get no "
                         "contacts and the client's splash and wake sprites stay",
                         guard.name, static_cast<unsigned>(guard.address));
            return false;
        }
    return true;
}

bool LayoutMatches()
{
    __try
    {
        return LayoutMatchesUnsafe();
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

bool IsUnit(uintptr_t object)
{
    const uintptr_t descriptors = Read<uintptr_t>(object + kObjectDescriptors);
    return ValidPointer(descriptors, kDescriptorTypeMask + sizeof(uint32_t)) &&
           (Read<uint32_t>(descriptors + kDescriptorTypeMask) & kUnitTypeBit) && ValidPointer(object, kUnitSize) &&
           Read<uintptr_t>(object + kUnitMovement) == object + kUnitMovementBlock;
}

bool ReadWaterContactUnsafe(uintptr_t object, WaterContact& contact)
{
    if (!IsUnit(object))
        return false;
    const uintptr_t entity = Read<uintptr_t>(object + kObjectWorldEntity);
    if (!ValidPointer(entity, kEntitySize))
        return false;
    const uint32_t liquid = Read<uint32_t>(entity + kEntityLiquidFlags);
    if (!(liquid & kEntityLiquidFound) || !(liquid & kEntitySurfaceCrossesBody))
        return false;
    contact.guid = Read<uint64_t>(object + kObjectGuid);
    contact.onTransport = Read<uint64_t>(object + kUnitTransportGuid) != 0;
    const uintptr_t position = contact.onTransport ? entity + kEntityWorldPosition : object + kUnitPosition;
    std::memcpy(contact.position, reinterpret_cast<const void*>(position), sizeof(contact.position));
    contact.surface = Read<float>(entity + kEntityLiquidSurface);
    contact.radius = Read<float>(object + kUnitCollisionRadius);
    contact.height = Read<float>(object + kUnitCollisionHeight);
    contact.swimming = (Read<uint32_t>(object + kUnitMovementFlags) & kSwimmingMovementFlag) != 0;
    return true;
}

bool WalkVisibleUnitsUnsafe(uintptr_t manager, const float centre[3], WaterContactFrame& out)
{
    if (!ValidPointer(manager, kObjectManagerSize) ||
        Read<uint32_t>(manager + kManagerVisibleLinkOffset) != kVisibleListLinkOffset)
        return false;
    uintptr_t previousLink = manager + kManagerVisibleHead;
    uintptr_t object = Read<uintptr_t>(manager + kManagerVisibleFirst);
    for (uint32_t visited = 0; object && !(object & kListEndMarker); ++visited)
    {
        if (visited == kMaxVisibleObjects)
        {
            out.truncated = true;
            return true;
        }
        if (!ValidPointer(object, kObjectNext + sizeof(uintptr_t)) ||
            Read<uintptr_t>(object + kObjectPreviousLink) != previousLink)
            return false;
        WaterContact contact;
        if (ReadWaterContactUnsafe(object, contact))
            engine::SelectWaterContact(out, contact, centre);
        previousLink = object + kObjectPreviousLink;
        object = Read<uintptr_t>(object + kObjectNext);
    }
    return true;
}

bool WalkVisibleUnits(uintptr_t manager, const float centre[3], WaterContactFrame& out)
{
    __try
    {
        return WalkVisibleUnitsUnsafe(manager, centre, out);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

bool ReadObjectManager(uintptr_t& manager)
{
    __try
    {
        manager = 0;
        const uintptr_t connection = Read<uintptr_t>(kClientConnection);
        if (!connection)
            return true;
        if (!ValidPointer(connection, kConnectionObjectManager + sizeof(uintptr_t)))
            return false;
        manager = Read<uintptr_t>(connection + kConnectionObjectManager);
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

bool ValidCentre(const float centre[3])
{
    for (int i = 0; i < 3; ++i)
        if (!FiniteWithin(centre[i], -kMaxWorldCoordinate, kMaxWorldCoordinate))
            return false;
    return true;
}

bool ReadLocalGuid(uint64_t& guid)
{
    __try
    {
        guid = Read<uint64_t>(kLocalPlayerGuid);
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

bool FindLocalPlayerUnsafe(uintptr_t manager, uint64_t guid, float xyz[3])
{
    if (!guid || !ValidPointer(manager, kObjectManagerSize) ||
        Read<uint32_t>(manager + kManagerVisibleLinkOffset) != kVisibleListLinkOffset)
        return false;
    uintptr_t previousLink = manager + kManagerVisibleHead;
    uintptr_t object = Read<uintptr_t>(manager + kManagerVisibleFirst);
    for (uint32_t visited = 0; object && !(object & kListEndMarker); ++visited)
    {
        if (visited == kMaxVisibleObjects)
            return false;
        if (!ValidPointer(object, kObjectNext + sizeof(uintptr_t)) ||
            Read<uintptr_t>(object + kObjectPreviousLink) != previousLink)
            return false;
        if (IsUnit(object) && Read<uint64_t>(object + kObjectGuid) == guid)
        {
            const bool onTransport = Read<uint64_t>(object + kUnitTransportGuid) != 0;
            const uintptr_t entity = Read<uintptr_t>(object + kObjectWorldEntity);
            if (onTransport && !ValidPointer(entity, kEntitySize))
                return false;
            const uintptr_t position = onTransport ? entity + kEntityWorldPosition : object + kUnitPosition;
            std::memcpy(xyz, reinterpret_cast<const void*>(position), sizeof(float) * 3);
            return FiniteWithin(xyz[0], -kMaxWorldCoordinate, kMaxWorldCoordinate) &&
                   FiniteWithin(xyz[1], -kMaxWorldCoordinate, kMaxWorldCoordinate) &&
                   FiniteWithin(xyz[2], -kMaxWorldCoordinate, kMaxWorldCoordinate);
        }
        previousLink = object + kObjectPreviousLink;
        object = Read<uintptr_t>(object + kObjectNext);
    }
    return false;
}

bool FindLocalPlayer(uintptr_t manager, uint64_t guid, float xyz[3])
{
    __try
    {
        return FindLocalPlayerUnsafe(manager, guid, xyz);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}
}

float WaterContactDepth(const WaterContact& contact)
{
    return contact.surface - contact.position[2];
}

float ClientRippleDepthLimit(float height)
{
    return std::max(kMinClientRippleDepthLimit, kClientRippleDepthLimitPerHeight * height);
}

namespace engine
{
bool SelectWaterContact(WaterContactFrame& frame, const WaterContact& contact, const float centre[3])
{
    if (frame.count > kMaxWaterContacts || !ValidCentre(centre) || !PlausibleContact(contact) ||
        SquaredGroundDistance(contact, centre) > static_cast<double>(kWaterContactRange) * kWaterContactRange)
        return false;
    uint32_t index = 0;
    while (index < frame.count && !Precedes(contact, frame.contacts[index], centre))
        ++index;
    if (index == kMaxWaterContacts)
        return false;
    const uint32_t count = std::min(frame.count + 1, kMaxWaterContacts);
    for (uint32_t i = count - 1; i > index; --i)
        frame.contacts[i] = frame.contacts[i - 1];
    frame.contacts[index] = contact;
    frame.count = count;
    return true;
}

bool CaptureWaterContactsFrom(uintptr_t objectManager, const float centre[3], WaterContactFrame& out)
{
    out = {};
    if (!ValidCentre(centre))
        return false;
    if (!objectManager)
        return true;
    WaterContactFrame captured;
    const bool valid = WalkVisibleUnits(objectManager, centre, captured);
    if (valid)
        out = captured;
    return valid;
}

bool WaterContactsSupported()
{
    static const bool supported = LayoutMatches();
    return supported;
}

bool CaptureWaterContacts(const float centre[3], WaterContactFrame& out)
{
    out = {};
    uintptr_t manager = 0;
    if (!WaterContactsSupported() || !ValidCentre(centre) || !ReadObjectManager(manager))
        return false;
    if (!CaptureWaterContactsFrom(manager, centre, out))
        return false;
    uintptr_t after = 0;
    if (ReadObjectManager(after) && after == manager)
        return true;
    out = {};
    return false;
}

struct GroundMistGather
{
    GroundMistMover movers[kMaxGroundMistMovers] = {};
    int count = 0;
    float centre[2] = {};
    float range = 0.0f;
};

bool PlausibleMover(const GroundMistMover& mover)
{
    return FiniteWithin(mover.x, -kMaxWorldCoordinate, kMaxWorldCoordinate) &&
           FiniteWithin(mover.y, -kMaxWorldCoordinate, kMaxWorldCoordinate) && mover.guid != 0;
}

double MoverDistance2(const GroundMistMover& mover, const float centre[2])
{
    const double dx = static_cast<double>(mover.x) - centre[0];
    const double dy = static_cast<double>(mover.y) - centre[1];
    return dx * dx + dy * dy;
}

bool MoverPrecedes(const GroundMistMover& a, const GroundMistMover& b, const float centre[2])
{
    const double aDistance = MoverDistance2(a, centre);
    const double bDistance = MoverDistance2(b, centre);
    if (aDistance != bDistance)
        return aDistance < bDistance;
    return a.guid < b.guid;
}

bool ReadGroundMistMover(uintptr_t object, GroundMistMover& mover)
{
    if (!IsUnit(object))
        return false;
    const bool onTransport = Read<uint64_t>(object + kUnitTransportGuid) != 0;
    const uintptr_t entity = Read<uintptr_t>(object + kObjectWorldEntity);
    if (onTransport && !ValidPointer(entity, kEntitySize))
        return false;
    const uintptr_t position = onTransport ? entity + kEntityWorldPosition : object + kUnitPosition;
    float xyz[3] = {};
    std::memcpy(xyz, reinterpret_cast<const void*>(position), sizeof(xyz));
    mover.guid = Read<uint64_t>(object + kObjectGuid);
    mover.x = xyz[0];
    mover.y = xyz[1];
    mover.radius = Read<float>(object + kUnitCollisionRadius);
    if (!std::isfinite(mover.radius) || mover.radius <= 0.0f || mover.radius > kMaxCollisionRadius)
        mover.radius = 0.5f;
    return PlausibleMover(mover);
}

bool SelectGroundMistMover(GroundMistGather& frame, const GroundMistMover& mover)
{
    if (frame.count > kMaxGroundMistMovers || !PlausibleMover(mover))
        return false;
    if (MoverDistance2(mover, frame.centre) > static_cast<double>(frame.range) * frame.range)
        return false;
    int index = 0;
    while (index < frame.count && !MoverPrecedes(mover, frame.movers[index], frame.centre))
        ++index;
    if (index == kMaxGroundMistMovers)
        return false;
    const int count = std::min(frame.count + 1, kMaxGroundMistMovers);
    for (int i = count - 1; i > index; --i)
        frame.movers[i] = frame.movers[i - 1];
    frame.movers[index] = mover;
    frame.count = count;
    return true;
}

bool WalkGroundMistUnsafe(uintptr_t manager, GroundMistGather& out)
{
    if (!ValidPointer(manager, kObjectManagerSize) ||
        Read<uint32_t>(manager + kManagerVisibleLinkOffset) != kVisibleListLinkOffset)
        return false;
    uintptr_t previousLink = manager + kManagerVisibleHead;
    uintptr_t object = Read<uintptr_t>(manager + kManagerVisibleFirst);
    for (uint32_t visited = 0; object && !(object & kListEndMarker); ++visited)
    {
        if (visited == kMaxVisibleObjects)
            return true;
        if (!ValidPointer(object, kObjectNext + sizeof(uintptr_t)) ||
            Read<uintptr_t>(object + kObjectPreviousLink) != previousLink)
            return false;
        GroundMistMover mover;
        if (ReadGroundMistMover(object, mover))
            SelectGroundMistMover(out, mover);
        previousLink = object + kObjectPreviousLink;
        object = Read<uintptr_t>(object + kObjectNext);
    }
    return true;
}

bool WalkGroundMist(uintptr_t manager, GroundMistGather& out)
{
    __try
    {
        return WalkGroundMistUnsafe(manager, out);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

bool CaptureGroundMistMovers(const float centre[2], float range, GroundMistMover* out, int& count)
{
    count = 0;
    if (!out || !(range > 0.0f) || !std::isfinite(range) || !std::isfinite(centre[0]) || !std::isfinite(centre[1]))
        return false;
    uintptr_t manager = 0;
    if (!WaterContactsSupported() || !ReadObjectManager(manager))
        return false;
    if (!manager)
        return true;
    GroundMistGather gathered;
    gathered.centre[0] = centre[0];
    gathered.centre[1] = centre[1];
    gathered.range = range;
    if (!WalkGroundMist(manager, gathered))
        return false;
    uintptr_t after = 0;
    if (!ReadObjectManager(after) || after != manager)
        return false;
    for (int i = 0; i < gathered.count; ++i)
        out[i] = gathered.movers[i];
    count = gathered.count;
    return true;
}

bool LocalPlayerGuidSupported()
{
    static int cached = -1;
    if (cached >= 0)
        return cached == 1;
    if (!WaterContactsSupported())
    {
        cached = 0;
        return false;
    }
    const unsigned char bytes[] = {0x55, 0x8B, 0xEC, 0xA1, 0xA8, 0x07, 0xBD, 0x00,
                                   0x8B, 0x0D, 0xAC, 0x07, 0xBD, 0x00};
    if (std::memcmp(reinterpret_cast<const void*>(kLocalPlayerGuidLoad), bytes, sizeof(bytes)) != 0)
    {
        VF_LOG_ERROR("local player: guid load at 0x00518D50 differs from the 12340 client; ground mist keeps "
                     "the camera look-at");
        cached = 0;
        return false;
    }
    cached = 1;
    return true;
}

bool CaptureLocalPlayerPosition(float xyz[3])
{
    if (!xyz || !LocalPlayerGuidSupported())
        return false;
    uint64_t guid = 0;
    if (!ReadLocalGuid(guid) || guid == 0)
        return false;
    uintptr_t manager = 0;
    if (!ReadObjectManager(manager) || !manager)
        return false;
    if (!FindLocalPlayer(manager, guid, xyz))
        return false;
    uintptr_t after = 0;
    if (!ReadObjectManager(after) || after != manager)
        return false;
    return true;
}
}
