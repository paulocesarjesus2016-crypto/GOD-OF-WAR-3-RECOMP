# Build e toolchain

## Ferramentas necessárias

| Ferramenta | Uso | Como o projeto encontra |
|---|---|---|
| Python 3.10+ | lift (tools do SDK) e decrypt | `python`/`python3` no PATH ou `%LOCALAPPDATA%\Programs\Python\Python312\python.exe`; o `setup.ps1` cria `.venv\Scripts\python.exe` que tem prioridade |
| `clang-cl` (LLVM) | compila runtime, TUs lifted, SPU e launcher | `GOW3_CLANG_CL` → `PORT_LLVM\bin\clang-cl.exe` → `%LOCALAPPDATA%\AllStarsPort\LLVM\bin\clang-cl.exe` → `clang-cl` no PATH → `C:\Program Files\LLVM\bin` |
| `llvm-rc` (LLVM) | embute `launcher\assets\music.mp3` (`RCDATA 101`), `launcher\assets\hero.jpg` (`RCDATA 102`) e `scripts\update.ps1` (`RCDATA 103`) no launcher | mesma pasta do `clang-cl` (`llvm-rc.exe`) → `llvm-rc` no PATH; sem esses arquivos o launcher compila sem o recurso correspondente (o atualizador cai para `scripts\update.ps1` em disco quando presente) |
| headers/libs MSVC | CRT, Windows SDK, libs de importação | `PORT_MSVC\env.bat` → `%LOCALAPPDATA%\AllStarsPort\MSVC\env.bat` → `vswhere` + `VC\Auxiliary\Build\vcvars64.bat` |
| CMake + Ninja | build do runtime | `cmake`/`ninja` no PATH → `C:\Program Files\CMake\bin` → `C:\mingw64\mingw64\bin` (e `%LOCALAPPDATA%\AllStarsPort\Ninja`) |
| PowerShell 5.1+ | todos os scripts | — |
| SDK `ps3recomp` v0.20.0 | runtime, scaffold, lifter, HLE | `sdk\ps3recomp` (baixado por `setup.ps1`) |

Variáveis de ambiente opcionais:

