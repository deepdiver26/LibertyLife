#include <iostream>
#include <cassert>
#include <vector>
#include <string>
#include <fstream>
#include <cmath>
#include <filesystem>
#include <windows.h>

#include "../include/GhostPedestrian.h"
#include "../include/LibertyLife.h"
#include "../include/Scheduler.h"
#include "../include/AABBCorridor.h"
#include "../include/Config.h"
#include "../include/OverDrive_Clamping.h"
#include "../include/OverDrive_Backup.h"
#include "../include/OverDrive_VEH.h"
#include "../include/OverDrive_Waiver.h"
#include "../include/TelemetryHUD.h"
#include "../include/ArchetypeSpawner.h"
#include "../include/ProcessTelemetry.h"

namespace fs = std::filesystem;

static int g_passedTests = 0;
static int g_totalTests = 0;

#define TEST_ASSERT(cond, msg) \
    do { \
        g_totalTests++; \
        if (cond) { \
            g_passedTests++; \
            std::cout << "  [PASS] " << msg << "\n"; \
        } else { \
            std::cerr << "  [FAIL] " << msg << " (Line " << __LINE__ << ")\n"; \
        } \
    } while (0)

void Test_GhostPedestrian16_SizeAndPacking() {
    std::cout << "\n=== [TEST 1] 16-Byte Ghost Pedestrian Pool Specifications ===\n";

    TEST_ASSERT(sizeof(GhostPedestrian16) == 16, "GhostPedestrian16 struct is exactly 16 bytes");

    float testX = 1250.35f;
    float testY = -850.72f;
    uint16_t compX = CompressCoord(testX);
    uint16_t compY = CompressCoord(testY);

    float decompX = DecompressCoord(compX);
    float decompY = DecompressCoord(compY);

    float errX = std::abs(testX - decompX);
    float errY = std::abs(testY - decompY);

    TEST_ASSERT(errX < 0.1f, "Coordinate X compression precision < 10cm");
    TEST_ASSERT(errY < 0.1f, "Coordinate Y compression precision < 10cm");

    GhostPedestrian16 ped{};
    ped.transitFlags = TRANSIT_ACTIVE | TRANSIT_WALKING | TRANSIT_SUBWAY;
    TEST_ASSERT((ped.transitFlags & TRANSIT_ACTIVE) != 0, "Bitfield TRANSIT_ACTIVE verified");
    TEST_ASSERT((ped.transitFlags & TRANSIT_WALKING) != 0, "Bitfield TRANSIT_WALKING verified");
    TEST_ASSERT((ped.transitFlags & TRANSIT_SUBWAY) != 0, "Bitfield TRANSIT_SUBWAY verified");
    TEST_ASSERT((ped.transitFlags & TRANSIT_WAITING_BUS) == 0, "Bitfield unused flag is 0");
}

void Test_GhostPedestrianPool_CapacityAndMovement() {
    std::cout << "\n=== [TEST 2] Ghost Pedestrian Pool Capacity & Virtual Transit ===\n";

    SpatialDistrictManager districtMgr;
    GhostPedestrianPool pool;
    pool.InitializeDefaultCitizens(districtMgr.GetDefaultWaypoints(), 1024);

    TEST_ASSERT(pool.GetActiveCount() >= 1000, "1000+ active virtual citizens simulated simultaneously");
    TEST_ASSERT(pool.TotalMemoryBytes() == 1024 * 16, "1024 citizens consume exactly 16,384 bytes (16 KB)");

    GhostPedestrian16* p0 = pool.GetPed(0);
    float initialX = DecompressCoord(p0->currentX);
    float initialY = DecompressCoord(p0->currentY);

    pool.UpdateVirtualTransit(10.0f, 500, districtMgr.GetDefaultWaypoints());

    float movedX = DecompressCoord(p0->currentX);
    float movedY = DecompressCoord(p0->currentY);
    float deltaDist = std::sqrt((movedX - initialX) * (movedX - initialX) + (movedY - initialY) * (movedY - initialY));

    TEST_ASSERT(deltaDist > 0.0f, "Virtual pedestrian coordinates advanced along waypoint vector");

    std::vector<GhostPedestrian16> toReconstitute;
    size_t count = pool.CheckReconstitution(initialX, initialY, 100, toReconstitute);
    TEST_ASSERT(count > 0, "Proximity query successfully marked near-frustum ghost peds for 3D reconstitution");
}

void Test_TemporalScheduler_Modulo7() {
    std::cout << "\n=== [TEST 3] Modulo-7 Temporal Routine Scheduler ===\n";

    TemporalScheduler scheduler;

    TEST_ASSERT(scheduler.GetDayOfWeek() == DAY_MONDAY, "Day 0 maps to Monday");
    TEST_ASSERT(scheduler.GetCurrentPhase() == PHASE_COMMUTE_MORNING, "08:00 AM maps to Morning Commute");

    scheduler.Update(270.0f);
    TEST_ASSERT(scheduler.GetHour() == 12 && scheduler.GetMinute() == 30, "Clock advanced accurately (1 real sec = 1 game min)");
    TEST_ASSERT(scheduler.GetCurrentPhase() == PHASE_LUNCHTIME_DRIFT, "12:30 maps to Lunchtime Drift");
    TEST_ASSERT(scheduler.GetCommercialDensityMultiplier() > 2.0f, "Commercial density spiked during lunch drift");

    scheduler.SyncWithEngine(23, 0, DAY_SATURDAY);
    TEST_ASSERT(scheduler.IsWeekend() == true, "Saturday identified as Weekend");
    TEST_ASSERT(scheduler.GetCurrentPhase() == PHASE_WEEKEND_LEISURE, "Weekend Leisure phase active");
    TEST_ASSERT(scheduler.GetIndustrialDensityMultiplier() <= 0.1f, "Industrial zone workforce empties on weekend");
    TEST_ASSERT(scheduler.GetLeisureDensityMultiplier() >= 3.0f, "Leisure / Red-light zone density increased up to 300%");

    TEST_ASSERT(scheduler.CheckLotteryTrigger(300000) == false, "Lottery not triggered before 300,000ms");
    scheduler.Update(301.0f);
    TEST_ASSERT(scheduler.CheckLotteryTrigger(300000) == true, "Fixed 5-minute lottery interval triggered (300,000ms = 5 in-game hours)");
}

