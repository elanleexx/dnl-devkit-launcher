# Genera librerías de importación (.lib) a partir de las exportaciones de los DLL del editor del DevKit.
# No necesita código fuente de Snail ni de Epic. Uso: powershell -File make_import_libs.ps1
param(
  [string]$BinDir = "C:\DNL_DevKit_Build\Engine\Binaries\Win64",
  [string]$GameBinDir = "C:\DNL_DevKit_Build\Game\Binaries\Win64",
  [string]$OutDir = "$PSScriptRoot\libs"
)
$msvcRoot = "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Tools\MSVC"
$msvc = Join-Path (Get-ChildItem $msvcRoot -Directory | Sort-Object { [version]$_.Name } | Select-Object -Last 1).FullName "bin\Hostx64\x64"
New-Item -ItemType Directory -Force $OutDir | Out-Null
$dlls = @("$BinDir\UE4Editor-Core.dll", "$BinDir\UE4Editor-CoreUObject.dll", "$BinDir\UE4Editor-Engine.dll", "$BinDir\UE4Editor-UnrealEd.dll", "$GameBinDir\UE4Editor-DNL.dll")
foreach ($dll in $dlls) {
  $base = [IO.Path]::GetFileNameWithoutExtension($dll)
  $lines = & "$msvc\dumpbin.exe" /exports $dll
  $names = foreach ($l in $lines) { if ($l -match '^\s+\d+\s+[0-9A-F]+\s+[0-9A-F]{8}\s+(\S+)') { $Matches[1] } }
  $def = @("LIBRARY $base", "EXPORTS") + ($names | ForEach-Object { "    $_" })
  $def | Set-Content -Encoding ascii "$OutDir\$base.def"
  & "$msvc\lib.exe" /nologo /machine:x64 /def:"$OutDir\$base.def" /out:"$OutDir\$base.lib" | Out-Null
  "{0}: {1} símbolos -> {2}" -f $base, $names.Count, (Test-Path "$OutDir\$base.lib")
}
