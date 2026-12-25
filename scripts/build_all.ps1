param(
    [string]$NukeDir = "C:\Program Files\Nuke13.0v2",
    [switch]$RebuildOCIO
)

$ErrorActionPreference = "Stop"

$Root = Split-Path -Parent $PSScriptRoot
$CMake = "C:\Program Files\CMake\bin\cmake.exe"
if (-not (Test-Path $CMake)) { $CMake = "cmake" }

$OcioSrc     = Join-Path $Root "deps\OpenColorIO"
$OcioBuild   = Join-Path $Root "build\ocio_build"
$OcioInstall = Join-Path $Root "build\ocio_install"
$PluginBuild = Join-Path $Root "build\plugins_build"
$DistDir     = Join-Path $Root "dist"
$DistBin     = Join-Path $DistDir "bin"

if ($RebuildOCIO -or -not (Test-Path (Join-Path $OcioInstall "lib\cmake\OpenColorIO\OpenColorIOConfig.cmake"))) {
    Write-Host "=== Building OpenColorIO from $OcioSrc ===" -ForegroundColor Cyan
    & $CMake -S $OcioSrc -B $OcioBuild -G "Visual Studio 17 2022" -A x64 `
        -DCMAKE_INSTALL_PREFIX="$OcioInstall" `
        -DCMAKE_CXX_FLAGS="/D_DISABLE_CONSTEXPR_MUTEX_CONSTRUCTOR" `
        -DBUILD_SHARED_LIBS=ON `
        -DOCIO_INSTALL_EXT_PACKAGES=MISSING `
        -DOCIO_BUILD_APPS=ON `
        -DOCIO_BUILD_PYTHON=OFF `
        -DOCIO_BUILD_TESTS=OFF `
        -DOCIO_BUILD_GPU_TESTS=OFF `
        -DOCIO_BUILD_DOCS=OFF `
        -DOCIO_BUILD_OPENFX=OFF `
        -DOCIO_BUILD_NUKE=OFF
    if ($LASTEXITCODE -ne 0) { throw "OpenColorIO configure failed." }

    & $CMake --build $OcioBuild --config Release --parallel
    if ($LASTEXITCODE -ne 0) { throw "OpenColorIO build failed." }

    & $CMake --install $OcioBuild --config Release
    if ($LASTEXITCODE -ne 0) { throw "OpenColorIO install failed." }
}

Write-Host "=== Building Nuke 13.0v2 OCIOv2 NDK Plugins ===" -ForegroundColor Cyan
& $CMake -S $Root -B $PluginBuild -G "Visual Studio 17 2022" -A x64 `
    -DNUKE_INSTALL_DIR="$NukeDir" `
    -DOCIO_INSTALL_DIR="$OcioInstall" `
    -DDIST_DIR="$DistDir"
if ($LASTEXITCODE -ne 0) { throw "Plugin configure failed." }

& $CMake --build $PluginBuild --config Release --parallel
if ($LASTEXITCODE -ne 0) { throw "Plugin build failed." }

Write-Host "=== Staging Runtime DLLs, CLI Tools, and Python Integration ===" -ForegroundColor Cyan
New-Item -ItemType Directory -Force -Path $DistDir, $DistBin | Out-Null

# Remove older OpenColorIO_2_*.dll before staging the freshly built version
Get-ChildItem $DistDir -Filter "OpenColorIO_2_*.dll" -ErrorAction SilentlyContinue | Remove-Item -Force

# Stage OpenColorIO runtime DLLs and CLI apps
Get-ChildItem (Join-Path $OcioInstall "bin") -Filter "*.dll" -ErrorAction SilentlyContinue |
    Copy-Item -Destination $DistDir -Force
Get-ChildItem (Join-Path $OcioInstall "bin") -Filter "*.exe" -ErrorAction SilentlyContinue |
    Copy-Item -Destination $DistBin -Force

# Stage Python integration
Copy-Item (Join-Path $Root "python\init.py") -Destination $DistDir -Force
Copy-Item (Join-Path $Root "python\menu.py") -Destination $DistDir -Force
Copy-Item (Join-Path $Root "python\ocionuke_v2") -Destination $DistDir -Recurse -Force

Write-Host "=== Build Complete: $DistDir ===" -ForegroundColor Green
