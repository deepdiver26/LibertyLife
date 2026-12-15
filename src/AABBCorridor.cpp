#include "../include/AABBCorridor.h"

SpatialDistrictManager::SpatialDistrictManager() {
    InitializeDefaultDistricts();
    InitializeStreetCorridors();
}

void SpatialDistrictManager::InitializeDefaultDistricts() {
    m_districts.clear();
    m_waypoints.clear();

    // 1. Portland Harbor (Industrial / Docks)
    m_districts.push_back({
        900.0f, -1200.0f, -20.0f,
        1600.0f, -400.0f,  80.0f,
        DISTRICT_PORTLAND_HARBOR,
        DISTRICT_TYPE_INDUSTRIAL,
        "Portland Harbor",
        200
    });

    // 2. Saint Mark's (Residential / Mafia)
    m_districts.push_back({
        1100.0f, -800.0f, -10.0f,
        1550.0f, -200.0f,  120.0f,
        DISTRICT_SAINT_MARKS,
        DISTRICT_TYPE_RESIDENTIAL,
        "Saint Mark's",
        120
    });

    // 3. Hepburn Heights (Red Light / Residential / Diablos)
    m_districts.push_back({
        750.0f, -600.0f, -10.0f,
        1050.0f, -150.0f,  100.0f,
        DISTRICT_HEPBURN_HEIGHTS,
        DISTRICT_TYPE_RESIDENTIAL,
        "Hepburn Heights",
        120
    });

    // 4. Chinatown (Commercial / Triads)
    m_districts.push_back({
        800.0f, -900.0f, -10.0f,
        1100.0f, -550.0f, 90.0f,
        DISTRICT_CHINATOWN,
        DISTRICT_TYPE_COMMERCIAL,
        "Chinatown",
        150
    });

    // 5. Red Light District (Leisure / Adult Entertainment)
    m_districts.push_back({
        700.0f, -800.0f, -10.0f,
        950.0f, -400.0f, 90.0f,
        DISTRICT_RED_LIGHT_ZONE,
        DISTRICT_TYPE_RED_LIGHT,
        "Red Light District",
        160
    });

    // 6. Torrington (Commercial / Corporate / Yakuza - Staunton Island)
    m_districts.push_back({
        0.0f, -1500.0f, -10.0f,
        600.0f, -900.0f, 150.0f,
        DISTRICT_TORRINGTON,
        DISTRICT_TYPE_COMMERCIAL,
        "Torrington",
        250
    });

    // 7. Bedford Point (Commercial High-Density / Times Square equivalent)
    m_districts.push_back({
        -200.0f, -700.0f, -10.0f,
        450.0f, 100.0f, 150.0f,
        DISTRICT_BEDFORD_POINT,
        DISTRICT_TYPE_COMMERCIAL,
        "Bedford Point",
        250
    });

    // 8. Shoreside Vale (Suburban Residential)
    m_districts.push_back({
        -1500.0f, -500.0f, -10.0f,
        -500.0f,  800.0f, 160.0f,
        DISTRICT_SHORESIDE_VALE,
        DISTRICT_TYPE_RESIDENTIAL,
        "Shoreside Vale",
        100
    });

    // Waypoints connecting corridors
    m_waypoints.push_back({ 101, 1250.0f, -800.0f, 15.0f, DISTRICT_PORTLAND_HARBOR });
    m_waypoints.push_back({ 102, 1400.0f, -650.0f, 14.0f, DISTRICT_PORTLAND_HARBOR });
    m_waypoints.push_back({ 103, 1150.0f, -1050.0f, 12.0f, DISTRICT_PORTLAND_HARBOR });

    m_waypoints.push_back({ 201, 1300.0f, -450.0f, 40.0f, DISTRICT_SAINT_MARKS });
    m_waypoints.push_back({ 202, 1450.0f, -300.0f, 50.0f, DISTRICT_SAINT_MARKS });

    m_waypoints.push_back({ 301, 900.0f, -350.0f, 25.0f, DISTRICT_HEPBURN_HEIGHTS });
    m_waypoints.push_back({ 302, 980.0f, -200.0f, 30.0f, DISTRICT_HEPBURN_HEIGHTS });

    m_waypoints.push_back({ 401, 950.0f, -700.0f, 16.0f, DISTRICT_CHINATOWN });
    m_waypoints.push_back({ 402, 1050.0f, -800.0f, 15.0f, DISTRICT_CHINATOWN });

    m_waypoints.push_back({ 501, 850.0f, -600.0f, 18.0f, DISTRICT_RED_LIGHT_ZONE });
    m_waypoints.push_back({ 502, 800.0f, -450.0f, 20.0f, DISTRICT_RED_LIGHT_ZONE });

    m_waypoints.push_back({ 601, 250.0f, -1200.0f, 22.0f, DISTRICT_TORRINGTON });
    m_waypoints.push_back({ 602, 400.0f, -1000.0f, 25.0f, DISTRICT_TORRINGTON });

    m_waypoints.push_back({ 701, 100.0f, -400.0f, 28.0f, DISTRICT_BEDFORD_POINT });
    m_waypoints.push_back({ 702, 250.0f, -200.0f, 30.0f, DISTRICT_BEDFORD_POINT });
}

