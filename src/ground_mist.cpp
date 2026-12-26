#include "ground_mist.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace
{
constexpr float kMinSpeed = 0.15f;
constexpr float kFullSpeed = 4.5f;
constexpr float kVelocityCap = 8.0f;
constexpr float kForce = 3.0f;
constexpr float kTrail = 0.5f;
constexpr float kUnitScale = 0.45f;
constexpr float kSheetCap = 2.0f;
constexpr float kSheetPush = 1.5f;
constexpr float kSheetSpeed = 6.0f;
constexpr float kWave = 6.0f;
constexpr float kSheetDrag = 1.2f;
constexpr float kSheetRefill = 0.25f;
constexpr float kLandSpeed = 3.0f;
constexpr float kLandMaxDrop = 12.0f;
constexpr float kBurstLife = 0.6f;
constexpr float kBurstSpread = 0.35f;
constexpr float kBurstPush = 4.0f;
constexpr float kMaxStep = 0.05f;
constexpr float kDropTau = 0.4f;
constexpr float kClimbTau = 2.0f;
constexpr int kMaxVotes = 12;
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

int CellIndex(int x, int y)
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

float Ease(float tau, float dt)
{
    if (!(dt > 0.0f) || !(tau > 0.0f))
        return 0.0f;
    return 1.0f - std::exp(-dt / tau);
}

void CapSpeed(float& vx, float& vy, float cap)
{
    const float speed2 = vx * vx + vy * vy;
    if (speed2 > cap * cap)
    {
        const float inv = cap / std::sqrt(speed2);
        vx *= inv;
        vy *= inv;
    }
}
}

GroundMistField::GroundMistField()
{
    for (Grid& grid : m_grid)
    {
        grid.floorZ.assign(kCells, 0.0f);
        grid.wake.assign(kCells, 0.0f);
        grid.vx.assign(kCells, 0.0f);
        grid.vy.assign(kCells, 0.0f);
        grid.fog.assign(kCells, 0.0f);
        grid.sx.assign(kCells, 0.0f);
        grid.sy.assign(kCells, 0.0f);
        grid.known.assign(kCells, 0);
        grid.filled.assign(kCells, 0);
    }
}

void GroundMistField::Fill(Grid& grid)
{
    std::fill(grid.floorZ.begin(), grid.floorZ.end(), 0.0f);
    std::fill(grid.wake.begin(), grid.wake.end(), 0.0f);
    std::fill(grid.vx.begin(), grid.vx.end(), 0.0f);
    std::fill(grid.vy.begin(), grid.vy.end(), 0.0f);
    if (grid.fog.size() != static_cast<size_t>(kCells))
    {
        grid.fog.assign(static_cast<size_t>(kCells), 0.0f);
        grid.sx.assign(static_cast<size_t>(kCells), 0.0f);
        grid.sy.assign(static_cast<size_t>(kCells), 0.0f);
    }
    std::fill(grid.known.begin(), grid.known.end(), static_cast<unsigned char>(0));
    std::fill(grid.filled.begin(), grid.filled.end(), static_cast<unsigned char>(0));
    for (int y = 0; y < kGrid; ++y)
    {
        for (int x = 0; x < kGrid; ++x)
        {
            const size_t index = static_cast<size_t>(CellIndex(x, y));
            const float wx = m_originX + (static_cast<float>(x) + 0.5f) * kGroundMistTexel;
            const float wy = m_originY + (static_cast<float>(y) + 0.5f) * kGroundMistTexel;
            grid.fog[index] = GroundMistPatch(wx, wy);
            grid.sx[index] = 0.0f;
            grid.sy[index] = 0.0f;
        }
    }
}

void GroundMistField::Reset()
{
    Fill(m_grid[0]);
    Fill(m_grid[1]);
    m_front = 0;
    m_placed = false;
    m_havePlayer = false;
    m_haveZ = false;
    m_burst = false;
    m_burstAge = 0.0f;
    m_prevZ = 0.0f;
    m_prevVz = 0.0f;
    m_active = false;
    m_markCount = 0;
    m_originX = 0.0f;
    m_originY = 0.0f;
    for (Track& track : m_track)
        track = {};
}

bool GroundMistField::CellOf(float x, float y, int& ix, int& iy) const
{
    if (!m_placed || !std::isfinite(x) || !std::isfinite(y))
        return false;
    if (x < m_originX || y < m_originY || x >= m_originX + kGroundMistWindow || y >= m_originY + kGroundMistWindow)
        return false;
    ix = static_cast<int>(std::floor((x - m_originX) / kGroundMistTexel));
    iy = static_cast<int>(std::floor((y - m_originY) / kGroundMistTexel));
    return ix >= 0 && iy >= 0 && ix < kGrid && iy < kGrid;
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
        return field[static_cast<size_t>(CellIndex(cx, cy))];
    };
    const float a = at(x0, y0);
    const float b = at(x0 + 1, y0);
    const float c = at(x0, y0 + 1);
    const float d = at(x0 + 1, y0 + 1);
    const float top = a + (b - a) * tx;
    const float bottom = c + (d - c) * tx;
    return top + (bottom - top) * ty;
}

