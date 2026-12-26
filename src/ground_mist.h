#pragma once

#include "engine_actors.h"

#include <vector>

constexpr int kGroundMistGrid = 128;
constexpr float kGroundMistWindow = 96.0f;
constexpr float kGroundMistTexel = kGroundMistWindow / static_cast<float>(kGroundMistGrid);
constexpr float kGroundMistAnchorReach = 80.0f;
constexpr float kGroundMistPlayerSkip = 2.0f;
constexpr float kGroundMistShift = 8.0f;

struct GroundMistDrive
{
    bool enabled = false;
    bool inZone = false;
    bool inLiquid = false;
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
    bool Active() const { return m_active; }
    float ShiftAt(float x, float y) const;
    float OriginX() const { return m_originX; }
    float OriginY() const { return m_originY; }
    void Pack(unsigned char* dst, int pitch) const;

private:
    struct Grid
    {
        std::vector<float> ox;
        std::vector<float> oy;
        std::vector<float> vx;
        std::vector<float> vy;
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
    float Sample(const std::vector<float>& field, float x, float y, float outside) const;
    void Advect(float dt);
    void Decay(float dt, float rate);
    void Push(float x, float y, float vx, float vy, float radius, float stir, float dt, float scale);
    void Integrate(float dt);
    void StirUnits(const GroundMistDrive& drive);

    Grid m_grid[2];
    int m_front = 0;
    Track m_track[kMaxGroundMistMovers] = {};
    float m_originX = 0.0f;
    float m_originY = 0.0f;
    float m_prevX = 0.0f;
    float m_prevY = 0.0f;
    bool m_placed = false;
    bool m_active = false;
};

bool GroundMistZone(int mapId, float x, float y);
float GroundMistInteriorWeight(bool aware, bool cameraInterior, float blend);
