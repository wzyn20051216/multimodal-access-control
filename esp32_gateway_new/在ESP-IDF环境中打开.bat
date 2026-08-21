@echo off
chcp 65001 >nul
title ESP32-S3 项目 - ESP-IDF环境

echo ================================================
echo   ESP32-S3 项目 - ESP-IDF开发环境
echo ================================================
echo.
echo 当前目录: %CD%
echo.
echo ------------------------------------------------
echo 可用命令：
echo ------------------------------------------------
echo.
echo   idf.py set-target esp32s3   设置目标芯片
echo   idf.py menuconfig            打开配置菜单
echo   idf.py build                 编译项目
echo   idf.py -p COM13 flash        烧录到设备
echo   idf.py -p COM13 monitor      监控串口
echo   idf.py -p COM13 flash monitor 烧录并监控
echo   idf.py fullclean             完全清理
echo.
echo   code .                       在VS Code中打开
echo   exit                         退出
echo.
echo ================================================
echo.

REM 检查是否在ESP-IDF环境中
where idf.py >nul 2>&1
if %ERRORLEVEL% NEQ 0 (
    echo [警告] 未检测到ESP-IDF环境！
    echo.
    echo 请先运行ESP-IDF环境：
    echo 1. 从开始菜单打开 "ESP-IDF PowerShell" 或 "ESP-IDF CMD"
    echo 2. 然后切换到此目录：
    echo    cd %CD%
    echo.
    echo 或者从开始菜单找到ESP-IDF快捷方式运行。
    echo.
    pause
    exit /b 1
)

echo [✓] ESP-IDF环境已激活
echo.

REM 检查sdkconfig是否存在
if not exist sdkconfig (
    echo [提示] 首次使用需要设置目标芯片
    echo.
    set /p setup="是否现在设置ESP32-S3目标？(Y/N): "
    if /i "%setup%"=="Y" (
        echo.
        echo 正在设置目标为 esp32s3...
        echo.
        idf.py set-target esp32s3
        echo.
        if %ERRORLEVEL% EQU 0 (
            echo [✓] 目标设置成功！
        ) else (
            echo [✗] 设置失败，请检查ESP-IDF环境
        )
        echo.
    )
)

echo ================================================
echo   准备就绪！现在可以输入命令了
echo ================================================
echo.

REM 启动命令提示符保持在当前目录
cmd /k "prompt ESP32$G$S"