float GroundMistField::SampleFog(const std::vector<float>& field, float x, float y) const
{
    const float fx = (x - m_originX) / kGroundMistTexel - 0.5f;
    const float fy = (y - m_originY) / kGroundMistTexel - 0.5f;
    const int x0 = static_cast<int>(std::floor(fx));
    const int y0 = static_cast<int>(std::floor(fy));
    const float tx = fx - static_cast<float>(x0);
    const float ty = fy - static_cast<float>(y0);
    auto at = [&](int cx, int cy) {
        if (cx < 0 || cy < 0 || cx >= kGrid || cy >= kGrid)
        {
            const float wx = m_originX + (static_cast<float>(cx) + 0.5f) * kGroundMistTexel;
            const float wy = m_originY + (static_cast<float>(cy) + 0.5f) * kGroundMistTexel;
            return GroundMistPatch(wx, wy);
        }
        return field[static_cast<size_t>(CellIndex(cx, cy))];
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
            const int dest = CellIndex(x, y);
            const size_t index = static_cast<size_t>(dest);
            if (sx < 0 || sy < 0 || sx >= kGrid || sy >= kGrid)
            {
                dst.floorZ[index] = 0.0f;
                dst.wake[index] = 0.0f;
                dst.vx[index] = 0.0f;
                dst.vy[index] = 0.0f;
                const float wx = m_originX + (static_cast<float>(x) + 0.5f) * kGroundMistTexel;
                const float wy = m_originY + (static_cast<float>(y) + 0.5f) * kGroundMistTexel;
                dst.fog[index] = GroundMistPatch(wx, wy);
                dst.sx[index] = 0.0f;
                dst.sy[index] = 0.0f;
                dst.known[index] = 0;
                dst.filled[index] = 0;
            }
            else
            {
                const size_t from = static_cast<size_t>(CellIndex(sx, sy));
                dst.floorZ[index] = src.floorZ[from];
                dst.wake[index] = src.wake[from];
                dst.vx[index] = src.vx[from];
                dst.vy[index] = src.vy[from];
                dst.fog[index] = src.fog[from];
                dst.sx[index] = src.sx[from];
                dst.sy[index] = src.sy[from];
                dst.known[index] = src.known[from];
                dst.filled[index] = src.filled[from];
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
            const int index = CellIndex(x, y);
            const size_t cell = static_cast<size_t>(index);
            const float wx = m_originX + (static_cast<float>(x) + 0.5f) * kGroundMistTexel;
            const float wy = m_originY + (static_cast<float>(y) + 0.5f) * kGroundMistTexel;
            const float bx = wx - src.vx[cell] * dt;
            const float by = wy - src.vy[cell] * dt;
            const float fx = wx - src.sx[cell] * dt;
            const float fy = wy - src.sy[cell] * dt;
            dst.floorZ[cell] = src.floorZ[cell];
            dst.known[cell] = src.known[cell];
            dst.filled[cell] = src.filled[cell];
            dst.wake[cell] = Sample(src.wake, bx, by, 0.0f);
            dst.vx[cell] = Sample(src.vx, bx, by, 0.0f);
            dst.vy[cell] = Sample(src.vy, bx, by, 0.0f);
            dst.fog[cell] = SampleFog(src.fog, fx, fy);
            dst.sx[cell] = Sample(src.sx, fx, fy, 0.0f);
            dst.sy[cell] = Sample(src.sy, fx, fy, 0.0f);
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
        const size_t index = static_cast<size_t>(i);
        grid.wake[index] *= keep;
        grid.vx[index] *= keep;
        grid.vy[index] *= keep;
    }
}

void GroundMistField::Push(float x, float y, float vx, float vy, float radius, float stir, float dt, float scale)
{
    const float speed = std::sqrt(vx * vx + vy * vy);
    if (!std::isfinite(speed) || !(speed >= kMinSpeed) || !(dt > 0.0f) || !(radius > 0.0f) || !(stir > 0.0f))
        return;
    if (m_markCount < 1 + kMaxGroundMistMovers)
    {
        StirMark& mark = m_marks[m_markCount];
        mark.x = x;
        mark.y = y;
        mark.vx = vx;
        mark.vy = vy;
        mark.radius = radius;
        mark.stir = stir;
        mark.dt = dt;
        mark.scale = scale;
        m_markCount += 1;
    }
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
            const float fall = 1.0f - dist / radius;
            const size_t index = static_cast<size_t>(CellIndex(ix, iy));
            grid.wake[index] = std::clamp(grid.wake[index] - push * fall * kForce * dt, -kGroundMistWake,
                                           kGroundMistWake);
            float& cellVx = grid.vx[index];
            float& cellVy = grid.vy[index];
            cellVx += mx * push * fall * kTrail;
            cellVy += my * push * fall * kTrail;
            const float speed2 = cellVx * cellVx + cellVy * cellVy;
            if (speed2 > kVelocityCap * kVelocityCap)
            {
                const float inv = kVelocityCap / std::sqrt(speed2);
                cellVx *= inv;
                cellVy *= inv;
            }
            const float ox = dx / dist;
            const float oy = dy / dist;
            float& sheetVx = grid.sx[index];
            float& sheetVy = grid.sy[index];
            const float shove = push * kSheetPush;
            sheetVx += (mx * 0.65f + ox * 0.35f) * shove;
            sheetVy += (my * 0.65f + oy * 0.35f) * shove;
            CapSpeed(sheetVx, sheetVy, kSheetSpeed);
        }
    }
}

