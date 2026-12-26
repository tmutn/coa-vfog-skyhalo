#include "ground_mist.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace
{
constexpr float kMinSpeed = 0.15f;
constexpr float kFullSpeed = 4.5f;
constexpr float kVelocityCap = 12.0f;
constexpr float kForce = 90.0f;
constexpr float kUnitScale = 0.45f;
constexpr float kMaxStep = 0.05f;
constexpr int kGrid = kGroundMistGrid;
constexpr int kCells = kGrid * kGrid;

struct ZoneBox
{
    int map;
    float x0;
    float x1;
    float y0;
    float y1;
};

const ZoneBox kAllow[] = {
    {0, -15422.0f, -11168.0f, -4160.0f, 2220.0f}, {0, -11733.0f, -9400.0f, -483.0f, 3016.0f},
    {0, -11516.0f, -9716.0f, -1866.0f, 833.0f},    {0, -11150.0f, -9620.0f, -4516.0f, -2222.0f},
    {0, -10254.0f, -7939.0f, -1935.0f, 1535.0f},   {0, -4904.0f, -2147.0f, -4525.0f, -389.0f},
    {0, -2533.0f, -133.0f, -4466.0f, -866.0f},     {0, -1733.0f, 400.0f, -2133.0f, 1066.0f},
    {0, -1133.0f, 1666.0f, -750.0f, 3450.0f},      {0, 500.0f, 3366.0f, -3883.0f, 416.0f},
    {0, 824.0f, 3837.0f, -1485.0f, 3033.0f},       {0, 1016.0f, 3704.0f, -6318.0f, -2287.0f},
    {1, -8433.0f, -5966.0f, -3166.0f, 533.0f},     {1, -5533.0f, -2033.0f, -6225.0f, -974.0f},
    {1, -5143.0f, 1612.0f, -7510.0f, 2622.0f},     {1, -3697.0f, -272.0f, -3089.0f, 2047.0f},
    {1, 829.0f, 4672.0f, -4066.0f, 1700.0f},       {1, 3966.0f, 8333.0f, -3608.0f, 2941.0f},
};

const ZoneBox kExclude[] = {
    {0, -9154.0f, -7995.0f, -14.0f, 1722.0f},
    {0, 1237.0f, 1877.0f, -86.0f, 873.0f},
    {1, 1338.0f, 2273.0f, -5083.0f, -3680.0f},
};

bool Inside(const ZoneBox& box, int mapId, float x, float y)
{
    return mapId == box.map && x >= box.x0 && x <= box.x1 && y >= box.y0 && y <= box.y1;
}

int Cell(int x, int y)
{
    return y * kGrid + x;
}

float SnapOrigin(float player)
{
    const float raw = player - kGroundMistWindow * 0.5f;
    return std::floor(raw / kGroundMistTexel) * kGroundMistTexel;
}

float ClampedStep(float dt)
{
    if (!std::isfinite(dt) || dt < 0.0f)
        return 0.0f;
    return std::min(dt, kMaxStep);
}
}

GroundMistField::GroundMistField()
{
    for (Grid& grid : m_grid)
    {
        grid.ox.assign(kCells, 0.0f);
        grid.oy.assign(kCells, 0.0f);
        grid.vx.assign(kCells, 0.0f);
        grid.vy.assign(kCells, 0.0f);
    }
}

void GroundMistField::Fill(Grid& grid)
{
    std::fill(grid.ox.begin(), grid.ox.end(), 0.0f);
    std::fill(grid.oy.begin(), grid.oy.end(), 0.0f);
    std::fill(grid.vx.begin(), grid.vx.end(), 0.0f);
    std::fill(grid.vy.begin(), grid.vy.end(), 0.0f);
}

void GroundMistField::Reset()
{
    Fill(m_grid[0]);
    Fill(m_grid[1]);
    m_front = 0;
    m_placed = false;
    m_active = false;
    m_originX = 0.0f;
    m_originY = 0.0f;
    for (Track& track : m_track)
        track = {};
}

