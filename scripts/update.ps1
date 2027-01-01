# Self-update helper for the gow3-recomp launcher (ASCII only for PowerShell 5.1).
#
#   -Check     queries the latest GitHub release and writes the result INI
#   -Download  downloads Gow3Launcher.exe + SHA256SUMS.txt and verifies SHA-256
#   -Apply     waits for the launcher to exit, swaps the EXE and restarts it
#
# The launcher embeds this script in the EXE (RCDATA 103), extracts a temporary
# copy per invocation and passes -SelfDelete so the copy removes itself.
param(
    [switch]$Check,
    [switch]$Download,
    [switch]$Apply,
    [switch]$SelfDelete,
    [string]$State = '',
    [string]$OutDir = '',
    [string]$NewExe = '',
    [string]$TargetExe = '',
    [int]$ParentPid = 0,
    [string]$ApiUrl = 'https://api.github.com/repos/paulocesarjesus2016-crypto/GOD-OF-WAR-3-RECOMP/releases/latest',
    [int]$TimeoutSec = 25
)

$ErrorActionPreference = 'Stop'
if ($SelfDelete) { try { Remove-Item -LiteralPath $PSCommandPath -Force -ErrorAction SilentlyContinue } catch {} }

$root = Split-Path -Parent $PSScriptRoot
if (-not $State) { $State = Join-Path $root 'work\update-state.ini' }
if (-not $OutDir) { $OutDir = Join-Path $root 'work\update' }

