#include "../include/ArchetypeSpawner.h"

int32_t ArchetypeSpawner::GetGTA3ModelID(uint8_t archetypeID) {
    // Standard GTA III peds.ide model indices
    switch (archetypeID) {
    case ARCHETYPE_CIVILIAN_MALE:   return 30; // MALE01
    case ARCHETYPE_CIVILIAN_FEMALE: return 31; // FEMALE01
    case ARCHETYPE_DOCKWORKER:      return 48; // DOCKWRK
    case ARCHETYPE_CORPORATE_SUIT:  return 34; // B_MAN1
    case ARCHETYPE_MAFIA_MOB:       return 10; // GANG01 (Mafia)
    case ARCHETYPE_TRIAD_GANG:      return 12; // GANG03 (Triads)
    case ARCHETYPE_DIABLO_GANG:     return 14; // GANG05 (Diablos)
    case ARCHETYPE_YAKUZA:          return 16; // GANG07 (Yakuza)
    case ARCHETYPE_NIGHTCLUBBER:    return 43; // PROSTITUTE / Clubber
    case ARCHETYPE_DINER_VENDOR:    return 37; // SHOPKEEPER
    case ARCHETYPE_TOURIST:         return 32; // MALE02
    default:                        return 30;
    }
}

int32_t ArchetypeSpawner::ResolveScheduledModel(const GhostPedestrian16& ghost, DistrictID district, SchedulePhase phase) {
    // Weekend nightlife override in Red Light / Hepburn Heights
    if (phase == PHASE_WEEKEND_LEISURE &&
        (district == DISTRICT_RED_LIGHT_ZONE || district == DISTRICT_HEPBURN_HEIGHTS)) {
        return GetGTA3ModelID(ARCHETYPE_NIGHTCLUBBER);
    }

    // Weekday corporate/industrial overrides
    if (district == DISTRICT_PORTLAND_HARBOR &&
        (phase == PHASE_COMMUTE_MORNING || phase == PHASE_WORK_MORNING || phase == PHASE_WORK_AFTERNOON)) {
        return GetGTA3ModelID(ARCHETYPE_DOCKWORKER);
    }

    if ((district == DISTRICT_TORRINGTON || district == DISTRICT_BEDFORD_POINT) &&
        (phase == PHASE_WORK_MORNING || phase == PHASE_WORK_AFTERNOON)) {
        return GetGTA3ModelID(ARCHETYPE_CORPORATE_SUIT);
    }

    return GetGTA3ModelID(ghost.archetypeID);
}
