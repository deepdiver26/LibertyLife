# LibertyLife — City Simulation Design Model (From Scratch)

> **Status:** Phase 1 Locked & Active Implementation  
> **Purpose:** Living design document capturing our merged mental model (Phase 1 City Simulation + Total Ambient Rewrite + OverDrive Governance) so nothing is lost as we build.

---

## 1. Core Vision & Total Ambient Rewrite
Make Liberty City feel like a **living, breathing city** with real daily rhythms, persistent citizens, and believable street crowds—replacing GTA III's ephemeral camera-cone spawner entirely.

* **100% Ambient Population Takeover:** Suppress/override GTA III's vanilla random ped spawning so every ambient citizen on the sidewalk belongs to LibertyLife's simulation.
* **What GTA III Still Handles:**
  * **Story / Mission-Scripted Peds** (Luigi, Misty, 8-Ball, mission targets) so story progression never breaks.
  * **Cops, Emergency & Combat Overrides:** When the player punches, shoots, or carjacks a ped, that ped breaks out of its schedule and hands control back to GTA III's combat/flee/wanted AI.

---

## 2. Citizen Classes
The city population is divided into two distinct groups:

| Class | Share | Behavior |
|---|---|---|
| **Working Class** | **65%** | Follows a daily schedule: leaves Residential zones at **07:00** toward Work zones, drifts to food/diner hubs at **Lunch** and **Dinner**, and returns to Residential zones around **18:00 (6 PM)**. |
| **Standby Class** | **35%** | Non-working / ambient locals. They don't follow a rigid 7–6 commute; they populate neighborhoods, parks, and local streets throughout the day. |

---

## 3. City Zones & Daily Flows
* **Residential Zones:**
  * **07:00:** Outflow of Working Class citizens heading to Work zones.
  * **~18:00 (6 PM):** Inflow of Working Class citizens returning home.
* **Work Zones:**
  * **07:00:** Inflow of Working Class citizens.
  * **~18:00 (6 PM):** Outflow back toward Residential zones.
* **Food / Diner Hubs:**
  * **Lunch & Dinner:** Influx of citizens coming to eat.
* **Nightclub / Nightlife Areas:**
  * **Night:** Influx of people for nightlife.

---

## 4. Phase 1: Background Simulation & Persistence Architecture
Phase 1 is focused on the **background framework** and **actual visible crowds** on the streets.

### 4.1 Per-Island Simulation Budget & `95m / 115m` Hysteresis Bubble
* **Active Island Detection:** Detect which island the player is on (Portland, Staunton, or Shoreside Vale) and apply that island's budget:
  * **200 visible 3D peds** inside the `95m / 115m` bubble.
  * **600 tracked 2D peds** moving along footpath stretches across the rest of that island.
* **Reconstitute (2D → 3D) at `95m`:** Checked at **10 Hz (`100 ms`)** so fast driving streams crowds smoothly without hood pop-in; snapped to the nearest valid sidewalk node.
* **Deallocate (3D → 2D) at `115m`:** Pedestrians beyond `115m` convert into lightweight **2D `(x, y)` coordinates**—taking **zero video memory** and running at **10–20 Hz** (< 0.1% CPU).
* The `20m` hysteresis buffer (`95m` vs `115m`) prevents boundary flickering.

### 4.2 Footpath Stretches (`y`) & Predetermined Timeout (`z` seconds)
* The city is broken into **footpath stretches** (`y`), each with its own **predetermined timeout `z` seconds** calculated per stretch.
* **Self-Healing:** If an off-screen 2D ped fails to finish stretch `y` within `z` seconds, it is flagged as stuck and its slot/position is recycled to a **fresh candidate NPC**.

### 4.3 Virtual Bus-Stop Fast-Travel
* **Phase 1:** 2D commuters arriving at a **Bus Stop node** enter `InTransit` and fast-forward to the destination district's stop so `07:00` / `18:00` waves arrive on time.
* **Phase 2:** Real 3D GTA III buses (`Coach` / `Bus`) pull up to those same stops to physically pick up and drop off waiting peds.

### 4.4 The Ped Brain (3D & 2D) & Hub Entry Despawn
* **3D Brain (Inside `95m / 115m`):**
  * **Dual-Whisker `±30°` Raycasts:** When blocked by an obstacle (`Z`), the ped (`O`) fires `+30°` and `-30°` raycasts (`~3.0m` range) to pick the clear side and sidestep around it.
  * **Car Yielding & Curb-Safe Evasion (Anti-"Jump Into Road" Fix):** Replaces GTA III's notorious panic-dive into oncoming traffic—evasion always biases **away from the road centerline / back onto the sidewalk**, and peds pause at curbs if a vehicle is approaching.
  * **Player Interaction Override:** Carjacking, punching, or shooting breaks the ped out of its schedule into GTA III's combat/flee AI.
  * **3D Stuck Watchdog:** If a 3D ped hasn't moved `> 1m` in `2.5s`, nudge it or advance to the next node.
  * **Hub Entry Despawn (`3.5m`):** Upon arriving within `3.5m` of a Work, Home, or Food destination hub, despawn cleanly into an "indoors" state to avoid awkward doorway pile-ups.
* **2D Brain (Outside `115m`):**
  * Pure `(x, y)` vector step along stretch `y` at `~1.4 m/s`, checking `elapsed > z` and schedule transitions (`07:00`, `12:00`, `18:00`, `19:30`, `22:00`).

### 4.5 Debug Verification (`F9` HUD + Live Status)
* Toggleable `F9` readout showing active **Island**, **`3D: X/200 | 2D: Y/600`**, **Working/Standby** counts, **Schedule Phase**, and **OverDrive** state.

---

