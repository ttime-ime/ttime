# Builds a sideloadable MSIX for the T-Time companion app + TIP DLL.
# Output: build/windows/T-Time-<version>.msix (+ test certificate on first run)
#
# Why MSIX + elevated register?
#   The Start Menu / Store shape is TTime.exe in an MSIX. TSF still writes
#   HKLM\SOFTWARE\Microsoft\CTF\TIP, which needs admin — open the app and use
#   "Register input method…" once after sideload. For everyday installs, prefer the MSI.
$ErrorActionPreference = "Stop"
Set-Location (Split-Path $PSScriptRoot -Parent)
$env:Path = "$env:USERPROFILE\.cargo\bin;$env:Path"

$version = "0.1.0"
if (Test-Path "crates\ttime-ffi\Cargo.toml") {
    $m = Select-String -Path "crates\ttime-ffi\Cargo.toml" -Pattern '^version\s*=\s*"([^"]+)"' |
        Select-Object -First 1
    if ($m) { $version = $m.Matches[0].Groups[1].Value }
}
# Appx Identity.Version must be four parts.
$identityVersion = if ($version -match '^\d+\.\d+\.\d+$') { "$version.0" } else { $version }

# Binaries (the x64 DLL and app: the MSIX is x64 only for now)
powershell -NoProfile -ExecutionPolicy Bypass -File scripts\build-windows-tsf.ps1
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

$dll = Get-ChildItem "build\windows\x64" -Recurse -Filter TTimeTSF.dll -ErrorAction SilentlyContinue |
    Sort-Object LastWriteTime -Descending | Select-Object -First 1
$exe = Get-ChildItem "build\windows\x64" -Recurse -Filter TTime.exe -ErrorAction SilentlyContinue |
    Sort-Object LastWriteTime -Descending | Select-Object -First 1
if (-not $dll) { $dll = Get-Item "build\windows\TTimeTSF.dll" -ErrorAction SilentlyContinue }
if (-not $exe) { $exe = Get-Item "build\windows\TTime.exe" -ErrorAction SilentlyContinue }
if (-not $dll -or -not $exe) {
    Write-Error "TTimeTSF.dll or TTime.exe missing; build-windows-tsf.ps1 must succeed first."
}
$lex = "data\sanskrit\iast-lexicon.tsv"
if (-not (Test-Path $lex)) {
    Write-Error "missing $lex"
}

# Layout: build/windows/msix-root/
$root = "build\windows\msix-root"
if (Test-Path $root) { Remove-Item -Recurse -Force $root }
New-Item -ItemType Directory -Force -Path "$root\Assets" | Out-Null

Copy-Item -Force $exe.FullName "$root\TTime.exe"
Copy-Item -Force $dll.FullName "$root\TTimeTSF.dll"
Copy-Item -Force $lex "$root\iast-lexicon.tsv"

