#pragma once

#include "engine_actors.h"

#include <vector>

constexpr int kGroundMistGrid = 128;
constexpr float kGroundMistTexel = 2.0f;
constexpr float kGroundMistWindow = kGroundMistTexel * static_cast<float>(kGroundMistGrid);
constexpr float kGroundMistAnchorReach = 80.0f;
constexpr float kGroundMistPlayerSkip = 2.0f;
constexpr float kGroundMistWake = 2.0f;
constexpr int kGroundMistSampleSide = 48;
constexpr float kGroundMistFloorGap = 40.0f;
constexpr float kGroundMistRoofGap = 3.0f;
constexpr float kGroundMistQuad = 100.0f / 24.0f;
constexpr float kGroundMistSeaTau = 2.0f;
constexpr int kGroundMistSeaRadius = 2;
constexpr float kGroundMistFloorMatch = 2.5f;
constexpr float kGroundMistFloorSlack = 1.5f;

struct GroundMistFloorHit
{
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

struct GroundMistDrive
{
    bool enabled = false;
    bool inZone = false;
    bool inLiquid = false;
    bool playerValid = false;
    float interior = 0.0f;
    float strength = 0.0f;
    float radius = 5.0f;
    float decay = 0.6f;
    float stir = 1.0f;
    float dt = 0.0f;
    float playerX = 0.0f;
    float playerY = 0.0f;
    float playerZ = 0.0f;
    bool playerHasZ = false;
    const GroundMistMover* movers = nullptr;
    int moverCount = 0;
};

class GroundMistField
{
public:
    GroundMistField();
    void Reset();
    bool Advance(const GroundMistDrive& drive);
    void Observe(const GroundMistFloorHit* hits, int count, float dt);
    bool Active() const { return m_active; }
    bool KnownAt(float x, float y) const;
    bool FilledAt(float x, float y) const;
    float FloorAt(float x, float y) const;
    float FilledFloorAt(float x, float y) const;
    float DensityAt(float x, float y, float height) const;
    float WakeAt(float x, float y) const;
    float SheetAt(float x, float y) const;
    float OriginX() const { return m_originX; }
    float OriginY() const { return m_originY; }
    void Pack(void* dst, int pitch, float height) const;
    void PackSheet(void* dst, int pitch) const;

private:
    struct Grid
    {
        std::vector<float> floorZ;
        std::vector<float> wake;
        std::vector<float> vx;
        std::vector<float> vy;
        std::vector<float> fog;
        std::vector<float> sx;
        std::vector<float> sy;
        std::vector<unsigned char> known;
        std::vector<unsigned char> filled;
    };
    struct Track
    {
        uint64_t guid = 0;
        float x = 0.0f;
        float y = 0.0f;
        bool live = false;
    };

    void Fill(Grid& grid);
    void ScrollTo(float originX, float originY);
    bool CellOf(float x, float y, int& ix, int& iy) const;
    float Sample(const std::vector<float>& field, float x, float y, float outside) const;
    float SampleFog(const std::vector<float>& field, float x, float y) const;
    void Advect(float dt);
    void Decay(float dt, float rate);
    void Push(float x, float y, float vx, float vy, float radius, float stir, float dt, float scale);
    void CarveSheet(float x, float y, float vx, float vy, float radius, float stir, float dt, float scale);
    void ClampWakes();
    void NoteLanding(const GroundMistDrive& drive);
    void ApplyBurst(float dt);
    void SettleSheet(float dt);
    void StirUnits(const GroundMistDrive& drive);
    void StirPlayer(const GroundMistDrive& drive, float dt);
    void StampAccepted(const GroundMistFloorHit* hits, int count, const std::vector<int>& cells,
                       const std::vector<float>& floors);
    bool SeaAt(int ix, int iy, float& sea) const;

    struct StirMark
    {
        float x = 0.0f;
        float y = 0.0f;
        float vx = 0.0f;
        float vy = 0.0f;
        float radius = 0.0f;
        float stir = 0.0f;
        float dt = 0.0f;
        float scale = 0.0f;
    };

    Grid m_grid[2];
    int m_front = 0;
    StirMark m_marks[1 + kMaxGroundMistMovers] = {};
    int m_markCount = 0;
    Track m_track[kMaxGroundMistMovers] = {};
    float m_originX = 0.0f;
    float m_originY = 0.0f;
    float m_prevX = 0.0f;
    float m_prevY = 0.0f;
    float m_prevZ = 0.0f;
    float m_prevVz = 0.0f;
    float m_fallVz = 0.0f;
    float m_burstX = 0.0f;
    float m_burstY = 0.0f;
    float m_burstRadius = 0.0f;
    bool m_placed = false;
    bool m_havePlayer = false;
    bool m_haveZ = false;
    bool m_ascended = false;
    bool m_burst = false;
    bool m_active = false;
};

struct GroundMistTap
{
    float floorZ = 0.0f;
    float wake = 0.0f;
    float known = 0.0f;
    float density = 0.0f;
};

struct GroundMistGathered
{
    float floorZ = 0.0f;
    float wake = 0.0f;
    float density = 0.0f;
    float weight = 0.0f;
};

bool GroundMistZone(int mapId, float x, float y);
float GroundMistInteriorWeight(bool aware, bool cameraInterior, float blend);
float GroundMistHitWeight(float hitZ, float floorZ, float crown);
float GroundMistClear(float wake);
float GroundMistDensity(float sea, float floorZ, float height);
float GroundMistVeil(float strength, float coverage);
bool GroundMistTapDraws(float known, float density, bool filter);
GroundMistGathered GroundMistGather(const GroundMistTap taps[4], const float weights[4], bool filter);
float GroundMistPatch(float x, float y);
float GroundMistOnFloor(float hitZ, float floorZ);
float GroundMistSheetCover(float onFloor, float sheet, float density, float edge);
