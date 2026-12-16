#include "../include/BusTransit.h"
#include <algorithm>
#include <cmath>
#include <sstream>

void BusTransitManager::InitializeDefaultRoutes() {
    m_routes.clear();
    m_totalBoarded = 0;
    m_totalDisembarked = 0;

    // 1. Portland Loop (4 major district bus stops)
    BusRouteUnit portland;
    portland.routeId = 101;
    portland.island = ISLAND_PORTLAND;
    portland.routeName = "Portland Loop";
    portland.stops = {
        { 1, ISLAND_PORTLAND, "Portland Harbor Depot",  1455.0f, -830.0f, 11.8f },
        { 2, ISLAND_PORTLAND, "Chinatown Market",        920.0f, -680.0f, 14.9f },
        { 3, ISLAND_PORTLAND, "Red Light District",      910.0f, -430.0f, 14.9f },
        { 4, ISLAND_PORTLAND, "Hepburn Heights",         960.0f, -190.0f, 14.9f }
    };
    portland.x = portland.stops[0].x;
    portland.y = portland.stops[0].y;
    portland.z = portland.stops[0].z;
    portland.currentStopIndex = 1;
    m_routes.push_back(portland);

    // 2. Staunton Express (4 major avenue/plaza stops)
    BusRouteUnit staunton;
    staunton.routeId = 201;
    staunton.island = ISLAND_STAUNTON;
    staunton.routeName = "Staunton Express";
    staunton.stops = {
        { 5, ISLAND_STAUNTON, "Newport Docks",           330.0f, -640.0f, 26.0f },
        { 6, ISLAND_STAUNTON, "Torrington Plaza",        280.0f, -1280.0f, 26.0f },
        { 7, ISLAND_STAUNTON, "Bedford Point",           110.0f, -1240.0f, 26.0f },
        { 8, ISLAND_STAUNTON, "Belleville & Campus",     140.0f, -520.0f, 26.0f }
    };
    staunton.x = staunton.stops[0].x;
    staunton.y = staunton.stops[0].y;
    staunton.z = staunton.stops[0].z;
    staunton.currentStopIndex = 1;
    m_routes.push_back(staunton);

    // 3. Shoreside Shuttle (4 airport/industrial/residential stops)
    BusRouteUnit shoreside;
    shoreside.routeId = 301;
    shoreside.island = ISLAND_SHORESIDE;
    shoreside.routeName = "Shoreside Shuttle";
    shoreside.stops = {
        { 9,  ISLAND_SHORESIDE, "Francis Intl Airport", -1330.0f, -890.0f, 12.0f },
        { 10, ISLAND_SHORESIDE, "Pike Creek",           -1180.0f, -150.0f, 25.0f },
        { 11, ISLAND_SHORESIDE, "Wichita Gardens",      -1080.0f,  150.0f, 34.0f },
        { 12, ISLAND_SHORESIDE, "Cedar Grove",           -760.0f,  260.0f, 60.0f }
    };
    shoreside.x = shoreside.stops[0].x;
    shoreside.y = shoreside.stops[0].y;
    shoreside.z = shoreside.stops[0].z;
    shoreside.currentStopIndex = 1;
    m_routes.push_back(shoreside);
}

void BusTransitManager::ProcessStopExchange(
    BusRouteUnit& bus,
    const BusStop& stop,
    GhostPedestrianPool& ghostPool,
    float simClockSec)
{
    // 1. Disembark up to 4 passengers at this stop
    const uint32_t disembarkCount = (std::min)(bus.onboardPassengers, 4u);
    if (disembarkCount > 0) {
        bus.onboardPassengers -= disembarkCount;
        bus.totalDisembarked += disembarkCount;
        m_totalDisembarked += disembarkCount;
    }

    // 2. Board nearby 2D citizens waiting at this stop (within 35m) and transport them toward next stop
    const size_t nextIdx = (bus.currentStopIndex + 1) % bus.stops.size();
    const BusStop& nextStop = bus.stops[nextIdx];

    const float maxRadiusSq = 35.0f * 35.0f;

    for (size_t i = 0; ; ++i) {
        if (bus.onboardPassengers >= bus.capacity) break;
        GhostPedestrian16* pedPtr = ghostPool.GetPed(i);
        if (!pedPtr) break;
        auto& ped = *pedPtr;
        if ((ped.transitFlags & TRANSIT_ACTIVE) == 0 || (ped.transitFlags & TRANSIT_RECONSTITUTED) != 0) {
            continue;
        }
        const float px = DecompressCoord(ped.currentX);
        const float py = DecompressCoord(ped.currentY);
        const float dx = px - stop.x;
        const float dy = py - stop.y;
        if ((dx * dx + dy * dy) <= maxRadiusSq && (ped.transitFlags & TRANSIT_WAITING_BUS) != 0) {
            ped.transitFlags &= static_cast<uint16_t>(~TRANSIT_WAITING_BUS);
            ped.transitFlags |= TRANSIT_WALKING;
            ped.currentX = CompressCoord(nextStop.x);
            ped.currentY = CompressCoord(nextStop.y);
            ped.departureTime = static_cast<uint32_t>(simClockSec);
            bus.onboardPassengers++;
            bus.totalBoarded++;
            m_totalBoarded++;
        }
    }
}

