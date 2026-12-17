<p align="center">
  <img src="assets/LibertyLifeIndent.png" alt="LibertyLife Banner" width="640" />
</p>

<p align="center">
  <img src="assets/LibertyLifeLogo.png" alt="LibertyLife Logo" width="120" />
</p>

<h1 align="center">LibertyLife & OverDrive Runtime Subsystem</h1>

<p align="center">
  <strong>Living City Population &amp; Transit Simulation for Grand Theft Auto III (Win32 / x86, v1.0 &amp; v1.1)</strong><br/>
  Built in native C++17 (<code>LibertyLife.asi</code>) with main-thread RenderWare/GTA III engine hooks and OverDrive crash protection.
</p>

---

## Overview

**LibertyLife** replaces GTA III's ephemeral camera-cone pedestrian spawner with a persistent, schedule-driven city simulation—while keeping story missions, cops, and vehicle traffic intact.

Instead of despawning citizens into the void when you turn around, off-screen pedestrians transition seamlessly into a **16-byte 2D simulation pool** (`800` citizens per island in `12.5 KB` of RAM, zero video memory) and reconstitute back into 3D as you approach.

---

## Key Features (`v1.0.13`)

### 1. Living City Schedules & Citizen Classes
* **65% Working Class / 35% Standby Class:** Working citizens commute from residential districts at **07:00** to industrial/commercial hubs, drift toward food/market plazas at **Lunch** and **Dinner**, and return home around **18:00 (6 PM)**. Standby locals populate parks, neighborhoods, and nightlife strips.
* **Modulo-7 Weekly Cycle:** Synchronized with GTA III's live clock (`CClock`), tracking weekday rush hours vs. weekend leisure shifts.
* **Dynamic Street Density:** Open avenues and popular plazas (e.g., *Bedford Point Grand Avenue*, *Torrington Financial Plaza*, *Chinatown Market Plaza*, *Red Light Promenade*) scale up to **100 peds/street** at peak hours, while back-alleys scale down to `10`.

### 2. Per-Island `95m / 115m` Hysteresis & `16-Byte` 2D Pool
* **200 Visible 3D Peds + 600 Tracked 2D Peds** per island (`800` total, `12,800 bytes`).
* **Hysteresis Buffer:** Reconstitutes `2D → 3D` at `95m` and deallocates `3D → 2D` at `115m` to eliminate boundary pop-in/out flickering.
* **Per-Stretch Timeout (`z`):** Every footpath stretch computes a dynamic timeout; stuck off-screen 2D peds are recycled automatically.
* **`2DPedDB` Persistence:** Saves per-island state (`LibertyLife_2DPedDB_Portland.bin`, `Staunton.bin`, `Shoreside.bin`) plus a human-readable spreadsheet (`LibertyLife_2DPedDB.csv`).

### 3. Verified GTA III Engine Hooks (`v1.0` & `v1.1`)
* **`CGame::Process`:** Main-thread frame hook driving 10 Hz sidewalk snapping (`CPathFind::FindNodeClosestToCoors`), real `±30°` obstacle-avoidance whisker raycasts (`CWorld::ProcessLineOfSight`), and deferred objective assignment.
* **`CPopulation::AddPed`:** Swaps ambient pedestrian models (`pedType == 4 || 5`) to district- and time-appropriate archetypes after verifying `CStreaming::ms_aInfoForModel` load state.
* **Driver-Safe `CPed::SetObjective`:** Defers `OBJECTIVE_GOTO_AREA_ON_FOOT` to the next frame and skips any ped with `CPed::m_bInVehicle` (`+0x314`) set, so car drivers stay in their vehicles.
* **`CPopulation::RemovePed`:** Captures despawning 3D peds back into the 2D `GhostPedestrianPool`.

### 4. Curb-Safe Road Block Zone (Anti-"Jump Into Road" Fix)
* **`CPed::SetEvasiveDive` Hook:** Stops GTA III's classic bug where honking or passing cars cause sidewalk peds to panic-dive straight into oncoming traffic—cancelling roadward dives and steering peds inward toward the sidewalk.
* **Main-Thread Curb Slide Clamp:** Clamps roadward velocity on ambient peds near the curb so they slide cleanly along sidewalks.
* **Crosswalk Gate Whitelist:** Exempts major intersections/crosswalks so peds still cross streets at proper crossings.

