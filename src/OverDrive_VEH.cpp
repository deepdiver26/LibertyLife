#include "../include/OverDrive_VEH.h"
#include <cstdio>
#include <cstring>
#include <ctime>
#include <psapi.h>

#pragma comment(lib, "psapi.lib")

PVOID OverDriveVEH::s_pVehHandle = nullptr;
OverDriveTelemetry OverDriveVEH::s_telemetry{};
static char s_vehLogPath[MAX_PATH] = "OverDrive.log";
static DWORD s_probeTlsIndex = TLS_OUT_OF_INDEXES;

void OverDriveVEH::SetLogPath(const std::string& logPath) {
    if (!logPath.empty()) {
        std::snprintf(s_vehLogPath, sizeof(s_vehLogPath), "%s", logPath.c_str());
    }
}

OverDriveVEH::ScopedMemoryProbe::ScopedMemoryProbe() {
    if (s_probeTlsIndex != TLS_OUT_OF_INDEXES) {
        uintptr_t depth = reinterpret_cast<uintptr_t>(TlsGetValue(s_probeTlsIndex));
        TlsSetValue(s_probeTlsIndex, reinterpret_cast<LPVOID>(depth + 1));
    }
}

OverDriveVEH::ScopedMemoryProbe::~ScopedMemoryProbe() {
    if (s_probeTlsIndex != TLS_OUT_OF_INDEXES) {
        uintptr_t depth = reinterpret_cast<uintptr_t>(TlsGetValue(s_probeTlsIndex));
        if (depth > 0) {
            TlsSetValue(s_probeTlsIndex, reinterpret_cast<LPVOID>(depth - 1));
        }
    }
}

bool OverDriveVEH::IsMemoryProbeActive() {
    if (s_probeTlsIndex == TLS_OUT_OF_INDEXES) return false;
    return reinterpret_cast<uintptr_t>(TlsGetValue(s_probeTlsIndex)) > 0;
}

void OverDriveVEH::InstallHandler() {
    if (s_probeTlsIndex == TLS_OUT_OF_INDEXES) {
        s_probeTlsIndex = TlsAlloc();
    }
    if (!s_pVehHandle) {
        // Priority 1: Handled first
        s_pVehHandle = AddVectoredExceptionHandler(1, VectoredExceptionHandler);
    }
}

void OverDriveVEH::UninstallHandler() {
    if (s_pVehHandle) {
        RemoveVectoredExceptionHandler(s_pVehHandle);
        s_pVehHandle = nullptr;
    }
    if (s_probeTlsIndex != TLS_OUT_OF_INDEXES) {
        TlsFree(s_probeTlsIndex);
        s_probeTlsIndex = TLS_OUT_OF_INDEXES;
    }
}

void OverDriveVEH::SetTelemetry(const OverDriveTelemetry& telemetry) {
    s_telemetry = telemetry;
}

const OverDriveTelemetry& OverDriveVEH::GetTelemetry() {
    return s_telemetry;
}

std::string OverDriveVEH::GetModuleFromAddress(void* address, uintptr_t& outBaseOffset) {
    HMODULE hMod = NULL;
    outBaseOffset = 0;

    if (GetModuleHandleExA(
        GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
        reinterpret_cast<LPCSTR>(address),
        &hMod) && hMod != NULL)
    {
        char modName[MAX_PATH];
        if (GetModuleFileNameA(hMod, modName, MAX_PATH)) {
            std::string fullPath(modName);
            size_t lastSlash = fullPath.find_last_of("\\/");
            std::string fileName = (lastSlash != std::string::npos) ? fullPath.substr(lastSlash + 1) : fullPath;
            outBaseOffset = reinterpret_cast<uintptr_t>(address) - reinterpret_cast<uintptr_t>(hMod);
            return fileName;
        }
    }

    return "Unknown_Module";
}

