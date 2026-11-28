# Builds the Windows TSF DLL and T-Time companion app against ttime-ffi (MSVC).
# Output: build/windows/TTimeTSF.dll, build/windows/TTime.exe
$ErrorActionPreference = "Stop"
Set-Location (Split-Path $PSScriptRoot -Parent)
$env:Path = "$env:USERPROFILE\.cargo\bin;$env:Path"
$targetDir = if ($env:CARGO_TARGET_DIR) { $env:CARGO_TARGET_DIR } else { "target" }

New-Item -ItemType Directory -Force -Path build\windows | Out-Null
cargo build --release -p ttime-ffi
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

# System libraries the Rust staticlib needs (ws2_32, bcrypt, …).
# Windows PowerShell treats native stderr as errors under Stop; cargo also prints
# ordinary warnings there, so temporarily Continue while capturing the note.
$prevEap = $ErrorActionPreference
$ErrorActionPreference = "Continue"
$nativeNote = cargo rustc --color never -p ttime-ffi --release -- --print=native-static-libs 2>&1 |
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
                # A linker flag (/defaultlib:msvcrt): /MD links that runtime anyway, and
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

# Visual Studio developer environment (cmake + MSVC).
$vswhere = Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio\Installer\vswhere.exe"
if (-not (Test-Path $vswhere)) {
    Write-Error "vswhere.exe not found; install Visual Studio Build Tools with the C++ workload."
}
$vsPath = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vsPath) {
    Write-Error "No Visual Studio C++ tools found."
}
$devShell = Join-Path $vsPath "Common7\Tools\Microsoft.VisualStudio.DevShell.dll"
Import-Module $devShell
Enter-VsDevShell -VsInstallPath $vsPath -SkipAutomaticLocation -DevCmdArguments "-arch=x64" | Out-Null

$lib = (Resolve-Path (Join-Path $targetDir "release\ttime_ffi.lib")).Path
$inc = (Resolve-Path "crates\ttime-ffi\include").Path
$nativeJoined = ($nativeLibs -join " ")
# Parent windows/ CMake builds common + TSF + Settings. Prefer a fresh ninja dir
# name so an older windows/tsf-only cache does not clash.
$buildDir = "build\windows\ninja"
New-Item -ItemType Directory -Force -Path $buildDir | Out-Null

cmake -S windows -B $buildDir -G Ninja -DCMAKE_BUILD_TYPE=Release `
    "-DTTIME_FFI_LIB=$lib" `
    "-DTTIME_FFI_INCLUDE=$inc" `
    "-DTTIME_NATIVE_LIBS=$nativeJoined"
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
cmake --build $buildDir
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

# Newest tip-*\TTimeTSF.dll (stamped output dirs avoid file locks from a loaded TIP).
$built = Get-ChildItem -Path $buildDir -Directory -Filter 'tip-*' -ErrorAction SilentlyContinue |
    ForEach-Object { Get-Item (Join-Path $_.FullName 'TTimeTSF.dll') -ErrorAction SilentlyContinue } |
    Sort-Object LastWriteTime -Descending |
    Select-Object -First 1
if (-not $built) {
    $built = Get-ChildItem -Path $buildDir -Recurse -Filter TTimeTSF.dll |
        Sort-Object LastWriteTime -Descending |
        Select-Object -First 1
}
if (-not $built) {
    Write-Error "TTimeTSF.dll was not produced"
}
try {
    Copy-Item -Force $built.FullName "build\windows\TTimeTSF.dll"
} catch {
    Write-Warning "could not refresh build\windows\TTimeTSF.dll (in use); ninja output is at $($built.FullName)"
}
$implib = Get-ChildItem -Path $buildDir -Recurse -Filter TTimeTSF.lib -ErrorAction SilentlyContinue |
    Select-Object -First 1
if ($implib) {
    Copy-Item -Force $implib.FullName "build\windows\TTimeTSF.lib" -ErrorAction SilentlyContinue
}
Copy-Item -Force $lib "build\windows\ttime_ffi.lib"

$app = Get-ChildItem -Path $buildDir -Recurse -Filter TTime.exe | Select-Object -First 1
if (-not $app) {
    Write-Error "TTime.exe was not produced"
}
Copy-Item -Force $app.FullName "build\windows\TTime.exe"
# Keep copies next to the DLL so the toolbar Settings button finds the app.
Copy-Item -Force $app.FullName (Join-Path $built.DirectoryName "TTime.exe")
$ico = "windows\settings\assets\ttime.ico"
if (Test-Path $ico) {
    Copy-Item -Force $ico "build\windows\ttime.ico"
    Copy-Item -Force $ico (Join-Path $built.DirectoryName "ttime.ico")
}

# Sanskrit word list next to the DLL (and under ninja/) so the TIP can find it.
$lex = "data\sanskrit\iast-lexicon.tsv"
if (Test-Path $lex) {
    Copy-Item -Force $lex (Join-Path $built.DirectoryName "iast-lexicon.tsv")
    Copy-Item -Force $lex "build\windows\iast-lexicon.tsv"
}

# A build installs nothing: register.ps1 (or the MSI) adds the Start Menu entry, and
# windows\install-start-menu.ps1 does it on its own for a build you only want to run.

# Old stamped tip-* folders pile up (one per configure); remove those no host has loaded.
Get-ChildItem -Path $buildDir -Directory -Filter 'tip-*' -ErrorAction SilentlyContinue |
    Where-Object { $_.FullName -ne $built.DirectoryName } |
    ForEach-Object { Remove-Item -Recurse -Force $_.FullName -ErrorAction SilentlyContinue }

Write-Host "built $($built.FullName)"
Write-Host "built build\windows\TTime.exe"
Write-Host "Register TIP (elevated): powershell -File windows\register.ps1"
