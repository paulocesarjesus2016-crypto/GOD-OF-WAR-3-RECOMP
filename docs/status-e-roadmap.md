# Status e roadmap

## O que foi realmente verificado nesta máquina

Ambiente: Windows, 16 núcleos, ~20 GB RAM livre, `clang-cl` portátil
(`%LOCALAPPDATA%\AllStarsPort\LLVM`) + `%LOCALAPPDATA%\AllStarsPort\MSVC\env.bat`,
CMake/Ninja em `C:\mingw64\mingw64\bin`, SDK `ps3recomp v0.20.0` (SHA-256
`143CB6B9…60246`).

| Item | Resultado |
|---|---|
| `scripts\setup.ps1` | `.venv` criado; `capstone construct tabulate tqdm pycryptodome` instalados e importados ("dependencias ok") |
| Smoke do SDK (`make_smoke_elf.py` → `lift` sintético → `build-runtime.ps1` → executar) | Lift do smoke gerou `work\smoke-lift\{ppu_recomp.h, smoke_recomp.c}`; runtime compilou (175/175 alvos, ~3 min) em `build\smoke-runtime\Gow3Recomp.exe`; execução real: backend **D3D12** inicializou na RTX 3060, 3 frames renderizados, `[smoke] PASS`, código de saída 0 |
| `scripts\lift.ps1` — caminho de erro | Com um ELF mínimo sem funções (`work\smoke\smoke.elf`): `ppu_loader` OK e `ppu_lifter` retorna "No functions found"; o script trata e mostra a mensagem sem stack trace |
| `scripts\lift.ps1` — caminho de sucesso | Testado com um EBOOT.ELF real de PS3 de outro título (PlayStation All-Stars Battle Royale, 13,2 MB, só para validar o pipeline) usando `-FunctionsJson` com 12 funções, `-ChunkLines 10000 -Jobs 4 -NoSpu`. Resultado na seção "Validação do lift" abaixo |
| `scripts\build-launcher.ps1` | `build\launcher\Gow3Launcher.exe` (v0.2.3, 15.675.392 bytes / 15.308 KB; 12 fontes) compilado e linkado sem erros nem warnings; embute `launcher\assets\music.mp3` (`RCDATA 101`), `launcher\assets\hero.jpg` (`RCDATA 102`) e `scripts\update.ps1` (`RCDATA 103`) via `llvm-rc`; `hero.jpg` também é copiada para `build\launcher\assets\` |
| `Gow3Launcher.exe --self-test` | **108 passaram, 0 falharam** (eram 78 na v0.2.2; ver `work\logs\selftest.txt`; o arquivo é gerado de novo a cada execução) |
| Interface do launcher | Executada de verdade com `--game` apontando para jogos sintéticos locais e sem jogo; as 5 seções foram capturadas via `PrintWindow` (Início, Mods / Dublagem, Configurações, Gráficos, Atualizações), revisadas visualmente, e os cliques de troca de aba, resolução, atualização, toast e fechar foram exercitados por mensagens Win32. O hover não foi comprovado por `PostMessage` (o `TrackMouseEvent(TME_LEAVE)` dispara `WM_MOUSELEAVE` porque o cursor físico não está na janela) — a validação de hover com cursor real não foi feita. O EXE final v0.2.3 copiado sozinho para uma pasta vazia (só `Gow3Launcher.exe`, sem `hero.jpg` nem `assets\`) mostrou, via `PrintWindow`, a arte do Kratos embutida (`RCDATA 102`), o botão **MÚSICA** aceso e as 5 abas (0..4) renderizadas; a versão 0.2.3 aparece no rodapé |
| Otimização de shaders, FPS e SPU (v0.2.3) | Launcher e runtime como descritos abaixo. Teste E2E com um **runtime falso** (substitui `build\runtime\Gow3Recomp.exe` numa pasta temporária; não é o runtime real): 1) tile **144 FPS** gravou `fps=144` no `launcher.ini`; 2) **Otimizar agora** gravou `status=running` e `seconds=60` em `work\shader-opt-state.ini`, o processo filho recebeu `GOW3_FPS=144`, `GOW3_WARMUP_SECONDS=60`, `GOW3_SHADER_CACHE_DIR=...\work\shadercache`, sem `RSX_NO_SHADER_DISK_CACHE`, `PS3_TITLE=God of War III (otimizando shaders)` e os argumentos ELF/VFS; o log teve `[warmup] complete seconds=60 frames=8640` e `[quit] requested`; o estado final ficou `status=ok`, `frames=8640`, `cache_files=6`, `cache_vs=3`, `cache_ps=3`, `cache_bytes=720`, `elf_sha256` batendo, com 6 `V_*.bin`/`P_*.bin` em disco; 3) **JOGAR** normal passou `GOW3_FPS=144`, o cache e `PS3_TITLE=God of War III`, sem `GOW3_WARMUP_SECONDS`; 4) cache desligado gravou `shader_cache=0` e o runtime recebeu `RSX_NO_SHADER_DISK_CACHE=1` com `GOW3_SHADER_CACHE_DIR` vazio; 5) tempo de aquecimento ciclou 60→120 s; 6) com o runtime falso saindo com código 3 antes do marcador, o estado ficou `status=error` ("código 3"), o log mostrou `WARMUP=120` sem `[warmup] complete`, e a UI mostrou **INCOMPLETA** / **Otimizar agora**; 7) **Limpar cache** removeu os 6 binários e o `shader-opt-state.ini`, voltando a **NÃO FEITA** e mantendo 120 s; 8) o tile **240 FPS** gravou `fps=240` e o tile **60 FPS** voltou para `fps=60`. O `runtime/main.cpp` compilou para objeto com `clang-cl /c /O2 /W3 /MD` (código 0, `main.obj` 18.669 bytes) contra os headers do SDK com um `ppu_recomp.h` fictício — **não foi linkado nem executado**; portanto o relógio de quadros com QPC/timer de alta resolução, o `D3D12_VSYNC=0` automático e o desligamento de `SPU_INTERP_UNLIFTED` não foram exercitados em execução real |
| Atualizações do launcher (`update.cpp`, `scripts\update.ps1`) | `scripts\update.ps1` passou no parser do PowerShell e é ASCII puro. Verificação real contra a API do GitHub (release v0.2.1): `-Check` gravou `status=ok`, `latest=0.2.1`; o EXE v0.2.2 standalone fez a checagem automática ao abrir e gravou `work\update-state.ini`. Cliques via `PostMessage` na seção **Atualizações**: **Verificar agora** repetiu a consulta (novo `checked_utc`), o toggle gravou `update_check=0` no `launcher.ini` e a captura mostrou o toast "Você está na versão mais recente (v0.2.2)". Fluxo completo **Check → Download → Apply → restart** testado com servidor HTTP local e `GOW3_UPDATE_API` (release simulada v0.2.3): estado `tag=v0.2.3`, clique em **Baixar e atualizar**, `result.ini` com `status=ok` e SHA-256 correto, `apply.log` com `status=ok`, EXE alvo com o hash do pacote, processo antigo encerrado e nova instância iniciada do EXE atualizado. Caminho de erro de rede do `-Check` também testado (`status=error`, código 1). Na publicação da v0.2.3 o fluxo real foi exercitado: o EXE v0.2.2 baixado da release do GitHub detectou a v0.2.3 (`ATUALIZAÇÃO DISPONÍVEL`), o clique em **Baixar e atualizar** baixou o novo EXE + `SHA256SUMS.txt`, conferiu o SHA-256 (idêntico ao asset publicado `925a3dca…f609ff1a`), gravou `result.ini`/`apply.log` com `status=ok`, o processo antigo saiu e a nova instância v0.2.3 abriu (capturas via `PrintWindow` antes e depois) |
| Música de fundo (`music.cpp`, embutida) | Faixa `launcher\assets\music.mp3` (14.347.385 bytes, 8 min 39 s) embutida no EXE como `RCDATA 101`. Teste isolado com o recurso do EXE: `EmbeddedPath` extraiu um arquivo com SHA-256 idêntico ao MP3, `Start` retornou 1, MCI reportou `playing` com posição 1447 ms após 1,5 s, `Shutdown` apagou o temporário; com um WAV sintético de 600 ms, `Tick` reiniciou a faixa ao terminar. No launcher com o arquivo externo escondido: botão **MÚSICA** aceso (faixa embutida), alternar desligou/religou e gravou `music=0/1` no `launcher.ini`, e o temporário `%TEMP%\gow3-recomp-bgm-<pid>.mp3` existiu durante a execução e foi removido ao fechar |
| `scripts\decrypt-eboot.ps1` / `tools\decrypt_self.py` | Não executado com um SELF real (não há EBOOT.BIN de GOW3 nem arquivo de chaves nesta máquina). O script foi apenas verificado por análise estática e parse do PowerShell |

### v0.2.4 — executado com o dump local de God of War III

O dump do jogo (fornecido pelo usuário, fora do repositório) foi liftado e
executado nesta máquina. O que foi verificado de fato:

| Item | Resultado |
|---|---|
| Lift real (`work\lift-state.ini`) | `elf_sha256=fc8e9fae76de774127992689f2336185468ed4fc0ca97e5dafdef11d22fe18ef`, `ppu_chunks=80`, `spu_images=8`, `elapsed_seconds=341`. As 8 imagens SPU de workload foram extraídas/liftadas em `work\spu\lifted` (imagens 1..8) e o PM SPURS do jogo (`gow3_pm_wwsjob`, 195 funções, entry em LS 0xA00) foi registrado como `image 90` em `work\spu\lifted\jobmods_register.c` |
| Build real do runtime | `clang-cl` + Ninja com `PS3RECOMP_FFMPEG_RUNTIME=ON` (headers em `work\ffmpeg`), 165 alvos; `[ffmpeg] libavcodec 63.37.100 loaded` no boot. Com o SDK pristino + `scripts\patches\gow3recomp-v0.20.0.patch` o build incremental levou 57 s e o binário final tem 118.502.912 bytes |
| Boot do jogo | `cellGame_init_from_paramsfo` lê `PARAM.SFO` do dump; `cellGcm`/D3D12/`cellVideoOut`/`cellPad`/troféu inicializam; SPURS/PM (image 90) e as imagens 1..8 executam; a LFQueue PPU→SPU do jogo (consumidor na imagem 4) foi destravada pelo override HLE em `runtime\stubs.cpp` (`_cellSpursLFQueueInitialize`/`_cellSpursLFQueuePushBody` + wake do consumidor parked). Execuções de 125–200 s: 0 `EventFlagWait BLOCKED` |
| Vídeo (v0.2.4) | Sem FFmpeg o `cellVdec` ficava em modo dummy e devolvia quadros pretos; com FFmpeg real a primeira sequência da intro decodificou 330 quadros 1280×720 (`GetPicture #330`, `EndSeq`, `Close`) e uma segunda sequência abriu (`Open`/`StartSeq`). `VDEC_PICLOG` mostra 1280×720 tipo 1, matriz 1 |
| Escala e cena 3D (v0.2.4) | `CELLMARK_DUMP` (1600×900) antes do patch: conteúdo 1280×720 só no canto superior esquerdo; depois do patch: quadros de vídeo e cartelas preenchem 1600×900 com aspecto preservado (bbox de conteúdo em (0,0)–(1599,899)); após a intro aparecem quadros 3D in-engine (~185–189 draws/quadro, cena da tempestade) em 1600×900 — inspecionados visualmente em BMP→PNG. Observados: 2ª sequência de vídeo (`Open`/`StartSeq`), nova cena 3D (112+ quadros) e um 3º `Open`/`StartSeq` perto de 2920 presents (~190 s) |
| Progressão observada (log, 200 s) | 0..986 apresenta preto (boot/carregamento); 987 `Open` do 1º vídeo; 993–1004 quadros com 149–424 draws (transição); 1006+ vídeo (9 draws/quadro); 2391 `EndSeq`, 2392 `Close`; 2398–2418 quadros pretos de transição; 2410–2706 2ª sequência de vídeo (7 draws/quadro); 2712–2932 cena 3D in-engine (185–189 draws); 2922 3º `Open`/`StartSeq`; depois quadros de 6–71 draws. Em 200 s foram ~3143 presents; nenhum deadlock |
| SDK pristino + patch | `apply-sdk-patches.ps1` verificado: `git apply` ida (sobre SDK pristino) produz exatamente o SDK atual e volta ao pristino (`-R --check`); todos os logs TEMP de depuração foram removidos do SDK antes do patch (o patch final toca só 4 arquivos) |
| `GCM_PARK_GRACE_MS` | Padrão passou a ser 3000 ms definido em `runtime/main.cpp` quando a variável não está no ambiente (execuções de 200 s sem definir a variável no ambiente confirmaram o boot até a cena 3D) |
| Launcher v0.2.4 | Recompilado sem erros nem warnings (15.675.392 bytes, SHA-256 `b045bcbff5c897326b2d72bfd466aec1ac535bb19bf74365ada0572076bf38ab`); `--self-test`: **108/108** passando |

