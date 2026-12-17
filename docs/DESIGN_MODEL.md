# LibertyLife — City Simulation Design Model (From Scratch)

> **Status:** Phase 1 Core Complete & Live (`v1.0.13`, in testing) | Phase 2 & Polish Queued  
> **Purpose:** Comprehensive, living technical & architectural reference capturing the complete LibertyLife city simulation model, GTA III engine hooks, persistence format, telemetry, and OverDrive runtime governance. See also [CHANGELOG.md](CHANGELOG.md) and [BUG_LOG.md](BUG_LOG.md).

---

## 1. Core Vision & Total Ambient Rewrite
Make Liberty City feel like a **living, breathing city** with real daily rhythms, persistent citizens, and believable street crowds—replacing GTA III's ephemeral camera-cone spawner without breaking missions or traffic.

* **Ambient Population Takeover:** Hook `CPopulation::AddPed` (`pedType == 4 || 5`, ambient male/female civilians) to override spawned models with district- and schedule-appropriate archetypes (verified loaded via `CStreaming::ms_aInfoForModel`) and steer **65% Working Class** peds toward scheduled district hubs.
* **Vehicle & Driver Safety (`m_bInVehicle` Guard):** `CPopulation::AddPed` is also used by GTA III's `AddPedInCar` for traffic drivers. Objective assignment (`OBJECTIVE_GOTO_AREA_ON_FOOT`) is deferred to the next `CGame::Process` frame and **skipped** whenever `CPed::m_bInVehicle` (`+0x314`) is non-zero, so drivers stay in their cars.
* **What GTA III Still Handles:**
  * **Story / Mission-Scripted Peds** (Luigi, Misty, 8-Ball, mission targets) so story progression never breaks.
  * **Cops, Emergency & Combat Overrides:** Carjacking, punching, or shooting hands control back to GTA III's combat/flee/wanted AI.

---

## 2. Citizen Classes & `GhostPedestrian16` Memory Model
The island population (default **800 tracked citizens per island**) is split into two behavioral classes:

| Class | Share | Flag | Behavior |
|---|---|---|---|
| **Working Class** | **65%** (`520/800`) | `TRANSIT_WORKING_CLASS` | Commutes from Residential zones at **07:00** to Work zones, drifts to Commercial/Food hubs at **Lunch** and **Dinner**, and returns home around **18:00 (6 PM)**. |
| **Standby Class** | **35%** (`280/800`) | *(unset)* | Non-commuting locals who roam neighborhoods, parks, markets, and nightlife strips throughout the day. |

### Packed 16-Byte Footprint (`GhostPedestrian16`)
Every off-screen 2D citizen occupies **exactly 16 bytes** (`static_assert(sizeof(GhostPedestrian16) == 16)`):

| Field | Type | Bytes | Purpose |
|---|---|---|---|
| `currentX`, `currentY` | `uint16_t × 2` | 4 B | Fixed-point compressed world coordinates across `[-2048.0, +2048.0]` (`< 10 cm` precision) |
| `targetNodeID` | `uint16_t` | 2 B | Destination footpath/district waypoint ID |
| `archetypeID` | `uint8_t` | 1 B | Scheduled model archetype (Dockworker, Suit, Mob, Triad, Diablo, Yakuza, Nightclubber, Vendor, Tourist, Civilian) |
| `schedulePhase` | `uint8_t` | 1 B | Active block in the Modulo-7 daily schedule |
| `departureTime` | `uint32_t` | 4 B | Simulation timestamp (seconds) when current stretch started |
| `transitFlags` | `uint16_t` | 2 B | Bitfield (`ACTIVE`, `WALKING`, `WAITING_BUS`, `SUBWAY`, `SHIFT_COMPLETE`, `LEISURE`, `RECONSTITUTED`, `WORKING_CLASS`) |
| `stretchTimeoutSec` | `uint16_t` | 2 B | Predetermined per-stretch timeout `z` in seconds |

**Total Memory per 800-Citizen Island:** `800 × 16 B = 12,800 bytes` (`12.5 KB`), zero video memory when in 2D state.

---

## 3. Modulo-7 Temporal Routine & Zone Flows
LibertyLife synchronizes with GTA III's live clock (`CClock::ms_nGameClockHours` / `Minutes`) and tracks midnight rollovers (`23 -> 00`) across a **7-day cycle** (`Monday`–`Friday` weekdays vs `Saturday`–`Sunday` weekends).

