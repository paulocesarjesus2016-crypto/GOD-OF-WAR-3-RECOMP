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

**Releases:** [v0.2.5 — janela do jogo abre imediatamente ao clicar JOGAR e boot limpo](https://github.com/paulocesarjesus2016-crypto/GOD-OF-WAR-3-RECOMP/releases/tag/v0.2.5) · [v0.2.4 — vídeo real (FFmpeg/cellVdec), escala da saída 1280×720 → janela e cena 3D in-engine renderizando](https://github.com/paulocesarjesus2016-crypto/GOD-OF-WAR-3-RECOMP/releases/tag/v0.2.4) · [v0.2.3 — otimização única de shaders/pipelines (cache persistente + aquecimento) e FPS 60–240](https://github.com/paulocesarjesus2016-crypto/GOD-OF-WAR-3-RECOMP/releases/tag/v0.2.3) · [v0.2.2 — atualização automática pelo GitHub](https://github.com/paulocesarjesus2016-crypto/GOD-OF-WAR-3-RECOMP/releases/tag/v0.2.2) · [v0.2.1](https://github.com/paulocesarjesus2016-crypto/GOD-OF-WAR-3-RECOMP/releases/tag/v0.2.1) · [v0.1.0](https://github.com/paulocesarjesus2016-crypto/GOD-OF-WAR-3-RECOMP/releases/tag/v0.1.0) · [todas as releases](https://github.com/paulocesarjesus2016-crypto/GOD-OF-WAR-3-RECOMP/releases)

---

## Estado atual (o que foi verificado de verdade)

| Etapa | Situação |
|---|---|
| `scripts/setup.ps1` (SDK + `.venv`) | Verificado nesta máquina: SDK v0.20.0 (SHA-256 conferido), deps Python instaladas |
| Build do runtime com o template do SDK | Verificado com o lift sintético de `make_smoke_elf.py`: `Gow3Recomp.exe` compilado, D3D12 inicializou na RTX 3060, 3 frames, `[smoke] PASS` |
| Launcher (`scripts/build-launcher.ps1`) | Compila e linka sem erros nem warnings: `build/launcher/Gow3Launcher.exe` (v0.2.5, 15.676.928 bytes / 15.309 KB, 12 fontes, com a música (`RCDATA 101`), a arte do Kratos (`RCDATA 102`) e o script de atualização (`RCDATA 103`) embutidos); `launcher\assets\hero.jpg` também é copiada para `build\launcher\assets\` |
| Self-test do launcher (`--self-test`) | **108/108** verificações passando (sem interface), incluindo presença, extração e limpeza do áudio embutido, presença da arte embutida e comparação de versões, leitura de `update-state.ini`/`result.ini`, extração do script de atualização embutido, `shaderopt` (cache, estado, marcador de aquecimento, limpeza) e `fps`/`shader_cache`/`shader_opt_seconds` nas configurações |
| Interface do launcher | 5 seções renderizadas e capturadas em execução real via `PrintWindow` (Início, Mods / Dublagem, Configurações, Gráficos, Atualizações), com a arte de fundo do Kratos embutida no EXE (`launcher/assets/hero.jpg` como `RCDATA 102`, usada quando não há arquivo local de override), fallback procedural vetorial e o botão **MÚSICA** na barra de título (trilha de fundo embutida no EXE, em loop via MCI/`winmm`, ligada por padrão). Na v0.2.3 a seção **Gráficos** foi exercitada com cliques Win32 (tiles de FPS gravando `fps=` no `launcher.ini`, tempo de aquecimento ciclando 60→120 s, toggle de cache gravando `shader_cache=0/1`, limpar cache) e com um runtime falso que simulou o aquecimento (gravação de `V_*.bin`/`P_*.bin`, estado `running`→`ok`, falha com código 3 e limpeza). O runtime real não foi executado (sem dump) |
| Otimização de shaders e FPS 60–240 (v0.2.3) | Launcher: seletor de FPS `{60, 75, 90, 120, 144, 165, 180, 240}` (`GOW3_FPS`), cache persistente em `work\shadercache` (`GOW3_SHADER_CACHE_DIR`, ou `RSX_NO_SHADER_DISK_CACHE=1` com o cache desligado), aquecimento único em `work\shader-opt-state.ini` + `work\logs\shader-optimize.log` (`GOW3_WARMUP_SECONDS`, padrão 60 s, opções 30/60/120/180/300 s), botões **Otimizar agora/Refazer**, **Limpar cache**, **Abrir pasta**. O teste com o runtime falso confirmou as variáveis recebidas, o estado `running`→`ok` com `frames=8640`, 6 binários de cache e o fluxo de erro/limpeza; com o cache desligado o runtime recebeu `RSX_NO_SHADER_DISK_CACHE=1`. Runtime (`runtime/main.cpp`): compila com `clang-cl /c /W3` sem erros nem warnings; o relógio de quadros passou a usar QPC + waitable timer de alta resolução com período fracionário `1e6/fps` µs, `D3D12_VSYNC=0` automático acima de 60 FPS (preservando um `D3D12_VSYNC` explícito), `[boot] fps limit`, `[boot] shader cache`, `[warmup] complete`, e desliga `SPU_INTERP_UNLIFTED` por padrão. **Não testado com o jogo real**: compilação/link do runtime com o lift de GOW3, ganho de fluidez/uso de GPU/CPU/VRAM/RAM e taxa efetiva acima de 60 FPS dependem do dump |
| Atualizações do launcher | Verificação automática ao iniciar consultou a API do GitHub a partir do EXE standalone (`update-state.ini` gravado com `status=ok`), botão **Verificar agora** repetiu a consulta e o toggle gravou `update_check=0` no `launcher.ini`. Fluxo completo **Verificar → Baixar e atualizar → aplicar → reiniciar** exercitado com um servidor local (API + release simuladas, `GOW3_UPDATE_API`): o download passou pelo SHA-256, o EXE foi trocado (hash do alvo = hash do pacote), o processo antigo saiu e o novo subiu. Na publicação da v0.2.3 o fluxo real foi exercitado: o EXE v0.2.2 baixado da release do GitHub detectou a v0.2.3 (`ATUALIZAÇÃO DISPONÍVEL`), o clique em **Baixar e atualizar** baixou o novo EXE + `SHA256SUMS.txt`, conferiu o SHA-256 (idêntico ao asset publicado `925a3dca…f609ff1a`), gravou `result.ini`/`apply.log` com `status=ok`, o processo antigo saiu e a nova instância v0.2.3 abriu (capturas via `PrintWindow` antes e depois) |
| `scripts/lift.ps1` | Caminho de erro testado (ELF sem funções) e caminho de sucesso testado com um EBOOT.ELF real de PS3 de outro título (12 funções de entrada → 5068 funções, 1243 chunks, ~1,02 GB, 4 min 26 s, `gen_hle_nids` com 1244 handlers); artefatos apagados depois. O build do runtime com esse lift não foi executado (grande demais); lift/boot de GOW3 não foram executados (sem dump) |
| Lift + boot de **God of War III** | **Executado com o dump local do usuário** (não incluído no repositório). Lift real: `work\lift-state.ini` com `elf_sha256=fc8e9fae76de774127992689f2336185468ed4fc0ca97e5dafdef11d22fe18ef`, `ppu_chunks=80`, `spu_images=8`, `elapsed_seconds=341`. Runtime compilado (clang-cl + Ninja, ~165 alvos) e executado: `cellGame_init_from_paramsfo` lê o `PARAM.SFO` do jogo, SPURS/PM (`image 90`, `gow3_pm_wwsjob`) e as 8 imagens SPU de workload (imagens 1..8) rodam, a fila LFQueue PPU→SPU foi destravada em `runtime/stubs.cpp` (HLE `_cellSpursLFQueueInitialize` + `_cellSpursLFQueuePushBody` e wake do consumidor) e o boot chega a `cellVdec`/GS/vídeo/pad/troféu e à intro. Verificado em execuções de até 200 s: 0 esperas `EventFlagWait BLOCKED`, PPU/SPU/RSX sem travar |
| Vídeo e saída visual (v0.2.4) | **Verificado com o dump local**: o H.264 da intro é decodificado pelo FFmpeg LGPL carregado em runtime (`[ffmpeg] libavcodec 63.37.100 loaded`, `[cellVdec] decoding with libavcodec`) — 330 quadros 1280×720 na primeira sequência (`GetPicture #330`, `EndSeq`, `Close`) e uma segunda sequência (`Open`/`StartSeq`); sem FFmpeg o `cellVdec` cai no modo dummy e devolve quadros pretos. A saída 1280×720 do guest passou a ser escalada (aspecto preservado, centralizada) para a janela do host no backend D3D12; capturas via `CELLMARK_DUMP` (1600×900) mostram a intro em vídeo preenchendo a tela e, depois dela, quadros da cena 3D in-engine (~185–189 draws por quadro, ex.: cena da tempestade) renderizados em 1600×900 |
| `scripts\apply-sdk-patches.ps1` + `scripts\patches\gow3recomp-v0.20.0.patch` | Aplicado automaticamente por `setup.ps1` e `build-runtime.ps1` sobre o SDK pristino v0.20.0 (4 arquivos): escala display + getter de resolução (`cellVideoOut.c`, `rsx_d3d12_backend.c`), janela do jogo forçada visível (`ShowWindow(hwnd, SW_SHOW)` + `SetForegroundWindow(hwnd)` em `create_window` de `rsx_d3d12_backend.c`), hold do workload RsxSync wid 11 enquanto as tasks do barrier `0x64A500` estão em curso (`cellSpurs.c`) e helpers de taskset SPU (`spu_taskset_pass_busy`, `spu_taskset_signal_parked_obj_any`, `spu_taskset_ts_for_wait_obj` em `spu_workload.c`). Aplicação verificada: `git apply` ida e volta reproduz o SDK pristino byte a byte; o runtime compila e o teste de 200 s acima foi feito só com o SDK pristino + patch (sem instrumentação temporária) |
| `scripts\fetch-ffmpeg.ps1` + `scripts\build-runtime.ps1` | Baixa o FFmpeg LGPL shared win64 para `work\ffmpeg`; o `build-runtime.ps1` detecta os headers e configura `PS3RECOMP_FFMPEG_RUNTIME=ON` + `PS3RECOMP_FFMPEG_INCLUDE_DIR`, e copia `avcodec-*.dll`, `avutil-*.dll` e `swresample-*.dll` para `build\runtime`; `runtime/main.cpp` pré-carrega o `avcodec-*.dll` com `LOAD_WITH_ALTERED_SEARCH_PATH` antes do boot (resolve as dependências na mesma pasta, inclusive via `PS3RECOMP_FFMPEG_AVCODEC`) |
| Janela imediata e boot limpo (v0.2.5) | **Verificado com o dump local**: `Gow3Launcher.exe --game "J:\JOGOS PC PORT\God of War III"` com `JOGAR` disparado por `WM_KEYDOWN`/VK_RETURN — o runtime sobe e a janela `ps3recomp_d3d12` fica visível **0,22 s** depois, o launcher se minimiza (`IsIconic=True`) e é restaurado ao encerrar o runtime; capturas `PrintWindow` em 5/20/40/60 s mostram a janela visível (quadro de vídeo em 40 s, PNG de 2.052.545 bytes) e o log de 60 s (316.845 bytes, 4.230 linhas) tem `[cellVdec] Open`/`[ffmpeg] libavcodec 63.37.100 loaded` e **zero** marcadores de depuração. Lançando o runtime direto com `SW_HIDE`, a janela também aparece (visível em 0,17–0,42 s), o 1º `[PRESENT]` sai em 1,11 s e o 1º `[cellVdec] Open` em **14,89 s**; stderr de 25 s = 131.851 bytes / 1.842 linhas (contra 3.556.832 bytes / 29.717 linhas em 200 s na v0.2.4, sendo 15.003 `[w8tr]` + 5.000 `[pm36e0]` + 120/150/150/2 de instrumentação removida dos fontes SPU liftados). O foco em primeiro plano (`SetForegroundWindow`) não foi confirmado no teste automatizado (sessão sem foco interativo); a janela ficou visível, minimizada/restaurada corretamente. Runtime v0.2.5 reconstruído: 118.479.872 bytes, SHA-256 `366c7138307bd9dcfaf1cea4e68138947837449f59deead0a953d49cd9ea6460`; launcher v0.2.5: 15.676.928 bytes, SHA-256 `38ac48d3f135599384db3c16369486c366a28fd071a15be8c2078f899b1aaca0`, `--self-test` 108/108. Com `music=1` (padrão do usuário), a música do launcher via MCI é fechada ao iniciar o jogo e religada ao voltar, evitando que o MCI reative a janela minimizada — testado na pasta `Nova pasta (2)` com o `Gow3Launcher.exe` da raiz: janela do jogo visível em 0,21 s, `iconicLaunch=True` em 5,1 s e 20,1 s, launcher restaurado (`iconic=False visible=True foreground=True`) após encerrar o runtime |
| Ainda **não** verificado no jogo real | Gameplay jogável (a transição além da intro foi observada só em log/capturas: segunda sequência de vídeo, cena in-engine e novos `Open`/`StartSeq` de `cellVdec`), menus, áudio, save, desempenho/FPS real (nada medido), uso de GPU/CPU/VRAM/RAM. O fluxo **JOGAR** do launcher com o runtime real foi executado na v0.2.5 via `WM_KEYDOWN`/VK_RETURN (não por clique físico do mouse) e o foco em primeiro plano não foi confirmado nessa sessão automatizada |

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
│  ├─ main.cpp        runner: EBOOT + VFS, janela D3D12 (GOW3_WIDTH/HEIGHT, PS3_TITLE, GOW3_FPS), cache de shaders e aquecimento
│  ├─ config.toml     referência das decisões do port (não é lido por ferramenta)
│  └─ README.md
├─ scripts/
│  ├─ setup.ps1           baixa/verifica o SDK ps3recomp v0.20.0, aplica os patches do projeto e cria o .venv
│  ├─ apply-sdk-patches.ps1  aplica scripts/patches/gow3recomp-v0.20.0.patch ao SDK em sdk/ps3recomp
│  ├─ fetch-ffmpeg.ps1    baixa o FFmpeg LGPL shared (win64) para work/ffmpeg (vídeo real no cellVdec)
│  ├─ lift.ps1            EBOOT.ELF → work/recomp (C++ PPU) + work/spu (imagens SPU)
│  ├─ build-runtime.ps1   compila build/runtime/Gow3Recomp.exe (clang-cl + Ninja), com FFmpeg se presente
│  ├─ build-launcher.ps1  compila build/launcher/Gow3Launcher.exe
│  ├─ prepare.ps1         lift (se preciso) + runtime — é o "Preparar tudo" do launcher
│  ├─ build-all.ps1       pipeline completo: lift + runtime + launcher
│  ├─ run.ps1             abre o launcher (padrão) ou roda o runtime no console (-Runtime)
│  ├─ decrypt-eboot.ps1   EBOOT.BIN (SELF) → EBOOT.ELF com o seu arquivo de chaves
│  ├─ update.ps1          autoatualização do launcher (Check / Download / Apply; embutido no EXE como RCDATA 103)
│  ├─ patches/            gow3recomp-v0.20.0.patch (fixes versionados aplicados ao SDK pristino)
│  └─ common.ps1          caminhos e helpers compartilhados
├─ tools/
│  └─ decrypt_self.py     decryptador SELF (MIT, de sp00nznet/twistedmetal); sem chaves embutidas
├─ sdk/ps3recomp/     SDK ps3recomp v0.20.0 (baixado pelo setup e patchado por apply-sdk-patches.ps1; ignorado pelo git)
├─ game/              coloque aqui o dump: game/PS3_GAME/USRDIR/EBOOT.ELF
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

# 2) Coloque o dump de God of War III (PS3) em game\ :
#    game\PS3_GAME\USRDIR\EBOOT.ELF            (já decriptado — ex.: extraído pelo RPCS3)
#    ou game\PS3_GAME\USRDIR\EBOOT.BIN         (SELF retail; o launcher pede o seu arquivo de chaves)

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
| **Início** | Botão **JOGAR**, cartão do jogo (título, TITLE_ID, região, versão, categoria, pasta, executável, SHA-256), **Próximos passos** (Localizar o jogo, Decriptar EBOOT.BIN, Lift PPU + SPU, Compilar o runtime, com botões **Alterar pasta…**, **Abrir**, **Preparar tudo**, **Liftar**, **Compilar**), **Saída recente** (log atual, **Abrir pasta**, **Atualizar**) |
| **Mods / Dublagem** | 1) Decriptar `EBOOT.BIN` (opcional, botão `Chaves…`), 2) Lift PPU + SPU, 3) Compilar runtime, 4) Preparar tudo — com saída ao vivo, barra de progresso e **Cancelar** |
| **Configurações** | Pasta do jogo (com **Alterar pasta…** e **Detectar** → `game\`), Executável ELF (override avançado), Arquivo de chaves (scetool) e informações de caminhos (Launcher, Runtime, Lift, Logs, SDK, Projeto, Chaves) |
| **Atualizações** | Versão instalada, status da última verificação, botões **Baixar e atualizar**, **Verificar agora** e **Abrir release no navegador**, toggle **Verificar atualizações ao iniciar** (`update_check`), explicação do processo e caminhos de estado/pacote |
| **Gráficos** | **Resolução da janela** (1280×720, 1600×900, 1920×1080, 2560×1440), **Limite de quadros** (60, 75, 90, 120, 144, 165, 180, 240 FPS → `fps` no INI / `GOW3_FPS`), **Otimização de shaders e pipelines** (status, estatísticas do cache, **Otimizar agora** / **Refazer otimização**, **Limpar cache**, **Abrir pasta**, tempo de aquecimento 30/60/120/180/300 s, toggle **Cache persistente**), **Notas de renderização** e mini painel Runtime/Lift/Jogo/SPU |

- Configurações são gravadas em `build\launcher\launcher.ini` (UTF-8, ao lado do EXE).
- Arte de fundo: o `build-launcher.ps1` embute `launcher\assets\hero.jpg` no EXE como `RCDATA 102` (`llvm-rc`), então o EXE sozinho já mostra a arte do Kratos sem precisar de arquivo externo. Um arquivo local tem prioridade como override: o launcher procura, nesta ordem, `kratos.png/.jpg/.jpeg/.bmp`, `hero.png/.jpg/.jpeg/.bmp` e `background.png/.jpg/.jpeg/.bmp` ao lado do EXE, em `assets\` ao lado do EXE e em `launcher\assets\`. Sem arquivo local nem arte embutida, desenha a arte procedural vetorial (Kratos, lâminas do exílio, templos, relâmpagos).
- Música de fundo embutida (`music=1` no `launcher.ini`, padrão ligada): o `build-launcher.ps1` converte `launcher\assets\music.mp3` no recurso `RCDATA 101` do EXE (`llvm-rc`), então o áudio vai dentro do próprio `Gow3Launcher.exe` e não depende de arquivo externo. Ao abrir, o launcher extrai a faixa para `%TEMP%\gow3-recomp-bgm-<pid>.mp3` e toca em loop via MCI/`winmm` (`music.cpp`); o temporário é apagado ao sair. O botão **MÚSICA** na barra de título liga/desliga. Ao clicar **JOGAR** a música é fechada (o `mpegvideo` do MCI reativava a janela minimizada durante o jogo) e volta a tocar quando o launcher é restaurado ao fim do runtime; `settings.music` mantém a preferência. Um arquivo local (`music.*`, `theme.*`, `bgm.*` ou `gow3.*`, `.mp3` antes de `.wav`) em `launcher\assets\`, em `assets\` ao lado do EXE ou ao lado do EXE tem prioridade sobre a faixa embutida (override opcional). O `build-launcher.ps1` copia apenas as imagens de fundo para `build\launcher\assets\`.
- Atualizações (`update_check=1` no `launcher.ini`, padrão ligado): ao abrir, o launcher consulta `releases/latest` no GitHub (API pública, sem token) usando `scripts\update.ps1` — que também vai embutido no EXE como `RCDATA 103` e é extraído para um `.ps1` temporário autodeletável. Se houver versão maior que a instalada, aparece um toast e um selo **NOVA** no item **ATUALIZAÇÕES** da barra lateral; a seção **Atualizações** mostra a versão instalada, a mais recente, a data/hora UTC da última verificação e o erro quando a consulta falha. **Baixar e atualizar** baixa `Gow3Launcher.exe` e `SHA256SUMS.txt` da release, confere o SHA-256, grava `work\update\result.ini` e chama `update.ps1 -Apply`: quando o launcher fecha, o EXE antigo vira `Gow3Launcher.old.exe`, o novo é movido para o lugar e iniciado, e o antigo é apagado; o log fica em `work\logs\launcher-update.log` e o estado em `work\update-state.ini`. Nada em `game\`, `work\recomp`, `build\runtime` ou `launcher.ini` é alterado pelo atualizador. O script também roda solto: `powershell -File scripts\update.ps1 -Check|-Download|-Apply ...`. Para testes/espelhos, `GOW3_UPDATE_API` sobrescreve a URL da API de checagem.
- Logs dos workers: `work\logs\launcher-lift.log`, `launcher-build.log`, `launcher-prepare.log`, `launcher-decrypt.log`; cada execução do runtime grava `work\logs\runtime-<timestamp>.log`; o aquecimento de shaders grava `work\logs\shader-optimize.log`.
- **Otimização de shaders e pipelines** (`shader_cache=1` no `launcher.ini`, padrão ligado): o runtime usa o cache persistente do SDK em `work\shadercache` (`V_<hash>_<len>.bin` para vertex shaders, `P_<hash>_<len>.bin` para pixel shaders; os PSOs D3D12 ficam só em memória). O launcher passa `GOW3_SHADER_CACHE_DIR=<projeto>\work\shadercache` (o runtime mapeia para `RSX_SHADER_CACHE_DIR`); com o cache desligado passa `RSX_NO_SHADER_DISK_CACHE=1`. **Otimizar agora** inicia o runtime com `GOW3_WARMUP_SECONDS=<tempo>` (padrão 60 s): ele abre, compila os shaders e cria os pipelines D3D12 que o jogo usa, grava os binários de shader (`V_*`/`P_*`) no cache e fecha sozinho ao completar o tempo (`[warmup] complete seconds=.. frames=..`); o resultado fica em `work\shader-opt-state.ini` (status, ELF SHA-256, duração, quadros, contagem/tamanho do cache) e as execuções seguintes do **JOGAR** reutilizam o cache. **Refazer otimização** roda de novo; **Limpar cache** apaga só os `V_*`/`P_*.bin` e o estado. O cache é vinculado ao SHA-256 do EBOOT.ELF. Sem o dump real de GOW3 não foi possível medir a redução de engasgos nem o consumo de GPU/CPU/VRAM/RAM.
- **Limite de quadros (`fps=60` por padrão, 60..240)**: o launcher grava `fps` no `launcher.ini` e passa `GOW3_FPS` ao runtime. No runtime, o relógio de quadros usa QPC (`QueryPerformanceCounter`) com período fracionário `1e6/fps` µs e waitable timer de alta resolução (fallback para timer comum/`cellGcm_fifo_kick_wait`), mantendo o pump de janela/FIFO. Acima de 60 FPS o runtime define `D3D12_VSYNC=0` (present sem vsync, com tearing quando suportado) a menos que `D3D12_VSYNC` já esteja definido no ambiente. **Ressalva honesta**: acima de 60 o vblank/relógio de quadros do GCM acelera junto; jogos presos ao vblank podem rodar mais rápido que o normal (aceleração do tempo de jogo), e a taxa efetiva depende do hardware e do EBOOT. Isso não foi testado com GOW3.
- O worker roda em segundo plano (`powershell -File scripts\<script>.ps1 ...`, janela oculta) e pode ser cancelado; o launcher continua utilizável.
- Atalhos: `Ctrl+1..5` troca de seção, `Ctrl+Tab` alterna, `F5` atualiza o status, `Enter` na seção Início dispara **JOGAR** quando estiver pronto.

Linha de comando do launcher:

```
Gow3Launcher.exe [--game <pasta>] [--tab 0..4] [--self-test [relatorio.txt]] [--version] [--help]
  --game <pasta>   usa a pasta do jogo apenas nesta execução (não altera o launcher.ini)
  --tab <0..4>     abre em Início (0), Mods / Dublagem (1), Configurações (2), Gráficos (3) ou Atualizações (4)
  --self-test      roda os 108 testes sem interface e grava o relatório (padrão: %TEMP%\gow3-launcher-selftest.txt)
```

### Regras de detecção (o que o launcher aceita)

- **Jogo localizado**: procura `EBOOT.ELF` (busca em largura até 4 níveis, ignorando `work`, `build`, `sdk`, `.venv`, `.git`, `scripts`, `tools`, `docs`, `logs`, `ps3_update`, `ps3_cache` etc.) e valida que é **ELF64 big-endian, `e_machine` 0x15 (PPU do PS3)**.
- **Rejeita com mensagem clara**: `SELF` (`EBOOT.BIN` criptografado → sugere decriptar), **ELF x86-64/PS4** (remaster God of War III Remastered — não é o alvo).
- `EBOOT.BIN` que já é um ELF é aceito normalmente.
- **PARAM.SFO**: parser com limites verificados; TITLE_IDs reconhecidos: `BCUS98231` (América do Norte) e `BCES00533` (Europa). Outro TITLE_ID é aceito com **aviso** ("ID não reconhecido") — nenhum ID é inventado.
- **VFS root**: pasta que contém `PS3_GAME` (layout padrão `<root>\PS3_GAME\USRDIR\EBOOT.ELF` → vfs `<root>`). Layout fora do padrão (ex.: `USRDIR` solto) gera aviso e o VFS é derivado do caminho do ELF, igual ao `derive_vfs_root` do runtime.
- **JOGAR** só habilita quando: jogo localizado + `build\runtime\Gow3Recomp.exe` + `work\recomp\ppu_recomp.h`; se `work\lift-state.ini` existir, o SHA-256 do EBOOT.ELF atual precisa bater com o do lift.

## Runtime

`build\runtime\Gow3Recomp.exe <EBOOT.ELF> [vfs-root]`

- Sem `vfs-root`: usa `PS3_VFS_ROOT` ou deriva a pasta acima de `PS3_GAME` a partir do caminho do ELF.
- Variáveis: `GOW3_WIDTH`, `GOW3_HEIGHT` (padrão 1280×720), `PS3_TITLE` (padrão `God of War III`), `GOW3_ELF` (ELF quando não vem por argv), `GOW3_FPS` (60..240, padrão 60), `GOW3_SHADER_CACHE_DIR` (cache persistente; mapeada para `RSX_SHADER_CACHE_DIR`), `GOW3_WARMUP_SECONDS` (0..3600; >0 ativa o aquecimento e encerra com `[warmup] complete`), `GOW3_ALLOW_SPU_INTERP=1` (reabilita `SPU_INTERP_UNLIFTED`, só para diagnóstico), `D3D12_VSYNC` (`0` desliga o vsync; o runtime já define `0` sozinho quando `GOW3_FPS > 60` e a variável não existe). O runtime define `GCM_PARK_GRACE_MS=3000` quando a variável não existe (o padrão de 50 ms do SDK é curto demais para o GOW3; um valor explícito no ambiente vence). `GOW3_W11_HOLD=0` desliga o hold do workload RsxSync wid 11 (diagnóstico).
- FFmpeg: o `cellVdec` do SDK carrega `avcodec-*.dll` em runtime; `runtime/main.cpp` pré-carrega `avcodec-*.dll` de `PS3RECOMP_FFMPEG_AVCODEC` ou da pasta do executável com `LOAD_WITH_ALTERED_SEARCH_PATH`, para as DLLs irmãs (`avutil`, `swresample`) serem encontradas. Sem as DLLs, o `cellVdec` usa o modo dummy (quadros pretos) e o jogo continua sem vídeo.
- Escala: o guest desenha em 1280×720 (`cellVideoOut` responde resolução 2); o patch do backend D3D12 mapeia a superfície de display 1280×720 para a janela do host (ex.: 1600×900, 1920×1080) preservando o aspecto e centralizando; alvos offscreen não mudam.
- Log de boot: `[boot] fps limit: <n> (frame clock <ms> ms)`, `[boot] shader cache: <pasta|disabled>`, `[boot] warm-up: <n> s` e, se `SPU_INTERP_UNLIFTED` estava no ambiente, `[boot] SPU: SPU_INTERP_UNLIFTED desativado`.
- O launcher inicia o runtime com o ambiente montado, sem janela de console, e redireciona stdout/stderr para `work\logs\runtime-<timestamp>.log`. O runtime é criado com `SW_SHOWNORMAL` (os workers PowerShell continuam com `SW_HIDE`) e o patch do SDK força a janela do jogo visível em `create_window`; ao clicar **JOGAR** o launcher se minimiza, traz a janela do jogo para frente e volta ao terminar o jogo. O aquecimento de shaders continua rodando oculto.
- Código-fonte em `runtime/` (o mesmo do template do SDK, com `Gow3Recomp` e defaults de caminho). Ver `runtime/README.md`.

### Recomp x emulação: o que é nativo e o que ainda vem do SDK

- **PPU**: 100% recompilado estaticamente para C++ (`work\recomp\ppu_recomp_*.cpp`); o SDK v0.20.0 não traz interpretador PPU, e este projeto não adiciona nenhum.
- **SPU**: o `lift.ps1` (e o launcher, que não passa `-NoSpu`) extrai e lifta as imagens SPU embutidas no EBOOT para C++ (`work\spu\lifted`), compiladas no runtime com `PORT_ENABLE_SPU=ON`. O interpretador SPU do SDK permanece apenas para o micro-passo de código gerado em tempo de execução (SMC, que não pode ser liftado estaticamente); o fallback opt-in `SPU_INTERP_UNLIFTED` (interpretar código SPU não liftado) é forçado a desligado no boot do runtime, salvo `GOW3_ALLOW_SPU_INTERP=1`.
- **HLE (syscalls/firmware) e RSX/GCM → D3D12**: continuam sendo camadas do SDK (`sdk/ps3recomp`): não há PRX de firmware nem GPU RSX física no PC, então os serviços de sistema e os comandos GCM/RSX precisam ser atendidos por HLE/tradução para D3D12. "Remover emulação" aqui significa não usar interpretadores/fallbacks desnecessários no código do jogo, não fingir que HLE/RSX do SDK deixaram de existir.
- **Patches do SDK**: o `sdk/ps3recomp` é baixado pristino pelo `setup.ps1` (ignorado pelo git) e recebe apenas o patch versionado `scripts\patches\gow3recomp-v0.20.0.patch` via `scripts\apply-sdk-patches.ps1` (aplicado por `setup.ps1` e `build-runtime.ps1`): escala da saída + getter de resolução, janela do jogo forçada visível, hold do wid 11 e helpers de taskset SPU. Os fixes específicos do jogo (HLE da LFQueue, `cellGame_init_from_paramsfo`, pré-carga do FFmpeg, `GCM_PARK_GRACE_MS` padrão) ficam em `runtime/main.cpp` e `runtime/stubs.cpp`.

Rodar direto no console:

```powershell
powershell -ExecutionPolicy Bypass -File scripts\run.ps1 -Runtime -Elf game\PS3_GAME\USRDIR\EBOOT.ELF -Width 1920 -Height 1080
```

---

## Scripts

Todos ficam em `scripts\`; os parâmetros e exemplos estão no cabeçalho de cada um:

| Script | Para que serve | Parâmetros principais |
|---|---|---|
| `setup.ps1` | Baixa e verifica o SDK ps3recomp v0.20.0 (SHA-256 fixo), aplica os patches do projeto, cria `.venv`, instala deps e testa imports | `-Force`, `-SkipVenv` |
| `apply-sdk-patches.ps1` | Aplica `scripts\patches\gow3recomp-v0.20.0.patch` ao SDK em `sdk\ps3recomp` (normaliza CRLF→LF, idempotente) | — |
| `fetch-ffmpeg.ps1` | Baixa o FFmpeg LGPL shared win64 para `work\ffmpeg` (headers em `include\`, DLLs em `bin\`) | `-Force` |
| `lift.ps1` | `ppu_loader` → `ppu_lifter --chunk-lines N --jobs N` → `gen_hle_nids --all` → (opcional) `extract_spu_images` → `build_spu_workloads --constructor`. Grava `work\lift-state.ini` | `-Elf`, `-GameDir`, `-FunctionsJson`, `-ChunkLines` (padrão 150000), `-Jobs`, `-NoSpu` |
| `build-runtime.ps1` | CMake + Ninja + clang-cl → `build\runtime\Gow3Recomp.exe`; aplica o patch do SDK, liga `PS3RECOMP_FFMPEG_RUNTIME=ON` se `work\ffmpeg` tiver headers e copia as DLLs do FFmpeg para `build\runtime`; se `build\runtime` veio copiado de outra pasta (cache/ninja com caminhos antigos), descarta os arquivos gerados e reconfigura do zero; log em `work\logs\build-runtime.log` | `-BuildDir`, `-RecompDir`, `-SpuDir`, `-Config`, `-Jobs`, `-NoSpu`, `-Clean` |
| `build-launcher.ps1` | Compila e linka `launcher\src\*.cpp` → `build\launcher\Gow3Launcher.exe` | `-Clean` |
| `prepare.ps1` | Lift se `work\recomp\ppu_recomp.h` não existe (ou `-Relift`) + `build-runtime.ps1` | `-Elf`, `-Relift`, `-NoSpu`, `-Jobs` |
| `build-all.ps1` | `prepare.ps1` + `build-launcher.ps1` | `-Elf`, `-Relift`, `-SkipLift`, `-NoSpu`, `-Jobs` |
| `run.ps1` | Sem `-Runtime`: abre o launcher. Com `-Runtime`: roda o runtime no console | `-Runtime`, `-Elf`, `-VfsRoot`, `-Width`, `-Height` |
| `decrypt-eboot.ps1` | Decripta `EBOOT.BIN` → `EBOOT.ELF` via `tools\decrypt_self.py` usando **o seu** arquivo de chaves | `-Keys` (obrigatório), `-EbootBin`, `-Out` |
| `update.ps1` | Autoatualização do launcher: consulta a última release, baixa e confere o SHA-256 do EXE e troca/reinicia o launcher | `-Check`, `-Download`, `-Apply -NewExe <exe> -TargetExe <exe> -ParentPid <pid>`, `-State`, `-OutDir`, `-ApiUrl`, `-SelfDelete` |

O `lift.ps1` procura o ELF nesta ordem: `-Elf` → `-GameDir` → `game\` → `game_dir` do `launcher.ini` → `launcher.ini` da raiz, aceitando `EBOOT.ELF`/`EBOOT.BIN` na raiz, em `USRDIR\` ou em `PS3_GAME\USRDIR\`.

### Decriptação (opcional)

O projeto **não inclui nem baixa chaves**. Se o seu dump só tem `EBOOT.BIN`:

```powershell
powershell -ExecutionPolicy Bypass -File scripts\decrypt-eboot.ps1 -Keys "C:\seu\scetool_keys.txt"
# ou aponte direto:
powershell -ExecutionPolicy Bypass -File scripts\decrypt-eboot.ps1 -Keys "C:\seu\scetool_keys.txt" -EbootBin "D:\dump\PS3_GAME\USRDIR\EBOOT.BIN" -Out "D:\dump\PS3_GAME\USRDIR\EBOOT.ELF"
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
