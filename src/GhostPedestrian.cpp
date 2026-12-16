#include "../include/GhostPedestrian.h"
#include <algorithm>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <cmath>

uint16_t GhostPedestrianPool::CalculateStretchTimeoutSeconds(float stretchLengthMeters) {
    // Predetermined per-stretch timeout z = (distance / walkSpeed) + 10s buffer
    float raw = (stretchLengthMeters / 1.4f) + 10.0f;
    if (raw < 15.0f) raw = 15.0f;
    if (raw > 65000.0f) raw = 65000.0f;
    return static_cast<uint16_t>(raw + 0.5f);
}

GhostPedestrianPool::GhostPedestrianPool() {
    m_pool.reserve(MAX_GHOST_PEDS);
}

void GhostPedestrianPool::InitializeDefaultCitizens(const std::vector<TransitNode>& nodes, size_t totalCitizens) {
    m_pool.clear();
    m_simClockSeconds = 0.0f;
    m_recycledTimeoutCount = 0;
    m_hubDespawnCount = 0;
    m_rayStats = {};
    m_debugEvents.clear();
    if (nodes.empty()) return;

    if (totalCitizens > MAX_GHOST_PEDS) {
        totalCitizens = MAX_GHOST_PEDS;
    }

    for (size_t i = 0; i < totalCitizens; ++i) {
        GhostPedestrian16 ped{};
        size_t originNodeIdx = i % nodes.size();
        size_t targetNodeIdx = (i + 1 + (i / 3)) % nodes.size();

        const auto& origin = nodes[originNodeIdx];
        const auto& target = nodes[targetNodeIdx];

        ped.currentX = CompressCoord(origin.x);
        ped.currentY = CompressCoord(origin.y);
        ped.targetNodeID = target.id;

        if (origin.districtId == 0) {
            ped.archetypeID = (i % 3 == 0) ? ARCHETYPE_DOCKWORKER : ARCHETYPE_CIVILIAN_MALE;
        } else if (origin.districtId == 1) {
            ped.archetypeID = (i % 2 == 0) ? ARCHETYPE_MAFIA_MOB : ARCHETYPE_CIVILIAN_MALE;
        } else if (origin.districtId == 2) {
            ped.archetypeID = (i % 2 == 0) ? ARCHETYPE_DIABLO_GANG : ARCHETYPE_CIVILIAN_FEMALE;
        } else if (origin.districtId == 3) {
            ped.archetypeID = (i % 2 == 0) ? ARCHETYPE_TRIAD_GANG : ARCHETYPE_DINER_VENDOR;
        } else if (origin.districtId == 4) {
            ped.archetypeID = (i % 2 == 0) ? ARCHETYPE_NIGHTCLUBBER : ARCHETYPE_CIVILIAN_FEMALE;
        } else if (origin.districtId == 5 || origin.districtId == 6) {
            ped.archetypeID = (i % 3 == 0) ? ARCHETYPE_CORPORATE_SUIT : ARCHETYPE_CIVILIAN_MALE;
        } else {
            ped.archetypeID = static_cast<uint8_t>(i % ARCHETYPE_COUNT);
        }

        ped.schedulePhase = 0;
        ped.departureTime = 0;

        float dx = target.x - origin.x;
        float dy = target.y - origin.y;
        float dist = std::sqrt(dx * dx + dy * dy);
        ped.stretchTimeoutSec = CalculateStretchTimeoutSeconds(dist);

        // 65% Working Class, 35% Standby Class
        uint16_t classFlag = ((i % 100) < 65) ? TRANSIT_WORKING_CLASS : TRANSIT_NONE;
        ped.transitFlags = TRANSIT_ACTIVE | TRANSIT_WALKING | classFlag;

        m_pool.push_back(ped);
    }
}

size_t GhostPedestrianPool::GetActiveCount() const {
    size_t active = 0;
    for (const auto& ped : m_pool) {
        if (ped.transitFlags & TRANSIT_ACTIVE) active++;
    }
    return active;
}

size_t GhostPedestrianPool::GetReconstitutedCount() const {
    size_t count = 0;
    for (const auto& ped : m_pool) {
        if ((ped.transitFlags & TRANSIT_ACTIVE) && (ped.transitFlags & TRANSIT_RECONSTITUTED)) count++;
    }
    return count;
}

