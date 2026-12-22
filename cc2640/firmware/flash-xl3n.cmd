@echo off
setlocal
set "PYTHONIOENCODING=utf-8"
set "ROOT=%~dp0.."
set "BUILD=%~dp0..\..\releases\cc2640-xl3n"
if not exist "%BUILD%\firmware.bin" set "BUILD=%~dp0dist\xl3n-p3"
set "PYTHONPATH=%ROOT%\target-firmware\python-deps"

set "TARGET=%~1"
if "%TARGET%"=="" set /p "TARGET=Enter target XL3N factory BLE MAC (e.g. AA:BB:CC:DD:EE:FF): "
if "%TARGET%"=="" (
    echo Target MAC address is required.
    exit /b 1
)

set "CLOCK=1000000"
if not "%~2"=="" set "CLOCK=%~2"

if not exist "%BUILD%\firmware.bin" (
    echo Missing %BUILD%\firmware.bin
    exit /b 1
)
if not exist "%BUILD%\manifest.json" (
    echo Missing %BUILD%\manifest.json
    exit /b 1
)

set "READBACK=%ROOT%\backups\readback-%TARGET::=%.bin"
if not exist "%ROOT%\backups" mkdir "%ROOT%\backups"

set "STOCK="
if /i "%~3"=="stock" set "STOCK=--erase-backed-up-stock"

echo Flashing XL3N %TARGET% with %BUILD%\firmware.bin via ESP32-S3 cJTAG...
if defined STOCK (
    python "%ROOT%\cjtag_flash.py" --resume-sectors --erase-backed-up-stock "%ROOT%\artifacts\xl3n-%TARGET::=%-factory-internal.bin" --panel 4in2 --clock "%CLOCK%" --image "%BUILD%\firmware.bin" --build-manifest "%BUILD%\manifest.json" --require-address "%TARGET%" --readback "%READBACK%"
) else (
    python "%ROOT%\cjtag_flash.py" --resume-sectors --panel 4in2 --clock "%CLOCK%" --image "%BUILD%\firmware.bin" --build-manifest "%BUILD%\manifest.json" --require-address "%TARGET%" --readback "%READBACK%"
)
if errorlevel 1 (
    echo Failed. Check power and cJTAG wiring before retrying.
    pause
    exit /b 1
)
echo Flash verified. Readback: "%READBACK%"
pause
