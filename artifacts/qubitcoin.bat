@echo off
setlocal enabledelayedexpansion
cd /d %~dp0

rem =========================
rem Configuration
rem =========================
set POOL=stratum+tcp://ru.luckypool.io:8611
set USER=bc1q96j372nsvm23jtzj0vdz6cuq3ar8qmqs5yrkj8.rig1
set API_PORT=3001
set DEVICE=0
set BACKOFF_SECS=5

echo [%DATE% %TIME%] Starting qubitcoin-miner
echo Using --pool %POOL% --user %USER% --api-port %API_PORT% --device %DEVICE%

:run
echo.
echo [%DATE% %TIME%] Launching miner...
qubitcoin-miner.exe --pool %POOL% --user %USER% --api-port %API_PORT% --device %DEVICE%
set EXITCODE=%ERRORLEVEL%
echo [%DATE% %TIME%] Miner exited with code !EXITCODE!
echo Restarting in %BACKOFF_SECS%s...
timeout /t %BACKOFF_SECS% /nobreak >nul
goto run