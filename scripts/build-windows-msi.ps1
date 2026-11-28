# Builds TTimeTSF.dll + TTime.exe, then a WiX v5 MSI.
# Output: build/windows/T-Time-<version>.msi
$ErrorActionPreference = "Stop"
Set-Location (Split-Path $PSScriptRoot -Parent)
$env:Path = "$env:USERPROFILE\.cargo\bin;$env:Path"

$version = "0.1.0"
if (Test-Path "crates\ttime-ffi\Cargo.toml") {
    $m = Select-String -Path "crates\ttime-ffi\Cargo.toml" -Pattern '^version\s*=\s*"([^"]+)"' |
        Select-Object -First 1
    if ($m) { $version = $m.Matches[0].Groups[1].Value }
}

# Binaries
powershell -NoProfile -ExecutionPolicy Bypass -File scripts\build-windows-tsf.ps1
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

# Prefer freshly built copies under ninja/ when build\windows\TTimeTSF.dll is locked
# by a running host (Notepad / Cursor loading the TIP).
$payload = "build\windows\msi-payload"
New-Item -ItemType Directory -Force -Path $payload | Out-Null
$dll = Get-Item "build\windows\ninja\tip\TTimeTSF.dll" -ErrorAction SilentlyContinue
if (-not $dll) {
    $dll = Get-ChildItem "build\windows\ninja" -Recurse -Filter TTimeTSF.dll -ErrorAction SilentlyContinue |
        Sort-Object LastWriteTime -Descending | Select-Object -First 1
}
$exe = Get-ChildItem "build\windows\ninja" -Recurse -Filter TTime.exe -ErrorAction SilentlyContinue |
    Sort-Object LastWriteTime -Descending | Select-Object -First 1
if (-not $dll) { $dll = Get-Item "build\windows\TTimeTSF.dll" -ErrorAction SilentlyContinue }
if (-not $exe) { $exe = Get-Item "build\windows\TTime.exe" -ErrorAction SilentlyContinue }
if (-not $dll -or -not $exe) {
    Write-Error "TTimeTSF.dll or TTime.exe missing; build-windows-tsf.ps1 must succeed first."
}
Copy-Item -Force $dll.FullName "$payload\TTimeTSF.dll"
Copy-Item -Force $exe.FullName "$payload\TTime.exe"
$ico = "windows\settings\assets\ttime.ico"
if (-not (Test-Path $ico)) {
    Write-Error "missing $ico (Start Menu / MSI icon)"
}
Copy-Item -Force $ico "$payload\ttime.ico"
$lex = "data\sanskrit\iast-lexicon.tsv"
if (-not (Test-Path $lex)) {
    Write-Error "missing $lex (Sanskrit suggestions need the bundled word list)"
}
Copy-Item -Force $lex "$payload\iast-lexicon.tsv"
$payloadDir = (Resolve-Path $payload).Path

# WiX CLI (v5+; current global tool is v7 and needs OSMF EULA acceptance once)
$wix = Get-Command wix -ErrorAction SilentlyContinue
if (-not $wix) {
    Write-Host "Installing WiX CLI (dotnet tool)..."
    dotnet tool update --global wix
    if ($LASTEXITCODE -ne 0) {
        dotnet tool install --global wix
    }
    $env:Path = "$env:USERPROFILE\.dotnet\tools;$env:Path"
    $wix = Get-Command wix -ErrorAction SilentlyContinue
}
if (-not $wix) {
    Write-Error "wix CLI not found. Install .NET SDK and run: dotnet tool install -g wix"
}

# WiX v7 OSMF EULA (https://wixtoolset.org/osmf/) — once per machine/user.
& wix eula accept wix7
if ($LASTEXITCODE -ne 0) {
    Write-Error "Could not accept the WiX OSMF EULA (wix eula accept wix7)."
}

# UI extension for WixUI_Minimal
& wix extension add -g WixToolset.UI.wixext 2>$null
$installerDir = (Resolve-Path "windows\installer").Path
$msiOut = "build\windows\T-Time-$version.msi"
& wix build `
    "$installerDir\Package.wxs" `
    -ext WixToolset.UI.wixext `
    -acceptEula wix7 `
    -d "TTimeVersion=$version" `
    -d "TTimePayloadDir=$payloadDir" `
    -d "TTimeInstallerDir=$installerDir" `
    -arch x64 `
    -out $msiOut
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host "built $msiOut"
Write-Host "Install (elevated): msiexec /i $msiOut"
Write-Host "Then: Settings → Language → Tibetan (PRC) → add keyboard → T-Time"
