# Baixa e verifica o SDK ps3recomp v0.20.0 (win-x64) e prepara o Python do projeto.
#
#   powershell -ExecutionPolicy Bypass -File scripts\setup.ps1
#   ... -Force      baixa de novo mesmo se o SDK ja existir
#   ... -SkipVenv   nao cria o .venv (usa o Python do sistema com os pacotes instalados)
param(
    [switch]$Force,
    [switch]$SkipVenv
)

. (Join-Path $PSScriptRoot 'common.ps1')

$sdkRoot = $script:G3SdkDir
$ready = Test-Path (Join-Path $sdkRoot 'tools\ppu_lifter.py')
if ($Force -or -not $ready) {
    Write-Step "Baixando ps3recomp SDK $($script:G3SdkVersion) (win-x64)"
    $base = "https://github.com/sp00nznet/ps3recomp/releases/download/$($script:G3SdkVersion)"
    $tmp = Join-Path $env:TEMP 'gow3-recomp-setup'
    New-Item -ItemType Directory -Force $tmp | Out-Null
    $zipName = "ps3recomp-$($script:G3SdkVersion)-win-x64.zip"
    $zip = Join-Path $tmp $zipName
    try {
        [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
        Invoke-WebRequest -Uri "$base/$zipName" -OutFile $zip -UseBasicParsing
        Invoke-WebRequest -Uri "$base/SHA256SUMS.txt" -OutFile (Join-Path $tmp 'SHA256SUMS.txt') -UseBasicParsing
    } catch {
        Fail "Falha no download do SDK: $($_.Exception.Message)"
    }
    $hash = (Get-FileHash $zip -Algorithm SHA256).Hash
    if ($hash -ne $script:G3SdkZipSha256) {
        Fail "SHA-256 do SDK nao confere. Obtido: $hash"
    }
    Write-Ok "SHA-256 conferido: $hash"
    $extract = Join-Path $tmp 'extract'
    if (Test-Path $extract) { Remove-Item $extract -Recurse -Force }
    Expand-Archive -Path $zip -DestinationPath $extract -Force
    $inner = Get-ChildItem $extract -Directory | Select-Object -First 1
    if (-not $inner) { Fail 'Zip do SDK sem pasta interna.' }
    $sdkParent = Split-Path -Parent $sdkRoot
    if (-not (Test-Path $sdkParent)) { New-Item -ItemType Directory -Force $sdkParent | Out-Null }
    if (Test-Path $sdkRoot) { Remove-Item $sdkRoot -Recurse -Force }
    Move-Item $inner.FullName $sdkRoot
    Write-Ok "SDK extraido em $sdkRoot"
} else {
    Write-Ok "SDK ja presente em $sdkRoot"
}

& (Join-Path $PSScriptRoot 'apply-sdk-patches.ps1')

if (-not $SkipVenv) {
    $venvDir = Join-Path $script:G3Root '.venv'
    $venvPy  = Join-Path $venvDir 'Scripts\python.exe'
    if (-not (Test-Path $venvPy)) {
        $sys = Resolve-SystemPython
        if (-not $sys) { Fail 'Python 3.10+ nao encontrado no PATH. Instale o Python 3 e rode de novo.' }
        Write-Step 'Criando .venv'
        & $sys -m venv $venvDir
        if ($LASTEXITCODE -ne 0 -or -not (Test-Path $venvPy)) { Fail 'Nao consegui criar o .venv (python -m venv).' }
    }
    Write-Step 'Instalando dependencias Python do SDK'
    $req = Join-Path $sdkRoot 'tools\requirements.txt'
    & $venvPy -m pip install --disable-pip-version-check -q -r $req
    if ($LASTEXITCODE -ne 0) { Fail "pip install falhou. Rode manualmente: `"$venvPy`" -m pip install -r `"$req`"" }
    & $venvPy -c "import capstone, construct, tabulate, tqdm, Crypto; print('dependencias ok')"
    if ($LASTEXITCODE -ne 0) { Fail 'Dependencias Python do SDK nao importaram.' }
}

Write-Host ''
Write-Ok "SDK: $(Get-Content (Join-Path $sdkRoot 'VERSION.txt') -TotalCount 1)"
Write-Ok 'Proximo passo: powershell -ExecutionPolicy Bypass -File scripts\lift.ps1'
