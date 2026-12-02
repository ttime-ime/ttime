# Windows Text Service (TSF)

T-Time input method for Windows 10/11. It links `ttime-ffi` and supports EWTS
composition (underlined provisional text, commit on Space/Return, Backspace/Escape,
Tibetan/Latin via left-Shift tap), a branded floating toolbar (out of process), and a
shared navigator for Symbols (toolbar; a right-Shift double tap opens the tab you used last), Stacker (toolbar,
or that same double tap when the Stacker was the last tab), and Dictionary (toolbar, or that same double tap when it was the last tab) with entries from Christian
Steinert’s dictionary, drawn by T-Time in WebView2 (out of process).

The **T-Time** companion app (`TTime.exe`) is a normal Windows program in the
Start menu. It edits shared preferences, hosts the floating toolbar
(`TTime.exe --toolbar`), dictionary (`TTime.exe --dictionary`), and converter
(`TTime.exe --convert`), and is the executable you can later package for Microsoft
Store sideload testing (the TIP DLL stays a separate component). Dictionary needs
the [WebView2 Evergreen Runtime](https://developer.microsoft.com/microsoft-edge/webview2/)
(already on most Windows 10/11 PCs) and ships `WebView2Loader.dll` next to `TTime.exe`.

### Convert selection (Wylie ↔ Tibetan)

Select text, then convert **in place** when the host app cooperates with TSF:

- **Toolbar** Convert button (labelled `A་`)
- **Right-click reconversion** in apps that ask the text service (notably Word)

There is no global convert shortcut (Ctrl+Shift+Y would collide with Firefox,
VS Code, and others). Use the toolbar or reconversion.

Auto picks Tibetan→Wylie when the selection contains any character in U+0F00–U+0FFF,
otherwise Wylie→Tibetan (same rule as macOS T-Time Tools; implemented in `ttime-core`).

If TSF read a selection but could not replace it, T-Time pastes the already-converted
text via the clipboard (no Ctrl+C — that would be unsafe in consoles and some editors).
This **replaces the clipboard** (any image or file on it is lost; the converted text is
kept out of Win+V history). Consoles are skipped; the converter window opens instead.

Reconversion is offered for Tibetan or pure-ASCII selections (T-Time cannot tell Wylie
from English, so ASCII prose is offered too). It reads the range with a synchronous
edit session, which some hosts refuse while they hold their own; this is untested in
Word.
An empty selection opens the converter window instead of touching the clipboard.

`TTime.exe --convert` is the paste/convert/copy window. For scripts:
`echo bkra | TTime.exe --convert --to-tibetan`.

**CLI encoding:** `--convert` reads stdin as UTF-8. Windows PowerShell 5 often pipes
native command output as the legacy ANSI code page, so Tibetan→Wylie through a pipe
can arrive mangled. Prefer Wylie→Tibetan on the pipe, or use PowerShell 7 /
`[Console]::InputEncoding = [Text.UTF8Encoding]::new()` when feeding Tibetan.

| Path | Role |
|---|---|
| `windows/tsf/` | C++ TSF DLL, one per architecture (`TTimeTSF32.dll`, `TTimeTSF.dll`, `TTimeTSFArm64.dll`) |
| `windows/settings/` | Companion app (`TTime.exe`) — Start Menu GUI, `--toolbar` / `--dictionary` / `--convert` hosts, and `--get` / `--set` CLI |
| `windows/toolbar/` | Out-of-process floating toolbar (linked into `TTime.exe`) |
| `windows/converter/` | Converter window and stdin CLI (linked into `TTime.exe`) |
| `windows/navigator/` | The Symbols and Stacker tabs: child windows of the navigator window in `TTime.exe --dictionary` |
| `windows/dictionary/` | The navigator window (Symbols, Stacker and Dictionary as tabs of one window, out of process) and the Dictionary's WebView2 page (linked into `TTime.exe`). `DictionaryLookup.cpp` sends Steinert HTTPS (WinHTTP) and composes with the personal SQLite lexicon; the shared `dictionary.html` draws entries and the in-place editor (`https://ttime.assets/`) |
| `windows/common/` | Shared HKCU settings, Latin-layout helpers, panel chrome, toolbar/dictionary IPC, convert helpers, debug log |
| `windows/tests/` | Console shell tests (`TTimeShellTests.exe`): key mapping, Shift side, settings, mode lock, JSON |
| `windows/installer/` | WiX MSI sources |
| `windows/msix/` | AppxManifest for sideload / Store-shaped packaging |
| `windows/register.ps1` | `regsvr32` register / unregister (elevated; for local builds) |
| `windows/install-start-menu.ps1` | Per-user Start Menu shortcut to `TTime.exe` (no admin) |
| `scripts/build-windows-tsf.ps1` | Build `ttime-ffi`, the DLL, the companion app, and run `TTimeShellTests` |
| `scripts/build-windows-msi.ps1` | Build binaries + `T-Time-<version>-<x64|arm64>.msi` |
| `scripts/build-windows-tip-forwarder.ps1` | Build `TTimeTSF64X.dll`, the ARM64X forwarder (run by the build on ARM64) |
| `scripts/build-windows-msix.ps1` | Build binaries + signed test `T-Time-<version>.msix` |

Stable identifiers (do not change once published):

- **CLSID:** `{AA6D6BE6-8DCF-474A-B89C-8FBE2256B2E2}`
- **Profile GUID:** `{BCA9FF4E-C7B1-4FF5-85CA-002F2DE7F67F}`
- **Language:** Tibetan (PRC), bo-CN, so typed text is tagged Tibetan; EWTS is typed
  on the Latin keys of whatever keyboard layout is in use
- **MSI UpgradeCode:** `{31DC682F-443A-41A7-9200-188F46C1F2F3}`
- **Display attribute GUID:** `{3BA60885-83D8-43FE-8142-A6B7F987DBCA}` (the
  underline style); the MSI component GUIDs in `windows/installer/Package.wxs` are
  stable too

These replaced hand-made placeholders before the first release. `windows\register.ps1`
now removes the known legacy CLSID/profile pair on every run (register or unregister),
so an old second "T-Time" in the input menu should disappear after you register again.
If a stray entry remains, sign out once (or restart the host app) so the list refreshes.
Settings in `HKCU\Software\T-Time` carry over.

## Prerequisites

- Windows 10 or 11 (or a VM: Parallels, UTM, cloud)
- [Rust](https://rustup.rs/) (stable, MSVC toolchain)
- Visual Studio 2022 Build Tools with the **Desktop development with C++** workload,
  plus, on an ARM64 PC, the ARM64 build tools and **C++ Clang Compiler for Windows**
  (or a separate LLVM install), which the ARM64X forwarder needs
- CMake 3.20+ (comes with the VS installer)
- For the MSI: [.NET SDK](https://dotnet.microsoft.com/download) 8+ (restores the pinned WiX 5 CLI)

## Build

```powershell
# DLL + companion app (installs nothing; register.ps1 adds the Start Menu entry).
# Also builds and runs TTimeShellTests.exe for this PC's architecture (fails the
# build on any failure). Or after a build:
.\build\windows\x64\TTimeShellTests.exe   # or arm64\ on an ARM64 PC

# MSI (also builds the binaries)
powershell -NoProfile -ExecutionPolicy Bypass -File scripts/build-windows-msi.ps1

# MSIX sideload package (Store-shaped; also builds the binaries)
powershell -NoProfile -ExecutionPolicy Bypass -File scripts/build-windows-msix.ps1
```

Windows loads the text service into each application, so its DLL must match the
application's architecture. The build makes one per architecture, as Mozc (and
marinaMoji) do:

| DLL | For | Built on |
|---|---|---|
| `TTimeTSF32.dll` | 32-bit applications (x64 and ARM64 Windows) | every PC |
| `TTimeTSF.dll` | x64 applications | every PC |
| `TTimeTSFArm64.dll` | native ARM64 applications | ARM64 PCs |
| `TTimeTSF64X.dll` | ARM64X forwarder: on ARM64 PCs, x64 apps (under emulation) and ARM64 apps share one 64-bit registration, which names this DLL; it hands x64 processes `TTimeTSF.dll` and ARM64 ones `TTimeTSFArm64.dll` | ARM64 PCs |

The C runtime is linked in statically (`/MT`, and `+crt-static` for Rust in
`.cargo/config.toml`), so the DLLs need no Visual C++ Redistributable on the machine.

Outputs under `build/windows/`:

- `stage/`: the whole set side by side (DLLs, `TTime.exe`, icon, word list), which
  `register.ps1` and the MSI use; `x86/`, `x64/`, `arm64/`: each architecture's build
- `TTimeTSF.dll`, `TTime.exe` (as before, for this PC)
- `T-Time-<version>-x64.msi` or `T-Time-<version>-arm64.msi` (from the MSI script, for
  the PC it runs on)
- `T-Time-<version>.msix` (from the MSIX script, x64 only; signed with a local test cert)

CI builds the x64 MSI on `windows-latest` and the ARM64 MSI on the native
`windows-11-arm` runner, and uploads both as artifacts (unsigned).
The MSI is built with WiX 5.0.2, pinned as a repo-local .NET tool
(`.config/dotnet-tools.json`; the script runs `dotnet tool restore`), so a global WiX of
another version is not used. WiX v5 is under the MS-RL only. WiX v6 and later add the
[Open Source Maintenance Fee EULA](https://docs.firegiant.com/wix/osmf/), which would
have to be read and accepted deliberately before moving up.

## Install

### MSI (preferred for everyday use)

```powershell
# elevated
msiexec /i build\windows\T-Time-0.1.0-x64.msi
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

Treat the MSIX as experimental; the MSI is the install path. The registration records
the DLL's path inside `WindowsApps`, which changes with every package version and
disappears on uninstall, so after an update or removal Windows points at a DLL that is
no longer there until you register again (or unregister). The test certificate lives in
your user certificate store (no key file or password on disk); trusting its `.cer`
lets the machine install anything signed with that key, so do it on a test machine.

### Local DLL (development)

`register.ps1` registers the whole set in `build\windows\stage`: the 64-bit DLL for
this PC (on ARM64 its registration names the forwarder) and `TTimeTSF32.dll` for 32-bit
apps. It first copies the set to `build\windows\registered\<time>\`, so applications
holding the DLLs open never stop the next build.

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

`register.ps1` puts a shortcut in the all-users Start Menu, as the MSI does;
`install-start-menu.ps1` adds a per-user one for a build you only want to run. This `.exe` is what you will wrap later when trying Store / MSIX packaging.

Preferences live in `HKCU\Software\T-Time` (shared by every app that loads the DLL).

| Value | Meaning | Applied by TSF today? |
|---|---|---|
| `StartMode` | 0 none, 1 Tibetan, 2 Latin (default before any choice) | Yes |
| `LatinLayout` | `auto` or an 8-digit KLID (e.g. Dvorak `00010409`) | Yes |
| `OutputPrecomposed` | 0/1 compatibility precomposed output | Yes |
| `AccentPalette` | 0/1 long-press accents in Latin mode | Yes |
| `SanskritSuggestions` | 0/1 IAST suggestions in Latin mode (Tab accepts) | Yes (needs `iast-lexicon.tsv` next to the DLL; read only there, and only once Latin mode is used: about 30 MB in each application) |
| `Style` | `bubblegum` / `brutal` / `greentea` / `vessel` / `killme` | Look of the toolbar and panels |
| `ShowToolbar` | 0/1 (default on) | Floating branded toolbar (mode, lock, Symbols, Stacker, Dictionary stub) |
| `DictionaryWebsite` | 0/1 (default off) | The Dictionary tab shows Steinert’s website instead of T-Time’s own pages; next time it opens |
| `ToolbarX` / `ToolbarY` | pixel origin of the floating toolbar | Yes (written when you drag the bar) |
| `NavigatorX` / `NavigatorY` | pixel origin of the Symbols/Stacker/Dictionary navigator | Yes (written when you move a panel) |
| `NavigatorHeight.1` | the navigator's height, the same for every tab | Yes |
| `NavigatorWidth` | the navigator's width, the same for every tab (drag an edge; Symbols and the Stacker re-flow to it) | Yes |
| `DebugKeys` | 0/1 key log under `%LOCALAPPDATA%\T-Time\keys.log` (events and timing, never the characters typed) | Yes (next focus) |
| `UpdateInBackground` | 0/1 (default on) the update task installs new versions | Yes (next run of the task) |
| `UpdatePrereleases` | 0/1 (default off) include release candidates (a release candidate build always follows them) | Yes |
| `UpdateAutoCheck` | stored for parity with macOS; not used on Windows (the task is the check) | No |
| `ModeLock` / `LastMode` | runtime mode memory (not Settings controls) | Yes |

After changing typing prefs, switch away from T-Time and back (or restart the host
app) so a new DLL activation reloads them.

## Updates

The MSI registers a scheduled task, **T-Time\Update**, that runs `TTime.exe --update`
as SYSTEM ten minutes after startup and every 6 hours (missed runs happen when the PC
is next on, and only with a network). It reads the signed-in user's
`UpdateInBackground` and `UpdatePrereleases`, asks GitHub for the newest release, and
installs it with Windows Installer, silently and without a restart: files in use (the
text service in running applications) are replaced for every program started
afterwards. The same rules as macOS decide what is newer (`windows/common/UpdateLogic`,
tested by `windows/tests/update_test.cpp`).

An MSI is installed only if its SHA-256 matches GitHub's digest and it has a valid
Authenticode signature from **Open Source Developer Daniel Patrick Morgan** (the Certum
certificate, `kPublisher` in `windows/settings/Updater.h`). The MSIs are signed after a
release is published, so until then the task skips that release and tries again later.
Downloads go to `%ProgramData%\T-Time\Updates`, which only SYSTEM and administrators
can change; the log is `update.log` there, and the last install's `msi.log`.

Settings, **Updates**: the two choices, and **Check Now**, which offers to install a
newer version through an elevated `TTime.exe --update --now` (one UAC prompt, with the
installer's progress shown). Uninstalling T-Time removes the task.

## Enable and test

| Action | Expected |
|---|---|
| Type `bkra` | Tibetan preedit (underlined) |
| Space | Commits `བཀྲ་` |
| Backspace | Edits the preedit |
| Escape | Cancels the preedit |
| Return mid-syllable | Commits it, then a new line |
| Left Shift tap | Toggles Tibetan / Latin (double tap locks) |
| Mode toolbar | Out-of-process branded bar: logo, Tibetan / Latin, lock, **Symbols**, **Stacker**, **Dictionary**; draggable; Bubblegum / Brutalist / GreenTea |
| Symbols | Navigator tab; toolbar **Symbols**, or double-tap right Shift when it was the last tab; arrows / Enter / click; Tab cycles tabs (Shift+Tab cycles categories) |
| Stacker | Navigator tab; toolbar **Stacker**, or double-tap right Shift when it was the last tab; click letters or type EWTS; Enter inserts; Tab cycles tabs |
| Dictionary | Navigator tab; toolbar **Dictionary**, or the right-Shift double tap when it was the last tab; Steinert API + personal lexicon (WebView2). Tibetan links look themselves up; + / notes edit markdown in place. Settings › Dictionary switches to the website (no personal lexicon UI) |
| Accent strip | Latin mode: hold `a`, `n`, `s`, … for IAST variants; arrows / Tab / 1–9 / click |
| Switch to another app | Starts in the mode last chosen, or the locked mode |
| Latin mode | ASCII passes through |
| Your Latin layout (Dvorak, …) | EWTS keys follow Settings → Latin keyboard (`auto` = first Latin layout in the language list) |
| Latin mode + type `prajna` | Suggestion list appears; arrows move, Tab accepts the highlighted word |
| Ctrl+S, Alt+F, … | Reach the application; Ctrl or Alt alone commits nothing |
| Click another window mid-syllable | The syllable is committed where it was typed |

Word should behave the same for basic composition. Dictionary opens an out-of-process
panel; if WebView2 is missing, the panel shows an install hint instead of the page.

- **Direct layouts and Latin keyboard (ThinkPad, 2026-12-02 Europe/Paris):** With
  Settings → Latin keyboard set to **US Dvorak** (`00010409`), positional schemes
  still follow **physical** keys, not the Dvorak letter labels — same seam as
  issue #16. Built and registered from `main` (`804d9a5`); `TTimeShellTests` passed.
  - **Dzongkha:** full E/D/C/B base and shift rows matched the table (including
    E00 `§`/`±` and Space → tsheg). Left Shift tap toggles Latin. EWTS on the same
    Dvorak layout and Ctrl shortcuts were fine.
  - **Option / AltGr:** under a direct scheme the TIP claims Alt (`PreserveKey`)
    and a per-thread keyboard hook handles Alt+letter (those arrive as SYSKEY
    and skip the normal TSF key sink). Verified on US Dvorak: option row
    `1234ྈྉྌྃཊཋཌཎ༓྾༃༏` matched the table. Under EWTS, Alt+F still reaches
    the application.

## FFI smoke (no IME)

To exercise only the C ABI without TSF:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File scripts/build-ffi-smoke.ps1
.\build\ffi-smoke.exe
```