size_t GhostPedestrianPool::GetTracked2DCount() const {
    size_t count = 0;
    for (const auto& ped : m_pool) {
        if ((ped.transitFlags & TRANSIT_ACTIVE) && !(ped.transitFlags & TRANSIT_RECONSTITUTED)) count++;
    }
    return count;
}

size_t GhostPedestrianPool::GetWorkingClassCount() const {
    size_t count = 0;
    for (const auto& ped : m_pool) {
        if ((ped.transitFlags & TRANSIT_ACTIVE) && (ped.transitFlags & TRANSIT_WORKING_CLASS)) count++;
    }
    return count;
}

size_t GhostPedestrianPool::GetStandbyClassCount() const {
    size_t count = 0;
    for (const auto& ped : m_pool) {
        if ((ped.transitFlags & TRANSIT_ACTIVE) && !(ped.transitFlags & TRANSIT_WORKING_CLASS)) count++;
    }
    return count;
}

GhostPedestrian16* GhostPedestrianPool::GetPed(size_t index) {
    return (index < m_pool.size()) ? &m_pool[index] : nullptr;
}

const GhostPedestrian16* GhostPedestrianPool::GetPed(size_t index) const {
    return (index < m_pool.size()) ? &m_pool[index] : nullptr;
}

void GhostPedestrianPool::UpdateVirtualTransit(float deltaRealSeconds, uint32_t /*currentInGameMinutes*/, const std::vector<TransitNode>& nodes) {
    if (nodes.empty()) return;

    m_simClockSeconds += deltaRealSeconds;
    uint32_t nowSec = static_cast<uint32_t>(m_simClockSeconds);
    const float walkSpeed = 1.4f * deltaRealSeconds;
    const float hubRadiusSq = HUB_ENTRY_RADIUS * HUB_ENTRY_RADIUS;

    for (size_t idx = 0; idx < m_pool.size(); ++idx) {
        auto& ped = m_pool[idx];
        if (!(ped.transitFlags & TRANSIT_ACTIVE)) continue;
        if (ped.transitFlags & TRANSIT_RECONSTITUTED) continue;

        float curX = DecompressCoord(ped.currentX);
        float curY = DecompressCoord(ped.currentY);

        const TransitNode* pTarget = nullptr;
        size_t targetIdx = 0;
        for (size_t n = 0; n < nodes.size(); ++n) {
            if (nodes[n].id == ped.targetNodeID) {
                pTarget = &nodes[n];
                targetIdx = n;
                break;
            }
        }

        if (!pTarget) {
            pTarget = &nodes[0];
            targetIdx = 0;
            ped.targetNodeID = pTarget->id;
        }

        // Per-stretch timeout z watchdog: recycle stuck NPC slot to a fresh candidate
        if (ped.stretchTimeoutSec > 0 && nowSec > ped.departureTime &&
            (nowSec - ped.departureTime) > ped.stretchTimeoutSec) {
            size_t freshOriginIdx = (idx + nowSec) % nodes.size();
            size_t freshTargetIdx = (freshOriginIdx + 1) % nodes.size();
            const auto& freshOrigin = nodes[freshOriginIdx];
            const auto& freshTarget = nodes[freshTargetIdx];

            ped.currentX = CompressCoord(freshOrigin.x);
            ped.currentY = CompressCoord(freshOrigin.y);
            ped.targetNodeID = freshTarget.id;
            ped.departureTime = nowSec;

            float fdx = freshTarget.x - freshOrigin.x;
            float fdy = freshTarget.y - freshOrigin.y;
            uint16_t expiredTimeout = ped.stretchTimeoutSec;
            ped.stretchTimeoutSec = CalculateStretchTimeoutSeconds(std::sqrt(fdx * fdx + fdy * fdy));
            ped.transitFlags &= ~TRANSIT_SHIFT_COMPLETE;
            m_recycledTimeoutCount++;

            std::ostringstream ev;
            ev << "[WATCHDOG_RECYCLE] Ped#" << idx << " timed out (> " << expiredTimeout
               << "s) -> reassigned to stretch Node " << freshOrigin.id << "->" << freshTarget.id;
            PushDebugEvent(ev.str());
            continue;
        }

        float dx = pTarget->x - curX;
        float dy = pTarget->y - curY;
        float distSq = dx * dx + dy * dy;

        // Arrived within HUB_ENTRY_RADIUS (3.5m): simulate building entry & advance to next stretch
        if (distSq <= hubRadiusSq) {
            size_t nextIdx = (targetIdx + 1) % nodes.size();
            const auto& nextNode = nodes[nextIdx];
            uint16_t arrivedNode = ped.targetNodeID;
            ped.targetNodeID = nextNode.id;
            ped.departureTime = nowSec;

            float ndx = nextNode.x - curX;
            float ndy = nextNode.y - curY;
            ped.stretchTimeoutSec = CalculateStretchTimeoutSeconds(std::sqrt(ndx * ndx + ndy * ndy));
            ped.transitFlags |= TRANSIT_SHIFT_COMPLETE;
            m_hubDespawnCount++;

            std::ostringstream ev;
            ev << "[HUB_ENTRY_3.5M] Ped#" << idx << " entered hub Node " << arrivedNode
               << " -> next stretch Node " << nextNode.id << " (z=" << ped.stretchTimeoutSec << "s)";
            PushDebugEvent(ev.str());
        } else {
            float dist = std::sqrt(distSq);
            float stepX = (dx / dist) * walkSpeed;
            float stepY = (dy / dist) * walkSpeed;

            curX += stepX;
            curY += stepY;
            ped.currentX = CompressCoord(curX);
            ped.currentY = CompressCoord(curY);
        }
    }
}

