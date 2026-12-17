# LibertyLife & OverDrive — Bug Log

> **Purpose:** Persistent ledger of bugs introduced, encountered, diagnosed, and fixed across builds. Always check this file before modifying engine hooks, streaming, memory layout, or HUD/UI code so resolved bugs are never reintroduced.
> **Related Logs:** [CHANGELOG.md](CHANGELOG.md) | [DESIGN_MODEL.md](DESIGN_MODEL.md)
> **Current Version:** `v1.0.13` (in testing)

Status legend: `OPEN` · `WATCHING` (mitigated/instrumented, root write not yet reproduced) · `FIXED`

---

## Active / Watching

| ID | Introduced | Status | Symptom | Evidence / Notes | File(s) |
|---|---|---|---|---|---|
| `BUG-016` | Unknown (first seen on `1f10c72`) | `WATCHING` | Fatal `0xC0000005` READ at `gta3.exe+0x000E59A2` (`0x004E59A2`) inside `"bomber"` name check (`0x004E5920`). | `EAX=1`, `EDI=0x005F951C` (`"bomber"`), `ESI=0x432D16E1` = `ms_modelInfoPtrs[1] + 4`. `0x0083D40C` held `0x432D16DD` (IEEE-754 float `173.089`, a Staunton X coordinate). Did **not** recur after `BUG-012`..`BUG-015` fixes (`ModelInfo1=0x941804`, `Corrupt=NO`, 192s uptime). Instrumented with `[MODELINFO1_WATCH]` checkpoints and `ESP[0..15]` stack dump in `OverDrive_VEH.cpp`. | `src/RenderWareHook.cpp`, `src/OverDrive_VEH.cpp` |

---

## Fixed Bugs