## 5. OverDrive Runtime Governance (Merged from TDD)
* **Safety Clamping Engine:** Traps `cPedTurnLNPCLott < 100,000 ms`, rewrites `LibertyLife.ini` on disk immediately, and displays the *"Hold off cowboy!"* Win32 Aero modal.
* **4GB Large Address Aware (LAA):** PE header `IMAGE_FILE_LARGE_ADDRESS_AWARE (0x0020)` patched by `ApplyLAA.exe` / installer.
* **Backup Integrity Gatekeeper:** SHA-256 `backup.manifest` verification via `BackupTool.exe`.
* **VEH Crash Diagnostics (`OverDrive.log`):** Captures `0xC0000005` faults, x86 registers, and faulting module telemetry.
* **Machine-Salted Waiver (`OverDrive_SessionKey`):** Hardware-salted key gating `OverDrive_UncappedActive = 1`.

---

## 6. Phase 2: Passive Animations *(Planned — After Phase 1 is 100% Complete)*
Once Phase 1's crowds, zone flows, and 100m/2D persistence are solid:
* Add passive, contextual animations at hubs (e.g., **smoking**, **eating noodles**, loitering outside clubs/diners).

---

## 7. Implemented Engine Hooks, Persistence & Telemetry (`v1.0.0` – `v1.0.6.1`)

### 7.1 GTA III Main-Thread Engine Hooks (`v1.0` & `v1.1` Verified)
* **`CGame::Process` Detour (`0x0048C850` v1.0 / `0x0048C950` v1.1):** 5-byte relative `CALL` (`E8`) relocated into `g_gameProcessTrampoline` so simulation ticks run safely on GTA III's main thread.
* **`CPopulation::AddPed` Detour (`0x004F5290` v1.0 / `0x004F5330` v1.1):** 7-byte trampoline with `CStreaming::ms_aInfoForModel` (`loadState == 1`) safety check before swapping ambient pedestrian models to district/schedule-appropriate archetypes.
* **Deferred Vehicle-Safe `CPed::SetObjective` (`0x004D8A90` v1.0 / `0x004D8B30` v1.1):** Newly spawned Working Class peds (65%) are queued in `g_pendingObjectives` (pruned in `Hooked_RemovePed`) and assigned `OBJECTIVE_GOTO_AREA_ON_FOOT` on the next `CGame::Process` frame **only** when `CPed::m_bInVehicle` (`+0x314`) is `0`, preventing car drivers from exiting their vehicles.
* **`CPopulation::RemovePed` Detour (`0x004F5700` v1.0 / `0x004F57A0` v1.1):** Captures despawning 3D peds back into the 2D `GhostPedestrianPool`.
* **Real Main-Thread `CWorld::ProcessLineOfSight` & `CPathFind::FindNodeClosestToCoors`:** Fires real `±30°` whisker raycasts (`0x004AF970` v1.0 / `0x004AFA60` v1.1) and 5-arg sidewalk node snapping (`0x0042CC30` + `ThePaths` `0x008F6754` / `0x008F690C`) at 10 Hz.

### 7.2 Full 3-Island Map Coverage (22 Districts & Street Corridors)
* **Portland:** `Trenton`, `Portland Harbor`, `Saint Mark's`, `Hepburn Heights`, `Chinatown`, `Red Light District`, `Callahan Point`, `Atlantic Quays`, `Portland View`.
* **Staunton Island:** `Belleville Park`, `Torrington`, `Bedford Point`, `Newport`, `Fort Staunton`, `Liberty Campus`, `Rockford`, `Aspatria`.
* **Shoreside Vale:** `Cedar Grove`, `Pike Creek`, `Wichita Gardens`, `Francis International Airport`, plus broad `Shoreside Vale` fallback and dedicated `801`–`808` Shoreside waypoints.

### 7.3 `2DPedDB` Persistence & Human-Readable CSV
* **Per-Island Binary Tables:** `LibertyLife_2DPedDB_Portland.bin`, `LibertyLife_2DPedDB_Staunton.bin`, `LibertyLife_2DPedDB_Shoreside.bin` (plus active `LibertyLife_2DPedDB.bin`) saved on island transitions, every 10s, and on shutdown (~12.8 KB per 800-ped island).
* **Spreadsheet Export (`LibertyLife_2DPedDB.csv`):** Columns `PedID, T_start, T_TimeOut, PedLocation, PedGnrlArea, ConsumedMem, Class, Mode, TargetNode`.

### 7.4 Telemetry, Release Channels & Branding Assets
* **`LibertyLife_Status.log` (2s) & `LibertyLife_Debug.log` (10 Hz up to 1 GB):** Tracks real timestamp, in-game day/time, schedule phase, latest saved mission (`GTA3sf*.b`), hook counters (`AddPed`, `RemovePed`, `GameProcess`, `MainTicks`, `RealLOS`, `SidewalkSnaps`), footpath stretch breakdowns, and per-ped pool traces.
* **`ProcessTelemetry` (`LibertyLife_Process.log` & `LibertyLife_Telemetry_Graph.html`):** Records `gta3.exe` start/end, uptime, Working/Peak/Private/Virtual RAM, ASCII RAM chart, and SVG polyline graph.
* **Dual Release Channels (`D:\LibertyLife_Releases\` & `releases/`):** Timestamped Dev (`-alpha`, full telemetry) and Production (`LIBERTYLIFE_NO_TELEMETRY=1`) `.asi` builds, plus branding assets in `assets/` (`LibertyLifeLogo.png`, `LibertyLifeIndent.png`, `OverdriveIndent.png`).
* **Automated Verification (`TestHarness.exe`):** 14 test suites (**104 / 104 tests passing**).