size_t GhostPedestrianPool::CheckReconstitution(float playerX, float playerY, uint32_t targetStreetLoad, std::vector<GhostPedestrian16>& outPedsToSpawn) {
    size_t currentlyRendered = GetReconstitutedCount();
    size_t budgetCap = (targetStreetLoad > 0) ? targetStreetLoad : static_cast<uint32_t>(ISLAND_3D_BUDGET);
    if (budgetCap > ISLAND_3D_BUDGET) {
        budgetCap = ISLAND_3D_BUDGET;
    }

    size_t spawnedNow = 0;
    const float rSq = RECONSTITUTION_RADIUS * RECONSTITUTION_RADIUS;

    for (auto& ped : m_pool) {
        if ((currentlyRendered + spawnedNow) >= budgetCap) {
            break;
        }

        if (!(ped.transitFlags & TRANSIT_ACTIVE)) continue;
        if (ped.transitFlags & TRANSIT_RECONSTITUTED) continue;

        float pedX = DecompressCoord(ped.currentX);
        float pedY = DecompressCoord(ped.currentY);

        float dx = pedX - playerX;
        float dy = pedY - playerY;
        float distSq = dx * dx + dy * dy;

        if (distSq <= rSq) {
            ped.transitFlags |= TRANSIT_RECONSTITUTED;
            outPedsToSpawn.push_back(ped);
            spawnedNow++;
        }
    }

    return spawnedNow;
}

size_t GhostPedestrianPool::DeallocateBeyondHysteresis(float playerX, float playerY) {
    size_t deallocated = 0;
    const float rSq = DESPAWN_RADIUS * DESPAWN_RADIUS; // 115.0m exit ring

    for (auto& ped : m_pool) {
        if (!(ped.transitFlags & TRANSIT_ACTIVE)) continue;
        if (!(ped.transitFlags & TRANSIT_RECONSTITUTED)) continue;

        float pedX = DecompressCoord(ped.currentX);
        float pedY = DecompressCoord(ped.currentY);
        float dx = pedX - playerX;
        float dy = pedY - playerY;

        if ((dx * dx + dy * dy) > rSq) {
            ped.transitFlags &= ~TRANSIT_RECONSTITUTED;
            ped.departureTime = static_cast<uint32_t>(m_simClockSeconds);
            deallocated++;
        }
    }

    return deallocated;
}

