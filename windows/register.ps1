# Register or unregister the T-Time Text Service (requires Administrator).
# Also enables T-Time only for the current user (no other Tibetan IMEs), and
# installs a Start Menu shortcut to the companion app (TTime.exe).
# Usage:
#   powershell -File windows/register.ps1
#   powershell -File windows/register.ps1 -Unregister
#   powershell -File windows/register.ps1 -Dll path\to\TTimeTSF.dll
param(
    [string]$Dll = "",
    [switch]$Unregister
)

$ErrorActionPreference = "Stop"
$root = Split-Path $PSScriptRoot -Parent
if (-not $Dll) {
    # Prefer the newest local build: ninja output, then build\windows.
    $found = Get-ChildItem -Path (Join-Path $root "build\windows\ninja") -Recurse -Filter TTimeTSF.dll -ErrorAction SilentlyContinue |
        Sort-Object LastWriteTime -Descending
    if ($found) { $Dll = $found[0].FullName }
    elseif (Test-Path (Join-Path $root "build\windows\TTimeTSF.dll")) {
        $Dll = Join-Path $root "build\windows\TTimeTSF.dll"
    }
}
if (-not $Dll -or -not (Test-Path $Dll)) {
    Write-Error "DLL not found. Build first with: powershell -File scripts/build-windows-tsf.ps1"
}

$identity = [Security.Principal.WindowsIdentity]::GetCurrent()
$principal = New-Object Security.Principal.WindowsPrincipal($identity)
if (-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    Write-Error "Run this script from an elevated PowerShell (Run as administrator)."
}

$regsvr = Join-Path $env:SystemRoot "System32\regsvr32.exe"
$rundll = Join-Path $env:SystemRoot "System32\rundll32.exe"
$dllDir = Split-Path $Dll -Parent

function Find-TTimeApp {
    $names = @("TTime.exe", "TTimeSettings.exe")
    foreach ($dir in @($dllDir, (Join-Path $root "build\windows\ninja"), (Join-Path $root "build\windows"))) {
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
    & $regsvr /s /u $Dll
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    Remove-StartMenuShortcut
    Write-Host "Unregistered $Dll"
} else {
    & $regsvr /s $Dll
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    Invoke-UserTip -Entry "EnableLanguageForUser"
    Install-StartMenuShortcut -Target $app
    Write-Host "Registered $Dll"
    if ($app) {
        Write-Host "App: $app"
        Write-Host "  Start Menu → T-Time  (or the floating toolbar Settings button)"
    } else {
        Write-Host "Warning: TTime.exe not found; Start Menu shortcut was skipped."
    }
    Write-Host ""
    Write-Host "T-Time is enabled for your account (this tip only — not other Tibetan IMEs)."
    Write-Host "Pick T-Time from the taskbar input menu (Win+Space) and type in Notepad."
    Write-Host "If it is missing, sign out once or restart the host app so the list refreshes."
}
