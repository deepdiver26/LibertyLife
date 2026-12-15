#include "../include/Scheduler.h"

TemporalScheduler::TemporalScheduler()
    : m_secondAccumulator(0.0f)
    , m_elapsedRealMsAccumulator(0)
    , m_hour(8)
    , m_minute(0)
    , m_currentDayIndex(0)
    , m_totalInGameMinutes(480)
    , m_lastLotteryTimeMs(0)
{
}

void TemporalScheduler::Update(float deltaRealSeconds) {
    m_secondAccumulator += deltaRealSeconds;
    m_elapsedRealMsAccumulator += static_cast<uint32_t>(deltaRealSeconds * 1000.0f);

    // GTA III clock ratio: 1 real second = 1 in-game minute
    while (m_secondAccumulator >= 1.0f) {
        m_secondAccumulator -= 1.0f;
        m_minute++;
        m_totalInGameMinutes++;

        if (m_minute >= 60) {
            m_minute = 0;
            m_hour++;
            if (m_hour >= 24) {
                m_hour = 0;
                m_currentDayIndex++;
            }
        }
    }
}

void TemporalScheduler::SyncWithEngine(uint8_t hour, uint8_t minute, uint32_t dayIndex) {
    m_hour = hour % 24;
    m_minute = minute % 60;
    m_currentDayIndex = dayIndex;
    m_totalInGameMinutes = (m_currentDayIndex * 1440) + (m_hour * 60) + m_minute;
}

bool TemporalScheduler::IsWeekend() const {
    DayOfWeek day = GetDayOfWeek();
    // Friday night (after 22:00) through Sunday night
    if (day == DAY_SATURDAY || day == DAY_SUNDAY) return true;
    if (day == DAY_FRIDAY && m_hour >= 22) return true;
    return false;
}

SchedulePhase TemporalScheduler::GetCurrentPhase() const {
    if (IsWeekend()) {
        return PHASE_WEEKEND_LEISURE;
    }

    // Weekday phases
    uint16_t timeMinutes = m_hour * 60 + m_minute;

    if (timeMinutes >= 420 && timeMinutes < 570) {
        // 07:00 - 09:30 Morning commute
        return PHASE_COMMUTE_MORNING;
    } else if (timeMinutes >= 570 && timeMinutes < 720) {
        // 09:30 - 12:00 Morning shift work
        return PHASE_WORK_MORNING;
    } else if (timeMinutes >= 720 && timeMinutes < 810) {
        // 12:00 - 13:30 Lunchtime drift
        return PHASE_LUNCHTIME_DRIFT;
    } else if (timeMinutes >= 810 && timeMinutes < 1020) {
        // 13:30 - 17:00 Afternoon shift
        return PHASE_WORK_AFTERNOON;
    } else if (timeMinutes >= 1020 && timeMinutes < 1170) {
        // 17:00 - 19:30 Evening egress (~18:00 return home)
        return PHASE_EVENING_EGRESS;
    } else if (timeMinutes >= 1170 && timeMinutes < 1290) {
        // 19:30 - 21:30 Dinner drift (food & diner influx)
        return PHASE_DINNER_DRIFT;
    } else if (timeMinutes >= 1290 && timeMinutes < 1350) {
        // 21:30 - 22:30 Evening leisure
        return PHASE_EVENING_LEISURE;
    } else {
        // 22:30 - 07:00 Night quiet / nightlife
        return PHASE_NIGHT_QUIET;
    }
}

const char* TemporalScheduler::GetDayName() const {
    static const char* s_days[] = {
        "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday"
    };
    return s_days[GetDayOfWeek()];
}

const char* TemporalScheduler::GetPhaseName() const {
    static const char* s_phases[] = {
        "Morning Commute (07:00-09:30)",
        "Morning Shift Work (09:30-12:00)",
        "Lunchtime Drift (12:00-13:30)",
        "Afternoon Shift (13:30-17:00)",
        "Evening Egress (17:00-19:30)",
        "Dinner Drift (19:30-21:30)",
        "Evening Leisure (21:30-22:30)",
        "Night Quiet (22:30-07:00)",
        "Weekend Leisure & Nightlife (+300%)"
    };
    return s_phases[GetCurrentPhase()];
}

float TemporalScheduler::GetIndustrialDensityMultiplier() const {
    if (IsWeekend()) {
        return 0.05f; // Factory zones empty completely on weekends
    }
    SchedulePhase phase = GetCurrentPhase();
    if (phase == PHASE_COMMUTE_MORNING || phase == PHASE_WORK_MORNING || phase == PHASE_WORK_AFTERNOON) {
        return 2.5f; // Peak industrial workforce
    }
    if (phase == PHASE_EVENING_EGRESS) {
        return 1.8f;
    }
    return 0.2f;
}

float TemporalScheduler::GetLeisureDensityMultiplier() const {
    if (IsWeekend()) {
        return 3.0f; // Up to 300% over vanilla thresholds
    }
    SchedulePhase phase = GetCurrentPhase();
    if (phase == PHASE_EVENING_LEISURE || phase == PHASE_LUNCHTIME_DRIFT) {
        return 1.75f;
    }
    if (phase == PHASE_NIGHT_QUIET) {
        return 1.2f; // Red-light nightlife
    }
    return 0.8f;
}

float TemporalScheduler::GetCommercialDensityMultiplier() const {
    if (IsWeekend()) {
        return 0.6f;
    }
    SchedulePhase phase = GetCurrentPhase();
    if (phase == PHASE_LUNCHTIME_DRIFT || phase == PHASE_DINNER_DRIFT) {
        return 2.2f; // Crowded sidewalks around diners/shops
    }
    if (phase == PHASE_WORK_MORNING || phase == PHASE_WORK_AFTERNOON) {
        return 1.5f;
    }
    return 0.5f;
}

float TemporalScheduler::GetResidentialDensityMultiplier() const {
    SchedulePhase phase = GetCurrentPhase();
    if (phase == PHASE_COMMUTE_MORNING || phase == PHASE_EVENING_EGRESS) {
        return 2.0f; // Heavy pedestrian flow entering/leaving
    }
    if (phase == PHASE_NIGHT_QUIET) {
        return 0.4f;
    }
    return 1.0f;
}

bool TemporalScheduler::CheckLotteryTrigger(uint32_t configuredIntervalMs) {
    if (configuredIntervalMs < MINIMUM_SAFE_LOTTERY_MS) {
        configuredIntervalMs = MINIMUM_SAFE_LOTTERY_MS;
    }

    if (m_elapsedRealMsAccumulator - m_lastLotteryTimeMs >= configuredIntervalMs) {
        m_lastLotteryTimeMs = m_elapsedRealMsAccumulator;
        return true;
    }
    return false;
}
