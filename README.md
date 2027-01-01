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

**Releases:** [v0.2.2 — Gow3Launcher.exe com atualização automática (arte e música embutidas) + SHA256SUMS.txt + código-fonte](https://github.com/paulocesarjesus2016-crypto/GOD-OF-WAR-3-RECOMP/releases/tag/v0.2.2) · [v0.2.1](https://github.com/paulocesarjesus2016-crypto/GOD-OF-WAR-3-RECOMP/releases/tag/v0.2.1) · [v0.1.0](https://github.com/paulocesarjesus2016-crypto/GOD-OF-WAR-3-RECOMP/releases/tag/v0.1.0) · [todas as releases](https://github.com/paulocesarjesus2016-crypto/GOD-OF-WAR-3-RECOMP/releases)

---

## Estado atual (o que foi verificado de verdade)

| Etapa | Situação |
|---|---|
| `scripts/setup.ps1` (SDK + `.venv`) | Verificado nesta máquina: SDK v0.20.0 (SHA-256 conferido), deps Python instaladas |
| Build do runtime com o template do SDK | Verificado com o lift sintético de `make_smoke_elf.py`: `Gow3Recomp.exe` compilado, D3D12 inicializou na RTX 3060, 3 frames, `[smoke] PASS` |
| Launcher (`scripts/build-launcher.ps1`) | Compila e linka sem erros nem warnings: `build/launcher/Gow3Launcher.exe` (~15,2 MB / 15.560.704 bytes, 11 fontes, com a música (`RCDATA 101`), a arte do Kratos (`RCDATA 102`) e o script de atualização (`RCDATA 103`) embutidos); `launcher\assets\hero.jpg` também é copiada para `build\launcher\assets\` |
| Self-test do launcher (`--self-test`) | **78/78** verificações passando (sem interface), incluindo presença, extração e limpeza do áudio embutido, presença da arte embutida e comparação de versões, leitura de `update-state.ini`/`result.ini` e extração do script de atualização embutido |
| Interface do launcher | 5 seções renderizadas e capturadas em execução real via `PrintWindow` (Início, Mods / Dublagem, Configurações, Gráficos, Atualizações), com a arte de fundo do Kratos embutida no EXE (`launcher/assets/hero.jpg` como `RCDATA 102`, usada quando não há arquivo local de override), fallback procedural vetorial e o botão **MÚSICA** na barra de título (trilha de fundo embutida no EXE, em loop via MCI/`winmm`, ligada por padrão) |
| Atualizações do launcher | Verificação automática ao iniciar consultou a API do GitHub a partir do EXE standalone (`update-state.ini` gravado com `status=ok`), botão **Verificar agora** repetiu a consulta e o toggle gravou `update_check=0` no `launcher.ini`. Fluxo completo **Verificar → Baixar e atualizar → aplicar → reiniciar** exercitado com um servidor local (API + release simuladas, `GOW3_UPDATE_API`): o download passou pelo SHA-256, o EXE foi trocado (hash do alvo = hash do pacote), o processo antigo saiu e o novo subiu. O download real da release v0.2.2 pelo próprio launcher não foi executado (a build 0.2.2 já é a mais recente) |
| `scripts/lift.ps1` | Caminho de erro testado (ELF sem funções) e caminho de sucesso testado com um EBOOT.ELF real de PS3 de outro título (12 funções de entrada → 5068 funções, 1243 chunks, ~1,02 GB, 4 min 26 s, `gen_hle_nids` com 1244 handlers); artefatos apagados depois. O build do runtime com esse lift não foi executado (grande demais); lift/boot de GOW3 não foram executados (sem dump) |
| Lift + boot de **God of War III** | **Não executado**: não há dump PS3 de GOW3 nesta máquina. Este é o próximo passo para quem tiver o dump |

Detalhes em [`docs/status-e-roadmap.md`](docs/status-e-roadmap.md).

---

## Estrutura

```
gow3-recomp/
├─ launcher/
│  ├─ src/            launcher C++ (Win32 + GDI+): util, sfo, settings, locate, app, ui, music, res, update, main, selftest
│  └─ assets/         hero.jpg (arte do Kratos — embutida no EXE como RCDATA 102 e copiada para build\launcher\assets);
│                     music.mp3 (trilha de fundo embutida no EXE como recurso RCDATA 101)
├─ runtime/           runtime do jogo (Gow3Recomp), derivado de templates/project do ps3recomp
│  ├─ CMakeLists.txt  defaults: sdk/ps3recomp, work/recomp, work/spu/lifted
│  ├─ main.cpp        runner: EBOOT + VFS, janela D3D12 (GOW3_WIDTH/HEIGHT, PS3_TITLE)
│  ├─ config.toml     referência das decisões do port (não é lido por ferramenta)
│  └─ README.md
├─ scripts/
│  ├─ setup.ps1           baixa/verifica o SDK ps3recomp v0.20.0 e cria o .venv
│  ├─ lift.ps1            EBOOT.ELF → work/recomp (C++ PPU) + work/spu (imagens SPU)
│  ├─ build-runtime.ps1   compila build/runtime/Gow3Recomp.exe (clang-cl + Ninja)
│  ├─ build-launcher.ps1  compila build/launcher/Gow3Launcher.exe
│  ├─ prepare.ps1         lift (se preciso) + runtime — é o "Preparar tudo" do launcher
│  ├─ build-all.ps1       pipeline completo: lift + runtime + launcher
│  ├─ run.ps1             abre o launcher (padrão) ou roda o runtime no console (-Runtime)
│  ├─ decrypt-eboot.ps1   EBOOT.BIN (SELF) → EBOOT.ELF com o seu arquivo de chaves
│  ├─ update.ps1          autoatualização do launcher (Check / Download / Apply; embutido no EXE como RCDATA 103)
│  └─ common.ps1          caminhos e helpers compartilhados
├─ tools/
│  └─ decrypt_self.py     decryptador SELF (MIT, de sp00nznet/twistedmetal); sem chaves embutidas
├─ sdk/ps3recomp/     SDK ps3recomp v0.20.0 (checkout completo, MIT) — necessário para lift/build
├─ game/              coloque aqui o dump: game/PS3_GAME/USRDIR/EBOOT.ELF
├─ work/              gerado: meta/, recomp/, spu/, logs/, lift-state.ini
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

## Início rápido

```powershell
# 1) SDK + Python do projeto (uma vez)
powershell -ExecutionPolicy Bypass -File scripts\setup.ps1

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
| **Gráficos** | Resolução da janela (1280×720, 1600×900, 1920×1080, 2560×1440), notas de renderização (D3D12/RSX) e cartão **Agora** (resolução, runtime, lift, jogo, backend) |

- Configurações são gravadas em `build\launcher\launcher.ini` (UTF-8, ao lado do EXE).
- Arte de fundo: o `build-launcher.ps1` embute `launcher\assets\hero.jpg` no EXE como `RCDATA 102` (`llvm-rc`), então o EXE sozinho já mostra a arte do Kratos sem precisar de arquivo externo. Um arquivo local tem prioridade como override: o launcher procura, nesta ordem, `kratos.png/.jpg/.jpeg/.bmp`, `hero.png/.jpg/.jpeg/.bmp` e `background.png/.jpg/.jpeg/.bmp` ao lado do EXE, em `assets\` ao lado do EXE e em `launcher\assets\`. Sem arquivo local nem arte embutida, desenha a arte procedural vetorial (Kratos, lâminas do exílio, templos, relâmpagos).
- Música de fundo embutida (`music=1` no `launcher.ini`, padrão ligada): o `build-launcher.ps1` converte `launcher\assets\music.mp3` no recurso `RCDATA 101` do EXE (`llvm-rc`), então o áudio vai dentro do próprio `Gow3Launcher.exe` e não depende de arquivo externo. Ao abrir, o launcher extrai a faixa para `%TEMP%\gow3-recomp-bgm-<pid>.mp3` e toca em loop via MCI/`winmm` (`music.cpp`); o temporário é apagado ao sair. O botão **MÚSICA** na barra de título liga/desliga. Um arquivo local (`music.*`, `theme.*`, `bgm.*` ou `gow3.*`, `.mp3` antes de `.wav`) em `launcher\assets\`, em `assets\` ao lado do EXE ou ao lado do EXE tem prioridade sobre a faixa embutida (override opcional). O `build-launcher.ps1` copia apenas as imagens de fundo para `build\launcher\assets\`.
- Atualizações (`update_check=1` no `launcher.ini`, padrão ligado): ao abrir, o launcher consulta `releases/latest` no GitHub (API pública, sem token) usando `scripts\update.ps1` — que também vai embutido no EXE como `RCDATA 103` e é extraído para um `.ps1` temporário autodeletável. Se houver versão maior que a instalada, aparece um toast e um selo **NOVA** no item **ATUALIZAÇÕES** da barra lateral; a seção **Atualizações** mostra a versão instalada, a mais recente, a data/hora UTC da última verificação e o erro quando a consulta falha. **Baixar e atualizar** baixa `Gow3Launcher.exe` e `SHA256SUMS.txt` da release, confere o SHA-256, grava `work\update\result.ini` e chama `update.ps1 -Apply`: quando o launcher fecha, o EXE antigo vira `Gow3Launcher.old.exe`, o novo é movido para o lugar e iniciado, e o antigo é apagado; o log fica em `work\logs\launcher-update.log` e o estado em `work\update-state.ini`. Nada em `game\`, `work\recomp`, `build\runtime` ou `launcher.ini` é alterado pelo atualizador. O script também roda solto: `powershell -File scripts\update.ps1 -Check|-Download|-Apply ...`. Para testes/espelhos, `GOW3_UPDATE_API` sobrescreve a URL da API de checagem.
- Logs dos workers: `work\logs\launcher-lift.log`, `launcher-build.log`, `launcher-prepare.log`, `launcher-decrypt.log`; cada execução do runtime grava `work\logs\runtime-<timestamp>.log`.
- O worker roda em segundo plano (`powershell -File scripts\<script>.ps1 ...`, janela oculta) e pode ser cancelado; o launcher continua utilizável.
- Atalhos: `Ctrl+1..5` troca de seção, `Ctrl+Tab` alterna, `F5` atualiza o status, `Enter` na seção Início dispara **JOGAR** quando estiver pronto.

Linha de comando do launcher:

```
Gow3Launcher.exe [--game <pasta>] [--tab 0..4] [--self-test [relatorio.txt]] [--version] [--help]
  --game <pasta>   usa a pasta do jogo apenas nesta execução (não altera o launcher.ini)
  --tab <0..4>     abre em Início (0), Mods / Dublagem (1), Configurações (2), Gráficos (3) ou Atualizações (4)
  --self-test      roda os 78 testes sem interface e grava o relatório (padrão: %TEMP%\gow3-launcher-selftest.txt)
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
- Variáveis: `GOW3_WIDTH`, `GOW3_HEIGHT` (padrão 1280×720), `PS3_TITLE` (padrão `God of War III`), `GOW3_ELF` (ELF quando não vem por argv).
- O launcher inicia o runtime com o ambiente montado, sem janela de console, e redireciona stdout/stderr para `work\logs\runtime-<timestamp>.log`.
- Código-fonte em `runtime/` (o mesmo do template do SDK, com `Gow3Recomp` e defaults de caminho). Ver `runtime/README.md`.

Rodar direto no console:

```powershell
powershell -ExecutionPolicy Bypass -File scripts\run.ps1 -Runtime -Elf game\PS3_GAME\USRDIR\EBOOT.ELF -Width 1920 -Height 1080
```

---

## Scripts

Todos ficam em `scripts\`; os parâmetros e exemplos estão no cabeçalho de cada um:

| Script | Para que serve | Parâmetros principais |
|---|---|---|
| `setup.ps1` | Baixa e verifica o SDK ps3recomp v0.20.0 (SHA-256 fixo), cria `.venv`, instala deps e testa imports | `-Force`, `-SkipVenv` |
| `lift.ps1` | `ppu_loader` → `ppu_lifter --chunk-lines N --jobs N` → `gen_hle_nids --all` → (opcional) `extract_spu_images` → `build_spu_workloads --constructor`. Grava `work\lift-state.ini` | `-Elf`, `-GameDir`, `-FunctionsJson`, `-ChunkLines` (padrão 150000), `-Jobs`, `-NoSpu` |
| `build-runtime.ps1` | CMake + Ninja + clang-cl → `build\runtime\Gow3Recomp.exe`; log em `work\logs\build-runtime.log` | `-BuildDir`, `-RecompDir`, `-SpuDir`, `-Config`, `-Jobs`, `-NoSpu`, `-Clean` |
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
- God of War III é marca e obra da Sony Interactive Entertainment / Santa Monica Studio. Este projeto não distribui nem contém qualquer material do jogo.
