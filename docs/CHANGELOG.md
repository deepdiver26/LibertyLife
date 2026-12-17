# LibertyLife & OverDrive — Changelog

> **Related Docs:** [BUG_LOG.md](BUG_LOG.md) | [DESIGN_MODEL.md](DESIGN_MODEL.md) | [README.md](../README.md)

---

## `v1.0.13` *(In Testing — Unreleased)*

### Added
- **Living `FootpathDB` (`include/FootpathDB.h`, `src/FootpathDB.cpp`):** Extracts real GTA III footpath nodes and link flags directly from `ThePaths` (`0x008F690C`), exports `LibertyLife_FootpathDB.csv` (`2,940` nodes, `5,566` sidewalk links, `402` traffic-light crossings, `110` blocked jaywalks), rejects mid-block jaywalk paths, and BFS-reroutes peds along sidewalk + traffic-light crossings.
- **360° Radius Ped Retention (`Hooked_RemovePed`):** Replaces GTA III's 2001 camera-cone despawner (`0x004F4426`) within a `115m` Euclidean radius around the camera, capped at `PED_360_RETENTION_CAP = 80` slots so forward streets keep spawn headroom.
- **11 Missing Street Corridors (`src/AABBCorridor.cpp`):** Added Fort Staunton (`100`), Liberty Campus (`100`), Aspatria (`100`), Rockford Hospital (`80`), Newport (`100`), Hepburn Heights (`60`), Trenton (`55`), Callahan Point (`50`), Atlantic Quays (`45`), Portland View (`55`), and Wichita Gardens (`50`) — total **23 mapped corridors**.
- **Version Tracking & Crash Forensics:** Added `LIBERTYLIFE_VERSION` (`"v1.0.13"`) in `include/LibertyLife.h` and `LibertyLife_Status.log`, `CMakeLists.txt` version bump, `[MODELINFO1_WATCH]` checkpoints for `0x0083D40C` (DevBuild), and `VirtualQuery`-guarded `ESP[0..15]` stack dumps in `src/OverDrive_VEH.cpp`.
- **Dedicated Project Logs:** Created `docs/BUG_LOG.md` and `docs/CHANGELOG.md`.
- **Test Suite:** Expanded `TestHarness.exe` to 19 suites (**138 / 138 passing**).

### Fixed
- **`BUG-011`:** Fixed `ADDR_REQUEST_MODEL_V11` (`0x00407E70` → `0x00407EA0`, real `CStreaming::RequestModel`) and rate-limited requests to 1 call / 150 ms (`Overridden` rose from 17% → 44%).
- **`BUG-012`:** Fixed 2D→3D female/nightclubber spawns using `modelId = 10` (`gang01` Mafia) under `pedType = 5`; now uses `34` (`female01`) with fallback to `7` (`male01`).
- **`BUG-013`:** Wrapped `FootpathDB::SafeReadPathMem` in `OverDriveVEH::ScopedMemoryProbe`.
- **`BUG-014`:** Hardened `Hooked_RemovePed` `Radius360` to skip faded-out peds (`+0x15A & 0x80`), verify `ms_pPedPool` bounds/`0x5F0` alignment, and cache occupied slot counts once per frame.
- **`BUG-015`:** Rebalanced `ApplyDynamicPopulationCap` (`+25` headroom, `MaxPeds` up to `125`, `PedDens = scaledLoad / 20.0f` clamped `[0.8, 6.0]`) and added the 11 missing street corridors so driving across Staunton/Portland/Shoreside never drops to `35`.
- **`BUG-017`:** Added `FootpathDB::PurgeLiveJaywalkLinks` to strip mid-block jaywalk edges directly from live `ThePaths` memory (`0x008F690C`) while preserving all 402 traffic-light crossings; widened `ProjectCurbSafeVelocity` to `18m` (`30m` node search) for 4-lane boulevards and blocked non-crosswalk `SetEvasiveDive`/`SetEvasiveStep` within `20m`.
- **`BUG-018`:** Removed `Hooked_AddPed` straight-line `18m` fallback, tightened `ResolveSafeDestinationStep` start node search to `20m` (`LINK_SIDEWALK` only), widened `Hooked_ApplyMoveSpeed` curb clamp to `115m`, and added unconditional road-to-sidewalk recovery when `distRoadSq < distSidewalkSq`.
- **`BUG-019`:** Snapped 2D→3D reconstituted ped spawns to `groundZ + 1.05f` via downward `ProcessLineOfSight` and restricted spawns to the `>= 45m` outer ring so peds never spawn knee-deep or pop into thin air close to the camera.
- **Gangster Spawn Throttling:** Reduced gang share in `SelectPedArchetype` (`Saint Mark's`, `Chinatown`, `Hepburn Heights`, `Torrington`/`Bedford Point`) to `10%`, and converted `85%` of GTA III `AddToPopulation` (`0x004F521C`) on-foot gang spawns (`pedType 7..15`) into civilians in `Hooked_AddPed` (`GangsToCiv` telemetry) so hostile gang districts stay enterable.
- **`BUG-020`:** Prevented `EvaluateLivePedWhiskers` from steering peds `30°` outward toward the road when avoiding sidewalk buildings/lampposts, and widened `ProjectCurbSafeVelocity` mid-block radius to `25m` (`625.0f`).
- **`BUG-021` & `BUG-022`:** Fixed stacked mid-air/frozen 2D→3D spawns (`1/500ms` rate limit, `8m` occupancy guard, immediate `LINK_SIDEWALK` walk objective) and fixed `Hooked_RemovePed` `f15a=0x80` fade-out bypass so alive behind-camera peds persist inside the `115m` 360° bubble.

