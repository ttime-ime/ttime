# Windows Text Service (TSF)

Composer-only T-Time input method for Windows 10/11. It links `ttime-ffi` and
supports EWTS composition (underlined provisional text, commit on Space/Return,
Backspace/Escape, Tibetan/Latin via left-Shift tap). There is no Stacker,
Symbols, Dictionary, or toolbar UI yet.

| Path | Role |
|---|---|
| `windows/tsf/` | C++ TSF DLL (`TTimeTSF.dll`) |
| `windows/settings/` | Settings app (`TTimeSettings.exe`) — GUI and `--get` / `--set` CLI |
| `windows/common/` | Shared HKCU settings, Latin-layout helpers, debug log |
| `windows/installer/` | WiX MSI sources |
| `windows/register.ps1` | `regsvr32` register / unregister (elevated; for local builds) |
| `scripts/build-windows-tsf.ps1` | Build `ttime-ffi`, the DLL, and Settings |
| `scripts/build-windows-msi.ps1` | Build binaries + `T-Time-<version>.msi` |

Stable identifiers (do not change once published):

- **CLSID:** `{B7E4C2A1-9F3D-4E8B-A1C6-2D5E8F0A1B3C}`
- **Profile GUID:** `{C8F5D3B2-0A4E-5F9C-B2D7-3E6F9A1B2C4D}`
- **Language:** Tibetan (PRC), bo-CN, so typed text is tagged Tibetan; EWTS is typed
  on the Latin keys of whatever keyboard layout is in use
- **MSI UpgradeCode:** `{A1B2C3D4-E5F6-7890-ABCD-EF1234567890}`

## Prerequisites

- Windows 10 or 11 (or a VM: Parallels, UTM, cloud)
- [Rust](https://rustup.rs/) (stable, MSVC toolchain)
- Visual Studio 2022 Build Tools with the **Desktop development with C++** workload
- CMake 3.20+ (comes with the VS installer)
- For the MSI: [.NET SDK](https://dotnet.microsoft.com/download) 8+ (installs the WiX CLI)

## Build

```powershell
# DLL + Settings
powershell -NoProfile -ExecutionPolicy Bypass -File scripts/build-windows-tsf.ps1

# MSI (also builds the binaries)
powershell -NoProfile -ExecutionPolicy Bypass -File scripts/build-windows-msi.ps1
```

Outputs under `build/windows/`:

- `TTimeTSF.dll`, `TTimeSettings.exe`
- `T-Time-<version>.msi` (from the MSI script)

CI builds the MSI on `windows-latest` and uploads it as an artifact (unsigned).
The WiX v7 CLI needs a one-time OSMF EULA accept (`wix eula accept wix7`); the
build script does that for you.

## Install

### MSI (preferred)

```powershell
# elevated
msiexec /i build\windows\T-Time-0.1.0.msi
```

Installs into `Program Files\T-Time\`, registers the TIP (`DllRegisterServer`),
and adds **Start → T-Time → T-Time Settings**. Uninstall from Apps & features
(or `msiexec /x`).

### Local DLL (development)

```powershell
# elevated
powershell -NoProfile -ExecutionPolicy Bypass -File windows/register.ps1
# to remove:
powershell -NoProfile -ExecutionPolicy Bypass -File windows/register.ps1 -Unregister
```

## Enable after install

1. Settings → Time & Language → Language & region → **Add a language** → **Tibetan
   (PRC)** (if it is not there yet), then Tibetan → Language options → Keyboards →
   **Add a keyboard** → **T-Time**. Windows may add its own Tibetan keyboard with the
   language; remove it there if you do not want it.
2. Choose **T-Time** from the taskbar input indicator (or Win+Space).
3. Open Notepad and try the table below.

The MSI does **not** add Tibetan for you yet (same manual step as a local register).

## Settings

Open **T-Time Settings** from the Start menu, or:

```powershell
& "C:\Program Files\T-Time\TTimeSettings.exe"
# or, from a local build:
.\build\windows\TTimeSettings.exe
.\build\windows\TTimeSettings.exe --list
.\build\windows\TTimeSettings.exe --get LatinLayout
.\build\windows\TTimeSettings.exe --set LatinLayout=00010409
.\build\windows\TTimeSettings.exe --set StartMode=latin
```

Preferences live in `HKCU\Software\T-Time` (shared by every app that loads the DLL).

| Value | Meaning | Applied by TSF today? |
|---|---|---|
| `StartMode` | 0 none, 1 Tibetan, 2 Latin (default before any choice) | Yes |
| `LatinLayout` | `auto` or an 8-digit KLID (e.g. Dvorak `00010409`) | Yes |
| `OutputPrecomposed` | 0/1 compatibility precomposed output | Yes |
| `AccentPalette` | 0/1 long-press accents in Latin mode | Yes |
| `SanskritSuggestions` | 0/1 (lexicon not loaded on Windows yet) | Flag only |
| `Style` | `bubblegum` / `brutal` | Stored for later UI |
| `ShowToolbar` | 0/1 | Stored for later UI |
| `DebugKeys` | 0/1 key log under `%LOCALAPPDATA%\T-Time\keys.log` | Yes |
| `UpdateInBackground` / `UpdateAutoCheck` / `UpdatePrereleases` | updater prefs | Stored; Check Now is a stub |
| `ModeLock` / `LastMode` | runtime mode memory (not Settings controls) | Yes |

After changing typing prefs, switch away from T-Time and back (or restart the host
app) so a new DLL activation reloads them.

## Enable and test

| Action | Expected |
|---|---|
| Type `bkra` | Tibetan preedit (underlined) |
| Space | Commits `བཀྲ་` |
| Backspace | Edits the preedit |
| Escape | Cancels the preedit |
| Return mid-syllable | Commits it, then a new line |
| Left Shift tap | Toggles Tibetan / Latin (double tap locks; no on-screen mode indicator yet) |
| Switch to another app | Starts in the mode last chosen, or the locked mode |
| Latin mode | ASCII passes through |
| Your Latin layout (Dvorak, …) | EWTS keys follow Settings → Latin keyboard (`auto` = first Latin layout in the language list) |
| Ctrl+S, Alt+F, … | Reach the application; Ctrl or Alt alone commits nothing |
| Click another window mid-syllable | The syllable is committed where it was typed |

Word should behave the same for basic composition. Floating UI (Stacker,
Symbols, accents UI, Sanskrit suggestions, toolbar) is out of scope for this MVP.

## FFI smoke (no IME)

To exercise only the C ABI without TSF:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File scripts/build-ffi-smoke.ps1
.\build\ffi-smoke.exe
```
