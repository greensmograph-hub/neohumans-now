@echo off
cd /d "%~dp0"
if not exist "build\src\app\Release\neohumans.exe" (
  echo Build the Release configuration first. See docs\CREATURES.md
  pause
  exit /b 1
)
"build\src\app\Release\neohumans.exe" --creatures
if errorlevel 1 pause
