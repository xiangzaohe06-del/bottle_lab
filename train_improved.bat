@echo off
setlocal
cd /d "%~dp0"
set PYTHONUTF8=1
set PYTHONUNBUFFERED=1
set YOLO_CONFIG_DIR=%~dp0cache
set "TASK_NAME=bottle_transfer640_%RANDOM%_%RANDOM%"
set "DATA_YAML=%~1"
if not defined DATA_YAML set "DATA_YAML=datasets\bottle\data.yaml"
if not exist "%DATA_YAML%" (
  echo Dataset missing. Run prepare_dataset.py first or pass a data.yaml path.
  exit /b 1
)
".venv\Scripts\python.exe" -u train_worker.py --data "%DATA_YAML%" --model "yolo11n.pt" --epochs 10 --batch 4 --imgsz 640 --device cpu --project runs --name "%TASK_NAME%" --preset bottle-transfer
echo.
echo Training exit code: %ERRORLEVEL%
pause
