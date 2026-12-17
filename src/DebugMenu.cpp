#include "../include/DebugMenu.h"
#include <cstring>

namespace {
    constexpr int ID_BTN_T08    = 101;
    constexpr int ID_BTN_T12    = 102;
    constexpr int ID_BTN_T18    = 103;
    constexpr int ID_BTN_T22    = 104;
    constexpr int ID_BTN_TPLUS1 = 105;

    constexpr int ID_BTN_WSUN   = 201;
    constexpr int ID_BTN_WCLD   = 202;
    constexpr int ID_BTN_WRAIN  = 203;
    constexpr int ID_BTN_WFOG   = 204;

    constexpr int ID_BTN_LOTT   = 301;
    constexpr int ID_BTN_SURGE  = 302;
    constexpr int ID_BTN_BUS    = 303;
    constexpr int ID_BTN_HUD    = 304;

    constexpr UINT WM_APP_SET_STATUS = WM_APP + 1;
}

DebugMenu& DebugMenu::Instance() {
    static DebugMenu s_inst;
    return s_inst;
}

DebugMenu::~DebugMenu() {
    Stop();
}

void DebugMenu::Start() {
    if (m_running.exchange(true)) return;
    m_uiThread = CreateThread(nullptr, 0, UiThreadProc, this, 0, nullptr);
}

void DebugMenu::Stop() {
    if (!m_running.exchange(false)) return;
    if (m_hwnd) {
        PostMessageW(m_hwnd, WM_CLOSE, 0, 0);
    }
    if (m_uiThread) {
        WaitForSingleObject(m_uiThread, 1500);
        CloseHandle(m_uiThread);
        m_uiThread = nullptr;
    }
}

void DebugMenu::PollToggleKey() {
    bool isDown = (GetAsyncKeyState(VK_F10) & 0x8000) != 0;
    if (isDown && !m_prevF10Down) {
        ToggleVisible();
    }
    m_prevF10Down = isDown;
}

void DebugMenu::ToggleVisible() {
    bool next = !m_visible.load();
    m_visible.store(next);
    if (m_hwnd) {
        ShowWindowAsync(m_hwnd, next ? SW_SHOW : SW_HIDE);
        if (next) {
            SetWindowPos(m_hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        }
    }
}

void DebugMenu::SetStatusText(const std::string& text) {
    if (!m_hwnd || !m_visible.load()) return;
    char* copy = new char[text.size() + 1];
    std::memcpy(copy, text.c_str(), text.size() + 1);
    if (!PostMessageA(m_hwnd, WM_APP_SET_STATUS, 0, reinterpret_cast<LPARAM>(copy))) {
        delete[] copy;
    }
}

DebugCommand DebugMenu::PopPendingCommand() {
    int cmd = m_pendingCmd.exchange(0);
    return static_cast<DebugCommand>(cmd);
}

void DebugMenu::CreateControls(HWND hwnd) {
    HFONT hFont = static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
    auto addLabel = [&](const wchar_t* txt, int x, int y, int w, int h) {
        HWND lbl = CreateWindowW(L"STATIC", txt, WS_CHILD | WS_VISIBLE, x, y, w, h, hwnd, nullptr, nullptr, nullptr);
        SendMessageW(lbl, WM_SETFONT, reinterpret_cast<WPARAM>(hFont), TRUE);
        return lbl;
    };
    auto addBtn = [&](const wchar_t* txt, int id, int x, int y, int w, int h) {
        HWND btn = CreateWindowW(L"BUTTON", txt, WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                 x, y, w, h, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), nullptr, nullptr);
        SendMessageW(btn, WM_SETFONT, reinterpret_cast<WPARAM>(hFont), TRUE);
        return btn;
    };

    addLabel(L"In-Game Time (CClock):", 12, 10, 200, 18);
    addBtn(L"08:00 Rush",   ID_BTN_T08,    12, 30, 82, 26);
    addBtn(L"12:30 Lunch",  ID_BTN_T12,   100, 30, 82, 26);
    addBtn(L"18:00 Egress", ID_BTN_T18,   188, 30, 86, 26);
    addBtn(L"22:00 Night",  ID_BTN_T22,   280, 30, 82, 26);
    addBtn(L"+1 Hour",      ID_BTN_TPLUS1,368, 30, 68, 26);

    addLabel(L"Weather Override (Density & Speed):", 12, 66, 260, 18);
    addBtn(L"Sunny (1.0x)",  ID_BTN_WSUN,  12, 86, 98, 26);
    addBtn(L"Cloudy (1.0x)", ID_BTN_WCLD, 116, 86, 98, 26);
    addBtn(L"Rainy (0.5x)",  ID_BTN_WRAIN,220, 86, 104, 26);
    addBtn(L"Foggy (0.75x)", ID_BTN_WFOG, 330, 86, 106, 26);

    addLabel(L"LibertyLife Simulation Controls:", 12, 122, 260, 18);
    addBtn(L"Lottery Tick",   ID_BTN_LOTT,  12, 142, 98, 28);
    addBtn(L"Commuter Surge", ID_BTN_SURGE,116, 142, 108, 28);
    addBtn(L"Spawn 3D Bus",   ID_BTN_BUS,  230, 142, 100, 28);
    addBtn(L"Toggle F9 HUD",  ID_BTN_HUD,  336, 142, 100, 28);

    m_statusLabel = addLabel(L"Press F10 to hide/show | Waiting for live tick...", 12, 182, 424, 54);
}