void Test_AABB_SpatialCorridors() {
    std::cout << "\n=== [TEST 4] 3D Axis-Aligned Bounding Box (AABB) Corridors ===\n";

    SpatialDistrictManager mgr;

    const AABB3D* pHarbor = mgr.FindDistrictByPoint(1250.0f, -800.0f, 15.0f);
    TEST_ASSERT(pHarbor != nullptr, "Point found inside spatial partition");
    TEST_ASSERT(pHarbor && pHarbor->districtId == DISTRICT_PORTLAND_HARBOR, "Identified Portland Harbor district");
    TEST_ASSERT(pHarbor && pHarbor->type == DISTRICT_TYPE_INDUSTRIAL, "Portland Harbor typed as Industrial");

    const AABB3D* pTorrington = mgr.FindDistrictByPoint(250.0f, -1200.0f, 22.0f);
    TEST_ASSERT(pTorrington && pTorrington->districtId == DISTRICT_TORRINGTON, "Identified Torrington Commercial district");

    uint8_t dockworker = mgr.SelectPedArchetype(DISTRICT_PORTLAND_HARBOR, PHASE_COMMUTE_MORNING, 100);
    TEST_ASSERT(dockworker == ARCHETYPE_DOCKWORKER, "Portland morning commute spawns Dockworker archetype");

    uint8_t suit = mgr.SelectPedArchetype(DISTRICT_TORRINGTON, PHASE_WORK_MORNING, 100);
    TEST_ASSERT(suit == ARCHETYPE_CORPORATE_SUIT, "Torrington work hours spawn Corporate Suit archetype");
}

void Test_DynamicStreetLoads_100PerAvenue() {
    std::cout << "\n=== [TEST 5] Dynamic Street Loads & 100 People Per Open Avenue ===\n";

    SpatialDistrictManager mgr;

    // 1. Bedford Point Grand Avenue: Open Avenue Check
    const StreetCorridor* pBedfordAve = mgr.FindStreetByPoint(100.0f, -350.0f, 20.0f);
    TEST_ASSERT(pBedfordAve != nullptr, "Found Bedford Point Grand Avenue by spatial query");
    TEST_ASSERT(pBedfordAve && pBedfordAve->openness == STREET_OPEN_AVENUE, "Bedford Point classified as STREET_OPEN_AVENUE");
    TEST_ASSERT(pBedfordAve && pBedfordAve->targetLoad == 100, "Open Avenue target load configured to 100 people");

    // Dynamic load during lunch drift in commercial center: exactly 100 people
    uint32_t bedfordLoad = mgr.CalculateDynamicStreetLoad(pBedfordAve, PHASE_LUNCHTIME_DRIFT, false);
    TEST_ASSERT(bedfordLoad == 100, "Bedford Point Grand Avenue dynamically loads 100 people per street during rush");

    // 2. Torrington Financial Plaza: Popular Plaza Check
    const StreetCorridor* pTorringtonPlaza = mgr.FindStreetByPoint(300.0f, -1200.0f, 25.0f);
    TEST_ASSERT(pTorringtonPlaza != nullptr, "Found Torrington Financial Plaza by spatial query");
    TEST_ASSERT(pTorringtonPlaza && pTorringtonPlaza->openness == STREET_POPULAR_PLAZA, "Torrington classified as STREET_POPULAR_PLAZA");
    uint32_t torringtonLoad = mgr.CalculateDynamicStreetLoad(pTorringtonPlaza, PHASE_WORK_MORNING, false);
    TEST_ASSERT(torringtonLoad == 100, "Torrington Financial Plaza dynamically loads 100 people per street during work hours");

    // 3. Chinatown Market Plaza
    const StreetCorridor* pChinatown = mgr.FindStreetByPoint(950.0f, -750.0f, 15.0f);
    TEST_ASSERT(pChinatown != nullptr, "Found Chinatown Market Plaza by spatial query");
    uint32_t chinatownLoad = mgr.CalculateDynamicStreetLoad(pChinatown, PHASE_LUNCHTIME_DRIFT, false);
    TEST_ASSERT(chinatownLoad == 100, "Chinatown Market Plaza dynamically loads 100 people per street during market peak");

    // 4. Red Light Promenade
    const StreetCorridor* pRedLight = mgr.FindStreetByPoint(800.0f, -600.0f, 18.0f);
    TEST_ASSERT(pRedLight != nullptr, "Found Red Light Promenade by spatial query");
    uint32_t redLightWeekendLoad = mgr.CalculateDynamicStreetLoad(pRedLight, PHASE_WEEKEND_LEISURE, true);
    TEST_ASSERT(redLightWeekendLoad == 100, "Red Light Promenade dynamically loads 100 people per street on weekend nights");

    // 5. Back-Alley: Secluded Alley Check
    const StreetCorridor* pAlley = mgr.FindStreetByPoint(950.0f, -1100.0f, 10.0f);
    TEST_ASSERT(pAlley != nullptr, "Found Portland Industrial Back-Alley");
    TEST_ASSERT(pAlley && pAlley->openness == STREET_SECLUDED_ALLEY, "Classified as STREET_SECLUDED_ALLEY");
    uint32_t alleyLoad = mgr.CalculateDynamicStreetLoad(pAlley, PHASE_COMMUTE_MORNING, false);
    TEST_ASSERT(alleyLoad == 10, "Secluded back-alley scaled down to 10 people");

    // 6. Test reconstitution clamp to 100 people
    GhostPedestrianPool bigPool;
    bigPool.InitializeDefaultCitizens(mgr.GetDefaultWaypoints(), 1024);
    std::vector<GhostPedestrian16> spawnedPeds;
    size_t reconstituted = bigPool.CheckReconstitution(100.0f, -350.0f, 100, spawnedPeds);
    TEST_ASSERT(reconstituted <= 100, "Reconstitution strictly respects dynamic 100-person street quota");
}

