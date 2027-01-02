# Aplica os patches do projeto ao SDK ps3recomp v0.20.0 em sdk\ps3recomp.
# O SDK e baixado pristino por setup.ps1; o patch versionado em
# scripts\patches\gow3recomp-v0.20.0.patch traz apenas os fixes do runtime:
#   - escala da saida do guest (1280x720) para a janela do host no backend
#     D3D12, getter da resolucao corrente em cellVideoOut e janela do jogo
#     forcada visivel (ShowWindow/SetForegroundWindow em create_window)
#   - hold do workload RsxSync (wid 11) enquanto as tasks do barrier 0x64A500
#     estao em curso (evita liberar o wait do barrier cedo demais)
#   - helpers de taskset SPU: sinalizar toda task parked no wait object da
#     LFQueue, lembrar o taskset de cada wait object e medir pass em curso
#   - layout PC: fallback de ps3_vfs_ps3game_fallback para <root>/data e
#     PS3_SAVES_ROOT em cellSaveData/sceNpTrophy (<root>/saves + trophies)
#   - resident_code (spu_channels): DMA de dados do proprio modulo SPU sobre
#     o proprio span residente nao invalida o lift da imagem
#   - cache persistente de shaders do backend D3D12 real (rsx_d3d12_backend):
#     blobs DXBC em disco por hash do HLSL, com o mesmo nome V_/P_*.bin que o
#     launcher conta em work\shadercache
#
#   powershell -ExecutionPolicy Bypass -File scripts\apply-sdk-patches.ps1
param()

. (Join-Path $PSScriptRoot 'common.ps1')

$sdkRoot = $script:G3SdkDir
if (-not (Test-Path (Join-Path $sdkRoot 'libs\video\cellVideoOut.c'))) {
    Fail 'SDK nao encontrado em sdk\ps3recomp. Rode scripts\setup.ps1 primeiro.'
}
$patch = Join-Path $PSScriptRoot 'patches\gow3recomp-v0.20.0.patch'
if (-not (Test-Path $patch)) { Fail "Patch nao encontrado: $patch" }

$targets = @(
    'libs\video\cellVideoOut.c',
    'libs\video\rsx_d3d12_backend.c',
    'libs\spurs\cellSpurs.c',
    'runtime\spu\spu_workload.c',
    'runtime\syscalls\sys_fs.c',
    'libs\system\cellSaveData.c',
    'libs\network\sceNpTrophy.c',
    'runtime\spu\spu_channels.c'
)

# O zip do SDK vem com CRLF e o patch usa LF: normaliza os arquivos alvo.
$utf8 = New-Object Text.UTF8Encoding($false)
foreach ($t in $targets) {
    $f = Join-Path $sdkRoot $t
    if (Test-Path $f) {
        $txt = [IO.File]::ReadAllText($f)
        if ($txt.Contains("`r`n")) {
            [IO.File]::WriteAllText($f, $txt.Replace("`r`n", "`n"), $utf8)
        }
    }
}

$git = Get-Command git -ErrorAction SilentlyContinue
if (-not $git) { Fail 'git nao encontrado no PATH (necessario para aplicar o patch do SDK).' }

# git grava o motivo de um --check que falha em stderr; com EAP=Stop o
# PowerShell 5.1 transforma isso em erro terminante antes de testar o
# proximo caminho, entao as chamadas ao git rodam com EAP=Continue.
function Invoke-GitApply {
    param([string[]]$GitArgs)
    $prev = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'
    try {
        & git -c core.autocrlf=false apply -p1 @GitArgs 2>$null | Out-Null
        return $LASTEXITCODE
    } finally {
        $ErrorActionPreference = $prev
    }
}

Push-Location $sdkRoot
try {
    if ((Invoke-GitApply @('-R', '--check', $patch)) -eq 0) {
        Write-Ok 'Patch do SDK ja aplicado'
        return
    }
    if ((Invoke-GitApply @('--check', $patch)) -ne 0) {
        Fail 'Patch do SDK nao aplica. Rode setup.ps1 -Force para baixar o SDK pristino de novo.'
    }
    if ((Invoke-GitApply @($patch)) -ne 0) {
        Fail 'git apply falhou ao aplicar o patch do SDK.'
    }
    Write-Ok 'Patch do SDK aplicado (8 arquivos)'
} finally {
    Pop-Location
}
