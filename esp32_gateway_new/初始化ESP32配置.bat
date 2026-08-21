@echo off
chcp 65001 >nul
echo ================================
echo ESP32-S3 项目配置初始化
echo ================================
echo.

cd /d "%~dp0"
echo 当前目录: %CD%
echo.

echo 正在设置目标芯片为 ESP32-S3...
echo.

call idf.py set-target esp32s3

if %ERRORLEVEL% EQU 0 (
    echo.
    echo ================================
    echo 配置完成！
    echo ================================
    echo.
    echo 接下来您可以：
    echo 1. 运行 "idf.py menuconfig" 进行详细配置
    echo 2. 运行 "idf.py build" 编译项目
    echo 3. 运行 "idf.py -p COM13 flash monitor" 烧录并监控
    echo.
) else (
    echo.
    echo ================================
    echo 配置失败！
    echo ================================
    echo.
    echo 请确保：
    echo 1. ESP-IDF 环境已正确安装
    echo 2. 已运行 ESP-IDF 的 export 脚本激活环境
    echo.
    echo 您可以从开始菜单打开 "ESP-IDF PowerShell" 或 "ESP-IDF CMD"，
    echo 然后再次运行此脚本。
    echo.
)

pause

