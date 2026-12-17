#include "../include/DebugMenu.h"
#include <windows.h>
#include <sstream>

namespace {
    struct DebugItem {
        const char* label;
        DebugCommand cmd;
    };

    constexpr DebugItem kItems[] = {
        { "Time: 08:00 Rush",       DebugCommand::TIME_08_RUSH },
        { "Time: 12:30 Lunch",      DebugCommand::TIME_12_LUNCH },
        { "Time: 18:00 Egress",     DebugCommand::TIME_18_EGRESS },
        { "Time: 22:00 Night",      DebugCommand::TIME_22_NIGHT },
        { "Time: +1 Hour",          DebugCommand::TIME_PLUS_1H },
        { "Weather: Sunny (1.0x)",  DebugCommand::WEATHER_SUNNY },
        { "Weather: Cloudy (1.0x)", DebugCommand::WEATHER_CLOUDY },
        { "Weather: Rainy (0.5x)",  DebugCommand::WEATHER_RAINY },
        { "Weather: Foggy (0.75x)", DebugCommand::WEATHER_FOGGY },
        { "Sim: Lottery Tick",      DebugCommand::TRIGGER_LOTTERY },
        { "Sim: Commuter Surge",    DebugCommand::TRIGGER_SURGE },
        { "Sim: Spawn 3D Bus",      DebugCommand::SPAWN_3D_BUS }
    };
    constexpr int kItemCount = static_cast<int>(sizeof(kItems) / sizeof(kItems[0]));
}

DebugMenu& DebugMenu::Instance() {
    static DebugMenu s_inst;
    return s_inst;
}

void DebugMenu::ToggleVisible() {
    m_visible = !m_visible;
}

void DebugMenu::PollToggleKey() {
    bool f10 = (GetAsyncKeyState(VK_F10) & 0x8000) != 0;
    if (f10 && !m_prevF10Down) {
        ToggleVisible();
    }
    m_prevF10Down = f10;

    if (!m_visible) {
        m_prevUpDown = m_prevDownDown = m_prevEnterDown = false;
        return;
    }

    bool up = (GetAsyncKeyState(VK_UP) & 0x8000) != 0;
    bool down = (GetAsyncKeyState(VK_DOWN) & 0x8000) != 0;
    bool enter = (GetAsyncKeyState(VK_RETURN) & 0x8000) != 0;

    if (up && !m_prevUpDown) {
        m_selectedIndex = (m_selectedIndex - 1 + kItemCount) % kItemCount;
    }
    if (down && !m_prevDownDown) {
        m_selectedIndex = (m_selectedIndex + 1) % kItemCount;
    }
    if (enter && !m_prevEnterDown) {
        m_pendingCmd = kItems[m_selectedIndex].cmd;
    }

    m_prevUpDown = up;
    m_prevDownDown = down;
    m_prevEnterDown = enter;
}

DebugCommand DebugMenu::PopPendingCommand() {
    DebugCommand cmd = m_pendingCmd;
    m_pendingCmd = DebugCommand::NONE;
    return cmd;
}

std::string DebugMenu::GetInGameHudLine() const {
    if (!m_visible) return "";
    std::ostringstream oss;
    oss << "[F10 Debug " << (m_selectedIndex + 1) << "/" << kItemCount << "] "
        << kItems[m_selectedIndex].label
        << " | Up/Down: Select | Enter: Apply";
    return oss.str();
}
