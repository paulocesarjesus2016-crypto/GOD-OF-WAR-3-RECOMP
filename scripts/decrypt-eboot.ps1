# Decripta EBOOT.BIN (SELF do PS3) -> EBOOT.ELF usando tools\decrypt_self.py.
# As chaves NAO vem no projeto: passe -Keys (arquivo no formato do scetool)
# ou defina PS3_KEYS. Sem chaves, extraia o EBOOT.ELF pelo RPCS3.
#
#   powershell -ExecutionPolicy Bypass -File scripts\decrypt-eboot.ps1 -Keys "C:\keys\scetool_keys.txt"
#   ... -EbootBin "D:\dump\PS3_GAME\USRDIR\EBOOT.BIN" -Out "D:\dump\PS3_GAME\USRDIR\EBOOT.ELF"
param(
    [Parameter(Mandatory = $true)][string]$Keys,
    [string]$EbootBin = '',
    [string]$Out = ''
)

. (Join-Path $PSScriptRoot 'common.ps1')

$python = Resolve-Python
$tool = Join-Path $script:G3Root 'tools\decrypt_self.py'
if (-not (Test-Path $tool)) { Fail "Ferramenta ausente: $tool" }
if (-not (Test-Path $Keys)) { Fail "Arquivo de chaves nao encontrado: $Keys" }

if (-not $EbootBin) {
    $found = @(Get-ChildItem -Path $script:G3GameDir -Recurse -Depth 5 -File -ErrorAction SilentlyContinue -Include 'EBOOT.BIN', 'eboot.bin')
    if ($found.Count -eq 0) { Fail 'EBOOT.BIN nao encontrado em game\. Passe -EbootBin <caminho>.' }
    $EbootBin = $found[0].FullName
}
if (-not (Test-Path $EbootBin)) { Fail "EBOOT.BIN nao encontrado: $EbootBin" }
if (-not $Out) {
    $Out = Join-Path (Split-Path -Parent (Resolve-Path $EbootBin).Path) 'EBOOT.ELF'
}

Write-Step "Decriptando $EbootBin"
$argsList = @($tool, $EbootBin, '--keys', $Keys, '-o', $Out)
& $python @argsList
if ($LASTEXITCODE -ne 0) { Fail 'Falha ao decriptar (chave errada para a revisao do SELF?).' }
if (-not (Test-Path $Out)) { Fail "Saida nao gerada: $Out" }
Write-Ok "ELF gerado: $Out"
Write-Ok "Agora rode: powershell -ExecutionPolicy Bypass -File scripts\lift.ps1"
