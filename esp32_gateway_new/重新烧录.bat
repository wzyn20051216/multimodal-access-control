@echo off
chcp 65001 > nul
echo ========================================
echo    ESP32 完整重新烧录脚本
echo ========================================
echo.
echo 准备步骤：
echo 1. 确保ESP32通过USB连接到COM13
echo 2. 关闭所有串口监视器窗口
echo 3. 如果烧录失败，按住BOOT按钮再试
echo.
pause

cd /d "%~dp0"

echo.
echo [1/5] 设置ESP-IDF环境...
call %IDF_PATH%\export.bat

echo.
echo [2/5] 完全清理编译...
idf.py fullclean

echo.
echo [3/5] 重新编译...
idf.py build
if errorlevel 1 (
    echo.
    echo ❌ 编译失败！请检查错误信息。
    pause
    exit /b 1
)

echo.
echo [4/5] 擦除Flash...
idf.py -p COM13 erase-flash
if errorlevel 1 (
    echo.
    echo ❌ 擦除失败！
    echo 请按住ESP32的BOOT按钮，然后按回车重试...
    pause
    idf.py -p COM13 erase-flash
)

echo.
echo [5/5] 烧录固件...
idf.py -p COM13 flash
if errorlevel 1 (
    echo.
    echo ❌ 烧录失败！
    echo 请按住ESP32的BOOT按钮，然后按回车重试...
    pause
    idf.py -p COM13 flash
)

echo.
echo ========================================
echo    ✅ 烧录完成！
echo ========================================
echo.
echo 验证方法：
echo 1. 打开串口监视器：idf.py -p COM13 monitor
echo 2. 按ESP32的RESET按钮
echo 3. 查看启动日志，必须有：
echo    [GATEWAY] Log level set to DEBUG
echo.
echo 是否立即打开监视器？(Y/N)
choice /c YN /n
if errorlevel 2 goto end
if errorlevel 1 goto monitor

:monitor
echo.
echo 启动监视器...
echo 提示：按 Ctrl+] 退出监视器
echo.
pause
idf.py -p COM13 monitor

:end
echo.
pause

