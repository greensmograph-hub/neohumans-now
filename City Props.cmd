@echo off
setlocal
cd /d "%~dp0"
set "game=build\src\app\Release\neohumans.exe"
if not exist "%game%" (
  echo Build the Release configuration first. See docs\CITY_PROPS.md
  pause
  exit /b 1
)
echo Neohumans - City props
echo 1  Loading yard
echo 2  Utility site
echo 3  Lunch cart and call box
echo 4  Fountain
choice /c 1234Q /n /m "Pick a view [1-4] or Q to quit "
if errorlevel 5 exit /b 0
if errorlevel 4 (
  set "view=--focus 161,93 --yaw 18"
) else if errorlevel 3 (
  set "view=--focus 139,93 --yaw -15"
) else if errorlevel 2 (
  set "view=--focus 213,49 --yaw -20"
) else if errorlevel 1 (
  set "view=--focus 192,49 --yaw 20"
) else (
  exit /b 0
)
"%game%" --seed 7 --zoom 30 %view%
if errorlevel 1 pause
