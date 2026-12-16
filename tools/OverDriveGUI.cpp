#include <windows.h>
#include <commdlg.h>
#include <shlobj.h>
#include <shellapi.h>
#include <string>
#include <sstream>
#include <fstream>
#include <filesystem>

#include "../include/Config.h"
#include "../include/OverDrive_Backup.h"
#include "../include/OverDrive_Waiver.h"

#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "comdlg32.lib")

namespace fs = std::filesystem;

namespace {
    enum ControlID : int {
        ID_EDIT_GTADIR = 101,
        ID_BTN_BROWSE  = 102,
        ID_EDIT_LOTT   = 103,
        ID_EDIT_3D     = 104,
        ID_EDIT_2D     = 105,
        ID_EDIT_POP    = 106,
        ID_EDIT_STD    = 107,
        ID_EDIT_ALLEY  = 108,
        ID_EDIT_MULT   = 109,
        ID_CHK_SAFE    = 110,
        ID_CHK_DYN     = 111,
        ID_CHK_DEBUG   = 112,
        ID_CHK_UNCAP   = 113,
        ID_BTN_PRESET_SAFE = 114,
        ID_BTN_PRESET_RUSH = 115,
        ID_BTN_PRESET_EXTR = 116,
        ID_BTN_SAVE    = 117,
        ID_BTN_LAA     = 118,
        ID_BTN_BACKUP  = 119,
        ID_BTN_LOGS    = 120,
        ID_BTN_LAUNCH  = 121,
        ID_LBL_STATUS  = 122,
        ID_EDIT_HANG   = 123
    };

    HWND g_hwndMain = nullptr;
    HFONT g_font = nullptr;
    LibertyLifeConfig g_cfg{};

    std::wstring GetControlText(int id) {
        HWND h = GetDlgItem(g_hwndMain, id);
        int len = GetWindowTextLengthW(h);
        std::wstring s(static_cast<size_t>(len) + 1, L'\0');
        GetWindowTextW(h, &s[0], len + 1);
        s.resize(static_cast<size_t>(len));
        return s;
    }

    void SetControlText(int id, const std::wstring& txt) {
        SetWindowTextW(GetDlgItem(g_hwndMain, id), txt.c_str());
    }

    void SetStatus(const std::wstring& msg) {
        SetControlText(ID_LBL_STATUS, msg);
    }

    std::wstring GetIniPath() {
        fs::path dir(GetControlText(ID_EDIT_GTADIR));
        return (dir / L"LibertyLife.ini").wstring();
    }

    void PopulateFieldsFromConfig(const LibertyLifeConfig& c) {
        SetControlText(ID_EDIT_LOTT,  std::to_wstring(c.cPedTurnLNPCLott));
        SetControlText(ID_EDIT_3D,    std::to_wstring(c.island3DBudget));
        SetControlText(ID_EDIT_2D,    std::to_wstring(c.island2DBudget));
        SetControlText(ID_EDIT_POP,   std::to_wstring(c.popularStreetTargetLoad));
        SetControlText(ID_EDIT_STD,   std::to_wstring(c.standardRoadTargetLoad));
        SetControlText(ID_EDIT_ALLEY, std::to_wstring(c.secludedAlleyTargetLoad));
        SetControlText(ID_EDIT_HANG,  std::to_wstring(c.hangTimeoutMs));

        wchar_t multBuf[32] = {};
        swprintf_s(multBuf, L"%.2f", c.pedDensityMultiplier);
        SetControlText(ID_EDIT_MULT, multBuf);

        SendMessageW(GetDlgItem(g_hwndMain, ID_CHK_SAFE),  BM_SETCHECK, c.overDriveSafeMode ? BST_CHECKED : BST_UNCHECKED, 0);
        SendMessageW(GetDlgItem(g_hwndMain, ID_CHK_DYN),   BM_SETCHECK, c.dynamicStreetDensity ? BST_CHECKED : BST_UNCHECKED, 0);
        SendMessageW(GetDlgItem(g_hwndMain, ID_CHK_DEBUG), BM_SETCHECK, c.verboseDebugLog ? BST_CHECKED : BST_UNCHECKED, 0);
        SendMessageW(GetDlgItem(g_hwndMain, ID_CHK_UNCAP), BM_SETCHECK, c.uncappedActive ? BST_CHECKED : BST_UNCHECKED, 0);
    }

