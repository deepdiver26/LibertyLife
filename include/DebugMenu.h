#pragma once

#include <cstdint>
#include <string>

enum class DebugCommand : uint8_t {
    NONE = 0,
    TIME_08_RUSH,
    TIME_12_LUNCH,
    TIME_18_EGRESS,
    TIME_22_NIGHT,
    TIME_PLUS_1H,
    WEATHER_SUNNY,
    WEATHER_CLOUDY,
    WEATHER_RAINY,
    WEATHER_FOGGY,
    TRIGGER_LOTTERY,
    TRIGGER_SURGE,
    SPAWN_3D_BUS,
    TOGGLE_F9_HUD
};

class DebugMenu {
public:
    static DebugMenu& Instance();

    void Start() {}
    void Stop() {}
    void PollToggleKey(); // F10 toggle, Up/Down navigate, Enter execute
    void ToggleVisible();
    bool IsVisible() const { return m_visible; }

    void SetStatusText(const std::string&) {}
    std::string GetInGameHudLine() const;
    DebugCommand PopPendingCommand();

private:
    DebugMenu() = default;
    ~DebugMenu() = default;

    bool m_visible = false;
    bool m_prevF10Down = false;
    bool m_prevUpDown = false;
    bool m_prevDownDown = false;
    bool m_prevEnterDown = false;
    int  m_selectedIndex = 0;
    DebugCommand m_pendingCmd = DebugCommand::NONE;
};