void GroundMistField::CarveSheet(float x, float y, float vx, float vy, float radius, float stir, float dt, float scale)
{
    const float speed = std::sqrt(vx * vx + vy * vy);
    if (!std::isfinite(speed) || !std::isfinite(scale) || !(speed >= kMinSpeed) || !(dt > 0.0f) || !(radius > 0.0f) ||
        !(stir > 0.0f))
        return;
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
            if (!(dist < radius))
                continue;
            float& fog = grid.fog[static_cast<size_t>(CellIndex(ix, iy))];
            if (dist < 1.0e-3f)
            {
                fog = 0.0f;
                continue;
            }
            const float fall = 1.0f - dist / radius;
            const float cover = (ix == cx && iy == cy) ? 1.0f : fall;
            fog *= (1.0f - cover);
            if (fog < 0.0f)
                fog = 0.0f;
        }
    }
}

void GroundMistField::ClampWakes()
{
    Grid& grid = m_grid[m_front];
    for (float& wake : grid.wake)
        wake = std::clamp(wake, -kGroundMistWake, kGroundMistWake);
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
        if (drive.playerValid)
        {
            const float pdx = mover.x - drive.playerX;
            const float pdy = mover.y - drive.playerY;
            if (pdx * pdx + pdy * pdy <= kGroundMistPlayerSkip * kGroundMistPlayerSkip)
                continue;
        }
        if (known)
            Push(mover.x, mover.y, vx, vy, drive.radius, drive.stir, drive.dt, kUnitScale);
    }
    for (int t = 0; t < kMaxGroundMistMovers; ++t)
        if (!seen[t])
            m_track[t] = {};
}

void GroundMistField::StirPlayer(const GroundMistDrive& drive, float dt)
{
    if (!drive.playerValid)
    {
        m_havePlayer = false;
        return;
    }
    if (m_havePlayer && dt > 0.0f)
    {
        const float pvx = (drive.playerX - m_prevX) / dt;
        const float pvy = (drive.playerY - m_prevY) / dt;
        Push(drive.playerX, drive.playerY, pvx, pvy, drive.radius, drive.stir, dt, 1.0f);
    }
    m_prevX = drive.playerX;
    m_prevY = drive.playerY;
    m_havePlayer = true;
}

bool GroundMistField::Advance(const GroundMistDrive& drive)
{
    m_markCount = 0;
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
        m_placed = true;
        m_active = true;
        m_havePlayer = false;
        StirPlayer(drive, 0.0f);
        if (drive.movers && drive.moverCount > 0)
        {
            GroundMistDrive stirred = drive;
            stirred.dt = dt;
            StirUnits(stirred);
        }
        NoteLanding(drive);
        return true;
    }
    ScrollTo(originX, originY);
    Advect(dt);
    Decay(dt, drive.decay);
    StirPlayer(drive, dt);
    if (drive.movers && drive.moverCount > 0)
    {
        GroundMistDrive stirred = drive;
        stirred.dt = dt;
        StirUnits(stirred);
    }
    else
        for (Track& track : m_track)
            track = {};
    ClampWakes();
    NoteLanding(drive);
    SettleSheet(dt);
    const int carved = m_markCount;
    for (int mark = 0; mark < carved; ++mark)
    {
        const StirMark& stirred = m_marks[mark];
        CarveSheet(stirred.x, stirred.y, stirred.vx, stirred.vy, stirred.radius, stirred.stir, stirred.dt,
                   stirred.scale);
    }
    m_markCount = 0;
    ApplyBurst(dt);
    m_active = true;
    return true;
}

