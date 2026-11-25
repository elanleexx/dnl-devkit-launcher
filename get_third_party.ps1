# Prepares the third-party programs the launcher bundles (they are not stored in this repository):
#   - Python 3.13.14 embeddable (python.org, PSF License)  -> third_party\python\python-3.13.14-embed-amd64\
#   - UE Viewer / UModel (gildor.org, Konstantin Nosov)     -> umodel\
# Each zip is checked against the SHA-256 used to build the official release.
#
# Prepara los programas de terceros que lleva el launcher (no están en el repositorio). Cada zip se comprueba con su SHA-256.
#
# Usage / uso:  powershell -ExecutionPolicy Bypass -File get_third_party.ps1
#   Python is downloaded from python.org if third_party\downloads\python-3.13.14-embed-amd64.zip is missing.
#   UModel must be downloaded by hand from https://www.gildor.org/en/projects/umodel (the site blocks direct downloads):
#   save umodel_win32.zip in third_party\downloads\ and run this script again.
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
$dl = Join-Path $root 'third_party\downloads'
New-Item -ItemType Directory -Force $dl | Out-Null

$pyZip  = Join-Path $dl 'python-3.13.14-embed-amd64.zip'
$pyUrl  = 'https://www.python.org/ftp/python/3.13.14/python-3.13.14-embed-amd64.zip'
$pySha  = '90b4e5b9898b72d744650524bff92377c367f44bd5fbd09e3148656c080ad907'
$umZip  = Join-Path $dl 'umodel_win32.zip'
$umSha  = '2cead261b360dbcc3e703f091837b415f868250dd6a73a154f4232d09e226ef8'

function Test-Sha($file, $sha) {
    $h = (Get-FileHash -Algorithm SHA256 $file).Hash.ToLowerInvariant()
    if ($h -ne $sha) { throw "SHA-256 mismatch / no coincide: $file`n  expected $sha`n  got      $h" }
}

# Python embeddable
if (-not (Test-Path $pyZip)) {
    Write-Host "Downloading / descargando $pyUrl"
    [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
    Invoke-WebRequest -UseBasicParsing -Uri $pyUrl -OutFile $pyZip
}
Test-Sha $pyZip $pySha
$pyDir = Join-Path $root 'third_party\python\python-3.13.14-embed-amd64'
if (Test-Path $pyDir) { Remove-Item -Recurse -Force $pyDir }
Expand-Archive -Path $pyZip -DestinationPath $pyDir
Write-Host "Python OK -> $pyDir"

# UE Viewer (UModel)
if (-not (Test-Path $umZip)) {
    Write-Host ""
    Write-Host "Missing / falta: $umZip" -ForegroundColor Yellow
    Write-Host "Download umodel_win32.zip from https://www.gildor.org/en/projects/umodel, save it there and run this script again."
    Write-Host "Descarga umodel_win32.zip de https://www.gildor.org/en/projects/umodel, guárdalo ahí y vuelve a ejecutar este script."
    exit 1
}
Test-Sha $umZip $umSha
$umDir = Join-Path $root 'umodel'
$tmp = Join-Path $dl 'umodel_tmp'
if (Test-Path $tmp) { Remove-Item -Recurse -Force $tmp }
Expand-Archive -Path $umZip -DestinationPath $tmp
New-Item -ItemType Directory -Force $umDir | Out-Null
foreach ($f in 'umodel_64.exe', 'SDL2_64.dll', 'LICENSE.txt', 'readme.txt') {
    $src = Get-ChildItem $tmp -Recurse -File -Filter $f | Select-Object -First 1
    if (-not $src) { throw "umodel_win32.zip has no $f" }
    Copy-Item $src.FullName (Join-Path $umDir $f) -Force
}
Remove-Item -Recurse -Force $tmp
Write-Host "UModel OK -> $umDir"
Write-Host "THIRD_PARTY_OK"
