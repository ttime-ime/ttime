# T-Time's version for the Windows build scripts. Dot-source it:
#   . "$PSScriptRoot\version.ps1"
# $TTimeVersion is [workspace.package] version in Cargo.toml (x.y.z or x.y.z-rc.N),
# the one place it is kept (scripts/version.sh reads the same line).
# $TTimeWindowsVersion is the four numbers Windows needs, since it cannot say "rc":
# x.y.z.N for rc.N and x.y.z.1000 for the release, so each release candidate sorts
# before the release it leads to (MSIX compares all four; the MSI shows them).

function Get-TTimeVersion {
    $cargo = Join-Path (Split-Path $PSScriptRoot -Parent) "Cargo.toml"
    $inPackage = $false
    foreach ($line in Get-Content $cargo) {
        if ($line -match '^\[') { $inPackage = ($line.Trim() -eq '[workspace.package]'); continue }
        if ($inPackage -and $line -match '^version\s*=\s*"([^"]+)"') {
            $v = $Matches[1]
            if ($v -notmatch '^\d+\.\d+\.\d+(-rc\.\d+)?$') {
                throw "Cargo.toml version '$v' is not x.y.z or x.y.z-rc.N"
            }
            return $v
        }
    }
    throw "no [workspace.package] version in $cargo"
}

function ConvertTo-TTimeWindowsVersion([string]$Version) {
    if ($Version -match '^(\d+\.\d+\.\d+)-rc\.(\d+)$') {
        if ([int]$Matches[2] -ge 1000) { throw "rc.$($Matches[2]): release candidates go up to rc.999" }
        return "$($Matches[1]).$($Matches[2])"
    }
    return "$Version.1000"
}

$TTimeVersion = Get-TTimeVersion
$TTimeWindowsVersion = ConvertTo-TTimeWindowsVersion $TTimeVersion
