#include <windows.h>
#include <iostream>
#include <string>

int wmain(int argc, wchar_t* argv[]) {
    std::wcout << L"====================================================\n";
    std::wcout << L"  OverDrive 4GB LAA PE Header Patch Utility v1.0\n";
    std::wcout << L"  Target: Grand Theft Auto III (gta3.exe)\n";
    std::wcout << L"====================================================\n\n";

    if (argc < 2) {
        std::wcout << L"Usage: ApplyLAA.exe <path_to_gta3.exe> [--check] [--remove]\n";
        return 1;
    }

    std::wstring exePath = argv[1];
    bool checkOnly = false;
    bool removeFlag = false;

    for (int i = 2; i < argc; ++i) {
        if (wcscmp(argv[i], L"--check") == 0) checkOnly = true;
        if (wcscmp(argv[i], L"--remove") == 0) removeFlag = true;
    }

    HANDLE hFile = CreateFileW(
        exePath.c_str(),
        checkOnly ? GENERIC_READ : (GENERIC_READ | GENERIC_WRITE),
        FILE_SHARE_READ,
        NULL,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL,
        NULL
    );

    if (hFile == INVALID_HANDLE_VALUE) {
        std::wcerr << L"[ERROR] Failed to open target executable: " << exePath << L" (Error: " << GetLastError() << L")\n";
        return 2;
    }

    // 1. Read DOS Header
    IMAGE_DOS_HEADER dosHeader{};
    DWORD bytesRead = 0;
    if (!ReadFile(hFile, &dosHeader, sizeof(IMAGE_DOS_HEADER), &bytesRead, NULL) || bytesRead != sizeof(IMAGE_DOS_HEADER)) {
        std::wcerr << L"[ERROR] Invalid DOS header.\n";
        CloseHandle(hFile);
        return 3;
    }

    if (dosHeader.e_magic != IMAGE_DOS_SIGNATURE) {
        std::wcerr << L"[ERROR] Invalid MZ signature.\n";
        CloseHandle(hFile);
        return 4;
    }

    LARGE_INTEGER fileSize{};
    if (!GetFileSizeEx(hFile, &fileSize) ||
        dosHeader.e_lfanew < static_cast<LONG>(sizeof(IMAGE_DOS_HEADER)) ||
        static_cast<LONGLONG>(dosHeader.e_lfanew) + static_cast<LONGLONG>(sizeof(IMAGE_NT_HEADERS32)) > fileSize.QuadPart) {
        std::wcerr << L"[ERROR] Invalid e_lfanew PE header offset.\n";
        CloseHandle(hFile);
        return 4;
    }

    // 2. Seek to NT Headers
    SetFilePointer(hFile, dosHeader.e_lfanew, NULL, FILE_BEGIN);
    IMAGE_NT_HEADERS32 ntHeaders{};
    if (!ReadFile(hFile, &ntHeaders, sizeof(IMAGE_NT_HEADERS32), &bytesRead, NULL) || bytesRead != sizeof(IMAGE_NT_HEADERS32)) {
        std::wcerr << L"[ERROR] Failed to read NT headers.\n";
        CloseHandle(hFile);
        return 5;
    }

    if (ntHeaders.Signature != IMAGE_NT_SIGNATURE) {
        std::wcerr << L"[ERROR] Invalid PE signature.\n";
        CloseHandle(hFile);
        return 6;
    }

    bool isLAA = (ntHeaders.FileHeader.Characteristics & IMAGE_FILE_LARGE_ADDRESS_AWARE) != 0;
    std::wcout << L"Target binary: " << exePath << L"\n";
    std::wcout << L"Current status: " << (isLAA ? L"LARGE_ADDRESS_AWARE (4GB) is ENABLED" : L"LARGE_ADDRESS_AWARE (4GB) is DISABLED (2GB Limit)") << L"\n";

    if (checkOnly) {
        CloseHandle(hFile);
        return isLAA ? 0 : 1;
    }

    if (removeFlag) {
        if (!isLAA) {
            std::wcout << L"Binary already lacks LAA flag. Nothing to do.\n";
            CloseHandle(hFile);
            return 0;
        }
        ntHeaders.FileHeader.Characteristics &= ~IMAGE_FILE_LARGE_ADDRESS_AWARE;
        std::wcout << L"Removing IMAGE_FILE_LARGE_ADDRESS_AWARE (0x0020)...\n";
    } else {
        if (isLAA) {
            std::wcout << L"Binary is already 4GB Large Address Aware! No modification required.\n";
            CloseHandle(hFile);
            return 0;
        }
        ntHeaders.FileHeader.Characteristics |= IMAGE_FILE_LARGE_ADDRESS_AWARE;
        std::wcout << L"Applying IMAGE_FILE_LARGE_ADDRESS_AWARE (0x0020)...\n";
    }

    // Seek back and rewrite NT Header
    SetFilePointer(hFile, dosHeader.e_lfanew, NULL, FILE_BEGIN);
    DWORD bytesWritten = 0;
    if (!WriteFile(hFile, &ntHeaders, sizeof(IMAGE_NT_HEADERS32), &bytesWritten, NULL) || bytesWritten != sizeof(IMAGE_NT_HEADERS32)) {
        std::wcerr << L"[ERROR] Failed to write updated PE header to disk.\n";
        CloseHandle(hFile);
        return 7;
    }

    CloseHandle(hFile);
    std::wcout << L"[SUCCESS] PE Header updated successfully! 4GB Virtual Address Space unlocked on 64-bit OS.\n";
    return 0;
}