void GroundMistField::NoteLanding(const GroundMistDrive& drive)
{
    if (!drive.playerHasZ || !std::isfinite(drive.playerZ))
    {
        m_haveZ = false;
        m_prevVz = 0.0f;
        return;
    }
    const float step = drive.dt;
    if (m_haveZ && step > 0.0f && step <= 0.1f)
    {
        const float drop = drive.playerZ - m_prevZ;
        const float fall = drop / step;
        const bool slowed = fall > m_prevVz * 0.5f;
        const bool falling = m_prevVz < -kLandSpeed && m_prevVz > -40.0f;
        if (falling && slowed && drop > -kLandMaxDrop && drop < 0.0f)
        {
            m_burst = true;
            m_burstX = drive.playerX;
            m_burstY = drive.playerY;
            m_burstAge = 0.0f;
            m_burstImpact = std::min(-m_prevVz, 12.0f);
        }
        m_prevVz = fall;
    }
    else
        m_prevVz = 0.0f;
    m_prevZ = drive.playerZ;
    m_haveZ = true;
}

void GroundMistField::ApplyBurst(float dt)
{
    if (!m_burst || !(dt > 0.0f))
        return;
    m_burstAge += dt;
    if (m_burstAge > kBurstLife)
    {
        m_burst = false;
        return;
    }
    const float t = m_burstAge / kBurstLife;
    const float ease = 1.0f - (1.0f - t) * (1.0f - t);
    const float radius = 1.5f + m_burstImpact * kBurstSpread * ease;
    const float strength = std::clamp(m_burstImpact / 8.0f, 0.3f, 1.0f) * (1.0f - t);
    const int reach = static_cast<int>(std::ceil(radius / kGroundMistTexel)) + 1;
    const int cx = static_cast<int>(std::floor((m_burstX - m_originX) / kGroundMistTexel));
    const int cy = static_cast<int>(std::floor((m_burstY - m_originY) / kGroundMistTexel));
    Grid& grid = m_grid[m_front];
    for (int iy = cy - reach; iy <= cy + reach; ++iy)
    {
        for (int ix = cx - reach; ix <= cx + reach; ++ix)
        {
            if (ix < 0 || iy < 0 || ix >= kGrid || iy >= kGrid)
                continue;
            const float wx = m_originX + (static_cast<float>(ix) + 0.5f) * kGroundMistTexel;
            const float wy = m_originY + (static_cast<float>(iy) + 0.5f) * kGroundMistTexel;
            const float dx = wx - m_burstX;
            const float dy = wy - m_burstY;
            const float dist = std::sqrt(dx * dx + dy * dy);
            if (!(dist < radius))
                continue;
            const size_t index = static_cast<size_t>(CellIndex(ix, iy));
            const bool core = ix == cx && iy == cy;
            const float fall = core ? 1.0f : (1.0f - dist / radius);
            float& fog = grid.fog[index];
            fog *= (1.0f - fall * strength);
            if (fog < 0.0f)
                fog = 0.0f;
            if (!(dist > 0.4f))
                continue;
            float& sheetVx = grid.sx[index];
            float& sheetVy = grid.sy[index];
            sheetVx += dx / dist * kBurstPush * strength;
            sheetVy += dy / dist * kBurstPush * strength;
            CapSpeed(sheetVx, sheetVy, kSheetSpeed);
        }
    }
}

void GroundMistField::SettleSheet(float dt)
{
    if (!(dt > 0.0f))
        return;
    const Grid& src = m_grid[m_front];
    Grid& dst = m_grid[m_front ^ 1];
    const float drag = std::exp(-kSheetDrag * dt);
    const float refill = std::exp(-kSheetRefill * dt);
    const float wave = kWave * kWave * dt;
    const float span = 2.0f * kGroundMistTexel;
    auto fogAt = [&](int ix, int iy) {
        if (ix < 0 || iy < 0 || ix >= kGrid || iy >= kGrid)
        {
            const float wx = m_originX + (static_cast<float>(ix) + 0.5f) * kGroundMistTexel;
            const float wy = m_originY + (static_cast<float>(iy) + 0.5f) * kGroundMistTexel;
            return GroundMistPatch(wx, wy);
        }
        return src.fog[static_cast<size_t>(CellIndex(ix, iy))];
    };
    auto flowAt = [&](int ix, int iy, bool horizontal) {
        if (ix < 0 || iy < 0 || ix >= kGrid || iy >= kGrid)
            return 0.0f;
        const size_t index = static_cast<size_t>(CellIndex(ix, iy));
        return horizontal ? src.sx[index] : src.sy[index];
    };
    for (int y = 0; y < kGrid; ++y)
    {
        for (int x = 0; x < kGrid; ++x)
        {
            const size_t index = static_cast<size_t>(CellIndex(x, y));
            dst.floorZ[index] = src.floorZ[index];
            dst.wake[index] = src.wake[index];
            dst.vx[index] = src.vx[index];
            dst.vy[index] = src.vy[index];
            dst.known[index] = src.known[index];
            dst.filled[index] = src.filled[index];
            const float left = fogAt(x - 1, y);
            const float right = fogAt(x + 1, y);
            const float down = fogAt(x, y - 1);
            const float up = fogAt(x, y + 1);
            const float div = (flowAt(x + 1, y, true) - flowAt(x - 1, y, true)) / span +
                              (flowAt(x, y + 1, false) - flowAt(x, y - 1, false)) / span;
            const float gradX = (right - left) / span;
            const float gradY = (up - down) / span;
            float vx = src.sx[index] - gradX * wave;
            float vy = src.sy[index] - gradY * wave;
            vx *= drag;
            vy *= drag;
            CapSpeed(vx, vy, kSheetSpeed);
            float fog = src.fog[index];
            fog -= fog * div * dt;
            const float wx = m_originX + (static_cast<float>(x) + 0.5f) * kGroundMistTexel;
            const float wy = m_originY + (static_cast<float>(y) + 0.5f) * kGroundMistTexel;
            const float rest = GroundMistPatch(wx, wy);
            fog = rest + (fog - rest) * refill;
            dst.fog[index] = std::clamp(fog, 0.0f, kSheetCap);
            dst.sx[index] = vx;
            dst.sy[index] = vy;
        }
    }
    m_front ^= 1;
}