Ainda **não** verificado com o jogo real: jogabilidade além da intro (menus,
gameplay, áudio, save), taxa de FPS/frametime e uso de GPU/CPU/VRAM/RAM, e a
execução pelo fluxo da interface do launcher (o runtime real foi executado
diretamente; os testes de UI/FPS/cache do launcher continuam usando runtime
falso).

### v0.2.5 — janela do jogo imediata e boot limpo

| Item | Resultado |
|---|---|
| Causa do "só fica carregando" | O launcher criava o runtime com `STARTUPINFO.wShowWindow=SW_HIDE` (`SpawnLogged`); a janela D3D12 (`ps3recomp_d3d12`) nascia oculta e o launcher ficava na tela inicial mostrando o log. Corrigido em duas camadas: `LaunchRuntime` usa `SW_SHOWNORMAL` (workers PowerShell continuam `SW_HIDE`) e o patch do SDK força `ShowWindow(hwnd, SW_SHOW)` + `SetForegroundWindow(hwnd)` em `create_window()` |
| Launcher: JOGAR | Ao acionar `ID_PLAY`, o launcher se minimiza (`ShowWindow(hwnd, SW_MINIMIZE)`); o `WM_TIMER` (250 ms) procura a janela `ps3recomp_d3d12` do PID do runtime (`EnumWindows`), mostra se estiver oculta e chama `SetForegroundWindow`; quando o runtime termina, restaura e foca o launcher. O aquecimento de shaders (`optimizing`) continua oculto |
| Runtime lançado oculto (`-WindowStyle Hidden`, condição do bug) | `Gow3Recomp.exe` iniciado com `SW_HIDE` + `CELLMARK_BLINKDBG=1` (1600×900): janela criada e `IsWindowVisible=True` em **0,17 s** (outra execução: 0,42 s); 1º `[PRESENT]` em **1,11 s**; 1º `[cellVdec] Open(codecType=0)` e `[ffmpeg] libavcodec 63.37.100 loaded` em **14,89 s**; captura `PrintWindow` em 45 s mostra quadro de vídeo (PNG 127.806 bytes; em 25 s ainda preta/transição) |
| Fluxo real do launcher (v0.2.5) | `Gow3Launcher.exe --game "J:\JOGOS PC PORT\God of War III"` aberto de `gow3-recomp`; `JOGAR` disparado por `PostMessage(WM_KEYDOWN, VK_RETURN)` na seção Início. Runtime (PID filho) criado e janela `ps3recomp_d3d12` visível **0,22 s** após o acionamento; launcher minimizado (`IsIconic=True` em 1,2 s) e restaurado após `Stop-Process` no runtime (`IsIconic=False`, `IsWindowVisible=True`, captura `after` 814.251 bytes); capturas `PrintWindow` da janela do jogo em 5/20/40/60 s: 10.572 / 10.611 / **2.052.545** / 309.662 bytes (quadro de vídeo em 40 s). Log `work\logs\runtime-20270101-204623.log` (60 s): 316.845 bytes, 4.230 linhas, `[cellVdec] Open` + `[ffmpeg]` + `StartSeq`, 0 `BLOCKED`, 0 linhas de erro. O foco em primeiro plano (`GetForegroundWindow`) **não** foi confirmado nessa sessão automatizada (processo iniciado sem foco interativo; `fgGame=False`); a janela ficou visível e o minimizar/restaurar funcionou |
| Boot limpo (instrumentação TEMP removida do lift) | Foram removidos dos fontes liftados não versionados (`work\spu\lifted\spu_0002_at_003FE100\spu_recomp.c` e `work\spu\lifted\gow3_pm\spu_recomp.c`) os blocos `GOW3TMP`/`w8tr`/`w8wd2`/`w8dbg`/`w8dec` e `G2DBG TEMP`/`pmdbg`/`pm29d8`/`pm2a18`/`pm36e0` (com `fflush(stderr)` por linha). Na v0.2.4 o stderr de 200 s tinha 3.556.832 bytes / 29.717 linhas, incluindo 15.003 `[w8tr]`, 5.000 `[pm36e0]`, 150 `[w8dbg]`, 150 `[w8dec]`, 120 `[w8wd2]` e 2 `[pm29d8]`; no boot limpo o stderr de 25 s tem 131.851 bytes / 1.842 linhas e o de 55 s tem 174.104 bytes / 2.439 linhas, com **zero** desses marcadores. A estimativa anterior de ~40–50 s até o 1º vídeo caiu para **14,89 s** até o `Open` (medido na execução de 25 s; observação: a v0.2.4 não tinha timestamp por linha, então o valor antigo era estimativa por relógio, não medição exata) |
| Build do runtime v0.2.5 | Rebuild completo com `scripts\build-runtime.ps1` (clang-cl + Ninja, 104 alvos, **15 min 51 s**): `build\runtime\Gow3Recomp.exe` 118.479.872 bytes (113,0 MB), SHA-256 `366c7138307bd9dcfaf1cea4e68138947837449f59deead0a953d49cd9ea6460`; FFmpeg 3 DLLs copiadas. `apply-sdk-patches.ps1`: patch regenerado (11.254 bytes, 4 arquivos) com `git apply` ida e volta conferido byte a byte contra o SDK pristino |
| `build-runtime.ps1` em pasta copiada | O script agora detecta `CMakeCache.txt`, `build.ninja` ou `cmake_ninja_workdir` apontando para outra pasta, apaga cache/ninja/CMakeFiles e reconfigura do zero (antes o CMake falhava com "does not match the source ... used to generate cache" / "current CMakeCache.txt directory ... is different"). Exercitado na cópia `Desktop\Nova pasta (2)`: cache/ninja antigos (com caminhos de `gow3-recomp`) detectados, removidos e configure refeito com os caminhos da própria pasta; build completo dos 170 alvos em **3 min 10 s** gerou `Nova pasta (2)\build\runtime\Gow3Recomp.exe` (118.479.872 bytes, SHA-256 `cb033ab7a0607aaff955ebbd17991f6b0c318eb4f810fe000393f3f1d307ee73`). Execução real na pasta: lançado oculto, janela visível em 0,19 s, 1º `[PRESENT]` em 1,45 s, 1º `[cellVdec] Open` + FFmpeg em 15,57 s, stderr 126.122 bytes / 1.743 linhas em 20 s, zero marcadores de depuração |
| Música MCI x janela minimizada (`music=1`) | No teste da pasta `Nova pasta (2)` com o `launcher.ini` do usuário (`music=1`), o MCI (`mpegvideo`) reativava/restaurava a janela do launcher durante o jogo (`IsIconic` alternava True/False em ~9,7 s/12,5 s; com `music=0` ficava estável). Fix: ao iniciar o jogo o launcher fecha a música (`music::Stop()`) mantendo `settings.music=1`, e ao encerrar o runtime religa a faixa (`music::Start`) depois de restaurar a janela. Reverificado com `music=1` no `Gow3Launcher.exe` da raiz de `Nova pasta (2)`: runtime criado e janela visível em **0,21 s**, launcher minimizado (`IsIconic=True` em 1,1 s) e assim em 5,1 s e 20,1 s; após `Stop-Process` no runtime, launcher restaurado (`IsIconic=False`, `IsWindowVisible=True`, `GetForegroundWindow` = launcher) e captura `after` gerada. O log de 24 s (`runtime-20270101-205833.log`, 176.337 bytes / 2.437 linhas) não tem marcadores de depuração |
| Launcher v0.2.5 | Recompilado sem erros nem warnings (12 fontes): `build\launcher\Gow3Launcher.exe` 15.676.928 bytes (15.309 KB), SHA-256 `38ac48d3f135599384db3c16369486c366a28fd071a15be8c2078f899b1aaca0`; `--self-test`: **108/108** passando. Cópia atualizada em `gow3-recomp` (`build\launcher`, raiz) e `Nova pasta (2)` (`build\launcher`, raiz), com `build\runtime\Gow3Recomp.exe` v0.2.5 em ambas |
| Limitação honesta | O foco em primeiro plano após clicar JOGAR não foi confirmado em teste automatizado sem desktop interativo; o clique físico do mouse também não foi usado (o atalho `Enter`/`VK_RETURN` dispara o mesmo `OnAction(hwnd, ID_PLAY)`). Continua não verificado: gameplay além da intro, menus, áudio, save, FPS/frametime e uso de GPU/CPU/VRAM/RAM |

