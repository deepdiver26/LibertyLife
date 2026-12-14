#include "../include/TelemetryHUD.h"
#include <windows.h>
#include <sstream>

TelemetryHUD& TelemetryHUD::Instance() {
    static TelemetryHUD s_instance;
    return s_instance;
}

void TelemetryHUD::PollToggleKey() {
    bool isDown = (GetAsyncKeyState(VK_F9) & 0x8000) != 0;
    if (isDown && !m_prevF9Down) {
        m_visible = !m_visible;
    }
    m_prevF9Down = isDown;
}

std::string TelemetryHUD::FormatHudOverlay(const TelemetrySnapshot& snap) const {
    if (!m_visible) return "";

    const char* loadColor = (snap.targetLoadTier >= 100) ? "~g~" :
                            (snap.targetLoadTier >= 30)  ? "~y~" : "~w~";

    std::ostringstream oss;
    oss << "~b~LibertyLife ~w~| ~y~" << snap.dayName << " ~w~- " << snap.phaseName << "\n"
        << "~w~District: ~b~" << snap.districtName << " ~w~| Street: ~w~" << snap.streetName << "\n"
        << "~w~Load Tier: " << loadColor << snap.targetLoadTier << " peds/street"
        << " ~w~| Ghost Pool: ~b~" << snap.activeGhostPeds << " ~w~(" << (snap.totalGhostBytes / 1024) << " KB)\n"
        << "~w~OverDrive: " << (snap.uncappedActive ? "~r~UNCAPPED_ACTIVE" : "~g~SAFE_CLAMPED");
    return oss.str();
}
