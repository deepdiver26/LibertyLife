#pragma once

#include "AABBCorridor.h"
#include "GhostPedestrian.h"
#include "Scheduler.h"
#include <cstdint>
#include <string>
#include <vector>

enum class WeatherType : uint8_t {
    SUNNY  = 0,
    CLOUDY = 1,
    RAINY  = 2,
    FOGGY  = 3
};

struct TransitStation {
    uint16_t stationId = 0;
    IslandID island = ISLAND_PORTLAND;
    std::string name;
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

struct NightlifeHub {
    uint16_t hubId = 0;
    IslandID island = ISLAND_PORTLAND;
    std::string name;
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

class CityEventsManager {
public:
    CityEventsManager() = default;

    void Initialize();

    // #2: Weather-Reactive Crowds
    static float GetWeatherDensityMultiplier(WeatherType weather, float rainIntensity);
    static float GetWeatherWalkSpeedMultiplier(WeatherType weather, float rainIntensity);

    // #3: El-Train & Subway Commuter Surges (returns number of commuters injected on active surge)
    size_t EvaluateCommuterSurge(
        float playerX, float playerY,
        IslandID activeIsland,
        SchedulePhase phase,
        float simClockSec,
        GhostPedestrianPool& ghostPool);

    // #4: Nightlife & Diner Clustering (returns true if point is inside a 25m nightlife/diner cluster zone)
    bool IsInNightlifeClusterZone(
        float x, float y,
        IslandID activeIsland,
        SchedulePhase phase,
        std::string* outHubName = nullptr) const;

    const std::vector<TransitStation>& GetStations() const { return m_stations; }
    const std::vector<NightlifeHub>& GetNightlifeHubs() const { return m_nightlifeHubs; }
    uint64_t GetTotalSurgesTriggered() const { return m_totalSurges; }

private:
    std::vector<TransitStation> m_stations;
    std::vector<NightlifeHub> m_nightlifeHubs;
    float m_lastSurgeSimSec = -100.0f;
    uint64_t m_totalSurges = 0;
};
