#pragma once

#include <cstdint>
#include <vector>
#include <string>
#include <cmath>

#pragma pack(push, 1)
// Exactly 16 bytes per simulated off-screen citizen
struct GhostPedestrian16 {
    uint16_t currentX;          // Fixed-point compressed 2D world coordinate X (2 bytes)
    uint16_t currentY;          // Fixed-point compressed 2D world coordinate Y (2 bytes)
    uint16_t targetNodeID;      // Destination routing waypoint ID (2 bytes)
    uint8_t  archetypeID;       // Model identifier (e.g., Dockworker, Suit, Mob) (1 byte)
    uint8_t  schedulePhase;     // Active block within the Modulo-7 calendar (1 byte)
    uint32_t departureTime;     // Sim timestamp (seconds) when current stretch started (4 bytes)
    uint16_t transitFlags;      // Bitfield: [Walking | WaitingBus | Subway | ShiftComplete | WorkingClass] (2 bytes)
    uint16_t stretchTimeoutSec; // Predetermined per-stretch timeout z in seconds (2 bytes)
};
#pragma pack(pop)

static_assert(sizeof(GhostPedestrian16) == 16, "GhostPedestrian16 memory footprint must be exactly 16 bytes!");

// Transit bitfield flags
enum TransitFlags : uint16_t {
    TRANSIT_NONE           = 0,
    TRANSIT_WALKING        = 1 << 0,
    TRANSIT_WAITING_BUS    = 1 << 1,
    TRANSIT_SUBWAY         = 1 << 2,
    TRANSIT_SHIFT_COMPLETE = 1 << 3,
    TRANSIT_LEISURE        = 1 << 4,
    TRANSIT_RECONSTITUTED  = 1 << 5,
    TRANSIT_ACTIVE         = 1 << 6,
    TRANSIT_WORKING_CLASS  = 1 << 7  // 65% Working Class; unset = 35% Standby Class
};

// Pedestrian Archetypes matching GTA III models and districts
enum PedArchetype : uint8_t {
    ARCHETYPE_CIVILIAN_MALE   = 0,
    ARCHETYPE_CIVILIAN_FEMALE = 1,
    ARCHETYPE_DOCKWORKER      = 2,
    ARCHETYPE_CORPORATE_SUIT  = 3,
    ARCHETYPE_MAFIA_MOB       = 4,
    ARCHETYPE_TRIAD_GANG      = 5,
    ARCHETYPE_DIABLO_GANG     = 6,
    ARCHETYPE_YAKUZA          = 7,
    ARCHETYPE_NIGHTCLUBBER    = 8,
    ARCHETYPE_DINER_VENDOR    = 9,
    ARCHETYPE_TOURIST         = 10,
    ARCHETYPE_COUNT
};

// Fixed-point coordinate bounds for Liberty City map
constexpr float LC_COORD_MIN = -2048.0f;
constexpr float LC_COORD_MAX =  2048.0f;

inline uint16_t CompressCoord(float worldCoord, float minBound = LC_COORD_MIN, float maxBound = LC_COORD_MAX) {
    if (worldCoord < minBound) worldCoord = minBound;
    if (worldCoord > maxBound) worldCoord = maxBound;
    float norm = (worldCoord - minBound) / (maxBound - minBound);
    return static_cast<uint16_t>(norm * 65535.0f + 0.5f);
}

inline float DecompressCoord(uint16_t compressed, float minBound = LC_COORD_MIN, float maxBound = LC_COORD_MAX) {
    float norm = static_cast<float>(compressed) / 65535.0f;
    return minBound + norm * (maxBound - minBound);
}

// 2D waypoint node for transit networks
struct TransitNode {
    uint16_t id;
    float x;
    float y;
    float z;
    uint8_t districtId;
};

// Liberty City Island Partitioning
enum IslandID : uint8_t {
    ISLAND_PORTLAND  = 0, // Eastern island (X >= 600)
    ISLAND_STAUNTON  = 1, // Central island (-400 <= X < 600)
    ISLAND_SHORESIDE = 2  // Western island (X < -400)
};

inline IslandID DetectActiveIsland(float x, float /*y*/) {
    if (x >= 600.0f) return ISLAND_PORTLAND;
    if (x >= -400.0f) return ISLAND_STAUNTON;
    return ISLAND_SHORESIDE;
}

inline const char* GetIslandName(IslandID island) {
    switch (island) {
    case ISLAND_PORTLAND:  return "Portland";
    case ISLAND_STAUNTON:  return "Staunton Island";
    case ISLAND_SHORESIDE: return "Shoreside Vale";
    default:               return "Liberty City";
    }
}

