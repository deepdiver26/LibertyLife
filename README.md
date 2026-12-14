# LibertyLife & OverDrive Runtime Subsystem
### Grand Theft Auto III (RenderWare v3.x, Win32 / x86 Architecture)
**Author / Engineering Lead:** SevSaan  
**Distribution Channel:** Inno Setup Native Executable Pipeline  
**Document Classification:** Internal Technical Design Document (TDD) Implementation  

---

## 🚀 Architectural Overview

LibertyLife replaces the primitive ephemeral spawning mechanics of vanilla GTA III with a deterministic, lightweight urban transit simulation built in native C++ (`LibertyLife.asi`), governed by the **OverDrive** diagnostic and crash-shield subsystem.

```
                           +---------------------------------------+
                           |     Modulo-7 Real-Time Game Clock     |
                           |  (Mon, Tue, Wed, Thu, Fri, Sat, Sun)  |
                           +---------------------------------------+
                                               │
                  ┌────────────────────────────┴────────────────────────────┐
                  ▼                                                         ▼
+------------------------------------+                    +------------------------------------+
|   Industrial / Commercial Corridors|                    |       Red-Light / Leisure Zones    |
|  (Portland Harbor, Torrington)     |                    |       (Hepburn Heights, Shore)     |
|  Peak: 07:00 - 09:30 & 17:00       |                    |       Peak: 22:00 - 04:00          |
+------------------------------------+                    +------------------------------------+
                  │                                                         │
                  └────────────────────────────┬────────────────────────────┘
                                               ▼
                           +---------------------------------------+
                           |      Active Simulation Dispatcher     |
                           +---------------------------------------+
                                 │                           │
            In Visual Frustum    │                           │    Beyond View Cone
                                 ▼                           ▼
                  +----------------------+           +-------------------------------+
                  | Full RenderWare Ped  |           | 16-Byte Ghost Pedestrian Pool |
                  | (Colliders, Anims,   |           | (Compressed Coordinate Vector,|
                  |  Skeletal Bones)     |           |  Schedule ID, Route Target)   |
                  +----------------------+           +-------------------------------+
```

---

## 📦 Subsystems & Implemented Modules

### 1. 16-Byte Ghost Pedestrian Pool (`GhostPedestrian16`)
- Memory footprint: **Exactly 16 bytes per citizen** (`static_assert(sizeof(GhostPedestrian16) == 16)`).
- 512+ off-screen citizens navigating Liberty City simultaneously in under 8 KB of RAM.
- Coordinate compression: Sub-decimeter (6.25 cm) fixed-point mapping over [-2048, 2048] world bounds.
- Dynamic frustum arbitration & proximity reconstitution when the player approaches within 75 meters.