void Test_OverDrive_ClampingAndImmediateDiskRewrite() {
    std::cout << "\n=== [TEST 6] OverDrive Fail-Safe Clamping & Instant Disk Rewrite ===\n";

    std::wstring testIni = L"Test_LibertyLife.ini";

    LibertyLifeConfig cfg;
    cfg.cPedTurnLNPCLott = 1;
    cfg.overDriveSafeMode = true;
    ConfigManager::SaveConfig(testIni, cfg);

    LibertyLifeConfig verifyRead;
    ConfigManager::LoadConfig(testIni, verifyRead);
    TEST_ASSERT(verifyRead.cPedTurnLNPCLott == 1, "Initial test INI contains unsafe 1ms interval");

    bool wasSafe = OverDriveClamping::EnforceSafetyFloor(testIni, verifyRead, /*headlessTestMode=*/true);
    TEST_ASSERT(wasSafe == false, "Safety floor tripped when interval < 100,000ms");
    TEST_ASSERT(verifyRead.cPedTurnLNPCLott == 100000, "Memory configuration clamped to 100,000ms safe floor");

    LibertyLifeConfig diskRead;
    ConfigManager::LoadConfig(testIni, diskRead);
    TEST_ASSERT(diskRead.cPedTurnLNPCLott == 100000, "On-disk INI file was immediately rewritten to safe 100,000ms floor");

    fs::remove(testIni);
}

void Test_OverDrive_BackupGatekeeper() {
    std::cout << "\n=== [TEST 7] Pre-Execution Game Backup Gatekeeper ===\n";

    std::wstring backupDir = L"Test_GTA3_Backup";
    std::wstring gameDir = L".";

    fs::remove_all(backupDir);

    TEST_ASSERT(OverDriveBackup::VerifyBackupIntegrity(backupDir, gameDir) == false, "Missing backup directory rejected by Gatekeeper");

    fs::create_directories(backupDir);
    std::ofstream f1(backupDir + L"/gta3.exe");
    f1 << "GTA3_EXE_TEST_DATA";
    f1.close();

    std::ofstream f2(backupDir + L"/default.ide");
    f2 << "DEFAULT_IDE_TEST_DATA";
    f2.close();

    std::vector<std::wstring> files = { L"gta3.exe", L"default.ide" };
    bool genSuccess = OverDriveBackup::GenerateManifest(backupDir, files);
    TEST_ASSERT(genSuccess == true, "Generated backup.manifest with SHA-256 hashes");

    bool valid = OverDriveBackup::VerifyBackupIntegrity(backupDir, gameDir);
    TEST_ASSERT(valid == true, "Gatekeeper confirmed cryptographic backup integrity");

    std::ofstream corrupt(backupDir + L"/gta3.exe", std::ios::app);
    corrupt << "CORRUPTED_MODIFIED_BYTES";
    corrupt.close();

    bool corruptedResult = OverDriveBackup::VerifyBackupIntegrity(backupDir, gameDir);
    TEST_ASSERT(corruptedResult == false, "Tampered/corrupted backup immediately rejected by Gatekeeper");

    fs::remove_all(backupDir);
}

void Test_OverDrive_VEH_ForensicLog() {
    std::cout << "\n=== [TEST 8] Vectored Exception Handling & Forensic Telemetry Logger ===\n";

    fs::remove("OverDrive.log");

    OverDriveTelemetry telemetry;
    telemetry.safetyState = "WAIVER_SIGNED_UNCAPPED_ACTIVE";
    telemetry.registeredSalt = "9F2A-B74C-11E0-SESSION";
    telemetry.activeBackup = "VERIFIED (Location: D:\\Games\\GTAIII_Backup_2026)";
    telemetry.laaEnabled = true;
    telemetry.heapAllocatedMB = 1842;
    telemetry.heapTotalMB = 4096;
    OverDriveVEH::SetTelemetry(telemetry);

    EXCEPTION_RECORD exRecord{};
    exRecord.ExceptionCode = 0xC0000005;
    exRecord.ExceptionAddress = reinterpret_cast<PVOID>(0x004A2F81);
    exRecord.NumberParameters = 2;
    exRecord.ExceptionInformation[0] = 0;
    exRecord.ExceptionInformation[1] = 0;

    CONTEXT ctx{};
    ctx.Eax = 0x00000180;
    ctx.Ebx = 0x028AFB10;
    ctx.Ecx = 0x00000000;
    ctx.Edx = 0x0055F102;
    ctx.Esi = 0x008F2214;
    ctx.Edi = 0x00000002;
    ctx.Ebp = 0x0019F870;
    ctx.Esp = 0x0019F860;
    ctx.Eip = 0x004A2F81;

    EXCEPTION_POINTERS ep{};
    ep.ExceptionRecord = &exRecord;
    ep.ContextRecord = &ctx;

    OverDriveVEH::WriteForensicCrashLog(&ep);

    TEST_ASSERT(fs::exists("OverDrive.log"), "OverDrive.log was generated");

    std::ifstream logFile("OverDrive.log");
    std::string content((std::istreambuf_iterator<char>(logFile)), std::istreambuf_iterator<char>());

    TEST_ASSERT(content.find("OVERDRIVE UNIVERSAL FORENSIC LOG v1.0") != std::string::npos, "Log header verified");
    TEST_ASSERT(content.find("0xC0000005 (EXCEPTION_ACCESS_VIOLATION_READ)") != std::string::npos, "Exception code verified");
    TEST_ASSERT(content.find("WAIVER_SIGNED_UNCAPPED_ACTIVE") != std::string::npos, "Safety state telemetry verified");
    TEST_ASSERT(content.find("9F2A-B74C-11E0-SESSION") != std::string::npos, "Registered waiver salt verified");
    TEST_ASSERT(content.find("4096 MB Virtual Address Space Enabled") != std::string::npos, "LAA telemetry verified");
    TEST_ASSERT(content.find("Null Pointer Dereference") != std::string::npos, "Root cause analysis verified");
}

