@echo off
chcp 65001 >nul
title ESP32快速烧录
echo ================================================
echo   快速编译并烧录ESP32
echo ================================================
echo.

cd /d "%~dp0"

echo 正在编译...
call idf.py build

if %ERRORLEVEL% NEQ 0 (
    echo.
    echo ✗ 编译失败！
    pause
    exit /b 1
)

echo.
echo 正在烧录...
call idf.py -p COM13 flash monitor

pause

