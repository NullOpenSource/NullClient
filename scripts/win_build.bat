@echo off
rem Configure (once) and build the client on Windows using the toolchain that
rem ships with Visual Studio: MSVC, CMake and Ninja. No extra installs needed.
rem
rem   scripts\win_build.bat              build everything (Release)
rem   scripts\win_build.bat game-client  build only the client (DDNet.exe)
rem   scripts\win_build.bat --clean      wipe the build dir and reconfigure
setlocal enabledelayedexpansion

set "ROOT=%~dp0.."
set "BUILD=%ROOT%\build"
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"

if not exist "%VSWHERE%" (
	echo [win_build] vswhere.exe not found, is Visual Studio installed?
	exit /b 1
)

for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSPATH=%%i"
if not defined VSPATH (
	echo [win_build] No Visual Studio with the C++ toolset found.
	exit /b 1
)

call "%VSPATH%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1

set "VSCMAKE=%VSPATH%\Common7\IDE\CommonExtensions\Microsoft\CMake"
set "PATH=%VSCMAKE%\CMake\bin;%VSCMAKE%\Ninja;%PATH%"

if /i "%~1"=="--clean" (
	echo [win_build] Removing %BUILD%
	if exist "%BUILD%" rmdir /s /q "%BUILD%"
	shift
)

if not exist "%BUILD%\CMakeCache.txt" (
	cmake -G Ninja -S "%ROOT%" -B "%BUILD%" -DCMAKE_BUILD_TYPE=Release -DDOWNLOAD_GTEST=OFF || exit /b 1
)

rem A bare word is a target name; anything starting with - goes to CMake as is.
set "BUILDARGS=%*"
if not "%~1"=="" (
	set "FIRSTCHAR=%~1"
	if not "!FIRSTCHAR:~0,1!"=="-" set "BUILDARGS=--target %*"
)

cmake --build "%BUILD%" !BUILDARGS! || exit /b 1

echo.
echo [win_build] Done: %BUILD%\DDNet.exe
endlocal