float GroundMistField::Sample(const std::vector<float>& field, float x, float y, float outside) const
{
    const float fx = (x - m_originX) / kGroundMistTexel - 0.5f;
    const float fy = (y - m_originY) / kGroundMistTexel - 0.5f;
    const int x0 = static_cast<int>(std::floor(fx));
    const int y0 = static_cast<int>(std::floor(fy));
    const float tx = fx - static_cast<float>(x0);
    const float ty = fy - static_cast<float>(y0);
    auto at = [&](int cx, int cy) {
        if (cx < 0 || cy < 0 || cx >= kGrid || cy >= kGrid)
            return outside;
        return field[static_cast<size_t>(Cell(cx, cy))];
    };
    const float a = at(x0, y0);
    const float b = at(x0 + 1, y0);
    const float c = at(x0, y0 + 1);
    const float d = at(x0 + 1, y0 + 1);
    const float top = a + (b - a) * tx;
    const float bottom = c + (d - c) * tx;
    return top + (bottom - top) * ty;
}

void GroundMistField::ScrollTo(float originX, float originY)
{
    const float rawX = (originX - m_originX) / kGroundMistTexel;
    const float rawY = (originY - m_originY) / kGroundMistTexel;
    m_originX = originX;
    m_originY = originY;
    Grid& src = m_grid[m_front];
    if (!std::isfinite(rawX) || !std::isfinite(rawY) || std::abs(rawX) >= static_cast<float>(kGrid) ||
        std::abs(rawY) >= static_cast<float>(kGrid))
    {
        Fill(src);
        return;
    }
    const int shiftX = static_cast<int>(std::lround(rawX));
    const int shiftY = static_cast<int>(std::lround(rawY));
    if (shiftX == 0 && shiftY == 0)
        return;
    Grid& dst = m_grid[m_front ^ 1];
    for (int y = 0; y < kGrid; ++y)
    {
        for (int x = 0; x < kGrid; ++x)
        {
            const int sx = x + shiftX;
            const int sy = y + shiftY;
            const int dest = Cell(x, y);
            if (sx < 0 || sy < 0 || sx >= kGrid || sy >= kGrid)
            {
                dst.ox[static_cast<size_t>(dest)] = 0.0f;
                dst.oy[static_cast<size_t>(dest)] = 0.0f;
                dst.vx[static_cast<size_t>(dest)] = 0.0f;
                dst.vy[static_cast<size_t>(dest)] = 0.0f;
            }
            else
            {
                const int from = Cell(sx, sy);
                dst.ox[static_cast<size_t>(dest)] = src.ox[static_cast<size_t>(from)];
                dst.oy[static_cast<size_t>(dest)] = src.oy[static_cast<size_t>(from)];
                dst.vx[static_cast<size_t>(dest)] = src.vx[static_cast<size_t>(from)];
                dst.vy[static_cast<size_t>(dest)] = src.vy[static_cast<size_t>(from)];
            }
        }
    }
    m_front ^= 1;
}

void GroundMistField::Advect(float dt)
{
    const Grid& src = m_grid[m_front];
    Grid& dst = m_grid[m_front ^ 1];
    for (int y = 0; y < kGrid; ++y)
    {
        for (int x = 0; x < kGrid; ++x)
        {
            const int index = Cell(x, y);
            const float wx = m_originX + (static_cast<float>(x) + 0.5f) * kGroundMistTexel;
            const float wy = m_originY + (static_cast<float>(y) + 0.5f) * kGroundMistTexel;
            const float bx = wx - src.vx[static_cast<size_t>(index)] * dt;
            const float by = wy - src.vy[static_cast<size_t>(index)] * dt;
            dst.ox[static_cast<size_t>(index)] = Sample(src.ox, bx, by, 0.0f);
            dst.oy[static_cast<size_t>(index)] = Sample(src.oy, bx, by, 0.0f);
            dst.vx[static_cast<size_t>(index)] = Sample(src.vx, bx, by, 0.0f);
            dst.vy[static_cast<size_t>(index)] = Sample(src.vy, bx, by, 0.0f);
        }
    }
    m_front ^= 1;
}

void GroundMistField::Decay(float dt, float rate)
{
    const float keep = std::exp(-std::max(rate, 0.0f) * dt);
    Grid& grid = m_grid[m_front];
    for (int i = 0; i < kCells; ++i)
    {
        grid.ox[static_cast<size_t>(i)] *= keep;
        grid.oy[static_cast<size_t>(i)] *= keep;
        grid.vx[static_cast<size_t>(i)] *= keep;
        grid.vy[static_cast<size_t>(i)] *= keep;
    }
}

