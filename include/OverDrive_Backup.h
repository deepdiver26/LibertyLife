#pragma once

#include <string>
#include <vector>

struct ManifestEntry {
    std::wstring relativePath;
    std::string expectedSha256;
};

class OverDriveBackup {
public:
    static bool VerifyBackupIntegrity(const std::wstring& backupPath, const std::wstring& gameRootPath);
    static bool GenerateManifest(const std::wstring& backupPath, const std::vector<std::wstring>& targetFiles);
    static std::string ComputeFileSha256(const std::wstring& filePath);
    static void ShowBackupRequiredModal(bool headlessTestMode = false);
};
