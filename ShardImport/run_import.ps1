# Ejecuta la importación masiva de TheShard en el editor del DevKit (reanudable). Uso: powershell -File run_import.ps1 <jobs.tsv>
param([string]$Jobs = '', [int]$MaxRuns = 6, [switch]$Cmd)
# -Cmd: editor en modo comando (UE4Editor-Cmd, sin interfaz). Necesario para blanquear SoundCue/Blueprints/mapas: en el editor
# gráfico algunas cargas disparan tareas lentas que hacen tick de Slate y lo cuelgan o lo tiran.
# Rutas: variables de entorno DNL_DEVKIT, DNL_WORK y DNL_TOOLS (las pone el launcher); sin ellas, las del equipo de desarrollo.
$DevKit = if ($env:DNL_DEVKIT) { $env:DNL_DEVKIT } else { 'C:\DNL_DevKit_Build' }
$Work = if ($env:DNL_WORK) { $env:DNL_WORK } else { 'D:\DarkandLightEditor' }
$Tools = if ($env:DNL_TOOLS) { $env:DNL_TOOLS } else { "$Work\Tools" }
if (-not $Jobs) { $Jobs = "$Work\Staging\ShardPipeline\jobs_all.tsv" }
$PluginDir = "$DevKit\Game\Plugins\DNLShardImport"
$Bin = "$DevKit\Engine\Binaries\Win64"
$Report = "$DevKit\Game\Saved\ShardImport\report.txt"
$Progress = "$Work\Staging\ShardPipeline\import_progress.txt"
function Log($m) { $s = (Get-Date -Format 'HH:mm:ss ') + $m; Add-Content -Path $Progress -Value $s -Encoding UTF8; Write-Output $s }
if (Get-Process -Name UE4Editor -ErrorAction SilentlyContinue) { Log 'ABORTADO: el editor esta abierto'; exit 1 }
New-Item -ItemType Directory -Force "$PluginDir\Binaries\Win64" | Out-Null
Copy-Item "$Tools\ShardImport\plugin\DNLShardImport.uplugin" $PluginDir -Force
if ($Cmd) {   # en modo comando el módulo tiene que cargarse antes de que corra el commandlet (fase Default)
    $u = "$PluginDir\DNLShardImport.uplugin"; (Get-Content $u -Raw) -replace '"PostEngineInit"', '"Default"' | Set-Content $u -Encoding UTF8
}
Copy-Item "$Tools\ShardImport\build\UE4Editor-DNLShardImport.dll" "$PluginDir\Binaries\Win64\" -Force
$env:DNLSHARD_JOBS = $Jobs
$total = (Get-Content $Jobs -Encoding UTF8 | Where-Object { $_ -and -not $_.StartsWith('#') }).Count
Log "inicio: $total trabajos"
for ($run = 1; $run -le $MaxRuns; $run++) {
    $start = Get-Date
    if ($Cmd) {
        $p = Start-Process "$Bin\UE4Editor-Cmd.exe" -ArgumentList '..\..\..\Game\DNL.uproject', '-run=LoadPackage', '-unattended', '-nopause', '-nosplash', '-stdout', "-abslog=`"$DevKit\Game\Saved\Logs\ShardImport_run$run.log`"" -WorkingDirectory $Bin -NoNewWindow -PassThru -RedirectStandardOutput "$DevKit\Game\Saved\Logs\ShardImport_run$run.stdout"
    } else {
    $p = Start-Process "$Bin\UE4Editor.exe" -ArgumentList '..\..\..\Game\DNL.uproject', '-nosplash', '-unattended', '-forcelogflush', "-abslog=`"$DevKit\Game\Saved\Logs\ShardImport_run$run.log`"" -WorkingDirectory $Bin -PassThru
    }
    $p.WaitForExit()
    Get-Process CrashReportClient -ErrorAction SilentlyContinue | Stop-Process -Force -ErrorAction SilentlyContinue
    $raw = $null
    for ($try = 0; $try -lt 30 -and $null -eq $raw; $try++) {         # el informe puede seguir bloqueado unos segundos tras cerrar el editor
        try { $raw = Get-Content $Report -Raw -Encoding UTF8 -ErrorAction Stop } catch { Start-Sleep -Seconds 2 }
    }
    $last = "$raw" -split '=== DNLShardImport' | Select-Object -Last 1
    $sum = ([regex]::Match($last, 'RESUMEN: importados (\d+), ya existian (\d+), fallidos (\d+)'))
    $mins = [int]((Get-Date) - $start).TotalMinutes
    if ($sum.Success) {
        Log ("pasada {0}: exit={1}, {2} min, importados {3}, ya existian {4}, fallidos {5}" -f $run, $p.ExitCode, $mins, $sum.Groups[1].Value, $sum.Groups[2].Value, $sum.Groups[3].Value)
        break                                                     # la pasada llegó al final de la lista
    }
    $done = ([regex]::Matches($last, '(?m)^OK ')).Count
    Log ("pasada {0}: el editor se cerro antes de terminar (exit={1}, {2} min, {3} importados en esta pasada); se reanuda" -f $run, $p.ExitCode, $mins, $done)
}
Remove-Item Env:DNLSHARD_JOBS
Remove-Item $PluginDir -Recurse -Force
Log 'plugin importador retirado; fin'