    void ReadFieldsIntoConfig(LibertyLifeConfig& c) {
        auto readUInt = [](int id, uint32_t fallback) -> uint32_t {
            try { return static_cast<uint32_t>(std::stoul(GetControlText(id))); }
            catch (...) { return fallback; }
        };
        c.cPedTurnLNPCLott        = readUInt(ID_EDIT_LOTT, 300000);
        c.island3DBudget          = readUInt(ID_EDIT_3D, 200);
        c.island2DBudget          = readUInt(ID_EDIT_2D, 600);
        c.ghostPoolCapacity       = c.island3DBudget + c.island2DBudget;
        c.popularStreetTargetLoad = readUInt(ID_EDIT_POP, 100);
        c.standardRoadTargetLoad  = readUInt(ID_EDIT_STD, 35);
        c.secludedAlleyTargetLoad = readUInt(ID_EDIT_ALLEY, 10);
        c.hangTimeoutMs           = readUInt(ID_EDIT_HANG, 15000);
        try { c.pedDensityMultiplier = std::stof(GetControlText(ID_EDIT_MULT)); }
        catch (...) { c.pedDensityMultiplier = 1.0f; }

        c.overDriveSafeMode    = (SendMessageW(GetDlgItem(g_hwndMain, ID_CHK_SAFE),  BM_GETCHECK, 0, 0) == BST_CHECKED);
        c.dynamicStreetDensity = (SendMessageW(GetDlgItem(g_hwndMain, ID_CHK_DYN),   BM_GETCHECK, 0, 0) == BST_CHECKED);
        c.verboseDebugLog      = (SendMessageW(GetDlgItem(g_hwndMain, ID_CHK_DEBUG), BM_GETCHECK, 0, 0) == BST_CHECKED);
        c.uncappedActive       = (SendMessageW(GetDlgItem(g_hwndMain, ID_CHK_UNCAP), BM_GETCHECK, 0, 0) == BST_CHECKED);

        if (c.uncappedActive && !OverDriveWaiver::ValidateSessionKey(c.sessionKey)) {
            c.sessionKey = OverDriveWaiver::GenerateMachineSessionKey();
        }
    }

    void LoadFromSelectedDir() {
        std::wstring ini = GetIniPath();
        g_cfg = LibertyLifeConfig{};
        if (ConfigManager::LoadConfig(ini, g_cfg)) {
            SetStatus(L"Loaded: " + ini);
        } else {
            SetStatus(L"No LibertyLife.ini found — showing defaults (click Save to create).");
        }
        PopulateFieldsFromConfig(g_cfg);
    }

    void ApplyPreset(uint32_t lottMs, uint32_t d3, uint32_t d2, uint32_t pop, float mult, bool safe, bool uncap) {
        g_cfg.cPedTurnLNPCLott = lottMs;
        g_cfg.island3DBudget = d3;
        g_cfg.island2DBudget = d2;
        g_cfg.ghostPoolCapacity = d3 + d2;
        g_cfg.popularStreetTargetLoad = pop;
        g_cfg.pedDensityMultiplier = mult;
        g_cfg.overDriveSafeMode = safe;
        g_cfg.uncappedActive = uncap;
        if (uncap) {
            g_cfg.sessionKey = OverDriveWaiver::GenerateMachineSessionKey();
        }
        PopulateFieldsFromConfig(g_cfg);
    }

