#pragma once

#include <cstdint>
#include <string>
#include "Config.h"

class OverDriveClamping {
public:
    static constexpr uint32_t SAFE_FLOOR_MS = 100000;      // 100,000 ms (1 minute realtime)
    static constexpr uint32_t SAFE_DEFAULT_MS = 300000;    // 300,000 ms (5 minutes realtime)

    // Checks configuration against the safety floor.
    // Returns true if value was safe; false if clamped/safety tripped.
    // If unsafe, it immediately rewrites the .ini on disk and displays the Aero modal dialog.
    static bool EnforceSafetyFloor(const std::wstring& iniPath, LibertyLifeConfig& inOutConfig, bool headlessTestMode = false);

private:
    static void ShowHoldOffCowboyModal(uint32_t attemptedValueMs, uint32_t safeFloorMs);
};
