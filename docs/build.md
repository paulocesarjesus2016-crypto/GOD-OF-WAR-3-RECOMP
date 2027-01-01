# Build e toolchain

## Ferramentas necessárias

| Ferramenta | Uso | Como o projeto encontra |
|---|---|---|
| Python 3.10+ | lift (tools do SDK) e decrypt | `python`/`python3` no PATH ou `%LOCALAPPDATA%\Programs\Python\Python312\python.exe`; o `setup.ps1` cria `.venv\Scripts\python.exe` que tem prioridade |
| `clang-cl` (LLVM) | compila runtime, TUs lifted, SPU e launcher | `GOW3_CLANG_CL` → `PORT_LLVM\bin\clang-cl.exe` → `%LOCALAPPDATA%\AllStarsPort\LLVM\bin\clang-cl.exe` → `clang-cl` no PATH → `C:\Program Files\LLVM\bin` |
| `llvm-rc` (LLVM) | embute `launcher\assets\music.mp3` (`RCDATA 101`) e `launcher\assets\hero.jpg` (`RCDATA 102`) no launcher | mesma pasta do `clang-cl` (`llvm-rc.exe`) → `llvm-rc` no PATH; sem esses arquivos o launcher compila sem o recurso correspondente |
| headers/libs MSVC | CRT, Windows SDK, libs de importação | `PORT_MSVC\env.bat` → `%LOCALAPPDATA%\AllStarsPort\MSVC\env.bat` → `vswhere` + `VC\Auxiliary\Build\vcvars64.bat` |
| CMake + Ninja | build do runtime | `cmake`/`ninja` no PATH → `C:\Program Files\CMake\bin` → `C:\mingw64\mingw64\bin` (e `%LOCALAPPDATA%\AllStarsPort\Ninja`) |
| PowerShell 5.1+ | todos os scripts | — |
| SDK `ps3recomp` v0.20.0 | runtime, scaffold, lifter, HLE | `sdk\ps3recomp` (baixado por `setup.ps1`) |

Variáveis de ambiente opcionais:

- `GOW3_CLANG_CL` — caminho completo do `clang-cl.exe`
- `PORT_LLVM` — pasta raiz de um LLVM portátil (espera `bin\clang-cl.exe`)
- `PORT_MSVC` — pasta com `env.bat` que configura o ambiente MSVC
- (runtime) `GOW3_WIDTH`, `GOW3_HEIGHT`, `PS3_TITLE`, `PS3_VFS_ROOT`, `GOW3_ELF`

## Por que `/MD`

O `clang-cl` usa `/MT` por padrão (CRT estático). O pacote MSVC portátil
utilizado no desenvolvimento (`%LOCALAPPDATA%\AllStarsPort\MSVC`) não traz
`libcmt.lib`, só a CRT dinâmica. Por isso `build-runtime` (via CMake) e
`build-launcher` compilam com `/MD`. Com um Visual Studio completo, `/MD`
continua correto.

## Comandos

```powershell
# 1. Preparar SDK e Python (uma vez; idempotente)
powershell -ExecutionPolicy Bypass -File scripts\setup.ps1
#    -Force     baixa o ZIP de novo e confere SHA-256
#    -SkipVenv  não cria .venv

# 2. Lift (requer dump em game\ ou -Elf)
powershell -ExecutionPolicy Bypass -File scripts\lift.ps1
powershell -ExecutionPolicy Bypass -File scripts\lift.ps1 -Elf "D:\dump\PS3_GAME\USRDIR\EBOOT.ELF" -Jobs 4
powershell -ExecutionPolicy Bypass -File scripts\lift.ps1 -NoSpu

# 3. Runtime
powershell -ExecutionPolicy Bypass -File scripts\build-runtime.ps1
powershell -ExecutionPolicy Bypass -File scripts\build-runtime.ps1 -Clean -Jobs 2

# 4. Launcher
powershell -ExecutionPolicy Bypass -File scripts\build-launcher.ps1
powershell -ExecutionPolicy Bypass -File scripts\build-launcher.ps1 -Clean

# 5. Tudo
powershell -ExecutionPolicy Bypass -File scripts\prepare.ps1      # lift (se preciso) + runtime
powershell -ExecutionPolicy Bypass -File scripts\build-all.ps1    # + launcher
powershell -ExecutionPolicy Bypass -File scripts\build-all.ps1 -Relift

# 6. Executar
powershell -ExecutionPolicy Bypass -File scripts\run.ps1
powershell -ExecutionPolicy Bypass -File scripts\run.ps1 -Runtime -Elf game\PS3_GAME\USRDIR\EBOOT.ELF -Width 1920 -Height 1080
```

