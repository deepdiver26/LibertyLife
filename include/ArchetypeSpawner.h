#pragma once

#include <cstdint>
#include "GhostPedestrian.h"
#include "AABBCorridor.h"
#include "Scheduler.h"

// Maps LibertyLife PedArchetype to GTA III ped model IDs (peds.ide)
class ArchetypeSpawner {
public:
    // Returns the GTA III model ID for a given scheduled archetype
    static int32_t GetGTA3ModelID(uint8_t archetypeID);
    static bool IsFemaleModel(int32_t modelId);

    // Resolves the scheduled model ID for a reconstituted GhostPedestrian16 (seed > 0 rotates varied pools)
    static int32_t ResolveScheduledModel(const GhostPedestrian16& ghost, DistrictID district, SchedulePhase phase, uint32_t seed = 0);
};
