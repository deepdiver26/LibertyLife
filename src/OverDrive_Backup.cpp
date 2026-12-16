#include "../include/OverDrive_Backup.h"
#include <windows.h>
#include <wincrypt.h>
#include <fstream>
#include <sstream>
#include <iomanip>
#include <filesystem>

#pragma comment(lib, "advapi32.lib")

std::string OverDriveBackup::ComputeFileSha256(const std::wstring& filePath) {
    HANDLE hFile = CreateFileW(filePath.c_str(), GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, NULL);
    if (hFile == INVALID_HANDLE_VALUE) return "";

    HCRYPTPROV hProv = 0;
    HCRYPTHASH hHash = 0;
    std::string sha256Str = "";

    if (CryptAcquireContextW(&hProv, NULL, NULL, PROV_RSA_AES, CRYPT_VERIFYCONTEXT)) {
        if (CryptCreateHash(hProv, CALG_SHA_256, 0, 0, &hHash)) {
            constexpr DWORD BUFFER_SIZE = 65536;
            std::vector<BYTE> buffer(BUFFER_SIZE);
            DWORD bytesRead = 0;

            while (ReadFile(hFile, buffer.data(), BUFFER_SIZE, &bytesRead, NULL) && bytesRead > 0) {
                CryptHashData(hHash, buffer.data(), bytesRead, 0);
            }

            BYTE hashVal[32];
            DWORD hashLen = sizeof(hashVal);
            if (CryptGetHashParam(hHash, HP_HASHVAL, hashVal, &hashLen, 0)) {
                std::ostringstream oss;
                for (DWORD i = 0; i < hashLen; ++i) {
                    oss << std::hex << std::setw(2) << std::setfill('0') << static_cast<int>(hashVal[i]);
                }
                sha256Str = oss.str();
            }
            CryptDestroyHash(hHash);
        }
        CryptReleaseContext(hProv, 0);
    }

    CloseHandle(hFile);
    return sha256Str;
}

bool OverDriveBackup::VerifyBackupIntegrity(const std::wstring& backupPath, const std::wstring& gameRootPath) {
    namespace fs = std::filesystem;

    fs::path bPath(backupPath);
    if (!fs::exists(bPath)) return false;

    fs::path manifestFile = bPath / "backup.manifest";
    if (!fs::exists(manifestFile)) return false;

    std::ifstream manifestStream(manifestFile);
    if (!manifestStream.is_open()) return false;

    std::string line;
    size_t verifiedCount = 0;

    while (std::getline(manifestStream, line)) {
        size_t colon = line.rfind(':');
        if (colon == std::string::npos) continue;

        std::string relPathA = line.substr(0, colon);
        std::string expectedHash = line.substr(colon + 1);

        // Trim
        size_t endP = expectedHash.find_last_not_of(" \r\n\t");
        if (endP != std::string::npos) expectedHash = expectedHash.substr(0, endP + 1);

        fs::path relFsPath(relPathA);
        fs::path targetFilePath = bPath / relFsPath;

        if (!fs::exists(targetFilePath)) {
            return false;
        }

        std::string actualHash = ComputeFileSha256(targetFilePath.wstring());
        if (actualHash.empty() || actualHash != expectedHash) {
            return false;
        }
        verifiedCount++;
    }

    return (verifiedCount > 0);
}

bool OverDriveBackup::GenerateManifest(const std::wstring& backupPath, const std::vector<std::wstring>& targetFiles) {
    namespace fs = std::filesystem;
    fs::path bPath(backupPath);
    if (!fs::exists(bPath)) {
        fs::create_directories(bPath);
    }

    fs::path manifestFile = bPath / "backup.manifest";
    std::ofstream out(manifestFile, std::ios::trunc);
    if (!out.is_open()) return false;

    size_t hashedCount = 0;
    for (const auto& relPath : targetFiles) {
        fs::path fullPath = bPath / relPath;
        std::string hash = ComputeFileSha256(fullPath.wstring());
        if (!hash.empty()) {
            std::string relA = fs::path(relPath).string();
            out << relA << ":" << hash << "\n";
            hashedCount++;
        }
    }

    return (hashedCount > 0);
}

void OverDriveBackup::ShowBackupRequiredModal(bool headlessTestMode) {
    if (headlessTestMode) return;

    MessageBoxW(
        NULL,
        L"OverDrive Security Guard: Backup Required!\n\n"
        L"You cannot engage OverDrive on an unprotected installation. "
        L"Please run the automated backup utility or remain in Safe Clamped Mode.",
        L"OverDrive Security Guard",
        MB_OK | MB_ICONERROR | MB_SYSTEMMODAL
    );

    ExitProcess(0);
}
