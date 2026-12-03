@echo off
setlocal
rem Applies a downloaded update package to this Corporal Jackie folder.
rem Drag CorporalJackie-windows-x64-update.zip onto this file, or double-click
rem it to use the newest one in your Downloads folder. The checks and the
rem work are done by app\updater\apply-update.ps1, which came with this copy.
rem The dropped path goes in quotes (%~1 drops any it came with), so a
rem name with spaces or an & stays one argument.
set "script=%~dp0app\updater\apply-update.ps1"
if "%~1"=="" (
    powershell -NoProfile -ExecutionPolicy Bypass -File "%script%" -Root "%~dp0."
) else (
    powershell -NoProfile -ExecutionPolicy Bypass -File "%script%" -Root "%~dp0." -Package "%~1"
)
