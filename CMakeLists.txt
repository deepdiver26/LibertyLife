cmake_minimum_required(VERSION 3.20)
project(LibertyLife VERSION 1.0.13 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Configure output directories
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/build/bin)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/build/bin)
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/build/lib)

# Statically link MSVC runtime library for maximum modding portability
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

include_directories(include)

# Common engine source files
set(CORE_SOURCES
    src/GhostPedestrian.cpp
    src/Scheduler.cpp
    src/AABBCorridor.cpp
    src/BusTransit.cpp
    src/CityEvents.cpp
    src/FootpathDB.cpp
    src/DebugMenu.cpp
    src/Config.cpp
    src/OverDrive_Clamping.cpp
    src/OverDrive_Backup.cpp
    src/OverDrive_VEH.cpp
    src/OverDrive_Waiver.cpp
    src/TelemetryHUD.cpp
    src/ArchetypeSpawner.cpp
    src/ProcessTelemetry.cpp
    src/RenderWareHook.cpp
)

# 1. LibertyLife.asi (Win32 Dynamic-Link Library / ASI Plugin)
add_library(LibertyLife SHARED
    src/DllMain.cpp
    ${CORE_SOURCES}
)

set_target_properties(LibertyLife PROPERTIES
    PREFIX ""
    SUFFIX ".asi"
    OUTPUT_NAME "LibertyLife"
)

target_link_libraries(LibertyLife PRIVATE
    kernel32
    user32
    advapi32
    psapi
)

# 1b. LibertyLife_Release.asi (Production build: no telemetry logging, minor crash logger only)
add_library(LibertyLife_Release SHARED
    src/DllMain.cpp
    ${CORE_SOURCES}
)

set_target_properties(LibertyLife_Release PROPERTIES
    PREFIX ""
    SUFFIX ".asi"
    OUTPUT_NAME "LibertyLife_Release"
)

target_compile_definitions(LibertyLife_Release PRIVATE LIBERTYLIFE_NO_TELEMETRY=1)

target_link_libraries(LibertyLife_Release PRIVATE
    kernel32
    user32
    advapi32
    psapi
)

# 2. ApplyLAA.exe (Standalone 4GB PE Header Patcher)
add_executable(ApplyLAA
    tools/ApplyLAA.cpp
)
target_link_libraries(ApplyLAA PRIVATE kernel32)

# 3. BackupTool.exe (Automated Backup & Manifest Utility)
add_executable(BackupTool
    tools/BackupTool.cpp
    src/OverDrive_Backup.cpp
)
target_link_libraries(BackupTool PRIVATE kernel32 advapi32)

# 3b. OverDrive.exe (CurseForge-style GTA III Parameter & Mod Utility GUI)
add_executable(OverDrive WIN32
    tools/OverDriveGUI.cpp
    src/Config.cpp
    src/OverDrive_Backup.cpp
    src/OverDrive_Waiver.cpp
)
target_link_libraries(OverDrive PRIVATE kernel32 user32 gdi32 shell32 comdlg32 ole32 advapi32)

# 4. TestHarness.exe (Comprehensive Test Suite)
add_executable(TestHarness
    tests/TestHarness.cpp
    ${CORE_SOURCES}
)
target_link_libraries(TestHarness PRIVATE
    kernel32
    user32
    advapi32
    psapi
)
