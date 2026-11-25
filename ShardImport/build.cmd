@echo off
rem Compila el modulo importador DNLShardImport (usa las .lib y el recurso de version de Tools\ReflectionPatch).
setlocal
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
set ROOT=%~dp0
set RP=%~dp0..\ReflectionPatch\
if not exist "%ROOT%build" mkdir "%ROOT%build"
rc /nologo /fo "%ROOT%build\DNLShardImport.res" "%RP%src\DNLReflectionPatch.rc" || exit /b 1
cl /nologo /LD /O1 /Zi /MD /GR- /EHs-c- /W3 /std:c++17 /D_CRT_SECURE_NO_WARNINGS ^
   /Fo"%ROOT%build\\" /Fd"%ROOT%build\\" "%ROOT%src\DNLShardImport.cpp" ^
   /link /NOLOGO /DLL /DEBUG /OUT:"%ROOT%build\UE4Editor-DNLShardImport.dll" "%ROOT%build\DNLShardImport.res" ^
   "%RP%libs\UE4Editor-Core.lib" "%RP%libs\UE4Editor-CoreUObject.lib" "%RP%libs\UE4Editor-Engine.lib" "%RP%libs\UE4Editor-UnrealEd.lib" kernel32.lib user32.lib || exit /b 1
echo BUILD_OK
