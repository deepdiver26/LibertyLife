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
