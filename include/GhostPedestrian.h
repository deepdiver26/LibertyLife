#pragma once

#include <cstdint>
#include <vector>
#include <cmath>

#pragma pack(push, 1)
// Exactly 16 bytes per simulated off-screen citizen
struct GhostPedestrian16 {
    uint16_t currentX;          // Fixed-point compressed 2D world coordinate X (2 bytes)
    uint16_t currentY;          // Fixed-point compressed 2D world coordinate Y (2 bytes)
    uint16_t targetNodeID;      // Destination routing waypoint ID (2 bytes)
    uint8_t  archetypeID;       // Model identifier (e.g., Dockworker, Suit, Mob) (1 byte)
    uint8_t  schedulePhase;     // Active block within the Modulo-7 calendar (1 byte)
    uint32_t departureTime;     // In-game timestamp tracking journey start (4 bytes)
    uint16_t transitFlags;      // Bitfield: [Walking | WaitingBus | Subway | ShiftComplete] (2 bytes)
    uint16_t reservedPadding;   // Alignment padding to guarantee exact 16-byte footprint (2 bytes)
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

// Ghost Pedestrian Pool Manager with dynamic crowd support
class GhostPedestrianPool {
public:
    static constexpr size_t MAX_GHOST_PEDS = 4096;        // Expanded virtual citizen pool
    static constexpr float RECONSTITUTION_RADIUS = 85.0f; // Distance in meters to reconstitute full ped
    static constexpr float DESPAWN_RADIUS        = 110.0f;

    GhostPedestrianPool();
    ~GhostPedestrianPool() = default;

    void InitializeDefaultCitizens(const std::vector<TransitNode>& nodes, size_t totalCitizens = 1024);
    size_t GetActiveCount() const;
    GhostPedestrian16* GetPed(size_t index);
    const GhostPedestrian16* GetPed(size_t index) const;

    // Simulation tick for off-screen transit
    void UpdateVirtualTransit(float deltaRealSeconds, uint32_t currentInGameMinutes, const std::vector<TransitNode>& nodes);

    // Dynamic density reconstitution with target street load clamping
    size_t CheckReconstitution(float playerX, float playerY, uint32_t targetStreetLoad, std::vector<GhostPedestrian16>& outPedsToSpawn);
    bool DespawnAndStore(float worldX, float worldY, uint8_t archetype, uint8_t schedulePhase, uint16_t targetNode);

    // Dynamic crowd injection for popular streets (e.g. 100 people per open avenue)
    size_t CountPedsInRadius(float centerX, float centerY, float radiusMeters) const;

    // Serialization helper
    size_t TotalMemoryBytes() const { return m_pool.size() * sizeof(GhostPedestrian16); }

private:
    std::vector<GhostPedestrian16> m_pool;
};
