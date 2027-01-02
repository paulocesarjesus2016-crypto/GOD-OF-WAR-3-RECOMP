# Arquitetura

O `gow3-recomp` tem três camadas: **launcher** (interface e orquestração),
**scripts + ferramentas do SDK** (lift estático e build) e **runtime** (o
executável do jogo).

```
                    ┌──────────────────────────────────────────────┐
                    │  Gow3Launcher.exe  (launcher C++, Win32/GDI+) │
                    │  localiza o dump, valida, orquestra, inicia  │
                    └───────┬───────────────────────┬──────────────┘
                            │ PowerShell (oculto)   │ CreateProcess
                            ▼                       ▼
     ┌──────────────────────────────────┐   ┌────────────────────────────┐
     │ scripts\*.ps1                    │   │ build\runtime\Gow3Recomp.exe│
     │  lift.ps1   build-runtime.ps1    │   │  EBOOT.ELF + VFS + janela   │
     │  decrypt-eboot.ps1 prepare.ps1   │   │  D3D12                      │
     └───────┬──────────────────────────┘   └─────────────┬──────────────┘
             │ chama                                      │ linka
             ▼                                            ▼
     ┌──────────────────────────────────┐   ┌────────────────────────────┐
     │ sdk\ps3recomp\tools\*.py         │   │ work\recomp  (C++ PPU)      │
     │  ppu_loader  ppu_lifter          │──▶│ work\spu\lifted (C++ SPU)   │
     │  gen_hle_nids extract_spu_images │   │ sdk\ps3recomp (biblioteca   │
     │  build_spu_workloads             │   │  ps3recomp_runtime)         │
     └──────────────────────────────────┘   └────────────────────────────┘
```

## 1. Launcher (`launcher/src`)

C++20, Win32 + GDI+ (`#include <objidl.h>` antes de `<gdiplus.h>`), compilado com
`clang-cl /std:c++20 /O2 /MD /utf-8` e ligado como `/SUBSYSTEM:WINDOWS`
(`wWinMainCRTStartup`).

