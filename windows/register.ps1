# Register or unregister the T-Time Text Service (requires Administrator).
# Also enables T-Time only for the current user (no other Tibetan IMEs), and
# installs a Start Menu shortcut to the companion app (TTime.exe).
#
# It registers every architecture in the set (build\windows\stage from
# scripts\build-windows-tsf.ps1): the 64-bit DLL for this PC (TTimeTSF.dll, or on ARM64
# TTimeTSFArm64.dll, which points 64-bit apps at the TTimeTSF64X.dll forwarder) and
# TTimeTSF32.dll for 32-bit apps. The set is first copied to a folder of its own under
# build\windows\registered\, so that applications holding the DLLs open never stop the
# next build from replacing build\windows\stage.
# Usage:
#   powershell -File windows/register.ps1
#   powershell -File windows/register.ps1 -Unregister
#   powershell -File windows/register.ps1 -Dir path\to\folder   # a folder with the DLLs
param(
    [string]$Dir = "",
    [string]$Dll = "",   # older form: any T-Time DLL; its folder is used
    [switch]$Unregister
)

$ErrorActionPreference = "Stop"
$root = Split-Path $PSScriptRoot -Parent
if (-not $Dir -and $Dll) { $Dir = Split-Path $Dll -Parent }
if (-not $Dir) { $Dir = Join-Path $root "build\windows\stage" }
$osArch = [System.Runtime.InteropServices.RuntimeInformation]::OSArchitecture.ToString()
$tip64Name = if ($osArch -eq "Arm64") { "TTimeTSFArm64.dll" } else { "TTimeTSF.dll" }
if (-not (Test-Path (Join-Path $Dir $tip64Name))) {
    Write-Error "$tip64Name not found in $Dir. Build first with: powershell -File scripts/build-windows-tsf.ps1"
}

$identity = [Security.Principal.WindowsIdentity]::GetCurrent()
$principal = New-Object Security.Principal.WindowsPrincipal($identity)
if (-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    Write-Error "Run this script from an elevated PowerShell (Run as administrator)."
}

$regsvr = Join-Path $env:SystemRoot "System32\regsvr32.exe"
$regsvr32bit = Join-Path $env:SystemRoot "SysWOW64\regsvr32.exe"
$rundll = Join-Path $env:SystemRoot "System32\rundll32.exe"

# Pre-release placeholder GUIDs (replaced by the stable pair in Guids.cpp). Left behind
# they show up as a second "T-Time" in the input menu.
$legacyTips = @(
    @{
        Clsid   = "{B7E4C2A1-9F3D-4E8B-A1C6-2D5E8F0A1B3C}"
        Profile = "{C8F5D3B2-0A4E-5F9C-B2D7-3E6F9A1B2C4D}"
    }
)

function Remove-RegistryTree {
    param([string]$Path)
    if (Test-Path $Path) {
        Remove-Item -LiteralPath $Path -Recurse -Force -ErrorAction SilentlyContinue
        Write-Host "Removed $Path"
    }
}

function Uninstall-LayoutOrTip {
    param([string]$Clsid, [string]$Profile)
    # Same tip string Register.cpp builds: "0x0451:{clsid}{profile}"
    $tip = "0x0451:$Clsid$Profile"
    $inputDll = Join-Path $env:SystemRoot "System32\input.dll"
    if (-not (Test-Path $inputDll)) { return }
    try {
        Add-Type -Namespace TTimeReg -Name InputDll -MemberDefinition @"
[System.Runtime.InteropServices.DllImport("input.dll", CharSet = System.Runtime.InteropServices.CharSet.Unicode)]
public static extern bool InstallLayoutOrTip(string psz, uint dwFlags);
"@ -ErrorAction SilentlyContinue
    } catch {}
    try {
        # 0x1 = ILOT_UNINSTALL
        [void][TTimeReg.InputDll]::InstallLayoutOrTip($tip, 1)
        Write-Host "Uninstalled layout tip $tip"
    } catch {
        Write-Host "Could not call InstallLayoutOrTip for $tip ($_)"
    }
}

function Remove-LegacyTTimeTips {
    foreach ($tip in $legacyTips) {
        $clsid = $tip.Clsid
        $profile = $tip.Profile
        Write-Host "Cleaning legacy T-Time $clsid ..."
        Uninstall-LayoutOrTip -Clsid $clsid -Profile $profile

        # Machine COM + TSF tip tables (64-bit and WOW64).
        Remove-RegistryTree "HKLM:\SOFTWARE\Classes\CLSID\$clsid"
        Remove-RegistryTree "HKLM:\SOFTWARE\Classes\WOW6432Node\CLSID\$clsid"
        Remove-RegistryTree "HKLM:\SOFTWARE\Microsoft\CTF\TIP\$clsid"
        Remove-RegistryTree "HKLM:\SOFTWARE\WOW6432Node\Microsoft\CTF\TIP\$clsid"

        # Per-user assembly / sort-order entries that still name the old CLSID.
        $asmRoot = "HKCU:\Software\Microsoft\CTF\Assemblies\0x00000451"
        if (Test-Path $asmRoot) {
            Get-ChildItem $asmRoot -ErrorAction SilentlyContinue | ForEach-Object {
                $def = (Get-ItemProperty $_.PSPath -ErrorAction SilentlyContinue).Default
                if ($def -eq $clsid) {
                    Remove-RegistryTree $_.PSPath
                }
            }
        }
        $sortRoot = "HKCU:\Software\Microsoft\CTF\SortOrder\AssemblyItem\0x00000451"
        if (Test-Path $sortRoot) {
            Get-ChildItem $sortRoot -Recurse -ErrorAction SilentlyContinue | ForEach-Object {
                $c = (Get-ItemProperty $_.PSPath -ErrorAction SilentlyContinue).CLSID
                if ($c -eq $clsid) {
                    # Remove the numbered slot (…\00000000); if that empties the parent, drop it.
                    $parent = Split-Path $_.PSPath -Parent
                    Remove-RegistryTree $_.PSPath
                    if ((Test-Path $parent) -and -not (Get-ChildItem $parent -ErrorAction SilentlyContinue)) {
                        Remove-RegistryTree $parent
                    }
                }
            }
        }
        Remove-RegistryTree "HKCU:\Software\Microsoft\CTF\TIP\$clsid"
    }
}

