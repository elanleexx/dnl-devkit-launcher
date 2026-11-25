@echo off
rem Compila el cargador de mods como version.dll (x64, runtime estatico para no depender de MSVC en el equipo del jugador).
setlocal
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
set ROOT=%~dp0
if not exist "%ROOT%build" mkdir "%ROOT%build"
python -I "%ROOT%gen_exports.py" || exit /b 1
rem Informacion de version ("DNL Mod Loader"): el instalador la usa para reconocer el version.dll propio.
rc /nologo /fo "%ROOT%build\loader.res" "%ROOT%src\loader.rc" || exit /b 1
cl /nologo /LD /O2 /MT /W3 /utf-8 /std:c++17 /D_CRT_SECURE_NO_WARNINGS /DUNICODE /D_UNICODE ^
   /Fo"%ROOT%build\\" "%ROOT%src\loader.cpp" ^
   /link /NOLOGO /DLL /OUT:"%ROOT%build\version.dll" kernel32.lib "%ROOT%build\loader.res" || exit /b 1
echo BUILD_LOADER_OK
