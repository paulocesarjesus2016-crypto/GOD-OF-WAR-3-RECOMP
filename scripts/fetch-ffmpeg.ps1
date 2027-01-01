# Baixa o FFmpeg LGPL shared (win64) para work\ffmpeg.
# Com os headers e DLLs em work\ffmpeg, build-runtime.ps1 compila o runtime
# com PS3RECOMP_FFMPEG_RUNTIME=ON e copia as DLLs para build\runtime, ativando
# a decodificacao real de video (cellVdec/H.264) em vez dos quadros pretos.
#
#   powershell -ExecutionPolicy Bypass -File scripts\fetch-ffmpeg.ps1
#   ... -Force     baixa de novo mesmo se ja existir
param(
    [switch]$Force
)

. (Join-Path $PSScriptRoot 'common.ps1')

$url  = 'https://github.com/BtbN/FFmpeg-Builds/releases/download/latest/ffmpeg-master-latest-win64-lgpl-shared.zip'
$base = Join-Path $script:G3WorkDir 'ffmpeg'
$zip  = Join-Path $base 'ffmpeg-lgpl-shared.zip'
$hdr  = Get-ChildItem -Path $base -Recurse -Filter 'avcodec.h' -ErrorAction SilentlyContinue |
        Where-Object { $_.Directory.Name -eq 'libavcodec' } | Select-Object -First 1

if ($Force -or -not $hdr) {
    Write-Step 'Baixando FFmpeg LGPL shared (win64)'
    New-Item -ItemType Directory -Force $base | Out-Null
    if ($Force -or -not (Test-Path $zip)) {
        try {
            [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
            Invoke-WebRequest -Uri $url -OutFile $zip -UseBasicParsing
        } catch {
            Fail "Falha no download do FFmpeg: $($_.Exception.Message)"
        }
    }
    $hash = (Get-FileHash $zip -Algorithm SHA256).Hash
    Write-Ok "FFmpeg SHA-256: $hash"
    Expand-Archive -Path $zip -DestinationPath $base -Force
    Remove-Item $zip -Force -ErrorAction SilentlyContinue
    $hdr = Get-ChildItem -Path $base -Recurse -Filter 'avcodec.h' -ErrorAction SilentlyContinue |
           Where-Object { $_.Directory.Name -eq 'libavcodec' } | Select-Object -First 1
}
if (-not $hdr) { Fail "FFmpeg extraido sem include\libavcodec\avcodec.h em $base" }

$inc = Split-Path -Parent $hdr.Directory.FullName
$bin = Join-Path (Split-Path -Parent $inc) 'bin'
Write-Ok "FFmpeg pronto em $(Split-Path -Parent $inc)"
Write-Ok "  headers: $inc"
Write-Ok "  DLLs:    $bin"
Write-Ok 'Proximo passo: powershell -ExecutionPolicy Bypass -File scripts\build-runtime.ps1'
