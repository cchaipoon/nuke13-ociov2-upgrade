<#
.SYNOPSIS
    One-click Windows installer for the Nuke OCIOv2 Upgrade Suite.
    Lets the user pick which installed Nuke version, OCIO version, and startup mode to use.

.EXAMPLE
    .\install.ps1
    .\install.ps1 -NukeDir "C:\Program Files\Nuke13.0v2" -NonInteractive
    .\install.ps1 -AutoLoad
    .\install.ps1 -Rebuild -OcioTag latest
    .\install.ps1 -Uninstall
#>
param(
    [string]$NukeDir = "",
    [string]$OcioTag = "",
    [switch]$Rebuild,
    [switch]$AutoLoad,
    [switch]$NonInteractive,
    [switch]$Uninstall
)

$ErrorActionPreference = "Stop"
$Root = $PSScriptRoot
$DistDir = Join-Path $Root "dist"
$Desktop = [Environment]::GetFolderPath("Desktop")
$StartMenu = Join-Path $env:APPDATA "Microsoft\Windows\Start Menu\Programs"

if ($Uninstall) {
    & (Join-Path $Root "scripts\install_to_user_nuke.ps1") -Uninstall
    Get-ChildItem $Desktop, $StartMenu -Filter "Nuke*OCIOv2*.lnk" -ErrorAction SilentlyContinue |
        ForEach-Object { Remove-Item $_.FullName -Force; Write-Host "Removed $($_.FullName)" -ForegroundColor Yellow }
    Write-Host "Uninstall complete." -ForegroundColor Green
    exit 0
}

# 1. Discover all installed Nuke versions and let the user pick
if (-not $NukeDir) {
    $allNukes = @(Get-ChildItem "C:\Program Files" -Directory -Filter "Nuke*" -ErrorAction SilentlyContinue |
        Sort-Object Name)

    if ($allNukes.Count -eq 0) {
        if ($NonInteractive) {
            throw "Could not locate any Nuke installation in 'C:\Program Files'. Pass -NukeDir."
        }
        $NukeDir = Read-Host "No Nuke installation found in C:\Program Files. Enter full path to Nuke folder"
    } elseif ($NonInteractive) {
        $pref = $allNukes | Where-Object { $_.Name -like "Nuke13.*" } | Select-Object -First 1
        $NukeDir = if ($pref) { $pref.FullName } else { $allNukes[0].FullName }
    } else {
        Write-Host ""
        Write-Host "=== Select Nuke Version to Upgrade with OCIOv2 ===" -ForegroundColor Cyan
        $defaultIdx = 1
        for ($i = 0; $i -lt $allNukes.Count; $i++) {
            $tag = ""
            if ($allNukes[$i].Name -like "Nuke13.*") {
                $defaultIdx = $i + 1
                $tag = " (Recommended)"
            }
            Write-Host ("  [{0}] {1}{2}" -f ($i + 1), $allNukes[$i].Name, $tag)
        }
        Write-Host "  [C] Enter custom Nuke directory"
        $pick = Read-Host "Choose Nuke version [default: $defaultIdx]"
        if ([string]::IsNullOrWhiteSpace($pick)) {
            $NukeDir = $allNukes[$defaultIdx - 1].FullName
        } elseif ($pick -match '^[Cc]$') {
            $NukeDir = Read-Host "Enter full path to Nuke directory"
        } elseif ($pick -match '^\d+$' -and [int]$pick -ge 1 -and [int]$pick -le $allNukes.Count) {
            $NukeDir = $allNukes[[int]$pick - 1].FullName
        } else {
            throw "Invalid selection: $pick"
        }
    }
}

if (-not $NukeDir -or -not (Test-Path $NukeDir)) {
    throw "Nuke directory not found: $NukeDir"
}

$NukeVerName = Split-Path -Leaf $NukeDir
$NukeExe = Get-ChildItem $NukeDir -Filter "Nuke*.exe" |
    Where-Object { $_.Name -match '^Nuke\d+\.\d+\.exe$' } |
    Select-Object -First 1 -ExpandProperty FullName
if (-not $NukeExe) {
    $NukeExe = Get-ChildItem $NukeDir -Filter "Nuke*.exe" | Select-Object -First 1 -ExpandProperty FullName
}
if (-not $NukeExe) { throw "Could not find Nuke executable inside $NukeDir" }
Write-Host "Selected Nuke: $NukeVerName ($NukeExe)" -ForegroundColor Green

# 2. Startup mode picker (if not specified via CLI)
if (-not $AutoLoad -and -not $NonInteractive) {
    Write-Host ""
    Write-Host "=== Select Startup Mode ===" -ForegroundColor Cyan
    Write-Host "  [1] Dedicated shortcut only (Recommended - normal Nuke stays untouched)"
    Write-Host "  [2] Auto-load OCIOv2 on every normal Nuke launch (~/.nuke/init.py)"
    $modePick = Read-Host "Choose startup mode [default: 1]"
    if ($modePick -eq "2") { $AutoLoad = $true }
}