- `GOW3_CLANG_CL` — caminho completo do `clang-cl.exe`
- `PORT_LLVM` — pasta raiz de um LLVM portátil (espera `bin\clang-cl.exe`)
- `PORT_MSVC` — pasta com `env.bat` que configura o ambiente MSVC
- (runtime) `GOW3_WIDTH`, `GOW3_HEIGHT`, `GOW3_FPS` (60..240, padrão 60), `PS3_TITLE`, `PS3_VFS_ROOT` (raiz do VFS: layout PC `<root>` com `data\` + `saves\`, ou legado com `PS3_GAME\USRDIR\`), `PS3_SAVES_ROOT` (pasta de saves; no layout PC o runtime aponta para `<root>\saves` e cria `trophies\`), `GOW3_ELF`, `GOW3_PATCH_DOF` / `GOW3_PATCH_MLAA` / `GOW3_PATCH_MB` (`0`/`1`, padrão `0`; só valem para o EBOOT 1.03 verificado), `GOW3_SHADER_CACHE_DIR` (cache persistente; o runtime mapeia para `RSX_SHADER_CACHE_DIR`), `GOW3_WARMUP_SECONDS` (aquecimento único; 0..3600), `GOW3_ALLOW_SPU_INTERP=1` (reabilita `SPU_INTERP_UNLIFTED`; por padrão é desligado), `CULL_OFF`, `CULL_FLIP`, `RT_FORCE_RGBA8` (compatibilidade visual RSX/D3D12 lida do backend por **presença**: o launcher só exporta `=1` quando o toggle correspondente está ligado; `CULL_OFF` desenha as duas faces, `CULL_FLIP` inverte o lado da frente, `RT_FORCE_RGBA8` força os render targets em RGBA8), `GOW3_THREAD_DUMP=1` (a cada 2,5 s imprime no stderr CPU/`cia`/`lr` da thread principal e estado das threads do PPU — diagnóstico), `D3D12_VSYNC=0` (o runtime já define sozinho quando `GOW3_FPS > 60` e a variável não existe), `RSX_NO_SHADER_DISK_CACHE=1` (desliga o cache em disco), `AUDIO_RATE=1` / `AUDIO_PEAK=1` / `PS3_MUTE=1` (diagnóstico de áudio do runtime)
- `GOW3_UPDATE_API` — sobrescreve a URL da API usada por `update.ps1 -Check` (testes/espelhos; padrão: `https://api.github.com/repos/paulocesarjesus2016-crypto/GOD-OF-WAR-3-RECOMP/releases/latest`)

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

# 2. Lift (requer dump em game\data\EBOOT.ELF, game\PS3_GAME\USRDIR\EBOOT.ELF legado ou -Elf)
powershell -ExecutionPolicy Bypass -File scripts\lift.ps1
powershell -ExecutionPolicy Bypass -File scripts\lift.ps1 -Elf "D:\dump\data\EBOOT.ELF" -Jobs 4
powershell -ExecutionPolicy Bypass -File scripts\lift.ps1 -NoSpu

# 3. Runtime
powershell -ExecutionPolicy Bypass -File scripts\build-runtime.ps1
powershell -ExecutionPolicy Bypass -File scripts\build-runtime.ps1 -Clean -Jobs 2
# -NoSpu existe só para diagnóstico: sem as imagens SPU lifted o runtime não
# interpreta SPU não liftado (SPU_INTERP_UNLIFTED fica desligado por padrão)

# 4. Launcher
powershell -ExecutionPolicy Bypass -File scripts\build-launcher.ps1
powershell -ExecutionPolicy Bypass -File scripts\build-launcher.ps1 -Clean

# 5. Tudo
powershell -ExecutionPolicy Bypass -File scripts\prepare.ps1      # lift (se preciso) + runtime
powershell -ExecutionPolicy Bypass -File scripts\build-all.ps1    # + launcher
powershell -ExecutionPolicy Bypass -File scripts\build-all.ps1 -Relift

# 6. Executar
powershell -ExecutionPolicy Bypass -File scripts\run.ps1
powershell -ExecutionPolicy Bypass -File scripts\run.ps1 -Runtime -Elf game\data\EBOOT.ELF -Width 1920 -Height 1080
```

## O que os scripts geram

| Arquivo | Descrição |
|---|---|
| `work\logs\lift-loader.log`, `lift-ppu.log`, `lift-hle-nids.log`, `lift-spu-extract.log`, `lift-spu.log`, `lift-spu-extra.log` | saída de cada ferramenta do lift (o último é o `gow3_spu_extra.py`: PM WwsJob, template, 20 módulos brutos e os `*_register.c`) |
| `work\spu\raw\`, `work\spu\pm\`, `work\spu\tmpl\` | blobs extraídos do EBOOT pelo `gow3_spu_extra.py` (módulos de job, PM WwsJob, template) + listas de funções detectadas |
| `work\logs\build-runtime.log` | saída completa do CMake/Ninja/clang-cl |
| `work\logs\build-runtime.cmd` | script `.cmd` gerado (chamada do `env.bat` + `cmake`) |
| `work\logs\build-launcher.log`, `build-launcher.cmd` | idem para o launcher |
| `work\logs\launcher-*.log` | saída dos workers disparados pelo launcher |
| `work\logs\runtime-<timestamp>.log` | stdout/stderr do runtime iniciado pelo launcher (JOGAR) |
| `work\logs\shader-optimize.log` | stdout/stderr do runtime em modo de aquecimento (Otimizar agora/Refazer) |
| `work\shadercache\` | cache persistente de shaders D3D12 do backend real (`V_<hash>_<len>.bin`, `P_<hash>_<len>.bin`, formato `3GSC`: DXBC compilado + fonte HLSL para conferência); PSOs em memória ficam no cache próprio do backend |
| `work\shader-opt-state.ini` | estado da última otimização (`status`, ELF SHA-256, duração, quadros, contagem/tamanho do cache, erro) |
| `work\logs\launcher-update.log` | saída da última execução de `scripts\update.ps1` (Check / Download / Apply) |
| `work\update-state.ini`, `work\update\` | estado da última verificação de atualização e pacote baixado (`result.ini`, `apply.log`, `Gow3Launcher.exe`) |
| `build\launcher\launcher.ini` | configurações do launcher (`width`/`height`, `fps`, `shader_cache`, `shader_opt_seconds`, `precompile`, `patch_dof`/`patch_mlaa`/`patch_mb`, `vis_cull_off`/`vis_cull_flip`/`vis_force_rgba8`, `update_check=0/1`, `music`...) |

O cache de shaders e o estado em `work\` são gerados pelo launcher/runtime e podem ser apagados a qualquer momento (o botão **Limpar cache** da aba Gráficos remove só os `V_*`/`P_*.bin` e o `shader-opt-state.ini`).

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
| Verificação de atualização falha (`rate limit`, sem rede) | a API pública do GitHub limita 60 consultas/hora por IP; aguarde ou desligue `update_check` em **Atualizações**; erro fica em `work\update-state.ini` |
| `Baixar e atualizar` falha no SHA-256 | o download foi corrompido ou o asset não corresponde ao `SHA256SUMS.txt`; tente de novo ou baixe manualmente pela página de releases (botão **Abrir release no navegador**) |
| Atualização aplicada mas o launcher não reiniciou | veja `work\update\apply.log`; o script espera o processo antigo fechar (até 30 s) antes de trocar o EXE |
| Otimização de shaders termina como "INCOMPLETA" | veja `work\logs\shader-optimize.log` (o runtime precisa abrir o jogo, inicializar o D3D12 e só então fecha ao completar `GOW3_WARMUP_SECONDS`); o marcador esperado é `[warmup] complete seconds=.. frames=..`; se o EBOOT mudou, refaça a otimização |
| Cache de shaders não parece ser usado | confira `[boot] shader cache: <pasta>` e `[shader-disk-cache] (d3d12) enabled dir=...` no log do runtime e se `shader_cache=1` no `launcher.ini` (com cache desligado o launcher passa `RSX_NO_SHADER_DISK_CACHE=1`); o cache é vinculado ao SHA-256 do EBOOT.ELF |
| Patches (DoF/MLAA/Motion Blur) não têm efeito | os patches de instrução só existem para o EBOOT 1.03 (PPU hash `19724fde16a5b111b7b4d2a065f5dccaf8e01962`): o `lift.ps1` precisa ter rodado sem aviso de "sem patches verificados" (`patches=1` em `work\lift-state.ini`) e o runtime precisa logar `[boot] patches: DoF=1 MLAA=1 MotionBlur=1`; se logar `EBOOT nao e a versao 1.03 esperada - patches desativados`, o ELF não é o 1.03 |
| FPS acima de 60 não é atingido / jogo acelerado | acima de 60 o runtime usa `D3D12_VSYNC=0` e acelera o relógio de quadros/vblank do GCM; a taxa real depende do hardware e jogos presos ao vblank podem rodar mais rápido. Teste 60 FPS para comparar; um `D3D12_VSYNC` definido no ambiente sempre tem prioridade |
| SPU não liftado não roda (halt/erro de branch SPU) | o runtime desliga `SPU_INTERP_UNLIFTED` por padrão para não interpretar SPU não liftado; refaça o lift sem `-NoSpu` (padrão), que agora inclui o `gow3_spu_extra.py` (PM WwsJob, template, 20 módulos brutos), ou use `GOW3_ALLOW_SPU_INTERP=1` apenas para diagnóstico |
| Faces faltando, culling invertido ou artefatos de render target | na aba **Gráficos**, cartão **CORREÇÕES VISUAIS (PATCHES E COMPATIBILIDADE)**, teste **Mostrar faces ocultas** (`CULL_OFF`), **Inverter culling** (`CULL_FLIP`) ou **Forçar RGBA8** (`RT_FORCE_RGBA8`) — valem na próxima vez que o jogo for iniciado; os toggles só exportam a variável quando ligados (o backend testa presença) |

## Testes

```powershell
# Self-test do launcher (headless): 132 verificações
Start-Process build\launcher\Gow3Launcher.exe -ArgumentList '--self-test',"`"$PWD\work\logs\selftest.txt`"" -Wait -PassThru | Select-Object -ExpandProperty ExitCode
Get-Content work\logs\selftest.txt -Encoding UTF8

# Launcher em execução com uma pasta de jogo específica e aba inicial
build\launcher\Gow3Launcher.exe --game C:\caminho\do\dump --tab 1

# Runtime direto no console
powershell -ExecutionPolicy Bypass -File scripts\run.ps1 -Runtime -Elf game\data\EBOOT.ELF
```

Observação: `work\` e `build\` são 100% gerados pelos scripts e podem ser apagados
a qualquer momento (o dump em `game\` não).