size_t GhostPedestrianPool::CountPedsInRadius(float centerX, float centerY, float radiusMeters) const {
    size_t count = 0;
    float rSq = radiusMeters * radiusMeters;
    for (const auto& ped : m_pool) {
        if (!(ped.transitFlags & TRANSIT_ACTIVE)) continue;
        float pedX = DecompressCoord(ped.currentX);
        float pedY = DecompressCoord(ped.currentY);
        float dx = pedX - centerX;
        float dy = pedY - centerY;
        if (dx * dx + dy * dy <= rSq) {
            count++;
        }
    }
    return count;
}

bool GhostPedestrianPool::DespawnAndStore(float worldX, float worldY, uint8_t archetype, uint8_t schedulePhase, uint16_t targetNode) {
    uint32_t nowSec = static_cast<uint32_t>(m_simClockSeconds);
    m_rayStats.removePedCaptured++;

    size_t bestIdx = SIZE_MAX;
    float bestDistSq = 1e18f;
    for (size_t idx = 0; idx < m_pool.size(); ++idx) {
        const auto& ped = m_pool[idx];
        if (ped.transitFlags & TRANSIT_RECONSTITUTED) {
            float dx = DecompressCoord(ped.currentX) - worldX;
            float dy = DecompressCoord(ped.currentY) - worldY;
            float dSq = dx * dx + dy * dy;
            if (dSq < bestDistSq) {
                bestDistSq = dSq;
                bestIdx = idx;
            }
        }
    }

    if (bestIdx != SIZE_MAX) {
        auto& ped = m_pool[bestIdx];
        ped.currentX = CompressCoord(worldX);
        ped.currentY = CompressCoord(worldY);
        ped.archetypeID = archetype;
        ped.schedulePhase = schedulePhase;
        ped.targetNodeID = targetNode;
        ped.departureTime = nowSec;
        ped.stretchTimeoutSec = CalculateStretchTimeoutSeconds(60.0f);
        ped.transitFlags = TRANSIT_ACTIVE | TRANSIT_WALKING | (ped.transitFlags & TRANSIT_WORKING_CLASS);

        std::ostringstream ev;
        ev << "[REMOVEPED_CAPTURE] Slot#" << bestIdx << " stored at (" << worldX << ", " << worldY
           << ") -> target Node " << targetNode;
        PushDebugEvent(ev.str());
        return true;
    }

    if (m_pool.size() < ISLAND_TOTAL_BUDGET) {
        GhostPedestrian16 ped{};
        ped.currentX = CompressCoord(worldX);
        ped.currentY = CompressCoord(worldY);
        ped.archetypeID = archetype;
        ped.schedulePhase = schedulePhase;
        ped.targetNodeID = targetNode;
        ped.departureTime = nowSec;
        ped.stretchTimeoutSec = CalculateStretchTimeoutSeconds(60.0f);
        uint16_t classFlag = ((m_pool.size() % 100) < 65) ? TRANSIT_WORKING_CLASS : TRANSIT_NONE;
        ped.transitFlags = TRANSIT_ACTIVE | TRANSIT_WALKING | classFlag;
        m_pool.push_back(ped);

        std::ostringstream ev;
        ev << "[REMOVEPED_CAPTURE] New Slot#" << (m_pool.size() - 1) << " stored at ("
           << worldX << ", " << worldY << ")";
        PushDebugEvent(ev.str());
        return true;
    }

    // Strict 800-slot cap: recycle an existing 2D slot instead of growing the pool
    if (!m_pool.empty()) {
        size_t idx = m_nextRecycleSlot % m_pool.size();
        m_nextRecycleSlot = (idx + 1) % m_pool.size();
        auto& ped = m_pool[idx];
        ped.currentX = CompressCoord(worldX);
        ped.currentY = CompressCoord(worldY);
        ped.archetypeID = archetype;
        ped.schedulePhase = schedulePhase;
        ped.targetNodeID = targetNode;
        ped.departureTime = nowSec;
        ped.stretchTimeoutSec = CalculateStretchTimeoutSeconds(60.0f);
        ped.transitFlags = TRANSIT_ACTIVE | TRANSIT_WALKING | (ped.transitFlags & TRANSIT_WORKING_CLASS);
        return true;
    }

    return false;
}