LRESULT CALLBACK DebugMenu::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    auto* self = reinterpret_cast<DebugMenu*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
    case WM_CREATE: {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = reinterpret_cast<DebugMenu*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        if (self) self->CreateControls(hwnd);
        return 0;
    }
    case WM_CTLCOLORSTATIC: {
        HDC hdc = reinterpret_cast<HDC>(wParam);
        SetTextColor(hdc, RGB(230, 235, 245));
        SetBkColor(hdc, RGB(26, 29, 36));
        return reinterpret_cast<LRESULT>(self ? self->m_bgBrush : GetStockObject(DKGRAY_BRUSH));
    }
    case WM_COMMAND: {
        if (!self) break;
        int id = LOWORD(wParam);
        DebugCommand cmd = DebugCommand::NONE;
        switch (id) {
            case ID_BTN_T08:    cmd = DebugCommand::TIME_08_RUSH; break;
            case ID_BTN_T12:    cmd = DebugCommand::TIME_12_LUNCH; break;
            case ID_BTN_T18:    cmd = DebugCommand::TIME_18_EGRESS; break;
            case ID_BTN_T22:    cmd = DebugCommand::TIME_22_NIGHT; break;
            case ID_BTN_TPLUS1: cmd = DebugCommand::TIME_PLUS_1H; break;
            case ID_BTN_WSUN:   cmd = DebugCommand::WEATHER_SUNNY; break;
            case ID_BTN_WCLD:   cmd = DebugCommand::WEATHER_CLOUDY; break;
            case ID_BTN_WRAIN:  cmd = DebugCommand::WEATHER_RAINY; break;
            case ID_BTN_WFOG:   cmd = DebugCommand::WEATHER_FOGGY; break;
            case ID_BTN_LOTT:   cmd = DebugCommand::TRIGGER_LOTTERY; break;
            case ID_BTN_SURGE:  cmd = DebugCommand::TRIGGER_SURGE; break;
            case ID_BTN_BUS:    cmd = DebugCommand::SPAWN_3D_BUS; break;
            case ID_BTN_HUD:    cmd = DebugCommand::TOGGLE_F9_HUD; break;
            default: break;
        }
        if (cmd != DebugCommand::NONE) {
            self->m_pendingCmd.store(static_cast<int>(cmd));
        }
        return 0;
    }
    case WM_APP_SET_STATUS: {
        char* txt = reinterpret_cast<char*>(lParam);
        if (txt) {
            if (self && self->m_statusLabel) {
                SetWindowTextA(self->m_statusLabel, txt);
            }
            delete[] txt;
        }
        return 0;
    }
    case WM_CLOSE:
        if (self && self->m_running.load()) {
            self->m_visible.store(false);
            ShowWindow(hwnd, SW_HIDE);
            return 0;
        }
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    default:
        break;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

DWORD WINAPI DebugMenu::UiThreadProc(LPVOID param) {
    auto* self = static_cast<DebugMenu*>(param);
    self->m_bgBrush = CreateSolidBrush(RGB(26, 29, 36));

    WNDCLASSW wc{};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"LibertyLifeDebugMenuWnd";
    wc.hbrBackground = self->m_bgBrush;
    wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    RegisterClassW(&wc);

    self->m_hwnd = CreateWindowExW(
        WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
        wc.lpszClassName,
        L"LibertyLife Debug Menu (F10)",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU,
        40, 40, 460, 275,
        nullptr, nullptr, wc.hInstance, self
    );

    MSG msg{};
    while (self->m_running.load() && GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    if (self->m_bgBrush) {
        DeleteObject(self->m_bgBrush);
        self->m_bgBrush = nullptr;
    }
    self->m_hwnd = nullptr;
    return 0;
}