# Always scrub legacy placeholders so the input menu never lists two T-Times.
Remove-LegacyTTimeTips

if (-not $Unregister) {
    # Register a private copy, so the build folder stays free to be rebuilt.
    $stamp = Get-Date -Format "yyyyMMddHHmmss"
    $regRoot = Join-Path $root "build\windows\registered"
    $copy = Join-Path $regRoot $stamp
    New-Item -ItemType Directory -Force -Path $copy | Out-Null
    # Recurse so toolbar assets\ next to TTime.exe is included.
    Copy-Item -Force -Recurse (Join-Path $Dir "*") $copy
    # Older copies that no application still has open.
    Get-ChildItem -Path $regRoot -Directory -ErrorAction SilentlyContinue |
        Where-Object { $_.FullName -ne $copy } |
        ForEach-Object { Remove-Item -Recurse -Force $_.FullName -ErrorAction SilentlyContinue }
    $Dir = $copy
}
$Dll = Join-Path $Dir $tip64Name
$Dll32 = Join-Path $Dir "TTimeTSF32.dll"
$dllDir = $Dir

function Find-TTimeApp {
    $names = @("TTime.exe", "TTimeSettings.exe")
    foreach ($dir in @($dllDir, (Join-Path $root "build\windows"))) {
        foreach ($name in $names) {
            $p = Join-Path $dir $name
            if (Test-Path $p) { return $p }
        }
    }
    return $null
}

function Install-StartMenuShortcut {
    param([string]$Target)
    if (-not $Target -or -not (Test-Path $Target)) { return }
    $wsh = New-Object -ComObject WScript.Shell
    # All users only (this script runs elevated and the input method is registered for
    # the whole machine); one entry, not a second per-user copy beside it.
    $dirs = @(
        (Join-Path $env:ProgramData "Microsoft\Windows\Start Menu\Programs\T-Time")
    )
    $perUser = Join-Path $env:AppData "Microsoft\Windows\Start Menu\Programs\T-Time"
    if (Test-Path $perUser) { Remove-Item -Recurse -Force $perUser }  # from older versions
    foreach ($programs in $dirs) {
        try {
            New-Item -ItemType Directory -Force -Path $programs | Out-Null
            $lnkPath = Join-Path $programs "T-Time.lnk"
            $lnk = $wsh.CreateShortcut($lnkPath)
            $lnk.TargetPath = $Target
            $lnk.WorkingDirectory = (Split-Path $Target -Parent)
            $lnk.Description = "T-Time preferences"
            $ico = Join-Path (Split-Path $Target -Parent) "ttime.ico"
            if (-not (Test-Path $ico)) {
                $ico = Join-Path $root "windows\settings\assets\ttime.ico"
            }
            if (Test-Path $ico) { $lnk.IconLocation = "$ico,0" }
            $lnk.Save()
            Write-Host "Start Menu: $lnkPath"
            # Remove the older "T-Time Settings" name if present.
            $old = Join-Path $programs "T-Time Settings.lnk"
            if (Test-Path $old) { Remove-Item -Force $old }
        } catch {
            Write-Host "Could not create shortcut under $programs ($_)"
        }
    }
}

function Remove-StartMenuShortcut {
    foreach ($programs in @(
        (Join-Path $env:ProgramData "Microsoft\Windows\Start Menu\Programs\T-Time"),
        (Join-Path $env:AppData "Microsoft\Windows\Start Menu\Programs\T-Time")
    )) {
        if (Test-Path $programs) {
            Remove-Item -Recurse -Force $programs
            Write-Host "Removed Start Menu folder $programs"
        }
    }
}

function Invoke-UserTip {
    param([string]$Entry)
    # HKCU enable/disable for this tip only (elevated session still uses this user's hive).
    & $rundll $Dll $Entry
}

$app = Find-TTimeApp

if ($Unregister) {
    Invoke-UserTip -Entry "DisableLanguageForUser"
    # Unregistering removes T-Time's entries whichever copy they point at.
    if (Test-Path $Dll32) { & $regsvr32bit /s /u $Dll32 }
    & $regsvr /s /u $Dll
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    Remove-StartMenuShortcut
    Write-Host "Unregistered T-Time"
} else {
    & $regsvr /s $Dll
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    if (Test-Path $Dll32) {
        & $regsvr32bit /s $Dll32
        if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    } else {
        Write-Host "Note: TTimeTSF32.dll not in the set; 32-bit applications will not offer T-Time."
    }
    Invoke-UserTip -Entry "EnableLanguageForUser"
    Install-StartMenuShortcut -Target $app
    Write-Host "Registered $Dll$(if (Test-Path $Dll32) { " and $Dll32" })"
    if ($app) {
        Write-Host "App: $app"
        Write-Host "  Start Menu -> T-Time"
    } else {
        Write-Host "Warning: TTime.exe not found; Start Menu shortcut was skipped."
    }
    Write-Host ""
    Write-Host "T-Time is enabled for your account (this tip only - not other Tibetan IMEs)."
    Write-Host "Pick T-Time from the taskbar input menu (Win+Space) and type in Notepad."
    Write-Host "If it is missing, sign out once or restart the host app so the list refreshes."
}