| Arquivo | Responsabilidade |
|---|---|
| `util.h/.cpp` | Caminhos (`Join`, `Parent`, `FileName`, `ExeDir`, `EnsureDir`), UTF-8/OEM, **SHA-256 via bcrypt**, `ReadTailText` (tail eficiente de log UTF-8), `QuoteArg`, formatação (`Format`), timestamps |
| `sfo.h/.cpp` | Parser de `PARAM.SFO` (`\0PSF`, formato 0x0404/0x0204, tabela de chaves/valores com verify de limites, rejeita truncado/offset inválido/magic errado). TITLE_IDs conhecidos: `BCUS98111` (América do Norte), `BCUS98231` (América do Norte, Blu-ray), `BCES00533` (Europa, Blu-ray) |
| `settings.h/.cpp` | `Settings` (game_dir, elf_override, keys_path, music, update_check, width/height, `shader_cache`, `precompile`, `shader_opt_seconds`, `fps`, `patch_dof`/`patch_mlaa`/`patch_mb`, `vis_cull_off`/`vis_cull_flip`/`vis_force_rgba8`) + INI `key=value` UTF-8 em `build\launcher\launcher.ini` (`fps` aceita 60..240, `shader_opt_seconds` 15..600, patches e compatibilidade visual aceitam 0/1, fora da faixa volta ao padrão); `LoadKeyValues` lê `work\lift-state.ini` e os INIs de atualização |
| `shaderopt.h/.cpp` | Namespace `sopt`: caminhos do cache/estado (`work\shadercache`, `work\shader-opt-state.ini`), `ScanCache` (`V_<hash>_<len>.bin`/`P_<hash>_<len>.bin`, contagem V/P/tamanho), `ClearCache` (apaga só esses binários), `FormatBytes`/`SummaryText`, `LoadState`/`SaveState`/`DeleteState` (`State::ReadyFor` exige `status=ok` e mesmo SHA-256 do ELF), `ParseWarmupComplete` (lê `[warmup] complete seconds=.. frames=..` do log) |
| `locate.h/.cpp` | `LocateGame(input)`: aceita pasta ou arquivo, BFS até 4 níveis, ignora pastas de trabalho, classifica executáveis (`PS3 PPU`, `SELF`, `ELF x86-64/PS4`, `outro`), lê `PARAM.SFO`, deriva layout (`ok`, `needs_decrypt`, `vfs_root`, `pc_layout`/`data_dir`/`saves_dir`, avisos, `problem`). Layout PC (`<root>\data\EBOOT.ELF` + `<root>\saves\`) tem prioridade de escolha sobre o legado (`PS3_GAME\USRDIR`), que continua aceito com aviso. `QueryRuntimeStatus`: EXE do runtime, `work\recomp\ppu_recomp.h`, contagem de fontes PPU, `work\lift-state.ini` (`elf_sha256`, `ppu_hash`, `patches`, chunks, imagens SPU, tempo) e conferência de hash |
| `app.h/.cpp` | `AppState`: `Init/Refresh`, seletores de jogo/ELF/chaves/resolução/FPS (`SetFps`), `Preconditions`/`CanPlay`, `LaunchRuntime` (monta ambiente `GOW3_*`/`PS3_*` — inclui `GOW3_FPS`, `GOW3_PATCH_DOF`/`GOW3_PATCH_MLAA`/`GOW3_PATCH_MB` conforme os toggles, `CULL_OFF`/`CULL_FLIP`/`RT_FORCE_RGBA8` só quando o toggle de compatibilidade correspondente está ligado (`AddVisualCompatOverrides`, usado em `LaunchRuntime` e `StartShaderOptimize`), `PS3_SAVES_ROOT` no layout PC, `GOW3_SHADER_CACHE_DIR` ou `RSX_NO_SHADER_DISK_CACHE=1` —, log redirecionado em `work\logs\runtime-<timestamp>.log`, `CREATE_NO_WINDOW` e `STARTUPINFO.wShowWindow=SW_SHOWNORMAL`; `SpawnLogged` aceita o show state e usa `SW_HIDE` só nos workers PowerShell), otimização de shaders (`CanShaderOptimize`, `ShaderOptimizeReady`, `StartShaderOptimize` com `GOW3_WARMUP_SECONDS`/`GOW3_FPS`/`GOW3_SHADER_CACHE_DIR`/patches/`PS3_SAVES_ROOT`, `FinishShaderOptimize`, `ClearShaderCache`, estado em `work\shader-opt-state.ini`, log `work\logs\shader-optimize.log`), `StartWorker`/`CancelWorker`/`Poll` para as 4 tarefas em segundo plano, autoatualização (`StartUpdateCheck`/`StartUpdateDownload`/`StartUpdateApply`/`PollUpdate` com `UpdatePhase`: Idle → Checking → Downloading → Applying), toast, leitura do log atual |
| `ui.h/.cpp` | Janela Win32 sem moldura + GDI+: tema escuro, 1180×760 lógicos escalados por DPI (por monitor v2), barra lateral com status do jogo e 5 seções (Início, Mods / Dublagem, Configurações, Gráficos, Atualizações), barra de título com alternador **MÚSICA** (MCI) e pill **ONLINE**, arte de fundo em bitmap (Kratos; override local ou `RCDATA 102` embutido via `SHCreateMemStream` + GDI+) com cartões de vidro translúcido (`GlassH`) e fallback procedural vetorial, hit-testing por retângulos registrados a cada pintura, hover/press, file/folder pickers (`IFileOpenDialog`), roda do mouse na saída, timer de 250 ms chamando `Poll` e `music::Tick`, checagem automática de atualização ao abrir, **JOGAR** minimiza o launcher, localiza a janela `ps3recomp_d3d12` do PID do runtime (`EnumWindows`), mostra/traz para frente e restaura o launcher quando o runtime termina (o aquecimento de shaders continua oculto) (silenciosa; toast + selo **NOVA** quando há versão nova), fechamento automático para o `-Apply` trocar o EXE, atalhos. Textos de interface sem termos de PS3/TITLE_ID/região: chips `PC`, `data\ + saves\`, `vX`; seção **Configurações** mostra os caminhos de `data\` e `saves\`; seção **Gráficos** tem 4 cartões: resolução (132 px), limite de FPS com 8 tiles `60..240` (`ID_FPS_BASE`), otimização de shaders/pipelines (116 px: pill de status, cache em disco, estado, **Otimizar agora/Refazer**, **Limpar cache**, **Abrir pasta**, tempo de aquecimento `30/60/120/180/300 s`, toggle de cache) e **CORREÇÕES VISUAIS (PATCHES E COMPATIBILIDADE)** (102 px, 2 linhas de 3 toggles: linha 1 **Sem Depth of Field**, **Sem MLAA**, **Sem Motion Blur** — `ID_PATCH_DOF=190`, `ID_PATCH_MLAA`, `ID_PATCH_MB` —; linha 2 **Mostrar faces ocultas**, **Inverter culling**, **Forçar RGBA8** — `ID_VIS_CULL_OFF`, `ID_VIS_CULL_FLIP`, `ID_VIS_FORCE_RGBA8`, gravados como `vis_cull_off`/`vis_cull_flip`/`vis_force_rgba8`; cada toggle mostra um toast com o nome, o estado e a variável de ambiente correspondente, e vale na próxima vez que o jogo for iniciado) + nota de que os patches são do EBOOT 1.03 e a compatibilidade é RSX + mini painel Runtime/Lift/Jogo/Patches/Compat. |
| `res.h/.cpp` | Acesso aos recursos `RCDATA` embutidos no EXE: `kMusicId=101` (MP3 de fundo), `kHeroId=102` (`hero.jpg`) e `kUpdateScriptId=103` (`scripts\update.ps1`), via `FindResourceW`/`LoadResource` |
| `update.h/.cpp` | Comparação numérica de versões (`CompareVersions`), leitura de `work\update-state.ini` (`upd::Info`, `HasUpdate`) e de `work\update\result.ini` (`DownloadResult`), extração do script de atualização embutido (`ExtractScript`, cópia temporária autodeletável com fallback para `scripts\update.ps1`) |
| `music.h/.cpp` | Trilha de fundo em loop via MCI (`mciSendStringW`, `winmm.lib`): a faixa vem embutida no EXE (recurso `RCDATA 101`, lido via `res.h`, gerado por `llvm-rc` a partir de `launcher\assets\music.mp3`); `EmbeddedPath` extrai uma vez para `%TEMP%\gow3-recomp-bgm-<pid>.mp3`, `Resolve` prefere um arquivo local (`FindFile` em `launcher\assets`, `assets\` ao lado do EXE e ao lado do EXE) e cai no embutido; `Start`/`Stop`/`Playing`/`Tick` (recomeça quando o MCI reporta `stopped`); `Shutdown` para e apaga o temporário |
| `main.cpp` | `wWinMain`: `--self-test`, `--game`, `--tab` (0..4), `--help`, `--version`; inicializa COM STA, common controls, GDI+, DPI awareness e `AppState` |
| `selftest.h/.cpp` | 132 verificações sem interface (util, SFO, INI, configurações `fps`/`shader_cache`/`precompile`/`shader_opt_seconds`/`patch_dof`/`patch_mlaa`/`patch_mb`/`vis_cull_off`/`vis_cull_flip`/`vis_force_rgba8`, `LocateGame` — incluindo layout PC `data\` + `saves\` e retrocompatibilidade com o layout legado —, `QueryRuntimeStatus` com `ppu_hash`/`patches`, `AppState` incluindo `SetFps`/`ClearShaderCache`/`StartShaderOptimize`/`NeedsShaderPrecompile`/layout PC, `ReadTailText`, áudio e arte embutidos, `upd` — versões, `update-state.ini`, `result.ini` e script `RCDATA 103`, e `sopt` — caminhos, `ScanCache`/`SummaryText`/`FormatBytes`, estado `running`/`ok`/`error`, `ReadyFor`, `ParseWarmupComplete`, `ClearCache`/`DeleteState`) gravando relatório texto e retornando 0/1 |

Decisões do launcher:

- **Sem toolkit de UI externo**: só Win32, GDI+ e COM (`IFileOpenDialog`), o que
  resulta num EXE de ~15,3 MB (15.676.928 bytes; o MP3 embutido responde por ~14,3 MB, o `hero.jpg` por ~0,45 MB e o `update.ps1` por 7.761 bytes) sem dependências além das DLLs do Windows.
- **Sem threads para trabalho**: cada tarefa é um processo PowerShell oculto
  (`powershell -NoProfile -ExecutionPolicy Bypass -File scripts\<script>.ps1 …`).
  O launcher acompanha por polling do handle do processo e do log
  (`Poll()` a cada 250 ms). Cancelar = `taskkill /PID <pid> /T /F`.
- **Toda a lógica de negócio fica nos scripts**: o launcher apenas valida
  pré-condições e dispara `lift.ps1`, `build-runtime.ps1`, `prepare.ps1` ou
  `decrypt-eboot.ps1`. O mesmo pipeline pode ser usado sem o launcher.
- **Validação antes de habilitar JOGAR**: o launcher nunca inicia o runtime
  contra um lift gerado de outro ELF (`work\lift-state.ini` guarda o SHA-256).
- **JOGAR abre a janela do jogo na hora**: o runtime é iniciado com
  `SW_SHOWNORMAL` (o `SW_HIDE` antigo fazia a janela D3D12 nascer invisível), o
  launcher se minimiza e devolve o foco à janela do jogo; o patch do SDK também
  força `ShowWindow(hwnd, SW_SHOW)` + `SetForegroundWindow(hwnd)` em
  `create_window`, então a janela aparece mesmo se o runtime for lançado oculto.
  Enquanto o jogo roda a música do launcher (MCI) é fechada e religada ao voltar,
  porque o `mpegvideo` do MCI reativava a janela minimizada durante a execução.
- **Nada de chaves embutidas**: `keys_path` é só um caminho informado pelo
  usuário e repassado ao `decrypt-eboot.ps1`.
- **Autoatualização sem privilégios**: o launcher só baixa e troca o próprio
  EXE (`Gow3Launcher.exe` + `SHA256SUMS.txt` da release mais recente), conferindo
  o SHA-256 antes de aplicar; a troca é feita por `update.ps1 -Apply` depois que
  o processo atual fecha, via `Move-Item` (sem UAC, sem serviço, sem tocar em
  `game\`/`runtime`/lift). O endpoint de checagem pode ser sobrescrito por
  `GOW3_UPDATE_API` para testes locais.

## 2. Runtime (`runtime/`)

Derivado de `sdk/ps3recomp/templates/project`. O `CMakeLists.txt`:

- usa `sdk/ps3recomp` (variável `PS3RECOMP_DIR`) e compila a biblioteca
  `ps3recomp_runtime` como subdiretório (traz junto SDL2/pthreads/Winsock/XInput);
- compila o **scaffold** de boot contra o lift do jogo (`runtime/ppu/ppu_loader.cpp`,
  `ppu_hle.cpp`, `ppu_fs.cpp`, `ppu_sysprx.cpp` — todos incluem
  `ppu_recomp.h`), a tabela `ppu_hle_nids.cpp` gerada por `gen_hle_nids.py --all`,
  todos os `work\recomp\*.cpp|*.c` e, se houver, as imagens SPU lifted
  (`work\spu\lifted\*\spu_recomp.c` + `spu_workloads.c` + `spu_dispatch_mt.c`,
  com `SPU_USE_DISPATCH_MT` e `-O2`); sem SPU lifted o runtime usa o
  interpretador SPU do SDK;
- flags: `-fno-strict-aliasing -fwrapv`, `-O1` padrão nos TUs PPU gigantes,
  `-w -ffp-contract=off` nos TUs gerados, `/bigobj` no MSVC;
- liga `dbghelp`, `user32`, `gdi32`, `winmm` (Windows).

`main.cpp` (runner do template, editado):

- aceita `Gow3Recomp.exe <EBOOT.ELF> [vfs-root]`; também lê `GOW3_ELF`;
- **layout PC** (padrão): `<root>/data/` contém o que o `USRDIR` continha (`EBOOT.ELF`, `.PSARC`, `CINEMATICS`, `SOUNDS`…) e `<root>/saves/` guarda saves e `trophies/`. A derivação reconhece `<root>/data/EBOOT.elf → <root>` (marcador: existe `<root>/data` e não `<root>/PS3_GAME`) ou `PS3_VFS_ROOT`; o legado `<root>/PS3_GAME/USRDIR/EBOOT.elf → <root>` continua funcionando. O runtime loga `[boot] layout: PC (data/ + saves/)` ou `[boot] layout: PS3 legado (PS3_GAME/USRDIR)` e, no layout PC, cria `<root>/saves` e `<root>/saves/trophies` e define `PS3_SAVES_ROOT`;
- **patches de instrução** (ver `pipeline.md`): `GOW3_PATCH_DOF`, `GOW3_PATCH_MLAA`, `GOW3_PATCH_MB` (`0`/`1`, padrão `0`; o launcher passa conforme os toggles da aba Gráficos). O runtime confere as palavras originais na memória do convidado antes de ligar os guards (`g_port_patch_dof`/`g_port_patch_mlaa`/`g_port_patch_mb`), loga `[boot] patches: DoF=.. MLAA=.. MotionBlur=..` e zera a flag de MLAA em `0x0052BF2C` quando o patch de MLAA está ativo; se o EBOOT não for o 1.03 esperado loga `[boot] patches: EBOOT nao e a versao 1.03 esperada - patches desativados`;
- **PARAM.SFO**: procura `PS3_GAME/PARAM.SFO`, `data/PARAM.SFO` e `PARAM.SFO` na raiz do VFS; sem SFO usa `TITLE_ID` `BCUS98111`;
- janela via `GOW3_WIDTH` / `GOW3_HEIGHT` (padrão 1280×720) e título
  `PS3_TITLE` (padrão `God of War III`);
- backend RSX escolhido em tempo de compilação: no Windows, **D3D12**
  (`rsx_d3d12_backend_init`);
- **FPS** (`GOW3_FPS`, 60..240, padrão 60): o `frame_clock` usa QPC
  (`QueryPerformanceCounter` → µs) e período fracionário `1e6/fps` µs (resto
  acumulado); espera em waitable timer de alta resolução (`CreateWaitableTimerExW`
  com `CREATE_WAITABLE_TIMER_HIGH_RESOLUTION`, resolvido dinamicamente, fallback
  para timer comum/`cellGcm_fifo_kick_wait`), acordando também com o evento de kick
  do FIFO e no máximo a cada 4 ms para bombear mensagens/janela e drenar o FIFO.
  Com `fps > 60` e `D3D12_VSYNC` ausente, define `D3D12_VSYNC=0` (present sem
  vsync; ver `rsx_d3d12_backend.c`). Loga `[boot] fps limit: <n> (frame clock <ms> ms)`.
  Ressalva: acima de 60 FPS o vblank/relógio de quadros do GCM acelera junto, então
  jogos presos ao vblank podem rodar mais rápido; não testado com GOW3;
- **cache de shaders**: `GOW3_SHADER_CACHE_DIR` é mapeado para
  `RSX_SHADER_CACHE_DIR` (e limpa `RSX_NO_SHADER_DISK_CACHE`); o patch do SDK
  faz o backend D3D12 real (`rsx_d3d12_backend.c`) gravar e ler
  `V_<hash>_<len>.bin` / `P_<hash>_<len>.bin` na pasta indicada
  (`work\shadercache` pelo launcher), com formato próprio `3GSC` (cabeçalho com
  magic/versão/stage/tamanhos/hash; o texto HLSL de origem é guardado no arquivo
  e comparado no load, então colisão de hash não devolve bytecode errado; arquivo
  inválido é rejeitado e recompilado). Antes só o `rsx_live_draw.c` (não usado
  pelo GOW3) usava o cache; o contador do launcher (`sopt::IsShaderCacheName`)
  reconhece os dois formatos. O log `[shader-disk-cache] (d3d12)` mostra
  `enabled dir=...` no boot e `hits/misses/writes/rejects` a cada marco de
  progresso. Com o cache desligado o launcher passa `RSX_NO_SHADER_DISK_CACHE=1`.
  Os PSOs D3D12 em memória continuam com cache próprio (`VP_FP_CACHE=2048` no
  backend).
- **aquecimento**: `GOW3_WARMUP_SECONDS` (>0) faz o `frame_clock` encerrar o
  runtime ao completar o tempo com `[warmup] complete seconds=<n> frames=<n>` +
  `ps3_host_quit("warm-up complete")`; o launcher usa isso para rodar uma vez antes
  de jogar e gravar o cache;
- **SPU (v0.2.9, sem interpretador no jogo real)**: o runtime desliga
  `SPU_INTERP_UNLIFTED` no boot (salvo `GOW3_ALLOW_SPU_INTERP=1`). O
  `runtime/stubs.cpp` (`ps3_load_prx_modules`) registra os 4 job modules do PM
  WwsJob já cobertos pelas imagens 5..8 como overlays de código residente
  (`spu_overlay_register_region`: EA de origem do 1º GET + span do `PT_LOAD`, LS
  base `0x4000`; `GOW3_SPU_OVERLAYS=0` desliga). Além disso, os construtores dos
  arquivos gerados por `scripts\gow3_spu_extra.py` e compilados no runtime
  (`runtime/CMakeLists.txt` inclui `jobmods_register.c`, `rawmods_register.c` e
  `tmpl_register.c` quando presentes em `work\spu\lifted`) registram:
  o **PM WwsJob** (imagem 90, 12.032 bytes do EBOOT em EA `0x004A0580` carregados
  em LS `0xA00`, FNV-1a-64 do runtime `0x7AE3FE49074DF128`); os **20 módulos de
  job brutos** do EBOOT (imagens 110..129, blobs em EA do EBOOT liftados em LS
  `0x4000`, com `spu_overlay_register_region`); o **template posicional**
  (imagem 130, EA `0x0052B3E0`, 0x600 bytes, lift canônico em `0x10000` com
  `--reloc` e `spu_overlay_register_region_reloc`, que mapeia qualquer cópia
  verificada no LS para o lift canônico e ajusta `reloc_delta`); e as entradas
  extras das imagens 5/6/8 e dos módulos brutos. No jogo real (execução de 360 s
  da v0.2.9) o stderr teve **0 linhas `[spu-interp]`** — o interpretador SPU do
  SDK continua no código apenas como fallback de diagnóstico/região não liftada.
  No patch do SDK (`scripts\patches\gow3recomp-v0.20.0.patch`, **8 arquivos**:
  `cellVideoOut.c`, `rsx_d3d12_backend.c`, `cellSpurs.c`, `spu_workload.c`,
  `spu_channels.c`, `sys_fs.c`, `cellSaveData.c`, `sceNpTrophy.c`) o
  `spu_channels.c` leva só o `keep_self` (não invalidar `resident_code` quando
  DMA de dados do próprio módulo toca o span com `pc` dentro dele e o EA não é
  código registrado). O backend
  D3D12 (`rsx_d3d12_backend.c`) lê por presença os knobs de compatibilidade
  visual `CULL_OFF`, `CULL_FLIP` e `RT_FORCE_RGBA8` (além de `DEPTH_OFF`,
  `CMASK_FORCE`, `EMPTYTEX`, `CLEAR_RGB` já existentes); o launcher só exporta os
  três primeiros quando o toggle correspondente está ligado. HLE e RSX/D3D12
  continuam sendo camadas do SDK (`sdk/ps3recomp`, baixado pristino e patchado por
  `scripts\apply-sdk-patches.ps1`): escala da saída no D3D12 + getter de
  resolução, janela do jogo forçada visível (`ShowWindow`/`SetForegroundWindow`
  em `create_window`), hold do workload RsxSync wid 11, helpers de taskset SPU,
  cache persistente de shaders no backend D3D12 real e layout PC no
  VFS/saves/troféus (`sys_fs.c` tenta o caminho legado e depois mapeia para
  `<prefixo>/data/...`; `cellSaveData.c` usa `PS3_SAVES_ROOT`; `sceNpTrophy.c` usa
  `PS3_SAVES_ROOT/trophies`).

O runtime é independente do launcher; `scripts\run.ps1 -Runtime` o executa
direto no console.

## 3. Lift (`scripts/lift.ps1` + `sdk/ps3recomp/tools`)

Ver [`pipeline.md`](pipeline.md). Resumo:

```
EBOOT.ELF ── ppu_loader ──▶ work\meta\<stem>.{functions,image,imports,loader}.json
          ── ppu_hash ────▶ hash PPU (formato RPCS3) → lista de patches por versão
          ── ppu_lifter ──▶ work\recomp\ppu_recomp.h, ppu_recomp_*.cpp, ppu_recomp.c
          ── gen_hle_nids▶ work\recomp\ppu_hle_nids.cpp
          ── extract_spu_images ──▶ work\spu\images\*.elf
          ── build_spu_workloads ─▶ work\spu\lifted\<imagem>\spu_recomp.c, spu_workloads.c
          ── gow3_spu_extra ──────▶ work\spu\{raw,pm,tmpl}\*.bin
                                   work\spu\lifted\gow3_{raw_*,pm,tmpl_52B3E0}\spu_recomp.c
                                   work\spu\lifted\{rawmods,jobmods,tmpl}_register.c
          ──▶ work\lift-state.ini  (lido pelo launcher)
```

`work\lift-state.ini` guarda: `version`, `finished_utc`, `elf` (relativo ao
projeto quando possível), `elf_sha256`, `ppu_hash`, `patches` (1 quando o lift
saiu com a lista verificada de patches de instrução), `ppu_chunks`,
`spu_images`, `chunk_lines`, `elapsed_seconds`.

## 4. Decriptação (`tools/decrypt_self.py` + `scripts/decrypt-eboot.ps1`)

- `tools/decrypt_self.py` (MIT, de sp00nznet/twistedmetal): conversor SELF → ELF
  com `--keys <arquivo>` (ou `PS3_KEYS`), `--info` e `--selftest`. **Não contém
  chaves.**
- O caminho recomendado é usar o `EBOOT.ELF` já extraído pelo RPCS3; o
  `EBOOT.BIN` só precisa ser decriptado se for a única fonte disponível.

## 5. Decisões e limites

- **Alvo é o jogo de PS3**, não o remaster de PS4: ELF x86-64/PS4 é rejeitado na
  detecção com mensagem explícita.
- **Layout PC**: o padrão é `<pasta do jogo>\data\` (conteúdo do antigo
  `USRDIR`) + `<pasta do jogo>\saves\`; o layout de disco `game\PS3_GAME\USRDIR\`
  continua aceito (com aviso de layout alternativo). O `EBOOT.ELF` decriptado e o
  runtime compilado continuam necessários — nada de dados do jogo no repositório.
- **TITLE_IDs**: `BCUS98111` (América do Norte), `BCUS98231` (América do Norte,
  Blu-ray) e `BCES00533` (Europa, Blu-ray) são reconhecidos; qualquer outro é
  aceito com aviso, sem inventar IDs nem layouts.
- **Sem dados do jogo no projeto**: `game/` nasce vazio; `work/` e `build/` são
  gerados; `.gitignore` cobre todos.
- **Valores que variam por patch/região** (caminho do jogo, ELF, chaves,
  resolução, FPS, tempo de aquecimento, cache ligado/desligado) ficam no
  launcher/INI, não no código.
- **Recomp x emulação**: PPU é 100% recompilado (não existe interpretador PPU no
  SDK); SPU é liftado por padrão (imagens do SDK + PM/template/20 módulos brutos do
  `gow3_spu_extra.py`) e o fallback `SPU_INTERP_UNLIFTED` fica desligado — na
  v0.2.9 o jogo real executou 360 s com 0 `[spu-interp]`; HLE
  (syscalls/bibliotecas de firmware) e RSX/GCM→D3D12 permanecem do SDK porque não
  há PRX de firmware nem GPU RSX no PC — isso não é removível sem substituir o SDK
  (que é ignorado pelo git e não é editado por este projeto).
