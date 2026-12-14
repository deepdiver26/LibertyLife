#include "../include/OverDrive_Clamping.h"
#include <windows.h>
#include <sstream>
#include <iostream>

void OverDriveClamping::ShowHoldOffCowboyModal(uint32_t attemptedValueMs, uint32_t safeFloorMs) {
    std::wstringstream msg;
    msg << L"OVERDRIVE WARNING! IDIOT DETECTED\n\n"
        << L"You have exceeded some limit(s) listed below, so to protect the game "
        << L"from your idiocy, we've reset the values to last known good values.\n\n"
        << L"cPedTurnLNPCLott:\n"
        << L"You set : " << attemptedValueMs << L"ms\n"
        << L"OverDrive Safe Limit: " << safeFloorMs << L"ms (1 Minute Realtime)\n\n"
        << L"Also clicking cancel won't revert to your idiocy level value, "
        << L"it's overwritten already, no matter what you click.";

    // Render Win32 Aero modal warning dialog with system warning icon
    int result = MessageBoxW(
        NULL,
        msg.str().c_str(),
        L"Overdrive Warning: Hold off cowboy!",
        MB_OKCANCEL | MB_ICONWARNING | MB_SYSTEMMODAL
    );

    if (result == IDCANCEL) {
        // [ Cancel ]: The application immediately terminates execution cleanly via a direct call to ExitProcess(0),
        // preventing any corrupted state from launching.
        ExitProcess(0);
    }
    // [ OK ]: The modal unblocks the execution thread. The game safely boots using the newly clamped values.
}

bool OverDriveClamping::EnforceSafetyFloor(const std::wstring& iniPath, LibertyLifeConfig& inOutConfig, bool headlessTestMode) {
    if (inOutConfig.cPedTurnLNPCLott >= SAFE_FLOOR_MS) {
        return true; // Value is within safe parameters
    }

    // Safety interrupt tripped!
    uint32_t badValue = inOutConfig.cPedTurnLNPCLott;

    // 1. Immediate On-Disk Overwrite BEFORE presenting any UI
    // Programmatically overwrite the .ini file on disk immediately, forcing it to safe floor or default
    inOutConfig.cPedTurnLNPCLott = SAFE_FLOOR_MS;
    ConfigManager::RewriteClampedValue(iniPath, SAFE_FLOOR_MS);

    // 2. Invocation of the Aero Dialog
    if (!headlessTestMode) {
        ShowHoldOffCowboyModal(badValue, SAFE_FLOOR_MS);
    }

    return false; // Safety tripped & clamped
}