void GroundMistField::Push(float x, float y, float vx, float vy, float radius, float stir, float dt, float scale)
{
    const float speed = std::sqrt(vx * vx + vy * vy);
    if (!std::isfinite(speed) || !(speed >= kMinSpeed) || !(dt > 0.0f) || !(radius > 0.0f) || !(stir > 0.0f))
        return;
    const float push = std::min(speed / kFullSpeed, 1.0f) * stir * scale;
    const float mx = vx / speed;
    const float my = vy / speed;
    const int reach = static_cast<int>(std::ceil(radius / kGroundMistTexel)) + 1;
    const int cx = static_cast<int>(std::floor((x - m_originX) / kGroundMistTexel));
    const int cy = static_cast<int>(std::floor((y - m_originY) / kGroundMistTexel));
    Grid& grid = m_grid[m_front];
    for (int iy = cy - reach; iy <= cy + reach; ++iy)
    {
        for (int ix = cx - reach; ix <= cx + reach; ++ix)
        {
            if (ix < 0 || iy < 0 || ix >= kGrid || iy >= kGrid)
                continue;
            const float wx = m_originX + (static_cast<float>(ix) + 0.5f) * kGroundMistTexel;
            const float wy = m_originY + (static_cast<float>(iy) + 0.5f) * kGroundMistTexel;
            const float dx = wx - x;
            const float dy = wy - y;
            const float dist = std::sqrt(dx * dx + dy * dy);
            if (!(dist < radius) || dist < 1.0e-3f)
                continue;
            const float nx = dx / dist;
            const float ny = dy / dist;
            const float fall = 1.0f - dist / radius;
            const size_t index = static_cast<size_t>(Cell(ix, iy));
            float& cellVx = grid.vx[index];
            float& cellVy = grid.vy[index];
            cellVx += (nx * 0.65f + mx * 0.35f) * push * fall * kForce * dt;
            cellVy += (ny * 0.65f + my * 0.35f) * push * fall * kForce * dt;
            const float speed2 = cellVx * cellVx + cellVy * cellVy;
            if (speed2 > kVelocityCap * kVelocityCap)
            {
                const float inv = kVelocityCap / std::sqrt(speed2);
                cellVx *= inv;
                cellVy *= inv;
            }
        }
    }
}

void GroundMistField::Integrate(float dt)
{
    if (!(dt > 0.0f))
        return;
    Grid& grid = m_grid[m_front];
    const float span = kGroundMistShift;
    for (int i = 0; i < kCells; ++i)
    {
        const size_t index = static_cast<size_t>(i);
        float& ox = grid.ox[index];
        float& oy = grid.oy[index];
        ox += grid.vx[index] * dt;
        oy += grid.vy[index] * dt;
        const float reach = ox * ox + oy * oy;
        if (reach > span * span)
        {
            const float inv = span / std::sqrt(reach);
            ox *= inv;
            oy *= inv;
        }
    }
}

void GroundMistField::StirUnits(const GroundMistDrive& drive)
{
    bool seen[kMaxGroundMistMovers] = {};
    const int count = std::clamp(drive.moverCount, 0, kMaxGroundMistMovers);
    for (int i = 0; i < count; ++i)
    {
        const GroundMistMover& mover = drive.movers[i];
        if (mover.guid == 0)
            continue;
        int slot = -1;
        int freeSlot = -1;
        for (int t = 0; t < kMaxGroundMistMovers; ++t)
        {
            if (m_track[t].live && m_track[t].guid == mover.guid)
                slot = t;
            else if (!m_track[t].live && freeSlot < 0)
                freeSlot = t;
        }
        if (slot < 0)
            slot = freeSlot;
        if (slot < 0)
            continue;
        seen[slot] = true;
        Track& track = m_track[slot];
        float vx = 0.0f;
        float vy = 0.0f;
        const bool known = track.live && track.guid == mover.guid && drive.dt > 0.0f;
        if (known)
        {
            vx = (mover.x - track.x) / drive.dt;
            vy = (mover.y - track.y) / drive.dt;
        }
        track.guid = mover.guid;
        track.x = mover.x;
        track.y = mover.y;
        track.live = true;
        const float pdx = mover.x - drive.playerX;
        const float pdy = mover.y - drive.playerY;
        if (pdx * pdx + pdy * pdy <= kGroundMistPlayerSkip * kGroundMistPlayerSkip)
            continue;
        if (known)
            Push(mover.x, mover.y, vx, vy, drive.radius, drive.stir, drive.dt, kUnitScale);
    }
    for (int t = 0; t < kMaxGroundMistMovers; ++t)
        if (!seen[t])
            m_track[t] = {};
}

