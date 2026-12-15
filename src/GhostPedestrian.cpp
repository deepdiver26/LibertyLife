#include "../include/GhostPedestrian.h"
#include <algorithm>
#include <cmath>

GhostPedestrianPool::GhostPedestrianPool() {
    m_pool.reserve(MAX_GHOST_PEDS);
}

void GhostPedestrianPool::InitializeDefaultCitizens(const std::vector<TransitNode>& nodes, size_t totalCitizens) {
    m_pool.clear();
    if (nodes.empty()) return;

    if (totalCitizens > MAX_GHOST_PEDS) {
        totalCitizens = MAX_GHOST_PEDS;
    }

    // Seed virtual citizens across the districts and open avenues
    for (size_t i = 0; i < totalCitizens; ++i) {
        GhostPedestrian16 ped{};
        size_t originNodeIdx = i % nodes.size();
        size_t targetNodeIdx = (i + 1 + (i / 3)) % nodes.size();

        const auto& origin = nodes[originNodeIdx];
        const auto& target = nodes[targetNodeIdx];

        ped.currentX = CompressCoord(origin.x);
        ped.currentY = CompressCoord(origin.y);
        ped.targetNodeID = target.id;

        // Distribute archetypes based on node district
        if (origin.districtId == 0) { // Portland Harbor
            ped.archetypeID = (i % 3 == 0) ? ARCHETYPE_DOCKWORKER : ARCHETYPE_CIVILIAN_MALE;
        } else if (origin.districtId == 1) { // Saint Mark's
            ped.archetypeID = (i % 2 == 0) ? ARCHETYPE_MAFIA_MOB : ARCHETYPE_CIVILIAN_MALE;
        } else if (origin.districtId == 2) { // Hepburn Heights
            ped.archetypeID = (i % 2 == 0) ? ARCHETYPE_DIABLO_GANG : ARCHETYPE_CIVILIAN_FEMALE;
        } else if (origin.districtId == 3) { // Chinatown
            ped.archetypeID = (i % 2 == 0) ? ARCHETYPE_TRIAD_GANG : ARCHETYPE_DINER_VENDOR;
        } else if (origin.districtId == 4) { // Red Light
            ped.archetypeID = (i % 2 == 0) ? ARCHETYPE_NIGHTCLUBBER : ARCHETYPE_CIVILIAN_FEMALE;
        } else if (origin.districtId == 5 || origin.districtId == 6) { // Torrington / Bedford Point
            ped.archetypeID = (i % 3 == 0) ? ARCHETYPE_CORPORATE_SUIT : ARCHETYPE_CIVILIAN_MALE;
        } else {
            ped.archetypeID = static_cast<uint8_t>(i % ARCHETYPE_COUNT);
        }

        ped.schedulePhase = 0; // Commute morning
        ped.departureTime = 0;
        // 65% Working Class, 35% Standby Class
        uint16_t classFlag = ((i % 100) < 65) ? TRANSIT_WORKING_CLASS : TRANSIT_NONE;
        ped.transitFlags = TRANSIT_ACTIVE | TRANSIT_WALKING | classFlag;
        ped.reservedPadding = 0;

        m_pool.push_back(ped);
    }
}

size_t GhostPedestrianPool::GetActiveCount() const {
    size_t active = 0;
    for (const auto& ped : m_pool) {
        if (ped.transitFlags & TRANSIT_ACTIVE) {
            active++;
        }
    }
    return active;
}

GhostPedestrian16* GhostPedestrianPool::GetPed(size_t index) {
    if (index < m_pool.size()) {
        return &m_pool[index];
    }
    return nullptr;
}

const GhostPedestrian16* GhostPedestrianPool::GetPed(size_t index) const {
    if (index < m_pool.size()) {
        return &m_pool[index];
    }
    return nullptr;
}

void GhostPedestrianPool::UpdateVirtualTransit(float deltaRealSeconds, uint32_t currentInGameMinutes, const std::vector<TransitNode>& nodes) {
    if (nodes.empty()) return;

    const float walkSpeed = 1.4f * deltaRealSeconds;

    for (auto& ped : m_pool) {
        if (!(ped.transitFlags & TRANSIT_ACTIVE)) continue;
        if (ped.transitFlags & TRANSIT_RECONSTITUTED) continue;

        float curX = DecompressCoord(ped.currentX);
        float curY = DecompressCoord(ped.currentY);

        const TransitNode* pTarget = nullptr;
        for (const auto& node : nodes) {
            if (node.id == ped.targetNodeID) {
                pTarget = &node;
                break;
            }
        }

        if (!pTarget) {
            pTarget = &nodes[0];
            ped.targetNodeID = pTarget->id;
        }

        float dx = pTarget->x - curX;
        float dy = pTarget->y - curY;
        float distSq = dx * dx + dy * dy;

        if (distSq < 4.0f) {
            size_t nextIdx = (ped.targetNodeID + 1) % nodes.size();
            ped.targetNodeID = nodes[nextIdx].id;
            ped.transitFlags |= TRANSIT_SHIFT_COMPLETE;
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
    size_t count = 0;
    const float rSq = RECONSTITUTION_RADIUS * RECONSTITUTION_RADIUS;

    if (targetStreetLoad == 0) {
        targetStreetLoad = 35;
    }

    for (auto& ped : m_pool) {
        if (count >= targetStreetLoad) {
            break; // Reached dynamic street density quota (e.g. 100 people for open avenue)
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
            count++;
        }
    }

    return count;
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
    for (auto& ped : m_pool) {
        if (ped.transitFlags & TRANSIT_RECONSTITUTED) {
            ped.currentX = CompressCoord(worldX);
            ped.currentY = CompressCoord(worldY);
            ped.archetypeID = archetype;
            ped.schedulePhase = schedulePhase;
            ped.targetNodeID = targetNode;
            ped.transitFlags = TRANSIT_ACTIVE | TRANSIT_WALKING;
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
        ped.transitFlags = TRANSIT_ACTIVE | TRANSIT_WALKING;
        ped.reservedPadding = 0;
        m_pool.push_back(ped);
        return true;
    }

    return false;
}
