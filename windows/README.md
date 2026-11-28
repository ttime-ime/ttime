# Windows Text Service (TSF)

Composer-only T-Time input method for Windows 10/11. It links `ttime-ffi` and
supports EWTS composition (underlined provisional text, commit on Space/Return,
Backspace/Escape, Tibetan/Latin via left-Shift tap), a small floating toolbar,
a Symbols panel (toolbar or right-Shift tap), and a Stacker panel (toolbar or
Alt+Shift+`). There is no Dictionary UI yet.

The **T-Time** companion app (`TTime.exe`) is a normal Windows program in the
Start menu. It edits shared preferences and is the executable you can later
package for Microsoft Store sideload testing (the TIP DLL stays a separate
component).

| Path | Role |
|---|---|
| `windows/tsf/` | C++ TSF DLL (`TTimeTSF.dll`) |
| `windows/settings/` | Companion app (`TTime.exe`) — Start Menu GUI and `--get` / `--set` CLI |
| `windows/common/` | Shared HKCU settings, Latin-layout helpers, debug log |
| `windows/installer/` | WiX MSI sources |
| `windows/msix/` | AppxManifest for sideload / Store-shaped packaging |
| `windows/register.ps1` | `regsvr32` register / unregister (elevated; for local builds) |
| `windows/install-start-menu.ps1` | Per-user Start Menu shortcut to `TTime.exe` (no admin) |
| `scripts/build-windows-tsf.ps1` | Build `ttime-ffi`, the DLL, and the companion app |
| `scripts/build-windows-msi.ps1` | Build binaries + `T-Time-<version>.msi` |
| `scripts/build-windows-msix.ps1` | Build binaries + signed test `T-Time-<version>.msix` |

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
# DLL + companion app (also refreshes the Start Menu shortcut)
powershell -NoProfile -ExecutionPolicy Bypass -File scripts/build-windows-tsf.ps1

# MSI (also builds the binaries)
powershell -NoProfile -ExecutionPolicy Bypass -File scripts/build-windows-msi.ps1

# MSIX sideload package (Store-shaped; also builds the binaries)
powershell -NoProfile -ExecutionPolicy Bypass -File scripts/build-windows-msix.ps1
```

Outputs under `build/windows/`:

- `TTimeTSF.dll`, `TTime.exe`
- `T-Time-<version>.msi` (from the MSI script)
- `T-Time-<version>.msix` (from the MSIX script; signed with a local test cert)

CI builds the MSI on `windows-latest` and uploads it as an artifact (unsigned).
The WiX v7 CLI needs a one-time OSMF EULA accept (`wix eula accept wix7`); the
build script does that for you.

## Install

### MSI (preferred for everyday use)

```powershell
# elevated
msiexec /i build\windows\T-Time-0.1.0.msi
```

Installs into `Program Files\T-Time\`, registers the TIP (`DllRegisterServer`),
enables **T-Time only** for the installing user (not Microsoft’s other Tibetan
IMEs), and adds **Start → T-Time**. Uninstall from Apps & features (or `msiexec /x`).

### MSIX (sideload / Store packaging test)

A pure Store package cannot elevate, but TSF still needs one admin write under
`HKLM\...\CTF\TIP`. So the MSIX installs the **app + DLL**, and you register the
input method once from inside the app.

```powershell
# once per machine (elevated) — trust the test publisher certificate:
Import-Certificate -FilePath build\windows\msix-cert\ttime-msix-test.cer `
  -CertStoreLocation Cert:\LocalMachine\TrustedPeople

Add-AppxPackage -Path build\windows\T-Time-0.1.0.msix
```

Then open **Start → T-Time → Register input method…** (UAC). That registers the
TIP and enables **T-Time only** on your input list. Type in Notepad. Remove with
`Get-AppxPackage TTime.TTime | Remove-AppxPackage` (then Unregister in the app
or `regsvr32 /u` if the keyboard entry lingers).

### Local DLL (development)

```powershell
# elevated
powershell -NoProfile -ExecutionPolicy Bypass -File windows/register.ps1
# to remove:
powershell -NoProfile -ExecutionPolicy Bypass -File windows/register.ps1 -Unregister
```

## Enable after install

After MSI / `register.ps1` / Settings **Register input method…**, T-Time is already
on your input list (this tip alone — do **not** use Settings → Add language →
Tibetan (PRC), which also installs Microsoft’s Tibetan keyboards).

1. Choose **T-Time** from the taskbar input indicator (or Win+Space).
2. Open Notepad and try the table below.

If T-Time is missing from the list, sign out once or restart the host app so the
list refreshes.

## Companion app (Start Menu)

Open **T-Time** from the Start menu (search “T-Time”), or:

```powershell
& "C:\Program Files\T-Time\TTime.exe"
# or, from a local build:
.\build\windows\TTime.exe
.\build\windows\TTime.exe --list
.\build\windows\TTime.exe --get LatinLayout
.\build\windows\TTime.exe --set LatinLayout=00010409
.\build\windows\TTime.exe --set StartMode=latin
```

After a local build, `install-start-menu.ps1` (run by the build script) puts a
shortcut under your user Start Menu. The MSI installs the same shortcut for all
users. This `.exe` is what you will wrap later when trying Store / MSIX packaging.

Preferences live in `HKCU\Software\T-Time` (shared by every app that loads the DLL).

| Value | Meaning | Applied by TSF today? |
|---|---|---|
| `StartMode` | 0 none, 1 Tibetan, 2 Latin (default before any choice) | Yes |
| `LatinLayout` | `auto` or an 8-digit KLID (e.g. Dvorak `00010409`) | Yes |
| `OutputPrecomposed` | 0/1 compatibility precomposed output | Yes |
| `AccentPalette` | 0/1 long-press accents in Latin mode | Yes |
| `SanskritSuggestions` | 0/1 IAST suggestions in Latin mode (Tab accepts) | Yes (needs `iast-lexicon.tsv` next to the DLL) |
| `Style` | `bubblegum` / `brutal` | Stored for later UI |
| `ShowToolbar` | 0/1 (default on) | Floating Tibetan / Latin / Settings strip |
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
| Left Shift tap | Toggles Tibetan / Latin (double tap locks) |
| Mode toolbar | Bottom-right strip: Tibetan / Latin / **Symbols** / **Stacker** / Settings |
| Symbols | Toolbar **Symbols**, or a quick right-Shift tap; arrows / Tab / Enter / click |
| Stacker | Toolbar **Stacker**, or Alt+Shift+` ; click letters or type EWTS; Enter inserts |
| Accent strip | Latin mode: hold `a`, `n`, `s`, … for IAST variants; arrows / Tab / 1–9 / click |
| Switch to another app | Starts in the mode last chosen, or the locked mode |
| Latin mode | ASCII passes through |
| Your Latin layout (Dvorak, …) | EWTS keys follow Settings → Latin keyboard (`auto` = first Latin layout in the language list) |
| Latin mode + type `prajna` | Suggestion list appears; arrows move, Tab accepts the highlighted word |
| Ctrl+S, Alt+F, … | Reach the application; Ctrl or Alt alone commits nothing |
| Click another window mid-syllable | The syllable is committed where it was typed |

Word should behave the same for basic composition. Dictionary is still out of
scope on Windows.

## FFI smoke (no IME)

To exercise only the C ABI without TSF:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File scripts/build-ffi-smoke.ps1
.\build\ffi-smoke.exe
```
