#include "../include/OverDrive_Waiver.h"
#include <windows.h>
#include <sstream>
#include <iomanip>
#include <cstdint>

static uint32_t Fnv1aHash(const std::string& data, uint32_t seed = 0x811C9DC5u) {
    uint32_t hash = seed;
    for (unsigned char c : data) {
        hash ^= c;
        hash *= 0x01000193u;
    }
    return hash;
}

std::string OverDriveWaiver::GenerateMachineSessionKey() {
    DWORD volumeSerial = 0;
    GetVolumeInformationW(L"C:\\", NULL, 0, &volumeSerial, NULL, NULL, NULL, 0);

    char compName[MAX_COMPUTERNAME_LENGTH + 1] = {};
    DWORD compSize = sizeof(compName);
    GetComputerNameA(compName, &compSize);

    std::ostringstream saltInput;
    saltInput << "OVERDRIVE_WAIVER_V1|" << std::hex << volumeSerial << "|" << compName;
    std::string raw = saltInput.str();

    uint32_t h1 = Fnv1aHash(raw, 0x811C9DC5u);
    uint32_t h2 = Fnv1aHash(raw, 0x9E3779B9u);

    std::ostringstream key;
    key << std::uppercase << std::hex << std::setfill('0')
        << std::setw(4) << ((h1 >> 16) & 0xFFFF) << "-"
        << std::setw(4) << (h1 & 0xFFFF) << "-"
        << std::setw(4) << ((h2 >> 16) & 0xFFFF) << "-SESSION";
    return key.str();
}

bool OverDriveWaiver::ValidateSessionKey(const std::string& providedKey) {
    if (providedKey.empty()) return false;
    return providedKey == GenerateMachineSessionKey();
}