### 2. Modulo-7 Temporal Routine Scheduler
- Tracks a 7-day cyclical calendar (Monday through Sunday) linked to the GTA III day-night cycle.
- Clock ratio: 1 real-world second = 1 in-game minute; 24 real minutes = 1 in-game day.
- Shift schedules:
  - **07:00–09:30:** Morning Commute (Saint Mark's / Hepburn Heights -> Portland Harbor / Industrial).
  - **12:00–13:30:** Lunchtime Drift (Offices -> Diners and street vendors).
  - **17:00–19:30:** Evening Egress (Industrial -> Residential).
  - **Weekend Shift (Fri 22:00–Sun):** Factories empty completely; Red-Light / Leisure density increases up to +300%.

### 3. Axis-Aligned Bounding Box (AABB) Spatial Corridors
- Hierarchical 3D spatial volumes covering Portland, Staunton Island, and Shoreside Vale.
- District transition gates with SIMD/fast pointer arithmetic (no CLEO/.scm script bloat).
- Dynamic pedestrian archetype selection (Dockworkers, Corporate Suits, Mafia, Triads, Diablos, Nightclubbers, Diners).

### 4. OverDrive Clamping Engine & "Hold Off Cowboy" Modal
- Floor enforcement: Traps `cPedTurnLNPCLott < 100,000 ms` (e.g. 1ms user setting).
- **Immediate on-disk overwrite:** Overwrites `LibertyLife.ini` on disk *before* displaying any UI.
- Displays Win32 Aero modal dialog with `MB_OKCANCEL | MB_ICONWARNING`:
  - `[ OK ]`: Boots with clamped safe values (100,000ms / 300,000ms).
  - `[ Cancel ]`: Immediately halts via `ExitProcess(0)`. Disk remains safe.

### 5. Pre-Execution Game Backup Gatekeeper
- Validates `GTA3_OverDrive_Backup/backup.manifest` against SHA-256 cryptographic hashes before enabling uncapped or experimental modes.
- Blocks execution cleanly with a system alert if tampered or missing.

### 6. Vectored Exception Handling (VEH) Forensic Logger (`OverDrive.log`)
- Intercepts fatal crashes (e.g., `0xC0000005` Access Violation).
- Captures 32-bit registers (`EAX, EBX, ECX, EDX, ESI, EDI, EBP, ESP, EIP`), faulting module, and base offset.
- Writes structured forensic traces with root-cause analysis to `OverDrive.log`.

### 7. Large Address Aware (LAA) 4GB Patcher
- `ApplyLAA.exe` directly patches `IMAGE_FILE_LARGE_ADDRESS_AWARE (0x0020)` into the PE header of `gta3.exe`.
- Unlocks 4 GB virtual address space on 64-bit Windows OS.

---

## 🛠️ Build & Test Results

```bash
# Compilation target: MSVC x86 (Win32), C++17
cmake -B build -G "Visual Studio 18 2026" -A Win32
cmake --build build --config Release
```

### Automated Verification Test Suite (`TestHarness.exe`)
```
====================================================================
  TEST SUMMARY: 45 / 45 tests passed (100%)
====================================================================
```
All 8 test suites passed:
- `Test_GhostPedestrian16_SizeAndPacking`: 16-byte memory footprint & fixed-point precision.
- `Test_GhostPedestrianPool_CapacityAndMovement`: 512 citizens in 8 KB, virtual movement, reconstitution.
- `Test_TemporalScheduler_Modulo7`: Calendar, day-night ratio, weekday/weekend multipliers, 5-minute lottery.
- `Test_AABB_SpatialCorridors`: 3D spatial partitioning and archetype lottery.
- `Test_OverDrive_ClampingAndImmediateDiskRewrite`: 1ms safety trip, memory clamp, and instant disk rewrite.
- `Test_OverDrive_BackupGatekeeper`: SHA-256 manifest check and tamper rejection.
- `Test_OverDrive_VEH_ForensicLog`: Register capture, telemetry logging, and forensic root cause.
- `Test_PE_LAA_BitFlag`: PE header bitwise OR with `0x0020`.

---

## 📂 Project Structure

```
LibertyLife/
├── CMakeLists.txt                # Win32 x86 build configuration
├── README.md                     # Technical documentation
├── include/
│   ├── AABBCorridor.h            # 3D AABB district partitioning & waypoints
│   ├── Config.h                  # INI parsing & serialization
│   ├── GhostPedestrian.h         # 16-byte packed struct & virtual pool
│   ├── LibertyLife.h             # Master subsystem coordinator
│   ├── OverDrive_Backup.h        # SHA-256 backup verification gatekeeper
│   ├── OverDrive_Clamping.h      # Safety floor & "Hold Off Cowboy" modal
│   ├── OverDrive_VEH.h           # Vectored exception handler & logger
│   └── Scheduler.h               # Modulo-7 temporal scheduler & clock
├── src/
│   ├── AABBCorridor.cpp          # Spatial indexing & archetype selection
│   ├── Config.cpp                # INI reader/writer
│   ├── DllMain.cpp               # Win32 ASI entry point & lifecycle hooks
│   ├── GhostPedestrian.cpp       # 16-byte packing, pool & virtual transit
│   ├── OverDrive_Backup.cpp      # Windows CryptoAPI SHA-256 engine
│   ├── OverDrive_Clamping.cpp    # Clamping & Win32 Aero modal implementation
│   ├── OverDrive_VEH.cpp         # Register dump, PEB walking & OverDrive.log
│   ├── RenderWareHook.cpp        # 5-minute lottery loop & engine tick
│   └── Scheduler.cpp             # 7-day cyclical calendar & commuter shifts
├── tools/
│   ├── ApplyLAA.cpp              # 4GB PE header patcher utility
│   └── BackupTool.cpp            # Automated backup creation & manifest tool
├── tests/
│   └── TestHarness.cpp           # 45-assertion automated test suite
├── installer/
│   └── LibertyLife_Installer.iss # Inno Setup native executable pipeline script
└── dist/
    ├── LibertyLife.ini           # Default runtime configuration
    ├── LICENSE.txt               # Source-Available with Deferred GPLv3 grant
    ├── source_LibertyLife.txt    # Consolidated single-file source distribution (D-Day release)
    └── bin/
        ├── ApplyLAA.exe          # Compiled 4GB patcher
        ├── BackupTool.exe        # Compiled backup tool
        ├── LibertyLife.asi       # Native compiled x86 ASI plugin
        ├── OverDrive.log         # Sample verified forensic crash log
        └── TestHarness.exe       # Verified test suite binary
```
