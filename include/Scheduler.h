#pragma once

#include <cstdint>
#include <string>

// Day of week in Modulo-7 calendar
enum DayOfWeek : uint8_t {
    DAY_MONDAY    = 0,
    DAY_TUESDAY   = 1,
    DAY_WEDNESDAY = 2,
    DAY_THURSDAY  = 3,
    DAY_FRIDAY    = 4,
    DAY_SATURDAY  = 5,
    DAY_SUNDAY    = 6,
    DAY_COUNT     = 7
};

// Temporal Schedule Blocks
enum SchedulePhase : uint8_t {
    PHASE_COMMUTE_MORNING   = 0, // 07:00 - 09:30 (Weekday Commute)
    PHASE_WORK_MORNING      = 1, // 09:30 - 12:00 (On-site work)
    PHASE_LUNCHTIME_DRIFT   = 2, // 12:00 - 13:30 (Sidewalk diners & vendors)
    PHASE_WORK_AFTERNOON    = 3, // 13:30 - 17:00 (Industrial / Corporate shift)
    PHASE_EVENING_EGRESS    = 4, // 17:00 - 19:30 (Flow reverses home, ~18:00 peak)
    PHASE_DINNER_DRIFT      = 5, // 19:30 - 21:30 (Dinner influx at food/commercial hubs)
    PHASE_EVENING_LEISURE   = 6, // 21:30 - 22:30 (Neighborhood social / nightlife ramp)
    PHASE_NIGHT_QUIET       = 7, // 22:30 - 07:00 (Residential curfew / nightlife)
    PHASE_WEEKEND_LEISURE   = 8, // Friday night - Sunday: Promenades & red-light districts (+300%)
    PHASE_COUNT             = 9
};

// Scheduler constants
constexpr uint32_t DEFAULT_LOTTERY_INTERVAL_MS = 300000; // 5 minutes real-time = 5 in-game hours
constexpr uint32_t MINIMUM_SAFE_LOTTERY_MS     = 100000; // 100,000 ms safety floor

class TemporalScheduler {
public:
    TemporalScheduler();
    ~TemporalScheduler() = default;

    // Tick the clock with elapsed real time
    // 1 real second = 1 in-game minute (GTA III ratio)
    void Update(float deltaRealSeconds);

    // Manual time synchronization with GTA III engine memory addresses
    void SyncWithEngine(uint8_t hour, uint8_t minute, uint32_t dayIndex);

    // Getters
    DayOfWeek GetDayOfWeek() const { return static_cast<DayOfWeek>(m_currentDayIndex % 7); }
    bool IsWeekend() const;
    uint8_t GetHour() const { return m_hour; }
    uint8_t GetMinute() const { return m_minute; }
    uint32_t GetTotalInGameMinutes() const { return m_totalInGameMinutes; }
    SchedulePhase GetCurrentPhase() const;
    const char* GetDayName() const;
    const char* GetPhaseName() const;

    // Density and archetype distribution multipliers
    float GetIndustrialDensityMultiplier() const;
    float GetLeisureDensityMultiplier() const;
    float GetCommercialDensityMultiplier() const;
    float GetResidentialDensityMultiplier() const;

    // Lottery check: returns true every 300,000 ms (or configured interval)
    bool CheckLotteryTrigger(uint32_t configuredIntervalMs);

private:
    float m_secondAccumulator = 0.0f;
    uint32_t m_elapsedRealMsAccumulator = 0;
    uint8_t m_hour = 8;
    uint8_t m_minute = 0;
    uint32_t m_currentDayIndex = 0; // Starts on Monday (Day 0)
    uint32_t m_totalInGameMinutes = 480; // 8:00 AM on Day 0
    uint32_t m_lastLotteryTimeMs = 0;
};
