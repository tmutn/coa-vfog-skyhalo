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
    float FloorAt(float x, float y) const;
    float WakeAt(float x, float y) const;
    float OriginX() const { return m_originX; }
    float OriginY() const { return m_originY; }
    void Pack(void* dst, int pitch) const;

private:
    struct Grid
    {
        std::vector<float> floorZ;
        std::vector<float> wake;
        std::vector<float> vx;
        std::vector<float> vy;
        std::vector<unsigned char> known;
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
    void Advect(float dt);
    void Decay(float dt, float rate);
    void Push(float x, float y, float vx, float vy, float radius, float stir, float dt, float scale);
    void ClampWakes();
    void StirUnits(const GroundMistDrive& drive);
    void StirPlayer(const GroundMistDrive& drive, float dt);

    Grid m_grid[2];
    int m_front = 0;
    Track m_track[kMaxGroundMistMovers] = {};
    float m_originX = 0.0f;
    float m_originY = 0.0f;
    float m_prevX = 0.0f;
    float m_prevY = 0.0f;
    bool m_placed = false;
    bool m_havePlayer = false;
    bool m_active = false;
};

bool GroundMistZone(int mapId, float x, float y);
float GroundMistInteriorWeight(bool aware, bool cameraInterior, float blend);
float GroundMistBandShare(float zEye, float zHit, float zLow, float zHigh, float rayLength);