### v0.2.6 — layout PC, patches visuais (1.03) e cache de shaders no backend real

| Item | Resultado |
|---|---|
| Lift 1.03 com patches (`scripts\lift.ps1` + `scripts\ppu_hash.py` + `scripts\patches\ppu-insn-patches-1.03.json`) | O `EBOOT.ELF` local tem PPU hash `19724fde16a5b111b7b4d2a065f5dccaf8e01962` (bloco 1.03 do `patch.yml` do RPCS3; o `PARAM.SFO` é BCUS98111 01.00) e SHA-256 `fc8e9fae76de774127992689f2336185468ed4fc0ca97e5dafdef11d22fe18ef`. Re-lift completo com `-Jobs 4`: `LIFT_EXIT=0`, `elapsed_seconds=301`, `patches=1`, log do lifter com `insn-patches: 3`; `work\recomp` tem 80 chunks; 78 arquivos idênticos ao backup anterior (mesmo mtime) e 4 diferem (`ppu_hle_nids.cpp` com `cellVideoOut_get_current_resolution`, `ppu_recomp_003.cpp` com guards de DoF/MB e `ppu_recomp_004.cpp`/`ppu_recomp_013.cpp` com o guard de MLAA; 2 funções em 013). Grep confirma os 3 blocos `/* insn patch ... */`. `lift.ps1` só passa a lista quando o hash é o 1.03; `-NoSpu` agora conta as imagens já extraídas para o `spu_images` do estado. |
| Patch do SDK | `scripts\patches\gow3recomp-v0.20.0.patch`: 27.914 bytes, **7 arquivos** (412 inserções, 20 remoções): `cellVideoOut.c`, `rsx_d3d12_backend.c`, `cellSpurs.c`, `spu_workload.c`, `sys_fs.c` (fallback `ps3_vfs_ps3game_fallback` tenta o caminho legado e depois mapeia `/PS3_GAME/USRDIR/`, `/PS3_GAME/`, `/USRDIR/` e sufixos para `<prefixo>/data/...` se existir), `cellSaveData.c` (`PS3_SAVES_ROOT`), `sceNpTrophy.c` (`PS3_SAVES_ROOT/trophies` com fallback `PS3_GAMEDATA_ROOT`). Validado: `git apply --check`/aplicação em cópia pristina do zip do SDK gera árvore idêntica byte a byte à de `sdk\ps3recomp`; `apply-sdk-patches.ps1` responde "ja aplicado" no SDK atual. O cache de shaders do backend D3D12 real (`rsx_d3d12_backend.c`) usa o formato `3GSC` (cabeçalho magic/versão/stage/tamanhos/hash + fonte HLSL para conferência), nomes `V_<hash16>_<len8>.bin`/`P_<hash16>_<len8>.bin`, `VP_FP_CACHE=2048` em memória permanece. |
| Build do runtime v0.2.6 | `scripts\build-runtime.ps1`: `BUILD_EXIT=0`; `build\runtime\Gow3Recomp.exe` **118.486.016 bytes** (113,0 MB), mtime 01/01/2027 22:32:01, SHA-256 `9f1248a1c46979f1fd1ad5a2f6beb05747fb1b1ebb235522a90f8699d331af1d`; sem a string `spin2eb0` no EXE. O build anterior (22:26:31) estava contaminado por um `ppu_recomp_005.cpp.obj` obsoleto com instrumentação de diagnóstico; o objeto foi apagado, o chunk recompilado (`[1/3] Building CXX ... ppu_recomp_005.cpp.obj; [2/3] Linking`) em 01:41 e o EXE antigo substituído. |
| Harness PC (120 s) — layout e boot | Raiz `...\Temp\opencode\v23\pcroot` com junção `data` → `J:\...\PS3_GAME\USRDIR`, `saves\` e `PARAM.SFO` na raiz; runtime iniciado com `<pcroot>\data\EBOOT.ELF <pcroot>` e `GOW3_PATCH_DOF=1;GOW3_PATCH_MLAA=1;GOW3_PATCH_MB=1;PERF=1;AUDIO_RATE=1;PS3_MUTE=1;AUDIO_PEAK=1;AUDIO_WAV=work\audio_pcA.f32;GOW3_SHADER_CACHE_DIR=work\shadercache_pcA`. Log: `[boot] shader cache: work\shadercache_pcA`, `[boot] PC layout: data=.../pcroot/data saves=.../pcroot/saves`, `[boot] VFS root: .../pcroot`, `[boot] layout: PC (data/ + saves/)`, `[boot] patches: DoF=1 MLAA=1 MotionBlur=1`, `[cellGame] title id from PARAM.SFO ('.../pcroot/PARAM.SFO'): 'BCUS98111'`. Janela visível em 0,18 s; 1º `[cellVdec] Open` + FFmpeg em 14,74 s; `saves\trophies` criado; **0** ocorrências de `spin2eb0` e de `CreateTask` no stderr (o stdout tem CreateTask pontual, ~4/s, sem loop). Capturas `PrintWindow` (1600×900): 25 s tela escura em transição (FPS 23,26, draws 6), 45 s logo da Santa Monica Studio (FPS 26,57, draws 6), 95 s / 105 s / 115 s tela de calibração in-engine com barras de cor R/G/B/cinza, setas e slider (FPS 1,31–1,32, draws 166–171). |
| Cache de shaders: frio × quente (120 s cada) | **Frio** (`work\shadercache_pcA` removido antes): `[shader-disk-cache] (d3d12) enabled dir='work\shadercache_pcA' version=1`; contadores finais impressos `hits{vs=0 ps=8} misses{vs=23 ps=39} writes{vs=23 ps=39} rejects=0`; 62 arquivos `V_*/P_*.bin` (594.175 bytes); `[PERF]` 1º bloco 3D: `pso 0.13s 2% 2030 calls 7 MISS 1061KB hashed`, blocos seguintes `pso 0.00s 0 MISS`. **Quente** (cópia do cache de pcA para `work\shadercache_pcW`): `hits{vs=23 ps=32} misses{vs=0 ps=9} writes{vs=0 ps=9} rejects=0` (23 VS e 32 dos 39 PS de pcA vieram do disco; os 9 PS novos são da progressão da cena), 71 arquivos (671.109 bytes); 1º bloco 3D `pso 0.01s 0% 1390 calls 7 MISS` e 4,56 fps contra 3,19 fps no frio; depois os dois runs ficam em ~1,3 fps. `rejects=0` nos dois. |
| Desempenho da cena 3D (medido, limitado) | `[PERF]` (intervalo de 20 quadros) na tela de calibração: frio `1.30–1.32 fps`, quente `1.26–1.31 fps`; `tex 0.02–0.05s (0%, ~25.000 chamadas/20 quadros)`, `render_frame 0.05–0.09s (0–1%)`, `prepass 0.04–0.08s (0–1%)`, `pso 0.00s 0 MISS`, **`guest 15.1–15.8s (99–100%)`**. Amostra do processo nesse trecho (`Get-Process` 5 s): **4,44 núcleos** de CPU, 60 threads, 794 MB de working set. O gargalo é o código do convidado (PPU/SPU recompilados e esperas), não o render D3D12; a v0.2.6 não reduz esse tempo. Fase de vídeo: `[PERF]` 24,6–28,3 fps, `guest 99%`, `render_frame 0.01 s`, `pso 0.00 s 0 MISS`; boot → 1º vídeo 14,7–14,9 s. |
| Áudio (medido) | `[audio-rate]` a cada 5 s em 120 s: 189.4 / 187.6 / 187.4 / 187.6 blocks/s (tempo real 187.5), `dropped 0 frames/s`, `underruns 0`, `device buf 2880`, `holes 0+0`; durante a intro `silent 97.7% → 90.0–90.4%` com `holes 22..94+0` e depois volta a `silent 100.0%, holes 0+0`. `work\audio_pcA.f32`: 119,43 s (f32 estéreo 48 kHz, 45.862.912 bytes); som só de ~20–53 s (pico 0,3123; RMS 0,0144 em 27–53 s; L≠R; maior degrau entre amostras 0,2848), silêncio antes e depois (a tela de calibração não alimentou o port nos 120 s). Nenhuma mudança de código de áudio na v0.2.6. |
| Harness legado (35 s) + patches desligados | `-Elf J:\...\PS3_GAME\USRDIR\EBOOT.ELF -Vfs "J:\JOGOS PC PORT\God of War III"` com `GOW3_PATCH_*=0`: `[boot] VFS root: J:/JOGOS PC PORT/God of War III`, `[boot] layout: PS3 legado (PS3_GAME/USRDIR)`, `[boot] patches: desativados (DoF=0 MLAA=0 MotionBlur=0)`, `[cellGame] title id from PARAM.SFO ('J:/.../PS3_GAME/PARAM.SFO'): 'BCUS98111'`, janela em 0,18 s, 1º `[cellVdec] Open`/FFmpeg em 14,68 s, cache `work\shadercache_legL` habilitado e captura em 25 s (FPS 8,00, draws 9). |
| Guarda de versão dos patches (6 s) | Cópia do EBOOT em `Temp\opencode\v23\EBOOT_badpatch.elf` com as 3 palavras originais trocadas por `0x60000000` nos offsets de arquivo 0x1B14AC (`0x1C14AC`), 0x22137C (`0x23137C`) e 0x1B57E4 (`0x1C57E4`), rodada com `GOW3_PATCH_*=1`: `[boot] patches: EBOOT nao e a versao 1.03 esperada - patches desativados` e boot segue normal (`dispatching entry OPD 0x0050DDC8`). |
| Launcher v0.2.6 | Recompilado sem erros nem warnings (12 fontes): `Gow3Launcher.exe` **15.697.408 bytes** (15.330 KB), SHA-256 `58ffd3b084a2d3114ef5f4ff6feeb3bdfcb068d22e9946ab8dde5a78d20763a7`; `--version` embutido mostra `0.2.6`. `--self-test` (relatório via `Start-Process` com caminho entre aspas): **124 passaram, 0 falharam** (novos: layout PC/legado, round-trip `patch_dof`/`patch_mlaa`/`patch_mb`, `ppu_hash`/`patches` no lift-state, AppState PC). UI executada com pasta sintética em layout PC (`data\EBOOT.ELF` + `saves\`): capturas `PrintWindow` de Início (chips `PC`/`data\ + saves\`, "EBOOT.ELF encontrado em data\", rodapé `GOW3-RECOMP 0.2.6`), Configurações ("Contém data\ ... e saves\ ...", caminho Saves `...\game\saves`) e Gráficos (cartão **APRIMORAMENTOS VISUAIS (PATCHES)** com 3 toggles, mini painel `Patches 3 ativos`); cliques `PostMessage` em (471,643)/(642,643)/(813,643) gravaram `patch_dof=1`, `patch_mlaa=1`, `patch_mb=1` no `launcher.ini`, e novo clique em (471,643) gravou `patch_dof=0`; o aviso de rodapé "Sem Motion Blur: LIGADO (vale na próxima vez ...)" apareceu. |
| Limitação honesta (v0.2.6) | A tela 3D alcançada em ~95 s é a calibração inicial (sem input automatizado para avançar); a taxa de ~1,3 fps nessa cena é limitada pelo código do convidado (~4,4 núcleos ocupados) e **não** foi resolvida nesta versão. O cache de shaders elimina recompilação de DXBC no 1º bloco (pso 0,13 s → 0,01 s), não o gargalo de CPU. Não foram verificados gameplay, menus, saves, áudio de gameplay nem FPS acima do medido. O `launcher.ini` de teste foi uma pasta temporária; a validação do fluxo JOGAR com o runtime real continua a da v0.2.5 (não repetida aqui). |

### v0.2.7 — dispatch liftado dos job modules SPU do WwsJob (correção sem abrir o jogo)

Pedido: corrigir o travamento/baixa taxa (~1,3 fps na cena 3D da v0.2.6) **sem abrir o jogo**. Tudo abaixo foi feito por análise estática, logs já existentes em `Temp\opencode\v23`, build e `--self-test`; **nenhuma execução do jogo foi feita nesta versão**.

| Item | Resultado |
|---|---|
| Diagnóstico (logs existentes) | `run_atom1.err.log`: o PM WwsJob (`img=90`, `policy_mode`) carrega código do EBOOT para o LS com GETs diretos — 5 cargas, cada uma com 9 chunks `cmd=0x40` de `ea=0x004B6200`→`lsa=0x04000` (`0x4000` B) até `ea=0x004D6200`→`lsa=0x24000` (`0x3400` B), `tag=1`, `0x23400` B no total. `ea=0x004B6200` = vaddr da EBOOT (file off + `0x10000`) em `0x4A6200`, início do `PT_LOAD` (off `0x80`) do ELF `spu_0005_at_004A6180.elf` (**imagem 6**, `vaddr=0x4000`, `filesz=0x22580`, `memsz=0x23130`); os bytes da EBOOT nesse trecho são idênticos aos do ELF. `run_pcW.err.log`/`run_all1.err.log`: `[spu-smc] img=90` em `pc=0x040A0 word 0x01A00452` (`rdch`, `steps=8` → alvo do salto = `0x4080`, entry da imagem 6), `0x1EC1C 0x040001F1`, `0x1ECC4 0x3FE1018F`, `0x1EDAC 0x040001C7`, `0x1EE8C 0x3EC0285E` — todos só existem nesses endereços/bytes na imagem 6. `[mfc] REJECTED malformed transfer ... img=90 pc=0x08734 cmd=0x40 size=0` (8×) não foi alterado: a palavra em `0x8734` da imagem 6 é `cwd` (não `wrch`), compatível com pc do momento do flush da fila MFC, não com o emissor. `[samp]` de `run_all1` (t=98234 ms, 515 amostras do exe): `spu_interp_run_until` domina os RVAs quentes (+0x4220 25, +0x3A00 16, +0x4200 12, +0x4370 10, +0x42E0 9, +0x42B0 8, +0x41D0 6, +0x3A10 4, +0x4E90 4 ≈ 100+), e o PPU aparece girando em `func_002E7C10`/`func_002EB0A8` esperando os contadores que o PM atualiza ao concluir jobs. |
| Causa | O PM (contexto `image_id=90`) só tem a tabela liftada da imagem 90 (`gow3_pm`, funções em `0xA00..0x38FF` + trampolim `0x3FEC0`). Ao saltar para o job module carregado em LS `0x4000+`, `spu_lifted_lookup`/`spu_lifted_lookup_full` não encontra função (imagem 90 não cobre `0x4000+`) e o dispatch cai no micro-passo (`spu_smc_microstep`), que não conhece os opcodes do job module e chama `spu_interp_run_until` — o corpo do job roda interpretado (lento) e o PPU espera. O SDK já tinha o registro de overlays de código residente (`spu_overlay_register_region`, `spu_overlay_note_get`, slots `resident_code[4]` consultados antes de `resident_task`/`resident_ovl`/`image_id`), mas o port GoW3 não registrava nenhum. |
| Correção (`runtime/stubs.cpp`) | Em `ps3_load_prx_modules()`, antes do entry point, registra os 4 job modules do PM como overlays de código residente com `spu_overlay_register_region(content_ea, span, image_id)`: imagem 5 `0x004A3780 + 0x12160`; imagem 6 `0x004B6200 + 0x22580`; imagem 7 `0x004D9100 + 0x16950`; imagem 8 `0x004F0080 + 0x076A0` (`content_ea` = EBOOT vaddr do 1º GET / início do `PT_LOAD`; `span` = `p_filesz`; os lifts usam o `vaddr=0x4000` do ELF, que é o `lsa` onde o PM carrega). O primeiro GET de cada carga (`ea == content_ea`, `lsa == 0x4000`) marca o slot `resident_code[0]` do contexto PM com `{lsa=0x4000, size=span, source_ea=content_ea, image_id}`; chunks seguintes contíguos preservam o slot; GETs de dados do PM acima do span não o limpam. Dispatch de qualquer `pc` em `[0x4000, 0x4000+span)` resolve pela tabela da imagem correspondente (funções liftadas já compiladas no exe). `GOW3_SPU_OVERLAYS=0` desliga para A/B. Nenhum patch novo no SDK; `scripts\patches\gow3recomp-v0.20.0.patch` não mudou. |
| Validação estática da correção | ELF64 big-endian da EBOOT: `LOAD off=0 vaddr=0x10000 filesz=0x4E7CE0`; para as 4 imagens, bytes da EBOOT em `content_ea..content_ea+span` idênticos ao `PT_LOAD` do ELF em `work\spu\images` (`elf_ok=True`). Simulação em Python do `spu_overlay_note_get` sobre os 352 DMAs do PM em `run_atom1`: os únicos 45 GETs que cruzam `[0x4000,0x26580)` são os 5 conjuntos de 9 chunks da imagem 6 (mais nada); o slot `(lsa=0x4000, span=0x22580, source_ea=0x004B6200, image_id=6)` é marcado nas 5 cargas e nunca é limpo; os GETs de dados do PM (`0xC00`, `0xD00`, `0x27400+`, `0x3B000..0x3DF80`) ficam fora do span. Conferido no `spu_0005_at_004A6180` que a tabela tem 1645 entradas, todas dentro de `0x4000..0x26580` (max `0x26574`), incluindo `0x4080` (entry do job). |
| Build runtime v0.2.7 | `scripts\build-runtime.ps1`: `exit=0` em 00:04 (incremental: `stubs.cpp.obj` + link); `build\runtime\Gow3Recomp.exe` **118.486.528 bytes** (113,0 MB), mtime 02/01/2027 00:27:30, SHA-256 `a8f16193890296edb1b7a38e343ffcfe4ed50cf2d0771ff7f74af8df6cb00da5`; strings `[gow3-ovl]`/`spu_0005_at_004A6180` presentes no EXE. |
| Launcher v0.2.7 | `launcher\src\update.cpp` `CurrentVersion()` `0.2.6` → `0.2.7`; `scripts\build-launcher.ps1` `exit=0` em 00:25 (12 fontes); `Gow3Launcher.exe` **15.697.408 bytes** (15.330 KB), SHA-256 `00167de84a402a24ca620da19222fc3e42a8bba5ed7e3827f6be9d78f860eebb`; `--self-test`: **124 passaram, 0 falharam** (relatório em `Temp\opencode\v23\selftest_v27b.txt`). |
| Limitação honesta (v0.2.7) | **O jogo não foi aberto** nesta versão (pedido explícito). Não há FPS, tempo de quadro nem verificação de gameplay medidos após a correção; o ganho esperado (remoção do interpretador no corpo dos jobs do PM) é inferido dos logs/samples da v0.2.6, não medido. Os overlays das imagens 5, 7 e 8 foram registrados por simetria de layout (nenhum log capturado mostrou carga delas; só a imagem 6 foi observada em `[spurs-pm] DMA`), e qualquer divergência simplesmente não marca o slot (volta ao fallback anterior). Se houver regressão, `GOW3_SPU_OVERLAYS=0` restaura o comportamento v0.2.6 sem recompilar. |

### v0.2.8 — compilar os shaders uma vez antes de jogar (opção no estilo do launcher do Ascension)

Pedido: "colocar opção de compilar shaders completos só uma vez", usando como referência o launcher de God of War: Ascension (`D:\God of War Ascension`).

| Item | Resultado |
|---|---|
| Referência (Ascension) | `ascension-recomp\ascension\launcher\app\config.py`/`ui.py`/`game.py`: `precompile` → `LD_PSO_PRECOMPILE=1`, checkbox **"Compilar shaders antes de jogar (recomendado)"** (compila na inicialização com tela de progresso; desligado compila em segundo plano durante o jogo). `fpscan.py`: botão **"Pré-compilar todos os shaders"** que extrai todos os VP/FP dos `USRDIR/*.PSARC` + `EBOOT.ELF` por regex e roda o runtime com `LD_FP_PREBUILD_ONLY=1`/`LD_FP_PREBUILD`, gerando `fpdyn_programs_v2.bin` e aquecendo a GPU (`fpdyn_warmed_v2.bin`); banner de primeiro início e `LD_FP_WARM_CHECK`/`LD_UBER`. |
| Limite do SDK v0.20.0 | O runtime do Ascension é um fork mais novo do ps3recomp. O SDK v0.20.0 deste projeto **não tem** `LD_PSO_PRECOMPILE`, `LD_FP_PREBUILD*`, `LD_FP_WARM_CHECK`, `fpdyn`, receitas de PSO, `LD_UBER` ou `shader_pack` (busca sem ocorrências). O cache real do GOW3 neste SDK é o `(d3d12)` version=1 de `rsx_d3d12_backend.c` (o `rsx_live_draw.c` v2 não é usado pelo GOW3), e o runtime compila HLSL a partir do estado RSX em execução — não há lista pré-gravada de programas. |
| Launcher (`settings.h/.cpp`) | Novo `Settings::precompile` (padrão 1; `precompile=0/1` no `launcher.ini`; round-trip testado). |
| Launcher (`app.h/.cpp`) | `NeedsShaderPrecompile()` = `precompile && shader_cache && !precompile_failed && !ShaderOptimizeReady()`. `StartPlay()`: quando pendente, dispara o aquecimento existente (`StartShaderOptimize`, `GOW3_WARMUP_SECONDS`) e marca `play_after_optimize`; `FinishShaderOptimize()` grava o estado e, com sucesso, chama `LaunchRuntime()` automaticamente (`just_launched_game`); em falha marca `precompile_failed` e o JOGAR seguinte inicia direto sem repetir; `ClearShaderCache()` limpa as marcas. |
| Launcher (`ui.cpp`) | Cartão **Otimização de shaders e pipelines** (aba Gráficos): novo texto **"Compilar antes de jogar (uma vez)"** e toggle `LIGADO/DESLIGADO` (`ID_SHADER_TOGGLE_PRECOMPILE`, desabilitado durante o aquecimento; desligado junto com o cache). Ao iniciar o aquecimento pelo JOGAR, a UI vai para a tela Início com o progresso e o toast "Compilação única de shaders antes de jogar…"; ao concluir com sucesso o jogo abre, o launcher minimiza (`SW_MINIMIZE`) e a música para; ao fechar o jogo o launcher restaura. Texto do estado pendente atualizado para citar a compilação única. |
| Docs | `README.md` (linha de releases, estatísticas do build, self-test 130/130, descrição da opção e limitação) e `docs/arquitetura.md`. |
| Build do launcher | `scripts\build-launcher.ps1`: `exit=0` em 00:25 (12 fontes); `build\launcher\Gow3Launcher.exe` **15.712.768 bytes** (15.344 KB), SHA-256 `617a0b27e107ec7824f2f3effe86b45cc671e9130aa937a3bb17fd78489d7290` (versão `0.2.8` presente no binário em UTF-16). |
| Self-test | **130 passaram, 0 falharam** (relatório em `Temp\opencode\v23\selftest_v28.txt`); novos checks: padrão `precompile=1`, round-trip `precompile=0`, estado `ok` do ELF atual não repete, `precompile=0` não compila, exige `shader_cache=1`, estado de erro volta a pedir. |
| UI + runtime falso (`Temp\opencode\v23\test_ui_v28.ps1`) | Projeto isolado `proj28`: capturas `PrintWindow` de Gráficos com o novo toggle LIGADO/DESLIGADO (clique em (1020,558) gravou `precompile=0` e depois `precompile=1`), tela Início durante o aquecimento ("OTIMIZANDO SHADERS… 0 s / 60 s", log ao vivo) e de volta ao Início durante o jogo. Primeiro JOGAR: estado `running` → `ok` (`frames=3600`, `seconds=60`, `cache_files=6`), log `shader-optimize.log` com `TITLE=God of War III (otimizando shaders)`/`WARMUP=60`/marcador, e em seguida o runtime falso foi iniciado de novo automaticamente (`runtime-*.log` com `WARMUP=(null)`, `NORMAL EXIT`, launcher minimizado durante o jogo e restaurado depois). Segunda execução: JOGAR foi direto ao runtime, sem novo aquecimento (mtime de `shader-optimize.log` inalterado). `precompile=0` sem estado: JOGAR direto. Falha simulada do aquecimento (código 3): estado `error` e o JOGAR seguinte, na mesma sessão, iniciou direto. |
| Runtime real a partir do launcher (`Temp\opencode\v23\test_real_v28.ps1`) | Projeto isolado `proj28real` (launcher v0.2.8 + `Gow3Recomp.exe` local + DLLs de vídeo; `game\data` = junção para o `USRDIR` real, `shader_opt_seconds=30`, 1600×900). O `LocateGame` resolveu o EBOOT real (`elf_sha256=fc8e9fae…`) e o runtime rodou no layout PS3 legado (`VFS root J:/JOGOS PC PORT/God of War III`). Primeiro JOGAR: `shader-optimize.log` com `[boot] warm-up: 30 s` e `[warmup] complete seconds=30 frames=1082`; estado `ok` (`elapsed=33`, `frames=1082`); cache em disco com **58 binários (22 VS, 36 PS, 569.491 bytes)**; a linha final de `[shader-disk-cache] (d3d12)` vista no log foi `hits{vs=0 ps=5} misses{vs=21 ps=32} writes{vs=21 ps=32} rejects=0` (o boot compilou e gravou os shaders do título). Depois o launcher abriu o runtime automaticamente (`runtime-20270102-083434.log`, sem `warm-up`, launcher minimizado) e a segunda execução foi direta ao runtime (`runtime-20270102-083451.log`, boot em ~0,32 s, sem warm-up e sem alterar `shader-optimize.log`). |
| Limitação honesta (v0.2.8) | **Não é** o "Pré-compilar todos os shaders" estático do Ascension (varredura de todos os `*.PSARC` + pré-compilação offline para DXIL): o SDK v0.20.0 não tem o pipeline `fpdyn`/`LD_FP_PREBUILD*`. "Completo" aqui = aquecimento único do runtime pelo tempo configurado (tudo que o jogo compila no boot/tela de título/cenas alcançadas), gravado no cache e reutilizado depois; áreas novas continuam compilando na primeira vez. O FPS de ~1,3–1,4 na cena 3D **não** foi resolvido por esta versão (o cache quente já era reutilizado e não mudou a taxa; o gargalo medido está no código do convidado/SPU). Nenhum gameplay, menu ou save foi testado. |

### v0.2.9 — sem interpretador SPU no jogo real (~10× na cena 3D) e correções visuais no launcher

Pedidos: "OPÇÕES PRA REMOVER ERROS E BUGS VISUAIS" e "DEIXAR FLUIDO SEM NENHUMA EMULACAO".

| Item | Resultado |
|---|---|
| Correções visuais no launcher | Sem print/descrição do defeito específico pelo usuário; entregues os 3 patches DoF/MLAA/Motion Blur (já existentes) + 3 toggles novos de compatibilidade RSX no cartão renomeado **CORREÇÕES VISUAIS (PATCHES E COMPATIBILIDADE)** (2 linhas de 3): linha 1 **Sem Depth of Field** / **Sem MLAA** / **Sem Motion Blur**; linha 2 **Mostrar faces ocultas** / **Inverter culling** / **Forçar RGBA8**. `settings.h/.cpp`: `vis_cull_off`, `vis_cull_flip`, `vis_force_rgba8` (padrão 0, INI `0`/`1`). `app.cpp` (`AddVisualCompatOverrides`, usado em `LaunchRuntime` e `StartShaderOptimize`): exporta `CULL_OFF=1`, `CULL_FLIP=1`, `RT_FORCE_RGBA8=1` **só quando o toggle está ligado**, porque o backend testa a presença da variável (`getenv`). `ui.cpp`: toast com nome, estado, efeito e "Vale na próxima vez que o jogo for iniciado."; mini painel com 5 linhas (Runtime/Lift/Jogo/Patches/Compat). Semântica no backend (código já existente em `sdk/ps3recomp/libs/video/rsx_d3d12_backend.c`, não é código novo): `CULL_OFF` força `D3D12_CULL_MODE_NONE` (desenha as duas faces; geometria que some com culling é problema de winding/front-face); `CULL_FLIP` inverte `FrontCounterClockwise`; `RT_FORCE_RGBA8` aloca todo render target offscreen como `R8G8B8A8_UNORM` em vez do formato nativo (paliativo para composite que lê superfície half-float; custa precisão HDR; o comentário do SDK diz "stopgap for looking at the frame, not a rendering fix"). |
| Build/self-test do launcher v0.2.9 | `scripts\build-launcher.ps1`: `exit=0` em 00:30 (12 fontes); `Gow3Launcher.exe` **15.719.936 bytes** (15.352 KB), SHA-256 `cb1eac1293b530d68dbf5df0c69f1b04a9e8de2ee2d4617ec14b7e84395ed236`; `--self-test`: **132 passaram, 0 falharam** (exit 0; novos checks: padrão 0 dos três `vis_*` e round-trip =1; fixture de atualização passou de `0.2.9` para `9.9.9`); `update.cpp` `CurrentVersion()` = `0.2.9`. |
| UI + env dos toggles (runtime falso) | Projeto isolado `Temp\opencode\v23\proj29ui` (`test_ui_v29.ps1`): capturas `PrintWindow` em `shots29\` (`v29_graph_visual_default.png`, `v29_graph_visual_culloff_on.png`, `v29_graph_visual_all_on.png`, `v29_graph_visual_culloff_off.png`); cliques via `PostMessage` gravaram `vis_cull_off`/`vis_cull_flip`/`vis_force_rgba8` = 1/1/1 e depois `vis_cull_off=0` no `launcher.ini`; layout revisado (padrão tudo desligado). `test_env_v29.ps1` com runtime falso `.NET`: tudo desligado → `CULL_OFF`/`CULL_FLIP`/`RT_FORCE_RGBA8`=(null), `GOW3_PATCH_DOF/MLAA/MB`=0; `cull_off`+`force_rgba8`+patches → `CULL_OFF=1`, `RT_FORCE_RGBA8=1`, `CULL_FLIP`=(null), patches=1; só `cull_flip` → `CULL_FLIP=1`, demais (null). Limitação: o efeito visual de cada toggle nos quadros do jogo real não foi inspecionado imagem a imagem. |
| Lifts extras de SPU reproduzíveis (`scripts\gow3_spu_extra.py`, novo) | Lê o `EBOOT.ELF` do usuário e gera em `work\spu\` (nada do jogo no repositório): 20 módulos de job brutos (`raw\`, blobs em EA do EBOOT, entry LS `0x4000`, imagens 110..129), o PM WwsJob (12.032 bytes em EA `0x004A0580`, base LS `0xA00`, FNV-1a-64 do runtime `0x7AE3FE49074DF128`, imagem 90), o template posicional (EA `0x0052B3E0`, `0x600` bytes, lift canônico em `0x10000` com `--reloc`, imagem 130), re-lift das imagens 5/6/8 do SDK com entradas extras observadas, e os arquivos `rawmods_register.c`, `jobmods_register.c`, `tmpl_register.c`. O FNV do runtime usa base não padrão `1469598103934665603` (não `0xCBF29CE484222325`); o script foi alinhado. Validação ponta a ponta: execução completa (25 lifts, 12.953 entradas, 73,7 s) gerou lifts **byte-idênticos** aos instalados em `work\spu\lifted` (única diferença: comentários de cabeçalho em `jobmods_register.c`/`tmpl_register.c`; `rawmods_register.c` idêntico). `scripts\lift.ps1` passo 4 chama o script após `build_spu_workloads.py` (log `lift-spu-extra.log`); `runtime\CMakeLists.txt` compila `rawmods_register.c`/`tmpl_register.c` quando existem. |
| Patch do SDK (8 arquivos) | `scripts\patches\gow3recomp-v0.20.0.patch`: **30.073 bytes**, SHA-256 `413ecb781e4ff2a3d45108045be32d013eb0be6d1c19e63c5b4be97f05e22241`, **8 arquivos** (`cellVideoOut.c`, `rsx_d3d12_backend.c`, `cellSpurs.c`, `spu_workload.c`, `spu_channels.c`, `sys_fs.c`, `cellSaveData.c`, `sceNpTrophy.c`). Novo em `spu_channels.c`: `keep_self` — o DMA que toca o span de um `resident_code` não invalida o slot quando o `pc` atual está dentro do próprio span e o EA de origem não é código registrado (DMA de dados do próprio módulo deixa de derrubar o overlay residente). `apply-sdk-patches.ps1` atualizado para os 8 alvos. |
| Build do runtime v0.2.9 | `scripts\build-runtime.ps1`: `exit=0`; `build\runtime\Gow3Recomp.exe` **129.501.696 bytes** (123,5 MB), mtime 02/01/2027 10:26:14, SHA-256 `e7f82776a73246383309c49da198b0b83d088cdf3d7d4c446c384fe6ae47aecb` (com os lifts de `gow3_spu_extra.py` — 20 brutos, PM, template, 3 imagens re-liftadas — e o patch de 8 arquivos). |
| Desempenho 3D medido (mesma cena, 0 interpretador) | Cena 3D com ~32.000 chamadas de textura e ~8.000 chamadas de PSO por bloco de 20 quadros (mesmo perfil de cena dos logs da v0.2.7/v0.2.8): **v0.2.7/v0.2.8** = 1,17–1,44 fps (`v27perf` 1,17–1,22; `v27gap` 1,36–1,39; `wkl1` 1,35–1,36; `wkl3` 1,36–1,44; `gap2` 1,33; `putw` 1,37–1,75). **v0.2.9**: `run_long2` (360 s, `PERF=1;GOW3_FPS=240`) 85 blocos 3D de **11,90–15,44 fps** (média 14,53; últimos 12,67–15,30), `run_tdump2` (330 s, com `GOW3_THREAD_DUMP=1`) 64 blocos de **13,32–16,30 fps** (média 14,62), `run_samp3` (320 s, sampler) últimos blocos 13,91–14,42; **`[spu-interp]`=0, `[ms]`=0, `[miss]`=0** nos três. Fase de vídeo a ~60 fps (guest 0,30–0,35 s/20 quadros). Ganho de ~10× na cena 3D; a thread principal PPU continua com 98–100% de CPU (Δcpu 2453–2516 ms por 2500 ms no `tdump`), e as demais threads PPU somam ~0,14 núcleo; por quadro na cena 3D: 5 dispatches SPU async (image=2, fp `0xA235CC4D0CE38C05`, taskset `0x7003C780`), cada um com `CreateThread` (256 MB reserve) + `CloseHandle` no Windows (`spu_workload.c`). |
| Perfil da thread principal (sampler `PS3_SAMPLE_MAIN=1`) | `run_samp3` (`PS3_SAMPLE=5;PS3_SAMPLE_MAIN=1;PS3_SAMPLE_RVAS=...`, 320 s): 36 relatórios, sem crash (o sampler com todos os threads, `run_prof1`, crashou em ~80 s no vídeo com `Assertation failed ../anim/iceanimbatched.cpp:153/174` + `[ppu] FATAL: stuck calling 0x43440106`). Na cena 3D (relatórios t=248000..318000 ms, ~1.890 amostras cada, 100% em código guest): **`func_002E7C10` 60,2–61,2%**, **`func_0022F300` 9,5–10,5%**, **`func_002EB0A8` 7,9–9,0%**, e o resto espalhado (≤3% cada: `func_002E54B0`, `func_00229024`, `func_0010A58C`, `spu_LS_0000B380`, `func_00010B54`, `func_002E58F8`, `func_002E5450`, ...). `func_002EB0A8` tem um loop explícito (`loc_002EB0D0`) que chama `func_002E7C10` até o retorno ser 0; `func_002E7C10` lê 8 contadores u16 de uma tabela e compara com um limite u16 (`[struct+0x2A]`). O `tdump` do 3D mostra `lr=0x002EB0E0` (retorno logo após a chamada a `func_002E7C10`) na maioria dos snapshots, `r3=0x7014E650`. `func_002E88A0`/`func_002E807C` chamam o import `0x4E153E3E` = `cellSpursGetWorkloadInfo` em loop. Ou seja: ~60% das amostras são **espera ocupada (spin)** do código do jogo esperando slots/trabalho do SPURS liberarem; o trabalho PPU recompilado em si é ~30–40% (com `func_0022F300` ~10%, ~6–7 ms/quadro). Do quadro de ~70 ms (14,3 fps): ~44 ms de spin + ~20 ms de trabalho PPU + ~6 ms de render D3D12/prepass. |
| Limitação honesta (v0.2.9) | O ganho vem de tirar o interpretador SPU do caminho real (lifts do PM/template/20 módulos brutos + `keep_self`), não de otimizar o loop de espera nem os jobs SPU. O próximo ganho exige atacar a espera ocupada/jobs SPU (ex.: pool de threads no Windows para o dispatch async em vez de `CreateThread` por job, perfil das threads SPU, reduzir o custo do polling) — não feito nem medido aqui. Gameplay além da cena 3D alcançada, menus, save, áudio de gameplay e o efeito visual de cada toggle no jogo real não foram verificados. |

### Validação do lift (v0.2.3, outro título)

Execução real do `scripts\lift.ps1` com o `EBOOT_1.00_disc.elf` do PlayStation
All-Stars Battle Royale (13,2 MB, ELF64 BE PPU válido — usado só como cobaia de
pipeline, não é GOW3) e `-FunctionsJson` com as **últimas 12 funções** da lista
do `ppu_loader`, `-ChunkLines 10000 -Jobs 4 -NoSpu`:

| Etapa | Resultado |
|---|---|
| `ppu_loader.py` | 13,2 MB escaneados; 376 imports de firmware em 25 bibliotecas; `work\meta\EBOOT_1.00_disc.{functions,image,imports,loader}.json` gerados |
| `ppu_lifter.py` | **5068 funções lifted** (a recuperação de fronteiras por prólogo expandiu as 12 faixas de entrada), **1243 chunks** `ppu_recomp_000.cpp .. ppu_recomp_1242.cpp`, `ppu_recomp.h` e tabela; ~1,02 GB em `work\recomp` |
| `gen_hle_nids.py --all` | `ppu_hle_nids.cpp` com 1244 handlers NID de 93 módulos |
| `-NoSpu` | aviso "Lift de SPU pulado (-NoSpu)" e `lift-state.ini` com `spu_images=0` |
| Estado | `work\lift-state.ini` gravado com `elf`, `elf_sha256`, `ppu_chunks=1243`, `spu_images=0`, `chunk_lines=10000`, `elapsed_seconds=267` |
| Tempo total | **4 min 26 s** |

Os artefatos dessa validação (fora do projeto, copiados de outro jogo) foram
apagados depois: `work\` está limpo (só `work\logs\selftest.txt`) e `game\` só
tem o `README.md`. O lift de SPU (caminho padrão, sem `-NoSpu`) foi exercitado
apenas parcialmente: `extract_spu_images.py` extraiu 3 imagens SPU do mesmo ELF
(280 KB) em teste isolado; o `build_spu_workloads.py` completo não foi executado.

**Cuidado com `-FunctionsJson` parcial (comportamento do SDK v0.20.0):** o
`ppu_lifter.py` desmonta o segmento executável inteiro e, na descoberta de jump
tables, para cada `mtctr; bctr` que não pertence a nenhuma função listada ele
volta até a função listada mais próxima. Com um subconjunto só do início de um
EBOOT grande, essa varredura vira O(n²) e o lift não termina em tempo razoável
(observado: >7 min sem chegar ao lift com 12 funções iniciais; com as últimas 12
funções o mesmo teste levou 4 min 26 s). Use a lista completa do `ppu_loader`
(padrão do `lift.ps1`) ou, para lift parcial, escolha funções cobrindo o fim do
binário.

O `build-runtime.ps1` com esse lift de 1243 chunks não foi executado (compilar
~1 GB de C++ gerado levaria horas); o build do runtime foi verificado com o
lift sintético do smoke (ver tabela acima).

### Recomp x emulação (o que a v0.2.3 removeu e o que permanece)

| Camada | Como roda | Emulação restante |
|---|---|---|
| **PPU** | 100% recompilado estaticamente para C++ (`work\recomp\ppu_recomp_*.cpp`), ligado ao runtime | **Nenhuma**: o SDK v0.20.0 não traz interpretador PPU e este projeto não adiciona nenhum |
| **SPU** | O `lift.ps1` (padrão, e o launcher nunca passa `-NoSpu`) extrai as imagens SPU embutidas e as lifta para C++ (`work\spu\lifted`, `PORT_ENABLE_SPU=ON`) | O interpretador SPU do SDK permanece apenas no micro-passo de código gerado em tempo de execução (SMC), que não pode ser liftado estaticamente. O fallback opt-in `SPU_INTERP_UNLIFTED` (interpretar código SPU não liftado) é **desligado no boot do runtime** (v0.2.3, salvo `GOW3_ALLOW_SPU_INTERP=1`) |
| **Sistema (syscalls, libs de firmware)** | HLE do SDK (`ps3recomp_runtime`) | Sim, por definição: não há PRX de firmware para liftar/substituir; syscalls e NIDs de firmware são atendidos por handlers HLE do SDK |
| **GPU (RSX/GCM)** | Backend D3D12 do SDK traduzindo comandos GCM/RSX | Sim, por definição: não há GPU RSX no PC; shaders NV4097/shader cache/estado RSX são traduzidos para D3D12 pelo SDK |

O `sdk/ps3recomp` é ignorado pelo git, baixado pristino pelo `setup.ps1` e
recebe apenas o patch versionado `scripts\patches\gow3recomp-v0.20.0.patch` via
`scripts\apply-sdk-patches.ps1` (chamado por `setup.ps1` e `build-runtime.ps1`):
escala da saída + getter de resolução, hold do wid 11 e helpers de taskset SPU.
Os fixes específicos do jogo ficam em `runtime\stubs.cpp` (HLE da LFQueue) e
`runtime\main.cpp` (`PARAM.SFO`, `GCM_PARK_GRACE_MS`, pré-carga do FFmpeg). Remover
HLE/RSX exigiria reimplementar essas camadas ou liftar PRX de firmware (não feito).

### Verificações estáticas

- Todos os `scripts\*.ps1` passam no parser do PowerShell
  (`[System.Management.Automation.Language.Parser]::ParseFile`) sem erros de sintaxe.
- Os scripts são ASCII puro (sem BOM), o que evita problemas de acentuação no
  Windows PowerShell 5.1.

## O que NÃO foi verificado (depende do dump de GOW3)

> **Atualização v0.2.6:** com o dump local, os itens 1–5 e 8–9 foram executados
> em parte (seções "v0.2.4" a "v0.2.6" acima): lift real (hash PPU 1.03, 3
> patches), build real, boot, vídeo, tela de calibração 3D in-engine, cache de
> shaders no backend real e áudio da intro medido. Continuam **não verificados**:
> gameplay além da calibração, menus, save, áudio de gameplay e desempenho acima
> de ~1,3 fps na cena 3D (limitado pelo código do convidado). A lista abaixo é o
> registro original da v0.2.3.
>
> **Atualização v0.2.9:** o desempenho da cena 3D subiu para 11,9–16,3 fps
> (execuções de 320–360 s, 0 `[spu-interp]`), mas ainda não é 60 fps: ~60% das
> amostras da thread principal na cena 3D são espera ocupada em
> `func_002EB0A8`→`func_002E7C10` (SPURS) e os 5 jobs SPU por quadro criam uma
> thread cada no Windows. Continuam **não verificados**: gameplay além da
> calibração, menus, save, áudio de gameplay, uso de GPU/VRAM e o efeito visual
> dos toggles `CULL_OFF`/`CULL_FLIP`/`RT_FORCE_RGBA8` nos quadros do jogo real.

1. **Lift real do EBOOT.ELF de God of War III** — tempo, memória, número de
   funções/chunks, avisos do `ppu_lifter`/`ppu_loader`, quantidade de imagens
   SPU embutidas. O `ppu_lifter.py` desmonta o segmento executável inteiro antes
   de liftar (mesmo com lista parcial de funções), então o lift de um EBOOT
   grande é demorado.
2. **Compilação do runtime com o lift real** — volume de código gerado
   (centenas de MB), tempo de compilação e memória por TU (use `-Jobs` baixo e
   `-ChunkLines 100000..150000` se faltar RAM).
3. **Boot e execução do jogo** — carregamento do EBOOT, inicialização de
   cellSysutil/cellGcm/cellPad/áudio, tela de abertura, menus, gameplay.
4. **SPU/SPURS** — o lift de SPU e o runtime têm suporte no SDK, mas só o dump
   real dirá quais imagens existem e se o `build_spu_workloads.py` as cobre.
5. **RSX/GCM** — o backend D3D12 foi exercitado apenas com o smoke (3 frames);
   GOW3 usa GCM de forma intensa e provavelmente exigirá depuração de
   shaders/estado/tiling.
6. **Decriptação** — nunca foi executada com chaves reais aqui.
7. **TITLE_IDs** — `BCUS98231` (América do Norte) e `BCES00533` (Europa) vêm de
   conhecimento prévio; não foram confirmados contra um `PARAM.SFO` real nem
   contra fonte online nesta máquina (busca web indisponível). Outros IDs são
   aceitos com aviso.
8. **Cache de shaders e aquecimento reais** — nenhum shader D3D12 de GOW3 foi
   compilado ou gravado; não foram medidos o tempo do aquecimento, o tamanho do
   cache, a taxa de acerto nem a redução de engasgos. O cache persistente do SDK
   guarda só os binários de shaders (`V_*`/`P_*`); os PSOs D3D12 ficam em memória.
9. **Desempenho e fluidez** — nada foi medido com o jogo: FPS real, frametime,
   stutter, uso de GPU, CPU, VRAM ou RAM. As mudanças entregam o mecanismo (cache
   em disco, aquecimento no launcher, relógio de quadros de alta resolução, vsync
   off acima de 60); não há como prometer ganho ou "uso baixo" sem o dump.
10. **FPS acima de 60 no jogo** — o relógio de quadros/vblank do GCM acelera junto
    com `GOW3_FPS`; jogos presos ao vblank podem rodar mais rápido que o normal
    (aceleração de tempo/física), e `D3D12_VSYNC=0` pode gerar tearing. A taxa
    efetiva depende do hardware. O runtime não foi executado com o EBOOT; também
    não foi testado com `PS3RECOMP_GCM_FLIP_PACING=adaptive` (opção do SDK com
    período fixo de 1/60 s, que não combina com >60 FPS).
11. **`SPU_INTERP_UNLIFTED` desligado com jogo real** — o comportamento padrão agora
    é não interpretar SPU não liftado; se GOW3 carregar código SPU em runtime
    (fora de SMC) o runtime tende a parar em vez de interpretar. Não exercitado
    com o jogo; `GOW3_ALLOW_SPU_INTERP=1` existe só para diagnóstico.

## Roadmap para quem tem o dump

### Fase 0 — Preparação

```powershell
powershell -ExecutionPolicy Bypass -File scripts\setup.ps1
# copie o dump em layout PC: game\data\EBOOT.ELF + conteúdo do USRDIR (ou EBOOT.BIN + chaves)
# (game\PS3_GAME\USRDIR\EBOOT.ELF legado continua aceito)
powershell -ExecutionPolicy Bypass -File scripts\build-launcher.ps1
powershell -ExecutionPolicy Bypass -File scripts\run.ps1
```

No launcher: **Alterar pasta…** → pasta do jogo (a que contém `data\`); conferir
na aba Início se o cartão mostra `PC` / `data\ + saves\` e se não há avisos.

### Fase 1 — Decriptação (só se o dump só tiver `EBOOT.BIN`)

```powershell
powershell -ExecutionPolicy Bypass -File scripts\decrypt-eboot.ps1 -Keys "C:\seu\scetool_keys.txt" -EbootBin "D:\dump\data\EBOOT.BIN" -Out "D:\dump\data\EBOOT.ELF"
```

ou no launcher: **Mods / Dublagem → Chaves… → Decriptar…**.

### Fase 2 — Lift

Pelo launcher (**Mods / Dublagem → Liftar**) ou:

```powershell
powershell -ExecutionPolicy Bypass -File scripts\lift.ps1 -Elf "D:\dump\data\EBOOT.ELF" -Jobs 8
```

- Acompanhe `work\logs\lift-loader.log` e `work\logs\lift-ppu.log`.
- Se o `ppu_lifter` acusar funções problemáticas, `-FunctionsJson` aceita uma
  lista curada no formato `[{"start":"0x...","end":"0x...","toc":"0x...","opd":"0x..."}]`.
- Ao final, `work\lift-state.ini` registra SHA-256 do ELF, hash PPU, `patches`
  (1 quando o EBOOT 1.03 saiu com a lista verificada), chunks e imagens SPU.

### Fase 3 — Build do runtime

```powershell
powershell -ExecutionPolicy Bypass -File scripts\build-runtime.ps1 -Jobs 4
```

- Log completo em `work\logs\build-runtime.log` (é grande; as linhas úteis de
  erro começam com `error:` ou `LNK`).
- Se faltar memória, reduza `-Jobs` e refaça o lift com `-ChunkLines 100000`.

### Fase 4 — Primeiro boot

```powershell
powershell -ExecutionPolicy Bypass -File scripts\run.ps1 -Runtime -Elf "D:\dump\data\EBOOT.ELF"
```

- Rode no console para ver o log ao vivo; pelo launcher o log fica em
  `work\logs\runtime-<timestamp>.log`.
- O que observar no log: funções HLE não implementadas (NIDs/imports sem
  handler), acessos a memória inválidos, falhas de cellGcm/RSX, SPU/SPURS,
  threads PPU que não avançam.

### Fase 5 — Portabilidade / ajustes específicos do título

O template do runtime oferece pontos de extensão pensados para isso:

- `runtime\stubs.cpp` — `ps3_load_prx_modules()` (carregar PRX de sistema
  lifted, se necessário) e overrides de funções HLE.
- `runtime\port_extension.cpp` / `runtime\cmake\PortExtensions.cmake` — hooks
  `prepare`, `start`, `frame_poll`, `stop` para código do port.
- `runtime\stubs.cpp` também é o lugar de patches sobre funções recompiladas.
- Liftar PRX de sistema com `tools\lift_prx.py` (libsre etc.) quando o HLE do
  SDK não for suficiente.
- `sdk\ps3recomp\docs\GAME_PORTING_GUIDE.md` descreve o processo de port no SDK.

### Fase 6 — Shaders, FPS e desempenho (depois do primeiro boot)

1. **Aquecimento único**: na aba **Gráficos**, com o cache persistente ligado
   (padrão), clique em **Otimizar agora**. O runtime abre com
   `GOW3_WARMUP_SECONDS`, compila os shaders vistos e fecha ao completar o tempo
   (`[warmup] complete` em `work\logs\shader-optimize.log`); o estado deve ficar
   **PRONTA** em `work\shader-opt-state.ini` com o SHA-256 do EBOOT atual.
2. **JOGAR** depois disso reaproveita `work\shadercache`; se trocar o EBOOT, o
   launcher indica **OUTRO ELF (REFAÇA)**.
3. **FPS**: use 60 como referência e só suba (75..240) se o monitor/hardware
   acompanhar; observe se o jogo acelera (sintoma de lógica presa ao vblank) e se
   há tearing com `D3D12_VSYNC=0`. Compare frametime/stutter com uma ferramenta
   externa (ex.: PresentMon/CapFrameX) antes de afirmar ganho — nada foi medido
   sem o dump.
4. **SPU**: mantenha o lift padrão (com SPU). Se aparecer parada por SPU não
   liftado, confira `spu_images` em `work\lift-state.ini` e refaça o lift sem
   `-NoSpu`; use `GOW3_ALLOW_SPU_INTERP=1` só para diagnóstico. Os overlays dos
   job modules do PM ficam em `runtime/stubs.cpp` (`ps3_load_prx_modules`;
   `GOW3_SPU_OVERLAYS=0` desliga).
5. **Limites do SDK**: PSOs D3D12 ficam em memória e HLE/RSX/GCM vêm do
   `sdk\ps3recomp` (não editado); melhorias que exijam mudar essas camadas
   dependem do SDK a montante.

> Aviso realista: God of War III é um título grande e tecnicamente pesado.
> O lift estático e o runtime do ps3recomp dão a base, mas levar o jogo até o
> gameplay deve exigir iteração sobre HLE, RSX/GCM, SPU/SPURS e desempenho.
> Nada disso foi testado com o EBOOT real de GOW3 neste projeto.

## Ideias de curto prazo para o launcher

- Botão para abrir o `EBOOT.ELF` no Explorer a partir da aba Início.
- Perfis por TITLE_ID (resolução, flags do runtime) no `launcher.ini`.
- Aba de diagnóstico mostrando imports NIDs sem handler extraídos do log do runtime.
