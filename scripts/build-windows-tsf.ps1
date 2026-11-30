# Builds the Windows TSF text service and the T-Time companion app against ttime-ffi.
#
#   powershell -File scripts\build-windows-tsf.ps1             # every architecture for this PC
#   powershell -File scripts\build-windows-tsf.ps1 -Arch x86   # one architecture only
#
# Each architecture gets its own DLL, because Windows loads the text service into every
# application and the DLL must match the application:
#   TTimeTSF32.dll    x86, for 32-bit apps (on x64 and ARM64 Windows)
#   TTimeTSF.dll      x64
#   TTimeTSFArm64.dll ARM64, plus TTimeTSF64X.dll, the ARM64X forwarder registered on ARM64
#                     PCs (scripts\build-windows-tip-forwarder.ps1)
# On an x64 PC everything is built for x86 and x64; on an ARM64 PC, for all three.
#
# Output: build\windows\<arch>\ for each architecture, and build\windows\stage\ with the
# whole set side by side (what register.ps1 and the MSI install). build\windows\TTimeTSF.dll
# and TTime.exe are kept as before, for this PC's architecture.
param(
    [ValidateSet("", "x86", "x64", "arm64")][string]$Arch = ""
)
$ErrorActionPreference = "Stop"
. "$PSScriptRoot\version.ps1"
Set-Location (Split-Path $PSScriptRoot -Parent)
$env:Path = "$env:USERPROFILE\.cargo\bin;$env:Path"
$targetDir = if ($env:CARGO_TARGET_DIR) { $env:CARGO_TARGET_DIR } else { "target" }

$osArch = [System.Runtime.InteropServices.RuntimeInformation]::OSArchitecture.ToString()
$hostArch = if ($osArch -eq "Arm64") { "arm64" } else { "x64" }
$tipNames = @{ x86 = "TTimeTSF32"; x64 = "TTimeTSF"; arm64 = "TTimeTSFArm64" }

if (-not $Arch) {
    # Every architecture, each in a fresh process (a Visual Studio developer shell can be
    # entered only once per process), then the forwarder and the staging folder.
    $archs = if ($hostArch -eq "arm64") { @("x86", "x64", "arm64") } else { @("x86", "x64") }
    $shell = (Get-Process -Id $PID).Path
    foreach ($a in $archs) {
        & $shell -NoProfile -ExecutionPolicy Bypass -File $PSCommandPath -Arch $a
        if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    }

    $stage = "build\windows\stage"
    if (Test-Path $stage) { Remove-Item -Recurse -Force $stage -ErrorAction SilentlyContinue }
    New-Item -ItemType Directory -Force -Path $stage | Out-Null
    foreach ($a in $archs) {
        Copy-Item -Force "build\windows\$a\$($tipNames[$a]).dll" $stage
    }
    if ($hostArch -eq "arm64") {
        & $shell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot "build-windows-tip-forwarder.ps1") -OutDir $stage
        if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    }
    # The app, for this PC's architecture.
    Copy-Item -Force "build\windows\$hostArch\TTime.exe" $stage
    $wv2 = "build\windows\$hostArch\WebView2Loader.dll"
    if (Test-Path $wv2) { Copy-Item -Force $wv2 $stage }
    $ico = "windows\settings\assets\ttime.ico"
    if (Test-Path $ico) { Copy-Item -Force $ico $stage }
    # Toolbar logos + panel art/fonts (TIP / TTime.exe look in assets\ next to the binary).
    $tbAssets = Join-Path $PSScriptRoot "..\windows\toolbar\assets"
    $panelAssets = Join-Path $PSScriptRoot "..\windows\panel\assets"
    $settingsAssets = Join-Path $PSScriptRoot "..\windows\settings\assets"
    New-Item -ItemType Directory -Force -Path "$stage\assets" | Out-Null
    if (Test-Path $tbAssets) {
        Copy-Item -Force "$tbAssets\*" "$stage\assets\"
        Copy-Item -Force "$tbAssets\*" $stage
    }
    if (Test-Path $panelAssets) {
        Get-ChildItem $panelAssets -File | Copy-Item -Force -Destination "$stage\assets\"
        if (Test-Path "$panelAssets\fonts") {
            New-Item -ItemType Directory -Force -Path "$stage\assets\fonts" | Out-Null
            Copy-Item -Force "$panelAssets\fonts\*" "$stage\assets\fonts\"
        }
    }
    # Settings About column (wordmarks + illustrations), same files Linux ships.
    if (Test-Path $settingsAssets) {
        Get-ChildItem $settingsAssets -File | Copy-Item -Force -Destination "$stage\assets\"
        Get-ChildItem $settingsAssets -File | Copy-Item -Force -Destination $stage
    }
    # Sanskrit word list next to the DLLs, the only place the text service reads it from.
    $lex = "data\sanskrit\iast-lexicon.tsv"
    if (Test-Path $lex) { Copy-Item -Force $lex $stage }

    # As before: this PC's 64-bit DLL and the app directly under build\windows.
    foreach ($f in @("TTime.exe", "ttime_ffi.lib", "WebView2Loader.dll")) {
        $src = "build\windows\$hostArch\$f"
        if (Test-Path $src) { Copy-Item -Force $src "build\windows\$f" }
    }
    try {
        Copy-Item -Force "build\windows\x64\TTimeTSF.dll" "build\windows\TTimeTSF.dll"
    } catch {
        Write-Warning "could not refresh build\windows\TTimeTSF.dll (in use); see build\windows\stage"
    }
    if (Test-Path $ico) { Copy-Item -Force $ico "build\windows\ttime.ico" }
    if (Test-Path $lex) { Copy-Item -Force $lex "build\windows\iast-lexicon.tsv" }

    # A build installs nothing: register.ps1 (or the MSI) registers the input method and
    # adds the Start Menu entry.
    Write-Host "built $stage ($($archs -join ', ')$(if ($hostArch -eq 'arm64') { ', ARM64X forwarder' }))"
    Write-Host "Register (elevated): powershell -File windows\register.ps1"
    exit 0
}