bool GroundMistField::KnownAt(float x, float y) const
{
    int ix = 0;
    int iy = 0;
    if (!CellOf(x, y, ix, iy))
        return false;
    return m_grid[m_front].known[static_cast<size_t>(CellIndex(ix, iy))] != 0;
}

bool GroundMistField::FilledAt(float x, float y) const
{
    int ix = 0;
    int iy = 0;
    if (!CellOf(x, y, ix, iy))
        return false;
    const Grid& grid = m_grid[m_front];
    const size_t index = static_cast<size_t>(CellIndex(ix, iy));
    return grid.filled[index] != 0 && grid.known[index] == 0;
}

float GroundMistField::FloorAt(float x, float y) const
{
    int ix = 0;
    int iy = 0;
    if (!CellOf(x, y, ix, iy))
        return 0.0f;
    const Grid& grid = m_grid[m_front];
    const size_t index = static_cast<size_t>(CellIndex(ix, iy));
    return grid.known[index] ? grid.floorZ[index] : 0.0f;
}

float GroundMistField::FilledFloorAt(float x, float y) const
{
    int ix = 0;
    int iy = 0;
    if (!CellOf(x, y, ix, iy))
        return 0.0f;
    const Grid& grid = m_grid[m_front];
    const size_t index = static_cast<size_t>(CellIndex(ix, iy));
    if (grid.known[index] || !grid.filled[index])
        return 0.0f;
    return grid.floorZ[index];
}

float GroundMistField::WakeAt(float x, float y) const
{
    int ix = 0;
    int iy = 0;
    if (!CellOf(x, y, ix, iy))
        return 0.0f;
    return m_grid[m_front].wake[static_cast<size_t>(CellIndex(ix, iy))];
}

float GroundMistField::SheetAt(float x, float y) const
{
    int ix = 0;
    int iy = 0;
    if (!CellOf(x, y, ix, iy))
        return 0.0f;
    return m_grid[m_front].fog[static_cast<size_t>(CellIndex(ix, iy))];
}