---

## Pre-`v1.0.13` Commits (Post-`v1.0.12`)
- `1f10c72` — Added `FootpathDB` (`ThePaths` extraction, jaywalk rejection, BFS traffic-light reroute) & initial 360° `115m` ped retention.
- `e173f06` — Added 75% curb tangent glide & async ped variety streaming.
- `6347547` — Replaced single `male02`/`female01` fallback with 36-model district ped pools (`include/ArchetypeSpawner.h`, `src/ArchetypeSpawner.cpp`).
- `5e70523` — F10 Debug Menu: switched Apply to Right Arrow (`VK_RIGHT`) and separator to `-`.
- `7710f52` — Sanitization pass: deduplicated curb cache, excluded cops (`pedType == 6`), routed 2D→3D spawns through `Hooked_AddPed`, guarded F9/F10 HUD overlap.
- `b6546d3` — Hooked `CPhysical::ApplyMoveSpeed` (`0x00495BD0`) & `CPed::SetEvasiveStep` (`0x004D3870`), wired 2D→3D spawn, weather multipliers, nightlife clustering, and `CWorld::ProcessLineOfSight` steering.
- `5dabcd9`, `dfbacf8`, `21e8df7` — Added in-game **F10 Debug Menu** (DevBuild only, `#ifndef LIBERTYLIFE_NO_TELEMETRY`).
- `9d5687a` — Added **CityEvents** (`include/CityEvents.h`, `src/CityEvents.cpp`): weather-reactive density/speed, 6 El-Train/Subway commuter surge hubs, 4 nightlife hubs.

---

## `v1.0.12` *(Latest Published GitHub Release)*
- `6cdb946` — Packaged `v1.0.12` and `v1.0.12-alpha_DevBuild`.
- `0fe3f74` — Physical 3D Bus/Coach spawning (`CCarCtrl::ChooseModel` `0x00417EC0`, `MODEL_BUS=121`, `MODEL_COACH=127`, `VehiclePool` sync, `95m/115m` hysteresis).
- `6dd9b28` — Added `BusTransitManager` (3 island routes, 12 stops, 2D passenger boarding/disembarking).
- `4ddf853` — Expanded `ProjectCurbSafeVelocity` to `12m` road-center clamp & expanded `pedType` to `4..15`.

---

## `v1.0.11`
- `cf6527c` — Fixed save-load hang (`CHud::SetHelpMessage` 3-arg signature, stripped `~x~` tokens, `TlsAlloc()` VEH probe, `EIP`/`ESP`/`EBP` hang watchdog capture).

---

## `v1.0.10.x` / `v1.0.9.x` *(Archive Only — Superseded)*
- `c2ed957` (`v1.0.10.2`) — Armed Hang Watchdog only after live gameplay starts (`g_mainThreadTicks >= 5`).
- `321db50` (`v1.0.10.1`) — Added `std::isfinite` & velocity/pos guards in curb/whisker loops.
- `9fb1810` (`v1.0.10`) — Added OverDrive Hang Shield Watchdog.
- `06835ce` (`v1.0.9.1`) — Lock-free F9 HUD cache & `~n~` token fix.
- `a56d666` (`v1.0.9`) — Fixed 25 audit issues (`0x5F0` `CPlayerPed` stride, VEH/SEH order, mutex, `VirtualAlloc` detours, `default.ide` IDs, pause state).

---

## `v1.0.8` & `v1.0.7`
- `347e803` (`v1.0.8`) — Added `CCarCtrl::PossiblyRemoveVehicle` guard (`250m` player-owned/carjacked vehicle persistence).
- `cc2522a` (`v1.0.7`) — Initial Curb-Safe Road Block Zone (`CPed::SetEvasiveDive`, curb slide clamp, crosswalk gate whitelist).
