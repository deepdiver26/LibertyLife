#pragma once

#include <string>

class OverDriveWaiver {
public:
    // Generates the deterministic machine-salted session key for this PC
    // Format: XXXX-XXXX-XXXX-SESSION
    static std::string GenerateMachineSessionKey();

    // Validates a user-provided OverDrive_SessionKey from LibertyLife.ini
    static bool ValidateSessionKey(const std::string& providedKey);
};