| ID | Introduced | Fixed In | Severity | Root Cause | Fix & Prevention Rule |
|---|---|---|---|---|---|
| `BUG-015` | `1f10c72` | `v1.0.13` | High | Ped count collapsed when driving north of Bedford Point (Fort Staunton, Liberty Campus, Aspatria, Carson General Hospital) and turning/driving fast: (a) 11 districts had **no `StreetCorridor` entries**, so `Street` fell back to `"Liberty City"` (`TargetLoad=35` instead of `100`); (b) `Hooked_RemovePed` held up to `120` behind-camera peds inside `115m`, filling `MaxNumberOfPedsInUse` (`0x005FA35C`) and starving forward spawns. | Added 11 missing `StreetCorridor` entries in `src/AABBCorridor.cpp`; set `PED_360_RETENTION_CAP = 80` in `include/LibertyLife.h`; added `+25` headroom in `ApplyDynamicPopulationCap` (`MaxPeds` up to `125`, `PedDens = scaledLoad / 20.0f` clamped `[0.8, 6.0]`). **Rule:** Every district must have a matching `StreetCorridor`, and behind-camera retention must reserve forward spawn headroom. |
| `BUG-014` | `1f10c72` | `v1.0.13` | Medium | `Hooked_RemovePed` blocked GTA III fade-out deletions (`[pPed+0x15A] & 0x80`), did not verify `ms_pPedPool` bounds/`0x5F0` alignment, and called `CountOccupiedPedPoolSlots()` (140 SEH reads) on every blocked call (`100,474` times in 40s). | Skip retention when `(flags_15A & 0x80) != 0`, check pool bounds + `0x5F0` alignment, and cache `g_cachedOccupiedPedSlots` once per frame in `RefreshPedPoolBounds()`. **Rule:** Never run O(poolSize) SEH scans inside per-entity `RemovePed` hooks. |
| `BUG-013` | `1f10c72` | `v1.0.13` | High | `SafeReadPathMem` in `src/FootpathDB.cpp` used raw `__try/__except` **without** `OverDriveVEH::ScopedMemoryProbe`. Any fault inside `BuildFromMemory` would be intercepted by `OverDriveVEH` as a fatal crash before `__except` ran. | Split into `SafeReadPathMemRaw` (`__try/__except`, no C++ unwind) + `SafeReadPathMem` (`ScopedMemoryProbe`). **Rule:** Every SEH memory probe anywhere in the project must enter `OverDriveVEH::ScopedMemoryProbe` first. |
| `BUG-012` | `b6546d3` | `v1.0.13` | High | Reconstituted 2D→3D spawn loop in `Hooked_GameProcess` spawned female/nightclubber peds with `modelId = 10` (`gang01`, Mafia male in `default.ide`) under `pedType = 5` (`CIVFEMALE`). | Changed to `modelId = 34` (`female01`) with fallback to `7` (`male01`, `pedType = 4`). **Rule:** Always verify model IDs and gender/pedType pairing against `data/default.ide`. |
| `BUG-011` | `0fe3f74` | `v1.0.13` | High | `ADDR_REQUEST_MODEL_V11` was set to `0x00407E70` (`CStreaming::GetPosnAndSize` helper, 1 caller) instead of `0x00407EA0` (real `CStreaming::RequestModel`, 95 callers, sets `LOADSTATE=2`). Variety ped & 3D bus streaming requests were no-ops (`Overridden` stuck at 17%). | Fixed to `0x00407EA0` and rate-limited requests to 1 call / 150 ms in `Hooked_AddPed` to avoid streaming thrash (`Overridden` jumped from 17% → 44%). **Rule:** Verify engine function addresses by caller count and `ret` size via `dumpbin`. |
| `BUG-010` | `b6546d3` | `e173f06` | Medium | Peds became stuck oscillating against curbs when `ProjectCurbSafeVelocity` removed almost all forward velocity approaching perpendicular to the curb; single-archetype spawn fallback reduced variety. | Added 75% tangent glide floor in `ProjectCurbSafeVelocity` and rotating 36-model district ped pools with async streaming. |
| `BUG-009` | `21e8df7` | `5e70523` | Medium | Pressing `Enter` (`VK_RETURN`) in F10 Debug Menu made Claude exit vehicles; `|` character rendered as `O` in GTA III's bitmap font. | Switched Apply key to `VK_RIGHT` and separator to `-`. |
| `BUG-008` | `21e8df7` | `dfbacf8` / `5dabcd9` | Medium | Win32 popup F10 menu failed to show over exclusive fullscreen GTA III; leaked into Release builds before gating. | Replaced popup window with in-game `CHud::SetHelpMessage` menu, strictly gated behind `#ifndef LIBERTYLIFE_NO_TELEMETRY` (DevBuild only). |
| `BUG-007` | `b6546d3` | `7710f52` | Medium | Duplicate `s_curbCache[64]` curb loop conflicted with `Hooked_ApplyMoveSpeed`; cops (`pedType == 6`) were included in curb clamps; F9 HUD overwrote open F10 menu; stray `DebugMenu::Instance().Stop()` ran inside the 10s DB save block. | Removed duplicate curb loop, excluded cops via `IsCurbSafePedType` (`4..15 && != 6`), suppressed F9 while F10 is open, removed stray `Stop()`. |
| `BUG-006` | `cc2522a` | `4ddf853` / `b6546d3` | High | `ProjectCurbSafeVelocity` used `4m` (`16.0f`) road-center radius instead of `12m` (`144.0f`), and `0.10m/frame` nudging was ignored by GTA III physics and `SetEvasiveStep`. | Expanded clamp radius to `12m`, hooked `CPhysical::ApplyMoveSpeed` (`0x00495BD0`) and `CPed::SetEvasiveStep` (`0x004D3870`), expanded `pedType` to `4..15` (including gangs). |
| `BUG-005` | `v1.0.9` | `cf6527c` (`v1.0.11`) | Critical | Save-load hang at `0x005019C6` (`CFont` infinite `~` token parser loop): `CHud::SetHelpMessage` (`0x005052C0`) truncated strings at `0x100` bytes (128 `wchar_t`s) mid-`~x~` token; `thread_local` probe counter in `OverDrive_VEH.cpp` also risked loader issues. | Switched to 3-arg `SetHelpMessage(wchar_t*, bool, bool)`, stripped `~x~` tokens, only pushed HUD after user presses F9, replaced `thread_local` with Win32 `TlsAlloc()` / `TlsGetValue()` / `TlsSetValue()`, and added `EIP`/`ESP`/`EBP` capture to `PollHangWatchdog`. |
| `BUG-004` | `9fb1810` | `c2ed957` (`v1.0.10.2`) | High | Hang Watchdog tripped during slow save/loading screens (`15s` timeout too short). | Added `45s` loading-screen grace timeout when `gameplayActive == false` (kept `15s` in-game). |
| `BUG-003` | `cc2522a` | `321db50` (`v1.0.10.1`) | High | Uninitialized/NaN ped positions & velocities during load caused hang inside `EnforceCurbSafePedPool` / `FireMainThreadWhiskers`. | Added `std::isfinite(...)` and coordinate/speed range guards before raycasts and velocity writes. |
| `BUG-002` | `v1.0.7` | `06835ce` (`v1.0.9.1`) | High | F9 HUD caused lock contention/freeze calling formatting on main thread. | Switched to lock-free / cached HUD string snapshot pushed on throttled interval. |
| `BUG-001` | Early `v1.0.x` | `a56d666` (`v1.0.9`) | Critical | 25 audit bugs including wrong `CPed` pool stride (must be `0x5F0` for `CPlayerPed`), VEH/SEH ordering, missing mutex, unsafe detours, wrong `default.ide` IDs, and unpaused timers. | Fixed across `a56d666`; marked `v1.0.9` / `v1.0.10` GitHub releases `[ARCHIVE ONLY - DO NOT USE]`. |

---

## External Environment Notes (Not Code Bugs)
- **`modloader.asi`:** Unsupported on GTA III v1.1 (`UNK_REGION` error). Completely removed from `C:\Users\Jainil\Desktop\GTA3\GTA3\`.
- **GMax 1.2:** Discreet/TurboSquid registration server is defunct. Deferred animation workflow to Blender 5.2.1 LTS (`DragonFF` + `io_scene_gta_ifp`).
