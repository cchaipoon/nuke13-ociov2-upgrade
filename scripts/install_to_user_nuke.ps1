<#
.SYNOPSIS
    Hooks <repo>\dist into %USERPROFILE%\.nuke\init.py so Nuke 13 loads OCIOv2 automatically.
    Use -Uninstall to remove cleanly.
#>
param(
    [switch]$Uninstall
)

$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent $PSScriptRoot
$DistDir = Join-Path $Root "dist"
$UserNukeDir = Join-Path $env:USERPROFILE ".nuke"
$InitFile = Join-Path $UserNukeDir "init.py"
$Marker = "# NUKE13_OCIOV2_UPGRADE"
$HookLine = "import nuke; nuke.pluginAddPath(r'$DistDir')  $Marker"

New-Item -ItemType Directory -Force -Path $UserNukeDir | Out-Null
$existing = if (Test-Path $InitFile) { Get-Content $InitFile } else { @() }
$filtered = $existing | Where-Object { $_ -notmatch [regex]::Escape($Marker) }

if ($Uninstall) {
    Set-Content -Path $InitFile -Value $filtered -Encoding UTF8
    Write-Host "Removed OCIOv2 hook from $InitFile" -ForegroundColor Yellow
} else {
    $updated = @($filtered) + @($HookLine)
    Set-Content -Path $InitFile -Value $updated -Encoding UTF8
    Write-Host "Installed OCIOv2 hook into $InitFile" -ForegroundColor Green
}