function Clean([object]$v) {
    if ($null -eq $v) { return '' }
    return (([string]$v) -replace "`r?`n", ' ').Trim()
}
function Write-Ini([string]$Path, [string[]]$Lines) {
    $dir = Split-Path -Parent $Path
    if ($dir -and -not (Test-Path -LiteralPath $dir)) { New-Item -ItemType Directory -Force -Path $dir | Out-Null }
    [IO.File]::WriteAllText($Path, (($Lines -join "`r`n") + "`r`n"), (New-Object System.Text.UTF8Encoding($false)))
}
function Read-Ini([string]$Path) {
    $h = @{}
    if (-not (Test-Path -LiteralPath $Path)) { return $h }
    foreach ($line in [IO.File]::ReadAllLines($Path, [Text.Encoding]::UTF8)) {
        $t = $line.Trim()
        if (-not $t -or $t.StartsWith('#') -or $t.StartsWith(';')) { continue }
        $i = $t.IndexOf('=')
        if ($i -le 0) { continue }
        $h[$t.Substring(0, $i).Trim().ToLowerInvariant()] = $t.Substring($i + 1).Trim()
    }
    return $h
}
function Use-Tls {
    try { [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12 } catch {}
}
$headers = @{
    'User-Agent' = 'gow3-recomp-launcher'
    'Accept' = 'application/vnd.github+json'
    'X-GitHub-Api-Version' = '2022-11-28'
}
$stamp = (Get-Date).ToUniversalTime().ToString('yyyy-MM-ddTHH:mm:ssZ')

if ($Check) {
    Use-Tls
    try {
        $rel = Invoke-RestMethod -Uri $ApiUrl -Headers $headers -TimeoutSec $TimeoutSec
        $tag = Clean $rel.tag_name
        if (-not $tag) { throw 'resposta sem tag_name' }
        $ver = $tag.TrimStart('v', 'V')
        $exeAsset = $null
        $sumsAsset = $null
        foreach ($a in @($rel.assets)) {
            if ($null -eq $a) { continue }
            if ($a.name -ieq 'Gow3Launcher.exe') { $exeAsset = $a }
            elseif ($a.name -ieq 'SHA256SUMS.txt') { $sumsAsset = $a }
        }
        $lines = @(
            'status=ok',
            "tag=$tag",
            "latest=$ver",
            "name=$(Clean $rel.name)",
            "url=$(Clean $rel.html_url)",
            "asset_exe=$(Clean $exeAsset.browser_download_url)",
            "asset_sums=$(Clean $sumsAsset.browser_download_url)",
            "checked_utc=$stamp"
        )
        Write-Ini $State $lines
        exit 0
    } catch {
        $msg = Clean $_.Exception.Message
        if ($msg.Length -gt 300) { $msg = $msg.Substring(0, 300) }
        Write-Ini $State @('status=error', "error=$msg", "checked_utc=$stamp")
        exit 1
    }
}

if ($Download) {
    Use-Tls
    $result = Join-Path $OutDir 'result.ini'
    try {
        $st = Read-Ini $State
        if ($st['status'] -ne 'ok') { throw 'estado da verificacao ausente ou invalido' }
        $urlExe = $st['asset_exe']
        $urlSums = $st['asset_sums']
        if (-not $urlExe) { throw 'release sem asset Gow3Launcher.exe' }
        if (-not $urlSums) { throw 'release sem asset SHA256SUMS.txt' }
        New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
        $exePath = Join-Path $OutDir 'Gow3Launcher.exe'
        $sumsPath = Join-Path $OutDir 'SHA256SUMS.txt'
        Remove-Item -LiteralPath $exePath, $sumsPath, $result -Force -ErrorAction SilentlyContinue
        $dlHeaders = @{ 'User-Agent' = 'gow3-recomp-launcher' }
        Invoke-WebRequest -Uri $urlSums -OutFile $sumsPath -UseBasicParsing -Headers $dlHeaders -TimeoutSec 60
        Invoke-WebRequest -Uri $urlExe -OutFile $exePath -UseBasicParsing -Headers $dlHeaders -TimeoutSec 300
        $want = ''
        foreach ($line in [IO.File]::ReadAllLines($sumsPath)) {
            if ($line -match '^\s*([0-9a-fA-F]{64})\s+\*?Gow3Launcher\.exe\s*$') {
                $want = $Matches[1].ToLowerInvariant()
                break
            }
        }
        if (-not $want) { throw 'SHA256SUMS.txt sem linha para Gow3Launcher.exe' }
        $got = (Get-FileHash -LiteralPath $exePath -Algorithm SHA256).Hash.ToLowerInvariant()
        if ($got -ne $want) { throw "SHA-256 nao confere (esperado $want, obtido $got)" }
        $fs = [IO.File]::OpenRead($exePath)
        try { $b0 = $fs.ReadByte(); $b1 = $fs.ReadByte() } finally { $fs.Close() }
        if ($b0 -ne 0x4D -or $b1 -ne 0x5A) { throw 'arquivo baixado nao e um EXE valido (MZ)' }
        $size = (Get-Item -LiteralPath $exePath).Length
        Write-Ini $result @('status=ok', "exe=$exePath", "sha256=$got", "size=$size")
        exit 0
    } catch {
        $msg = Clean $_.Exception.Message
        if ($msg.Length -gt 300) { $msg = $msg.Substring(0, 300) }
        try { Write-Ini $result @('status=error', "error=$msg") } catch {}
        exit 1
    }
}

if ($Apply) {
    $log = Join-Path $OutDir 'apply.log'
    try {
        if (-not $NewExe -or -not (Test-Path -LiteralPath $NewExe)) { throw 'novo EXE ausente' }
        if (-not $TargetExe) { throw 'EXE alvo nao informado' }
        if ($ParentPid -gt 0) {
            try { Wait-Process -Id $ParentPid -Timeout 30 -ErrorAction SilentlyContinue } catch {}
        }
        Start-Sleep -Milliseconds 400
        $dir = Split-Path -Parent $TargetExe
        if (-not (Test-Path -LiteralPath $dir)) { throw 'pasta do EXE alvo ausente' }
        $staged = Join-Path $dir 'Gow3Launcher.new.exe'
        $old = Join-Path $dir 'Gow3Launcher.old.exe'
        Copy-Item -LiteralPath $NewExe -Destination $staged -Force
        if (Test-Path -LiteralPath $old) { Remove-Item -LiteralPath $old -Force -ErrorAction SilentlyContinue }
        $moved = $false
        if (Test-Path -LiteralPath $TargetExe) {
            Move-Item -LiteralPath $TargetExe -Destination $old -Force
            $moved = $true
        }
        try {
            Move-Item -LiteralPath $staged -Destination $TargetExe -Force
        } catch {
            if ($moved -and -not (Test-Path -LiteralPath $TargetExe) -and (Test-Path -LiteralPath $old)) {
                Move-Item -LiteralPath $old -Destination $TargetExe -Force -ErrorAction SilentlyContinue
            }
            throw
        }
        try { Start-Process -FilePath $TargetExe -WorkingDirectory $dir | Out-Null } catch {}
        Start-Sleep -Milliseconds 1500
        if (Test-Path -LiteralPath $old) { Remove-Item -LiteralPath $old -Force -ErrorAction SilentlyContinue }
        Remove-Item -LiteralPath $NewExe -Force -ErrorAction SilentlyContinue
        if (Test-Path -LiteralPath $OutDir) { Write-Ini $log @('status=ok', "applied_utc=$stamp") }
        exit 0
    } catch {
        $msg = Clean $_.Exception.Message
        try { Write-Ini $log @('status=error', "error=$msg") } catch {}
        exit 1
    }
}

Write-Host 'Uso: update.ps1 -Check | -Download | -Apply [-State <ini>] [-OutDir <pasta>] ...'
exit 2