bool GroundMistField::Advance(const GroundMistDrive& drive)
{
    const bool run = drive.enabled && drive.inZone && !drive.inLiquid && drive.interior < 1.0f &&
                     std::isfinite(drive.strength) && drive.strength > 0.0f && std::isfinite(drive.playerX) &&
                     std::isfinite(drive.playerY);
    if (!run)
    {
        if (m_active || m_placed)
            Reset();
        return false;
    }
    const float dt = ClampedStep(drive.dt);
    const float originX = SnapOrigin(drive.playerX);
    const float originY = SnapOrigin(drive.playerY);
    if (!m_placed)
    {
        m_originX = originX;
        m_originY = originY;
        Fill(m_grid[m_front]);
        m_prevX = drive.playerX;
        m_prevY = drive.playerY;
        m_placed = true;
        m_active = true;
        if (drive.movers && drive.moverCount > 0)
        {
            GroundMistDrive stirred = drive;
            stirred.dt = dt;
            StirUnits(stirred);
        }
        return true;
    }
    ScrollTo(originX, originY);
    Advect(dt);
    Decay(dt, drive.decay);
    const float pvx = dt > 0.0f ? (drive.playerX - m_prevX) / dt : 0.0f;
    const float pvy = dt > 0.0f ? (drive.playerY - m_prevY) / dt : 0.0f;
    Push(drive.playerX, drive.playerY, pvx, pvy, drive.radius, drive.stir, dt, 1.0f);
    if (drive.movers && drive.moverCount > 0)
    {
        GroundMistDrive stirred = drive;
        stirred.dt = dt;
        StirUnits(stirred);
    }
    else
        for (Track& track : m_track)
            track = {};
    Integrate(dt);
    m_prevX = drive.playerX;
    m_prevY = drive.playerY;
    m_active = true;
    return true;
}

float GroundMistField::ShiftAt(float x, float y) const
{
    if (!m_placed)
        return 0.0f;
    if (x < m_originX || y < m_originY || x >= m_originX + kGroundMistWindow || y >= m_originY + kGroundMistWindow)
        return 0.0f;
    const float ox = Sample(m_grid[m_front].ox, x, y, 0.0f);
    const float oy = Sample(m_grid[m_front].oy, x, y, 0.0f);
    return std::sqrt(ox * ox + oy * oy);
}

void GroundMistField::Pack(unsigned char* dst, int pitch) const
{
    if (!dst || pitch < kGrid * 4)
        return;
    const Grid& grid = m_grid[m_front];
    for (int y = 0; y < kGrid; ++y)
    {
        unsigned char* row = dst + static_cast<size_t>(y) * static_cast<size_t>(pitch);
        for (int x = 0; x < kGrid; ++x)
        {
            const size_t index = static_cast<size_t>(Cell(x, y));
            auto encode = [](float value) {
                const float unit = std::clamp(value / kGroundMistShift, -1.0f, 1.0f) * 0.5f + 0.5f;
                return static_cast<unsigned char>(std::lround(unit * 255.0f));
            };
            row[x * 4 + 0] = 0;
            row[x * 4 + 1] = encode(grid.oy[index]);
            row[x * 4 + 2] = encode(grid.ox[index]);
            row[x * 4 + 3] = 255;
        }
    }
}

bool GroundMistZone(int mapId, float x, float y)
{
    if (!std::isfinite(x) || !std::isfinite(y))
        return false;
    bool allowed = false;
    for (const ZoneBox& box : kAllow)
        if (Inside(box, mapId, x, y))
            allowed = true;
    if (!allowed)
        return false;
    for (const ZoneBox& box : kExclude)
        if (Inside(box, mapId, x, y))
            return false;
    return true;
}

float GroundMistInteriorWeight(bool aware, bool cameraInterior, float blend)
{
    return aware && cameraInterior && std::isfinite(blend) ? std::clamp(blend, 0.0f, 1.0f) : 0.0f;
}
