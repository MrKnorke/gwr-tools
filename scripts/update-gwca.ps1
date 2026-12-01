<#
.SYNOPSIS
  Refreshes third_party\gwca from GWToolbox++ (the GWCA source itself is not public;
  GWToolbox++ ships the prebuilt gwca.dll, import library and headers).
.EXAMPLE
  .\scripts\update-gwca.ps1             # latest master
  .\scripts\update-gwca.ps1 -Ref 1ce867e5557622408132495b92766ba3e59c1b76
#>
param([string]$Ref = 'master')
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$work = Join-Path ([System.IO.Path]::GetTempPath()) ("gwca-" + [guid]::NewGuid())

git clone --filter=blob:none --no-checkout https://github.com/gwdevhub/GWToolboxpp.git $work
if ($LASTEXITCODE) { throw 'clone failed' }
Push-Location $work
try {
    git sparse-checkout set --no-cone Dependencies/GWCA LICENSE
    git checkout $Ref
    if ($LASTEXITCODE) { throw "checkout of $Ref failed" }
    $commit = (git rev-parse HEAD).Trim()
    $version = (Select-String -Path 'Dependencies/GWCA/include/GWCA/GWCAVersion.h' -Pattern 'GWCA_VERSION "(.+)"').Matches[0].Groups[1].Value
}
finally {
    Pop-Location
}

$dest = Join-Path $root 'third_party\gwca'
foreach ($dir in 'include', 'lib', 'bin') {
    $target = Join-Path $dest $dir
    if (Test-Path $target) { Remove-Item -Recurse -Force $target }
    Copy-Item -Recurse (Join-Path $work "Dependencies/GWCA/$dir") $target
}
Copy-Item (Join-Path $work 'LICENSE') (Join-Path $dest 'LICENSE')
@"
Prebuilt GWCA $version
Source: https://github.com/gwdevhub/GWToolboxpp/tree/$commit/Dependencies/GWCA
Update with scripts/update-gwca.ps1
"@ | Set-Content -Encoding utf8 (Join-Path $dest 'VERSION.txt')
Remove-Item -Recurse -Force $work
Write-Host "GWCA $version from $commit"