* **Morning Commute (`07:00`):** Outflow from Residential (`Saint Mark's`, `Hepburn Heights`, `Portland View`, `Cedar Grove`, `Wichita Gardens`) → Industrial/Commercial (`Portland Harbor`, `Trenton`, `Torrington`, `Bedford Point`).
* **Lunchtime Drift (`12:00`):** Commercial & market surge (`Chinatown`, `Bedford Point`, `Torrington`).
* **Evening Egress (`18:00`):** Return wave back toward Residential districts.
* **Dinner Drift & Evening Leisure (`19:30–22:30`):** Restaurant, plaza, park, and nightlife influx (`Red Light District`, `Chinatown`, `Belleville Park`).
* **Night Quiet (`22:30–07:00`):** Reduced Industrial/Commercial activity; nightlife zones stay active (especially on weekends).
* **Dynamic Street Openness Scaling:** Open avenues and popular plazas (`Bedford Point Grand Avenue`, `Torrington Financial Plaza`, `Chinatown Market Plaza`, `Red Light Promenade`, `Portland Harbor Cargo Boulevard`, `Belleville Park Promenade`, `Francis International Concourse`) scale up to **100 peds/street** during peak phases, while residential roads (`25–40`) and secluded back-alleys (`10`) scale down proportionally.

---

## 4. Phase 1: Background Simulation & Persistence Architecture

### 4.1 Per-Island Simulation Budget & `95m / 115m` Hysteresis Bubble
* **Active Island Detection (`DetectActiveIsland`):**
  * `ISLAND_PORTLAND` (`x >= 600`)
  * `ISLAND_STAUNTON` (`-400 <= x < 600`)
  * `ISLAND_SHORESIDE` (`x < -400`)
* **Per-Island Budget:** **200 visible 3D peds** inside the bubble + **600 tracked 2D peds** across the rest of the active island.
* **Reconstitute (`2D → 3D`) at `95m`:** Evaluated at **10 Hz (`100 ms`)** and snapped to nearby footpath nodes (`CPathFind::FindNodeClosestToCoors`).
* **Deallocate (`3D → 2D`) at `115m`:** Peds moving beyond `115m` (or despawned via `CPopulation::RemovePed`) return to `16 B` 2D coordinates. The `20m` hysteresis buffer eliminates boundary pop-in/out flickering.

### 4.2 Footpath Stretches (`y`) & Predetermined Timeout (`z` seconds)
* Each stretch `y` calculates a dynamic timeout:
  $$z = \max\left(15,\; \left\lfloor \frac{\text{distance}}{1.4\text{ m/s}} + 10\text{s} + 0.5 \right\rfloor\right)$$
* **Self-Healing Watchdog:** If a 2D ped exceeds `z` seconds without completing stretch `y`, it is flagged stuck and recycled to a fresh candidate NPC (`WatchdogRecycled`).

### 4.3 Bus Transit System (Phase 1 Backend + Physical Bus Service)
* **2D Commuter Fast-Travel:** 2D commuters arriving at a Bus Stop node enter `TRANSIT_WAITING_BUS` / `TRANSIT_SUBWAY` and fast-forward to their destination district stop so `07:00` / `18:00` waves arrive on schedule.
* **Physical 3D GTA III Bus Service (Pulled into Phase 1):** Real 3D GTA III buses (`Coach` / `Bus`) pull up to designated bus stops along island routes to physically board waiting commuters and drop them off at destination stops—no custom models or animations required.

### 4.4 The Ped Brain (3D & 2D) & Hub Entry Despawn
* **3D Brain (Inside `95m / 115m`):**
  * **Dual-Whisker `±30°` Raycasts:** Fires `+30°` and `-30°` checks (`3.0m` range) via `CWorld::ProcessLineOfSight` on the main thread to steer around obstacles (`Z`).
  * **Curb-Safe Road Block Zone & Evasion (Anti-"Jump Into Road" Fix):** Implemented via `EnforceCurbSafePedPool` (projects roadward velocity off when within `12m` of road-center nodes and `>= 1.2m` off sidewalk center for `pedType` `4..15`, sliding peds along the curb) + `CPed::SetEvasiveDive` hook (cancels road-bound panic dives and steers inward toward sidewalk), with Crosswalk Gate whitelists at intersections.
  * **Hub Entry Despawn (`3.5m`):** Arriving within `3.5m` of a destination hub despawns cleanly (`HubEntries`) to avoid doorway pile-ups.
* **2D Brain (Outside `115m`):**
  * Lightweight `(x, y)` vector advance at `~1.4 m/s`, checking `elapsed > z` and schedule transitions.

### 4.5 Debug Verification (`F9` HUD + Live Status)
* Toggleable `F9` readout (`TelemetryHUD`) showing active **Island**, **Schedule Phase**, **District**, **Load Tier**, **Ghost Pool**, and **OverDrive** state via `CHud::SetHelpMessage` (`0x005051E0` v1.0 / `0x005052C0` v1.1), stripping `~x~` color tokens for in-game help box stability and only rendering when toggled by F9.

---

