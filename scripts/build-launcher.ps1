# Compila o launcher nativo em C++ (Win32 + GDI+): build\launcher\Gow3Launcher.exe
#
#   powershell -ExecutionPolicy Bypass -File scripts\build-launcher.ps1
#   ... -Clean     apaga a pasta de objetos antes
param([switch]$Clean)

. (Join-Path $PSScriptRoot 'common.ps1')

$srcDir = Join-Path $script:G3Root 'launcher\src'
$outDir = $script:G3LauncherBuildDir
$objDir = Join-Path $outDir 'obj'
$outExe = $script:G3LauncherExe

$sources = @(Get-ChildItem $srcDir -Filter '*.cpp' -File -ErrorAction SilentlyContinue | ForEach-Object { $_.FullName })
if ($sources.Count -eq 0) { Fail "Nenhum .cpp em $srcDir" }

$clang = Find-ClangCl
if (-not $clang) { Fail 'clang-cl nao encontrado. Defina GOW3_CLANG_CL / PORT_LLVM ou instale o LLVM.' }
$msvcEnv = Find-MsvcEnv
if (-not $msvcEnv) { Fail 'Ambiente MSVC nao encontrado (Visual Studio Build Tools com C++ ou PORT_MSVC com env.bat).' }

if ($Clean -and (Test-Path $outDir)) { Remove-Item $outDir -Recurse -Force }
New-Item -ItemType Directory -Force $objDir, $script:G3LogsDir | Out-Null

$libs = 'user32.lib gdi32.lib gdiplus.lib shell32.lib ole32.lib oleaut32.lib comdlg32.lib advapi32.lib comctl32.lib shlwapi.lib dwmapi.lib uuid.lib bcrypt.lib winmm.lib'

# Recursos embutidos no EXE: RCDATA 101 = launcher\assets\music.mp3,
# RCDATA 102 = launcher\assets\hero.jpg, RCDATA 103 = scripts\update.ps1.
$resLines = @()
foreach ($pair in @(
        @{ Id = 101; Path = (Join-Path $script:G3Root 'launcher\assets\music.mp3'); What = 'audio' },
        @{ Id = 102; Path = (Join-Path $script:G3Root 'launcher\assets\hero.jpg'); What = 'arte de fundo' },
        @{ Id = 103; Path = (Join-Path $script:G3Root 'scripts\update.ps1'); What = 'atualizador' })) {
    $p = $pair.Path
    if (Test-Path $p) {
        $esc = (Resolve-Path $p).Path.Replace('\', '\\')
        $resLines += ("{0} RCDATA `"{1}`"" -f $pair.Id, $esc)
    } else {
        Write-Warn ("{0} ausente: compilando sem {1} embutido" -f $p, $pair.What)
    }
}
$resArg = ''
if ($resLines.Count -gt 0) {
    $rcExe = Join-Path (Split-Path -Parent $clang) 'llvm-rc.exe'
    if (-not (Test-Path $rcExe)) {
        $rcFound = Get-Command llvm-rc -ErrorAction SilentlyContinue
        if ($rcFound) { $rcExe = $rcFound.Source }
    }
    if (-not $rcExe -or -not (Test-Path $rcExe)) { Fail 'llvm-rc nao encontrado (necessario para embutir music.mp3, hero.jpg e update.ps1)' }
    $rcFile = Join-Path $objDir 'launcher_res.rc'
    $resFile = Join-Path $objDir 'launcher_res.res'
    [IO.File]::WriteAllText($rcFile, (($resLines -join "`r`n") + "`r`n"), [Text.Encoding]::ASCII)
    & $rcExe /nologo /FO $resFile $rcFile
    if ($LASTEXITCODE -ne 0 -or -not (Test-Path $resFile)) { Fail "llvm-rc falhou ao gerar $resFile (codigo $LASTEXITCODE)" }
    $resArg = " `"$resFile`""
}

$srcArgs = ($sources | ForEach-Object { "`"$_`"" }) -join ' '
$compile = "`"$clang`" /nologo /std:c++20 /EHsc /O2 /MD /utf-8 /DUNICODE /D_UNICODE /DWIN32_LEAN_AND_MEAN /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS /W3 /Fe:`"$outExe`" /Fo:`"$objDir\\`" $srcArgs /link /SUBSYSTEM:WINDOWS /ENTRY:wWinMainCRTStartup $libs$resArg"

$cmdLines = @(
    '@echo off',
    "call `"$msvcEnv`" >nul",
    'if errorlevel 1 exit /b 1',
    "set `"PATH=$(Split-Path -Parent $clang);%PATH%`"",
    $compile
)
$cmdFile = Join-Path $script:G3LogsDir 'build-launcher.cmd'
[IO.File]::WriteAllText($cmdFile, ($cmdLines -join "`r`n") + "`r`n", [Text.Encoding]::ASCII)

$log = Join-Path $script:G3LogsDir 'build-launcher.log'
Write-Step "Compilando launcher ($($sources.Count) fontes)"
$sw = [Diagnostics.Stopwatch]::StartNew()
$code = Invoke-CmdFile -CmdFile $cmdFile -LogPath $log
$sw.Stop()
if ($code -ne 0) { Fail "Build do launcher falhou (codigo $code). Log: $log" }
if (-not (Test-Path $outExe)) { Fail "Compilador terminou mas $outExe nao existe." }
# arte de fundo (hero.jpg) ao lado do EXE, para a pasta build\launcher ficar autocontida
$assetsDir = Join-Path $script:G3Root 'launcher\assets'
if (Test-Path $assetsDir) {
    $dstAssets = Join-Path $outDir 'assets'
    New-Item -ItemType Directory -Force $dstAssets | Out-Null
    # so as imagens de fundo; o audio de fundo ja vai embutido no EXE
    foreach ($pat in @('hero.*', 'kratos.*', 'background.*')) {
        Copy-Item (Join-Path $assetsDir $pat) $dstAssets -Force -ErrorAction SilentlyContinue
    }
}
Write-Host ''
Write-Ok ("Launcher compilado em {0:mm\:ss}: {1} ({2:N0} KB)" -f $sw.Elapsed, $outExe, ((Get-Item $outExe).Length / 1KB))
