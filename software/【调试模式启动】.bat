@echo off
chcp 65001 >nul
title 门禁系统上位机 - 调试模式

echo ================================================
echo   门禁系统上位机 - 调试模式
echo ================================================
echo.
echo 此模式会显示所有输出信息，便于调试
echo.

cd /d "%~dp0"

REM 检查虚拟环境
if not exist "venv\Scripts\python.exe" (
    echo [错误] 虚拟环境不存在！
    echo.
    pause
    exit /b 1
)

echo [✓] 虚拟环境就绪
echo [✓] ESP32 IP: 172.20.10.2:8080
echo.
echo 正在启动（调试模式）...
echo ================================================
echo.

REM 使用python.exe启动（显示控制台）
"%~dp0venv\Scripts\python.exe" "%~dp0door_access_gui.py"

echo.
echo ================================================
echo 程序已退出
echo ================================================
pause