void BusTransitManager::Update(
    float deltaSeconds,
    IslandID activeIsland,
    GhostPedestrianPool& ghostPool,
    float simClockSec)
{
    if (deltaSeconds <= 0.0f) return;
    constexpr float STOP_DWELL_SECONDS = 6.0f;
    constexpr float STOP_ARRIVAL_RADIUS_SQ = 4.0f * 4.0f;
    constexpr float WAIT_GATHER_RADIUS_SQ = 35.0f * 35.0f;

    for (auto& bus : m_routes) {
        if (bus.stops.empty()) continue;
        // Simulate all routes lightly, but only run full 2D passenger exchange on the active island
        const BusStop& targetStop = bus.stops[bus.currentStopIndex % bus.stops.size()];

        if (bus.state == BusState::BOARDING_AT_STOP) {
            bus.dwellTimerSec -= deltaSeconds;
            if (bus.dwellTimerSec <= 0.0f) {
                bus.dwellTimerSec = 0.0f;
                bus.state = BusState::EN_ROUTE;
                bus.currentStopIndex = (bus.currentStopIndex + 1) % bus.stops.size();
            }
            continue;
        }

        const float dx = targetStop.x - bus.x;
        const float dy = targetStop.y - bus.y;
        const float distSq = dx * dx + dy * dy;
        const float arrivalSq = (bus.linkedVehiclePtr != nullptr) ? (15.0f * 15.0f) : STOP_ARRIVAL_RADIUS_SQ;

        if (distSq <= arrivalSq) {
            if (bus.linkedVehiclePtr == nullptr) {
                bus.x = targetStop.x;
                bus.y = targetStop.y;
                bus.z = targetStop.z;
            }
            bus.state = BusState::BOARDING_AT_STOP;
            bus.dwellTimerSec = STOP_DWELL_SECONDS;

            if (bus.island == activeIsland) {
                ProcessStopExchange(bus, targetStop, ghostPool, simClockSec);
            }
        } else if (bus.linkedVehiclePtr == nullptr) {
            const float dist = std::sqrt(distSq);
            const float step = bus.speedMps * deltaSeconds;
            if (step >= dist) {
                bus.x = targetStop.x;
                bus.y = targetStop.y;
                bus.z = targetStop.z;
            } else {
                bus.x += (dx / dist) * step;
                bus.y += (dy / dist) * step;
            }

            // When approaching a stop (< 80m) on the active island, flag nearby 2D pedestrians to wait for the bus
            if (bus.island == activeIsland && dist < 80.0f) {
                uint32_t flagged = 0;
                for (size_t i = 0; flagged < 4; ++i) {
                    GhostPedestrian16* pedPtr = ghostPool.GetPed(i);
                    if (!pedPtr) break;
                    auto& ped = *pedPtr;
                    if ((ped.transitFlags & TRANSIT_ACTIVE) == 0 ||
                        (ped.transitFlags & TRANSIT_RECONSTITUTED) != 0 ||
                        (ped.transitFlags & TRANSIT_WAITING_BUS) != 0) {
                        continue;
                    }
                    const float px = DecompressCoord(ped.currentX);
                    const float py = DecompressCoord(ped.currentY);
                    const float sdx = px - targetStop.x;
                    const float sdy = py - targetStop.y;
                    if ((sdx * sdx + sdy * sdy) <= WAIT_GATHER_RADIUS_SQ) {
                        ped.transitFlags |= TRANSIT_WAITING_BUS;
                        flagged++;
                    }
                }
            }
        }
    }
}

size_t BusTransitManager::GetActiveBusCount(IslandID island) const {
    size_t count = 0;
    for (const auto& bus : m_routes) {
        if (bus.island == island) count++;
    }
    return count;
}

size_t BusTransitManager::GetActive3DBusCount(IslandID island) const {
    size_t count = 0;
    for (const auto& bus : m_routes) {
        if (bus.island == island && bus.linkedVehiclePtr != nullptr) count++;
    }
    return count;
}

uint32_t BusTransitManager::GetTotalOnboard(IslandID island) const {
    uint32_t total = 0;
    for (const auto& bus : m_routes) {
        if (bus.island == island) total += bus.onboardPassengers;
    }
    return total;
}

const BusStop* BusTransitManager::FindNearestStop(IslandID island, float x, float y, float maxRadiusMeters) const {
    const BusStop* best = nullptr;
    float bestDistSq = maxRadiusMeters * maxRadiusMeters;
    for (const auto& bus : m_routes) {
        if (bus.island != island) continue;
        for (const auto& stop : bus.stops) {
            const float dx = stop.x - x;
            const float dy = stop.y - y;
            const float dSq = dx * dx + dy * dy;
            if (dSq <= bestDistSq) {
                bestDistSq = dSq;
                best = &stop;
            }
        }
    }
    return best;
}

std::string BusTransitManager::GetStatusSummary(IslandID island) const {
    for (const auto& bus : m_routes) {
        if (bus.island != island) continue;
        const std::string& nextStop = bus.stops.empty()
            ? std::string("Depot")
            : bus.stops[bus.currentStopIndex % bus.stops.size()].name;
        std::ostringstream oss;
        oss << bus.routeName << " ["
            << (bus.state == BusState::BOARDING_AT_STOP ? "BOARDING" : "EN_ROUTE")
            << (bus.linkedVehiclePtr ? ", 3D_ACTIVE" : ", 2D_SIM")
            << " -> " << nextStop
            << ", Onboard=" << bus.onboardPassengers << "/" << bus.capacity
            << ", Boarded=" << m_totalBoarded
            << ", Disembarked=" << m_totalDisembarked << "]";
        return oss.str();
    }
    return "No active route";
}
