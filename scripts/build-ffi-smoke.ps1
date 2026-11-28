# Builds ffi-smoke against the ttime-ffi static library (Windows MSVC).
# Output: build/ffi-smoke.exe
$ErrorActionPreference = "Stop"
Set-Location (Split-Path $PSScriptRoot -Parent)
$env:Path = "$env:USERPROFILE\.cargo\bin;$env:Path"
$targetDir = if ($env:CARGO_TARGET_DIR) { $env:CARGO_TARGET_DIR } else { "target" }

New-Item -ItemType Directory -Force -Path build | Out-Null
# Build for this PC's own architecture by name: on an ARM64 PC the Rust toolchain itself
# may be the x64 one, running under emulation.
$osArch = [System.Runtime.InteropServices.RuntimeInformation]::OSArchitecture.ToString()
$triple = if ($osArch -eq "Arm64") { "aarch64-pc-windows-msvc" } else { "x86_64-pc-windows-msvc" }
if (Get-Command rustup -ErrorAction SilentlyContinue) { rustup target add $triple | Out-Null }
cargo build --release -p ttime-ffi --target $triple
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

# System libraries the Rust staticlib needs (ws2_32, bcrypt, …).
# --color never: CI sets CARGO_TERM_COLOR=always, and colour codes end up in the library names.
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
        # Rust prints flags like -lws2_32 -ladvapi32; cl wants ws2_32.lib.
        foreach ($tok in $rest.Split(@(" "), [System.StringSplitOptions]::RemoveEmptyEntries)) {
            if ($tok.StartsWith("-l")) {
                $nativeLibs += ($tok.Substring(2) + ".lib")
            } elseif ($tok.StartsWith("/DEFAULTLIB:")) {
                $nativeLibs += $tok.Substring("/DEFAULTLIB:".Length)
            } else {
                $nativeLibs += $tok
            }
        }
    }
}

if ($nativeLibs.Count -eq 0) {
    Write-Error "could not read the native libraries ttime-ffi needs"
}

# Load the Visual Studio developer environment so cl.exe is on PATH.
$vswhere = Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio\Installer\vswhere.exe"
if (-not (Test-Path $vswhere)) {
    Write-Error "vswhere.exe not found; install Visual Studio Build Tools with the C++ workload."
}
# This PC's own architecture (the smoke test runs natively, also on ARM64 runners).
$vsArch = if ($osArch -eq "Arm64") { "arm64" } else { "amd64" }
$component = if ($vsArch -eq "arm64") { "Microsoft.VisualStudio.Component.VC.Tools.ARM64" } else { "Microsoft.VisualStudio.Component.VC.Tools.x86.x64" }
$vsPath = & $vswhere -latest -products * -requires $component -property installationPath
if (-not $vsPath) {
    Write-Error "No Visual Studio C++ tools found."
}
$devShell = Join-Path $vsPath "Common7\Tools\Microsoft.VisualStudio.DevShell.dll"
Import-Module $devShell
Enter-VsDevShell -VsInstallPath $vsPath -SkipAutomaticLocation -DevCmdArguments "-arch=$vsArch -host_arch=amd64" | Out-Null

$lib = Join-Path $targetDir "$triple\release\ttime_ffi.lib"
$inc = "crates\ttime-ffi\include"
$out = "build\ffi-smoke.exe"

# /utf-8: the sources are UTF-8; Windows runners default to code page 1252 (warning C4819).
# /MT: the static C runtime, as ttime-ffi is built with (+crt-static, .cargo/config.toml)
# and as the text service uses, so nothing needs a Visual C++ Redistributable.
$linkArgs = @("/nologo", "/utf-8", "/W4", "/MT", "/O2", "/Fe:$out", "ffi-smoke\main.c", "/I$inc", "/link", $lib) + $nativeLibs
& cl @linkArgs
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host "built $out"
& $out
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

# The Windows shell's JSON reader against the core's real output.
$jsonTest = "build\json-test.exe"
$jsonArgs = @("/nologo", "/std:c++17", "/EHsc", "/utf-8", "/W4", "/MT", "/O2", "/Fe:$jsonTest",
    "windows\common\Json.cpp", "windows\tests\json_test.cpp", "/Iwindows\common", "/I$inc",
    "/link", $lib) + $nativeLibs
& cl @jsonArgs
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& $jsonTest
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

# The updater's decisions: versions, releases, which MSI.
$updateTest = "build\update-test.exe"
$updateArgs = @("/nologo", "/std:c++17", "/EHsc", "/utf-8", "/W4", "/MT", "/O2", "/Fe:$updateTest",
    "windows\common\Json.cpp", "windows\common\UpdateLogic.cpp", "windows\tests\update_test.cpp",
    "/Iwindows\common")
& cl @updateArgs
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& $updateTest
exit $LASTEXITCODE
