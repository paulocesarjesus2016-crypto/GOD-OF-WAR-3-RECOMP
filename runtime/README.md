# Runtime — Gow3Recomp

Executável nativo que carrega o EBOOT.ELF decriptado do God of War III (PS3),
registra o código PPU/SPU gerado pelo `ps3recomp` e roda o jogo sobre a biblioteca
de runtime do SDK (`sdk/ps3recomp`, v0.20.0).

Base: `templates/project` do ps3recomp (MIT). As mudanças deste projeto estão em
`main.cpp` (tamanho de janela e caminhos vindos de variáveis de ambiente) e
`CMakeLists.txt` (nome `Gow3Recomp` e caminhos padrão para `sdk/`, `work/recomp`
e `work/spu/lifted`).

## Entradas

```
Gow3Recomp.exe <EBOOT.ELF> [vfs-root]
```

- `EBOOT.ELF`: binário decriptado (o mesmo usado no lift).
- `vfs-root` (opcional): pasta que contém `PS3_GAME`. Se omitido, usa
  `PS3_VFS_ROOT` ou deriva do caminho do ELF.
- Variáveis lidas: `GOW3_WIDTH`, `GOW3_HEIGHT` (janela; padrão 1280x720),
  `PS3_TITLE` (título da janela), `GOW3_ELF` (ELF quando não vem por argv),
  `GOW3_FPS` (60..240, padrão 60), `GOW3_SHADER_CACHE_DIR` (cache persistente de
  shaders, mapeada para `RSX_SHADER_CACHE_DIR`), `GOW3_WARMUP_SECONDS` (aquecimento
  único; encerra com `[warmup] complete`), `GOW3_ALLOW_SPU_INTERP=1` (reabilita o
  fallback `SPU_INTERP_UNLIFTED`; por padrão o runtime o desliga). O runtime define
  `GCM_PARK_GRACE_MS=3000` quando não há valor no ambiente. `GOW3_W11_HOLD=0`
  desliga o hold do workload RsxSync wid 11.
- O `main.cpp` também inicializa o `cellGame` com o `PARAM.SFO` do dump
  (`cellGame_init_from_paramsfo`), pré-carrega `avcodec-*.dll` do FFmpeg
  (`LOAD_WITH_ALTERED_SEARCH_PATH`; DLLs ao lado do exe ou em
  `PS3RECOMP_FFMPEG_AVCODEC`) e vive em `stubs.cpp` o HLE da LFQueue PPU→SPU do
  GOW3 (`_cellSpursLFQueueInitialize`/`_cellSpursLFQueuePushBody` + wake do
  consumidor). O `sdk/ps3recomp` é baixado pristino pelo `setup.ps1` e recebe apenas
  o patch versionado `scripts\patches\gow3recomp-v0.20.0.patch` via
  `scripts\apply-sdk-patches.ps1` (aplicado por `setup.ps1`/`build-runtime.ps1`).
  O patch também força a janela do jogo visível e em primeiro plano em
  `create_window` (`ShowWindow(hwnd, SW_SHOW)` + `SetForegroundWindow(hwnd)`): a
  janela `ps3recomp_d3d12` aparece mesmo quando o processo é criado com
  `SW_HIDE` (o launcher agora usa `SW_SHOWNORMAL`).

## Pacing, cache e SPU

- O relógio de quadros usa QPC (`QueryPerformanceCounter`) com período fracionário
  `1e6/fps` µs e waitable timer de alta resolução (fallback: timer Windows comum ou
  `cellGcm_fifo_kick_wait`), bombeando janela e FIFO a cada acordada.
- Com `GOW3_FPS > 60`, o runtime define `D3D12_VSYNC=0` (a menos que já esteja
  definido) para o present não ficar preso ao refresh do monitor. Acima de 60 o
  vblank/relógio de quadros do GCM acelera junto; jogos presos ao vblank podem
  rodar mais rápido. Não testado com o EBOOT real de GOW3.
- O cache de shaders em disco é o do SDK (`rsx_live_draw.c`): `V_<hash>_<len>.bin` e
  `P_<hash>_<len>.bin` em `RSX_SHADER_CACHE_DIR`. O launcher aponta para
  `work\shadercache`; `RSX_NO_SHADER_DISK_CACHE=1` desliga o cache.
- `PPU` é 100% recompilado (não há interpretador PPU no SDK). O `SPU` é liftado por
  padrão; o interpretador SPU do SDK fica só no micro-passo de código gerado em
  runtime (SMC). `SPU_INTERP_UNLIFTED` (interpretar SPU não liftado) é forçado a
  desligado no boot, salvo `GOW3_ALLOW_SPU_INTERP=1`. HLE e RSX/D3D12 são camadas
  do SDK.

O launcher (`build/launcher/Gow3Launcher.exe`) monta essa linha de comando e
define as variáveis. O runtime em si não depende do launcher.

## Build

Use `scripts/build-runtime.ps1` (ver README da raiz). O CMake direto é:

```
cmake -S runtime -B build/runtime -G Ninja -DCMAKE_BUILD_TYPE=Release ^
  -DCMAKE_C_COMPILER=clang-cl -DCMAKE_CXX_COMPILER=clang-cl ^
  -DPS3RECOMP_DIR=sdk/ps3recomp -DRECOMP_DIR=work/recomp -DSPU_DIR=work/spu/lifted
cmake --build build/runtime
```

Sem `work/recomp/ppu_recomp.h` o configure para com a mensagem pedindo o lift.