#pragma pack(push, 1)
struct PedDBHeader {
    uint32_t magic;       // 'LL2D' (0x44324C4C)
    uint16_t version;     // 2 (includes simClockSeconds)
    uint8_t  islandId;    // Active IslandID
    uint8_t  reserved;
    uint32_t count;       // Number of GhostPedestrian16 records
    uint32_t recycled;    // WatchdogRecycled counter
    uint32_t hubEntries;  // HubEntries counter
    float    simClockSec; // Restored m_simClockSeconds (v2+)
};
#pragma pack(pop)

bool GhostPedestrianPool::SaveToDB(const std::string& dbPath, IslandID island) const {
    if (m_pool.empty()) return false;
    std::ofstream out(dbPath, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) return false;

    PedDBHeader hdr{};
    hdr.magic       = 0x44324C4Cu;
    hdr.version     = 2;
    hdr.islandId    = static_cast<uint8_t>(island);
    hdr.count       = static_cast<uint32_t>(m_pool.size());
    hdr.recycled    = m_recycledTimeoutCount;
    hdr.hubEntries  = m_hubDespawnCount;
    hdr.simClockSec = m_simClockSeconds;

    out.write(reinterpret_cast<const char*>(&hdr), sizeof(hdr));
    out.write(reinterpret_cast<const char*>(m_pool.data()),
              static_cast<std::streamsize>(m_pool.size() * sizeof(GhostPedestrian16)));
    return out.good();
}

bool GhostPedestrianPool::LoadFromDB(const std::string& dbPath, IslandID expectedIsland) {
    std::ifstream in(dbPath, std::ios::binary);
    if (!in.is_open()) return false;

    PedDBHeader hdr{};
    // Read v1 prefix first (20 bytes) so v1 DBs still load cleanly
    constexpr std::streamsize V1_HEADER_SIZE = 20;
    in.read(reinterpret_cast<char*>(&hdr), V1_HEADER_SIZE);
    if (!in.good() || hdr.magic != 0x44324C4Cu || (hdr.version != 1 && hdr.version != 2)) return false;
    if (hdr.islandId != static_cast<uint8_t>(expectedIsland)) return false;
    if (hdr.count == 0 || hdr.count > MAX_GHOST_PEDS) return false;

    float loadedClock = 0.0f;
    if (hdr.version >= 2) {
        in.read(reinterpret_cast<char*>(&loadedClock), sizeof(loadedClock));
        if (!in.good()) return false;
    }

    std::vector<GhostPedestrian16> loaded(hdr.count);
    in.read(reinterpret_cast<char*>(loaded.data()),
            static_cast<std::streamsize>(hdr.count * sizeof(GhostPedestrian16)));
    if (!in.good()) return false;

    m_pool = std::move(loaded);
    m_recycledTimeoutCount = hdr.recycled;
    m_hubDespawnCount = hdr.hubEntries;
    m_simClockSeconds = (hdr.version >= 2) ? loadedClock : 0.0f;
    return true;
}

bool GhostPedestrianPool::SaveToCSV(const std::string& csvPath, IslandID island, AreaLookupFn areaFn, void* userCtx) const {
    if (m_pool.empty()) return false;
    std::ofstream csv(csvPath, std::ios::trunc);
    if (!csv.is_open()) return false;

    csv << "PedID,T_start,T_TimeOut,PedLocation,PedGnrlArea,ConsumedMem,Class,Mode,TargetNode\n";
    const char* islandName = GetIslandName(island);

    for (size_t i = 0; i < m_pool.size(); ++i) {
        const auto& p = m_pool[i];
        float x = DecompressCoord(p.currentX);
        float y = DecompressCoord(p.currentY);
        const char* district = (areaFn != nullptr) ? areaFn(x, y, userCtx) : nullptr;
        const char* citizenClass = (p.transitFlags & TRANSIT_WORKING_CLASS) ? "Working" : "Standby";
        const char* mode = (p.transitFlags & TRANSIT_RECONSTITUTED) ? "3D" : "2D";

        csv << "Ped#" << i << ","
            << p.departureTime << "s,"
            << p.stretchTimeoutSec << "s,"
            << "\"(" << std::fixed << std::setprecision(1) << x << ", " << y << ")\",";
        if (district && district[0] != '\0') {
            csv << "\"" << district << ", " << islandName << "\",";
        } else {
            csv << "\"" << islandName << "\",";
        }
        csv << sizeof(GhostPedestrian16) << " B,"
            << citizenClass << ","
            << mode << ","
            << p.targetNodeID << "\n";
    }
    return csv.good();
}

