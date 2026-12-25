@echo off
echo Checking for the latest OpenColorIO release and rebuilding Nuke OCIOv2 plugins...
powershell -ExecutionPolicy Bypass -File "%~dp0scripts\upgrade_ocio.ps1" -Tag latest
pause
