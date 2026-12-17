#pragma once

#include <windows.h>
#include <atomic>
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

    void Start();
    void Stop();
    void PollToggleKey(); // F10 edge-triggered toggle
    void ToggleVisible();
    bool IsVisible() const { return m_visible.load(); }

    void SetStatusText(const std::string& text);
    DebugCommand PopPendingCommand();

private:
    DebugMenu() = default;
    ~DebugMenu();

    static DWORD WINAPI UiThreadProc(LPVOID param);
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    void CreateControls(HWND hwnd);

    std::atomic<bool> m_running{ false };
    std::atomic<bool> m_visible{ false };
    std::atomic<int>  m_pendingCmd{ 0 };
    bool m_prevF10Down = false;

    HANDLE m_uiThread = nullptr;
    HWND m_hwnd = nullptr;
    HWND m_statusLabel = nullptr;
    HBRUSH m_bgBrush = nullptr;
};
