@echo off
rem Builds everything and produces DNLDevKitLauncher\dist\DNLDevKitLauncher.exe
rem Compila todo y genera DNLDevKitLauncher\dist\DNLDevKitLauncher.exe
rem
rem Usage / uso:  build_all.cmd "<DevKit folder>" [version]
rem   <DevKit folder>: your Dark and Light DevKit install (Epic), e.g. "D:\Epic Games\DarkAndLightEditor".
rem                    It is only read: the import libraries are generated from the exports of its editor DLLs.
rem                    Solo se lee: las bibliotecas de importacion salen de las exportaciones de sus DLL del editor.
rem Requires / requiere: Visual Studio 2022 Community (C++ desktop workload), Python 3 on PATH,
rem                      and get_third_party.ps1 run once.
setlocal
set ROOT=%~dp0
set DEVKIT=%~1
set VER=%~2
if "%VER%"=="" set VER=0.2
if "%DEVKIT%"=="" (echo usage: build_all.cmd "^<DevKit folder^>" [version] & exit /b 1)
if not exist "%DEVKIT%\Engine\Binaries\Win64\UE4Editor-Core.dll" (echo DevKit not found: %DEVKIT% & exit /b 1)
if not exist "%ROOT%third_party\python\python-3.13.14-embed-amd64\python.exe" (echo Run get_third_party.ps1 first. & exit /b 1)
if not exist "%ROOT%umodel\umodel_64.exe" (echo Run get_third_party.ps1 first. & exit /b 1)

echo [1/7] import libraries from the DevKit
powershell -NoProfile -ExecutionPolicy Bypass -File "%ROOT%ReflectionPatch\make_import_libs.ps1" -BinDir "%DEVKIT%\Engine\Binaries\Win64" -GameBinDir "%DEVKIT%\Game\Binaries\Win64" || exit /b 1
echo [2/7] mod loader (version.dll)
call "%ROOT%DNLModLoader\build.cmd" || exit /b 1
echo [3/7] player patch installer
call "%ROOT%DNLModFixSetup\build.cmd" || exit /b 1
echo [4/7] DNLReflectionPatch
call "%ROOT%ReflectionPatch\build.cmd" || exit /b 1
echo [5/7] DNLBlueprintGuard
call "%ROOT%BlueprintGuard\build.cmd" || exit /b 1
echo [6/7] DNLShardImport
call "%ROOT%ShardImport\build.cmd" || exit /b 1
for %%P in (DNLReflectionPatch DNLBlueprintGuard) do if not exist "%ROOT%plugins\%%P\Binaries\Win64" mkdir "%ROOT%plugins\%%P\Binaries\Win64"
copy /y "%ROOT%ReflectionPatch\build\UE4Editor-DNLReflectionPatch.dll" "%ROOT%plugins\DNLReflectionPatch\Binaries\Win64\" >nul || exit /b 1
copy /y "%ROOT%BlueprintGuard\build\UE4Editor-DNLBlueprintGuard.dll" "%ROOT%plugins\DNLBlueprintGuard\Binaries\Win64\" >nul || exit /b 1
echo [7/7] launcher %VER%
call "%ROOT%DNLDevKitLauncher\build_release.cmd" %VER% || exit /b 1
echo BUILD_ALL_OK  -^>  %ROOT%DNLDevKitLauncher\dist\DNLDevKitLauncher.exe