void GroundMistField::StampAccepted(const GroundMistFloorHit* hits, int count, const std::vector<int>& cells,
                                    const std::vector<float>& floors)
{
    if (!hits || count <= 0 || cells.empty() || cells.size() != floors.size())
        return;
    std::vector<unsigned char> accept(static_cast<size_t>(kCells), 0);
    std::vector<float> acceptZ(static_cast<size_t>(kCells), 0.0f);
    for (size_t i = 0; i < cells.size(); ++i)
    {
        const int cell = cells[i];
        if (cell < 0 || cell >= kCells)
            continue;
        accept[static_cast<size_t>(cell)] = 1;
        acceptZ[static_cast<size_t>(cell)] = floors[i];
    }
    std::vector<unsigned char> touch(static_cast<size_t>(kCells), 0);
    std::vector<float> stampZ(static_cast<size_t>(kCells), 0.0f);
    for (int i = 0; i < count; ++i)
    {
        const GroundMistFloorHit& hit = hits[i];
        int ix = 0;
        int iy = 0;
        if (!std::isfinite(hit.x) || !std::isfinite(hit.y) || !CellOf(hit.x, hit.y, ix, iy))
            continue;
        const int cell = CellIndex(ix, iy);
        if (!accept[static_cast<size_t>(cell)])
            continue;
        const float floorZ = acceptZ[static_cast<size_t>(cell)];
        const int qx = static_cast<int>(std::floor(hit.x / kGroundMistQuad));
        const int qy = static_cast<int>(std::floor(hit.y / kGroundMistQuad));
        const float x0 = static_cast<float>(qx) * kGroundMistQuad;
        const float y0 = static_cast<float>(qy) * kGroundMistQuad;
        const float x1 = x0 + kGroundMistQuad;
        const float y1 = y0 + kGroundMistQuad;
        int xLo = static_cast<int>(std::floor((x0 - m_originX) / kGroundMistTexel)) - 1;
        int yLo = static_cast<int>(std::floor((y0 - m_originY) / kGroundMistTexel)) - 1;
        int xHi = static_cast<int>(std::floor((x1 - m_originX) / kGroundMistTexel)) + 1;
        int yHi = static_cast<int>(std::floor((y1 - m_originY) / kGroundMistTexel)) + 1;
        if (xLo < 0)
            xLo = 0;
        if (yLo < 0)
            yLo = 0;
        if (xHi >= kGrid)
            xHi = kGrid - 1;
        if (yHi >= kGrid)
            yHi = kGrid - 1;
        for (int y = yLo; y <= yHi; ++y)
        {
            for (int x = xLo; x <= xHi; ++x)
            {
                const float cx0 = m_originX + static_cast<float>(x) * kGroundMistTexel;
                const float cy0 = m_originY + static_cast<float>(y) * kGroundMistTexel;
                const float cx1 = cx0 + kGroundMistTexel;
                const float cy1 = cy0 + kGroundMistTexel;
                if (!(cx0 < x1 && cx1 > x0 && cy0 < y1 && cy1 > y0))
                    continue;
                const size_t index = static_cast<size_t>(CellIndex(x, y));
                if (m_grid[m_front].known[index])
                    continue;
                if (!touch[index] || floorZ < stampZ[index])
                {
                    touch[index] = 1;
                    stampZ[index] = floorZ;
                }
            }
        }
    }
    Grid& grid = m_grid[m_front];
    for (int i = 0; i < kCells; ++i)
    {
        const size_t index = static_cast<size_t>(i);
        if (!touch[index] || grid.known[index])
            continue;
        grid.floorZ[index] = stampZ[index];
        grid.filled[index] = 1;
    }
}

bool GroundMistField::SeaAt(int ix, int iy, float& sea) const
{
    const Grid& grid = m_grid[m_front];
    static_assert(kGroundMistSeaRadius == 2, "the sea sample list holds a 5 by 5");
    float zs[25];
    int count = 0;
    for (int oy = -kGroundMistSeaRadius; oy <= kGroundMistSeaRadius; ++oy)
    {
        for (int ox = -kGroundMistSeaRadius; ox <= kGroundMistSeaRadius; ++ox)
        {
            const int x = ix + ox;
            const int y = iy + oy;
            if (x < 0 || y < 0 || x >= kGrid || y >= kGrid)
                continue;
            const size_t index = static_cast<size_t>(CellIndex(x, y));
            if (!grid.known[index])
                continue;
            zs[count++] = grid.floorZ[index];
        }
    }
    if (count == 0)
        return false;
    float minZ = zs[0];
    for (int i = 1; i < count; ++i)
        if (zs[i] < minZ)
            minZ = zs[i];
    double sum = 0.0;
    const double tau = static_cast<double>(kGroundMistSeaTau);
    for (int i = 0; i < count; ++i)
        sum += std::exp(-(static_cast<double>(zs[i]) - static_cast<double>(minZ)) / tau);
    const double mean = sum / static_cast<double>(count);
    sea = static_cast<float>(static_cast<double>(minZ) - tau * std::log(mean));
    return true;
}

float GroundMistField::DensityAt(float x, float y, float height) const
{
    int ix = 0;
    int iy = 0;
    if (!CellOf(x, y, ix, iy))
        return 0.0f;
    const Grid& grid = m_grid[m_front];
    const size_t index = static_cast<size_t>(CellIndex(ix, iy));
    const bool known = grid.known[index] != 0;
    const bool filled = grid.filled[index] != 0 && !known;
    if (!known && !filled)
        return 0.0f;
    float sea = grid.floorZ[index];
    if (!SeaAt(ix, iy, sea))
        sea = grid.floorZ[index];
    return GroundMistDensity(sea, grid.floorZ[index], height);
}

