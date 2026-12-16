#pragma once

#include <cstdint>
#include <vector>
#include "Config.h"
#include "GhostPedestrian.h"
#include "Scheduler.h"

enum DistrictID : uint8_t {
    DISTRICT_PORTLAND_HARBOR   = 0, // Industrial / docks
    DISTRICT_SAINT_MARKS       = 1, // Residential / Mafia
    DISTRICT_HEPBURN_HEIGHTS   = 2, // Red-light / Residential / Diablos
    DISTRICT_CHINATOWN         = 3, // Commercial / Triads
    DISTRICT_RED_LIGHT_ZONE    = 4, // Leisure / Adult entertainment
    DISTRICT_TORRINGTON        = 5, // Commercial / Corporate / Yakuza (Staunton)
    DISTRICT_BEDFORD_POINT     = 6, // Commercial / High density
    DISTRICT_SHORESIDE_VALE    = 7, // Residential / Suburban (broad fallback)
    DISTRICT_TRENTON           = 8, // Industrial / Sawmills & Docks (Portland)
    DISTRICT_CALLAHAN_POINT    = 9, // Industrial / Bridge approach (Portland)
    DISTRICT_ATLANTIC_QUAYS    = 10,// Industrial / South docks (Portland)
    DISTRICT_PORTLAND_VIEW     = 11,// Residential / Hospital & Park (Portland)
    DISTRICT_NEWPORT           = 12,// Commercial / Docks (Staunton)
    DISTRICT_FORT_STAUNTON     = 13,// Commercial / Construction (Staunton)
    DISTRICT_ASPATRIA          = 14,// Leisure / Liberty Memorial Stadium (Staunton)
    DISTRICT_LIBERTY_CAMPUS    = 15,// Commercial / University (Staunton)
    DISTRICT_BELLEVILLE_PARK   = 16,// Leisure / Central Park (Staunton)
    DISTRICT_ROCKFORD          = 17,// Commercial / Hospital (Staunton)
    DISTRICT_CEDAR_GROVE       = 18,// Residential / Mansions (Shoreside)
    DISTRICT_PIKE_CREEK        = 19,// Industrial / Warehouses (Shoreside)
    DISTRICT_WICHITA_GARDENS   = 20,// Residential / Apartments (Shoreside)
    DISTRICT_FRANCIS_AIRPORT   = 21,// Commercial / International Airport (Shoreside)
    DISTRICT_UNKNOWN           = 255
};

enum DistrictType : uint8_t {
    DISTRICT_TYPE_RESIDENTIAL = 0,
    DISTRICT_TYPE_INDUSTRIAL  = 1,
    DISTRICT_TYPE_COMMERCIAL  = 2,
    DISTRICT_TYPE_LEISURE     = 3,
    DISTRICT_TYPE_RED_LIGHT   = 4
};

// Street & Public Space Openness Classification
enum StreetOpenness : uint8_t {
    STREET_OPEN_AVENUE   = 0, // Wide open boulevards / avenues (up to 100 people per street)
    STREET_POPULAR_PLAZA = 1, // Central squares, civic hubs, shopping plazas (up to 100 people per street)
    STREET_STANDARD_ROAD = 2, // Standard two-lane streets & residential avenues (25-45 people)
    STREET_SECLUDED_ALLEY= 3  // Tight backalleys & industrial lanes (5-15 people)
};

// 3D Axis-Aligned Bounding Box
struct AABB3D {
    float minX;
    float minY;
    float minZ;
    float maxX;
    float maxY;
    float maxZ;

    DistrictID districtId;
    DistrictType type;
    const char* name;
    uint32_t basePedCapacity;

    inline bool Contains(float x, float y, float z) const {
        return (x >= minX && x <= maxX &&
                y >= minY && y <= maxY &&
                z >= minZ && z <= maxZ);
    }

    inline bool Contains2D(float x, float y) const {
        return (x >= minX && x <= maxX &&
                y >= minY && y <= maxY);
    }
};

// Detailed Street / Corridor Volume for dynamic load scaling
struct StreetCorridor {
    uint32_t streetId;
    const char* name;
    StreetOpenness openness;
    DistrictID parentDistrict;
    AABB3D bounds;
    uint32_t targetLoad; // 100 for popular/open avenues, scaled for others
};

class SpatialDistrictManager {
public:
    SpatialDistrictManager();
    ~SpatialDistrictManager() = default;

    void InitializeDefaultDistricts();
    void InitializeStreetCorridors();

    const AABB3D* FindDistrictByPoint(float x, float y, float z) const;
    const AABB3D* FindDistrictByPoint2D(float x, float y) const;
    DistrictID GetDistrictID(float x, float y, float z) const;

    // Dynamic Street Load Evaluation
    const StreetCorridor* FindStreetByPoint(float x, float y, float z) const;
    uint32_t CalculateDynamicStreetLoad(const StreetCorridor* street, SchedulePhase phase, bool isWeekend,
                                        const LibertyLifeConfig* cfg = nullptr) const;

    // Crosswalk Gate Whitelist & Curb-Safe Road Block Zone
    void InitializeCrosswalkGates();
    void AddCrosswalkGate(const AABB3D& gate);
    bool IsPointInCrosswalkGate(float x, float y, float z) const;
    static bool ProjectCurbSafeVelocity(
        float posX, float posY,
        float velX, float velY,
        float roadX, float roadY,
        float sidewalkX, float sidewalkY,
        bool inCrosswalkGate,
        float& outVelX, float& outVelY
    );

    // Archetype selection based on AABB and schedule phase
    uint8_t SelectPedArchetype(DistrictID district, SchedulePhase phase, uint32_t rngSeed) const;

    const std::vector<AABB3D>& GetAllDistricts() const { return m_districts; }
    const std::vector<StreetCorridor>& GetAllStreets() const { return m_streets; }
    const std::vector<AABB3D>& GetCrosswalkGates() const { return m_crosswalkGates; }
    const std::vector<TransitNode>& GetDefaultWaypoints() const { return m_waypoints; }
    std::vector<TransitNode> GetWaypointsForIsland(IslandID island) const;

private:
    std::vector<AABB3D> m_districts;
    std::vector<StreetCorridor> m_streets;
    std::vector<AABB3D> m_crosswalkGates;
    std::vector<TransitNode> m_waypoints;
};
