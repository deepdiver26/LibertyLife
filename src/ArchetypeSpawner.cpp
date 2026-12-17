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

int32_t ArchetypeSpawner::ResolveScheduledModel(const GhostPedestrian16& ghost, DistrictID district, SchedulePhase phase, uint32_t seed) {
    // Verified GTA III default.ide ped pools for street variety when seed > 0
    static constexpr int32_t kMaleCivPool[]   = { 7, 30, 31, 32, 33, 41, 42, 49, 50, 65, 67, 69, 70, 72, 79, 81 };
    static constexpr int32_t kFemaleCivPool[] = { 34, 35, 36, 37, 38, 43, 44, 51, 52, 62, 63, 64, 66, 68, 71, 76, 77, 78, 80, 82 };
    static constexpr int32_t kDockPool[]      = { 53, 54, 57, 58, 74, 75 };
    static constexpr int32_t kSuitMalePool[]  = { 59, 60, 61, 65, 81 };
    static constexpr int32_t kSuitFemPool[]   = { 62, 63, 64, 66, 36 };
    static constexpr int32_t kClubPool[]      = { 39, 40, 35, 36, 66, 82 };

    // Weekend nightlife override in Red Light / Hepburn Heights
    if (phase == PHASE_WEEKEND_LEISURE &&
        (district == DISTRICT_RED_LIGHT_ZONE || district == DISTRICT_HEPBURN_HEIGHTS)) {
        if (seed == 0) return GetGTA3ModelID(ARCHETYPE_NIGHTCLUBBER);
        return kClubPool[seed % (sizeof(kClubPool) / sizeof(kClubPool[0]))];
    }

    // Weekday corporate/industrial overrides
    if (district == DISTRICT_PORTLAND_HARBOR &&
        (phase == PHASE_COMMUTE_MORNING || phase == PHASE_WORK_MORNING || phase == PHASE_WORK_AFTERNOON)) {
        if (seed == 0) return GetGTA3ModelID(ARCHETYPE_DOCKWORKER);
        return kDockPool[seed % (sizeof(kDockPool) / sizeof(kDockPool[0]))];
    }

    if ((district == DISTRICT_TORRINGTON || district == DISTRICT_BEDFORD_POINT) &&
        (phase == PHASE_WORK_MORNING || phase == PHASE_WORK_AFTERNOON)) {
        if (seed == 0) return GetGTA3ModelID(ARCHETYPE_CORPORATE_SUIT);
        if (ghost.archetypeID == ARCHETYPE_CIVILIAN_FEMALE) {
            return kSuitFemPool[seed % (sizeof(kSuitFemPool) / sizeof(kSuitFemPool[0]))];
        }
        return kSuitMalePool[seed % (sizeof(kSuitMalePool) / sizeof(kSuitMalePool[0]))];
    }

    if (seed > 0) {
        if (ghost.archetypeID == ARCHETYPE_CIVILIAN_FEMALE) {
            return kFemaleCivPool[seed % (sizeof(kFemaleCivPool) / sizeof(kFemaleCivPool[0]))];
        }
        if (ghost.archetypeID == ARCHETYPE_CIVILIAN_MALE) {
            return kMaleCivPool[seed % (sizeof(kMaleCivPool) / sizeof(kMaleCivPool[0]))];
        }
    }

    return GetGTA3ModelID(ghost.archetypeID);
}