void GhostPedestrianPool::PushDebugEvent(const std::string& evt) {
    if (m_debugEvents.size() >= 64) {
        m_debugEvents.erase(m_debugEvents.begin());
    }
    m_debugEvents.push_back(evt);
}

std::vector<std::string> GhostPedestrianPool::DrainDebugEvents() {
    std::vector<std::string> out;
    out.swap(m_debugEvents);
    return out;
}

void GhostPedestrianPool::EvaluateWhiskerRaycasts(const std::vector<TransitNode>& nodes) {
    // Evaluates heading-relative +-30 deg whisker probes for active 3D-bubble peds within 1.8m
    m_rayStats.firedLastTick = 0;
    const float proxSq = 1.8f * 1.8f;

    std::vector<size_t> active3D;
    for (size_t i = 0; i < m_pool.size(); ++i) {
        if ((m_pool[i].transitFlags & TRANSIT_ACTIVE) && (m_pool[i].transitFlags & TRANSIT_RECONSTITUTED)) {
            active3D.push_back(i);
        }
    }

    for (size_t a = 0; a < active3D.size(); ++a) {
        const auto& pA = m_pool[active3D[a]];
        float ax = DecompressCoord(pA.currentX);
        float ay = DecompressCoord(pA.currentY);

        // Compute ped's forward heading vector toward its target node
        float fx = 0.0f, fy = 1.0f;
        for (const auto& n : nodes) {
            if (n.id == pA.targetNodeID) {
                float tx = n.x - ax;
                float ty = n.y - ay;
                float len = std::sqrt(tx * tx + ty * ty);
                if (len > 0.01f) {
                    fx = tx / len;
                    fy = ty / len;
                }
                break;
            }
        }

        bool leftBlocked = false;
        bool rightBlocked = false;

        for (size_t b = 0; b < active3D.size(); ++b) {
            if (a == b) continue;
            const auto& pB = m_pool[active3D[b]];
            float dx = DecompressCoord(pB.currentX) - ax;
            float dy = DecompressCoord(pB.currentY) - ay;
            if ((dx * dx + dy * dy) <= proxSq) {
                // 2D cross product (forward x delta): > 0 is Left, < 0 is Right relative to heading
                float cross = (fx * dy) - (fy * dx);
                if (cross >= 0.0f) leftBlocked = true;
                else rightBlocked = true;
            }
        }

        if (leftBlocked || rightBlocked) {
            // Fire dual +-30 degree whiskers (2 probes per stalled ped)
            m_rayStats.totalFired += 2;
            m_rayStats.firedLastTick += 2;
            if (!leftBlocked) {
                m_rayStats.leftWhiskerClear++;
            } else if (!rightBlocked) {
                m_rayStats.rightWhiskerClear++;
            } else {
                m_rayStats.bothBlockedYield++;
            }
        }
    }
}

std::vector<StretchOccupancyStats> GhostPedestrianPool::GetStretchBreakdown(const std::vector<TransitNode>& nodes) const {
    std::vector<StretchOccupancyStats> result;
    result.reserve(nodes.size());

    for (const auto& node : nodes) {
        StretchOccupancyStats st{};
        st.targetNodeID = node.id;
        st.districtId = node.districtId;
        st.nodeX = node.x;
        st.nodeY = node.y;

        uint32_t timeoutSum = 0;
        for (const auto& ped : m_pool) {
            if (!(ped.transitFlags & TRANSIT_ACTIVE)) continue;
            if (ped.targetNodeID != node.id) continue;

            st.totalPeds++;
            if (ped.transitFlags & TRANSIT_RECONSTITUTED) st.count3D++;
            else st.count2D++;

            if (ped.transitFlags & TRANSIT_WORKING_CLASS) st.workingCount++;
            else st.standbyCount++;

            timeoutSum += ped.stretchTimeoutSec;
        }

        if (st.totalPeds > 0) {
            st.avgTimeoutSec = static_cast<uint16_t>(timeoutSum / st.totalPeds);
        }
        result.push_back(st);
    }

    return result;
}