std::vector<TransitNode> SpatialDistrictManager::GetWaypointsForIsland(IslandID island) const {
    std::vector<TransitNode> out;
    for (const auto& node : m_waypoints) {
        if (DetectActiveIsland(node.x, node.y) == island) {
            out.push_back(node);
        }
    }
    if (out.empty()) {
        // Fallback if an island has no dedicated nodes yet
        return m_waypoints;
    }
    return out;
}

void SpatialDistrictManager::InitializeStreetCorridors() {
    m_streets.clear();

    // 1. Bedford Point Grand Avenue (Broad open commercial boulevard: 100 people per street)
    m_streets.push_back({
        1001,
        "Bedford Point Grand Avenue",
        STREET_OPEN_AVENUE,
        DISTRICT_BEDFORD_POINT,
        { -100.0f, -600.0f, 0.0f, 350.0f, -100.0f, 60.0f },
        100
    });

    // 2. Torrington Financial Plaza (Major open corporate hub: 100 people per street)
    m_streets.push_back({
        1002,
        "Torrington Financial Plaza",
        STREET_POPULAR_PLAZA,
        DISTRICT_TORRINGTON,
        { 100.0f, -1400.0f, 0.0f, 500.0f, -950.0f, 60.0f },
        100
    });

    // 3. Chinatown Market Plaza (Busy bustling open market: 100 people per street)
    m_streets.push_back({
        1003,
        "Chinatown Market Plaza",
        STREET_POPULAR_PLAZA,
        DISTRICT_CHINATOWN,
        { 850.0f, -850.0f, 0.0f, 1080.0f, -600.0f, 40.0f },
        100
    });

    // 4. Red Light Promenade (Open entertainment strip: up to 100 people on peak nights)
    m_streets.push_back({
        1004,
        "Red Light Promenade",
        STREET_OPEN_AVENUE,
        DISTRICT_RED_LIGHT_ZONE,
        { 720.0f, -750.0f, 0.0f, 920.0f, -450.0f, 40.0f },
        100
    });

    // 5. Portland Harbor Main Boulevard (Dockworker thoroughfare)
    m_streets.push_back({
        1005,
        "Portland Harbor Cargo Boulevard",
        STREET_OPEN_AVENUE,
        DISTRICT_PORTLAND_HARBOR,
        { 1000.0f, -1100.0f, 0.0f, 1500.0f, -600.0f, 30.0f },
        100
    });

    // 6. Saint Mark's Bistro Lane (Standard two-lane residential road)
    m_streets.push_back({
        2001,
        "Saint Mark's Bistro Lane",
        STREET_STANDARD_ROAD,
        DISTRICT_SAINT_MARKS,
        { 1150.0f, -700.0f, 10.0f, 1450.0f, -300.0f, 70.0f },
        40
    });

    // 7. Shoreside Vale Suburban Walkway (Quiet residential suburban road)
    m_streets.push_back({
        2002,
        "Shoreside Vale Suburban Walk",
        STREET_STANDARD_ROAD,
        DISTRICT_SHORESIDE_VALE,
        { -1400.0f, -400.0f, 0.0f, -600.0f, 600.0f, 80.0f },
        25
    });

    // 8. Portland Docks Back-Alley (Tight, secluded alleyway)
    m_streets.push_back({
        3001,
        "Portland Industrial Back-Alley",
        STREET_SECLUDED_ALLEY,
        DISTRICT_PORTLAND_HARBOR,
        { 920.0f, -1180.0f, 0.0f, 980.0f, -1020.0f, 25.0f },
        10
    });
}

