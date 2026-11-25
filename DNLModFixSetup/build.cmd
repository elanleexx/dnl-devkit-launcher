@echo off
rem Compila DNLModFixSetup.exe (.NET Framework 4, incluido en Windows 10/11) con el version.dll del cargador incrustado.
setlocal
set ROOT=%~dp0
set LOADER=%ROOT%..\DNLModLoader\build\version.dll
if not exist "%LOADER%" (echo falta %LOADER%: compila antes Tools\DNLModLoader & exit /b 1)
if not exist "%ROOT%build" mkdir "%ROOT%build"
set CSC=C:\Program Files\Microsoft Visual Studio\2022\Community\MSBuild\Current\Bin\Roslyn\csc.exe
"%CSC%" /nologo /target:winexe /optimize+ /langversion:7.3 /out:"%ROOT%build\DNLModFixSetup.exe" ^
   /win32manifest:"%ROOT%src\app.manifest" /resource:"%LOADER%",version.dll ^
   /r:System.dll /r:System.Core.dll /r:System.Drawing.dll /r:System.Windows.Forms.dll ^
   "%ROOT%src\Program.cs" || exit /b 1
echo BUILD_SETUP_OK
