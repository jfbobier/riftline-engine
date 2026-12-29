@echo off
setlocal
cd /d "%~dp0"
where cl.exe >nul 2>nul
if errorlevel 1 (
    for /f "usebackq tokens=*" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do call "%%i\VC\Auxiliary\Build\vcvars64.bat" >nul
)
where cl.exe >nul 2>nul || (echo Install Visual Studio C++ Build Tools with a Windows SDK & exit /b 1)
if not defined RIFT_BUILD set "RIFT_BUILD=build"
if defined VSINSTALLDIR set "PATH=%VSINSTALLDIR%Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin;%VSINSTALLDIR%Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja;%PATH%"
where cmake.exe >nul 2>nul || (echo Install Visual Studio C++ CMake tools for Windows & exit /b 1)
if not defined RIFT_JOBS set "RIFT_JOBS=6"
set "target=%~1"
if not defined target set "target=engine-check"
set "project=."
if /i "%target%"=="xr-harness" set "project=engine"
if /i "%target%"=="engine-check" set "project=engine"
if /i "%target%"=="rift-sdk" set "project=engine"
if /i "%target%"=="sdk-checks" set "project=engine"
if "%project%"=="engine" (
    set "RIFT_BUILD=%RIFT_BUILD%\standalone"
)
cmake.exe -S "%project%" -B "%RIFT_BUILD%" -G Ninja -DCMAKE_BUILD_TYPE=Release
if errorlevel 1 exit /b 1
cmake.exe --build "%RIFT_BUILD%" --target "%target%" --parallel %RIFT_JOBS%
if errorlevel 1 exit /b 1
if /i "%target%"=="engine-check" ctest.exe --test-dir "%RIFT_BUILD%" --output-on-failure
exit /b %errorlevel%
