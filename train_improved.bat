@echo off
setlocal
cd /d "%~dp0"
set PYTHONUTF8=1
set PYTHONUNBUFFERED=1
set YOLO_CONFIG_DIR=%~dp0cache
set "TASK_NAME=bottle_transfer640_%RANDOM%_%RANDOM%"
".venv\Scripts\python.exe" -u train_worker.py --data "datasets\bottle_coco300\data.yaml" --model "yolo11n.pt" --epochs 10 --batch 4 --imgsz 640 --device cpu --project runs --name "%TASK_NAME%" --preset bottle-transfer
echo.
echo Training exit code: %ERRORLEVEL%
pause
