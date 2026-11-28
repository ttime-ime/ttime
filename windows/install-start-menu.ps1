# Installs a per-user Start Menu shortcut to the T-Time companion app (no admin).
# Safe to re-run after every local build.
param(
    [string]$Exe = ""
)

$ErrorActionPreference = "Stop"
$root = Split-Path $PSScriptRoot -Parent
if (-not $Exe) {
    foreach ($c in @(
        (Join-Path $root "build\windows\ninja\TTime.exe"),
        (Join-Path $root "build\windows\TTime.exe")
    )) {
        if (Test-Path $c) {
            if (-not $Exe) { $Exe = $c }
            elseif ((Get-Item $c).LastWriteTime -gt (Get-Item $Exe).LastWriteTime) { $Exe = $c }
        }
    }
}
if (-not $Exe -or -not (Test-Path $Exe)) {
    Write-Error "TTime.exe not found. Build first: powershell -File scripts/build-windows-tsf.ps1"
}

$programs = Join-Path $env:AppData "Microsoft\Windows\Start Menu\Programs\T-Time"
New-Item -ItemType Directory -Force -Path $programs | Out-Null
$lnkPath = Join-Path $programs "T-Time.lnk"
$wsh = New-Object -ComObject WScript.Shell
$lnk = $wsh.CreateShortcut($lnkPath)
$lnk.TargetPath = (Resolve-Path $Exe).Path
$lnk.WorkingDirectory = (Split-Path (Resolve-Path $Exe).Path -Parent)
$lnk.Description = "T-Time preferences"
$ico = Join-Path $root "windows\settings\assets\ttime.ico"
if (Test-Path $ico) { $lnk.IconLocation = "$ico,0" }
$lnk.Save()
$old = Join-Path $programs "T-Time Settings.lnk"
if (Test-Path $old) { Remove-Item -Force $old }
Write-Host "Start Menu shortcut: $lnkPath"
Write-Host "Open from the Start menu by typing T-Time."
