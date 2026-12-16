#include <windows.h>
#include <iostream>
#include <fstream>
#include <filesystem>
#include <vector>
#include "../include/OverDrive_Backup.h"

namespace fs = std::filesystem;

int wmain(int argc, wchar_t* argv[]) {
    std::wcout << L"====================================================\n";
    std::wcout << L"  OverDrive Automated Backup & Verification Utility\n";
    std::wcout << L"====================================================\n\n";

    fs::path gameRoot = (argc > 1) ? argv[1] : fs::current_path();
    fs::path backupDir = (argc > 2) ? argv[2] : (gameRoot / "GTA3_OverDrive_Backup");

    std::wcout << L"Game root directory : " << gameRoot.wstring() << L"\n";
    std::wcout << L"Target backup dir   : " << backupDir.wstring() << L"\n\n";

    try {
        if (!fs::exists(gameRoot / L"gta3.exe")) {
            std::wcerr << L"[ERROR] gta3.exe not found in " << gameRoot.wstring()
                       << L". Pass your GTA III folder as argument 1.\n";
            return 1;
        }

        if (!fs::exists(backupDir)) {
            fs::create_directories(backupDir);
        }

        std::vector<std::wstring> candidateFiles = {
            L"gta3.exe",
            L"data\\default.ide",
            L"data\\handling.cfg",
            L"default.ide",
            L"handling.cfg"
        };

        std::vector<std::wstring> backedUpFiles;
        for (const auto& f : candidateFiles) {
            fs::path srcFile = gameRoot / f;
            if (!fs::exists(srcFile)) continue;

            fs::path dstFile = backupDir / f;
            fs::create_directories(dstFile.parent_path());
            fs::copy_file(srcFile, dstFile, fs::copy_options::overwrite_existing);
            backedUpFiles.push_back(f);
            std::wcout << L"[BACKUP] Copied: " << f << L" -> " << dstFile.wstring() << L"\n";
        }

        if (OverDriveBackup::GenerateManifest(backupDir.wstring(), backedUpFiles)) {
            std::wcout << L"[SUCCESS] Generated backup.manifest with cryptographic SHA-256 hashes.\n";
        } else {
            std::wcerr << L"[ERROR] Failed to write backup.manifest.\n";
            return 1;
        }

        bool verified = OverDriveBackup::VerifyBackupIntegrity(backupDir.wstring(), gameRoot.wstring());
        if (verified) {
            std::wcout << L"[VERIFIED] Backup integrity confirmed! Gatekeeper passed.\n";
            return 0;
        } else {
            std::wcerr << L"[FAILED] Verification failed after creation!\n";
            return 2;
        }

    } catch (const std::exception& ex) {
        std::cerr << "Exception: " << ex.what() << "\n";
        return 3;
    }
}
