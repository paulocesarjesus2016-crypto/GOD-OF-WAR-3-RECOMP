# gow3-recomp

Recompilação estática (**recomp**) de **God of War III (PS3)** para PC Windows, com
**launcher nativo em C++ (Win32 + GDI+)** e **runtime nativo** próprios, construídos
sobre o toolkit [ps3recomp](https://github.com/sp00nznet/ps3recomp) `v0.20.0` (MIT).

O launcher localiza o dump de PS3, decripta o `EBOOT.BIN` (opcional, com o **seu**
arquivo de chaves), faz o lift estático do código PPU/SPU para C++, compila o
runtime com `clang-cl` + Ninja e inicia o jogo com `Gow3Recomp.exe`.

> **Nada de dados executáveis do jogo neste repositório.** Nenhum EBOOT, chave de
> decriptação ou arquivo de jogo da Sony/SCE é incluído ou baixado. O launcher traz
> apenas a arte de fundo (`launcher/assets/hero.jpg`) e a faixa de música embutida
> (`launcher/assets/music.mp3` — créditos em Licenças), incluídas a pedido do autor.
> Você precisa da sua própria cópia de God of War III (PS3) — disco ou backup legal.

**Releases:** [v0.2.9 — sem interpretador SPU no jogo real (~10× na cena 3D), correções visuais no launcher e lifts extras reproduzíveis](https://github.com/paulocesarjesus2016-crypto/GOD-OF-WAR-3-RECOMP/releases/tag/v0.2.9) · [v0.2.8 — compilar os shaders uma vez antes de jogar (automático no primeiro JOGAR, no estilo da opção do launcher do Ascension)](https://github.com/paulocesarjesus2016-crypto/GOD-OF-WAR-3-RECOMP/releases/tag/v0.2.8) · [v0.2.7 — dispatch SPU dos job modules do WwsJob pelas imagens liftadas (corrige o fallback interpretado do PM)](https://github.com/paulocesarjesus2016-crypto/GOD-OF-WAR-3-RECOMP/releases/tag/v0.2.7) · [v0.2.6 — layout 100% PC (data\ + saves\), patches visuais (DoF/MLAA/Motion Blur) e cache de shaders no backend D3D12 real](https://github.com/paulocesarjesus2016-crypto/GOD-OF-WAR-3-RECOMP/releases/tag/v0.2.6) · [v0.2.5 — janela do jogo abre imediatamente ao clicar JOGAR e boot limpo](https://github.com/paulocesarjesus2016-crypto/GOD-OF-WAR-3-RECOMP/releases/tag/v0.2.5) · [v0.2.4 — vídeo real (FFmpeg/cellVdec), escala da saída 1280×720 → janela e cena 3D in-engine renderizando](https://github.com/paulocesarjesus2016-crypto/GOD-OF-WAR-3-RECOMP/releases/tag/v0.2.4) · [v0.2.3 — otimização única de shaders/pipelines (cache persistente + aquecimento) e FPS 60–240](https://github.com/paulocesarjesus2016-crypto/GOD-OF-WAR-3-RECOMP/releases/tag/v0.2.3) · [v0.2.2 — atualização automática pelo GitHub](https://github.com/paulocesarjesus2016-crypto/GOD-OF-WAR-3-RECOMP/releases/tag/v0.2.2) · [v0.2.1](https://github.com/paulocesarjesus2016-crypto/GOD-OF-WAR-3-RECOMP/releases/tag/v0.2.1) · [v0.1.0](https://github.com/paulocesarjesus2016-crypto/GOD-OF-WAR-3-RECOMP/releases/tag/v0.1.0) · [todas as releases](https://github.com/paulocesarjesus2016-crypto/GOD-OF-WAR-3-RECOMP/releases)

---

## Estado atual (o que foi verificado de verdade)

| Etapa | Situação |
|---|---|
| `scripts/setup.ps1` (SDK + `.venv`) | Verificado nesta máquina: SDK v0.20.0 (SHA-256 conferido), deps Python instaladas |
| Build do runtime com o template do SDK | Verificado com o lift sintético de `make_smoke_elf.py`: `Gow3Recomp.exe` compilado, D3D12 inicializou na RTX 3060, 3 frames, `[smoke] PASS` |
| Launcher (`scripts/build-launcher.ps1`) | Compila e linka sem erros nem warnings: `build/launcher/Gow3Launcher.exe` (v0.2.9, 15.719.936 bytes / 15.352 KB, 12 fontes, SHA-256 `cb1eac1293b530d68dbf5df0c69f1b04a9e8de2ee2d4617ec14b7e84395ed236`, com a música (`RCDATA 101`), a arte do Kratos (`RCDATA 102`) e o script de atualização (`RCDATA 103`) embutidos); `launcher\assets\hero.jpg` também é copiada para `build\launcher\assets\` |
| Self-test do launcher (`--self-test`) | **132/132** verificações passando (sem interface), incluindo layout PC (`data\` + `saves\`) e retrocompatibilidade com o layout legado, round-trip de `patch_dof`/`patch_mlaa`/`patch_mb` e de `vis_cull_off`/`vis_cull_flip`/`vis_force_rgba8` (padrão 0 e =1), `ppu_hash`/`patches` no lift-state, presença, extração e limpeza do áudio embutido, presença da arte embutida e comparação de versões, leitura de `update-state.ini`/`result.ini`, extração do script de atualização embutido, `shaderopt` (cache, estado, marcador de aquecimento, limpeza), `precompile` (padrão 1, round-trip, não repete com estado `ok` do ELF atual, exige cache ligado, volta a pedir com estado de erro) e `fps`/`shader_cache`/`shader_opt_seconds` nas configurações |
| Interface v0.2.6 (PC) | Executada com a pasta de jogo sintética em layout PC (`data\EBOOT.ELF` + `saves\`): capturas `PrintWindow` de Início, Configurações e Gráficos mostram os chips `PC` e `data\ + saves\`, "EBOOT.ELF encontrado em data\", os caminhos de `data\` e `saves\` (texto "Contém data\ (EBOOT.ELF e arquivos do jogo) e saves\") e o cartão **APRIMORAMENTOS VISUAIS (PATCHES)** com os 3 toggles; cliques via `PostMessage` gravaram `patch_dof=1/0`, `patch_mlaa=1`, `patch_mb=1` no `launcher.ini` e o mini painel mostrou `Patches 3 ativos`; rodapé `GOW3-RECOMP 0.2.6` |
| Interface do launcher | 5 seções renderizadas e capturadas em execução real via `PrintWindow` (Início, Mods / Dublagem, Configurações, Gráficos, Atualizações), com a arte de fundo do Kratos embutida no EXE (`launcher/assets/hero.jpg` como `RCDATA 102`, usada quando não há arquivo local de override), fallback procedural vetorial e o botão **MÚSICA** na barra de título (trilha de fundo embutida no EXE, em loop via MCI/`winmm`, ligada por padrão). Na v0.2.3 a seção **Gráficos** foi exercitada com cliques Win32 (tiles de FPS gravando `fps=` no `launcher.ini`, tempo de aquecimento ciclando 60→120 s, toggle de cache gravando `shader_cache=0/1`, limpar cache) e com um runtime falso que simulou o aquecimento (gravação de `V_*.bin`/`P_*.bin`, estado `running`→`ok`, falha com código 3 e limpeza). O runtime real não foi executado (sem dump) |
| Otimização de shaders e FPS 60–240 (v0.2.3) | Launcher: seletor de FPS `{60, 75, 90, 120, 144, 165, 180, 240}` (`GOW3_FPS`), cache persistente em `work\shadercache` (`GOW3_SHADER_CACHE_DIR`, ou `RSX_NO_SHADER_DISK_CACHE=1` com o cache desligado), aquecimento único em `work\shader-opt-state.ini` + `work\logs\shader-optimize.log` (`GOW3_WARMUP_SECONDS`, padrão 60 s, opções 30/60/120/180/300 s), botões **Otimizar agora/Refazer**, **Limpar cache**, **Abrir pasta**. O teste com o runtime falso confirmou as variáveis recebidas, o estado `running`→`ok` com `frames=8640`, 6 binários de cache e o fluxo de erro/limpeza; com o cache desligado o runtime recebeu `RSX_NO_SHADER_DISK_CACHE=1`. Runtime (`runtime/main.cpp`): compila com `clang-cl /c /W3` sem erros nem warnings; o relógio de quadros passou a usar QPC + waitable timer de alta resolução com período fracionário `1e6/fps` µs, `D3D12_VSYNC=0` automático acima de 60 FPS (preservando um `D3D12_VSYNC` explícito), `[boot] fps limit`, `[boot] shader cache`, `[warmup] complete`, e desliga `SPU_INTERP_UNLIFTED` por padrão. **Não testado com o jogo real**: compilação/link do runtime com o lift de GOW3, ganho de fluidez/uso de GPU/CPU/VRAM/RAM e taxa efetiva acima de 60 FPS dependem do dump |
| Atualizações do launcher | Verificação automática ao iniciar consultou a API do GitHub a partir do EXE standalone (`update-state.ini` gravado com `status=ok`), botão **Verificar agora** repetiu a consulta e o toggle gravou `update_check=0` no `launcher.ini`. Fluxo completo **Verificar → Baixar e atualizar → aplicar → reiniciar** exercitado com um servidor local (API + release simuladas, `GOW3_UPDATE_API`): o download passou pelo SHA-256, o EXE foi trocado (hash do alvo = hash do pacote), o processo antigo saiu e o novo subiu. Na publicação da v0.2.3 o fluxo real foi exercitado: o EXE v0.2.2 baixado da release do GitHub detectou a v0.2.3 (`ATUALIZAÇÃO DISPONÍVEL`), o clique em **Baixar e atualizar** baixou o novo EXE + `SHA256SUMS.txt`, conferiu o SHA-256 (idêntico ao asset publicado `925a3dca…f609ff1a`), gravou `result.ini`/`apply.log` com `status=ok`, o processo antigo saiu e a nova instância v0.2.3 abriu (capturas via `PrintWindow` antes e depois) |
| `scripts/lift.ps1` | Caminho de erro testado (ELF sem funções) e caminho de sucesso testado com um EBOOT.ELF real de PS3 de outro título (12 funções de entrada → 5068 funções, 1243 chunks, ~1,02 GB, 4 min 26 s, `gen_hle_nids` com 1244 handlers); artefatos apagados depois. O build do runtime com esse lift não foi executado (grande demais); lift/boot de GOW3 não foram executados (sem dump) |
| Lift + boot de **God of War III** | **Executado com o dump local do usuário** (não incluído no repositório). O `EBOOT.ELF` local tem SHA-256 `fc8e9fae76de774127992689f2336185468ed4fc0ca97e5dafdef11d22fe18ef` e PPU hash `19724fde16a5b111b7b4d2a065f5dccaf8e01962` (bloco 1.03 do `patch.yml` do RPCS3; o `PARAM.SFO` diz BCUS98111 01.00). Lift real (v0.2.6): `work\lift-state.ini` com `elf_sha256=fc8e...8ef`, `ppu_hash=19724fde...962`, `patches=1`, `ppu_chunks=80`, `spu_images=8`, `elapsed_seconds=301`. Runtime compilado (clang-cl + Ninja, ~165 alvos) e executado: `cellGame_init_from_paramsfo` lê o `PARAM.SFO` do jogo, SPURS/PM (`image 90`, `gow3_pm_wwsjob`) e as 8 imagens SPU de workload (imagens 1..8) rodam, a fila LFQueue PPU→SPU foi destravada em `runtime/stubs.cpp` (HLE `_cellSpursLFQueueInitialize` + `_cellSpursLFQueuePushBody` e wake do consumidor) e o boot chega a `cellVdec`/GS/vídeo/pad/troféu e à intro. Verificado em execuções de até 200 s: 0 esperas `EventFlagWait BLOCKED`, PPU/SPU/RSX sem travar |
| Vídeo e saída visual (v0.2.4) | **Verificado com o dump local**: o H.264 da intro é decodificado pelo FFmpeg LGPL carregado em runtime (`[ffmpeg] libavcodec 63.37.100 loaded`, `[cellVdec] decoding with libavcodec`) — 330 quadros 1280×720 na primeira sequência (`GetPicture #330`, `EndSeq`, `Close`) e uma segunda sequência (`Open`/`StartSeq`); sem FFmpeg o `cellVdec` cai no modo dummy e devolve quadros pretos. A saída 1280×720 do guest passou a ser escalada (aspecto preservado, centralizada) para a janela do host no backend D3D12; capturas via `CELLMARK_DUMP` (1600×900) mostram a intro em vídeo preenchendo a tela e, depois dela, quadros da cena 3D in-engine (~185–189 draws por quadro, ex.: cena da tempestade) renderizados em 1600×900 |
| `scripts\apply-sdk-patches.ps1` + `scripts\patches\gow3recomp-v0.20.0.patch` | Aplicado automaticamente por `setup.ps1` e `build-runtime.ps1` sobre o SDK pristino v0.20.0 (**8 arquivos**, 30.073 bytes, SHA-256 `413ecb781e4ff2a3d45108045be32d013eb0be6d1c19e63c5b4be97f05e22241`): escala display + getter de resolução (`cellVideoOut.c`, `rsx_d3d12_backend.c`), janela do jogo forçada visível (`ShowWindow(hwnd, SW_SHOW)` + `SetForegroundWindow(hwnd)` em `create_window` de `rsx_d3d12_backend.c`), hold do workload RsxSync wid 11 enquanto as tasks do barrier `0x64A500` estão em curso (`cellSpurs.c`), helpers de taskset SPU (`spu_taskset_pass_busy`, `spu_taskset_signal_parked_obj_any`, `spu_taskset_ts_for_wait_obj` em `spu_workload.c`), `keep_self` em `spu_channels.c` (DMA de dados do próprio módulo não invalida o overlay `resident_code` quando o `pc` está dentro do span), layout PC no VFS (`sys_fs.c`), saves/troféus em `PS3_SAVES_ROOT` (`cellSaveData.c`, `sceNpTrophy.c`) e cache persistente de shaders D3D12 no backend real (`rsx_d3d12_backend.c`, formato `3GSC`). Aplicação verificada: o patch aplica sobre o SDK pristino e o SDK + patch compila/roda (runtime v0.2.9) |
| `scripts\fetch-ffmpeg.ps1` + `scripts\build-runtime.ps1` | Baixa o FFmpeg LGPL shared win64 para `work\ffmpeg`; o `build-runtime.ps1` detecta os headers e configura `PS3RECOMP_FFMPEG_RUNTIME=ON` + `PS3RECOMP_FFMPEG_INCLUDE_DIR`, e copia `avcodec-*.dll`, `avutil-*.dll` e `swresample-*.dll` para `build\runtime`; `runtime/main.cpp` pré-carrega o `avcodec-*.dll` com `LOAD_WITH_ALTERED_SEARCH_PATH` antes do boot (resolve as dependências na mesma pasta, inclusive via `PS3RECOMP_FFMPEG_AVCODEC`) |
| Janela imediata e boot limpo (v0.2.5) | **Verificado com o dump local**: `Gow3Launcher.exe --game "J:\JOGOS PC PORT\God of War III"` com `JOGAR` disparado por `WM_KEYDOWN`/VK_RETURN — o runtime sobe e a janela `ps3recomp_d3d12` fica visível **0,22 s** depois, o launcher se minimiza (`IsIconic=True`) e é restaurado ao encerrar o runtime; capturas `PrintWindow` em 5/20/40/60 s mostram a janela visível (quadro de vídeo em 40 s, PNG de 2.052.545 bytes) e o log de 60 s (316.845 bytes, 4.230 linhas) tem `[cellVdec] Open`/`[ffmpeg] libavcodec 63.37.100 loaded` e **zero** marcadores de depuração. Lançando o runtime direto com `SW_HIDE`, a janela também aparece (visível em 0,17–0,42 s), o 1º `[PRESENT]` sai em 1,11 s e o 1º `[cellVdec] Open` em **14,89 s**; stderr de 25 s = 131.851 bytes / 1.842 linhas (contra 3.556.832 bytes / 29.717 linhas em 200 s na v0.2.4, sendo 15.003 `[w8tr]` + 5.000 `[pm36e0]` + 120/150/150/2 de instrumentação removida dos fontes SPU liftados). O foco em primeiro plano (`SetForegroundWindow`) não foi confirmado no teste automatizado (sessão sem foco interativo); a janela ficou visível, minimizada/restaurada corretamente. Runtime v0.2.5 reconstruído: 118.479.872 bytes, SHA-256 `366c7138307bd9dcfaf1cea4e68138947837449f59deead0a953d49cd9ea6460`; launcher v0.2.5: 15.676.928 bytes, SHA-256 `38ac48d3f135599384db3c16369486c366a28fd071a15be8c2078f899b1aaca0`, `--self-test` 108/108. Com `music=1` (padrão do usuário), a música do launcher via MCI é fechada ao iniciar o jogo e religada ao voltar, evitando que o MCI reative a janela minimizada — testado na pasta `Nova pasta (2)` com o `Gow3Launcher.exe` da raiz: janela do jogo visível em 0,21 s, `iconicLaunch=True` em 5,1 s e 20,1 s, launcher restaurado (`iconic=False visible=True foreground=True`) após encerrar o runtime |
| Layout 100% PC + patches visuais (v0.2.6) | **Verificado com o dump local em harness PC** (`<root>\data\` + `<root>\saves\`, runtime iniciado com `-Elf <root>\data\EBOOT.ELF -Vfs <root>`, 120 s): log `[boot] PC layout: data=.../pcroot/data saves=.../pcroot/saves`, `[boot] layout: PC (data/ + saves/)`, `[cellGame] title id from PARAM.SFO (.../pcroot/PARAM.SFO): 'BCUS98111'`, pasta `saves\trophies` criada; `[boot] patches: DoF=1 MLAA=1 MotionBlur=1` com os 3 toggles ligados e 0 ocorrências de `spin2eb0`/spam de `CreateTask` (o objeto `ppu_recomp_005.cpp.obj` antigo com instrumentação foi apagado e o chunk recompilado). Capturas `PrintWindow` (1600×900): 25 s tela escura de transição, 45 s logo da Santa Monica Studio, 95/105/115 s tela de calibração in-engine (barras de cor R/G/B/cinza, setas e slider, ~167–171 draws, 1,31–1,32 fps). Harness legado, patches desligados e EBOOT com palavras alteradas: ver `docs/status-e-roadmap.md` |
| Cache de shaders no backend D3D12 real (v0.2.6) | **Medido no jogo real (120 s, mesmo EBOOT 1.03 com patches ligados, `GOW3_SHADER_CACHE_DIR`)**: rodada fria (`work\shadercache_pcA`) — `[shader-disk-cache] (d3d12) enabled dir='work\shadercache_pcA' version=1`, ao final `hits{vs=0 ps=8} misses{vs=23 ps=39} writes{vs=23 ps=39} rejects=0`, 62 arquivos `V_*/P_*.bin` (594.175 bytes); `[PERF]` no 1º bloco da cena 3D: `pso 0.13s 2% 2030 calls 7 MISS`, depois `pso 0.00s 0%` (0 MISS). Rodada quente (cópia do mesmo cache, `work\shadercache_pcW`) — `hits{vs=23 ps=32} misses{vs=0 ps=9} writes{vs=0 ps=9} rejects=0` (todos os 23 VS e 32 dos 39 PS já em disco vieram do cache; os 9 PS novos são da progressão da cena) e 71 arquivos (671.109 bytes). No 1º bloco da cena 3D o tempo de `pso` caiu de `0.13 s` (frio) para `0.01 s` (quente; os 7 `MISS` continuam porque os objetos PSO D3D12 vivem só em memória, mas o DXBC já estava em disco) e o bloco abriu a 4,56 fps contra 3,19 fps no frio; depois os dois runs ficam em ~1,3 fps, limitados pelo código do convidado (ver abaixo). |
| Desempenho medido (v0.2.6, honesto) | **O gargalo real da cena 3D é CPU do convidado, não GPU/render**: `[PERF]` da cena de calibração: `1.26–1.38 fps` (frio e quente), `render_frame 0.05–0.09 s (0–1%)`, `prepass 0.04–0.08 s (0–1%)`, `pso 0.00 s 0 MISS`, `tex 0.02–0.05 s (0%, ~25.000 chamadas/20 quadros)`, **`guest 15.1–15.8 s (99–100%)`**; o processo usa ~4,4 núcleos e ~794 MB de RAM nesse trecho. Com o cache quente o 1º bloco 3D cai de `pso 0.13 s` para `0.01 s`, mas a taxa de quadros sustentada não muda porque o tempo está fora do render (código PPU/SPU recompilado e esperas do convidado). A fase de vídeo fica em ~24,6–28,3 fps (próximo do limite de 30 fps do vídeo) e o boot + 1º `cellVdec Open` em 14,7–14,9 s. **Não** há remoção total de stutter nem FPS 60 medida nesta cena; o que foi medido é o acima (`work\logs`/`docs\status-e-roadmap.md`) |
| Áudio medido (v0.2.6) | **Medido no jogo real com `AUDIO_RATE=1 PS3_MUTE=1 AUDIO_PEAK=1 AUDIO_WAV=work\audio_pcA.f32` (120 s)**: `[audio-rate] 187.4–189.4 blocks/s (real time 187.5), dropped 0 frames/s, underruns 0, device buf 2880, holes 0+0` (janela de 60 ms no WASAPI); `holes` chega a 94+0 e `silent` cai a 90,0–90,4% durante a intro. O WAV gravado tem 119,43 s (f32 estéreo 48 kHz, 45.862.912 bytes): som presente de ~20–53 s (pico 0,3123, RMS 0,0144 em 27–53 s, L≠R) — a faixa/efeitos da intro — e silêncio depois (a tela de calibração 3D não alimentou o port nos 120 s observados). Nenhuma alteração de código de áudio foi feita na v0.2.6; o pipeline existente manteve a taxa sem underruns/drops |
| Correção do gargalo SPU (v0.2.7, sem medir em jogo) | **Análise estática + logs existentes + build + self-test (o jogo não foi aberto, conforme pedido)**: os logs `[spurs-pm] DMA` mostram o PM WwsJob (imagem 90) carregando um job module do EBOOT (EA `0x004B6200` → LS `0x4000`, 9 chunks = `0x23400` bytes) e saltando para ele; os PCs `[spu-smc]` (`0x040A0`, `0x1EC1C`, `0x1ECC4`, `0x1EDAC`, `0x1EE8C`) casam byte a byte com `spu_0005_at_004A6180.elf` (**imagem 6**), e a amostragem `[samp]` de `run_all1` tem `spu_interp_run_until` dominando os RVAs quentes (~100+ de 515 amostras do exe), com o PPU girando em `func_002E7C10`/`func_002EB0A8` esperando os jobs. O PM só conhece a imagem 90, então todo salto para `0x4000+` errava o lookup e caía no micro-passo → interpretador. `runtime/stubs.cpp` passou a registrar os 4 job modules (imagens 5..8) com `spu_overlay_register_region` (content EA do 1º GET, span = `p_filesz`, LS base `0x4000`: `0x004A3780+0x12160`, `0x004B6200+0x22580`, `0x004D9100+0x16950`, `0x004F0080+0x076A0`); a simulação do `spu_overlay_note_get` sobre os 45 GETs de código do `run_atom1` (5 cargas × 9 chunks) mantém o slot da imagem 6 residente sem clears, e os GETs de dados do PM (`0xC00`, `0xD00`, `0x27400+`, `0x3B000+`) ficam fora do span. Runtime reconstruído (`exit 0`): `Gow3Recomp.exe` **118.486.528 bytes**, SHA-256 `a8f16193890296edb1b7a38e343ffcfe4ed50cf2d0771ff7f74af8df6cb00da5`; `--self-test` **124/124**. `GOW3_SPU_OVERLAYS=0` desliga os overlays para A/B. **Ganho de FPS não medido** (exige abrir o jogo) |
| Correções visuais no launcher (v0.2.9) | Cartão **CORREÇÕES VISUAIS (PATCHES E COMPATIBILIDADE)** na aba Gráficos com 2 linhas de 3 toggles: patches DoF/MLAA/Motion Blur (linha 1) e compatibilidade RSX **Mostrar faces ocultas** (`CULL_OFF`), **Inverter culling** (`CULL_FLIP`), **Forçar RGBA8** (`RT_FORCE_RGBA8`) (linha 2, `vis_cull_off`/`vis_cull_flip`/`vis_force_rgba8` no `launcher.ini`, padrão 0). O launcher só exporta a variável quando o toggle está ligado (o backend testa presença); vale na próxima vez que o jogo iniciar, com toast explicando. Semântica no backend do SDK (já existente em `rsx_d3d12_backend.c`): `CULL_OFF` = `D3D12_CULL_MODE_NONE` (duas faces), `CULL_FLIP` = inverte `FrontCounterClockwise`, `RT_FORCE_RGBA8` = render targets offscreen em `R8G8B8A8_UNORM` (paliativo, perde precisão HDR). UI testada com `PrintWindow` em projeto isolado (`shots29\v29_graph_visual_{default,culloff_on,all_on,culloff_off}.png`; cliques gravaram 1/1/1 e depois `vis_cull_off=0`) e env testada com runtime falso `.NET` (tudo desligado → as 3 variáveis `(null)` e patches 0; `cull_off+force_rgba8+patches` → `CULL_OFF=1`, `RT_FORCE_RGBA8=1`, `CULL_FLIP=(null)`, patches 1; só `cull_flip` → `CULL_FLIP=1`, demais `(null)`). O efeito visual de cada toggle nos quadros do jogo real não foi inspecionado imagem a imagem |
| Sem interpretador SPU e desempenho 3D (v0.2.9) | **Medido no jogo real**: com os lifts extras gerados por `scripts\gow3_spu_extra.py` (20 módulos de job brutos do EBOOT em LS `0x4000`, imagens 110..129; PM WwsJob em LS `0xA00`, FNV `0x7AE3FE49074DF128`, imagem 90; template posicional em `0x10000` com `--reloc`, imagem 130; re-lift das imagens 5/6/8 com entradas extras; `rawmods_register.c`/`jobmods_register.c`/`tmpl_register.c` compilados pelo runtime) + `keep_self` no `spu_channels.c` do patch do SDK (8 arquivos), a execução de 360 s (`run_long2`) teve **0 `[spu-interp]`**, 0 `[ms]`, 0 `[miss]`; a cena 3D (mesmo perfil de ~32.000 chamadas de textura / ~8.000 de PSO por 20 quadros) passou de **1,17–1,44 fps** (v0.2.7/v0.2.8) para **11,90–15,44 fps** (média 14,53; `run_tdump2` 330 s: 13,32–16,30 fps, média 14,62) — ~10×. Fase de vídeo ~60 fps. O script de lift extra foi validado ponta a ponta: 25 lifts (12.953 entradas, 73,7 s) byte-idênticos aos instalados em `work\spu\lifted` (só comentários de cabeçalho em 2 arquivos `*_register.c`). `scripts\lift.ps1` agora chama o script no passo 4 (log `lift-spu-extra.log`). Runtime: `build\runtime\Gow3Recomp.exe` **129.501.696 bytes** (123,5 MB), SHA-256 `e7f82776a73246383309c49da198b0b83d088cdf3d7d4c446c384fe6ae47aecb`; `Gow3Launcher.exe` v0.2.9 `15.719.936` bytes, `cb1eac12…ed236`, self-test **132/132** (exit 0). |
| Gargalo restante medido (v0.2.9) | Sampler só na thread principal (`PS3_SAMPLE=5;PS3_SAMPLE_MAIN=1`, 320 s, 36 relatórios, sem crash; com todos os threads o sampler crashou em ~80 s no vídeo): na cena 3D ~**60,2–61,2%** das amostras em `func_002E7C10`, ~9,5–10,5% em `func_0022F300`, ~7,9–9,0% em `func_002EB0A8`. `func_002EB0A8` tem um loop explícito que chama `func_002E7C10` até retornar 0 (espera ocupada por slots/trabalho do SPURS; `tdump` no 3D mostra `lr=0x002EB0E0` na maioria dos snapshots; `func_002E88A0`/`func_002E807C` chamam `cellSpursGetWorkloadInfo` em loop). A thread principal PPU fica em 98–100% de CPU, mas ~60% das amostras são esse spin; o trabalho PPU recompilado é ~30–40% (com `func_0022F300` ~10%, ~6–7 ms/quadro). Por quadro na cena 3D: 5 dispatches SPU async (image=2, fp `0xA235CC4D0CE38C05`, taskset `0x7003C780`), cada um com `CreateThread` (256 MB reserve) + `CloseHandle` no Windows (`spu_workload.c`). |
| Ainda **não** verificado no jogo real | Gameplay jogável além da intro/cena 3D alcançada (~14 fps na cena 3D medida, ~60 fps no vídeo; sem input automatizado para avançar), menus, save, áudio em gameplay, uso de GPU/VRAM, e o efeito visual de cada toggle de compatibilidade (`CULL_OFF`/`CULL_FLIP`/`RT_FORCE_RGBA8`) nos quadros do jogo real. O ganho adicional de fluidez exige atacar a espera ocupada/jobs SPU da v0.2.9 (não feito). O fluxo **JOGAR** do launcher com o runtime real foi executado na v0.2.5 via `WM_KEYDOWN`/VK_RETURN (não por clique físico do mouse) e o foco em primeiro plano não foi confirmado nessa sessão automatizada |

Detalhes em [`docs/status-e-roadmap.md`](docs/status-e-roadmap.md).

---

## Estrutura

```
gow3-recomp/
├─ launcher/
│  ├─ src/            launcher C++ (Win32 + GDI+): util, sfo, settings, locate, app, shaderopt, ui, music, res, update, main, selftest
│  └─ assets/         hero.jpg (arte do Kratos — embutida no EXE como RCDATA 102 e copiada para build\launcher\assets);
│                     music.mp3 (trilha de fundo embutida no EXE como recurso RCDATA 101)
├─ runtime/           runtime do jogo (Gow3Recomp), derivado de templates/project do ps3recomp
│  ├─ CMakeLists.txt  defaults: sdk/ps3recomp, work/recomp, work/spu/lifted
│  ├─ main.cpp        runner: EBOOT + layout PC (data\ + saves\)/legado, patches DoF/MLAA/Motion Blur, janela D3D12, cache de shaders e aquecimento
│  ├─ config.toml     referência das decisões do port (não é lido por ferramenta)
│  └─ README.md
├─ scripts/
│  ├─ setup.ps1           baixa/verifica o SDK ps3recomp v0.20.0, aplica os patches do projeto e cria o .venv
│  ├─ apply-sdk-patches.ps1  aplica scripts/patches/gow3recomp-v0.20.0.patch ao SDK em sdk/ps3recomp
│  ├─ fetch-ffmpeg.ps1    baixa o FFmpeg LGPL shared (win64) para work/ffmpeg (vídeo real no cellVdec)
│  ├─ lift.ps1            EBOOT.ELF → work/recomp (C++ PPU) + work/spu (imagens SPU); detecta o hash PPU e aplica a lista de patches 1.03
│  ├─ gow3_spu_extra.py   lifts extras do SPU a partir do EBOOT (PM WwsJob, template, 20 módulos brutos, imagens 5/6/8 com entradas extras)
│  ├─ ppu_hash.py         PPU hash no formato do RPCS3 (identifica o EBOOT 1.03)
│  ├─ build-runtime.ps1   compila build/runtime/Gow3Recomp.exe (clang-cl + Ninja), com FFmpeg se presente
│  ├─ build-launcher.ps1  compila build/launcher/Gow3Launcher.exe
│  ├─ prepare.ps1         lift (se preciso) + runtime — é o "Preparar tudo" do launcher
│  ├─ build-all.ps1       pipeline completo: lift + runtime + launcher
│  ├─ run.ps1             abre o launcher (padrão) ou roda o runtime no console (-Runtime)
│  ├─ decrypt-eboot.ps1   EBOOT.BIN (SELF) → EBOOT.ELF com o seu arquivo de chaves
│  ├─ update.ps1          autoatualização do launcher (Check / Download / Apply; embutido no EXE como RCDATA 103)
│  ├─ patches/            gow3recomp-v0.20.0.patch (fixes versionados aplicados ao SDK pristino) e ppu-insn-patches-1.03.json (patches DoF/MLAA/Motion Blur verificados do EBOOT 1.03)
│  └─ common.ps1          caminhos e helpers compartilhados
├─ tools/
│  └─ decrypt_self.py     decryptador SELF (MIT, de sp00nznet/twistedmetal); sem chaves embutidas
├─ sdk/ps3recomp/     SDK ps3recomp v0.20.0 (baixado pelo setup e patchado por apply-sdk-patches.ps1; ignorado pelo git)
├─ game/              coloque aqui o dump em layout PC: game/data/EBOOT.ELF (conteúdo do USRDIR) + game/saves/ (criado ao jogar); game/PS3_GAME/USRDIR/EBOOT.ELF legado continua aceito
├─ work/              gerado: meta/, recomp/, spu/, shadercache/, logs/, lift-state.ini, shader-opt-state.ini
├─ build/             gerado: runtime/Gow3Recomp.exe, launcher/Gow3Launcher.exe
├─ docs/              arquitetura, pipeline, build, status e roadmap
└─ .venv/             Python do projeto (criado pelo setup.ps1)
```

---

## Requisitos

- Windows 10/11 x64
- Python 3.10+ (o `setup.ps1` cria o `.venv` com `capstone`, `construct`, `tabulate`, `tqdm`, `pycryptodome`)
- `clang-cl` (LLVM) + headers/libs MSVC + `cmake` + `ninja`
  - O projeto procura automaticamente: `clang-cl` no `PATH`, `%LOCALAPPDATA%\AllStarsPort\LLVM\bin`, `C:\Program Files\LLVM\bin`; MSVC no `%LOCALAPPDATA%\AllStarsPort\MSVC\env.bat` ou Visual Studio Build Tools (`vcvars64.bat`).
  - Para caminhos diferentes, defina `GOW3_CLANG_CL` (caminho do `clang-cl.exe`), `PORT_LLVM`, `PORT_MSVC`.
- PowerShell 5.1+ (os scripts são ASCII puro de propósito)
- GPU com driver D3D12 (o runtime usa o backend D3D12 do ps3recomp no Windows)
- FFmpeg LGPL shared (opcional, mas sem ele o vídeo da intro fica preto): `powershell -File scripts\fetch-ffmpeg.ps1` baixa os headers e DLLs para `work\ffmpeg`; o build liga o `cellVdec` real e copia as DLLs para `build\runtime`. O FFmpeg é carregado em runtime (não é linkado nem redistribuído no repositório)

## Início rápido

```powershell
# 1) SDK + Python do projeto (uma vez)
powershell -ExecutionPolicy Bypass -File scripts\setup.ps1

# 1b) FFmpeg LGPL para o vídeo real (uma vez; recomendado)
powershell -ExecutionPolicy Bypass -File scripts\fetch-ffmpeg.ps1

# 2) Coloque o dump de God of War III (PS3) em game\data\ (layout PC):
#    game\data\EBOOT.ELF                       (já decriptado — ex.: extraído pelo RPCS3)
#    + o restante do conteúdo do USRDIR (PSARC, CINEMATICS, SOUNDS, ...)
#    ou game\data\EBOOT.BIN                    (SELF retail; o launcher pede o seu arquivo de chaves)
#    game\PS3_GAME\USRDIR\EBOOT.ELF (layout de disco legado) também é aceito
#    Os saves e troféus ficam em game\saves\ (trophies\ dentro dele).

# 3) Compile launcher + runtime + lift (ou use o launcher depois de compilar o launcher)
powershell -ExecutionPolicy Bypass -File scripts\build-all.ps1

# 4) Abra o launcher
powershell -ExecutionPolicy Bypass -File scripts\run.ps1
```

Sem dump ainda? Compile e abra o launcher mesmo assim — ele mostra o que falta em
cada etapa e roda o lift/build em segundo plano:

```powershell
powershell -ExecutionPolicy Bypass -File scripts\setup.ps1
powershell -ExecutionPolicy Bypass -File scripts\build-launcher.ps1
powershell -ExecutionPolicy Bypass -File scripts\run.ps1
```

---

## Launcher

`build\launcher\Gow3Launcher.exe` — janela Win32 sem moldura desenhada com GDI+
(DPI-aware por monitor), tema escuro, barra lateral de vidro com status do jogo e
navegação por 5 seções. O fundo é a arte do Kratos (`launcher\assets\hero.jpg`,
também copiada para `build\launcher\assets\`), com os cartões de conteúdo em vidro
translúcido para a arte aparecer atrás. Na barra de título ficam os indicadores
**MÚSICA** (trilha de fundo) e **ONLINE**, além de minimizar, maximizar e fechar.

| Seção | O que faz |
|---|---|
| **Início** | Botão **JOGAR**, cartão do jogo (título, chip `PC` + `data\ + saves\`, pasta, executável, SHA-256), **Próximos passos** (Localizar o jogo, Decriptar EBOOT.BIN, Lift PPU + SPU, Compilar o runtime, com botões **Alterar pasta…**, **Abrir**, **Preparar tudo**, **Liftar**, **Compilar**), **Saída recente** (log atual, **Abrir pasta**, **Atualizar**) |
| **Mods / Dublagem** | 1) Decriptar `EBOOT.BIN` (opcional, botão `Chaves…`), 2) Lift PPU + SPU, 3) Compilar runtime, 4) Preparar tudo — com saída ao vivo, barra de progresso e **Cancelar** |
| **Configurações** | Pasta do jogo (com **Alterar pasta…** e **Detectar** → `game\`, texto explicando `data\` + `saves\`), Executável ELF (override avançado), Arquivo de chaves (scetool) e informações de caminhos (Launcher, Runtime, Lift, Logs, SDK, Projeto, Chaves, Saves) |
| **Atualizações** | Versão instalada, status da última verificação, botões **Baixar e atualizar**, **Verificar agora** e **Abrir release no navegador**, toggle **Verificar atualizações ao iniciar** (`update_check`), explicação do processo e caminhos de estado/pacote |
| **Gráficos** | **Resolução da janela** (1280×720, 1600×900, 1920×1080, 2560×1440), **Limite de quadros** (60, 75, 90, 120, 144, 165, 180, 240 FPS → `fps` no INI / `GOW3_FPS`), **Otimização de shaders e pipelines** (status, estatísticas do cache, **Otimizar agora** / **Refazer otimização**, **Limpar cache**, **Abrir pasta**, tempo de aquecimento 30/60/120/180/300 s, toggle **Cache persistente**, toggle **Compilar antes de jogar (uma vez)**), **CORREÇÕES VISUAIS (PATCHES E COMPATIBILIDADE)** (2 linhas de 3 toggles: linha 1 **Sem Depth of Field**, **Sem MLAA**, **Sem Motion Blur** → `patch_dof`/`patch_mlaa`/`patch_mb` no INI / `GOW3_PATCH_*`, válidos só para o EBOOT 1.03; linha 2 **Mostrar faces ocultas**, **Inverter culling**, **Forçar RGBA8** → `vis_cull_off`/`vis_cull_flip`/`vis_force_rgba8` no INI / `CULL_OFF`/`CULL_FLIP`/`RT_FORCE_RGBA8` exportados só quando ligados; cada toggle mostra um toast com o nome, o estado, a variável e o efeito e vale na próxima vez que o jogo for iniciado) e mini painel Runtime/Lift/Jogo/Patches/Compat |

- Configurações são gravadas em `build\launcher\launcher.ini` (UTF-8, ao lado do EXE).
- Arte de fundo: o `build-launcher.ps1` embute `launcher\assets\hero.jpg` no EXE como `RCDATA 102` (`llvm-rc`), então o EXE sozinho já mostra a arte do Kratos sem precisar de arquivo externo. Um arquivo local tem prioridade como override: o launcher procura, nesta ordem, `kratos.png/.jpg/.jpeg/.bmp`, `hero.png/.jpg/.jpeg/.bmp` e `background.png/.jpg/.jpeg/.bmp` ao lado do EXE, em `assets\` ao lado do EXE e em `launcher\assets\`. Sem arquivo local nem arte embutida, desenha a arte procedural vetorial (Kratos, lâminas do exílio, templos, relâmpagos).
- Música de fundo embutida (`music=1` no `launcher.ini`, padrão ligada): o `build-launcher.ps1` converte `launcher\assets\music.mp3` no recurso `RCDATA 101` do EXE (`llvm-rc`), então o áudio vai dentro do próprio `Gow3Launcher.exe` e não depende de arquivo externo. Ao abrir, o launcher extrai a faixa para `%TEMP%\gow3-recomp-bgm-<pid>.mp3` e toca em loop via MCI/`winmm` (`music.cpp`); o temporário é apagado ao sair. O botão **MÚSICA** na barra de título liga/desliga. Ao clicar **JOGAR** a música é fechada (o `mpegvideo` do MCI reativava a janela minimizada durante o jogo) e volta a tocar quando o launcher é restaurado ao fim do runtime; `settings.music` mantém a preferência. Um arquivo local (`music.*`, `theme.*`, `bgm.*` ou `gow3.*`, `.mp3` antes de `.wav`) em `launcher\assets\`, em `assets\` ao lado do EXE ou ao lado do EXE tem prioridade sobre a faixa embutida (override opcional). O `build-launcher.ps1` copia apenas as imagens de fundo para `build\launcher\assets\`.
- Atualizações (`update_check=1` no `launcher.ini`, padrão ligado): ao abrir, o launcher consulta `releases/latest` no GitHub (API pública, sem token) usando `scripts\update.ps1` — que também vai embutido no EXE como `RCDATA 103` e é extraído para um `.ps1` temporário autodeletável. Se houver versão maior que a instalada, aparece um toast e um selo **NOVA** no item **ATUALIZAÇÕES** da barra lateral; a seção **Atualizações** mostra a versão instalada, a mais recente, a data/hora UTC da última verificação e o erro quando a consulta falha. **Baixar e atualizar** baixa `Gow3Launcher.exe` e `SHA256SUMS.txt` da release, confere o SHA-256, grava `work\update\result.ini` e chama `update.ps1 -Apply`: quando o launcher fecha, o EXE antigo vira `Gow3Launcher.old.exe`, o novo é movido para o lugar e iniciado, e o antigo é apagado; o log fica em `work\logs\launcher-update.log` e o estado em `work\update-state.ini`. Nada em `game\`, `work\recomp`, `build\runtime` ou `launcher.ini` é alterado pelo atualizador. O script também roda solto: `powershell -File scripts\update.ps1 -Check|-Download|-Apply ...`. Para testes/espelhos, `GOW3_UPDATE_API` sobrescreve a URL da API de checagem.
- Logs dos workers: `work\logs\launcher-lift.log`, `launcher-build.log`, `launcher-prepare.log`, `launcher-decrypt.log`; cada execução do runtime grava `work\logs\runtime-<timestamp>.log`; o aquecimento de shaders grava `work\logs\shader-optimize.log`.
- **Otimização de shaders e pipelines** (`shader_cache=1` no `launcher.ini`, padrão ligado): o runtime usa o cache persistente em `work\shadercache` (`V_<hash>_<len>.bin` para vertex shaders, `P_<hash>_<len>.bin` para pixel shaders; os PSOs D3D12 ficam só em memória). Na v0.2.6 o patch do SDK liga esse cache ao **backend D3D12 real** (`rsx_d3d12_backend.c`, formato `3GSC`: DXBC compilado + fonte HLSL para conferência no load) — antes só o `rsx_live_draw.c`, que o GOW3 não usa, lia/gravava o cache. O launcher passa `GOW3_SHADER_CACHE_DIR=<projeto>\work\shadercache` (o runtime mapeia para `RSX_SHADER_CACHE_DIR`); com o cache desligado passa `RSX_NO_SHADER_DISK_CACHE=1`. **Otimizar agora** inicia o runtime com `GOW3_WARMUP_SECONDS=<tempo>` (padrão 60 s): ele abre, compila os shaders e cria os pipelines D3D12 que o jogo usa, grava os binários de shader (`V_*`/`P_*`) no cache e fecha sozinho ao completar o tempo (`[warmup] complete seconds=.. frames=..`); o resultado fica em `work\shader-opt-state.ini` (status, ELF SHA-256, duração, quadros, contagem/tamanho do cache) e as execuções seguintes do **JOGAR** reutilizam o cache. **Refazer otimização** roda de novo; **Limpar cache** apaga só os `V_*`/`P_*.bin` e o estado. O cache é vinculado ao SHA-256 do EBOOT.ELF. **Compilar antes de jogar (uma vez)** (`precompile=1` no `launcher.ini`, padrão ligado, no espírito da opção do launcher de God of War: Ascension): enquanto o estado não está **PRONTA** para o ELF atual e o cache está ligado, o primeiro **JOGAR** dispara sozinho o aquecimento (`GOW3_WARMUP_SECONDS`, com o progresso no cartão e sem minimizar o launcher); ao terminar com sucesso o launcher abre o jogo automaticamente, e as execuções seguintes vão direto para o JOGAR (o estado `PRONTA` é conferido na hora). Se o aquecimento não concluir, o **JOGAR** seguinte inicia sem repetir a tentativa (os shaders restantes são compilados sob demanda e guardados no cache). Desligado: o **JOGAR** abre direto e os shaders são compilados conforme aparecem. Isto é o aquecimento único do runtime (shaders vistos no boot/tela de título e nas cenas alcançadas no tempo configurado), não um pré-compilador estático de todos os PSARC do jogo. Medição real frio×quente no jogo: ver tabela acima e `docs\status-e-roadmap.md` (o 1º bloco 3D cai de `pso 0.13 s` para `0.01 s` com cache quente; a taxa de quadros sustentada da cena de calibração continua limitada pelo código do convidado).
- **Patches visuais (`patch_dof`/`patch_mlaa`/`patch_mb` no `launcher.ini`, padrão 0)**: o `lift.ps1` identifica o EBOOT 1.03 pelo hash PPU e passa `--insn-patches scripts\patches\ppu-insn-patches-1.03.json` ao lifter, que troca as instruções por `if (guard) { alternativa } else { original }`; os guards (`g_port_patch_dof`, `g_port_patch_mlaa`, `g_port_patch_mb`) são ligados pelo runtime via `GOW3_PATCH_DOF`/`GOW3_PATCH_MLAA`/`GOW3_PATCH_MB`, que o launcher define a partir dos toggles da aba **Gráficos**. O runtime confere as palavras originais na memória antes de ligar (se o EBOOT não for o 1.03 esperado, desliga tudo e loga `patches desativados`) e o toggle de MLAA também zera a flag em `0x0052BF2C`. Tabela de endereços/palavras em [`docs/pipeline.md`](docs/pipeline.md).
- **Limite de quadros (`fps=60` por padrão, 60..240)**: o launcher grava `fps` no `launcher.ini` e passa `GOW3_FPS` ao runtime. No runtime, o relógio de quadros usa QPC (`QueryPerformanceCounter`) com período fracionário `1e6/fps` µs e waitable timer de alta resolução (fallback para timer comum/`cellGcm_fifo_kick_wait`), mantendo o pump de janela/FIFO. Acima de 60 FPS o runtime define `D3D12_VSYNC=0` (present sem vsync, com tearing quando suportado) a menos que `D3D12_VSYNC` já esteja definido no ambiente. **Ressalva honesta**: acima de 60 o vblank/relógio de quadros do GCM acelera junto; jogos presos ao vblank podem rodar mais rápido que o normal (aceleração do tempo de jogo), e a taxa efetiva depende do hardware e do EBOOT. Isso não foi testado com GOW3.
- O worker roda em segundo plano (`powershell -File scripts\<script>.ps1 ...`, janela oculta) e pode ser cancelado; o launcher continua utilizável.
- Atalhos: `Ctrl+1..5` troca de seção, `Ctrl+Tab` alterna, `F5` atualiza o status, `Enter` na seção Início dispara **JOGAR** quando estiver pronto.

Linha de comando do launcher:

```
Gow3Launcher.exe [--game <pasta>] [--tab 0..4] [--self-test [relatorio.txt]] [--version] [--help]
  --game <pasta>   usa a pasta do jogo apenas nesta execução (não altera o launcher.ini)
  --tab <0..4>     abre em Início (0), Mods / Dublagem (1), Configurações (2), Gráficos (3) ou Atualizações (4)
  --self-test      roda os 132 testes sem interface e grava o relatório (padrão: %TEMP%\gow3-launcher-selftest.txt)
```

### Regras de detecção (o que o launcher aceita)

- **Jogo localizado**: procura `EBOOT.ELF` (busca em largura até 4 níveis, ignorando `work`, `build`, `sdk`, `.venv`, `.git`, `scripts`, `tools`, `docs`, `logs`, `ps3_update`, `ps3_cache` etc.) e valida que é **ELF64 big-endian, `e_machine` 0x15 (PPU do PS3)**.
- **Rejeita com mensagem clara**: `SELF` (`EBOOT.BIN` criptografado → sugere decriptar), **ELF x86-64/PS4** (remaster God of War III Remastered — não é o alvo).
- `EBOOT.BIN` que já é um ELF é aceito normalmente.
- **PARAM.SFO**: parser com limites verificados; IDs conhecidos: `BCUS98111` (América do Norte), `BCUS98231` (América do Norte, Blu-ray) e `BCES00533` (Europa, Blu-ray). Outro ID é aceito com **aviso** ("versão do jogo não reconhecida") — nenhum ID é inventado. O `PARAM.SFO` é opcional no layout PC (procura em `data\PARAM.SFO` e na raiz).
- **Layout PC (padrão)**: `<pasta do jogo>\data\EBOOT.ELF` (+ conteúdo do antigo `USRDIR`) e `<pasta do jogo>\saves\`. O VFS root é a pasta do jogo; o launcher grava `PS3_SAVES_ROOT=<pasta>\saves` no ambiente do runtime, que cria `saves\trophies`. O layout legado `<root>\PS3_GAME\USRDIR\EBOOT.ELF` continua aceito (gera aviso de layout alternativo e usa o VFS derivado do caminho do ELF), assim como `USRDIR` solto.
- **JOGAR** só habilita quando: jogo localizado + `build\runtime\Gow3Recomp.exe` + `work\recomp\ppu_recomp.h`; se `work\lift-state.ini` existir, o SHA-256 do EBOOT.ELF atual precisa bater com o do lift.

## Runtime

`build\runtime\Gow3Recomp.exe <EBOOT.ELF> [vfs-root]`

- Sem `vfs-root`: usa `PS3_VFS_ROOT` ou deriva a raiz a partir do caminho do ELF: layout PC `<root>\data\EBOOT.ELF → <root>` (existe `<root>\data` e não `<root>\PS3_GAME`; loga `[boot] layout: PC (data/ + saves/)`, cria `saves\` e `saves\trophies\` e define `PS3_SAVES_ROOT`) ou legado `<root>\PS3_GAME\USRDIR\EBOOT.ELF → <root>` (`[boot] layout: PS3 legado (PS3_GAME/USRDIR)`). O patch do SDK também mapeia caminhos `/PS3_GAME/USRDIR/...` para `<prefixo>/data/...` em `sys_fs.c`.
- Variáveis: `GOW3_WIDTH`, `GOW3_HEIGHT` (padrão 1280×720), `PS3_TITLE` (padrão `God of War III`), `GOW3_ELF` (ELF quando não vem por argv), `GOW3_FPS` (60..240, padrão 60), `GOW3_PATCH_DOF` / `GOW3_PATCH_MLAA` / `GOW3_PATCH_MB` (`0`/`1`, padrão `0`; patches do EBOOT 1.03), `CULL_OFF` / `CULL_FLIP` / `RT_FORCE_RGBA8` (compatibilidade visual RSX/D3D12 lida pelo backend por **presença**; o launcher só exporta `=1` quando o toggle correspondente está ligado; também podem ser definidas à mão para teste), `GOW3_SHADER_CACHE_DIR` (cache persistente; mapeada para `RSX_SHADER_CACHE_DIR`), `GOW3_WARMUP_SECONDS` (0..3600; >0 ativa o aquecimento e encerra com `[warmup] complete`), `GOW3_ALLOW_SPU_INTERP=1` (reabilita `SPU_INTERP_UNLIFTED`, só para diagnóstico), `GOW3_SPU_OVERLAYS=0` (desliga os overlays SPU dos job modules do PM WwsJob; padrão ligado), `GOW3_THREAD_DUMP=1` (a cada 2,5 s imprime no stderr CPU/`cia`/`lr` da thread principal e o estado das threads PPU — diagnóstico), `D3D12_VSYNC` (`0` desliga o vsync; o runtime já define `0` sozinho quando `GOW3_FPS > 60` e a variável não existe). O runtime define `GCM_PARK_GRACE_MS=3000` quando a variável não existe (o padrão de 50 ms do SDK é curto demais para o GOW3; um valor explícito no ambiente vence). `GOW3_W11_HOLD=0` desliga o hold do workload RsxSync wid 11 (diagnóstico). Diagnóstico de áudio do runtime: `AUDIO_RATE=1`, `AUDIO_PEAK=1`, `PS3_MUTE=1`, `AUDIO_WAV=<arquivo.f32>`.
- FFmpeg: o `cellVdec` do SDK carrega `avcodec-*.dll` em runtime; `runtime/main.cpp` pré-carrega `avcodec-*.dll` de `PS3RECOMP_FFMPEG_AVCODEC` ou da pasta do executável com `LOAD_WITH_ALTERED_SEARCH_PATH`, para as DLLs irmãs (`avutil`, `swresample`) serem encontradas. Sem as DLLs, o `cellVdec` usa o modo dummy (quadros pretos) e o jogo continua sem vídeo.
- Escala: o guest desenha em 1280×720 (`cellVideoOut` responde resolução 2); o patch do backend D3D12 mapeia a superfície de display 1280×720 para a janela do host (ex.: 1600×900, 1920×1080) preservando o aspecto e centralizando; alvos offscreen não mudam.
- Log de boot: `[boot] fps limit: <n> (frame clock <ms> ms)`, `[boot] shader cache: <pasta|disabled>`, `[boot] warm-up: <n> s`, `[boot] PC layout: data=... saves=...`, `[boot] layout: PC (data/ + saves/)` ou `PS3 legado (PS3_GAME/USRDIR)`, `[boot] patches: DoF=<0|1> MLAA=<0|1> MotionBlur=<0|1>` (ou `desativados`, ou `EBOOT nao e a versao 1.03 esperada - patches desativados`) e, se `SPU_INTERP_UNLIFTED` estava no ambiente, `[boot] SPU: SPU_INTERP_UNLIFTED desativado`.
- O launcher inicia o runtime com o ambiente montado, sem janela de console, e redireciona stdout/stderr para `work\logs\runtime-<timestamp>.log`. O runtime é criado com `SW_SHOWNORMAL` (os workers PowerShell continuam com `SW_HIDE`) e o patch do SDK força a janela do jogo visível em `create_window`; ao clicar **JOGAR** o launcher se minimiza, traz a janela do jogo para frente e volta ao terminar o jogo. O aquecimento de shaders continua rodando oculto.
- Código-fonte em `runtime/` (o mesmo do template do SDK, com `Gow3Recomp` e defaults de caminho). Ver `runtime/README.md`.

### Recomp x emulação: o que é nativo e o que ainda vem do SDK

- **PPU**: 100% recompilado estaticamente para C++ (`work\recomp\ppu_recomp_*.cpp`); o SDK v0.20.0 não traz interpretador PPU, e este projeto não adiciona nenhum.
- **SPU**: o `lift.ps1` (e o launcher, que não passa `-NoSpu`) extrai e lifta as imagens SPU embutidas no EBOOT para C++ (`work\spu\lifted`), compiladas no runtime com `PORT_ENABLE_SPU=ON`. Na v0.2.9 o passo de SPU do lift também chama `scripts\gow3_spu_extra.py`, que gera a partir do EBOOT do usuário os lifts dos 20 módulos de job brutos (LS `0x4000`, imagens 110..129), do PM WwsJob (LS `0xA00`, FNV `0x7AE3FE49074DF128`, imagem 90), do template posicional (lift canônico em `0x10000` com `--reloc`, imagem 130) e o re-lift das imagens 5/6/8 com entradas extras. O PM WwsJob carrega em runtime os job modules do EBOOT em LS `0x4000`; o runtime (`runtime/stubs.cpp`) também registra os 4 job modules (imagens 5..8) como overlays de código residente via `spu_overlay_register_region` (EA de origem do 1º GET + span do `PT_LOAD`, LS base `0x4000`), e o `keep_self` no `spu_channels.c` (patch do SDK) evita invalidar esse overlay quando um DMA de dados do próprio módulo toca o span. Com isso, no jogo real, o interpretador SPU não é mais executado: a execução de 360 s da v0.2.9 teve **0 `[spu-interp]`** (o `SPU_INTERP_UNLIFTED`, que interpreta código SPU não liftado, é forçado a desligado no boot do runtime, salvo `GOW3_ALLOW_SPU_INTERP=1`; o interpretador do SDK continua no código como fallback de diagnóstico). A cena 3D medida passou de 1,17–1,44 fps (v0.2.7/v0.2.8) para 11,90–15,44 fps (v0.2.9, ~10×).
- **HLE (syscalls/firmware) e RSX/GCM → D3D12**: continuam sendo camadas do SDK (`sdk/ps3recomp`): não há PRX de firmware nem GPU RSX física no PC, então os serviços de sistema e os comandos GCM/RSX precisam ser atendidos por HLE/tradução para D3D12. "Remover emulação" aqui significa não usar interpretadores/fallbacks desnecessários no código do jogo, não fingir que HLE/RSX do SDK deixaram de existir.
- **Patches do SDK**: o `sdk/ps3recomp` é baixado pristino pelo `setup.ps1` (ignorado pelo git) e recebe apenas o patch versionado `scripts\patches\gow3recomp-v0.20.0.patch` via `scripts\apply-sdk-patches.ps1` (aplicado por `setup.ps1` e `build-runtime.ps1`; **8 arquivos**, 30.073 bytes): escala da saída + getter de resolução, janela do jogo forçada visível, hold do wid 11, helpers de taskset SPU, `keep_self` em `spu_channels.c`, layout PC no VFS (`sys_fs.c`), saves/troféus em `PS3_SAVES_ROOT` (`cellSaveData.c`, `sceNpTrophy.c`) e cache persistente de shaders no backend D3D12 real (`rsx_d3d12_backend.c`). Os fixes específicos do jogo (HLE da LFQueue, `cellGame_init_from_paramsfo`, layout PC, patches de instrução, pré-carga do FFmpeg, `GCM_PARK_GRACE_MS` padrão) ficam em `runtime/main.cpp` e `runtime/stubs.cpp`.

Rodar direto no console:

```powershell
powershell -ExecutionPolicy Bypass -File scripts\run.ps1 -Runtime -Elf game\data\EBOOT.ELF -Width 1920 -Height 1080
# layout legado continua funcionando: -Elf game\PS3_GAME\USRDIR\EBOOT.ELF
```

---

## Scripts

Todos ficam em `scripts\`; os parâmetros e exemplos estão no cabeçalho de cada um:

| Script | Para que serve | Parâmetros principais |
|---|---|---|
| `setup.ps1` | Baixa e verifica o SDK ps3recomp v0.20.0 (SHA-256 fixo), aplica os patches do projeto, cria `.venv`, instala deps e testa imports | `-Force`, `-SkipVenv` |
| `apply-sdk-patches.ps1` | Aplica `scripts\patches\gow3recomp-v0.20.0.patch` ao SDK em `sdk\ps3recomp` (normaliza CRLF→LF, idempotente) | — |
| `fetch-ffmpeg.ps1` | Baixa o FFmpeg LGPL shared win64 para `work\ffmpeg` (headers em `include\`, DLLs em `bin\`) | `-Force` |
| `lift.ps1` | `ppu_loader` → `ppu_hash.py` (identifica o EBOOT 1.03) → `ppu_lifter --chunk-lines N --jobs N [--insn-patches ...]` → `gen_hle_nids --all` → (opcional) `extract_spu_images` → `build_spu_workloads --constructor` → `gow3_spu_extra.py`. Grava `work\lift-state.ini` (inclui `ppu_hash` e `patches`) | `-Elf`, `-GameDir`, `-FunctionsJson`, `-ChunkLines` (padrão 150000), `-Jobs`, `-NoSpu` |
| `gow3_spu_extra.py` | Lê o EBOOT.ELF do usuário e gera em `work\spu\` os lifts extras de SPU (20 módulos de job brutos → imagens 110..129; PM WwsJob → imagem 90; template posicional → imagem 130; imagens 5/6/8 com entradas extras) e os `*_register.c` correspondentes. Nada do jogo vai para o repositório | `--elf`, `--spu`, `--tools`, `--only` (subconjunto para teste: `pm`, `tmpl`, `img5`, `img6`, `img8`, `raw`, `all`) |
| `build-runtime.ps1` | CMake + Ninja + clang-cl → `build\runtime\Gow3Recomp.exe`; aplica o patch do SDK, liga `PS3RECOMP_FFMPEG_RUNTIME=ON` se `work\ffmpeg` tiver headers e copia as DLLs do FFmpeg para `build\runtime`; se `build\runtime` veio copiado de outra pasta (cache/ninja com caminhos antigos), descarta os arquivos gerados e reconfigura do zero; log em `work\logs\build-runtime.log` | `-BuildDir`, `-RecompDir`, `-SpuDir`, `-Config`, `-Jobs`, `-NoSpu`, `-Clean` |
| `build-launcher.ps1` | Compila e linka `launcher\src\*.cpp` → `build\launcher\Gow3Launcher.exe` | `-Clean` |
| `prepare.ps1` | Lift se `work\recomp\ppu_recomp.h` não existe (ou `-Relift`) + `build-runtime.ps1` | `-Elf`, `-Relift`, `-NoSpu`, `-Jobs` |
| `build-all.ps1` | `prepare.ps1` + `build-launcher.ps1` | `-Elf`, `-Relift`, `-SkipLift`, `-NoSpu`, `-Jobs` |
| `run.ps1` | Sem `-Runtime`: abre o launcher. Com `-Runtime`: roda o runtime no console | `-Runtime`, `-Elf`, `-VfsRoot`, `-Width`, `-Height` |
| `decrypt-eboot.ps1` | Decripta `EBOOT.BIN` → `EBOOT.ELF` via `tools\decrypt_self.py` usando **o seu** arquivo de chaves | `-Keys` (obrigatório), `-EbootBin`, `-Out` |
| `update.ps1` | Autoatualização do launcher: consulta a última release, baixa e confere o SHA-256 do EXE e troca/reinicia o launcher | `-Check`, `-Download`, `-Apply -NewExe <exe> -TargetExe <exe> -ParentPid <pid>`, `-State`, `-OutDir`, `-ApiUrl`, `-SelfDelete` |

O `lift.ps1` procura o ELF nesta ordem: `-Elf` → `-GameDir` → `game\` → `game_dir` do `launcher.ini` → `launcher.ini` da raiz, aceitando `EBOOT.ELF`/`EBOOT.BIN` primeiro em `data\` (layout PC) e depois na raiz, em `USRDIR\` ou em `PS3_GAME\USRDIR\` (legado).

### Decriptação (opcional)

O projeto **não inclui nem baixa chaves**. Se o seu dump só tem `EBOOT.BIN`:

```powershell
powershell -ExecutionPolicy Bypass -File scripts\decrypt-eboot.ps1 -Keys "C:\seu\scetool_keys.txt"
# ou aponte direto:
powershell -ExecutionPolicy Bypass -File scripts\decrypt-eboot.ps1 -Keys "C:\seu\scetool_keys.txt" -EbootBin "D:\dump\data\EBOOT.BIN" -Out "D:\dump\data\EBOOT.ELF"
```

Também funciona com o `EBOOT.ELF` já extraído pelo RPCS3 (é o caminho recomendado).
O launcher usa o mesmo script (seção **Mods / Dublagem → Chaves… → Decriptar…**).

---

## Build manual (sem scripts)

```powershell
# runtime (exige work\recomp\ppu_recomp.h gerado pelo lift)
cmake -S runtime -B build/runtime -G Ninja -DCMAKE_BUILD_TYPE=Release `
  -DCMAKE_C_COMPILER=clang-cl -DCMAKE_CXX_COMPILER=clang-cl `
  -DPS3RECOMP_DIR=sdk/ps3recomp -DRECOMP_DIR=work/recomp -DSPU_DIR=work/spu/lifted
cmake --build build/runtime
```

O `clang-cl` precisa rodar dentro do ambiente MSVC (`vcvars64.bat` ou `env.bat` portátil) e os scripts já usam `/MD` (CRT dinâmico), porque o pacote MSVC portátil não traz `libcmt.lib`.
Detalhes de toolchain em [`docs/build.md`](docs/build.md).

## Documentação

- [`docs/arquitetura.md`](docs/arquitetura.md) — componentes, fluxo de dados, decisões de projeto
- [`docs/pipeline.md`](docs/pipeline.md) — o que cada ferramenta do ps3recomp faz e o que é gerado
- [`docs/build.md`](docs/build.md) — toolchain, variáveis de ambiente, diagnóstico de problemas
- [`docs/status-e-roadmap.md`](docs/status-e-roadmap.md) — o que foi verificado, o que falta para o GOW3 rodar e o que depende do dump
- `sdk/ps3recomp/docs/` — documentação original do SDK (runtime, PPU/SPU, RSX, SPURS, HLE...)

## Licenças e créditos

- **ps3recomp** — MIT, sp00nznet (SDK em `sdk/ps3recomp`, runtime base, ferramentas de lift).
- **tools/decrypt_self.py** — MIT, de sp00nznet/twistedmetal (sem chaves embutidas).
- **launcher/assets/hero.jpg** — ilustração de fundo do launcher (Kratos) fornecida pelo autor do projeto; é arte própria do launcher, não é asset extraído do jogo.
- **Música de fundo (`launcher/assets/music.mp3`)** — áudio extraído do vídeo *God of War III Walkthrough – The Credits HD* (MahaloVideoGames, `youtu.be/eJZsg6mBUTo`), link fornecido pelo autor do projeto; embutido no `Gow3Launcher.exe` a pedido do autor. Os direitos da faixa e do vídeo continuam sendo dos respectivos titulares.
- **FFmpeg (LGPL)** — bibliotecas compartilhadas `avcodec`/`avutil`/`swresample` usadas para decodificar o vídeo H.264 do jogo via `cellVdec`; **não** são linkadas nem redistribuídas neste repositório: `scripts\fetch-ffmpeg.ps1` baixa o build LGPL shared win64 de BtbN/FFmpeg-Builds para `work\ffmpeg` e o runtime as carrega em runtime.
- God of War III é marca e obra da Sony Interactive Entertainment / Santa Monica Studio. Este projeto não distribui nem contém qualquer material do jogo.
