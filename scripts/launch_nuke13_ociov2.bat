@echo off
setlocal
set "DIST_DIR=%~dp0..\dist"
set "NUKE_EXE=C:\Program Files\Nuke13.0v2\Nuke13.0.exe"

set "NUKE_PATH=%DIST_DIR%;%NUKE_PATH%"
set "PATH=%DIST_DIR%;%DIST_DIR%\bin;%PATH%"

echo Launching Nuke 13 with OCIOv2 Upgrade...
start "" "%NUKE_EXE%" %*
