#pragma once

#include <cstdint>
#include <string>

struct TelemetrySnapshot {
    const char* districtName = "Liberty City";
    const char* streetName   = "Liberty City";
    uint32_t targetLoadTier  = 35;
    const char* dayName      = "Monday";
    const char* phaseName    = "Morning Commute";
    size_t activeGhostPeds   = 0;
    size_t totalGhostBytes   = 0;
    bool uncappedActive      = false;
};

class TelemetryHUD {
public:
    static TelemetryHUD& Instance();

    // Edge-triggered F9 toggle
    void PollToggleKey();
    bool IsVisible() const { return m_visible; }
    void SetVisible(bool visible) { m_visible = visible; }

    // Formats HUD string with Rockstar inline color tokens (~b~, ~w~, ~y~, ~g~, ~r~)
    // Designed for Events::drawHudEvent (2D pass) CFont rendering
    std::string FormatHudOverlay(const TelemetrySnapshot& snap) const;

private:
    TelemetryHUD() = default;
    bool m_visible = true;
    bool m_prevF9Down = false;
};
