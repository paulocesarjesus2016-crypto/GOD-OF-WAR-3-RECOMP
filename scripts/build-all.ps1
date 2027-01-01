# Pipeline completo: (lift se ainda nao existe) -> runtime -> launcher.
#
#   powershell -ExecutionPolicy Bypass -File scripts\build-all.ps1
#   ... -Relift     forca novo lift do EBOOT.ELF
#   ... -SkipLift   pula o lift (prepare.ps1 direto, so runtime)
#   ... -NoSpu      lift sem SPU
#   ... -Jobs N     paralelismo do build do runtime
param(
    [string]$Elf = '',
    [switch]$Relift,
    [switch]$SkipLift,
    [switch]$NoSpu,
    [int]$Jobs = 0
)

. (Join-Path $PSScriptRoot 'common.ps1')

$runtimeArgs = @{ }
if ($Jobs -gt 0) { $runtimeArgs.Jobs = $Jobs }
if ($NoSpu) { $runtimeArgs.NoSpu = $true }

if ($SkipLift) {
    & (Join-Path $PSScriptRoot 'build-runtime.ps1') @runtimeArgs
} else {
    $prepArgs = @{ }
    if ($Elf) { $prepArgs.Elf = $Elf }
    if ($Relift) { $prepArgs.Relift = $true }
    if ($NoSpu) { $prepArgs.NoSpu = $true }
    if ($Jobs -gt 0) { $prepArgs.Jobs = $Jobs }
    & (Join-Path $PSScriptRoot 'prepare.ps1') @prepArgs
}
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

& (Join-Path $PSScriptRoot 'build-launcher.ps1')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host ''
Write-Ok "Pronto. Launcher: $($script:G3LauncherExe)"
Write-Ok "Runtime:  $($script:G3RuntimeExe)"
