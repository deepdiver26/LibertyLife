#include "../include/ArchetypeSpawner.h"

int32_t ArchetypeSpawner::GetGTA3ModelID(uint8_t archetypeID) {
    // Verified GTA III data/default.ide model indices
    switch (archetypeID) {
    case ARCHETYPE_CIVILIAN_MALE:   return 30; // male02 (CIVMALE)
    case ARCHETYPE_CIVILIAN_FEMALE: return 34; // female01 (CIVFEMALE)
    case ARCHETYPE_DOCKWORKER:      return 53; // docker1 (CIVMALE)
    case ARCHETYPE_CORPORATE_SUIT:  return 59; // b_man1 (CIVMALE)
    case ARCHETYPE_MAFIA_MOB:       return 10; // gang01 (Mafia)
    case ARCHETYPE_TRIAD_GANG:      return 12; // gang03 (Triads)
    case ARCHETYPE_DIABLO_GANG:     return 14; // gang05 (Diablos)
    case ARCHETYPE_YAKUZA:          return 16; // gang07 (Yakuza)
    case ARCHETYPE_NIGHTCLUBBER:    return 39; // prostitute / clubber
    case ARCHETYPE_DINER_VENDOR:    return 76; // shopper1 (CIVFEMALE)
    case ARCHETYPE_TOURIST:         return 32; // fatmale01 (STAT_TOURIST)
    default:                        return 30;
    }
}

bool ArchetypeSpawner::IsFemaleModel(int32_t modelId) {
    return (modelId == 34 || modelId == 35 || modelId == 36 || modelId == 37 ||
            modelId == 38 || modelId == 39 || modelId == 40 || modelId == 43 ||
            modelId == 44 || modelId == 47 || modelId == 48 || modelId == 51 ||
            modelId == 52 || modelId == 56 || modelId == 62 || modelId == 63 ||
            modelId == 64 || modelId == 66 || modelId == 68 || modelId == 71 ||
            modelId == 73 || modelId == 76 || modelId == 77 || modelId == 78 ||
            modelId == 80 || modelId == 82);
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