void GroundMistField::Observe(const GroundMistFloorHit* hits, int count, float dt)
{
    if (!m_placed || !hits || count <= 0)
        return;
    dt = ClampedStep(dt);
    struct Vote
    {
        int cell;
        float z;
    };
    std::vector<Vote> votes;
    votes.reserve(static_cast<size_t>(count));
    for (int i = 0; i < count; ++i)
    {
        const GroundMistFloorHit& hit = hits[i];
        int ix = 0;
        int iy = 0;
        if (!std::isfinite(hit.z) || !CellOf(hit.x, hit.y, ix, iy))
            continue;
        votes.push_back({CellIndex(ix, iy), hit.z});
    }
    if (votes.empty())
        return;
    std::stable_sort(votes.begin(), votes.end(), [](const Vote& a, const Vote& b) { return a.cell < b.cell; });

    struct Edit
    {
        int cell;
        float z;
    };
    std::vector<Edit> edits;
    const Grid& grid = m_grid[m_front];
    for (size_t i = 0; i < votes.size();)
    {
        const int cell = votes[i].cell;
        size_t run = 1;
        while (i + run < votes.size() && votes[i + run].cell == cell)
            ++run;
        const int used = std::min(static_cast<int>(run), kMaxVotes);
        float heights[kMaxVotes];
        for (int n = 0; n < used; ++n)
            heights[n] = votes[i + static_cast<size_t>(n)].z;
        std::sort(heights, heights + used);
        const float median = (used % 2) != 0 ? heights[used / 2]
                                              : 0.5f * (heights[used / 2 - 1] + heights[used / 2]);
        const int ix = cell % kGrid;
        const int iy = cell / kGrid;
        float neighborSum = 0.0f;
        float neighborMin = 0.0f;
        int neighbors = 0;
        for (int oy = -1; oy <= 1; ++oy)
        {
            for (int ox = -1; ox <= 1; ++ox)
            {
                if (ox == 0 && oy == 0)
                    continue;
                const int nx = ix + ox;
                const int ny = iy + oy;
                if (nx < 0 || ny < 0 || nx >= kGrid || ny >= kGrid)
                    continue;
                const size_t neighbor = static_cast<size_t>(CellIndex(nx, ny));
                if (!grid.known[neighbor])
                    continue;
                const float height = grid.floorZ[neighbor];
                if (neighbors == 0 || height < neighborMin)
                    neighborMin = height;
                neighborSum += height;
                ++neighbors;
            }
        }
        const float average = neighbors > 0 ? neighborSum / static_cast<float>(neighbors) : 0.0f;
        const bool tooLow = neighbors >= 2 && median < average - kGroundMistFloorGap;
        const bool tooHigh = neighbors >= 1 && median > average + kGroundMistRoofGap;
        if (tooHigh)
        {
            if (!grid.known[static_cast<size_t>(cell)])
                edits.push_back({cell, neighborMin});
        }
        else if (!tooLow)
            edits.push_back({cell, median});
        i += run;
    }

    const float drop = Ease(kDropTau, dt);
    const float climb = Ease(kClimbTau, dt);
    Grid& dst = m_grid[m_front];
    for (const Edit& edit : edits)
    {
        const size_t index = static_cast<size_t>(edit.cell);
        if (!dst.known[index])
        {
            dst.floorZ[index] = edit.z;
            dst.known[index] = 1;
            dst.filled[index] = 0;
            continue;
        }
        const float alpha = edit.z < dst.floorZ[index] ? drop : climb;
        dst.floorZ[index] += (edit.z - dst.floorZ[index]) * alpha;
        dst.filled[index] = 0;
    }
    if (!edits.empty())
    {
        std::vector<int> cells;
        std::vector<float> floors;
        cells.reserve(edits.size());
        floors.reserve(edits.size());
        for (const Edit& edit : edits)
        {
            cells.push_back(edit.cell);
            floors.push_back(edit.z);
        }
        StampAccepted(hits, count, cells, floors);
    }
}

void GroundMistField::Pack(void* dst, int pitch, float height) const
{
    const int rowBytes = kGrid * static_cast<int>(sizeof(float) * 4);
    if (!dst || pitch < rowBytes)
        return;
    const Grid& grid = m_grid[m_front];
    auto* bytes = static_cast<unsigned char*>(dst);
    for (int y = 0; y < kGrid; ++y)
    {
        auto* row = reinterpret_cast<float*>(bytes + static_cast<size_t>(y) * static_cast<size_t>(pitch));
        for (int x = 0; x < kGrid; ++x)
        {
            const size_t index = static_cast<size_t>(CellIndex(x, y));
            const bool known = grid.known[index] != 0;
            const bool filled = grid.filled[index] != 0 && !known;
            const float wx = m_originX + (static_cast<float>(x) + 0.5f) * kGroundMistTexel;
            const float wy = m_originY + (static_cast<float>(y) + 0.5f) * kGroundMistTexel;
            row[x * 4 + 0] = (known || filled) ? grid.floorZ[index] : 0.0f;
            row[x * 4 + 1] = grid.wake[index];
            row[x * 4 + 2] = known ? 1.0f : 0.0f;
            row[x * 4 + 3] = (known || filled) ? DensityAt(wx, wy, height) : 0.0f;
        }
    }
}

