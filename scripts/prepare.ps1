# Lift (se ainda nao existe, ou com -Relift) + compilacao do runtime.
# E o "Preparar tudo" do launcher e a primeira metade do build-all.ps1.
# Nao recompila o launcher (o launcher pode estar em execucao).
#
#   powershell -ExecutionPolicy Bypass -File scripts\prepare.ps1
#   ... -Elf "D:\dump\PS3_GAME\USRDIR\EBOOT.ELF" -Relift -NoSpu -Jobs 4
param(
    [string]$Elf = '',
    [switch]$Relift,
    [switch]$NoSpu,
    [int]$Jobs = 0
)

. (Join-Path $PSScriptRoot 'common.ps1')

$haveLift = Test-Path (Join-Path $script:G3RecompDir 'ppu_recomp.h')
if ($Relift -or -not $haveLift) {
    $liftArgs = @{ }
    if ($Elf) { $liftArgs.Elf = $Elf }
    if ($NoSpu) { $liftArgs.NoSpu = $true }
    & (Join-Path $PSScriptRoot 'lift.ps1') @liftArgs
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
} else {
    Write-Ok 'Lift ja existente em work\recomp (use -Relift para refazer).'
}

$runtimeArgs = @{ }
if ($Jobs -gt 0) { $runtimeArgs.Jobs = $Jobs }
if ($NoSpu) { $runtimeArgs.NoSpu = $true }
& (Join-Path $PSScriptRoot 'build-runtime.ps1') @runtimeArgs
exit $LASTEXITCODE
