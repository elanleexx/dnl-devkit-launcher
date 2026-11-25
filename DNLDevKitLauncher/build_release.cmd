@echo off
rem Compila el launcher como un unico DNLDevKitLauncher.exe con las herramientas incrustadas (toolkit.zip).
rem Creado por elanleexx. Uso: build_release.cmd [version]   Salida: dist\DNLDevKitLauncher.exe
setlocal
set ROOT=%~dp0
set VER=%1
if "%VER%"=="" set VER=0.2
python -I "%ROOT%make_icon.py" || exit /b 1
python -I "%ROOT%make_toolkit.py" %VER% || exit /b 1
if not exist "%ROOT%dist" mkdir "%ROOT%dist"
set CSC=C:\Program Files\Microsoft Visual Studio\2022\Community\MSBuild\Current\Bin\Roslyn\csc.exe
"%CSC%" /nologo /target:winexe /optimize+ /langversion:7.3 /out:"%ROOT%dist\DNLDevKitLauncher.exe" ^
   /win32manifest:"%ROOT%src\app.manifest" /win32icon:"%ROOT%build\launcher.ico" /resource:"%ROOT%build\toolkit.zip",toolkit.zip ^
   /r:System.dll /r:System.Core.dll /r:System.Drawing.dll /r:System.Windows.Forms.dll /r:System.IO.Compression.dll ^
   "%ROOT%src\Launcher.cs" "%ROOT%build\Version.cs" || exit /b 1
echo BUILD_RELEASE_OK