void GroundMistField::PackSheet(void* dst, int pitch) const
{
    const int rowBytes = kGrid * static_cast<int>(sizeof(float) * 4);
    if (!dst || pitch < rowBytes)
        return;
    const Grid& grid = m_grid[m_front];
    auto* bytes = static_cast<unsigned char*>(dst);
    for (int y = 0; y < kGrid; ++y)
    {
        auto* row = reinterpret_cast<float*>(bytes + static_cast<size_t>(y) * static_cast<size_t>(pitch));
        for (int x = 0; x < kGrid; ++x)
        {
            const size_t index = static_cast<size_t>(CellIndex(x, y));
            const float wx = m_originX + (static_cast<float>(x) + 0.5f) * kGroundMistTexel;
            const float wy = m_originY + (static_cast<float>(y) + 0.5f) * kGroundMistTexel;
            row[x * 4 + 0] = grid.fog[index];
            row[x * 4 + 1] = grid.sx[index];
            row[x * 4 + 2] = grid.sy[index];
            row[x * 4 + 3] = GroundMistPatch(wx, wy);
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

float GroundMistHitWeight(float hitZ, float floorZ, float crown)
{
    if (!std::isfinite(hitZ) || !std::isfinite(floorZ) || !std::isfinite(crown) || !(crown > 0.0f))
        return 0.0f;
    if (hitZ > floorZ + crown)
        return 0.0f;
    return std::clamp((floorZ + crown - hitZ) / crown, 0.0f, 1.0f);
}

float GroundMistClear(float wake)
{
    if (!std::isfinite(wake))
        return 0.0f;
    return std::clamp(-wake / kGroundMistWake, 0.0f, 1.0f);
}

float GroundMistDensity(float sea, float floorZ, float height)
{
    if (!std::isfinite(sea) || !std::isfinite(floorZ) || !std::isfinite(height) || !(height > 0.0f))
        return 0.0f;
    return std::clamp((sea + height - floorZ) / height, 0.0f, 1.0f);
}

float GroundMistVeil(float strength, float coverage)
{
    if (!std::isfinite(strength) || !std::isfinite(coverage) || !(strength > 0.0f) || !(coverage > 0.0f))
        return 0.0f;
    const float product = strength * coverage;
    return product / (1.0f + product);
}

bool GroundMistTapDraws(float known, float density, bool filter)
{
    if (known >= 0.5f)
        return true;
    return filter && density > 0.0f;
}

GroundMistGathered GroundMistGather(const GroundMistTap taps[4], const float weights[4], bool filter)
{
    GroundMistGathered out;
    if (!taps || !weights)
        return out;
    float floorSum = 0.0f;
    float wakeSum = 0.0f;
    float densitySum = 0.0f;
    float weightSum = 0.0f;
    for (int i = 0; i < 4; ++i)
    {
        const float weight = weights[i];
        if (!(weight > 0.0f) || !GroundMistTapDraws(taps[i].known, taps[i].density, filter))
            continue;
        floorSum += taps[i].floorZ * weight;
        wakeSum += taps[i].wake * weight;
        densitySum += taps[i].density * weight;
        weightSum += weight;
    }
    out.weight = weightSum;
    if (!(weightSum > 0.0f))
        return out;
    out.floorZ = floorSum / weightSum;
    out.wake = wakeSum / weightSum;
    out.density = densitySum / weightSum;
    return out;
}

float GroundMistPatch(float x, float y)
{
    if (!std::isfinite(x) || !std::isfinite(y))
        return 0.0f;
    const float broad = std::sin(x * 0.031f) * std::sin(y * 0.027f);
    const float grain = std::sin(x * 0.013f + 1.7f) * std::sin(y * 0.017f + 0.9f);
    const float noise = broad * 0.65f + grain * 0.35f;
    const float span = (noise - 0.05f) / 0.30f;
    return std::clamp(span, 0.0f, 1.0f);
}

float GroundMistOnFloor(float hitZ, float floorZ)
{
    if (!std::isfinite(hitZ) || !std::isfinite(floorZ))
        return 0.0f;
    const float above = hitZ - floorZ;
    if (above > kGroundMistFloorMatch || above < -kGroundMistFloorSlack)
        return 0.0f;
    return 1.0f;
}

float GroundMistSheetCover(float onFloor, float sheet, float density, float edge)
{
    if (!(onFloor > 0.0f) || !(sheet > 0.0f) || !(density > 0.0f) || !(edge > 0.0f))
        return 0.0f;
    const float amount = sheet > 1.0f ? 1.0f : sheet;
    return onFloor * amount * density * edge;
}