void OverDriveVEH::WriteForensicCrashLog(PEXCEPTION_POINTERS pExceptionInfo, const std::string& customReason) {
    // Heap-free formatting using Win32 CreateFileA/WriteFile so stack-overflow/heap-corruption faults stay safe
    HANDLE hFile = CreateFileA(s_vehLogPath, FILE_APPEND_DATA, FILE_SHARE_READ, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hFile == INVALID_HANDLE_VALUE) return;

    char timeStr[64] = "UNKNOWN";
    SYSTEMTIME st{};
    GetLocalTime(&st);
    std::snprintf(timeStr, sizeof(timeStr), "%04u-%02u-%02u %02u:%02u:%02u",
                  st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);

    DWORD code = pExceptionInfo ? pExceptionInfo->ExceptionRecord->ExceptionCode : 0xC0000005;
    void* addr = pExceptionInfo ? pExceptionInfo->ExceptionRecord->ExceptionAddress : nullptr;

    uintptr_t baseOffset = 0;
    char modName[MAX_PATH] = "Unknown_Module";
    HMODULE hMod = NULL;
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCSTR>(addr), &hMod) && hMod != NULL) {
        char fullPath[MAX_PATH] = {};
        if (GetModuleFileNameA(hMod, fullPath, MAX_PATH)) {
            const char* slash = std::strrchr(fullPath, '\\');
            const char* fslash = std::strrchr(fullPath, '/');
            const char* base = (slash && fslash) ? (slash > fslash ? slash + 1 : fslash + 1) :
                               (slash ? slash + 1 : (fslash ? fslash + 1 : fullPath));
            std::snprintf(modName, sizeof(modName), "%s", base);
            baseOffset = reinterpret_cast<uintptr_t>(addr) - reinterpret_cast<uintptr_t>(hMod);
        }
    }

    DWORD rEax = 0, rEbx = 0, rEcx = 0, rEdx = 0, rEsi = 0, rEdi = 0, rEbp = 0, rEsp = 0;
    if (pExceptionInfo && pExceptionInfo->ContextRecord) {
        const auto& ctx = *pExceptionInfo->ContextRecord;
        rEax = ctx.Eax; rEbx = ctx.Ebx; rEcx = ctx.Ecx; rEdx = ctx.Edx;
        rEsi = ctx.Esi; rEdi = ctx.Edi; rEbp = ctx.Ebp; rEsp = ctx.Esp;
    }

    const char* codeDesc = "EXCEPTION_UNKNOWN";
    if (code == EXCEPTION_ACCESS_VIOLATION) {
        if (pExceptionInfo && pExceptionInfo->ExceptionRecord->NumberParameters >= 2) {
            ULONG_PTR op = pExceptionInfo->ExceptionRecord->ExceptionInformation[0];
            codeDesc = (op == 0) ? "EXCEPTION_ACCESS_VIOLATION_READ" :
                       (op == 1) ? "EXCEPTION_ACCESS_VIOLATION_WRITE" : "EXCEPTION_ACCESS_VIOLATION_EXEC";
        } else {
            codeDesc = "EXCEPTION_ACCESS_VIOLATION";
        }
    } else if (code == EXCEPTION_ILLEGAL_INSTRUCTION) {
        codeDesc = "EXCEPTION_ILLEGAL_INSTRUCTION";
    } else if (code == EXCEPTION_INT_DIVIDE_BY_ZERO) {
        codeDesc = "EXCEPTION_INT_DIVIDE_BY_ZERO";
    } else if (code == EXCEPTION_STACK_OVERFLOW) {
        codeDesc = "EXCEPTION_STACK_OVERFLOW";
    } else if (code == 0xDEAD0001) {
        codeDesc = "WATCHDOG_HANG_TIMEOUT";
    }

    char reasonBuf[256] = {};
    if (!customReason.empty()) {
        std::snprintf(reasonBuf, sizeof(reasonBuf), "%s", customReason.c_str());
    } else if (code == EXCEPTION_ACCESS_VIOLATION && pExceptionInfo && pExceptionInfo->ExceptionRecord->NumberParameters >= 2) {
        ULONG_PTR targetAddr = pExceptionInfo->ExceptionRecord->ExceptionInformation[1];
        if (targetAddr == 0) {
            std::snprintf(reasonBuf, sizeof(reasonBuf),
                          "The thread attempted to read virtual memory address 0x00000000 (Null Pointer Dereference).");
        } else {
            std::snprintf(reasonBuf, sizeof(reasonBuf),
                          "The thread attempted to access invalid virtual memory address 0x%p.",
                          reinterpret_cast<void*>(targetAddr));
        }
    } else {
        std::snprintf(reasonBuf, sizeof(reasonBuf), "Unhandled critical exception in RenderWare execution stream.");
    }

    char logBuf[2048] = {};
    int len = std::snprintf(
        logBuf, sizeof(logBuf),
        "================================================================================\n"
        "                    OVERDRIVE UNIVERSAL FORENSIC LOG v1.0\n"
        "================================================================================\n"
        "Timestamp         : %s IST\n"
        "Exception Code    : 0x%08lX (%s)\n"
        "Faulting Address  : 0x%08lX (Base Offset: +0x%08lX)\n"
        "Identified Module : '%s'\n"
        "Instruction Regs  : EAX: 0x%08lX  EBX: 0x%08lX  ECX: 0x%08lX  EDX: 0x%08lX\n"
        "                    ESI: 0x%08lX  EDI: 0x%08lX  EBP: 0x%08lX  ESP: 0x%08lX\n\n"
        "[OVERDRIVE SUBSYSTEM TELEMETRY]\n"
        "Safety State      : %s\n"
        "Registered Salt   : %s\n"
        "Active Backup     : %s\n"
        "LAA Status        : %s\n"
        "Heap Allocation   : %zu MB / %zu MB\n\n"
        "[FORENSIC ROOT CAUSE ANALYSIS]\n"
        "%s\n"
        "ACTION TAKEN: Game execution suspended safely. No system-level blue screen or hung process.\n"
        "================================================================================\n\n",
        timeStr,
        code, codeDesc,
        static_cast<unsigned long>(reinterpret_cast<uintptr_t>(addr)),
        static_cast<unsigned long>(baseOffset),
        modName,
        rEax, rEbx, rEcx, rEdx, rEsi, rEdi, rEbp, rEsp,
        s_telemetry.safetyState.c_str(),
        s_telemetry.registeredSalt.c_str(),
        s_telemetry.activeBackup.c_str(),
        s_telemetry.laaEnabled ? "4096 MB Virtual Address Space Enabled" : "2048 MB Standard Address Space",
        s_telemetry.heapAllocatedMB, s_telemetry.heapTotalMB,
        reasonBuf
    );

    if (len > 0) {
        DWORD written = 0;
        WriteFile(hFile, logBuf, static_cast<DWORD>(len), &written, NULL);
    }

    // Safely dump top 16 stack dwords + ModelInfo[1] using VirtualQuery (no recursive fault risk)
    auto isReadable = [](uintptr_t p, size_t sz) -> bool {
        MEMORY_BASIC_INFORMATION mbi{};
        if (VirtualQuery(reinterpret_cast<LPCVOID>(p), &mbi, sizeof(mbi)) == 0) return false;
        if (mbi.State != MEM_COMMIT) return false;
        const DWORD prot = mbi.Protect & 0xFF;
        if (prot == PAGE_NOACCESS || prot == PAGE_EXECUTE) return false;
        uintptr_t end = reinterpret_cast<uintptr_t>(mbi.BaseAddress) + mbi.RegionSize;
        return (p + sz) <= end;
    };
    if (rEsp != 0 && isReadable(static_cast<uintptr_t>(rEsp), 16 * sizeof(DWORD))) {
        const DWORD* sp = reinterpret_cast<const DWORD*>(static_cast<uintptr_t>(rEsp));
        char stackBuf[512] = {};
        int slen = std::snprintf(
            stackBuf, sizeof(stackBuf),
            "Stack ESP[0..15]  : %08lX %08lX %08lX %08lX | %08lX %08lX %08lX %08lX\n"
            "                    %08lX %08lX %08lX %08lX | %08lX %08lX %08lX %08lX\n",
            static_cast<unsigned long>(sp[0]),  static_cast<unsigned long>(sp[1]),
            static_cast<unsigned long>(sp[2]),  static_cast<unsigned long>(sp[3]),
            static_cast<unsigned long>(sp[4]),  static_cast<unsigned long>(sp[5]),
            static_cast<unsigned long>(sp[6]),  static_cast<unsigned long>(sp[7]),
            static_cast<unsigned long>(sp[8]),  static_cast<unsigned long>(sp[9]),
            static_cast<unsigned long>(sp[10]), static_cast<unsigned long>(sp[11]),
            static_cast<unsigned long>(sp[12]), static_cast<unsigned long>(sp[13]),
            static_cast<unsigned long>(sp[14]), static_cast<unsigned long>(sp[15]));
        if (slen > 0) {
            DWORD w = 0;
            WriteFile(hFile, stackBuf, static_cast<DWORD>(slen), &w, NULL);
        }
    }
    CloseHandle(hFile);
}