    void PatchGta3LAA() {
        fs::path exePath = fs::path(GetControlText(ID_EDIT_GTADIR)) / L"gta3.exe";
        if (!fs::exists(exePath)) {
            MessageBoxW(g_hwndMain, L"gta3.exe not found in selected folder.", L"OverDrive LAA Patcher", MB_ICONERROR);
            return;
        }
        std::error_code ec;
        auto fileSz = fs::file_size(exePath, ec);
        if (ec || fileSz < sizeof(IMAGE_DOS_HEADER) + sizeof(IMAGE_NT_HEADERS32)) {
            MessageBoxW(g_hwndMain, L"gta3.exe is too small or unreadable.", L"OverDrive LAA Patcher", MB_ICONERROR);
            return;
        }
        std::fstream f(exePath, std::ios::in | std::ios::out | std::ios::binary);
        if (!f.is_open()) {
            MessageBoxW(g_hwndMain, L"Could not open gta3.exe (close the game first).", L"OverDrive LAA Patcher", MB_ICONERROR);
            return;
        }
        IMAGE_DOS_HEADER dos{};
        f.read(reinterpret_cast<char*>(&dos), sizeof(dos));
        if (dos.e_magic != IMAGE_DOS_SIGNATURE ||
            dos.e_lfanew < static_cast<LONG>(sizeof(IMAGE_DOS_HEADER)) ||
            static_cast<uint64_t>(dos.e_lfanew) + sizeof(IMAGE_NT_HEADERS32) > fileSz) {
            MessageBoxW(g_hwndMain, L"Invalid or out-of-bounds PE header.", L"OverDrive LAA Patcher", MB_ICONERROR);
            return;
        }
        f.seekg(dos.e_lfanew, std::ios::beg);
        DWORD peSig = 0;
        IMAGE_FILE_HEADER fh{};
        f.read(reinterpret_cast<char*>(&peSig), sizeof(peSig));
        f.read(reinterpret_cast<char*>(&fh), sizeof(fh));
        if (peSig != IMAGE_NT_SIGNATURE) {
            MessageBoxW(g_hwndMain, L"Invalid PE signature.", L"OverDrive LAA Patcher", MB_ICONERROR);
            return;
        }
        if (fh.Characteristics & IMAGE_FILE_LARGE_ADDRESS_AWARE) {
            SetStatus(L"gta3.exe already has 4GB Large Address Aware enabled.");
            return;
        }
        fh.Characteristics |= IMAGE_FILE_LARGE_ADDRESS_AWARE;
        f.seekp(dos.e_lfanew + static_cast<std::streamoff>(sizeof(DWORD)), std::ios::beg);
        f.write(reinterpret_cast<const char*>(&fh), sizeof(fh));
        f.flush();
        SetStatus(L"Patched gta3.exe with 4GB Large Address Aware (0x0020)!");
    }

    std::wstring DetectInitialGtaDir() {
        wchar_t exeDir[MAX_PATH] = {};
        GetModuleFileNameW(nullptr, exeDir, MAX_PATH);
        fs::path p(exeDir);
        p = p.parent_path();
        if (fs::exists(p / L"gta3.exe")) return p.wstring();
        if (fs::exists(p.parent_path() / L"gta3.exe")) return p.parent_path().wstring();

        const wchar_t* commonPaths[] = {
            L"C:\\Program Files (x86)\\Steam\\steamapps\\common\\Grand Theft Auto 3",
            L"C:\\Program Files (x86)\\Rockstar Games\\GTAIII",
            L"C:\\Games\\GTA3"
        };
        for (const wchar_t* cand : commonPaths) {
            if (fs::exists(fs::path(cand) / L"gta3.exe")) return cand;
        }
        return p.wstring();
    }