## O que os scripts geram

| Arquivo | Descrição |
|---|---|
| `work\logs\lift-loader.log`, `lift-ppu.log`, `lift-hle-nids.log`, `lift-spu-extract.log`, `lift-spu.log` | saída de cada ferramenta do lift |
| `work\logs\build-runtime.log` | saída completa do CMake/Ninja/clang-cl |
| `work\logs\build-runtime.cmd` | script `.cmd` gerado (chamada do `env.bat` + `cmake`) |
| `work\logs\build-launcher.log`, `build-launcher.cmd` | idem para o launcher |
| `work\logs\launcher-*.log` | saída dos workers disparados pelo launcher |
| `work\logs\runtime-<timestamp>.log` | stdout/stderr do runtime iniciado pelo launcher |
| `build\launcher\launcher.ini` | configurações do launcher |

## Diagnóstico rápido

| Sintoma | Causa / solução |
|---|---|
| `SDK ps3recomp ausente em sdk\ps3recomp` | rode `scripts\setup.ps1` |
| `Dependencias Python faltando` | rode `scripts\setup.ps1` (cria `.venv`) |
| `No ppu_recomp.h in ...` no CMake | falta o lift: `scripts\lift.ps1` (ou aponte `-DRECOMP_DIR=`) |
| `No functions found` no `ppu_lifter` / `ppu_loader` | ELF não tem funções detectáveis (ex.: ELF de teste vazio); com GOW3 verifique se o EBOOT.ELF é o dump real e não um stub |
| `clang-cl nao encontrado` | instale LLVM ou defina `GOW3_CLANG_CL` / `PORT_LLVM` |
| `llvm-rc nao encontrado` | use um LLVM completo (o `llvm-rc.exe` vem junto com o `clang-cl`) ou remova `launcher\assets\music.mp3`/`hero.jpg` para compilar sem os recursos embutidos |
| `Ambiente MSVC ... nao encontrado` | instale VS Build Tools (C++ x64) ou defina `PORT_MSVC` para a pasta com `env.bat` |
| `cmake`/`ninja nao encontrado` | coloque no PATH ou instale CMake/Ninja |
| `LNK1104: libcmt.lib` | algum build saiu de `/MD`; use os scripts (o `clang-cl` precisa de `/MD` neste ambiente) |
| `... e um SELF (SCE) criptografado` no lift | decripte com `scripts\decrypt-eboot.ps1 -Keys ...` ou copie o `EBOOT.ELF` extraído pelo RPCS3 |
| `ELF x86-64 (PS4)` no launcher | o arquivo é do remaster de PS4 (`CUSA01623`), não do jogo de PS3 |
| Build do runtime muito lento / sem memória | reduza `-Jobs` (padrão `min(6, RAM livre/3)`) e/ou use `-ChunkLines 100000` no lift |
| Launcher não abre o jogo | veja o motivo na aba Início (texto abaixo dos botões) e o log em `work\logs` |

## Testes

```powershell
# Self-test do launcher (headless): 63 verificações
Start-Process build\launcher\Gow3Launcher.exe -ArgumentList '--self-test',"`"$PWD\work\logs\selftest.txt`"" -Wait -PassThru | Select-Object -ExpandProperty ExitCode
Get-Content work\logs\selftest.txt -Encoding UTF8

# Launcher em execução com uma pasta de jogo específica e aba inicial
build\launcher\Gow3Launcher.exe --game C:\caminho\do\dump --tab 1

# Runtime direto no console
powershell -ExecutionPolicy Bypass -File scripts\run.ps1 -Runtime -Elf game\PS3_GAME\USRDIR\EBOOT.ELF
```

Observação: `work\` e `build\` são 100% gerados pelos scripts e podem ser apagados
a qualquer momento (o dump em `game\` não).
