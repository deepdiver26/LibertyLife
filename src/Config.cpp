#include "../include/Config.h"
#include <windows.h>
#include <fstream>
#include <sstream>
#include <iostream>

std::wstring ConfigManager::GetDefaultConfigPath() {
    wchar_t modulePath[MAX_PATH];
    GetModuleFileNameW(NULL, modulePath, MAX_PATH);
    std::wstring path(modulePath);
    size_t lastSlash = path.find_last_of(L"\\/");
    if (lastSlash != std::wstring::npos) {
        path = path.substr(0, lastSlash + 1);
    }
    return path + L"LibertyLife.ini";
}

static bool ParseIniBool(const std::string& v) {
    return (v == "1" || v == "true" || v == "True" || v == "TRUE" || v == "yes" || v == "YES");
}

bool ConfigManager::LoadConfig(const std::wstring& filePath, LibertyLifeConfig& outConfig) {
    std::ifstream file(filePath);
    if (!file.is_open()) {
        return false;
    }

    std::string line;
    while (std::getline(file, line)) {
        size_t start = line.find_first_not_of(" \t\r\n");
        if (start == std::string::npos) continue;
        if (line[start] == ';' || line[start] == '#' || line[start] == '[') continue;

        size_t eqPos = line.find('=', start);
        if (eqPos == std::string::npos) continue;

        std::string key = line.substr(start, eqPos - start);
        std::string val = line.substr(eqPos + 1);

        size_t keyEnd = key.find_last_not_of(" \t");
        if (keyEnd != std::string::npos) key = key.substr(0, keyEnd + 1);

        size_t valStart = val.find_first_not_of(" \t");
        size_t valEnd = val.find_last_not_of(" \t\r\n");
        if (valStart != std::string::npos && valEnd != std::string::npos) {
            val = val.substr(valStart, valEnd - valStart + 1);
        } else {
            val = "";
        }

        if (key == "cPedTurnLNPCLott") {
            try {
                outConfig.cPedTurnLNPCLott = static_cast<uint32_t>(std::stoul(val));
            } catch (...) {}
        } else if (key == "GhostPoolCapacity") {
            try {
                outConfig.ghostPoolCapacity = static_cast<uint32_t>(std::stoul(val));
            } catch (...) {}
        } else if (key == "OverDrive_SafeMode") {
            outConfig.overDriveSafeMode = ParseIniBool(val);
        } else if (key == "OverDrive_UncappedActive") {
            outConfig.uncappedActive = ParseIniBool(val);
        } else if (key == "OverDrive_HangTimeoutMs") {
            try {
                outConfig.hangTimeoutMs = static_cast<uint32_t>(std::stoul(val));
            } catch (...) {}
        } else if (key == "OverDrive_SessionKey") {
            outConfig.sessionKey = val;
        } else if (key == "BackupDirectory") {
            outConfig.backupDirectory = val;
        } else if (key == "LogFilePath") {
            outConfig.logFilePath = val;
        } else if (key == "PedDensityMultiplier") {
            try {
                outConfig.pedDensityMultiplier = std::stof(val);
            } catch (...) {}
        } else if (key == "DynamicStreetDensity") {
            outConfig.dynamicStreetDensity = ParseIniBool(val);
        } else if (key == "PopularStreetTargetLoad") {
            try {
                outConfig.popularStreetTargetLoad = static_cast<uint32_t>(std::stoul(val));
            } catch (...) {}
        } else if (key == "StandardRoadTargetLoad") {
            try {
                outConfig.standardRoadTargetLoad = static_cast<uint32_t>(std::stoul(val));
            } catch (...) {}
        } else if (key == "SecludedAlleyTargetLoad") {
            try {
                outConfig.secludedAlleyTargetLoad = static_cast<uint32_t>(std::stoul(val));
            } catch (...) {}
        } else if (key == "Island3DBudget") {
            try {
                outConfig.island3DBudget = static_cast<uint32_t>(std::stoul(val));
            } catch (...) {}
        } else if (key == "Island2DBudget") {
            try {
                outConfig.island2DBudget = static_cast<uint32_t>(std::stoul(val));
            } catch (...) {}
        } else if (key == "VerboseDebugLog") {
            outConfig.verboseDebugLog = ParseIniBool(val);
        }
    }

    return true;
}