$manifestSrc = Get-Content "windows\msix\AppxManifest.xml" -Raw
$manifestSrc = $manifestSrc -replace 'Version="0\.1\.0\.0"', "Version=`"$identityVersion`""
# MakeAppx rejects a UTF-8 BOM.
$utf8 = New-Object System.Text.UTF8Encoding $false
[System.IO.File]::WriteAllText((Join-Path (Resolve-Path $root).Path "AppxManifest.xml"), $manifestSrc, $utf8)

# Tile / store PNGs from the app icon (System.Drawing).
Add-Type -AssemblyName System.Drawing
function New-LogoPng([string]$path, [int]$w, [int]$h, [bool]$wide = $false) {
    $bmp = New-Object System.Drawing.Bitmap $w, $h
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::HighQuality
    $g.Clear([System.Drawing.Color]::FromArgb(255, 176, 28, 52))
    $brush = New-Object System.Drawing.SolidBrush ([System.Drawing.Color]::FromArgb(255, 255, 244, 230))
    $fontPx = if ($wide) { [Math]::Max(24, $h * 0.45) } else { [Math]::Max(12, $w * 0.55) }
    $font = New-Object System.Drawing.Font 'Segoe UI', $fontPx, ([System.Drawing.FontStyle]::Bold), ([System.Drawing.GraphicsUnit]::Pixel)
    $sf = New-Object System.Drawing.StringFormat
    $sf.Alignment = [System.Drawing.StringAlignment]::Center
    $sf.LineAlignment = [System.Drawing.StringAlignment]::Center
    $label = if ($wide) { 'T-Time' } else { 'T' }
    $g.DrawString($label, $font, $brush, (New-Object System.Drawing.RectangleF 0, 0, $w, $h), $sf)
    $bmp.Save($path, [System.Drawing.Imaging.ImageFormat]::Png)
    $g.Dispose(); $font.Dispose(); $brush.Dispose(); $bmp.Dispose()
}
New-LogoPng "$root\Assets\StoreLogo.png" 50 50
New-LogoPng "$root\Assets\Square44x44Logo.png" 44 44
New-LogoPng "$root\Assets\Square150x150Logo.png" 150 150
New-LogoPng "$root\Assets\Wide310x150Logo.png" 310 150 $true
New-LogoPng "$root\Assets\SplashScreen.png" 620 300 $true

# Windows SDK tools
function Find-SdkTool([string]$name) {
    $cmd = Get-Command $name -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    $bins = Get-ChildItem 'C:\Program Files (x86)\Windows Kits\10\bin' -Directory -ErrorAction SilentlyContinue |
        Sort-Object Name -Descending
    foreach ($b in $bins) {
        $p = Join-Path $b.FullName "x64\$name"
        if (Test-Path $p) { return $p }
    }
    return $null
}
$makeappx = Find-SdkTool 'makeappx.exe'
$signtool = Find-SdkTool 'signtool.exe'
if (-not $makeappx) { Write-Error "makeappx.exe not found (install the Windows 10/11 SDK)." }
if (-not $signtool) { Write-Error "signtool.exe not found (install the Windows 10/11 SDK)." }

$msixOut = "build\windows\T-Time-$version.msix"
if (Test-Path $msixOut) { Remove-Item -Force $msixOut }
& $makeappx pack /d (Resolve-Path $root).Path /p (Join-Path (Resolve-Path 'build\windows').Path "T-Time-$version.msix") /o
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

# Self-signed test certificate, kept in the current user's certificate store and used
# from there by thumbprint: no private-key file and no password on disk or in this
# script. Only the public .cer is exported, for trusting it on a test machine. CI
# creates a new one on every run, so a CI .msix needs that run's .cer.
$certDir = "build\windows\msix-cert"
New-Item -ItemType Directory -Force -Path $certDir | Out-Null
$cer = Join-Path $certDir "ttime-msix-test.cer"
$cert = Get-ChildItem Cert:\CurrentUser\My |
    Where-Object { $_.Subject -eq "CN=T-Time" -and $_.FriendlyName -eq "T-Time MSIX Test" -and $_.HasPrivateKey -and $_.NotAfter -gt (Get-Date) } |
    Sort-Object NotAfter -Descending | Select-Object -First 1
if (-not $cert) {
    $cert = New-SelfSignedCertificate `
        -Type Custom `
        -Subject "CN=T-Time" `
        -KeyUsage DigitalSignature `
        -FriendlyName "T-Time MSIX Test" `
        -CertStoreLocation "Cert:\CurrentUser\My" `
        -TextExtension @("2.5.29.37={text}1.3.6.1.5.5.7.3.3", "2.5.29.19={text}")
    Write-Host "Created test certificate $($cert.Thumbprint) in Cert:\CurrentUser\My"
}
Export-Certificate -Cert $cert -FilePath $cer | Out-Null
Write-Host "Test certificate (public part): $cer"
Write-Host "  Trusting it lets this machine install anything signed with its key; use a test machine."

& $signtool sign /fd SHA256 /sha1 $cert.Thumbprint /s My $msixOut
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host "built $msixOut"
Write-Host ""
Write-Host "Sideload (PowerShell):"
Write-Host "  # once per machine, elevated — trust the test publisher:"
Write-Host "  Import-Certificate -FilePath $cer -CertStoreLocation Cert:\LocalMachine\TrustedPeople"
Write-Host "  Add-AppxPackage -Path $msixOut"
Write-Host "  # then open Start → T-Time → Register input method… (UAC)"
Write-Host "  # or use the MSI for a one-shot elevated install."