# --- One architecture ------------------------------------------------------------------

$triple = @{ x86 = "i686-pc-windows-msvc"; x64 = "x86_64-pc-windows-msvc"; arm64 = "aarch64-pc-windows-msvc" }[$Arch]
$vsArch = @{ x86 = "x86"; x64 = "amd64"; arm64 = "arm64" }[$Arch]
$outDir = "build\windows\$Arch"
New-Item -ItemType Directory -Force -Path $outDir | Out-Null

if (Get-Command rustup -ErrorAction SilentlyContinue) {
    rustup target add $triple | Out-Null
}
cargo build --release -p ttime-ffi --target $triple
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

# System libraries the Rust staticlib needs (ws2_32, bcrypt, …).
# Windows PowerShell treats native stderr as errors under Stop; cargo also prints
# ordinary warnings there, so temporarily Continue while capturing the note.
$prevEap = $ErrorActionPreference
$ErrorActionPreference = "Continue"
$nativeNote = cargo rustc --color never -p ttime-ffi --release --target $triple -- --print=native-static-libs 2>&1 |
    Select-String -Pattern "native-static-libs:" |
    Select-Object -Last 1
$ErrorActionPreference = $prevEap
$nativeLibs = @()
if ($nativeNote) {
    $line = $nativeNote.ToString()
    $idx = $line.IndexOf("native-static-libs:")
    if ($idx -ge 0) {
        $rest = $line.Substring($idx + "native-static-libs:".Length).Trim()
        foreach ($tok in $rest.Split(@(" "), [System.StringSplitOptions]::RemoveEmptyEntries)) {
            if ($tok.StartsWith("-l")) {
                $nativeLibs += ($tok.Substring(2) + ".lib")
            } elseif ($tok.StartsWith("/")) {
                # A linker flag (/defaultlib:libcmt): /MT links that runtime anyway, and
                # CMake would take the flag for a file name.
            } else {
                $nativeLibs += $tok
            }
        }
    }
}
if ($nativeLibs.Count -eq 0) {
    Write-Error "could not read the native libraries ttime-ffi needs"
}

# Visual Studio developer environment for this target. The x64-hosted tools are used on
# every PC (on ARM64 they run under emulation), as Mozc does; they target all three.
$vswhere = Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio\Installer\vswhere.exe"
if (-not (Test-Path $vswhere)) {
    Write-Error "vswhere.exe not found; install Visual Studio Build Tools with the C++ workload."
}
$component = if ($Arch -eq "arm64") { "Microsoft.VisualStudio.Component.VC.Tools.ARM64" } else { "Microsoft.VisualStudio.Component.VC.Tools.x86.x64" }
$vsPath = & $vswhere -latest -products * -requires $component -property installationPath
if (-not $vsPath) {
    Write-Error "No Visual Studio C++ tools for $Arch found (component $component)."
}
$devShell = Join-Path $vsPath "Common7\Tools\Microsoft.VisualStudio.DevShell.dll"
Import-Module $devShell
Enter-VsDevShell -VsInstallPath $vsPath -SkipAutomaticLocation -DevCmdArguments "-arch=$vsArch -host_arch=amd64" | Out-Null

