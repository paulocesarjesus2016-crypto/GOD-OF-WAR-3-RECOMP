# Lift estatico do God of War III (PS3): EBOOT.ELF -> C++ (work\recomp) + SPU (work\spu).
#
#   powershell -ExecutionPolicy Bypass -File scripts\lift.ps1
#   ... -Elf "D:\dump\data\EBOOT.ELF"   (layout legado PS3_GAME\USRDIR tambem e aceito)
#   ... -GameDir "D:\dump"        pasta do jogo (com data\ ou PS3_GAME\USRDIR)
#   ... -ChunkLines 150000        tamanho maximo dos arquivos PPU gerados
#   ... -Jobs 4                   processos do ppu_lifter (padrao: nucleos)
#   ... -NoSpu                    nao extrai/lifta imagens SPU
#   ... -FunctionsJson lista.json usa uma lista de funcoes curada (start/end/toc)
#                                 em vez da lista automatica do ppu_loader
param(
    [string]$Elf = '',
    [string]$GameDir = '',
    [string]$FunctionsJson = '',
    [int]$ChunkLines = 150000,
    [int]$Jobs = 0,
    [switch]$NoSpu
)

. (Join-Path $PSScriptRoot 'common.ps1')

if ($ChunkLines -lt 10000) { Fail '-ChunkLines deve ser >= 10000.' }
Test-Sdk
$python = Resolve-Python
$ErrorActionPreference = 'Continue'
& $python -c "import capstone, construct, tabulate, tqdm, Crypto" 2>$null
$depsCode = $LASTEXITCODE
$ErrorActionPreference = 'Stop'
if ($depsCode -ne 0) { Fail 'Dependencias Python faltando. Rode: powershell -ExecutionPolicy Bypass -File scripts\setup.ps1' }

New-Item -ItemType Directory -Force $script:G3LogsDir, $script:G3RecompDir | Out-Null
$metaDir   = Join-Path $script:G3WorkDir 'meta'
$imagesDir = Join-Path $script:G3WorkDir 'spu\images'
$outDir    = $script:G3RecompDir
$spuDir    = $script:G3SpuLiftedDir
New-Item -ItemType Directory -Force $metaDir | Out-Null

function Resolve-GameElf {
    param([string]$ExplicitElf, [string]$GameDirParam)

    if ($ExplicitElf) {
        if (-not (Test-Path $ExplicitElf)) { Fail "ELF nao encontrado: $ExplicitElf" }
        return (Resolve-Path $ExplicitElf).Path
    }

    $roots = @()
    if ($GameDirParam) {
        if (-not (Test-Path $GameDirParam)) { Fail "Pasta do jogo nao encontrada: $GameDirParam" }
        $roots += (Resolve-Path $GameDirParam).Path
    }
    $roots += $script:G3GameDir
    foreach ($ini in @((Join-Path $script:G3LauncherBuildDir 'launcher.ini'), (Join-Path $script:G3Root 'launcher.ini'))) {
        if (Test-Path $ini) {
            $m = Select-String -Path $ini -Pattern '^game_dir=(.*)$' -ErrorAction SilentlyContinue | Select-Object -First 1
            if ($m) {
                $g = $m.Matches[0].Groups[1].Value.Trim()
                if ($g -and (Test-Path $g)) { $roots += $g }
            }
        }
    }

    $elfs = @()
    $bins = @()
    foreach ($r in ($roots | Select-Object -Unique)) {
        if (-not (Test-Path $r)) { continue }
        $direct = @(
            (Join-Path $r 'data\EBOOT.ELF'), (Join-Path $r 'data\EBOOT.BIN'),
            (Join-Path $r 'EBOOT.ELF'), (Join-Path $r 'EBOOT.BIN'),
            (Join-Path $r 'USRDIR\EBOOT.ELF'), (Join-Path $r 'USRDIR\EBOOT.BIN'),
            (Join-Path $r 'PS3_GAME\USRDIR\EBOOT.ELF'), (Join-Path $r 'PS3_GAME\USRDIR\EBOOT.BIN')
        )
        foreach ($d in $direct) {
            if (Test-Path $d -PathType Leaf) {
                if ($d -match '\.ELF$') { $elfs += (Resolve-Path $d).Path } else { $bins += (Resolve-Path $d).Path }
            }
        }
        if ($elfs.Count -gt 0) { break }
        Get-ChildItem -Path $r -Recurse -Depth 4 -File -ErrorAction SilentlyContinue -Include 'EBOOT.ELF', 'EBOOT.BIN', 'eboot.elf', 'eboot.bin' | ForEach-Object {
            if ($_.Extension -ieq '.elf') { $elfs += $_.FullName } else { $bins += $_.FullName }
        }
    }
    $elfs = @($elfs | Sort-Object -Unique)
    $bins = @($bins | Sort-Object -Unique)

    if ($elfs.Count -gt 0) { return $elfs[0] }
    if ($bins.Count -gt 0) {
        Fail ("So achei EBOOT.BIN criptografado em: {0}`n      Decripte para EBOOT.ELF ao lado do BIN: powershell -File scripts\decrypt-eboot.ps1 -Keys <arquivo_de_chaves>`n      (ou copie o EBOOT.ELF que o RPCS3 extraiu para game\data\)." -f $bins[0])
    }
    Fail 'Nao achei EBOOT.ELF. Copie o jogo para game\data\ (game\data\EBOOT.ELF + arquivos) ou passe -Elf <caminho>.'
}

