# Shared paths and helpers for the gow3-recomp scripts.
# ASCII only on purpose: Windows PowerShell 5.1 reads BOM-less files as ANSI.

$ErrorActionPreference = 'Stop'

# All variables carry a G3 prefix so dot-sourcing this file into a script that
# declares parameters (GameDir, BuildDir, RecompDir, ...) cannot overwrite them.
$script:G3Root             = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$script:G3SdkDir           = Join-Path $script:G3Root 'sdk\ps3recomp'
$script:G3ToolsDir         = Join-Path $script:G3SdkDir 'tools'
$script:G3WorkDir          = Join-Path $script:G3Root 'work'
$script:G3BuildDir         = Join-Path $script:G3Root 'build'
$script:G3LogsDir          = Join-Path $script:G3WorkDir 'logs'
$script:G3GameDir          = Join-Path $script:G3Root 'game'
$script:G3RecompDir        = Join-Path $script:G3WorkDir 'recomp'
$script:G3SpuLiftedDir     = Join-Path $script:G3WorkDir 'spu\lifted'
$script:G3RuntimeBuildDir  = Join-Path $script:G3BuildDir 'runtime'
$script:G3RuntimeExe       = Join-Path $script:G3RuntimeBuildDir 'Gow3Recomp.exe'
$script:G3LauncherBuildDir = Join-Path $script:G3BuildDir 'launcher'
$script:G3LauncherExe      = Join-Path $script:G3LauncherBuildDir 'Gow3Launcher.exe'
$script:G3SdkVersion       = 'v0.20.0'
$script:G3SdkZipSha256     = '143CB6B9FA88C5A0B31A1E097DDBAED68C1607D3D1BF8CE1CA211E1A67260246'

function Write-Step { param([string]$Message) Write-Host "==> $Message" -ForegroundColor Cyan }
function Write-Ok   { param([string]$Message) Write-Host "    $Message" -ForegroundColor Green }
function Write-Warn { param([string]$Message) Write-Host "    AVISO: $Message" -ForegroundColor Yellow }
function Fail       { param([string]$Message) Write-Host "ERRO: $Message" -ForegroundColor Red; exit 1 }

function Resolve-SystemPython {
    $candidates = @()
    $cmd = Get-Command python -ErrorAction SilentlyContinue
    if ($cmd) { $candidates += $cmd.Source }
    $cmd = Get-Command python3 -ErrorAction SilentlyContinue
    if ($cmd) { $candidates += $cmd.Source }
    if ($env:LOCALAPPDATA) {
        $candidates += (Join-Path $env:LOCALAPPDATA 'Programs\Python\Python312\python.exe')
        $candidates += (Join-Path $env:LOCALAPPDATA 'Programs\Python\Python311\python.exe')
        $candidates += (Join-Path $env:LOCALAPPDATA 'Programs\Python\Python310\python.exe')
    }
    $candidates += 'C:\Python312\python.exe'
    $candidates += 'C:\Python311\python.exe'
    foreach ($c in $candidates) {
        if ($c -and (Test-Path $c)) { return $c }
    }
    return $null
}

function Resolve-Python {
    $venv = Join-Path $script:G3Root '.venv\Scripts\python.exe'
    if (Test-Path $venv) { return $venv }
    $sys = Resolve-SystemPython
    if ($sys) { return $sys }
    Fail 'Python 3.10+ nao encontrado. Instale o Python 3 e rode: powershell -File scripts\setup.ps1'
}

function Test-Sdk {
    if (-not (Test-Path (Join-Path $script:G3ToolsDir 'ppu_lifter.py'))) {
        Fail 'SDK ps3recomp ausente em sdk\ps3recomp. Rode: powershell -File scripts\setup.ps1'
    }
}

function Find-ClangCl {
    $candidates = @()
    if ($env:GOW3_CLANG_CL) { $candidates += $env:GOW3_CLANG_CL }
    if ($env:PORT_LLVM)     { $candidates += (Join-Path $env:PORT_LLVM 'bin\clang-cl.exe') }
    if ($env:LOCALAPPDATA) {
        $candidates += (Join-Path $env:LOCALAPPDATA 'AllStarsPort\LLVM\bin\clang-cl.exe')
    }
    $cmd = Get-Command clang-cl -ErrorAction SilentlyContinue
    if ($cmd) { $candidates += $cmd.Source }
    $candidates += 'C:\Program Files\LLVM\bin\clang-cl.exe'
    $candidates += 'C:\Program Files (x86)\LLVM\bin\clang-cl.exe'
    foreach ($c in $candidates) {
        if ($c -and (Test-Path $c)) { return (Resolve-Path $c).Path }
    }
    return $null
}

# Returns the .bat that puts MSVC headers/libs into the environment (portable
# env.bat or a Visual Studio vcvars64.bat). $null when nothing is installed.
function Find-MsvcEnv {
    $candidates = @()
    if ($env:PORT_MSVC) { $candidates += (Join-Path $env:PORT_MSVC 'env.bat') }
    if ($env:LOCALAPPDATA) {
        $candidates += (Join-Path $env:LOCALAPPDATA 'AllStarsPort\MSVC\env.bat')
    }
    foreach ($c in $candidates) {
        if ($c -and (Test-Path $c)) { return (Resolve-Path $c).Path }
    }
    $vswhere = $null
    if (${env:ProgramFiles(x86)}) {
        $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    }
    if ($vswhere -and (Test-Path $vswhere)) {
        $inst = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath 2>$null | Select-Object -First 1
        if ($inst) {
            $vc = Join-Path $inst 'VC\Auxiliary\Build\vcvars64.bat'
            if (Test-Path $vc) { return $vc }
        }
    }
    return $null
}

function Find-BuildTool {
    param([string]$Name, [string[]]$Fallbacks)
    $cmd = Get-Command $Name -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    foreach ($f in $Fallbacks) {
        if ($f -and (Test-Path $f)) { return (Resolve-Path $f).Path }
    }
    return $null
}

function Get-FreeRamGB {
    try {
        $os = Get-CimInstance Win32_OperatingSystem -ErrorAction Stop
        return [math]::Round($os.FreePhysicalMemory / 1MB, 1)
    } catch {
        return 8.0
    }
}

function Write-TextFile {
    param([string]$Path, [string]$Text)
    $dir = Split-Path -Parent $Path
    if ($dir -and -not (Test-Path $dir)) { New-Item -ItemType Directory -Force $dir | Out-Null }
    [IO.File]::WriteAllText($Path, $Text, (New-Object System.Text.UTF8Encoding($false)))
}

# Runs a generated .cmd file (already containing the MSVC env call and the
# compiler command), echoing and logging its combined output, and returns the
# exit code as an int. ErrorActionPreference is relaxed locally because
# Windows PowerShell 5.1 reports redirected native stderr as error records.
function Invoke-CmdFile {
    param([string]$CmdFile, [string]$LogPath)
    $prev = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'
    try {
        $logDir = Split-Path -Parent $LogPath
        if ($logDir -and -not (Test-Path -LiteralPath $logDir)) {
            New-Item -ItemType Directory -Force -Path $logDir | Out-Null
        }
        # Tee-Object does not touch the file when the command prints nothing, so
        # truncate it first to avoid showing a stale log from an earlier build.
        [IO.File]::WriteAllText($LogPath, '')
        & cmd.exe /c "`"$CmdFile`"" 2>&1 |
            ForEach-Object { "$_" } |
            Tee-Object -FilePath $LogPath |
            ForEach-Object { Write-Host "    $_" }
        $code = $LASTEXITCODE
    } finally {
        $ErrorActionPreference = $prev
    }
    return [int]$code
}
