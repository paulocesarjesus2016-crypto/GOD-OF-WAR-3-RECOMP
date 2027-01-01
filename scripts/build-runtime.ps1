# Compila o runtime nativo (build\runtime\Gow3Recomp.exe) com clang-cl + Ninja.
# O codigo lifted precisa existir em work\recomp (rode scripts\lift.ps1 antes).
#
#   powershell -ExecutionPolicy Bypass -File scripts\build-runtime.ps1
#   ... -Jobs 2           paralelismo do ninja (padrao: RAM livre / 3 GB, 1..6)
#   ... -NoSpu            configura com PORT_ENABLE_SPU=OFF
#   ... -Clean            apaga build\runtime antes de configurar
#   ... -BuildDir build\runtime-teste -RecompDir work\recomp
param(
    [string]$BuildDir = '',
    [string]$RecompDir = '',
    [string]$SpuDir = '',
    [ValidateSet('Release', 'RelWithDebInfo', 'Debug')][string]$Config = 'Release',
    [int]$Jobs = 0,
    [switch]$NoSpu,
    [switch]$Clean
)

. (Join-Path $PSScriptRoot 'common.ps1')

Test-Sdk
& (Join-Path $PSScriptRoot 'apply-sdk-patches.ps1')
if (-not $BuildDir)  { $BuildDir  = $script:G3RuntimeBuildDir }
if (-not $RecompDir) { $RecompDir = $script:G3RecompDir }
if (-not $SpuDir)    { $SpuDir    = $script:G3SpuLiftedDir }
if (-not [IO.Path]::IsPathRooted($BuildDir))  { $BuildDir  = Join-Path $script:G3Root $BuildDir }
if (-not [IO.Path]::IsPathRooted($RecompDir)) { $RecompDir = Join-Path $script:G3Root $RecompDir }
if (-not [IO.Path]::IsPathRooted($SpuDir))    { $SpuDir    = Join-Path $script:G3Root $SpuDir }

if (-not (Test-Path (Join-Path $RecompDir 'ppu_recomp.h'))) {
    Fail "Nao ha ppu_recomp.h em $RecompDir. Rode primeiro: powershell -ExecutionPolicy Bypass -File scripts\lift.ps1"
}

$clang = Find-ClangCl
if (-not $clang) {
    Fail 'clang-cl nao encontrado. Instale o LLVM (https://github.com/llvm/llvm-project/releases) ou defina GOW3_CLANG_CL / PORT_LLVM.'
}
$msvcEnv = Find-MsvcEnv
if (-not $msvcEnv) {
    Fail 'Ambiente MSVC (headers/libs C++) nao encontrado. Instale o Visual Studio Build Tools com "Desenvolvimento para desktop com C++" ou aponte PORT_MSVC para uma pasta com env.bat.'
}
$cmake = Find-BuildTool 'cmake' @('C:\Program Files\CMake\bin\cmake.exe', 'C:\mingw64\mingw64\bin\cmake.exe')
if (-not $cmake) { Fail 'cmake nao encontrado no PATH.' }
$ninja = Find-BuildTool 'ninja' @('C:\mingw64\mingw64\bin\ninja.exe', (Join-Path $env:LOCALAPPDATA 'AllStarsPort\Ninja\ninja.exe'), 'C:\Program Files\CMake\bin\ninja.exe')
if (-not $ninja) { Fail 'ninja nao encontrado no PATH.' }
$python = Resolve-Python

if ($Clean -and (Test-Path $BuildDir)) { Remove-Item $BuildDir -Recurse -Force }
New-Item -ItemType Directory -Force $BuildDir, $script:G3LogsDir | Out-Null

if ($Jobs -le 0) {
    $free = Get-FreeRamGB
    $cores = [Environment]::ProcessorCount
    $Jobs = [Math]::Max(1, [Math]::Min($cores, [int]($free / 3)))
    if ($Jobs -gt 6) { $Jobs = 6 }
    if ($free -lt 4) { $Jobs = 1 }
}

$spuOn = if ($NoSpu) { 'OFF' } else { 'ON' }
$clangDir = Split-Path -Parent $clang
$ninjaDir = Split-Path -Parent $ninja

