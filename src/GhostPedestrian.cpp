#include "../include/GhostPedestrian.h"
#include <algorithm>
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
            ped.stretchTimeoutSec = CalculateStretchTimeoutSeconds(std::sqrt(fdx * fdx + fdy * fdy));
            ped.transitFlags &= ~TRANSIT_SHIFT_COMPLETE;
            m_recycledTimeoutCount++;
            continue;
        }

        float dx = pTarget->x - curX;
        float dy = pTarget->y - curY;
        float distSq = dx * dx + dy * dy;

        // Arrived within HUB_ENTRY_RADIUS (3.5m): simulate building entry & advance to next stretch
        if (distSq <= hubRadiusSq) {
            size_t nextIdx = (targetIdx + 1) % nodes.size();
            const auto& nextNode = nodes[nextIdx];
            ped.targetNodeID = nextNode.id;
            ped.departureTime = nowSec;

            float ndx = nextNode.x - curX;
            float ndy = nextNode.y - curY;
            ped.stretchTimeoutSec = CalculateStretchTimeoutSeconds(std::sqrt(ndx * ndx + ndy * ndy));
            ped.transitFlags |= TRANSIT_SHIFT_COMPLETE;
            m_hubDespawnCount++;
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

    for (auto& ped : m_pool) {
        if (ped.transitFlags & TRANSIT_RECONSTITUTED) {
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
    }

    if (m_pool.size() < MAX_GHOST_PEDS) {
        GhostPedestrian16 ped{};
        ped.currentX = CompressCoord(worldX);
        ped.currentY = CompressCoord(worldY);
        ped.archetypeID = archetype;
        ped.schedulePhase = schedulePhase;
        ped.targetNodeID = targetNode;
        ped.departureTime = nowSec;
        ped.stretchTimeoutSec = CalculateStretchTimeoutSeconds(60.0f);
        ped.transitFlags = TRANSIT_ACTIVE | TRANSIT_WALKING | TRANSIT_WORKING_CLASS;
        m_pool.push_back(ped);
        return true;
    }

    return false;
}
