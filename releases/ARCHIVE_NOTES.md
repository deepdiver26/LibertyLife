# LibertyLife Release Archive & Compatibility Notes

> [!IMPORTANT]
> **Always use the latest version (`v1.0.10.1` or newer)** for gameplay.

## Broken / Archive-Only Versions (Do NOT Use)
The following historical builds in `releases/dev/` and `releases/release/` are kept **for archive/reference only** and will crash or hang GTA III on load:

| Version | Issue | Fixed In |
| :--- | :--- | :--- |
| **`v1.0.5`** | Used v1.0 `CWorld::ProcessLineOfSight` (`0x004AF970`) on v1.1 `gta3.exe` → `0xC0000005` crash on first tick | **`v1.0.5.1`** (`0x004AFA60`) |
| **`v1.0.9`** | `F9` HUD held `g_coreMutex` + used raw `\n` instead of `~n~` → froze game when pressing `F9` | **`v1.0.9.1`** |
| **`v1.0.9.1`** | `EnforceCurbSafePedPool()` could pass uninitialized/`NaN` ped velocity to `ProcessLineOfSight` → load hang | **`v1.0.10.1`** |
| **`v1.0.10`** | Same uninitialized/`NaN` ped velocity load hang (caught by OverDrive Hang Shield Watchdog) | **`v1.0.10.1`** |

*(Note: GitHub Release `v1.0.10` has already been updated with the fixed `v1.0.10.1` binaries.)*