$elfPath = Resolve-GameElf -ExplicitElf $Elf -GameDirParam $GameDir

# --- Sanity check do binario: ELF64 big-endian PowerPC64 (PS3 PPU) ----------
$fs = [IO.File]::OpenRead($elfPath)
try {
    $hdr = New-Object byte[] 20
    [void]$fs.Read($hdr, 0, 20)
} finally { $fs.Close() }
if ($hdr[0] -eq 0x53 -and $hdr[1] -eq 0x43 -and $hdr[2] -eq 0x45) {
    Fail "$elfPath e um SELF (SCE) criptografado, nao um ELF. Rode scripts\decrypt-eboot.ps1 ou copie o EBOOT.ELF extraido pelo RPCS3."
}
if (-not ($hdr[0] -eq 0x7F -and $hdr[1] -eq 0x45 -and $hdr[2] -eq 0x4C -and $hdr[3] -eq 0x46)) {
    Fail "$elfPath nao comeca com assinatura ELF."
}
if ($hdr[4] -ne 2 -or $hdr[5] -ne 2 -or $hdr[18] -ne 0 -or $hdr[19] -ne 0x15) {
    Fail "$elfPath nao e um ELF64 big-endian PowerPC64 (e_machine 21) do PPU do PS3."
}

$sw = [Diagnostics.Stopwatch]::StartNew()
$elfHash = (Get-FileHash $elfPath -Algorithm SHA256).Hash.ToLowerInvariant()
Write-Step "ELF: $elfPath"
Write-Ok "SHA-256: $elfHash"

# Hash PPU no formato do RPCS3 (identifica a versao do EBOOT para os patches
# de instrucao verificados em scripts\patches\ppu-insn-patches-*.json).
$ppuHashRaw = & $python (Join-Path $PSScriptRoot 'ppu_hash.py') $elfPath 2>$null
if ($LASTEXITCODE -ne 0) { Fail "Nao foi possivel calcular o hash PPU de $elfPath." }
$ppuHash = ("$ppuHashRaw" | Select-Object -Last 1).Trim().ToLowerInvariant()
if ($ppuHash -notmatch '^[0-9a-f]{40}$') { Fail "Hash PPU invalido: '$ppuHash'." }
Write-Ok "PPU hash: $ppuHash"

