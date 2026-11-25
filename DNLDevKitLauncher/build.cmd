@echo off
rem Compila DNLDevKitLauncher.exe de desarrollo (.NET Framework 4, incluido en Windows 10/11); usa la carpeta Tools del proyecto.
setlocal
set ROOT=%~dp0
if not exist "%ROOT%build" mkdir "%ROOT%build"
if not exist "%ROOT%build\launcher.ico" python -I "%ROOT%make_icon.py"
set CSC=C:\Program Files\Microsoft Visual Studio\2022\Community\MSBuild\Current\Bin\Roslyn\csc.exe
"%CSC%" /nologo /target:winexe /optimize+ /langversion:7.3 /out:"%ROOT%build\DNLDevKitLauncher.exe" ^
   /win32manifest:"%ROOT%src\app.manifest" /win32icon:"%ROOT%build\launcher.ico" ^
   /r:System.dll /r:System.Core.dll /r:System.Drawing.dll /r:System.Windows.Forms.dll /r:System.IO.Compression.dll ^
   "%ROOT%src\Launcher.cs" || exit /b 1
echo BUILD_LAUNCHER_OK