LONG WINAPI OverDriveVEH::VectoredExceptionHandler(PEXCEPTION_POINTERS pExceptionInfo) {
    if (!pExceptionInfo || !pExceptionInfo->ExceptionRecord) {
        return EXCEPTION_CONTINUE_SEARCH;
    }

    // Let SEH __try/__except memory probes handle expected invalid-pointer checks
    if (IsMemoryProbeActive()) {
        return EXCEPTION_CONTINUE_SEARCH;
    }

    DWORD code = pExceptionInfo->ExceptionRecord->ExceptionCode;

    // Filter out standard non-fatal Win32 notifications (e.g., thread naming, RPC, debugger)
    if (code == 0x406D1388 || // SetThreadName
        code == 0xE06D7363 || // Visual C++ C++ exception
        code == DBG_PRINTEXCEPTION_C) {
        return EXCEPTION_CONTINUE_SEARCH;
    }

    // Intercept fatal faults: Access Violation, Illegal Instruction, Stack Overflow, Int Divide Zero
    if (code == EXCEPTION_ACCESS_VIOLATION ||
        code == EXCEPTION_ILLEGAL_INSTRUCTION ||
        code == EXCEPTION_STACK_OVERFLOW ||
        code == EXCEPTION_INT_DIVIDE_BY_ZERO ||
        code == EXCEPTION_PRIV_INSTRUCTION)
    {
        WriteForensicCrashLog(pExceptionInfo);

        // Skip MessageBoxW on stack overflow so we don't double-fault on exhausted stack
        if (code != EXCEPTION_STACK_OVERFLOW) {
            MessageBoxW(
                NULL,
                L"OverDrive Crash Shield: Fatal engine fault intercepted!\n\n"
                L"The crash has been captured and forensic telemetry recorded to OverDrive.log.\n"
                L"Game process will now terminate cleanly without corrupting memory or save data.",
                L"OverDrive Diagnostic Alert",
                MB_OK | MB_ICONERROR | MB_SYSTEMMODAL
            );
        }

        ExitProcess(code);
    }

    return EXCEPTION_CONTINUE_SEARCH;
}

