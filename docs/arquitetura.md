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
| `sfo.h/.cpp` | Parser de `PARAM.SFO` (`\0PSF`, formato 0x0404/0x0204, tabela de chaves/valores com verify de limites, rejeita truncado/offset inválido/magic errado). TITLE_IDs conhecidos: `BCUS98231`, `BCES00533` |
| `settings.h/.cpp` | `Settings` (game_dir, elf_override, keys_path, music, update_check, width/height) + INI `key=value` UTF-8 em `build\launcher\launcher.ini`; `LoadKeyValues` lê `work\lift-state.ini` e os INIs de atualização |
| `locate.h/.cpp` | `LocateGame(input)`: aceita pasta ou arquivo, BFS até 4 níveis, ignora pastas de trabalho, classifica executáveis (`PS3 PPU`, `SELF`, `ELF x86-64/PS4`, `outro`), lê `PARAM.SFO`, deriva layout (`ok`, `needs_decrypt`, `vfs_root`, avisos, `problem`). `QueryRuntimeStatus`: EXE do runtime, `work\recomp\ppu_recomp.h`, contagem de fontes PPU, `work\lift-state.ini` e conferência de hash |
| `app.h/.cpp` | `AppState`: `Init/Refresh`, seletores de jogo/ELF/chaves/resolução, `Preconditions`/`CanPlay`, `LaunchRuntime` (monta ambiente `GOW3_*`/`PS3_*`, log redirecionado em `work\logs\runtime-<timestamp>.log`, `CREATE_NO_WINDOW`), `StartWorker`/`CancelWorker`/`Poll` para as 4 tarefas em segundo plano, autoatualização (`StartUpdateCheck`/`StartUpdateDownload`/`StartUpdateApply`/`PollUpdate` com `UpdatePhase`: Idle → Checking → Downloading → Applying), toast, leitura do log atual |
| `ui.h/.cpp` | Janela Win32 sem moldura + GDI+: tema escuro, 1180×760 lógicos escalados por DPI (por monitor v2), barra lateral com status do jogo e 5 seções (Início, Mods / Dublagem, Configurações, Gráficos, Atualizações), barra de título com alternador **MÚSICA** (MCI) e pill **ONLINE**, arte de fundo em bitmap (Kratos; override local ou `RCDATA 102` embutido via `SHCreateMemStream` + GDI+) com cartões de vidro translúcido (`GlassH`) e fallback procedural vetorial, hit-testing por retângulos registrados a cada pintura, hover/press, file/folder pickers (`IFileOpenDialog`), roda do mouse na saída, timer de 250 ms chamando `Poll` e `music::Tick`, checagem automática de atualização ao abrir (silenciosa; toast + selo **NOVA** quando há versão nova), fechamento automático para o `-Apply` trocar o EXE, atalhos |
| `res.h/.cpp` | Acesso aos recursos `RCDATA` embutidos no EXE: `kMusicId=101` (MP3 de fundo), `kHeroId=102` (`hero.jpg`) e `kUpdateScriptId=103` (`scripts\update.ps1`), via `FindResourceW`/`LoadResource` |
| `update.h/.cpp` | Comparação numérica de versões (`CompareVersions`), leitura de `work\update-state.ini` (`upd::Info`, `HasUpdate`) e de `work\update\result.ini` (`DownloadResult`), extração do script de atualização embutido (`ExtractScript`, cópia temporária autodeletável com fallback para `scripts\update.ps1`) |
| `music.h/.cpp` | Trilha de fundo em loop via MCI (`mciSendStringW`, `winmm.lib`): a faixa vem embutida no EXE (recurso `RCDATA 101`, lido via `res.h`, gerado por `llvm-rc` a partir de `launcher\assets\music.mp3`); `EmbeddedPath` extrai uma vez para `%TEMP%\gow3-recomp-bgm-<pid>.mp3`, `Resolve` prefere um arquivo local (`FindFile` em `launcher\assets`, `assets\` ao lado do EXE e ao lado do EXE) e cai no embutido; `Start`/`Stop`/`Playing`/`Tick` (recomeça quando o MCI reporta `stopped`); `Shutdown` para e apaga o temporário |
| `main.cpp` | `wWinMain`: `--self-test`, `--game`, `--tab` (0..4), `--help`, `--version`; inicializa COM STA, common controls, GDI+, DPI awareness e `AppState` |
| `selftest.h/.cpp` | 78 verificações sem interface (util, SFO, INI, `LocateGame`, `QueryRuntimeStatus`, `AppState`, `ReadTailText`, áudio e arte embutidos, `upd` — versões, `update-state.ini`, `result.ini` e script `RCDATA 103`) gravando relatório texto e retornando 0/1 |

Decisões do launcher:

- **Sem toolkit de UI externo**: só Win32, GDI+ e COM (`IFileOpenDialog`), o que
  resulta num EXE de ~15,2 MB (15.560.704 bytes; o MP3 embutido responde por ~14,3 MB, o `hero.jpg` por ~0,45 MB e o `update.ps1` por 7.761 bytes) sem dependências além das DLLs do Windows.
- **Sem threads para trabalho**: cada tarefa é um processo PowerShell oculto
  (`powershell -NoProfile -ExecutionPolicy Bypass -File scripts\<script>.ps1 …`).
  O launcher acompanha por polling do handle do processo e do log
  (`Poll()` a cada 250 ms). Cancelar = `taskkill /PID <pid> /T /F`.
- **Toda a lógica de negócio fica nos scripts**: o launcher apenas valida
  pré-condições e dispara `lift.ps1`, `build-runtime.ps1`, `prepare.ps1` ou
  `decrypt-eboot.ps1`. O mesmo pipeline pode ser usado sem o launcher.
- **Validação antes de habilitar JOGAR**: o launcher nunca inicia o runtime
  contra um lift gerado de outro ELF (`work\lift-state.ini` guarda o SHA-256).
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
- `PS3_VFS_ROOT` ou derivação `<root>/PS3_GAME/USRDIR/EBOOT.elf → <root>`;
- janela via `GOW3_WIDTH` / `GOW3_HEIGHT` (padrão 1280×720) e título
  `PS3_TITLE` (padrão `God of War III`);
- backend RSX escolhido em tempo de compilação: no Windows, **D3D12**
  (`rsx_d3d12_backend_init`).

O runtime é independente do launcher; `scripts\run.ps1 -Runtime` o executa
direto no console.

## 3. Lift (`scripts/lift.ps1` + `sdk/ps3recomp/tools`)

Ver [`pipeline.md`](pipeline.md). Resumo:

```
EBOOT.ELF ── ppu_loader ──▶ work\meta\<stem>.{functions,image,imports,loader}.json
          ── ppu_lifter ──▶ work\recomp\ppu_recomp.h, ppu_recomp_*.cpp, ppu_recomp.c
          ── gen_hle_nids▶ work\recomp\ppu_hle_nids.cpp
          ── extract_spu_images ──▶ work\spu\images\*.elf
          ── build_spu_workloads ─▶ work\spu\lifted\<imagem>\spu_recomp.c, spu_workloads.c
          ──▶ work\lift-state.ini  (lido pelo launcher)
```

`work\lift-state.ini` guarda: `version`, `finished_utc`, `elf` (relativo ao
projeto quando possível), `elf_sha256`, `ppu_chunks`, `spu_images`,
`chunk_lines`, `elapsed_seconds`.

## 4. Decriptação (`tools/decrypt_self.py` + `scripts/decrypt-eboot.ps1`)

- `tools/decrypt_self.py` (MIT, de sp00nznet/twistedmetal): conversor SELF → ELF
  com `--keys <arquivo>` (ou `PS3_KEYS`), `--info` e `--selftest`. **Não contém
  chaves.**
- O caminho recomendado é usar o `EBOOT.ELF` já extraído pelo RPCS3; o
  `EBOOT.BIN` só precisa ser decriptado se for a única fonte disponível.

## 5. Decisões e limites

- **Alvo é o jogo de PS3**, não o remaster de PS4: ELF x86-64/PS4 é rejeitado na
  detecção com mensagem explícita.
- **TITLE_IDs**: apenas `BCUS98231` (América do Norte) e `BCES00533` (Europa)
  são reconhecidos; qualquer outro é aceito com aviso, sem inventar IDs nem
  layouts.
- **Sem dados do jogo no projeto**: `game/` nasce vazio; `work/` e `build/` são
  gerados; `.gitignore` cobre todos.
- **Valores que variam por patch/região** (caminho do jogo, ELF, chaves,
  resolução) ficam no launcher/INI, não no código.