    HWND AddLabel(const wchar_t* text, int x, int y, int w, int h, int id = 0) {
        HWND hwnd = CreateWindowW(L"STATIC", text, WS_CHILD | WS_VISIBLE, x, y, w, h, g_hwndMain,
                                  reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), nullptr, nullptr);
        SendMessageW(hwnd, WM_SETFONT, reinterpret_cast<WPARAM>(g_font), TRUE);
        return hwnd;
    }

    HWND AddEdit(int id, int x, int y, int w, int h) {
        HWND hwnd = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
                                    x, y, w, h, g_hwndMain, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), nullptr, nullptr);
        SendMessageW(hwnd, WM_SETFONT, reinterpret_cast<WPARAM>(g_font), TRUE);
        return hwnd;
    }

    HWND AddBtn(const wchar_t* text, int id, int x, int y, int w, int h) {
        HWND hwnd = CreateWindowW(L"BUTTON", text, WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                  x, y, w, h, g_hwndMain, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), nullptr, nullptr);
        SendMessageW(hwnd, WM_SETFONT, reinterpret_cast<WPARAM>(g_font), TRUE);
        return hwnd;
    }

    HWND AddCheck(const wchar_t* text, int id, int x, int y, int w, int h) {
        HWND hwnd = CreateWindowW(L"BUTTON", text, WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX,
                                  x, y, w, h, g_hwndMain, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), nullptr, nullptr);
        SendMessageW(hwnd, WM_SETFONT, reinterpret_cast<WPARAM>(g_font), TRUE);
        return hwnd;
    }

    LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
        switch (msg) {
        case WM_CREATE: {
            g_hwndMain = hwnd;
            g_font = CreateFontW(15, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                 OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                 DEFAULT_PITCH | FF_SWISS, L"Segoe UI");

            AddLabel(L"GTA III Folder:", 16, 16, 100, 22);
            AddEdit(ID_EDIT_GTADIR, 120, 14, 340, 24);
            AddBtn(L"Browse...", ID_BTN_BROWSE, 468, 13, 86, 26);

            AddLabel(L"Lottery / Turn Interval (ms):", 16, 54, 190, 20);
            AddEdit(ID_EDIT_LOTT, 210, 52, 90, 22);
            AddLabel(L"3D Bubble Budget (peds):", 318, 54, 160, 20);
            AddEdit(ID_EDIT_3D, 480, 52, 74, 22);

            AddLabel(L"2D Tracked Budget (peds):", 16, 84, 190, 20);
            AddEdit(ID_EDIT_2D, 210, 82, 90, 22);
            AddLabel(L"Open Avenue Target Load:", 318, 84, 160, 20);
            AddEdit(ID_EDIT_POP, 480, 82, 74, 22);

            AddLabel(L"Standard Road Target Load:", 16, 114, 190, 20);
            AddEdit(ID_EDIT_STD, 210, 112, 90, 22);
            AddLabel(L"Secluded Alley Load:", 318, 114, 160, 20);
            AddEdit(ID_EDIT_ALLEY, 480, 112, 74, 22);

            AddLabel(L"Ped Density Multiplier:", 16, 144, 190, 20);
            AddEdit(ID_EDIT_MULT, 210, 142, 90, 22);
            AddLabel(L"Hang Watchdog (ms):", 318, 144, 160, 20);
            AddEdit(ID_EDIT_HANG, 480, 142, 74, 22);

            AddCheck(L"OverDrive Safe Mode (100s clamp)", ID_CHK_SAFE, 16, 176, 240, 22);
            AddCheck(L"Dynamic Street Openness",          ID_CHK_DYN,  270, 176, 200, 22);
            AddCheck(L"Verbose 1GB Debug Log (DevBuild)", ID_CHK_DEBUG, 16, 202, 240, 22);
            AddCheck(L"EXTREME Uncapped Mode (Waiver)",   ID_CHK_UNCAP, 270, 202, 250, 22);

            AddBtn(L"Preset: Safe Default", ID_BTN_PRESET_SAFE, 16,  238, 168, 28);
            AddBtn(L"Preset: Rush Hour",    ID_BTN_PRESET_RUSH, 196, 238, 168, 28);
            AddBtn(L"Preset: EXTREME",      ID_BTN_PRESET_EXTR, 376, 238, 178, 28);

            AddBtn(L"Save LibertyLife.ini", ID_BTN_SAVE,   16,  278, 168, 32);
            AddBtn(L"Patch 4GB LAA",        ID_BTN_LAA,    196, 278, 112, 32);
            AddBtn(L"Verify Backup",        ID_BTN_BACKUP, 316, 278, 114, 32);
            AddBtn(L"Open Logs",            ID_BTN_LOGS,   438, 278, 116, 32);

            AddBtn(L"Launch GTA III",       ID_BTN_LAUNCH, 16,  320, 538, 34);
            AddLabel(L"Ready.", 16, 364, 538, 22, ID_LBL_STATUS);

            SetControlText(ID_EDIT_GTADIR, DetectInitialGtaDir());
            LoadFromSelectedDir();
            return 0;
        }
        case WM_COMMAND: {
            int id = LOWORD(wParam);
            if (id == ID_BTN_BROWSE) {
                BROWSEINFOW bi{};
                bi.hwndOwner = hwnd;
                bi.lpszTitle = L"Select your GTA III root folder";
                bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
                PIDLIST_ABSOLUTE pidl = SHBrowseForFolderW(&bi);
                if (pidl) {
                    wchar_t pathBuf[MAX_PATH] = {};
                    if (SHGetPathFromIDListW(pidl, pathBuf)) {
                        SetControlText(ID_EDIT_GTADIR, pathBuf);
                        LoadFromSelectedDir();
                    }
                    CoTaskMemFree(pidl);
                }
            } else if (id == ID_BTN_PRESET_SAFE) {
                ApplyPreset(300000, 200, 600, 100, 1.0f, true, false);
                SetStatus(L"Applied Safe Default preset (click Save LibertyLife.ini to apply).");
            } else if (id == ID_BTN_PRESET_RUSH) {
                ApplyPreset(150000, 200, 800, 140, 1.5f, true, false);
                SetStatus(L"Applied Rush Hour preset (click Save LibertyLife.ini to apply).");
            } else if (id == ID_BTN_PRESET_EXTR) {
                ApplyPreset(10000, 400, 1200, 200, 2.5f, false, true);
                SetStatus(L"Applied EXTREME Uncapped preset + Machine-Salted Waiver key!");
            } else if (id == ID_BTN_SAVE) {
                ReadFieldsIntoConfig(g_cfg);
                if (g_cfg.uncappedActive || !g_cfg.overDriveSafeMode) {
                    fs::path gtaDir(GetControlText(ID_EDIT_GTADIR));
                    fs::path backupDir = gtaDir / L"GTA3_OverDrive_Backup";
                    if (!OverDriveBackup::VerifyBackupIntegrity(backupDir.wstring(), gtaDir.wstring())) {
                        MessageBoxW(hwnd,
                                    L"EXTREME / Uncapped mode requires a verified GTA3_OverDrive_Backup/backup.manifest.\n"
                                    L"Run BackupTool.exe in your GTA III folder first, otherwise gta3.exe will refuse to boot uncapped.",
                                    L"OverDrive Backup Required", MB_OK | MB_ICONWARNING);
                    }
                }
                if (ConfigManager::SaveConfig(GetIniPath(), g_cfg)) {
                    SetStatus(L"Saved LibertyLife.ini successfully!");
                } else {
                    SetStatus(L"Failed to write LibertyLife.ini (check folder permissions).");
                }
            } else if (id == ID_BTN_LAA) {
                PatchGta3LAA();
            } else if (id == ID_BTN_BACKUP) {
                fs::path gtaDir(GetControlText(ID_EDIT_GTADIR));
                fs::path backupDir = gtaDir / L"GTA3_OverDrive_Backup";
                bool ok = OverDriveBackup::VerifyBackupIntegrity(backupDir.wstring(), gtaDir.wstring());
                SetStatus(ok ? L"Backup manifest verified (SHA-256 OK)."
                             : L"No valid GTA3_OverDrive_Backup/backup.manifest found (run BackupTool.exe).");
            } else if (id == ID_BTN_LOGS) {
                fs::path gtaDir(GetControlText(ID_EDIT_GTADIR));
                fs::path graph = gtaDir / L"LibertyLife_Telemetry_Graph.html";
                fs::path status = gtaDir / L"LibertyLife_Status.log";
                fs::path target = fs::exists(graph) ? graph : status;
                if (fs::exists(target)) {
                    ShellExecuteW(hwnd, L"open", target.c_str(), nullptr, gtaDir.c_str(), SW_SHOWNORMAL);
                } else {
                    SetStatus(L"No telemetry logs found yet in GTA III folder.");
                }
            } else if (id == ID_BTN_LAUNCH) {
                fs::path gtaDir(GetControlText(ID_EDIT_GTADIR));
                fs::path exe = gtaDir / L"gta3.exe";
                if (fs::exists(exe)) {
                    ShellExecuteW(hwnd, L"open", exe.c_str(), nullptr, gtaDir.c_str(), SW_SHOWNORMAL);
                    SetStatus(L"Launched gta3.exe!");
                } else {
                    SetStatus(L"gta3.exe not found in selected folder.");
                }
            }
            return 0;
        }
        case WM_DESTROY:
            if (g_font) DeleteObject(g_font);
            PostQuitMessage(0);
            return 0;
        }
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
}

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR, int nCmdShow) {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    WNDCLASSW wc{};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    wc.lpszClassName = L"OverDriveUtilityWnd";
    RegisterClassW(&wc);

    HWND hwnd = CreateWindowExW(0, wc.lpszClassName,
                                L"OverDrive — GTA III Parameter & Mod Utility (LibertyLife)",
                                WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
                                CW_USEDEFAULT, CW_USEDEFAULT, 580, 428,
                                nullptr, nullptr, hInstance, nullptr);
    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    CoUninitialize();
    return 0;
}
