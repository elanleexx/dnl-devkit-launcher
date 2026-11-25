@echo off
rem Compila el plugin DNLReflectionPatch con MSVC de VS2022 enlazando contra las .lib generadas desde el DevKit.
setlocal
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
set ROOT=%~dp0
if not exist "%ROOT%build" mkdir "%ROOT%build"
rc /nologo /fo "%ROOT%build\DNLReflectionPatch.res" "%ROOT%src\DNLReflectionPatch.rc" || exit /b 1
cl /nologo /LD /O1 /Zi /MD /GR- /EHs-c- /W3 /std:c++17 /D_CRT_SECURE_NO_WARNINGS ^
   /Fo"%ROOT%build\\" /Fd"%ROOT%build\\" "%ROOT%src\DNLReflectionPatch.cpp" ^
   /link /NOLOGO /DLL /DEBUG /MAP:"%ROOT%build\UE4Editor-DNLReflectionPatch.map" /OUT:"%ROOT%build\UE4Editor-DNLReflectionPatch.dll" "%ROOT%build\DNLReflectionPatch.res" ^
   "%ROOT%libs\UE4Editor-Core.lib" "%ROOT%libs\UE4Editor-CoreUObject.lib" "%ROOT%libs\UE4Editor-Engine.lib" "%ROOT%libs\UE4Editor-DNL.lib" kernel32.lib || exit /b 1
echo BUILD_OK