bool ConfigManager::SaveConfig(const std::wstring& filePath, const LibertyLifeConfig& config) {
    std::ofstream file(filePath, std::ios::trunc);
    if (!file.is_open()) return false;

    file << "; =====================================================================\n";
    file << ";  LibertyLife & OverDrive Runtime Subsystem Configuration File\n";
    file << ";  Target: Grand Theft Auto III (RenderWare v3.x, Win32 / x86)\n";
    file << "; =====================================================================\n\n";

    file << "[Simulation]\n";
    file << "; cPedTurnLNPCLott: Lottery Evaluation Interval in milliseconds.\n";
    file << "; Default: 300,000 ms (5 minutes realtime = 5 in-game hours).\n";
    file << "; Safe Floor: 100,000 ms (1 minute realtime).\n";
    file << "cPedTurnLNPCLott = " << config.cPedTurnLNPCLott << "\n\n";

    file << "; GhostPoolCapacity: Number of off-screen 16-byte simulated citizens.\n";
    file << "GhostPoolCapacity = " << config.ghostPoolCapacity << "\n\n";

    file << "; PedDensityMultiplier: Ambient pedestrian multiplier.\n";
    file << "PedDensityMultiplier = " << config.pedDensityMultiplier << "\n\n";

    file << "[DynamicStreetDensity]\n";
    file << "; DynamicStreetDensity: Scale pedestrian density per street type.\n";
    file << "DynamicStreetDensity = " << (config.dynamicStreetDensity ? "1" : "0") << "\n\n";

    file << "; PopularStreetTargetLoad: Number of people per street in open/popular areas.\n";
    file << "; (e.g. Bedford Point Grand Ave, Torrington Plaza, Chinatown Market)\n";
    file << "PopularStreetTargetLoad = " << config.popularStreetTargetLoad << "\n\n";

    file << "; StandardRoadTargetLoad: Target pedestrians on normal streets.\n";
    file << "StandardRoadTargetLoad = " << config.standardRoadTargetLoad << "\n\n";

    file << "; SecludedAlleyTargetLoad: Target pedestrians in alleys/industrial lanes.\n";
    file << "SecludedAlleyTargetLoad = " << config.secludedAlleyTargetLoad << "\n\n";

    file << "; Island3DBudget: Visible 3D ped budget inside 95m/115m bubble.\n";
    file << "Island3DBudget = " << config.island3DBudget << "\n\n";

    file << "; Island2DBudget: Off-screen 2D tracked ped budget on active island.\n";
    file << "Island2DBudget = " << config.island2DBudget << "\n\n";

    file << "[OverDrive]\n";
    file << "; OverDrive_SafeMode: Enforce safety floor and clamping.\n";
    file << "OverDrive_SafeMode = " << (config.overDriveSafeMode ? "1" : "0") << "\n\n";

    file << "; OverDrive_UncappedActive: High-stress uncapped memory mode (Phase 3).\n";
    file << "OverDrive_UncappedActive = " << (config.uncappedActive ? "1" : "0") << "\n\n";

    file << "; OverDrive_HangTimeoutMs: Terminate frozen gta3.exe after N ms unresponsive (0 = disabled).\n";
    file << "OverDrive_HangTimeoutMs = " << config.hangTimeoutMs << "\n\n";

    file << "; OverDrive_SessionKey: Machine-salted digital liability waiver key.\n";
    file << "OverDrive_SessionKey = " << config.sessionKey << "\n\n";

    file << "; BackupDirectory: Path to verified installation backup directory.\n";
    file << "BackupDirectory = " << config.backupDirectory << "\n\n";

    file << "; LogFilePath: Output path for forensic diagnostic traces.\n";
    file << "LogFilePath = " << config.logFilePath << "\n\n";

    file << "; VerboseDebugLog: Write detailed per-stretch & raycast diagnostics (LibertyLife_Debug.log).\n";
    file << "VerboseDebugLog = " << (config.verboseDebugLog ? "1" : "0") << "\n";

    return true;
}

bool ConfigManager::RewriteClampedValue(const std::wstring& filePath, uint32_t safeValueMs) {
    LibertyLifeConfig cfg;
    LoadConfig(filePath, cfg);
    cfg.cPedTurnLNPCLott = safeValueMs;
    return SaveConfig(filePath, cfg);
}
