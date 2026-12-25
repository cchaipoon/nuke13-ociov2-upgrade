<#
.SYNOPSIS
    Future-proof OpenColorIO upgrader for Nuke 13.0v2.
    Pulls any newer OpenColorIO release tag (or 'latest' from GitHub) and rebuilds
    OpenColorIO + all Nuke 13.0v2 OCIOv2 NDK plugins into dist/.

.EXAMPLE
    .\scripts\upgrade_ocio.ps1 -Tag latest
    .\scripts\upgrade_ocio.ps1 -Tag v2.7.0
#>
param(
    [string]$Tag = "latest",
    [string]$NukeDir = "C:\Program Files\Nuke13.0v2"
)

$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent $PSScriptRoot
$OcioSrc = Join-Path $Root "deps\OpenColorIO"

if ($Tag -eq "latest") {
    Write-Host "Querying GitHub for latest stable OpenColorIO release..." -ForegroundColor Cyan
    $rel = Invoke-RestMethod `
        -Uri "https://api.github.com/repos/AcademySoftwareFoundation/OpenColorIO/releases/latest" `
        -Headers @{ "User-Agent" = "Nuke13-OCIOv2-Upgrader" }
    $Tag = $rel.tag_name
    Write-Host "Latest OpenColorIO release: $Tag" -ForegroundColor Green
}

if (-not (Test-Path (Join-Path $OcioSrc ".git"))) {
    New-Item -ItemType Directory -Force -Path (Split-Path -Parent $OcioSrc) | Out-Null
    git clone --depth 1 --branch $Tag https://github.com/AcademySoftwareFoundation/OpenColorIO.git $OcioSrc
} else {
    Push-Location $OcioSrc
    try {
        git fetch --depth 1 origin "refs/tags/${Tag}:refs/tags/${Tag}"
        git checkout --force "tags/$Tag"
    } finally {
        Pop-Location
    }
}

# Clean old OCIO build/install directories so new versioned DLLs are staged cleanly
Remove-Item -Recurse -Force -ErrorAction SilentlyContinue (Join-Path $Root "build\ocio_build")
Remove-Item -Recurse -Force -ErrorAction SilentlyContinue (Join-Path $Root "build\ocio_install")
Remove-Item -Recurse -Force -ErrorAction SilentlyContinue (Join-Path $Root "build\plugins_build")

& (Join-Path $PSScriptRoot "build_all.ps1") -NukeDir $NukeDir -RebuildOCIO

Write-Host "Successfully upgraded Nuke 13.0v2 OCIOv2 suite to OpenColorIO $Tag!" -ForegroundColor Green