# FFmpeg LGPL shared (work\ffmpeg, via scripts\fetch-ffmpeg.ps1): headers ->
# PS3RECOMP_FFMPEG_RUNTIME=ON; DLLs copiadas para o lado do exe no fim.
$ffInc = ''
$ffBin = ''
$ffRoot = Join-Path $script:G3WorkDir 'ffmpeg'
if (Test-Path $ffRoot) {
    $hdr = Get-ChildItem -Path $ffRoot -Recurse -Filter 'avcodec.h' -ErrorAction SilentlyContinue |
           Where-Object { $_.Directory.Name -eq 'libavcodec' } | Select-Object -First 1
    if ($hdr) {
        $ffInc = Split-Path -Parent $hdr.Directory.FullName
        $ffBin = Join-Path (Split-Path -Parent $ffInc) 'bin'
    }
}
if ($ffInc) { $ffOn = 'ON' } else { $ffOn = 'OFF' }

Write-Step "Runtime: $($script:G3Root)\runtime"
Write-Ok "clang-cl: $clang"
Write-Ok "MSVC env: $msvcEnv"
Write-Ok "lift:     $RecompDir"
Write-Ok "SPU:      $SpuDir (PORT_ENABLE_SPU=$spuOn)"
Write-Ok "jobs:     $Jobs"
if ($ffInc) { Write-Ok "FFmpeg:   $ffInc" } else { Write-Ok 'FFmpeg:   ausente (rode scripts\fetch-ffmpeg.ps1 para video real)' }

$quotedCmakeArgs = @(
    "-S `"$($script:G3Root)\runtime`"",
    "-B `"$BuildDir`"",
    '-G Ninja',
    "-DCMAKE_BUILD_TYPE=$Config",
    "-DCMAKE_C_COMPILER=`"$clang`"",
    "-DCMAKE_CXX_COMPILER=`"$clang`"",
    "-DCMAKE_MAKE_PROGRAM=`"$ninja`"",
    "-DPS3RECOMP_DIR=`"$($script:G3SdkDir)`"",
    "-DRECOMP_DIR=`"$RecompDir`"",
    "-DSPU_DIR=`"$SpuDir`"",
    "-DPORT_ENABLE_SPU=$spuOn",
    "-DPS3RECOMP_FFMPEG_RUNTIME=$ffOn"
)
if ($ffInc) { $quotedCmakeArgs += "-DPS3RECOMP_FFMPEG_INCLUDE_DIR=`"$ffInc`"" }
$quotedCmakeArgs += "-DPython3_EXECUTABLE=`"$python`""
$quotedCmakeArgs = $quotedCmakeArgs -join ' '

$cmdLines = @(
    '@echo off',
    "call `"$msvcEnv`" >nul",
    'if errorlevel 1 exit /b 1',
    "set `"PATH=$clangDir;$ninjaDir;%PATH%`"",
    "`"$cmake`" $quotedCmakeArgs",
    'if errorlevel 1 exit /b 1',
    "`"$cmake`" --build `"$BuildDir`" --parallel $Jobs"
)
$cmdFile = Join-Path $script:G3LogsDir 'build-runtime.cmd'
[IO.File]::WriteAllText($cmdFile, ($cmdLines -join "`r`n") + "`r`n", [Text.Encoding]::ASCII)

$log = Join-Path $script:G3LogsDir 'build-runtime.log'
$sw = [Diagnostics.Stopwatch]::StartNew()
Write-Step "Compilando (log: $log)"
$code = Invoke-CmdFile -CmdFile $cmdFile -LogPath $log
$sw.Stop()

if ($code -ne 0) { Fail "Build do runtime falhou (codigo $code). Log: $log" }
$exe = Join-Path $BuildDir 'Gow3Recomp.exe'
if (-not (Test-Path $exe)) { Fail "Ninja terminou mas $exe nao existe." }
if ($ffBin -and (Test-Path $ffBin)) {
    $copied = 0
    foreach ($pat in 'avcodec-*.dll', 'avutil-*.dll', 'swresample-*.dll') {
        Get-ChildItem -Path $ffBin -Filter $pat -ErrorAction SilentlyContinue | ForEach-Object {
            Copy-Item $_.FullName -Destination $BuildDir -Force
            $copied++
        }
    }
    if ($copied -ge 3) { Write-Ok "FFmpeg: $copied DLLs copiadas para $BuildDir" }
    else { Write-Host 'AVISO: DLLs do FFmpeg nao foram todas encontradas em' $ffBin }
}
Write-Host ''
Write-Ok ("Runtime compilado em {0:mm\:ss}: {1} ({2:N1} MB)" -f $sw.Elapsed, $exe, ((Get-Item $exe).Length / 1MB))