$lib = (Resolve-Path (Join-Path $targetDir "$triple\release\ttime_ffi.lib")).Path
$inc = (Resolve-Path "crates\ttime-ffi\include").Path
$nativeJoined = ($nativeLibs -join " ")
$tipName = $tipNames[$Arch]
# Parent windows/ CMake builds common + TSF + Settings, one tree per architecture.
$buildDir = "$outDir\ninja"
New-Item -ItemType Directory -Force -Path $buildDir | Out-Null

cmake -S windows -B $buildDir -G Ninja -DCMAKE_BUILD_TYPE=Release `
    "-DTTIME_FFI_LIB=$lib" `
    "-DTTIME_FFI_INCLUDE=$inc" `
    "-DTTIME_NATIVE_LIBS=$nativeJoined" `
    "-DTTIME_TIP_NAME=$tipName" `
    "-DTTIME_VERSION=$TTimeVersion" `
    "-DTTIME_VERSION_WIN=$TTimeWindowsVersion"
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
cmake --build $buildDir
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

# Newest tip-*\<name>.dll (stamped output dirs avoid file locks from a loaded TIP).
$built = Get-ChildItem -Path $buildDir -Directory -Filter 'tip-*' -ErrorAction SilentlyContinue |
    ForEach-Object { Get-Item (Join-Path $_.FullName "$tipName.dll") -ErrorAction SilentlyContinue } |
    Sort-Object LastWriteTime -Descending |
    Select-Object -First 1
if (-not $built) {
    Write-Error "$tipName.dll was not produced"
}
Copy-Item -Force $built.FullName "$outDir\$tipName.dll"
Copy-Item -Force $lib "$outDir\ttime_ffi.lib"
$app = Get-ChildItem -Path $buildDir -Recurse -Filter TTime.exe | Select-Object -First 1
if (-not $app) {
    Write-Error "TTime.exe was not produced"
}
Copy-Item -Force $app.FullName "$outDir\TTime.exe"
# WebView2 loader beside the exe (TTime.exe --dictionary).
$wv2Dll = Join-Path $app.DirectoryName "WebView2Loader.dll"
if (Test-Path $wv2Dll) {
    Copy-Item -Force $wv2Dll "$outDir\WebView2Loader.dll"
} else {
    Write-Warning "WebView2Loader.dll was not next to TTime.exe; Dictionary host needs it"
}
# Toolbar logos + panel art/fonts beside the exe / tip output.
$tbAssets = Join-Path $PSScriptRoot "..\windows\toolbar\assets"
$panelAssets = Join-Path $PSScriptRoot "..\windows\panel\assets"
New-Item -ItemType Directory -Force -Path "$outDir\assets" | Out-Null
if (Test-Path $tbAssets) { Copy-Item -Force "$tbAssets\*" "$outDir\assets\" }
if (Test-Path $panelAssets) {
    Get-ChildItem $panelAssets -File | Copy-Item -Force -Destination "$outDir\assets\"
    if (Test-Path "$panelAssets\fonts") {
        New-Item -ItemType Directory -Force -Path "$outDir\assets\fonts" | Out-Null
        Copy-Item -Force "$panelAssets\fonts\*" "$outDir\assets\fonts\"
    }
}

# Old stamped tip-* folders pile up (one per configure); remove those no host has loaded.
Get-ChildItem -Path $buildDir -Directory -Filter 'tip-*' -ErrorAction SilentlyContinue |
    Where-Object { $_.FullName -ne $built.DirectoryName } |
    ForEach-Object { Remove-Item -Recurse -Force $_.FullName -ErrorAction SilentlyContinue }

# Shell tests (issue #5): key mapping, Shift side, settings, mode lock, JSON.
# Run only for this PC's architecture so CI and local builds fail on a real failure
# without needing every cross-arch layout installed.
if ($Arch -eq $hostArch) {
    $tests = Get-ChildItem -Path $buildDir -Recurse -Filter TTimeShellTests.exe |
        Select-Object -First 1
    if (-not $tests) {
        Write-Error "TTimeShellTests.exe was not produced"
    }
    Copy-Item -Force $tests.FullName "$outDir\TTimeShellTests.exe"
    & "$outDir\TTimeShellTests.exe"
    if ($LASTEXITCODE -ne 0) {
        Write-Error "windows shell tests failed"
    }
}

Write-Host "built $outDir\$tipName.dll and $outDir\TTime.exe ($triple)"
