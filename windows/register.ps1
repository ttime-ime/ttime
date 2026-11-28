# Register or unregister the T-Time Text Service (requires Administrator).
# Also installs a Start Menu shortcut to the T-Time companion app (TTime.exe).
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
    $candidates = @(
        (Join-Path $root "build\windows\ninja\tip\TTimeTSF.dll"),
        (Join-Path $root "build\windows\ninja\TTimeTSF.dll"),
        (Join-Path $root "build\windows\TTimeTSF.dll")
    )
    foreach ($c in $candidates) {
        if (Test-Path $c) {
            if (-not $Dll) { $Dll = $c }
            elseif ((Get-Item $c).LastWriteTime -gt (Get-Item $Dll).LastWriteTime) { $Dll = $c }
        }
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
    $dirs = @(
        (Join-Path $env:ProgramData "Microsoft\Windows\Start Menu\Programs\T-Time"),
        (Join-Path $env:AppData "Microsoft\Windows\Start Menu\Programs\T-Time")
    )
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

$app = Find-TTimeApp

if ($Unregister) {
    & $regsvr /s /u $Dll
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    Remove-StartMenuShortcut
    Write-Host "Unregistered $Dll"
} else {
    & $regsvr /s $Dll
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    Install-StartMenuShortcut -Target $app
    Write-Host "Registered $Dll"
    if ($app) {
        Write-Host "App: $app"
        Write-Host "  Start Menu → T-Time  (or the floating toolbar Settings button)"
    } else {
        Write-Host "Warning: TTime.exe not found; Start Menu shortcut was skipped."
    }
    Write-Host ""
    Write-Host "Next: Settings → Time & Language → Language & region → add Tibetan (PRC) if needed,"
    Write-Host "  then Tibetan → Language options → Keyboards → Add a keyboard → T-Time"
    Write-Host "Then pick T-Time from the taskbar input menu and type in Notepad."
}
