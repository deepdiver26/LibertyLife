#pragma once

#include "AABBCorridor.h"
#include "GhostPedestrian.h"
#include <cstdint>
#include <string>
#include <vector>

struct BusStop {
    uint16_t stopId = 0;
    IslandID island = ISLAND_PORTLAND;
    std::string name;
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

enum class BusState : uint8_t {
    EN_ROUTE = 0,
    BOARDING_AT_STOP = 1
};

struct BusRouteUnit {
    uint16_t routeId = 0;
    IslandID island = ISLAND_PORTLAND;
    std::string routeName;
    std::vector<BusStop> stops;
    size_t currentStopIndex = 0;
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float speedMps = 11.5f;
    BusState state = BusState::EN_ROUTE;
    float dwellTimerSec = 0.0f;
    uint32_t onboardPassengers = 0;
    uint32_t capacity = 16;
    uint64_t totalBoarded = 0;
    uint64_t totalDisembarked = 0;
    void* linkedVehiclePtr = nullptr; // Live GTA III Coach/Bus CVehicle* when in 3D bubble
};

class BusTransitManager {
public:
    BusTransitManager() = default;

    void InitializeDefaultRoutes();

    // Advances bus routes, boards/disembarks 2D ghost citizens at stops, and updates waiting flags
    void Update(float deltaSeconds, IslandID activeIsland, GhostPedestrianPool& ghostPool, float simClockSec);

    const std::vector<BusRouteUnit>& GetRoutes() const { return m_routes; }
    std::vector<BusRouteUnit>& GetRoutesMutable() { return m_routes; }

    size_t GetActiveBusCount(IslandID island) const;
    size_t GetActive3DBusCount(IslandID island) const;
    uint64_t GetTotalBoarded() const { return m_totalBoarded; }
    uint64_t GetTotalDisembarked() const { return m_totalDisembarked; }
    uint32_t GetTotalOnboard(IslandID island) const;

    static constexpr float BUS_3D_SPAWN_RADIUS   = 95.0f;
    static constexpr float BUS_3D_DESPAWN_RADIUS = 115.0f;
    static bool ShouldReconstituteBus3D(float distSq) { return distSq <= (BUS_3D_SPAWN_RADIUS * BUS_3D_SPAWN_RADIUS); }
    static bool ShouldDeallocateBus3D(float distSq)   { return distSq > (BUS_3D_DESPAWN_RADIUS * BUS_3D_DESPAWN_RADIUS); }

    const BusStop* FindNearestStop(IslandID island, float x, float y, float maxRadiusMeters) const;
    std::string GetStatusSummary(IslandID island) const;

private:
    void ProcessStopExchange(BusRouteUnit& bus, const BusStop& stop, GhostPedestrianPool& ghostPool, float simClockSec);

    std::vector<BusRouteUnit> m_routes;
    uint64_t m_totalBoarded = 0;
    uint64_t m_totalDisembarked = 0;
};
