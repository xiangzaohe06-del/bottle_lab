@echo off
cd /d "%~dp0"
if not exist "bin\BottleLabClassroom.exe" (
  echo C++ executable not found. Build cpp/CMakeLists.txt first.
  pause
  exit /b 1
)
start "Bottle Lab Classroom" "%~dp0bin\BottleLabClassroom.exe"