# 3. Build from source if prebuilt DLLs aren't present or -Rebuild was requested
$HasPrebuilt = (Test-Path (Join-Path $DistDir "OCIOv2Display.dll")) -and
               ((Get-ChildItem $DistDir -Filter "OpenColorIO_2_*.dll" -ErrorAction SilentlyContinue).Count -gt 0)

if ($Rebuild -or -not $HasPrebuilt) {
    if (-not $OcioTag) {
        if ($NonInteractive) {
            $OcioTag = "v2.6.0"
        } else {
            Write-Host ""
            Write-Host "=== Select OpenColorIO Version to Build ===" -ForegroundColor Cyan
            Write-Host "  [1] v2.6.0 (Latest stable - ACES 2.1 / 2.0 / 1.3) [Recommended]"
            Write-Host "  [2] v2.5.2 (ACES 2.0 / 1.3)"
            Write-Host "  [3] latest (Query GitHub for newest release)"
            Write-Host "  [4] Custom Git tag (e.g. v2.7.0)"
            $ocioPick = Read-Host "Choose OpenColorIO version [default: 1]"
            switch ($ocioPick) {
                "2" { $OcioTag = "v2.5.2" }
                "3" { $OcioTag = "latest" }
                "4" { $OcioTag = Read-Host "Enter OpenColorIO Git tag (e.g. v2.7.0)" }
                default { $OcioTag = "v2.6.0" }
            }
        }
    }

    if ($OcioTag -eq "latest") {
        & (Join-Path $Root "scripts\upgrade_ocio.ps1") -Tag latest -NukeDir $NukeDir
    } else {
        $OcioSrc = Join-Path $Root "deps\OpenColorIO"
        if (-not (Test-Path (Join-Path $OcioSrc "CMakeLists.txt"))) {
            Write-Host "Cloning OpenColorIO ($OcioTag)..." -ForegroundColor Cyan
            New-Item -ItemType Directory -Force -Path (Split-Path -Parent $OcioSrc) | Out-Null
            git clone --depth 1 --branch $OcioTag https://github.com/AcademySoftwareFoundation/OpenColorIO.git $OcioSrc
        }
        & (Join-Path $Root "scripts\build_all.ps1") -NukeDir $NukeDir -RebuildOCIO:$Rebuild
    }
} else {
    Write-Host "Using prebuilt OCIOv2 binaries in $DistDir" -ForegroundColor Green
    Copy-Item (Join-Path $Root "python\init.py") -Destination $DistDir -Force
    Copy-Item (Join-Path $Root "python\menu.py") -Destination $DistDir -Force
    Copy-Item (Join-Path $Root "python\ocionuke_v2") -Destination $DistDir -Recurse -Force
}

# 4. Generate portable launcher .bat named for the chosen Nuke version
$SafeName = $NukeVerName -replace '[^A-Za-z0-9._-]', '_'
$LauncherBat = Join-Path $Root ("Launch_{0}_OCIOv2.bat" -f $SafeName)
$BatContent = @"
@echo off
setlocal
set "ROOT_DIR=%~dp0"
set "DIST_DIR=%ROOT_DIR%dist"
set "NUKE_PATH=%DIST_DIR%;%NUKE_PATH%"
set "PATH=%DIST_DIR%;%DIST_DIR%\bin;%PATH%"
start "" "$NukeExe" %*
"@
Set-Content -Path $LauncherBat -Value $BatContent -Encoding ASCII

# 5. Create Desktop & Start Menu shortcuts (version-specific name, Nuke icon)
$ShortcutTitle = "$NukeVerName (OCIOv2).lnk"
$wsh = New-Object -ComObject WScript.Shell
foreach ($lnkPath in @(
    (Join-Path $Desktop $ShortcutTitle),
    (Join-Path $StartMenu $ShortcutTitle)
)) {
    $sc = $wsh.CreateShortcut($lnkPath)
    $sc.TargetPath = $LauncherBat
    $sc.WorkingDirectory = $Root
    $sc.IconLocation = "$NukeExe,0"
    $sc.WindowStyle = 7
    $sc.Description = "Launch $NukeVerName with OpenColorIO v2 (Nuke 17-aligned)"
    $sc.Save()
    Write-Host "Created shortcut: $lnkPath" -ForegroundColor Green
}

# 6. Optional auto-load hook into %USERPROFILE%\.nuke\init.py
if ($AutoLoad) {
    & (Join-Path $Root "scripts\install_to_user_nuke.ps1")
}

Write-Host ""
Write-Host "Installation complete for $NukeVerName!" -ForegroundColor Green
Write-Host "  - Launch with OCIOv2: '$NukeVerName (OCIOv2)' on Desktop / Start Menu."
if (-not $AutoLoad) {
    Write-Host "  - Normal $NukeVerName launches stay untouched (legacy mode)."
}
