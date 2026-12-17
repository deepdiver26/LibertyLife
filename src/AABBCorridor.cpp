#include "../include/AABBCorridor.h"
#include <cmath>

SpatialDistrictManager::SpatialDistrictManager() {
    InitializeDefaultDistricts();
    InitializeStreetCorridors();
    InitializeCrosswalkGates();
}

void SpatialDistrictManager::InitializeDefaultDistricts() {
    m_districts.clear();
    m_waypoints.clear();

    // 0. Portland - Trenton (Industrial / Sawmills & Factories; checked before broad Portland Harbor)
    m_districts.push_back({
        1050.0f, -1200.0f, -10.0f,
        1350.0f, -900.0f, 70.0f,
        DISTRICT_TRENTON,
        DISTRICT_TYPE_INDUSTRIAL,
        "Trenton",
        140
    });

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

    // 6b. Staunton Island - Belleville Park (Leisure / Central Park; checked before broad Bedford Point)
    m_districts.push_back({
        -100.0f, -450.0f, -10.0f,
        250.0f, -100.0f, 90.0f,
        DISTRICT_BELLEVILLE_PARK,
        DISTRICT_TYPE_LEISURE,
        "Belleville Park",
        160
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

    // 9. Portland - Callahan Point (Bridge Approach / Industrial)
    m_districts.push_back({
        650.0f, -1100.0f, -10.0f,
        920.0f, -850.0f, 80.0f,
        DISTRICT_CALLAHAN_POINT,
        DISTRICT_TYPE_INDUSTRIAL,
        "Callahan Point",
        110
    });

    // 10. Portland - Atlantic Quays (South Docks)
    m_districts.push_back({
        780.0f, -1350.0f, -10.0f,
        1100.0f, -1100.0f, 60.0f,
        DISTRICT_ATLANTIC_QUAYS,
        DISTRICT_TYPE_INDUSTRIAL,
        "Atlantic Quays",
        100
    });

    // 11. Portland View (Residential / Hospital & Park)
    m_districts.push_back({
        1050.0f, -450.0f, -10.0f,
        1350.0f, -100.0f, 100.0f,
        DISTRICT_PORTLAND_VIEW,
        DISTRICT_TYPE_RESIDENTIAL,
        "Portland View",
        120
    });

    // 12. Staunton Island - Newport (Commercial / Docks)
    m_districts.push_back({
        300.0f, -900.0f, -10.0f,
        550.0f, -200.0f, 120.0f,
        DISTRICT_NEWPORT,
        DISTRICT_TYPE_COMMERCIAL,
        "Newport",
        180
    });

    // 14. Staunton Island - Fort Staunton (Commercial / Construction)
    m_districts.push_back({
        50.0f, -200.0f, -10.0f,
        450.0f, 150.0f, 120.0f,
        DISTRICT_FORT_STAUNTON,
        DISTRICT_TYPE_COMMERCIAL,
        "Fort Staunton",
        150
    });

    // 15. Staunton Island - Liberty Campus (University / Commercial)
    m_districts.push_back({
        150.0f, 100.0f, -10.0f,
        500.0f, 450.0f, 120.0f,
        DISTRICT_LIBERTY_CAMPUS,
        DISTRICT_TYPE_COMMERCIAL,
        "Liberty Campus",
        180
    });

    // 16. Staunton Island - Rockford (Hospital / Commercial)
    m_districts.push_back({
        100.0f, 400.0f, -10.0f,
        450.0f, 750.0f, 120.0f,
        DISTRICT_ROCKFORD,
        DISTRICT_TYPE_COMMERCIAL,
        "Rockford",
        130
    });

    // 17. Staunton Island - Aspatria (Liberty Memorial Stadium / Leisure)
    m_districts.push_back({
        -250.0f, 100.0f, -10.0f,
        150.0f, 650.0f, 120.0f,
        DISTRICT_ASPATRIA,
        DISTRICT_TYPE_LEISURE,
        "Aspatria",
        170
    });

    // 18. Shoreside Vale - Cedar Grove (Mansions / Residential)
    m_districts.push_back({
        -1250.0f, 200.0f, -10.0f,
        -600.0f, 750.0f, 160.0f,
        DISTRICT_CEDAR_GROVE,
        DISTRICT_TYPE_RESIDENTIAL,
        "Cedar Grove",
        110
    });

    // 19. Shoreside Vale - Pike Creek (Industrial / Warehouses)
    m_districts.push_back({
        -1300.0f, -200.0f, -10.0f,
        -800.0f, 200.0f, 120.0f,
        DISTRICT_PIKE_CREEK,
        DISTRICT_TYPE_INDUSTRIAL,
        "Pike Creek",
        130
    });

    // 20. Shoreside Vale - Wichita Gardens (Apartments / Residential)
    m_districts.push_back({
        -800.0f, -200.0f, -10.0f,
        -450.0f, 250.0f, 120.0f,
        DISTRICT_WICHITA_GARDENS,
        DISTRICT_TYPE_RESIDENTIAL,
        "Wichita Gardens",
        120
    });

    // 21. Shoreside Vale - Francis International Airport (Commercial / Airport)
    m_districts.push_back({
        -1700.0f, -1100.0f, -10.0f,
        -750.0f, -450.0f, 120.0f,
        DISTRICT_FRANCIS_AIRPORT,
        DISTRICT_TYPE_COMMERCIAL,
        "Francis International Airport",
        180
    });

    // 22. Shoreside Vale (Broad suburban fallback)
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

    // Additional Portland & Staunton waypoints
    m_waypoints.push_back({ 901, 1180.0f, -1020.0f, 14.0f, DISTRICT_TRENTON });
    m_waypoints.push_back({ 902, 820.0f, -960.0f, 15.0f, DISTRICT_CALLAHAN_POINT });
    m_waypoints.push_back({ 903, 940.0f, -1220.0f, 12.0f, DISTRICT_ATLANTIC_QUAYS });
    m_waypoints.push_back({ 904, 1180.0f, -260.0f, 24.0f, DISTRICT_PORTLAND_VIEW });
    m_waypoints.push_back({ 905, 420.0f, -550.0f, 20.0f, DISTRICT_NEWPORT });
    m_waypoints.push_back({ 906, 80.0f, -280.0f, 26.0f, DISTRICT_BELLEVILLE_PARK });
    m_waypoints.push_back({ 907, 250.0f, 20.0f, 26.0f, DISTRICT_FORT_STAUNTON });
    m_waypoints.push_back({ 908, 320.0f, 260.0f, 26.0f, DISTRICT_LIBERTY_CAMPUS });
    m_waypoints.push_back({ 909, 260.0f, 550.0f, 26.0f, DISTRICT_ROCKFORD });
    m_waypoints.push_back({ 910, -40.0f, 360.0f, 24.0f, DISTRICT_ASPATRIA });

    // Shoreside Vale waypoints (ISLAND_SHORESIDE: x < -450)
    m_waypoints.push_back({ 801, -900.0f, 450.0f, 35.0f, DISTRICT_CEDAR_GROVE });
    m_waypoints.push_back({ 802, -750.0f, 580.0f, 40.0f, DISTRICT_CEDAR_GROVE });
    m_waypoints.push_back({ 803, -1050.0f, 20.0f, 28.0f, DISTRICT_PIKE_CREEK });
    m_waypoints.push_back({ 804, -920.0f, -90.0f, 26.0f, DISTRICT_PIKE_CREEK });
    m_waypoints.push_back({ 805, -620.0f, 40.0f, 26.0f, DISTRICT_WICHITA_GARDENS });
    m_waypoints.push_back({ 806, -560.0f, 160.0f, 28.0f, DISTRICT_WICHITA_GARDENS });
    m_waypoints.push_back({ 807, -1180.0f, -680.0f, 14.0f, DISTRICT_FRANCIS_AIRPORT });
    m_waypoints.push_back({ 808, -1420.0f, -760.0f, 14.0f, DISTRICT_FRANCIS_AIRPORT });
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

    // 9. Belleville Park Promenade (Staunton central park walkway)
    m_streets.push_back({
        1006,
        "Belleville Park Promenade",
        STREET_POPULAR_PLAZA,
        DISTRICT_BELLEVILLE_PARK,
        { -80.0f, -420.0f, 0.0f, 220.0f, -120.0f, 60.0f },
        100
    });

    // 10. Francis International Terminal Concourse (Airport plaza)
    m_streets.push_back({
        1007,
        "Francis International Concourse",
        STREET_POPULAR_PLAZA,
        DISTRICT_FRANCIS_AIRPORT,
        { -1550.0f, -900.0f, 0.0f, -850.0f, -500.0f, 60.0f },
        100
    });

    // 11. Cedar Grove Estates Road (Shoreside residential)
    m_streets.push_back({
        2003,
        "Cedar Grove Estates Road",
        STREET_STANDARD_ROAD,
        DISTRICT_CEDAR_GROVE,
        { -1200.0f, 250.0f, 0.0f, -650.0f, 700.0f, 120.0f },
        30
    });

    // 12. Pike Creek Industrial Way (Shoreside industrial)
    m_streets.push_back({
        2004,
        "Pike Creek Industrial Way",
        STREET_STANDARD_ROAD,
        DISTRICT_PIKE_CREEK,
        { -1250.0f, -180.0f, 0.0f, -820.0f, 180.0f, 80.0f },
        40
    });

    // 13. Fort Staunton Grand Boulevard (Construction & commercial corridor)
    m_streets.push_back({
        1008,
        "Fort Staunton Grand Boulevard",
        STREET_OPEN_AVENUE,
        DISTRICT_FORT_STAUNTON,
        { 50.0f, -200.0f, 0.0f, 450.0f, 150.0f, 120.0f },
        100
    });

    // 14. Liberty Campus University Walk
    m_streets.push_back({
        1009,
        "Liberty Campus University Walk",
        STREET_OPEN_AVENUE,
        DISTRICT_LIBERTY_CAMPUS,
        { 150.0f, 100.0f, 0.0f, 500.0f, 450.0f, 120.0f },
        100
    });

    // 15. Aspatria Stadium Boulevard
    m_streets.push_back({
        1010,
        "Aspatria Stadium Boulevard",
        STREET_OPEN_AVENUE,
        DISTRICT_ASPATRIA,
        { -250.0f, 100.0f, 0.0f, 150.0f, 650.0f, 120.0f },
        100
    });

    // 16. Rockford Carson Hospital Avenue
    m_streets.push_back({
        1011,
        "Rockford Hospital Avenue",
        STREET_OPEN_AVENUE,
        DISTRICT_ROCKFORD,
        { 100.0f, 400.0f, 0.0f, 450.0f, 750.0f, 120.0f },
        80
    });

    // 17. Newport Waterfront Boulevard
    m_streets.push_back({
        1012,
        "Newport Waterfront Boulevard",
        STREET_OPEN_AVENUE,
        DISTRICT_NEWPORT,
        { 300.0f, -900.0f, 0.0f, 550.0f, -200.0f, 120.0f },
        100
    });

    // 18. Hepburn Heights Plaza Road
    m_streets.push_back({
        2005,
        "Hepburn Heights Plaza Road",
        STREET_STANDARD_ROAD,
        DISTRICT_HEPBURN_HEIGHTS,
        { 750.0f, -600.0f, 0.0f, 1050.0f, -150.0f, 100.0f },
        60
    });

    // 19. Trenton Industrial Way
    m_streets.push_back({
        2006,
        "Trenton Industrial Way",
        STREET_STANDARD_ROAD,
        DISTRICT_TRENTON,
        { 1050.0f, -1200.0f, 0.0f, 1350.0f, -900.0f, 70.0f },
        55
    });

    // 20. Callahan Point Approach
    m_streets.push_back({
        2007,
        "Callahan Point Approach",
        STREET_STANDARD_ROAD,
        DISTRICT_CALLAHAN_POINT,
        { 650.0f, -1100.0f, 0.0f, 920.0f, -850.0f, 80.0f },
        50
    });

    // 21. Atlantic Quays Dock Road
    m_streets.push_back({
        2008,
        "Atlantic Quays Dock Road",
        STREET_STANDARD_ROAD,
        DISTRICT_ATLANTIC_QUAYS,
        { 780.0f, -1350.0f, 0.0f, 1100.0f, -1100.0f, 60.0f },
        45
    });

    // 22. Portland View Avenue
    m_streets.push_back({
        2009,
        "Portland View Avenue",
        STREET_STANDARD_ROAD,
        DISTRICT_PORTLAND_VIEW,
        { 1050.0f, -450.0f, 0.0f, 1350.0f, -100.0f, 100.0f },
        55
    });

    // 23. Wichita Gardens Drive
    m_streets.push_back({
        2010,
        "Wichita Gardens Drive",
        STREET_STANDARD_ROAD,
        DISTRICT_WICHITA_GARDENS,
        { -800.0f, -200.0f, 0.0f, -450.0f, 250.0f, 120.0f },
        50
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

uint32_t SpatialDistrictManager::CalculateDynamicStreetLoad(const StreetCorridor* street, SchedulePhase phase, bool isWeekend,
                                                            const LibertyLifeConfig* cfg) const {
    if (cfg && !cfg->dynamicStreetDensity) {
        return cfg->standardRoadTargetLoad;
    }

    if (!street) {
        return cfg ? cfg->standardRoadTargetLoad : 30; // Default generic street load
    }

    uint32_t baseLoad = street->targetLoad;
    if (cfg) {
        if (street->openness == STREET_OPEN_AVENUE || street->openness == STREET_POPULAR_PLAZA) {
            baseLoad = cfg->popularStreetTargetLoad;
        } else if (street->openness == STREET_STANDARD_ROAD) {
            baseLoad = cfg->standardRoadTargetLoad;
        } else if (street->openness == STREET_SECLUDED_ALLEY) {
            baseLoad = cfg->secludedAlleyTargetLoad;
        }
    }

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
            // Corporate/Commercial plazas: peak daytime, lunch & dinner (100 people)
            if (phase == PHASE_COMMUTE_MORNING || phase == PHASE_WORK_MORNING ||
                phase == PHASE_LUNCHTIME_DRIFT || phase == PHASE_WORK_AFTERNOON ||
                phase == PHASE_EVENING_EGRESS || phase == PHASE_DINNER_DRIFT) {
                return baseLoad; // 100 people
            }
            if (isWeekend) {
                return static_cast<uint32_t>(baseLoad * 0.5f); // 50 people on weekends
            }
            return static_cast<uint32_t>(baseLoad * 0.35f); // 35 people night
        } else if (street->parentDistrict == DISTRICT_CHINATOWN) {
            // Chinatown open plaza: packed during lunch, afternoon, dinner & evening (100 people)
            if (phase == PHASE_LUNCHTIME_DRIFT || phase == PHASE_WORK_AFTERNOON ||
                phase == PHASE_DINNER_DRIFT || phase == PHASE_EVENING_LEISURE) {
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
        } else if (street->parentDistrict == DISTRICT_BELLEVILLE_PARK) {
            if (phase == PHASE_NIGHT_QUIET) {
                return static_cast<uint32_t>(baseLoad * 0.2f);
            }
            return baseLoad;
        } else if (street->parentDistrict == DISTRICT_FRANCIS_AIRPORT) {
            if (phase == PHASE_NIGHT_QUIET) {
                return static_cast<uint32_t>(baseLoad * 0.35f);
            }
            return baseLoad;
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
        if (rngSeed % 10 == 9) return ARCHETYPE_MAFIA_MOB; // 10% cap so hostile zones stay enterable
        return (rngSeed % 2 == 0) ? ARCHETYPE_CIVILIAN_MALE : ARCHETYPE_CIVILIAN_FEMALE;

    case DISTRICT_HEPBURN_HEIGHTS:
        if (phase >= PHASE_EVENING_LEISURE) {
            return (rngSeed % 10 == 9) ? ARCHETYPE_DIABLO_GANG :
                   (rngSeed % 2 == 0)  ? ARCHETYPE_NIGHTCLUBBER : ARCHETYPE_CIVILIAN_FEMALE;
        }
        if (rngSeed % 10 == 9) return ARCHETYPE_DIABLO_GANG;
        return (rngSeed % 2 == 0) ? ARCHETYPE_CIVILIAN_FEMALE : ARCHETYPE_CIVILIAN_MALE;

    case DISTRICT_CHINATOWN:
        if (phase == PHASE_LUNCHTIME_DRIFT) {
            return (rngSeed % 10 == 9) ? ARCHETYPE_TRIAD_GANG :
                   (rngSeed % 3 == 0)  ? ARCHETYPE_DINER_VENDOR : ARCHETYPE_CIVILIAN_MALE;
        }
        if (rngSeed % 10 == 9) return ARCHETYPE_TRIAD_GANG;
        return (rngSeed % 2 == 0) ? ARCHETYPE_CIVILIAN_MALE : ARCHETYPE_CIVILIAN_FEMALE;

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
        return (rngSeed % 10 == 9) ? ARCHETYPE_YAKUZA : ARCHETYPE_CORPORATE_SUIT; // 10% Yakuza, 90% Suits

    case DISTRICT_TRENTON:
    case DISTRICT_CALLAHAN_POINT:
    case DISTRICT_ATLANTIC_QUAYS:
    case DISTRICT_PIKE_CREEK:
        if (phase == PHASE_COMMUTE_MORNING || phase == PHASE_WORK_MORNING || phase == PHASE_WORK_AFTERNOON) {
            return (rngSeed % 10 < 7) ? ARCHETYPE_DOCKWORKER : ARCHETYPE_CIVILIAN_MALE;
        }
        return ARCHETYPE_CIVILIAN_MALE;

    case DISTRICT_NEWPORT:
    case DISTRICT_FORT_STAUNTON:
    case DISTRICT_LIBERTY_CAMPUS:
    case DISTRICT_ROCKFORD:
        return (rngSeed % 3 == 0) ? ARCHETYPE_CORPORATE_SUIT :
               (rngSeed % 3 == 1) ? ARCHETYPE_CIVILIAN_FEMALE : ARCHETYPE_CIVILIAN_MALE;

    case DISTRICT_BELLEVILLE_PARK:
    case DISTRICT_ASPATRIA:
    case DISTRICT_FRANCIS_AIRPORT:
        return (rngSeed % 3 == 0) ? ARCHETYPE_TOURIST :
               (rngSeed % 3 == 1) ? ARCHETYPE_CIVILIAN_FEMALE : ARCHETYPE_CIVILIAN_MALE;

    case DISTRICT_PORTLAND_VIEW:
    case DISTRICT_CEDAR_GROVE:
    case DISTRICT_WICHITA_GARDENS:
    case DISTRICT_SHORESIDE_VALE:
        return (rngSeed % 2 == 0) ? ARCHETYPE_CIVILIAN_MALE : ARCHETYPE_CIVILIAN_FEMALE;

    default:
        return static_cast<uint8_t>(rngSeed % ARCHETYPE_COUNT);
    }
}

void SpatialDistrictManager::InitializeCrosswalkGates() {
    m_crosswalkGates.clear();
    // Major Liberty City zebra-crossing / intersection gates exempt from road-bed curb clamp
    m_crosswalkGates.push_back({ 875.0f, -475.0f, 10.0f, 925.0f, -435.0f, 30.0f, DISTRICT_RED_LIGHT_ZONE, DISTRICT_TYPE_RED_LIGHT, "Red Light Crossing", 0 });
    m_crosswalkGates.push_back({ 930.0f, -720.0f, 10.0f, 975.0f, -675.0f, 30.0f, DISTRICT_CHINATOWN, DISTRICT_TYPE_COMMERCIAL, "Chinatown Market Crossing", 0 });
    m_crosswalkGates.push_back({ 1225.0f, -825.0f, 5.0f, 1275.0f, -775.0f, 30.0f, DISTRICT_PORTLAND_HARBOR, DISTRICT_TYPE_INDUSTRIAL, "Portland Harbor Gate", 0 });
    m_crosswalkGates.push_back({ 85.0f, -420.0f, 15.0f, 130.0f, -380.0f, 40.0f, DISTRICT_BEDFORD_POINT, DISTRICT_TYPE_COMMERCIAL, "Bedford Point Crossing", 0 });
    m_crosswalkGates.push_back({ 230.0f, -1220.0f, 15.0f, 275.0f, -1175.0f, 40.0f, DISTRICT_TORRINGTON, DISTRICT_TYPE_COMMERCIAL, "Torrington Plaza Crossing", 0 });
    m_crosswalkGates.push_back({ -1200.0f, -705.0f, 5.0f, -1155.0f, -655.0f, 30.0f, DISTRICT_FRANCIS_AIRPORT, DISTRICT_TYPE_COMMERCIAL, "Airport Terminal Crossing", 0 });
}

void SpatialDistrictManager::AddCrosswalkGate(const AABB3D& gate) {
    m_crosswalkGates.push_back(gate);
}

bool SpatialDistrictManager::IsPointInCrosswalkGate(float x, float y, float z) const {
    for (const auto& gate : m_crosswalkGates) {
        if (gate.Contains(x, y, z)) {
            return true;
        }
    }
    return false;
}

bool SpatialDistrictManager::ProjectCurbSafeVelocity(
    float posX, float posY,
    float velX, float velY,
    float roadX, float roadY,
    float sidewalkX, float sidewalkY,
    bool inCrosswalkGate,
    float& outVelX, float& outVelY)
{
    outVelX = velX;
    outVelY = velY;

    if (inCrosswalkGate) {
        return false; // Exempt inside zebra-crossing gate
    }

    const float dxR = roadX - posX;
    const float dyR = roadY - posY;
    const float distRoadSq = dxR * dxR + dyR * dyR;

    const float dxS = sidewalkX - posX;
    const float dyS = sidewalkY - posY;
    const float distSidewalkSq = dxS * dxS + dyS * dyS;

    // Road nodes sit at the road center (up to 14-18m from curb on 4-lane boulevards); clamp when within 18m of road center
    // and either off the sidewalk center (>= 1.2m from sidewalk node) or already closer to road.
    if (distRoadSq > 324.0f || distRoadSq < 0.0001f) {
        return false;
    }
    if (distSidewalkSq < 1.44f && distRoadSq > distSidewalkSq) {
        return false;
    }

    const float invLen = 1.0f / std::sqrt(distRoadSq);
    const float nx = dxR * invLen; // Unit vector pointing into the road
    const float ny = dyR * invLen;
    const float velTowardRoad = velX * nx + velY * ny;

    // Hard recovery: if ped is already closer to road center than sidewalk, steer straight back to sidewalk regardless of heading
    if (distRoadSq < distSidewalkSq && distSidewalkSq > 0.001f) {
        const float origSpeed = std::sqrt(velX * velX + velY * velY);
        const float invS = 1.0f / std::sqrt(distSidewalkSq);
        const float pushSpeed = (origSpeed > 0.04f) ? origSpeed : 0.06f;
        outVelX = (dxS * invS) * pushSpeed;
        outVelY = (dyS * invS) * pushSpeed;
        return true;
    }

    if (velTowardRoad > 0.0f) {
        const float origSpeedSq = velX * velX + velY * velY;
        // Project out the roadward normal component so the ped slides cleanly along the curb
        outVelX = velX - velTowardRoad * nx;
        outVelY = velY - velTowardRoad * ny;

        // If ped was walking nearly straight into the curb (< 50% speed left along tangent), maintain smooth sidewalk glide
        const float projSpeedSq = outVelX * outVelX + outVelY * outVelY;
        if (origSpeedSq > 0.0001f && projSpeedSq > 0.00001f && projSpeedSq < (origSpeedSq * 0.25f)) {
            const float scale = (std::sqrt(origSpeedSq) * 0.75f) / std::sqrt(projSpeedSq);
            outVelX *= scale;
            outVelY *= scale;
        }
        return true;
    }

    return false;
}
