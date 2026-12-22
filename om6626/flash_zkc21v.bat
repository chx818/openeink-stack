@echo off
chcp 65001 >nul
cd /d "%~dp0"
python "%~dp0flash_zkc21v.py" %*
echo.
pause
