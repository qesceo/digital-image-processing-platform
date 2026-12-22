@echo off
chcp 65001 >nul
rem 数字图像处理平台启动脚本（Windows）
rem 若未编译，请先执行：mkdir build && cd build && cmake .. && cmake --build . --config Release

set PORT=8080
if not "%~1"=="" set PORT=%~1

if exist "build\Release\dip_platform.exe" (
    build\Release\dip_platform.exe --port %PORT%
) else if exist "build\dip_platform.exe" (
    build\dip_platform.exe --port %PORT%
) else (
    echo 未找到可执行文件，请先编译：cmake -S . -B build ^&^& cmake --build build --config Release
    pause
)