# Versoes com lista de patches verificada (bytes originais conferidos no ELF).
$knownPatchSets = @{
    '19724fde16a5b111b7b4d2a065f5dccaf8e01962' = 'ppu-insn-patches-1.03.json'
}
$insnPatchFile = ''
$patchCount = 0
if ($knownPatchSets.ContainsKey($ppuHash)) {
    $insnPatchFile = Join-Path $PSScriptRoot ('patches\' + $knownPatchSets[$ppuHash])
    if (-not (Test-Path $insnPatchFile)) { Fail "Lista de patches nao encontrada: $insnPatchFile" }
    $patchCount = 1
    Write-Ok "Patches de instrucao: $($knownPatchSets[$ppuHash])"
} else {
    Write-Warn "PPU hash sem patches verificados; lift sera gerado sem patches (DoF/MLAA/Motion Blur)."
}

function Invoke-Py {
    param([string]$Title, [string[]]$Arguments, [string]$LogName)
    Write-Step $Title
    $log = Join-Path $script:G3LogsDir $LogName
    # Windows PowerShell 5.1 turns native stderr redirected through 2>&1 into
    # error records; with ErrorActionPreference=Stop that would kill the script
    # before we can print the real message and check $LASTEXITCODE. Keep it
    # non-terminating for the duration of the tool call only.
    $prev = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'
    try {
        & $python @Arguments 2>&1 | ForEach-Object { "$_" } | Tee-Object -FilePath $log | ForEach-Object { Write-Host "    $_" }
        $code = $LASTEXITCODE
    } finally {
        $ErrorActionPreference = $prev
    }
    if ($code -ne 0) { Fail "$Title falhou (codigo $code). Log: $log" }
}

# --- 1. ppu_loader: OPD/functions, imports, imagem ---------------------------
$loaderArgs = @((Join-Path $script:G3ToolsDir 'ppu_loader.py'), $elfPath, '-o', $metaDir)
Invoke-Py -Title 'ppu_loader (funcoes, imports, TOC)' -Arguments $loaderArgs -LogName 'lift-loader.log'

$stem = [IO.Path]::GetFileNameWithoutExtension($elfPath)
$funcsJson   = Join-Path $metaDir "$stem.functions.json"
$importsJson = Join-Path $metaDir "$stem.imports.json"
if (-not (Test-Path $importsJson)) { $importsJson = (Get-ChildItem $metaDir -Filter '*.imports.json' | Sort-Object LastWriteTime -Descending | Select-Object -First 1).FullName }
if (-not $importsJson -or -not (Test-Path $importsJson)) { Fail 'ppu_loader nao gerou *.imports.json.' }
if ($FunctionsJson) {
    if (-not (Test-Path $FunctionsJson)) { Fail "Lista de funcoes nao encontrada: $FunctionsJson" }
    $funcsJson = (Resolve-Path $FunctionsJson).Path
} elseif (-not (Test-Path $funcsJson)) {
    $funcsJson = (Get-ChildItem $metaDir -Filter '*.functions.json' | Sort-Object LastWriteTime -Descending | Select-Object -First 1).FullName
}
if (-not $funcsJson -or -not (Test-Path $funcsJson)) { Fail 'ppu_loader nao gerou *.functions.json.' }
Write-Ok "funcoes: $(Split-Path -Leaf $funcsJson)  imports: $(Split-Path -Leaf $importsJson)"

# --- 2. ppu_lifter: codigo PPU -> C++ ---------------------------------------
Get-ChildItem $outDir -File -ErrorAction SilentlyContinue | Remove-Item -Force
$lifterArgs = @(
    (Join-Path $script:G3ToolsDir 'ppu_lifter.py'), $elfPath,
    '--functions', $funcsJson, '--hle-stubs', $importsJson,
    '--chunk-lines', "$ChunkLines", '-o', $outDir
)
if ($Jobs -gt 0) { $lifterArgs += @('--jobs', "$Jobs") }
if ($insnPatchFile) { $lifterArgs += @('--insn-patches', $insnPatchFile) }
Invoke-Py -Title 'ppu_lifter (PowerPC -> C++)' -Arguments $lifterArgs -LogName 'lift-ppu.log'
if (-not (Test-Path (Join-Path $outDir 'ppu_recomp.h'))) { Fail 'ppu_lifter nao gerou work\recomp\ppu_recomp.h.' }

# --- 3. Tabela NID -> handler HLE -------------------------------------------
$nidArgs = @((Join-Path $script:G3ToolsDir 'gen_hle_nids.py'), '--all', '--out', (Join-Path $outDir 'ppu_hle_nids.cpp'))
Invoke-Py -Title 'gen_hle_nids (tabela HLE)' -Arguments $nidArgs -LogName 'lift-hle-nids.log'

# --- 4. SPU: extrai ELFs embutidos e lifta --------------------------------
$spuCount = 0
if (-not $NoSpu) {
    if (Test-Path $imagesDir) { Remove-Item $imagesDir -Recurse -Force }
    New-Item -ItemType Directory -Force $imagesDir | Out-Null
    $extractArgs = @((Join-Path $script:G3ToolsDir 'extract_spu_images.py'), $elfPath, '-o', $imagesDir)
    Invoke-Py -Title 'extract_spu_images (ELF SPU embutidos)' -Arguments $extractArgs -LogName 'lift-spu-extract.log'
    $spuCount = @(Get-ChildItem $imagesDir -Filter '*.elf' -File -ErrorAction SilentlyContinue).Count
    if ($spuCount -gt 0) {
        if (Test-Path $spuDir) { Remove-Item $spuDir -Recurse -Force }
        New-Item -ItemType Directory -Force $spuDir | Out-Null
        $spuArgs = @(
            (Join-Path $script:G3ToolsDir 'build_spu_workloads.py'),
            '--images', $imagesDir, '--lifted', $spuDir,
            '--out', (Join-Path $spuDir 'spu_workloads.c'), '--constructor'
        )
        Invoke-Py -Title "build_spu_workloads ($spuCount imagens SPU -> C)" -Arguments $spuArgs -LogName 'lift-spu.log'
        $extraArgs = @(
            (Join-Path $PSScriptRoot 'gow3_spu_extra.py'),
            '--elf', $elfPath,
            '--spu', (Join-Path $script:G3WorkDir 'spu'),
            '--tools', $script:G3ToolsDir
        )
        Invoke-Py -Title 'gow3_spu_extra (WwsJob PM, template, 20 modulos brutos)' -Arguments $extraArgs -LogName 'lift-spu-extra.log'
    } else {
        Write-Warn 'Nenhum ELF SPU embutido no EBOOT.ELF; o runtime vai usar o interpretador SPU.'
    }
} else {
    Write-Warn 'Lift de SPU pulado (-NoSpu); contando as imagens SPU ja extraidas.'
    $spuCount = @(Get-ChildItem $imagesDir -Filter '*.elf' -File -ErrorAction SilentlyContinue).Count
}

# --- 5. Estado para o launcher ---------------------------------------------
$sw.Stop()
$chunkCount = @(Get-ChildItem $outDir -Filter 'ppu_recomp_*.cpp' -File -ErrorAction SilentlyContinue).Count
$relElf = $elfPath
if ($relElf.StartsWith($script:G3Root, [StringComparison]::OrdinalIgnoreCase)) {
    $relElf = $relElf.Substring($script:G3Root.Length).TrimStart('\')
}
$state = @(
    'version=1'
    ("finished_utc={0}" -f [DateTime]::UtcNow.ToString('yyyy-MM-ddTHH:mm:ssZ'))
    ("elf={0}" -f $relElf)
    ("elf_sha256={0}" -f $elfHash)
    ("ppu_hash={0}" -f $ppuHash)
    ("patches={0}" -f $patchCount)
    ("ppu_chunks={0}" -f $chunkCount)
    ("spu_images={0}" -f $spuCount)
    ("chunk_lines={0}" -f $ChunkLines)
    ("elapsed_seconds={0}" -f [int]$sw.Elapsed.TotalSeconds)
) -join "`r`n"
Write-TextFile -Path (Join-Path $script:G3WorkDir 'lift-state.ini') -Text ($state + "`r`n")

Write-Host ''
Write-Ok ("Lift concluido em {0:mm\:ss}: {1} arquivos PPU, {2} imagens SPU." -f $sw.Elapsed, $chunkCount, $spuCount)
Write-Ok 'Proximo passo: powershell -ExecutionPolicy Bypass -File scripts\build-runtime.ps1'
