#include "../include/CityEvents.h"

void CityEventsManager::Initialize() {
    m_stations = {
        { 1, ISLAND_PORTLAND,  "Hepburn Heights El-Train",     960.0f,  -210.0f, 15.0f },
        { 2, ISLAND_PORTLAND,  "Chinatown El-Train",           930.0f,  -690.0f, 15.0f },
        { 3, ISLAND_PORTLAND,  "Portland View El-Train",      1260.0f,  -520.0f, 15.0f },
        { 4, ISLAND_STAUNTON,  "Liberty Campus Subway",        150.0f,  -490.0f, 26.0f },
        { 5, ISLAND_STAUNTON,  "Bedford Point Subway",         115.0f, -1210.0f, 26.0f },
        { 6, ISLAND_SHORESIDE, "Francis Intl Airport Subway", -1325.0f, -885.0f, 12.0f }
    };

    m_nightlifeHubs = {
        { 1, ISLAND_PORTLAND, "Red Light Sex Club Seven", 915.0f,  -425.0f, 15.0f },
        { 2, ISLAND_PORTLAND, "Chinatown Punk Noodles",   925.0f,  -670.0f, 15.0f },
        { 3, ISLAND_STAUNTON, "Bedford Point Club",       110.0f, -1250.0f, 26.0f },
        { 4, ISLAND_STAUNTON, "Torrington Casino Bar",    285.0f, -1275.0f, 26.0f }
    };

    m_lastSurgeSimSec = -100.0f;
    m_totalSurges = 0;
}

float CityEventsManager::GetWeatherDensityMultiplier(WeatherType weather, float rainIntensity) {
    if (weather == WeatherType::RAINY || rainIntensity > 0.25f) {
        return 0.50f;
    }
    if (weather == WeatherType::FOGGY) {
        return 0.75f;
    }
    return 1.00f;
}

float CityEventsManager::GetWeatherWalkSpeedMultiplier(WeatherType weather, float rainIntensity) {
    if (weather == WeatherType::RAINY || rainIntensity > 0.25f) {
        return 1.30f;
    }
    return 1.00f;
}

size_t CityEventsManager::EvaluateCommuterSurge(
    float playerX, float playerY,
    IslandID activeIsland,
    SchedulePhase phase,
    float simClockSec,
    GhostPedestrianPool& ghostPool)
{
    if (phase != PHASE_COMMUTE_MORNING && phase != PHASE_EVENING_EGRESS) {
        return 0;
    }
    if ((simClockSec - m_lastSurgeSimSec) < 45.0f) {
        return 0;
    }

    constexpr float STATION_SURGE_RADIUS_SQ = 85.0f * 85.0f;
    for (const auto& st : m_stations) {
        if (st.island != activeIsland) continue;
        const float dx = st.x - playerX;
        const float dy = st.y - playerY;
        if ((dx * dx + dy * dy) <= STATION_SURGE_RADIUS_SQ) {
            size_t spawned = 0;
            for (int i = 0; i < 5; ++i) {
                const float ox = st.x + static_cast<float>((i % 3) - 1) * 2.5f;
                const float oy = st.y + static_cast<float>((i / 3) - 1) * 2.5f;
                if (ghostPool.DespawnAndStore(ox, oy, ARCHETYPE_CORPORATE_SUIT, static_cast<uint8_t>(phase), st.stationId)) {
                    spawned++;
                }
            }
            if (spawned > 0) {
                m_lastSurgeSimSec = simClockSec;
                m_totalSurges++;
            }
            return spawned;
        }
    }
    return 0;
}

bool CityEventsManager::IsInNightlifeClusterZone(
    float x, float y,
    IslandID activeIsland,
    SchedulePhase phase,
    std::string* outHubName) const
{
    if (phase != PHASE_EVENING_LEISURE && phase != PHASE_NIGHT_QUIET) {
        return false;
    }
    constexpr float HUB_RADIUS_SQ = 25.0f * 25.0f;
    for (const auto& hub : m_nightlifeHubs) {
        if (hub.island != activeIsland) continue;
        const float dx = hub.x - x;
        const float dy = hub.y - y;
        if ((dx * dx + dy * dy) <= HUB_RADIUS_SQ) {
            if (outHubName) *outHubName = hub.name;
            return true;
        }
    }
    return false;
}
