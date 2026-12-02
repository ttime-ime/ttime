# Builds the T-Time binaries for every architecture this PC can produce, then a WiX v5
# MSI for this PC's architecture:
#   on x64:   build/windows/T-Time-<version>-x64.msi   (x64 and 32-bit text service)
#   on ARM64: build/windows/T-Time-<version>-arm64.msi (ARM64, x64, the ARM64X forwarder
#             and 32-bit)
$ErrorActionPreference = "Stop"
Set-Location (Split-Path $PSScriptRoot -Parent)
$env:Path = "$env:USERPROFILE\.cargo\bin;$env:Path"
$osArch = [System.Runtime.InteropServices.RuntimeInformation]::OSArchitecture.ToString()
$msiArch = if ($osArch -eq "Arm64") { "arm64" } else { "x64" }

. "$PSScriptRoot\version.ps1"
$version = $TTimeVersion

# Binaries: every architecture, staged side by side in build\windows\stage.
$shell = (Get-Process -Id $PID).Path
& $shell -NoProfile -ExecutionPolicy Bypass -File scripts\build-windows-tsf.ps1
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

$payload = "build\windows\stage"
$needed = @("TTimeTSF.dll", "TTimeTSF32.dll", "TTime.exe", "WebView2Loader.dll", "ttime.ico", "iast-lexicon.tsv",
    "assets\symbols-art.png", "assets\stacker-art.png", "assets\symbols-brutal.png",
    "assets\stacker-art-brutal.png", "assets\symbols-greentea.png", "assets\stacker-art-greentea.png",
    "assets\toolbar-logo-greentea.png", "assets\toolbar-logo-greentea-dark.png",
    "assets\symbols-vessel.png", "assets\stacker-art-vessel.png", "assets\toolbar-logo-vessel.png", "assets\toolbar-logo-vessel-dark.png",
    "assets\symbols-killme.png", "assets\stacker-art-killme.png", "assets\toolbar-logo-killme.png", "assets\toolbar-logo-killme-dark.png", "assets\fonts\Nunito-Regular.ttf", "assets\fonts\NotoSerifTibetan.ttf",
    "assets\dictionary.html")
if ($msiArch -eq "arm64") { $needed += @("TTimeTSFArm64.dll", "TTimeTSF64X.dll") }
foreach ($f in $needed) {
    if (-not (Test-Path (Join-Path $payload $f))) {
        Write-Error "missing $payload\$f; build-windows-tsf.ps1 must succeed first."
    }
}
$payloadDir = (Resolve-Path $payload).Path

# WiX is pinned to v5 (5.0.2) as a repo-local .NET tool (.config/dotnet-tools.json),
# so a global WiX of another version is never used. v5 is under the MS-RL only; WiX v6
# and later add the Open Source Maintenance Fee EULA, which this script must not accept
# on anyone's behalf. The UI extension is pinned to the same version, in the repo-local
# extension cache (.wix/, ignored by git).
$wixVersion = "5.0.2"
dotnet tool restore
if ($LASTEXITCODE -ne 0) {
    Write-Error "dotnet tool restore failed (install the .NET SDK 8 or later)."
}
& dotnet tool run wix extension add "WixToolset.UI.wixext/$wixVersion"
if ($LASTEXITCODE -ne 0) {
    Write-Error "could not add WixToolset.UI.wixext/$wixVersion"
}
$installerDir = (Resolve-Path "windows\installer").Path
$msiOut = "build\windows\T-Time-$version-$msiArch.msi"
& dotnet tool run wix build `
    "$installerDir\Package.wxs" `
    -ext "WixToolset.UI.wixext/$wixVersion" `
    -d "TTimeVersion=$TTimeWindowsVersion" `
    -d "TTimePayloadDir=$payloadDir" `
    -d "TTimeInstallerDir=$installerDir" `
    -arch $msiArch `
    -out $msiOut
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host "built $msiOut"
Write-Host "Install (elevated): msiexec /i $msiOut"
Write-Host "Then pick T-Time from the taskbar input menu (Win+Space)."