const AABB3D* SpatialDistrictManager::FindDistrictByPoint(float x, float y, float z) const {
    for (const auto& d : m_districts) {
        if (d.Contains(x, y, z)) {
            return &d;
        }
    }
    return nullptr;
}

const AABB3D* SpatialDistrictManager::FindDistrictByPoint2D(float x, float y) const {
    for (const auto& d : m_districts) {
        if (d.Contains2D(x, y)) {
            return &d;
        }
    }
    return nullptr;
}

DistrictID SpatialDistrictManager::GetDistrictID(float x, float y, float z) const {
    const AABB3D* pDist = FindDistrictByPoint(x, y, z);
    return pDist ? pDist->districtId : DISTRICT_UNKNOWN;
}

const StreetCorridor* SpatialDistrictManager::FindStreetByPoint(float x, float y, float z) const {
    for (const auto& street : m_streets) {
        if (street.bounds.Contains(x, y, z)) {
            return &street;
        }
    }
    return nullptr;
}

uint32_t SpatialDistrictManager::CalculateDynamicStreetLoad(const StreetCorridor* street, SchedulePhase phase, bool isWeekend) const {
    if (!street) {
        return 30; // Default generic street load
    }

    uint32_t baseLoad = street->targetLoad;

    switch (street->openness) {
    case STREET_OPEN_AVENUE:
    case STREET_POPULAR_PLAZA: {
        // Popular and open areas: full 100 people per street during active/peak windows
        if (street->parentDistrict == DISTRICT_RED_LIGHT_ZONE) {
            // Peaks at night and weekends (100 people)
            if (isWeekend || phase == PHASE_EVENING_LEISURE || phase == PHASE_NIGHT_QUIET) {
                return baseLoad; // 100 people
            }
            return static_cast<uint32_t>(baseLoad * 0.4f); // 40 people daytime
        } else if (street->parentDistrict == DISTRICT_TORRINGTON || street->parentDistrict == DISTRICT_BEDFORD_POINT) {
            // Corporate/Commercial plazas: peak daytime & lunch (100 people)
            if (phase == PHASE_LUNCHTIME_DRIFT || phase == PHASE_WORK_MORNING || phase == PHASE_WORK_AFTERNOON) {
                return baseLoad; // 100 people
            }
            if (isWeekend) {
                return static_cast<uint32_t>(baseLoad * 0.5f); // 50 people on weekends
            }
            return static_cast<uint32_t>(baseLoad * 0.35f); // 35 people night
        } else if (street->parentDistrict == DISTRICT_CHINATOWN) {
            // Chinatown open plaza: packed during lunch & afternoon (100 people)
            if (phase == PHASE_LUNCHTIME_DRIFT || phase == PHASE_WORK_AFTERNOON || phase == PHASE_EVENING_LEISURE) {
                return baseLoad; // 100 people
            }
            return static_cast<uint32_t>(baseLoad * 0.45f);
        } else if (street->parentDistrict == DISTRICT_PORTLAND_HARBOR) {
            // Industrial avenue: packed during morning commute (100 people)
            if (phase == PHASE_COMMUTE_MORNING || phase == PHASE_EVENING_EGRESS) {
                return baseLoad; // 100 people
            }
            if (isWeekend) return 5; // Deserted on weekends
            return static_cast<uint32_t>(baseLoad * 0.6f);
        }
        return baseLoad; // General open avenue default
    }

    case STREET_STANDARD_ROAD:
        if (phase == PHASE_NIGHT_QUIET) {
            return static_cast<uint32_t>(baseLoad * 0.3f);
        }
        return baseLoad; // ~25-45 people

    case STREET_SECLUDED_ALLEY:
        return baseLoad; // ~5-15 people
    }

    return baseLoad;
}