### 5. Full 3-Island Map Coverage (22 Districts)
* **Portland:** Trenton, Portland Harbor, Saint Mark's, Hepburn Heights, Chinatown, Red Light District, Callahan Point, Atlantic Quays, Portland View.
* **Staunton Island:** Belleville Park, Torrington, Bedford Point, Newport, Fort Staunton, Liberty Campus, Rockford, Aspatria.
* **Shoreside Vale:** Cedar Grove, Pike Creek, Wichita Gardens, Francis International Airport (plus dedicated Shoreside waypoints).

---

<p align="center">
  <img src="assets/OverdriveIndent.png" alt="OverDrive Runtime Subsystem" width="560" />
</p>

## OverDrive Runtime Governance & Parameter Utility

**OverDrive** is both LibertyLife's runtime safety shield and a **CurseForge-style GTA III parameter-tuning & mod utility**—letting players inspect, customize, and push simulation parameters to the extreme (with cryptographic backups and hardware-salted waivers when bypassing safe limits):

* **Extreme Parameter Tuning (`LibertyLife.ini`):** Edit population budgets, density multipliers, spawn intervals, and simulation caps, with an explicit opt-in `OverDrive_SessionKey` waiver (`OverDrive_UncappedActive = 1`) for uncapped/extreme stress runs.
* **Safety Clamping Engine:** Traps unsafe intervals (`cPedTurnLNPCLott < 100,000 ms`) when uncapped mode isn't authorized, rewrites `LibertyLife.ini` on disk immediately, and shows the Win32 Aero safety prompt.
* **VEH Crash Diagnostics (`OverDrive.log`):** Captures `0xC0000005` faults, x86 registers, heap usage, and faulting module/address telemetry.
* **4GB Large Address Aware (`ApplyLAA.exe`):** Patches `IMAGE_FILE_LARGE_ADDRESS_AWARE (0x0020)` into `gta3.exe`.
* **Backup Gatekeeper (`BackupTool.exe`):** SHA-256 `backup.manifest` verification.

---

## Installation (`gta3.exe` v1.0 & v1.1)

1. Install **Ultimate ASI Loader (Win32)** (`d3d8.dll`) in your GTA III root folder.
2. Copy the `.asi` build into your GTA III root folder and rename it to `LibertyLife.asi`:
   * **For normal gameplay (Recommended):** Use the latest build from [`releases/release/`](releases/release/) (clean production build, no telemetry overhead).
   * **For testing/debugging only:** Use the latest `-alpha` build from [`releases/dev/`](releases/dev/) (includes `LibertyLife_Status.log`, `LibertyLife_Debug.log`, and `LibertyLife_Telemetry_Graph.html`).

> [!WARNING]
> **LARGE DISK LOGS (UP TO 1 GB) — DEV BUILD ONLY:**  
> The `-alpha` **Dev** build writes verbose 10 Hz per-ped/raycast traces to `LibertyLife_Debug.log` **up to 1 GB (1,073,741,824 bytes)**! Do **NOT** use the Dev build for normal play—use the **Production** build from `releases/release/` unless you are actively debugging.
3. Ensure `LibertyLife.ini` is present in your GTA III root folder (included in `releases/`).
4. Optional: Run `ApplyLAA.exe` on `gta3.exe` to enable 4 GB virtual address space.

---

## Build & Automated Tests

```bash
# Configure & build (MSVC x86 / Win32, C++17)
cmake -B build -G "Visual Studio 18 2026" -A Win32
cmake --build build --config Release

# Run full verification suite
.\build\bin\Release\TestHarness.exe
```

```text
====================================================================
  TEST SUMMARY: 138 / 138 tests passed (100%)
====================================================================
```

For the full technical specification, memory layouts, and verified v1.0/v1.1 addresses, see [docs/DESIGN_MODEL.md](docs/DESIGN_MODEL.md), [docs/CHANGELOG.md](docs/CHANGELOG.md), and [docs/BUG_LOG.md](docs/BUG_LOG.md).
