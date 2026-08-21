@echo off
chcp 65001 >nul
title 门禁系统上位机

echo ================================================
echo   门禁系统上位机启动中...
echo ================================================
echo.

cd /d "%~dp0"

REM 检查虚拟环境是否存在
if not exist "venv\Scripts\python.exe" (
    echo [错误] 虚拟环境不存在！
    echo.
    echo 请先安装虚拟环境：
    echo 1. 安装Python 3.9+
    echo 2. 在此目录打开命令行
    echo 3. 运行: python -m venv venv
    echo 4. 运行: venv\Scripts\pip install -r requirements.txt
    echo.
    pause
    exit /b 1
)

REM 检查主程序是否存在
if not exist "door_access_gui.py" (
    echo [错误] 主程序文件不存在！
    echo.
    pause
    exit /b 1
)

echo [✓] 找到虚拟环境
echo [✓] 找到主程序文件
echo.
echo ESP32 IP地址: 172.20.10.2:8080
echo.
echo 启动中...
echo.

REM 使用pythonw.exe静默启动（无控制台窗口）
start "" "%~dp0venv\Scripts\pythonw.exe" "%~dp0door_access_gui.py"

REM 等待程序启动
timeout /t 2 /nobreak >nul

echo [✓] 程序已启动！
echo.
echo 如果程序没有显示，请检查：
echo 1. 虚拟环境是否安装了所有依赖
echo 2. 运行: venv\Scripts\pip install -r requirements.txt
echo.

exit