// Per-stretch occupancy & timeout telemetry
struct StretchOccupancyStats {
    uint16_t targetNodeID = 0;
    uint8_t  districtId = 0;
    float    nodeX = 0.0f;
    float    nodeY = 0.0f;
    uint32_t totalPeds = 0;
    uint32_t count3D = 0;
    uint32_t count2D = 0;
    uint32_t workingCount = 0;
    uint32_t standbyCount = 0;
    uint16_t avgTimeoutSec = 0;
};

// +-30 degree whisker raycast counters
struct WhiskerRaycastStats {
    uint64_t totalFired = 0;
    uint64_t firedLastTick = 0;
    uint64_t leftWhiskerClear = 0;
    uint64_t rightWhiskerClear = 0;
    uint64_t bothBlockedYield = 0;
    uint64_t removePedCaptured = 0;
};

// Ghost Pedestrian Pool Manager with per-island budget & 95m/115m hysteresis
class GhostPedestrianPool {
public:
    static constexpr size_t MAX_GHOST_PEDS       = 4096;
    static constexpr size_t ISLAND_3D_BUDGET     = 200;   // Max visible 3D peds in 95m/115m bubble
    static constexpr size_t ISLAND_2D_BUDGET     = 600;   // Off-screen 2D tracked peds on active island
    static constexpr size_t ISLAND_TOTAL_BUDGET  = ISLAND_3D_BUDGET + ISLAND_2D_BUDGET; // 800 citizens
    static constexpr float RECONSTITUTION_RADIUS = 95.0f; // 2D -> 3D entry threshold (meters)
    static constexpr float DESPAWN_RADIUS        = 115.0f;// 3D -> 2D exit threshold (20m hysteresis)
    static constexpr float HUB_ENTRY_RADIUS      = 3.5f;  // Despawn cleanly into building hub (meters)

    static uint16_t CalculateStretchTimeoutSeconds(float stretchLengthMeters);

    GhostPedestrianPool();
    ~GhostPedestrianPool() = default;

    void InitializeDefaultCitizens(const std::vector<TransitNode>& nodes, size_t totalCitizens = ISLAND_TOTAL_BUDGET);
    size_t GetActiveCount() const;
    size_t GetReconstitutedCount() const;
    size_t GetTracked2DCount() const;
    size_t GetWorkingClassCount() const;
    size_t GetStandbyClassCount() const;
    uint32_t GetRecycledTimeoutCount() const { return m_recycledTimeoutCount; }
    uint32_t GetHubDespawnCount() const { return m_hubDespawnCount; }
    float    GetSimClockSeconds() const { return m_simClockSeconds; }

    GhostPedestrian16* GetPed(size_t index);
    const GhostPedestrian16* GetPed(size_t index) const;

    // Simulation tick for off-screen transit (including per-stretch timeout z watchdog)
    void UpdateVirtualTransit(float deltaRealSeconds, uint32_t currentInGameMinutes, const std::vector<TransitNode>& nodes);

    // 95m / 115m hysteresis bubble transitions
    size_t CheckReconstitution(float playerX, float playerY, uint32_t targetStreetLoad, std::vector<GhostPedestrian16>& outPedsToSpawn);
    size_t DeallocateBeyondHysteresis(float playerX, float playerY);
    bool DespawnAndStore(float worldX, float worldY, uint8_t archetype, uint8_t schedulePhase, uint16_t targetNode);

    // Dynamic crowd injection / spatial query
    size_t CountPedsInRadius(float centerX, float centerY, float radiusMeters) const;

    // Serialization & 2DPedDB persistence (harmless ~12.8 KB binary + human-readable CSV)
    size_t TotalMemoryBytes() const { return m_pool.size() * sizeof(GhostPedestrian16); }
    bool SaveToDB(const std::string& dbPath, IslandID island) const;
    bool LoadFromDB(const std::string& dbPath, IslandID expectedIsland);
    using AreaLookupFn = const char* (*)(float x, float y, void* userCtx);
    bool SaveToCSV(const std::string& csvPath, IslandID island, AreaLookupFn areaFn = nullptr, void* userCtx = nullptr) const;

    // Granular diagnostic telemetry for mega-log bug hunting
    void EvaluateWhiskerRaycasts(const std::vector<TransitNode>& nodes);
    const WhiskerRaycastStats& GetRaycastStats() const { return m_rayStats; }
    std::vector<StretchOccupancyStats> GetStretchBreakdown(const std::vector<TransitNode>& nodes) const;
    std::vector<std::string> DrainDebugEvents();

private:
    void PushDebugEvent(const std::string& evt);

    std::vector<GhostPedestrian16> m_pool;
    float m_simClockSeconds = 0.0f;
    uint32_t m_recycledTimeoutCount = 0;
    uint32_t m_hubDespawnCount = 0;
    size_t m_nextRecycleSlot = 0;
    WhiskerRaycastStats m_rayStats{};
    std::vector<std::string> m_debugEvents;
};