## 5. OverDrive Runtime Governance & Parameter Utility
**OverDrive** is designed as a **GTA III parameter-tuning & mod-management utility (CurseForge-style for GTA III)**—giving users direct control to edit simulation/engine parameters and push them to extreme/uncapped limits if desired, backed by cryptographic safety checks and forensic crash diagnostics:
* **Extreme Parameter Tuning (`LibertyLife.ini`):** Users can tune population budgets, density multipliers, and timing intervals, or unlock uncapped extreme values via `OverDrive_SessionKey`.
* **Safety Clamping Engine:** Traps `cPedTurnLNPCLott < 100,000 ms` when uncapped mode is not authorized, immediately rewrites `LibertyLife.ini` on disk, and displays the *"Hold off cowboy!"* Win32 Aero modal.
* **4GB Large Address Aware (LAA):** `ApplyLAA.exe` sets `IMAGE_FILE_LARGE_ADDRESS_AWARE (0x0020)` in `gta3.exe`'s PE header.
* **Backup Integrity Gatekeeper:** SHA-256 `backup.manifest` verification via `BackupTool.exe`.
* **`OverDrive.exe` Parameter & Mod Utility:** Dark-mode Win32 GUI for editing `LibertyLife.ini` budgets/multipliers/timeouts, applying presets (`Safe Default`, `Rush Hour`, `EXTREME`), patching 4GB LAA, verifying backups, and launching GTA III.
* **VEH Crash & Hang Shield Diagnostics (`OverDrive.log`):** Uses Win32 `TlsAlloc()`-backed SEH memory probes (`ScopedMemoryProbe`) and captures `0xC0000005`/fatal faults, x86 registers, heap usage, and faulting module/offset. Includes `PollHangWatchdog` (`45s` loading-screen grace / `15s` in-game freeze timeout) which suspends the frozen main window thread to log its exact `EIP`, `ESP`, `EBP`, and module/offset before cleanly terminating.
* **Machine-Salted Waiver (`OverDrive_SessionKey`):** Hardware-salted `XXXX-XXXX-XXXX-SESSION` key gating `OverDrive_UncappedActive = 1`.

---

## 6. Phase 2 & Remaining Roadmap
* **Phase 2 — Custom Passive Animations (Visual Layer):**
  * Custom contextual animations at hubs (smoking, eating noodles, loitering outside clubs/diners).
* **Phase 1 Remaining / Polish:**
  * Physical GTA III Bus/Coach route & stop boarding service (`BusTransitManager`, 12 stops across Portland/Staunton/Shoreside + `CCarCtrl::ChooseModel` `BUS`/`COACH` 3D reconstitution & `95m/115m` hysteresis sync, implemented in `v1.0.12`).
  * Carjacked / player-owned vehicle persistence guard (`CCarCtrl::PossiblyRemoveVehicle` hook, implemented in `v1.0.8`).

---

## 7. Implemented Engine Hooks, Map Coverage & Telemetry (`v1.0.0` – `v1.0.13`)

### 7.1 GTA III Main-Thread Engine Hooks (`v1.0` & `v1.1` Verified)
| Symbol | v1.0 Address | v1.1 Address | Role in LibertyLife |
|---|---|---|---|
| `CGame::Process` | `0x0048C850` | `0x0048C950` | Main-thread frame hook (`E8` relocated `VirtualAlloc` trampoline); installs gameplay detours at `MainTicks >= 2`, drains deferred objectives, runs 10 Hz whiskers/snaps & `EnforceCurbSafePedPool`, and pushes F9 HUD |
| `CPopulation::AddPed` | `0x004F5280` | `0x004F5330` | 7-byte detour; swaps ambient on-foot ped models (`default.ide` / `CStreaming` checked) & queues Working Class objectives |
| `CPopulation::RemovePed` | `0x004F56F0` | `0x004F57A0` | 5-byte detour; prunes pending objectives & captures despawning peds into 2D `GhostPedestrianPool` |
| `CPed::SetEvasiveDive` | `0x004D33A0` | `0x004D3440` | 5-byte `__thiscall` detour; blocks road-bound panic dives and steers `pedType` `4..15` inward toward sidewalk |
| `CPed::SetEvasiveStep` | `—` | `0x004D3870` | 7-byte `__thiscall` detour; blocks horn/car sidesteps into the roadbed for `pedType` `4..15` |
| `CPhysical::ApplyMoveSpeed` | `—` | `0x00495BD0` | 9-byte `__thiscall` detour; applies weather speed & `12m` curb-safe velocity projection right before `pos += vel * dt` |
| `CCarCtrl::PossiblyRemoveVehicle` | `0x00418430` | `0x00418430` | 5-byte detour; preserves player-owned (`+0x1F7 & 0x04`) and carjacked (`& 0x10`) vehicles within `250m` + active 3D buses within `115m` |
| `CCarCtrl::ChooseModel` | `—` | `0x00417EC0` | Injects streamed `BUS` (`121`) into ambient traffic when active `BusRouteUnit` enters `95m` 3D bubble |
| `CPed::SetObjective` | `0x004D8A90` | `0x004D8B30` | Assigns `OBJECTIVE_GOTO_AREA_ON_FOOT` (`21`) only when `m_bInVehicle` (`+0x314`) is `0` |
| `CWorld::ProcessLineOfSight` | `0x004AF970` | `0x004AFA60` | Real main-thread `±30°` whisker collision checks (`RealLOS`) from active walking 3D peds |
| `CPathFind::FindNodeClosestToCoors` | `0x0042CC30` | `0x0042CC30` | 5-arg road/sidewalk node queries against `ThePaths` (`0x008F6754` v1.0 / `0x008F690C` v1.1) |
| `CHud::SetHelpMessage` | `0x005051E0` | `0x005052C0` | 3-arg help box renderer for user-toggled `F9` Telemetry HUD |