bool OverDriveVEH::ShouldTriggerHangWatchdog(ULONGLONG unresponsiveMs, uint32_t hangTimeoutMs) {
    return (hangTimeoutMs > 0) && (unresponsiveMs >= static_cast<ULONGLONG>(hangTimeoutMs));
}

static HWND FindCurrentProcessMainWindow() {
    struct SearchCtx {
        DWORD pid;
        HWND hwnd;
    } ctx{ GetCurrentProcessId(), nullptr };

    EnumWindows([](HWND h, LPARAM lp) -> BOOL {
        auto* c = reinterpret_cast<SearchCtx*>(lp);
        DWORD wpid = 0;
        GetWindowThreadProcessId(h, &wpid);
        if (wpid == c->pid && IsWindowVisible(h) && GetWindow(h, GW_OWNER) == nullptr) {
            c->hwnd = h;
            return FALSE;
        }
        return TRUE;
    }, reinterpret_cast<LPARAM>(&ctx));

    return ctx.hwnd;
}

void OverDriveVEH::PollHangWatchdog(uint32_t hangTimeoutMs, bool gameplayActive) {
    if (hangTimeoutMs == 0) return;

    // Give loading screen a 45s grace window so slow loads don't prematurely trip
    const uint32_t effectiveTimeout = gameplayActive ? hangTimeoutMs : (hangTimeoutMs > 45000u ? hangTimeoutMs : 45000u);

    static ULONGLONG s_hangStartMs = 0;
    HWND hwnd = FindCurrentProcessMainWindow();
    if (!hwnd) {
        s_hangStartMs = 0;
        return;
    }

    DWORD_PTR res = 0;
    LRESULT ok = SendMessageTimeoutW(hwnd, WM_NULL, 0, 0, SMTO_ABORTIFHUNG | SMTO_BLOCK, 500, &res);
    if (ok != 0) {
        s_hangStartMs = 0;
        return;
    }

    ULONGLONG now = GetTickCount64();
    if (s_hangStartMs == 0) {
        s_hangStartMs = now;
        return;
    }

    ULONGLONG elapsed = now - s_hangStartMs;
    if (ShouldTriggerHangWatchdog(elapsed, effectiveTimeout)) {
        EXCEPTION_RECORD hangRec{};
        CONTEXT hangCtx{};
        hangRec.ExceptionCode = 0xDEAD0001;
        hangCtx.ContextFlags = CONTEXT_FULL;

        DWORD mainTid = GetWindowThreadProcessId(hwnd, nullptr);
        HANDLE hMainThread = (mainTid != 0)
            ? OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT, FALSE, mainTid)
            : nullptr;
        if (hMainThread) {
            if (SuspendThread(hMainThread) != static_cast<DWORD>(-1)) {
                if (GetThreadContext(hMainThread, &hangCtx)) {
                    hangRec.ExceptionAddress = reinterpret_cast<PVOID>(static_cast<uintptr_t>(hangCtx.Eip));
                }
                ResumeThread(hMainThread);
            }
            CloseHandle(hMainThread);
        }

        EXCEPTION_POINTERS hangEp{ &hangRec, &hangCtx };
        char reason[256] = {};
        std::snprintf(reason, sizeof(reason),
                      "HANG_TIMEOUT_WATCHDOG: GTA III main window stopped responding for %llu ms (limit %u ms, gameplay=%s). Terminating frozen process.",
                      elapsed, effectiveTimeout, gameplayActive ? "true" : "false");
        WriteForensicCrashLog(&hangEp, reason);

        wchar_t msg[384] = {};
        std::swprintf(msg, 384,
                      L"OverDrive Hang Shield: GTA III froze and stopped responding for %u seconds!\n\n"
                      L"Forensic details were saved to OverDrive.log.\n"
                      L"OverDrive will now close the frozen game cleanly.",
                      static_cast<unsigned>(elapsed / 1000ULL));
        MessageBoxW(NULL, msg, L"OverDrive Hang Shield: Process Frozen", MB_OK | MB_ICONERROR | MB_SYSTEMMODAL);
        TerminateProcess(GetCurrentProcess(), 1);
    }
}