uint8_t SpatialDistrictManager::SelectPedArchetype(DistrictID district, SchedulePhase phase, uint32_t rngSeed) const {
    if (phase == PHASE_WEEKEND_LEISURE) {
        if (district == DISTRICT_RED_LIGHT_ZONE || district == DISTRICT_HEPBURN_HEIGHTS) {
            return (rngSeed % 3 == 0) ? ARCHETYPE_NIGHTCLUBBER :
                   (rngSeed % 3 == 1) ? ARCHETYPE_CIVILIAN_FEMALE : ARCHETYPE_CIVILIAN_MALE;
        }
        return (rngSeed % 2 == 0) ? ARCHETYPE_CIVILIAN_MALE : ARCHETYPE_CIVILIAN_FEMALE;
    }

    switch (district) {
    case DISTRICT_PORTLAND_HARBOR:
        if (phase == PHASE_COMMUTE_MORNING || phase == PHASE_WORK_MORNING || phase == PHASE_WORK_AFTERNOON) {
            return (rngSeed % 10 < 8) ? ARCHETYPE_DOCKWORKER : ARCHETYPE_CIVILIAN_MALE;
        }
        return ARCHETYPE_CIVILIAN_MALE;

    case DISTRICT_SAINT_MARKS:
        if (rngSeed % 10 < 6) return ARCHETYPE_MAFIA_MOB;
        return (rngSeed % 2 == 0) ? ARCHETYPE_CIVILIAN_MALE : ARCHETYPE_CIVILIAN_FEMALE;

    case DISTRICT_HEPBURN_HEIGHTS:
        if (phase >= PHASE_EVENING_LEISURE) {
            return (rngSeed % 2 == 0) ? ARCHETYPE_DIABLO_GANG : ARCHETYPE_NIGHTCLUBBER;
        }
        return (rngSeed % 2 == 0) ? ARCHETYPE_CIVILIAN_FEMALE : ARCHETYPE_DIABLO_GANG;

    case DISTRICT_CHINATOWN:
        if (phase == PHASE_LUNCHTIME_DRIFT) {
            return (rngSeed % 3 == 0) ? ARCHETYPE_DINER_VENDOR : ARCHETYPE_CIVILIAN_MALE;
        }
        return (rngSeed % 2 == 0) ? ARCHETYPE_TRIAD_GANG : ARCHETYPE_CIVILIAN_MALE;

    case DISTRICT_RED_LIGHT_ZONE:
        if (phase >= PHASE_EVENING_LEISURE || phase == PHASE_NIGHT_QUIET) {
            return ARCHETYPE_NIGHTCLUBBER;
        }
        return ARCHETYPE_CIVILIAN_FEMALE;

    case DISTRICT_TORRINGTON:
    case DISTRICT_BEDFORD_POINT:
        if (phase == PHASE_LUNCHTIME_DRIFT) {
            return (rngSeed % 2 == 0) ? ARCHETYPE_CORPORATE_SUIT : ARCHETYPE_DINER_VENDOR;
        }
        return (rngSeed % 10 < 7) ? ARCHETYPE_CORPORATE_SUIT : ARCHETYPE_YAKUZA;

    default:
        return static_cast<uint8_t>(rngSeed % ARCHETYPE_COUNT);
    }
}