### 7.2 Full 3-Island Map Coverage (22 Districts, 23 Street Corridors)
* **Portland (9):** `Trenton`, `Portland Harbor`, `Saint Mark's`, `Hepburn Heights`, `Chinatown`, `Red Light District`, `Callahan Point`, `Atlantic Quays`, `Portland View`.
* **Staunton Island (8):** `Belleville Park`, `Torrington`, `Bedford Point`, `Newport`, `Fort Staunton`, `Liberty Campus`, `Rockford`, `Aspatria`.
* **Shoreside Vale (5 + dedicated `801`–`808` waypoints):** `Cedar Grove`, `Pike Creek`, `Wichita Gardens`, `Francis International Airport`, and broad `Shoreside Vale` fallback.
* **Street Corridors (23):** All major Staunton, Portland, and Shoreside districts have explicit `StreetCorridor` entries so driving between districts never drops `TargetLoad` to the unmapped fallback.

### 7.3 `2DPedDB` Persistence & Human-Readable CSV
* **Per-Island Binary Tables:** `LibertyLife_2DPedDB_Portland.bin`, `LibertyLife_2DPedDB_Staunton.bin`, `LibertyLife_2DPedDB_Shoreside.bin` (plus active `LibertyLife_2DPedDB.bin`) saved on island transitions, every 10s, and on shutdown.
* **Spreadsheet Export (`LibertyLife_2DPedDB.csv`):** `PedID, T_start, T_TimeOut, PedLocation, PedGnrlArea, ConsumedMem, Class, Mode, TargetNode`.

### 7.4 Telemetry, Dual Release Channels & Automated Tests
* **`LibertyLife_Status.log` (2s) & `LibertyLife_Debug.log` (10 Hz up to 1 GB):** Real timestamp, in-game day/time, schedule phase, latest saved mission (`GTA3sf*.b`), hook counters, footpath stretch breakdowns, and per-ped traces.
* **`ProcessTelemetry` (`LibertyLife_Process.log` & `LibertyLife_Telemetry_Graph.html`):** Session start/end, uptime, Working/Peak/Private/Virtual RAM, ASCII RAM chart, and SVG polyline graph.
* **Release Channels (`D:\LibertyLife_Releases\` & `releases/`):** Timestamped Dev (`-alpha`, full telemetry) and Production (`LIBERTYLIFE_NO_TELEMETRY=1`) `.asi` builds.
* **`FootpathDB` (`LibertyLife_FootpathDB.csv`):** Extracts all real footpath nodes (`m_numCarNodes..m_numNodes-1`) and link flags (`0x01` crosses road, `0x02` traffic light) directly from `ThePaths` (`0x008F690C`). Rejects mid-block jaywalk paths and BFS-reroutes peds via sidewalk + designated traffic-light crossings.
* **360° Radius Ped Retention (`Hooked_RemovePed`):** Blocks GTA III's 2001 camera-cone despawner (`0x004F4426`) for alive, non-fading (`+0x15A & 0x80 == 0`) civilian/gang peds within a `115m` 360° Euclidean radius while `ms_pPedPool` occupied slots `< 80` (`PED_360_RETENTION_CAP`), caching slot counts once per frame and giving `ApplyDynamicPopulationCap` `+25` headroom (`MaxPeds` up to `125`) so forward streets never starve.
* **Model Streaming (`0x00407EA0`):** Verified real `CStreaming::RequestModel(int32_t, int32_t)` (95 callers), rate-limited to 1 request / 150 ms in `Hooked_AddPed` across the 36-model district ped pools.
* **Automated Verification (`TestHarness.exe`):** 19 test suites (**138 / 138 tests passing**).
