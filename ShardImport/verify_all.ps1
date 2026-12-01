# Carga TODOS los assets importados de TheShard en el editor (modo comando), por lotes, y anota fallos. Solo lectura.
# -List <fichero>: solo los .uasset (rutas completas, una por línea) de ese fichero. -Out: carpeta de resultados.
# Rutas: variables de entorno DNL_DEVKIT y DNL_WORK (las pone el launcher); sin ellas, las del equipo de desarrollo (como dnlpaths.py).
param([string]$List = '', [string]$OutDir = '')
$DevKit = if ($env:DNL_DEVKIT) { $env:DNL_DEVKIT } else { 'C:\DNL_DevKit_Build' }
$Work = if ($env:DNL_WORK) { $env:DNL_WORK } else { 'D:\DarkandLightEditor' }
if (-not $OutDir) { $OutDir = "$Work\Staging\ShardPipeline\verify" }
$Root = "$DevKit\Game\Content\TheShard"
$Bin = "$DevKit\Engine\Binaries\Win64"
$Out = $OutDir
New-Item -ItemType Directory -Force $Out | Out-Null
if ($List) { $files = Get-Content $List -Encoding UTF8 | Where-Object { $_ } | ForEach-Object { Get-Item $_ } | Sort-Object FullName }
else { $files = Get-ChildItem $Root -Recurse -File -Filter *.uasset | Sort-Object FullName }
$batch = 100; $n = [math]::Ceiling($files.Count / $batch)
$summary = "$Out\summary.txt"; Set-Content $summary "assets: $($files.Count), lotes: $n" -Encoding UTF8
for ($i = 0; $i -lt $n; $i++) {
    $part = $files[($i * $batch)..([math]::Min($files.Count, ($i + 1) * $batch) - 1)]
    $log = "$Out\batch_$i.log"
    $a = @('..\..\..\Game\DNL.uproject', '-run=LoadPackage') + ($part | ForEach-Object { "`"$($_.FullName)`"" }) + @('-stdout', '-unattended', '-nopause', '-nosplash', '-Installed', "-abslog=`"$log`"")
    $p = Start-Process "$Bin\UE4Editor-Cmd.exe" -ArgumentList $a -WorkingDirectory $Bin -NoNewWindow -PassThru -Wait -RedirectStandardOutput "$Out\batch_$i.stdout"
    Get-Process CrashReportClient -ErrorAction SilentlyContinue | Stop-Process -Force -ErrorAction SilentlyContinue
    # el log va en el .stdout (-stdout); con 300 rutas la línea de órdenes superaba el límite de Windows y el lote no arrancaba
    $so = "$Out\batch_$i.stdout"
    $loaded = @(Select-String -Path $so -Pattern 'LogPackageUtilities:Warning: Loading (.*)$' -ErrorAction SilentlyContinue | ForEach-Object { $_.Matches[0].Groups[1].Value } | Sort-Object -Unique).Count
    $fatal = (Select-String -Path $so -Pattern 'Fatal error' -ErrorAction SilentlyContinue | Select-Object -First 1).Line
    $errs = @(Select-String -Path $so -Pattern 'TheShard' -ErrorAction SilentlyContinue | Select-String -Pattern 'Error|Failed').Count
    Add-Content $summary ("lote {0}: exit={1}, cargados {2}/{3}, errores TheShard {4} {5}" -f $i, $p.ExitCode, $loaded, $part.Count, $errs, $fatal) -Encoding UTF8
}
Add-Content $summary 'fin' -Encoding UTF8
