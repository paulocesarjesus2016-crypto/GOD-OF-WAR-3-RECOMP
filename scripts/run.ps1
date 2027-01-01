# Abre o launcher (padrao) ou roda o runtime direto no console.
#
#   powershell -ExecutionPolicy Bypass -File scripts\run.ps1
#   ... -Runtime -Elf game\PS3_GAME\USRDIR\EBOOT.ELF -Width 1920 -Height 1080
param(
    [switch]$Runtime,
    [string]$Elf = '',
    [string]$VfsRoot = '',
    [int]$Width = 1280,
    [int]$Height = 720
)

. (Join-Path $PSScriptRoot 'common.ps1')

if (-not $Runtime) {
    if (-not (Test-Path $script:G3LauncherExe)) {
        Fail "Launcher nao compilado: $($script:G3LauncherExe). Rode scripts\build-launcher.ps1"
    }
    Start-Process -FilePath $script:G3LauncherExe -WorkingDirectory (Split-Path -Parent $script:G3LauncherExe)
    exit 0
}

if (-not (Test-Path $script:G3RuntimeExe)) { Fail "Runtime nao compilado: $($script:G3RuntimeExe). Rode scripts\build-runtime.ps1" }
if (-not $Elf) {
    $Elf = Join-Path $script:G3GameDir 'PS3_GAME\USRDIR\EBOOT.ELF'
    if (-not (Test-Path $Elf)) { Fail 'Passe -Elf <EBOOT.ELF> (ou copie o jogo para game\PS3_GAME\USRDIR\EBOOT.ELF).' }
}
if (-not (Test-Path $Elf)) { Fail "EBOOT.ELF nao encontrado: $Elf" }
if (-not $VfsRoot) { $VfsRoot = Split-Path -Parent (Split-Path -Parent (Split-Path -Parent (Resolve-Path $Elf).Path)) }

$env:GOW3_WIDTH = "$Width"
$env:GOW3_HEIGHT = "$Height"
$env:PS3_TITLE = 'God of War III'
Write-Step "Runtime: $Elf  (VFS: $VfsRoot, ${Width}x${Height})"
& $script:G3RuntimeExe (Resolve-Path $Elf).Path $VfsRoot
exit $LASTEXITCODE
