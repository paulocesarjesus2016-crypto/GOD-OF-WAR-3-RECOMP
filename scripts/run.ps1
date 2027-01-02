# Abre o launcher (padrao) ou roda o runtime direto no console.
#
#   powershell -ExecutionPolicy Bypass -File scripts\run.ps1
#   ... -Runtime -Elf game\data\EBOOT.ELF -Width 1920 -Height 1080
#   (layout legado game\PS3_GAME\USRDIR\EBOOT.ELF tambem e aceito)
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
    $pcElf = Join-Path $script:G3GameDir 'data\EBOOT.ELF'
    $legacyElf = Join-Path $script:G3GameDir 'PS3_GAME\USRDIR\EBOOT.ELF'
    if (Test-Path $pcElf) { $Elf = $pcElf }
    elseif (Test-Path $legacyElf) { $Elf = $legacyElf }
    else { Fail 'Passe -Elf <EBOOT.ELF> (ou copie o jogo para game\data\EBOOT.ELF).' }
}
if (-not (Test-Path $Elf)) { Fail "EBOOT.ELF nao encontrado: $Elf" }
if (-not $VfsRoot) {
    $fullElf = (Resolve-Path $Elf).Path
    $exeDir = Split-Path -Parent $fullElf
    if ((Split-Path -Leaf $exeDir) -ieq 'data') { $VfsRoot = Split-Path -Parent $exeDir }
    else { $VfsRoot = Split-Path -Parent (Split-Path -Parent (Split-Path -Parent $fullElf)) }
}

$env:GOW3_WIDTH = "$Width"
$env:GOW3_HEIGHT = "$Height"
$env:PS3_TITLE = 'God of War III'
Write-Step "Runtime: $Elf  (VFS: $VfsRoot, ${Width}x${Height})"
& $script:G3RuntimeExe (Resolve-Path $Elf).Path $VfsRoot
exit $LASTEXITCODE