void Test_PE_LAA_BitFlag() {
    std::cout << "\n=== [TEST 9] 4GB Large Address Aware (LAA) PE Header Modification ===\n";

    std::wstring dummyExe = L"Test_DummyPE.exe";

    IMAGE_DOS_HEADER dos{};
    dos.e_magic = IMAGE_DOS_SIGNATURE;
    dos.e_lfanew = sizeof(IMAGE_DOS_HEADER);

    IMAGE_NT_HEADERS32 nt{};
    nt.Signature = IMAGE_NT_SIGNATURE;
    nt.FileHeader.Machine = IMAGE_FILE_MACHINE_I386;
    nt.FileHeader.Characteristics = IMAGE_FILE_EXECUTABLE_IMAGE | IMAGE_FILE_32BIT_MACHINE;

    std::ofstream out(dummyExe, std::ios::binary);
    out.write(reinterpret_cast<const char*>(&dos), sizeof(dos));
    out.write(reinterpret_cast<const char*>(&nt), sizeof(nt));
    out.close();

    std::ifstream in1(dummyExe, std::ios::binary);
    IMAGE_DOS_HEADER d1{};
    IMAGE_NT_HEADERS32 n1{};
    in1.read(reinterpret_cast<char*>(&d1), sizeof(d1));
    in1.read(reinterpret_cast<char*>(&n1), sizeof(n1));
    in1.close();
    TEST_ASSERT((n1.FileHeader.Characteristics & IMAGE_FILE_LARGE_ADDRESS_AWARE) == 0, "LAA flag is initially 0 (2GB limit)");

    HANDLE hFile = CreateFileW(dummyExe.c_str(), GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
    SetFilePointer(hFile, dos.e_lfanew, NULL, FILE_BEGIN);
    IMAGE_NT_HEADERS32 nToPatch{};
    DWORD dwRead = 0;
    ReadFile(hFile, &nToPatch, sizeof(nToPatch), &dwRead, NULL);
    nToPatch.FileHeader.Characteristics |= IMAGE_FILE_LARGE_ADDRESS_AWARE;
    SetFilePointer(hFile, dos.e_lfanew, NULL, FILE_BEGIN);
    DWORD dwWritten = 0;
    WriteFile(hFile, &nToPatch, sizeof(nToPatch), &dwWritten, NULL);
    CloseHandle(hFile);

    std::ifstream in2(dummyExe, std::ios::binary);
    IMAGE_DOS_HEADER d2{};
    IMAGE_NT_HEADERS32 n2{};
    in2.read(reinterpret_cast<char*>(&d2), sizeof(d2));
    in2.read(reinterpret_cast<char*>(&n2), sizeof(n2));
    in2.close();

    TEST_ASSERT((n2.FileHeader.Characteristics & IMAGE_FILE_LARGE_ADDRESS_AWARE) == 0x0020, "IMAGE_FILE_LARGE_ADDRESS_AWARE (0x0020) successfully applied to PE Header");

    fs::remove(dummyExe);
}

void Test_Milestones_HUD_Archetype_Waiver() {
    std::cout << "\n=== [TEST 10] F9 Telemetry HUD, Archetype Spawner & Machine-Salted Waiver ===\n";

    // 1. Telemetry HUD formatting
    TelemetrySnapshot snap;
    snap.districtName = "Bedford Point";
    snap.streetName = "Bedford Point Grand Avenue";
    snap.targetLoadTier = 100;
    snap.dayName = "Monday";
    snap.phaseName = "Lunchtime Drift (12:00-13:30)";
    snap.activeGhostPeds = 1024;
    snap.totalGhostBytes = 1024 * 16;
    snap.uncappedActive = false;

    TelemetryHUD::Instance().SetVisible(true);
    std::string hud = TelemetryHUD::Instance().FormatHudOverlay(snap);
    TEST_ASSERT(hud.find("~b~LibertyLife") != std::string::npos, "Telemetry HUD uses Rockstar ~b~ color token");
    TEST_ASSERT(hud.find("100 peds/street") != std::string::npos, "Telemetry HUD displays 100 peds/street load tier");
    TEST_ASSERT(hud.find("SAFE_CLAMPED") != std::string::npos, "Telemetry HUD displays OverDrive safety state");

    // 2. Archetype Spawner model resolution
    GhostPedestrian16 ghost{};
    ghost.archetypeID = ARCHETYPE_CIVILIAN_MALE;
    TEST_ASSERT(ArchetypeSpawner::ResolveScheduledModel(ghost, DISTRICT_PORTLAND_HARBOR, PHASE_COMMUTE_MORNING) == 53,
                "Portland Harbor morning commute resolves to Dockworker model (53)");
    TEST_ASSERT(ArchetypeSpawner::ResolveScheduledModel(ghost, DISTRICT_TORRINGTON, PHASE_WORK_MORNING) == 59,
                "Torrington work hours resolve to Corporate Suit model (59)");
    TEST_ASSERT(ArchetypeSpawner::ResolveScheduledModel(ghost, DISTRICT_RED_LIGHT_ZONE, PHASE_WEEKEND_LEISURE) == 39,
                "Red Light weekend leisure resolves to Nightclubber model (39)");

    // 3. Machine-Salted OverDrive_SessionKey Waiver
    std::string key = OverDriveWaiver::GenerateMachineSessionKey();
    TEST_ASSERT(key.find("-SESSION") != std::string::npos, "Machine-salted session key generated in XXXX-XXXX-XXXX-SESSION format");
    TEST_ASSERT(OverDriveWaiver::ValidateSessionKey(key) == true, "Valid machine-salted session key accepted");
    TEST_ASSERT(OverDriveWaiver::ValidateSessionKey("0000-0000-0000-SESSION") == false, "Forged session key rejected");
}

void Test_Phase1_IslandBudget_Hysteresis_Timeout() {
    std::cout << "\n=== [TEST 11] Phase 1: Per-Island 200/600 Budget, 65/35 Split, 95m/115m Hysteresis & Timeout z ===\n";

    // 1. Active Island detection
    TEST_ASSERT(DetectActiveIsland(1200.0f, -600.0f) == ISLAND_PORTLAND, "Portland coordinates map to ISLAND_PORTLAND");
    TEST_ASSERT(DetectActiveIsland(200.0f, -800.0f) == ISLAND_STAUNTON, "Staunton coordinates map to ISLAND_STAUNTON");
    TEST_ASSERT(DetectActiveIsland(-900.0f, 100.0f) == ISLAND_SHORESIDE, "Shoreside coordinates map to ISLAND_SHORESIDE");

    // 2. Per-island 800-citizen budget (200 3D / 600 2D) & 65/35 Working vs Standby ratio
    SpatialDistrictManager mgr;
    GhostPedestrianPool pool;
    pool.InitializeDefaultCitizens(mgr.GetDefaultWaypoints(), GhostPedestrianPool::ISLAND_TOTAL_BUDGET);
    TEST_ASSERT(pool.GetActiveCount() == 800, "Active island pool seeded with 800 citizens (200 3D + 600 2D budget)");
    TEST_ASSERT(pool.GetWorkingClassCount() == 520, "Exactly 65% (520 / 800) assigned to Working Class");
    TEST_ASSERT(pool.GetStandbyClassCount() == 280, "Exactly 35% (280 / 800) assigned to Standby Class");

    // 3. 95m / 115m Hysteresis ring test
    std::vector<TransitNode> localNodes = {
        { 1, 0.0f, 0.0f, 10.0f, DISTRICT_BEDFORD_POINT },
        { 2, 100.0f, 0.0f, 10.0f, DISTRICT_BEDFORD_POINT }
    };
    GhostPedestrianPool hPool;
    hPool.InitializeDefaultCitizens(localNodes, 10);
    // Move all peds to (0, 0) and test player at 80m (inside 95m -> reconstitute)
    for (size_t i = 0; i < 10; ++i) {
        auto* p = hPool.GetPed(i);
        p->currentX = CompressCoord(0.0f);
        p->currentY = CompressCoord(0.0f);
    }
    std::vector<GhostPedestrian16> spawned;
    hPool.CheckReconstitution(80.0f, 0.0f, 200, spawned);
    TEST_ASSERT(hPool.GetReconstitutedCount() == 10, "Peds within 95m reconstitute to 3D");

    // Player moves to 105m (inside 95m-115m hysteresis buffer -> remain 3D, no flicker)
    size_t deallocMid = hPool.DeallocateBeyondHysteresis(105.0f, 0.0f);
    TEST_ASSERT(deallocMid == 0 && hPool.GetReconstitutedCount() == 10, "Peds at 105m remain 3D inside 95m/115m hysteresis buffer");

    // Player moves to 125m (beyond 115m -> convert back to 2D)
    size_t deallocFar = hPool.DeallocateBeyondHysteresis(125.0f, 0.0f);
    TEST_ASSERT(deallocFar == 10 && hPool.GetReconstitutedCount() == 0, "Peds beyond 115m cleanly deallocate back to 2D");

    // 4. Per-stretch predetermined timeout z watchdog test
    std::vector<TransitNode> farNodes = {
        { 1, 0.0f, 0.0f, 10.0f, DISTRICT_PORTLAND_HARBOR },
        { 2, 1000.0f, 0.0f, 10.0f, DISTRICT_PORTLAND_HARBOR }
    };
    GhostPedestrianPool tPool;
    tPool.InitializeDefaultCitizens(farNodes, 4);
    // Force stretch timeout to 15s and simulate stuck ped for 20s
    for (size_t i = 0; i < 4; ++i) {
        auto* p = tPool.GetPed(i);
        p->stretchTimeoutSec = 15;
        p->departureTime = 0;
    }
    tPool.UpdateVirtualTransit(20.0f, 10, farNodes);
    TEST_ASSERT(tPool.GetRecycledTimeoutCount() > 0, "Per-stretch timeout z watchdog recycled stuck off-screen NPCs");
}

void Test_VerboseDebug_RaycastsAndStretchBreakdown() {
    std::cout << "\n=== [TEST 12] Granular Whisker Raycast Counters & Footpath Stretch Breakdown ===\n";

    std::vector<TransitNode> nodes = {
        { 101, 100.0f, 100.0f, 15.0f, DISTRICT_PORTLAND_HARBOR },
        { 102, 140.0f, 100.0f, 15.0f, DISTRICT_PORTLAND_HARBOR }
    };
    GhostPedestrianPool pool;
    pool.InitializeDefaultCitizens(nodes, 10);

    // Place 2 peds within 1.0m of each other inside 95m bubble to trigger +-30 deg whisker probes
    auto* p0 = pool.GetPed(0);
    auto* p1 = pool.GetPed(1);
    p0->currentX = CompressCoord(100.0f);
    p0->currentY = CompressCoord(100.0f);
    p1->currentX = CompressCoord(100.8f);
    p1->currentY = CompressCoord(100.0f);

    std::vector<GhostPedestrian16> spawned;
    pool.CheckReconstitution(100.0f, 100.0f, 200, spawned);
    pool.EvaluateWhiskerRaycasts(nodes);

    const auto& stats = pool.GetRaycastStats();
    TEST_ASSERT(stats.totalFired >= 4, "Whisker raycasts fired (+30 and -30 deg) for close 3D peds");

    auto stretches = pool.GetStretchBreakdown(nodes);
    uint32_t sumPeds = 0;
    for (const auto& st : stretches) sumPeds += st.totalPeds;
    TEST_ASSERT(stretches.size() == 2 && sumPeds == 10, "Footpath stretch breakdown accurately accounts for all 10 peds");

    // Verify 2DPedDB save & reload + active-island filtering
    SpatialDistrictManager distMgr;
    auto portlandNodes = distMgr.GetWaypointsForIsland(ISLAND_PORTLAND);
    TEST_ASSERT(!portlandNodes.empty(), "Active-island waypoint filter returns Portland-only nodes");

    fs::remove("Test_2DPedDB.bin");
    TEST_ASSERT(pool.SaveToDB("Test_2DPedDB.bin", ISLAND_PORTLAND) == true, "2DPedDB binary table saved cleanly");

    GhostPedestrianPool reloaded;
    TEST_ASSERT(reloaded.LoadFromDB("Test_2DPedDB.bin", ISLAND_PORTLAND) == true, "2DPedDB binary table reloaded for matching island");
    TEST_ASSERT(reloaded.GetActiveCount() == 10, "2DPedDB preserved exact citizen count");
    TEST_ASSERT(reloaded.LoadFromDB("Test_2DPedDB.bin", ISLAND_STAUNTON) == false, "2DPedDB rejects mismatched island");
    fs::remove("Test_2DPedDB.bin");

    // Verify human-readable 2DPedDB CSV spreadsheet export
    fs::remove("Test_2DPedDB.csv");
    auto areaLookup = [](float x, float y, void* ctx) -> const char* {
        auto* m = static_cast<const SpatialDistrictManager*>(ctx);
        const AABB3D* d = m->FindDistrictByPoint2D(x, y);
        return d ? d->name : nullptr;
    };
    TEST_ASSERT(pool.SaveToCSV("Test_2DPedDB.csv", ISLAND_PORTLAND, areaLookup, &distMgr) == true, "2DPedDB CSV spreadsheet exported");
    std::string csvStr;
    {
        std::ifstream csvIn("Test_2DPedDB.csv");
        csvStr.assign((std::istreambuf_iterator<char>(csvIn)), std::istreambuf_iterator<char>());
    }
    TEST_ASSERT(csvStr.find("PedID,T_start,T_TimeOut,PedLocation,PedGnrlArea,ConsumedMem") != std::string::npos,
                "2DPedDB CSV contains requested spreadsheet columns");
    TEST_ASSERT(csvStr.find("16 B") != std::string::npos, "2DPedDB CSV logs 16 B consumed memory per ped");
    fs::remove("Test_2DPedDB.csv");
}

void Test_ProcessTelemetry_MemoryAndGraph() {
    std::cout << "\n=== [TEST 13] Process Telemetry, RAM Tracking & Graph Generation ===\n";

    fs::remove("LibertyLife_Process.log");
    fs::remove("LibertyLife_Telemetry_Graph.html");

    ProcessTelemetry::Instance().OnSessionStart(true);
    ProcessTelemetry::Instance().RecordSample(45, 755, 12);
    ProcessTelemetry::Instance().RecordSample(100, 700, 36);
    ProcessTelemetry::Instance().OnSessionEnd();

    TEST_ASSERT(fs::exists("LibertyLife_Process.log"), "LibertyLife_Process.log generated with start/end & RAM samples");
    TEST_ASSERT(fs::exists("LibertyLife_Telemetry_Graph.html"), "LibertyLife_Telemetry_Graph.html SVG graph generated");

    std::string procStr;
    {
        std::ifstream procLog("LibertyLife_Process.log");
        procStr.assign((std::istreambuf_iterator<char>(procLog)), std::istreambuf_iterator<char>());
    }
    TEST_ASSERT(procStr.find("[EXECUTABLE SESSION START]") != std::string::npos, "Session start block recorded");
    TEST_ASSERT(procStr.find("[EXECUTABLE SESSION END]") != std::string::npos, "Session end block recorded");
    TEST_ASSERT(procStr.find("[ASCII RAM CONSUMPTION GRAPH") != std::string::npos, "ASCII RAM graph generated");

    std::string htmlStr;
    {
        std::ifstream htmlFile("LibertyLife_Telemetry_Graph.html");
        htmlStr.assign((std::istreambuf_iterator<char>(htmlFile)), std::istreambuf_iterator<char>());
    }
    TEST_ASSERT(htmlStr.find("<svg") != std::string::npos && htmlStr.find("<polyline") != std::string::npos, "HTML SVG polyline chart verified");

    fs::remove("LibertyLife_Process.log");
    fs::remove("LibertyLife_Telemetry_Graph.html");
}

void Test_FullMapCoverage_And_2DPedDBPolish() {
    std::cout << "\n=== [TEST 14] Full 3-Island Map Coverage & 2DPedDB Polish ===\n";
    SpatialDistrictManager sdm;

    const AABB3D* trenton = sdm.FindDistrictByPoint(1180.0f, -1020.0f, 15.0f);
    TEST_ASSERT(trenton != nullptr && trenton->districtId == DISTRICT_TRENTON, "Portland Trenton district mapped");

    const AABB3D* belleville = sdm.FindDistrictByPoint(80.0f, -280.0f, 25.0f);
    TEST_ASSERT(belleville != nullptr && belleville->districtId == DISTRICT_BELLEVILLE_PARK, "Staunton Belleville Park district mapped");

    const AABB3D* airport = sdm.FindDistrictByPoint(-1200.0f, -700.0f, 15.0f);
    TEST_ASSERT(airport != nullptr && airport->districtId == DISTRICT_FRANCIS_AIRPORT, "Shoreside Francis International Airport mapped");

    const AABB3D* cedarGrove = sdm.FindDistrictByPoint(-900.0f, 450.0f, 35.0f);
    TEST_ASSERT(cedarGrove != nullptr && cedarGrove->districtId == DISTRICT_CEDAR_GROVE, "Shoreside Cedar Grove mapped");

    auto shoresideNodes = sdm.GetWaypointsForIsland(ISLAND_SHORESIDE);
    TEST_ASSERT(shoresideNodes.size() >= 6, "Shoreside Vale has dedicated waypoint network");
    bool allShoreside = true;
    for (const auto& n : shoresideNodes) {
        if (DetectActiveIsland(n.x, n.y) != ISLAND_SHORESIDE) {
            allShoreside = false;
            break;
        }
    }
    TEST_ASSERT(allShoreside, "All Shoreside waypoints stay strictly on ISLAND_SHORESIDE");

    GhostPedestrianPool pool;
    pool.InitializeDefaultCitizens(shoresideNodes, 20);
    const std::string csvPath = "Test_2DPedDB_Polished.csv";
    TEST_ASSERT(pool.SaveToCSV(csvPath, ISLAND_SHORESIDE, nullptr, nullptr), "Polished 2DPedDB CSV exported");

    std::string csvContent;
    {
        std::ifstream f(csvPath);
        csvContent.assign((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    }
    TEST_ASSERT(csvContent.find("ConsumedMem,Class,Mode,TargetNode") != std::string::npos,
                "2DPedDB CSV includes Class, Mode, and TargetNode columns");
    TEST_ASSERT(csvContent.find(",Working,") != std::string::npos || csvContent.find(",Standby,") != std::string::npos,
                "2DPedDB CSV records citizen class");
    fs::remove(csvPath);
}

void Test_CurbSafeRoadBlockAndCrosswalkGates() {
    std::cout << "\n=== [TEST 15] Curb-Safe Road Block Zone, Curb Slide & Crosswalk Gates ===\n";
    SpatialDistrictManager sdm;

    // 1. Crosswalk Gate Whitelist check
    TEST_ASSERT(sdm.IsPointInCrosswalkGate(900.0f, -455.0f, 18.0f), "Red Light Crossing whitelisted as crosswalk gate");
    TEST_ASSERT(!sdm.IsPointInCrosswalkGate(820.0f, -520.0f, 18.0f), "Mid-block road is NOT a crosswalk gate");

    // 2. Curb Slide projection removes roadward velocity while preserving parallel sidewalk velocity
    float outVx = 0.0f, outVy = 0.0f;
    // Ped at (0, 2.5), road at (0, 0), sidewalk at (0, 4.0); ped moving diagonally (+1.0 along curb, -0.5 toward road)
    bool clamped = SpatialDistrictManager::ProjectCurbSafeVelocity(
        0.0f, 2.5f,
        1.0f, -0.5f,
        0.0f, 0.0f,
        0.0f, 4.0f,
        false,
        outVx, outVy
    );
    TEST_ASSERT(clamped, "Roadward velocity component clamped at curb");
    TEST_ASSERT(std::abs(outVx - 1.0f) < 0.01f, "Curb-parallel velocity preserved for smooth curb slide");
    TEST_ASSERT(outVy >= 0.0f, "Roadward Y velocity eliminated/projected inward");

    // 3. Crosswalk Gate exempts ped from road-bed clamp
    float gateVx = 0.0f, gateVy = 0.0f;
    bool gateClamped = SpatialDistrictManager::ProjectCurbSafeVelocity(
        0.0f, 2.5f,
        1.0f, -0.5f,
        0.0f, 0.0f,
        0.0f, 4.0f,
        true,
        gateVx, gateVy
    );
    TEST_ASSERT(!gateClamped && std::abs(gateVy - (-0.5f)) < 0.01f,
                "Crosswalk gate whitelist allows crossing road cleanly");

    // 4. Hard recovery: ped already closer to road center than sidewalk gets steered back even if moving away from road center
    float recVx = 0.0f, recVy = 0.0f;
    bool recClamped = SpatialDistrictManager::ProjectCurbSafeVelocity(
        0.0f, 1.0f,
        0.0f, 0.2f,
        0.0f, 0.0f,
        0.0f, 4.0f,
        false,
        recVx, recVy
    );
    TEST_ASSERT(recClamped && recVy > 0.0f,
                "Ped on roadbed (closer to road than sidewalk) is steered back to sidewalk");
}

void Test_VehiclePersistenceGuard() {
    std::cout << "\n=== [TEST 16] Carjacked & Player-Owned Vehicle Persistence ===\n";
    TEST_ASSERT(GTA3Engine::ShouldPreservePlayerVehicle(true, false, 100.0f),
                "Player-owned vehicle within 250m is preserved when camera turns away");
    TEST_ASSERT(GTA3Engine::ShouldPreservePlayerVehicle(false, true, 25.0f),
                "Vehicle currently being carjacked is preserved");
    TEST_ASSERT(!GTA3Engine::ShouldPreservePlayerVehicle(false, false, 100.0f),
                "Unowned ambient traffic can despawn normally");
    TEST_ASSERT(!GTA3Engine::ShouldPreservePlayerVehicle(true, false, 300.0f * 300.0f),
                "Player-owned vehicle beyond 250m despawns to avoid pool exhaustion");

    // Verify INI config overrides street target load when passed to CalculateDynamicStreetLoad
    LibertyLifeConfig customCfg{};
    customCfg.dynamicStreetDensity = false;
    customCfg.standardRoadTargetLoad = 77;
    SpatialDistrictManager sdm;
    TEST_ASSERT(sdm.CalculateDynamicStreetLoad(nullptr, PHASE_WORK_MORNING, false, &customCfg) == 77,
                "INI standardRoadTargetLoad respected when dynamicStreetDensity is disabled");

    // Verify OverDrive Hang Watchdog threshold logic
    TEST_ASSERT(!OverDriveVEH::ShouldTriggerHangWatchdog(14999, 15000),
                "Hang Watchdog does not fire before timeout");
    TEST_ASSERT(OverDriveVEH::ShouldTriggerHangWatchdog(15000, 15000),
                "Hang Watchdog fires when unresponsive >= hangTimeoutMs");
    TEST_ASSERT(!OverDriveVEH::ShouldTriggerHangWatchdog(60000, 0),
                "Hang Watchdog stays disabled when hangTimeoutMs is 0");
}

void Test_Phase1_BusTransitService() {
    std::cout << "\n=== [TEST 17] Phase 1 Bus Transit Routes, Stop Dwell & Passenger Boarding ===\n";
    BusTransitManager busMgr;
    busMgr.InitializeDefaultRoutes();

    TEST_ASSERT(busMgr.GetActiveBusCount(ISLAND_PORTLAND) == 1 &&
                busMgr.GetActiveBusCount(ISLAND_STAUNTON) == 1 &&
                busMgr.GetActiveBusCount(ISLAND_SHORESIDE) == 1,
                "All 3 Liberty City islands have active BusTransit routes");

    const BusStop* portStop = busMgr.FindNearestStop(ISLAND_PORTLAND, 920.0f, -680.0f, 10.0f);
    TEST_ASSERT(portStop != nullptr && portStop->name == "Chinatown Market",
                "Nearest Portland bus stop resolves to Chinatown Market");

    // Seed a waiting 2D citizen at Chinatown Market stop (920, -680)
    GhostPedestrianPool pool;
    pool.DespawnAndStore(920.0f, -680.0f, ARCHETYPE_CIVILIAN_MALE, PHASE_WORK_MORNING, 2);
    GhostPedestrian16* seeded = pool.GetPed(0);
    if (seeded) {
        seeded->transitFlags = TRANSIT_ACTIVE | TRANSIT_WAITING_BUS | TRANSIT_WORKING_CLASS;
    }

    // Advance Portland Loop until it arrives at Chinatown Market stop (stop[1]) and boards waiter
    for (int step = 0; step < 80; ++step) {
        busMgr.Update(1.0f, ISLAND_PORTLAND, pool, 600.0f + step);
        if (busMgr.GetTotalBoarded() > 0) break;
    }

    TEST_ASSERT(busMgr.GetTotalBoarded() == 1,
                "Waiting 2D citizen boarded Portland Loop at Chinatown Market");
    TEST_ASSERT(busMgr.GetTotalOnboard(ISLAND_PORTLAND) == 1,
                "Bus onboard passenger count incremented to 1");
    TEST_ASSERT(pool.GetPed(0) != nullptr && (pool.GetPed(0)->transitFlags & TRANSIT_WAITING_BUS) == 0,
                "Boarded citizen cleared TRANSIT_WAITING_BUS flag and moved toward next stop");

    // Dwell 6+ seconds and continue to Red Light District so passenger disembarks
    for (int step = 0; step < 40; ++step) {
        busMgr.Update(1.0f, ISLAND_PORTLAND, pool, 700.0f + step);
        if (busMgr.GetTotalDisembarked() > 0) break;
    }
    TEST_ASSERT(busMgr.GetTotalDisembarked() >= 1,
                "Boarded passenger disembarked cleanly at downstream bus stop");

    // 3D Coach/Bus reconstitution & 95m/115m hysteresis checks
    TEST_ASSERT(BusTransitManager::ShouldReconstituteBus3D(90.0f * 90.0f),
                "Bus within 95m triggers 3D reconstitution");
    TEST_ASSERT(!BusTransitManager::ShouldDeallocateBus3D(105.0f * 105.0f),
                "Bus at 105m stays 3D inside 95m/115m hysteresis buffer");
    TEST_ASSERT(BusTransitManager::ShouldDeallocateBus3D(120.0f * 120.0f),
                "Bus beyond 115m cleanly deallocates back to 2D");
}

void Test_CityEvents_Weather_Surges_Nightlife() {
    std::cout << "\n=== [TEST 18] Weather-Reactive Crowds, Commuter Surges & Nightlife Clustering ===\n";
    CityEventsManager events;
    events.Initialize();

    TEST_ASSERT(std::abs(CityEventsManager::GetWeatherDensityMultiplier(WeatherType::RAINY, 0.8f) - 0.50f) < 0.01f,
                "Rainy weather halves sidewalk crowd density (0.50x)");
    TEST_ASSERT(std::abs(CityEventsManager::GetWeatherWalkSpeedMultiplier(WeatherType::RAINY, 0.8f) - 1.30f) < 0.01f,
                "Rainy weather increases ped walk speed (1.30x)");

    GhostPedestrianPool pool;
    size_t surgeCount = events.EvaluateCommuterSurge(960.0f, -210.0f, ISLAND_PORTLAND, PHASE_COMMUTE_MORNING, 500.0f, pool);
    TEST_ASSERT(surgeCount == 5 && events.GetTotalSurgesTriggered() == 1,
                "Morning rush near Hepburn Heights El-Train triggers 5-ped commuter surge");

    std::string hubName;
    TEST_ASSERT(events.IsInNightlifeClusterZone(915.0f, -425.0f, ISLAND_PORTLAND, PHASE_EVENING_LEISURE, &hubName) &&
                hubName == "Red Light Sex Club Seven",
                "Nightlife cluster zone active outside Red Light Sex Club Seven");
    TEST_ASSERT(!events.IsInNightlifeClusterZone(915.0f, -425.0f, ISLAND_PORTLAND, PHASE_WORK_MORNING),
                "Nightlife cluster zone inactive during morning work hours");
}

void Test_FootpathDB_And_360Radius() {
    std::cout << "\n=== [TEST 19] FootpathDB Path Validation, Rerouting & 360-Degree Ped Retention ===\n";
    FootpathDB fpdb;
    // Build a small block: Side A (100 -> 101), Side B (200 -> 201)
    // Direct link 100 <-> 200 is mid-block JAYWALK (forbidden); 101 <-> 201 is TRAFFIC LIGHT crossing (allowed!)
    fpdb.AddNode({ 100, ISLAND_PORTLAND, 10.0f,  0.0f, 10.0f, 0, {} });
    fpdb.AddNode({ 101, ISLAND_PORTLAND, 10.0f, 30.0f, 10.0f, 0, {} });
    fpdb.AddNode({ 200, ISLAND_PORTLAND, 24.0f,  0.0f, 10.0f, 0, {} });
    fpdb.AddNode({ 201, ISLAND_PORTLAND, 24.0f, 30.0f, 10.0f, 0, {} });
    fpdb.AddUndirectedEdge(100, 101, LINK_SIDEWALK);
    fpdb.AddUndirectedEdge(200, 201, LINK_SIDEWALK);
    fpdb.AddUndirectedEdge(100, 200, LINK_JAYWALK_ROAD);
    fpdb.AddUndirectedEdge(101, 201, LINK_CROSSWALK_LIGHT);

    std::vector<int32_t> submittedX = { 100, 200 };
    std::vector<int32_t> safePath;
    bool rerouted = false;
    bool ok = fpdb.ValidateAndReroutePath(submittedX, safePath, rerouted);
    TEST_ASSERT(ok && rerouted,
                "Mid-block jaywalk path X rejected and rerouted via FootpathDB");
    TEST_ASSERT(safePath.size() == 4 &&
                safePath[0] == 100 && safePath[1] == 101 && safePath[2] == 201 && safePath[3] == 200,
                "Rerouted path walks sidewalk (100->101) -> traffic light (101->201) -> destination (200)");
    TEST_ASSERT(fpdb.GetStats().pathsRejected == 1 && fpdb.GetStats().pathsRerouted == 1,
                "FootpathDB rejection and reroute telemetry incremented");

    // 360-degree radius retention checks (replaces camera-cone despawn, reserves headroom above 80 slots)
    TEST_ASSERT(GTA3Engine::ShouldRetainPedIn360Radius(-80.0f, -60.0f, 65),
                "Behind-camera ped at 100m (360-deg radius) retained when pool < 80");
    TEST_ASSERT(!GTA3Engine::ShouldRetainPedIn360Radius(-100.0f, -80.0f, 65),
                "Ped beyond 115m 360-deg radius allowed to despawn into 2DPedDB");
    TEST_ASSERT(!GTA3Engine::ShouldRetainPedIn360Radius(-10.0f, -10.0f, 85),
                "Retention cap (>= 80 slots) releases ped so forward streets always keep spawn headroom");
}

int main() {
    std::cout << std::unitbuf;
    std::cout << "====================================================================\n";
    std::cout << "  LibertyLife & OverDrive Runtime Subsystem Test Harness\n";
    std::cout << "  Automated Verification with Dynamic Street Density (100 peds/street)\n";
    std::cout << std::unitbuf;
    std::cout << "====================================================================\n";

    Test_GhostPedestrian16_SizeAndPacking();
    Test_GhostPedestrianPool_CapacityAndMovement();
    Test_TemporalScheduler_Modulo7();
    Test_AABB_SpatialCorridors();
    Test_DynamicStreetLoads_100PerAvenue();
    Test_OverDrive_ClampingAndImmediateDiskRewrite();
    Test_OverDrive_BackupGatekeeper();
    Test_OverDrive_VEH_ForensicLog();
    Test_PE_LAA_BitFlag();
    Test_Milestones_HUD_Archetype_Waiver();
    Test_Phase1_IslandBudget_Hysteresis_Timeout();
    Test_VerboseDebug_RaycastsAndStretchBreakdown();
    Test_ProcessTelemetry_MemoryAndGraph();
    Test_FullMapCoverage_And_2DPedDBPolish();
    Test_CurbSafeRoadBlockAndCrosswalkGates();
    Test_VehiclePersistenceGuard();
    Test_Phase1_BusTransitService();
    Test_CityEvents_Weather_Surges_Nightlife();
    Test_FootpathDB_And_360Radius();

    std::cout << "\n====================================================================\n";
    std::cout << "  TEST SUMMARY: " << g_passedTests << " / " << g_totalTests << " tests passed ("
              << (g_passedTests * 100 / g_totalTests) << "%)\n";
    std::cout << "====================================================================\n";

    return (g_passedTests == g_totalTests) ? 0 : 1;
}
