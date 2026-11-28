# Builds TTimeTSF64X.dll, an ARM64X "pure forwarder" for the T-Time text service.
#
# On an ARM64 PC, native ARM64 apps and x64 apps (run under emulation) share one 64-bit
# COM registration, but each must load a DLL of its own architecture. The forwarder is
# registered instead of either DLL: it contains no code, and forwards DllGetClassObject
# and DllCanUnloadNow to TTimeTSF.dll in x64 processes and to TTimeTSFArm64.dll in ARM64
# ones. Same recipe as Mozc's win32/tip/build_tip_forwarder_dll.py (used by marinaMoji),
# after https://learn.microsoft.com/en-us/windows/arm/arm64x-build#building-an-arm64x-pure-forwarder-dll
#
# It uses LLVM's clang-cl and lld-link, not MSVC's link.exe: the forwarded DLLs must be
# looked up in the forwarder's own folder (/dependentloadflag:0x100), and link.exe sets
# that flag only in the ARM64 half, so x64 apps would not find TTimeTSF.dll.
#
# Usage: powershell -File scripts\build-windows-tip-forwarder.ps1 -OutDir build\windows\stage
param(
    [Parameter(Mandatory = $true)][string]$OutDir
)
$ErrorActionPreference = "Stop"
Set-Location (Split-Path $PSScriptRoot -Parent)

# clang-cl and lld-link: on PATH, LLVM's own install, or Visual Studio's LLVM component.
function Find-LlvmTool([string]$name) {
    $cmd = Get-Command $name -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    $dirs = @(
        (Join-Path $env:ProgramFiles "LLVM\bin")
    )
    $vswhere = Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio\Installer\vswhere.exe"
    if (Test-Path $vswhere) {
        $vs = & $vswhere -latest -products * -property installationPath
        if ($vs) {
            $dirs += (Join-Path $vs "VC\Tools\Llvm\ARM64\bin")
            $dirs += (Join-Path $vs "VC\Tools\Llvm\x64\bin")
            $dirs += (Join-Path $vs "VC\Tools\Llvm\bin")
        }
    }
    foreach ($d in $dirs) {
        $p = Join-Path $d $name
        if (Test-Path $p) { return $p }
    }
    return $null
}
$clang = Find-LlvmTool "clang-cl.exe"
$lld = Find-LlvmTool "lld-link.exe"
if (-not $clang -or -not $lld) {
    Write-Error ("clang-cl.exe and lld-link.exe are needed for the ARM64X forwarder. Install LLVM, " +
        "or the Visual Studio component 'C++ Clang Compiler for Windows' (Microsoft.VisualStudio.Component.VC.Llvm.Clang).")
}

function Invoke-Tool([string]$exe, [string[]]$toolArgs) {
    & $exe @toolArgs
    if ($LASTEXITCODE -ne 0) { Write-Error "$exe failed ($LASTEXITCODE): $($toolArgs -join ' ')" }
}

$work = Join-Path "build\windows" "forwarder"
if (Test-Path $work) { Remove-Item -Recurse -Force $work }
New-Item -ItemType Directory -Force -Path $work | Out-Null
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
$out = (Resolve-Path $OutDir).Path
Push-Location $work
try {
    Set-Content -Path "empty.cc" -Value "" -Encoding ascii
    # /Zl: no default-library directives, so nothing needs the MSVC library paths.
    Invoke-Tool $clang @("/nologo", "/c", "/Zl", "--target=aarch64-pc-windows-msvc", "/Foempty_arm64.obj", "empty.cc")
    Invoke-Tool $clang @("/nologo", "/c", "/Zl", "--target=arm64ec-pc-windows-msvc", "/Foempty_x64.obj", "empty.cc")

    $defX64 = "EXPORTS`r`n    DllGetClassObject = TTimeTSF.DllGetClassObject`r`n    DllCanUnloadNow   = TTimeTSF.DllCanUnloadNow`r`n"
    $defArm = "EXPORTS`r`n    DllGetClassObject = TTimeTSFArm64.DllGetClassObject`r`n    DllCanUnloadNow   = TTimeTSFArm64.DllCanUnloadNow`r`n"
    [System.IO.File]::WriteAllText((Join-Path (Get-Location) "x64.def"), $defX64)
    [System.IO.File]::WriteAllText((Join-Path (Get-Location) "arm64.def"), $defArm)

    Invoke-Tool $lld @("/lib", "/nologo", "/machine:arm64EC", "/ignore:4104", "/def:x64.def", "/out:x64.lib")
    Invoke-Tool $lld @("/lib", "/nologo", "/machine:arm64", "/ignore:4104", "/def:arm64.def", "/out:arm64.lib")
    Invoke-Tool $lld @(
        "/dll", "/nologo", "/noentry", "/machine:arm64x",
        "/largeaddressaware", "/dynamicbase", "/highentropyva",
        # Resolve the forwarded DLLs from this DLL's own folder, however it is loaded.
        "/dependentloadflag:0x100",
        "/ignore:4104",
        "/defArm64Native:arm64.def", "/def:x64.def",
        "/out:TTimeTSF64X.dll",
        "empty_arm64.obj", "empty_x64.obj", "arm64.lib", "x64.lib"
    )
    Copy-Item -Force "TTimeTSF64X.dll" (Join-Path $out "TTimeTSF64X.dll")
} finally {
    Pop-Location
}
Write-Host "built $(Join-Path $out 'TTimeTSF64X.dll')"
