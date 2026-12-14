#pragma once

#include <string>
#include <cstdint>

struct LibertyLifeConfig {
    uint32_t cPedTurnLNPCLott = 300000;    // 5 minutes (300,000 ms) default
    uint32_t ghostPoolCapacity = 1024;     // Expanded ghost pool (supports up to 4096)
    bool     overDriveSafeMode = true;     // Safe clamping mode
    bool     uncappedActive = false;       // Phase 3 uncapped flag
    std::string sessionKey = "";           // Machine-salted waiver key
    std::string backupDirectory = "../GTA3_OverDrive_Backup/";
    std::string logFilePath = "OverDrive.log";
    float    pedDensityMultiplier = 1.0f;

    // Dynamic Street Load Configuration
    bool     dynamicStreetDensity = true;  // Scale density per street openness/popularity
    uint32_t popularStreetTargetLoad = 100;// 100 people per popular/open avenue
    uint32_t standardRoadTargetLoad  = 35; // 35 people for normal streets
    uint32_t secludedAlleyTargetLoad = 10; // 10 people for backalleys
};

class ConfigManager {
public:
    static bool LoadConfig(const std::wstring& filePath, LibertyLifeConfig& outConfig);
    static bool SaveConfig(const std::wstring& filePath, const LibertyLifeConfig& config);
    static bool RewriteClampedValue(const std::wstring& filePath, uint32_t safeValueMs);
    static std::wstring GetDefaultConfigPath();
};
