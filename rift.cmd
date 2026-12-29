@echo off
setlocal
set "runner=powershell.exe"
where.exe pwsh.exe >nul 2>nul && set "runner=pwsh.exe"
%runner% -NoLogo -NoProfile -NonInteractive -File "%~dp0engine\tools\rift.ps1" %*
exit /b %errorlevel%
