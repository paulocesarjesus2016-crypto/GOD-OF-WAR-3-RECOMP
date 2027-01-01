# Pipeline de lift e build

Todas as ferramentas ficam em `sdk\ps3recomp\tools\` (SDK `v0.20.0`) e rodam com o
Python do `.venv` criado por `scripts\setup.ps1`.

## Visão geral

```
game\PS3_GAME\USRDIR\EBOOT.ELF  (ou -Elf / EBOOT.ELF decriptado)
        │
        ▼
[1] ppu_loader.py   EBOOT.ELF -o work\meta
        │  work\meta\<stem>.functions.json   (start/end/toc/opd de cada função PPU)
        │  work\meta\<stem>.imports.json     (imports NID por módulo)
        │  work\meta\<stem>.image.json       (segmentos/mapa de memória)
        │  work\meta\<stem>.loader.json      (entrada/OPD/TOC)
        ▼
[2] ppu_lifter.py   EBOOT.ELF --functions … --hle-stubs … --chunk-lines N [-jobs N] -o work\recomp
        │  work\recomp\ppu_recomp.h
        │  work\recomp\ppu_recomp_*.cpp      (um por chunk; N linhas por chunk)
        │  work\recomp\ppu_recomp.c          (tabela de funções / despacho)
        ▼
[3] gen_hle_nids.py --all --out work\recomp\ppu_hle_nids.cpp
        │  tabela NID -> handler HLE para todas as bibliotecas do runtime
        ▼
[4] (padrão; -NoSpu pula) SPU
        extract_spu_images.py EBOOT.ELF -o work\spu\images
        build_spu_workloads.py --images work\spu\images --lifted work\spu\lifted \
                               --out work\spu\lifted\spu_workloads.c --constructor
        │  work\spu\images\spu_XXXX_at_XXXXXXXX.elf   (ELF SPU embutidos no EBOOT)
        │  work\spu\lifted\<imagem>\spu_recomp.c
        │  work\spu\lifted\spu_workloads.c            (registro por construtor)
        ▼
[5] work\lift-state.ini  (elf, elf_sha256, ppu_chunks, spu_images, chunk_lines, elapsed_seconds, finished_utc)
```

O lift de SPU é o caminho padrão (o launcher nunca passa `-NoSpu`): o runtime
compila as imagens SPU lifted (`PORT_ENABLE_SPU=ON`). Sem elas (`-NoSpu`, só para
diagnóstico) o runtime não interpreta SPU não liftado — `SPU_INTERP_UNLIFTED` é
desligado no boot; o interpretador SPU do SDK permanece apenas no micro-passo de
código gerado em runtime (SMC).

## O que cada script do projeto faz

### `scripts\lift.ps1`

1. Resolve o ELF: `-Elf` → `-GameDir` → `game\` → `game_dir` do
   `build\launcher\launcher.ini` → `launcher.ini` da raiz; procura
   `EBOOT.ELF`/`EBOOT.BIN` na raiz, em `USRDIR\` e em `PS3_GAME\USRDIR\`.
2. Sanity check do binário: rejeita SELF (`SCE\0`), arquivo sem assinatura ELF e
   qualquer coisa que não seja **ELF64, big-endian, e_machine 0x15 (PPC64)**.
3. Calcula SHA-256 e executa, registrando cada saída em `work\logs\lift-*.log`:
   - `ppu_loader.py` (`lift-loader.log`)
   - `ppu_lifter.py` (`lift-ppu.log`) — antes, apaga os arquivos soltos de
     `work\recomp` para não misturar TUs de lifts antigos
   - `gen_hle_nids.py` (`lift-hle-nids.log`)
   - `extract_spu_images.py` (`lift-spu-extract.log`) e
     `build_spu_workloads.py` (`lift-spu.log`) — pulados com `-NoSpu`
4. Grava `work\lift-state.ini`.

Parâmetros: `-Elf`, `-GameDir`, `-FunctionsJson` (lista curada de funções no
formato do `ppu_loader`, útil para lift parcial/rápido), `-ChunkLines` (padrão
150000, mínimo 10000), `-Jobs` (processos do lifter; padrão do SDK = núcleos),
`-NoSpu`.

> `ppu_lifter.py` é multiprocessado e o tempo depende do tamanho do EBOOT. Para
> GOW3 (EBOOT grande, milhares de funções) espere dezenas de minutos e um
> `work\recomp` com centenas de MB a poucos GB. O launcher mostra PID, tempo e
> saída ao vivo; `-Jobs` limita a carga em máquinas menores.

> **`-FunctionsJson` parcial (comportamento do SDK v0.20.0):** o
> `ppu_lifter.py` desmonta o segmento executável inteiro e, na descoberta de
> jump tables, para cada `mtctr; bctr` fora das funções listadas ele volta até a
> função listada mais próxima. Um subconjunto só com funções do início de um
> EBOOT grande transforma isso em varredura O(n²) (testado: >7 min sem terminar
> com 12 funções iniciais de um ELF de 13 MB; as últimas 12 funções terminaram
> em 4 min 26 s). Prefira a lista completa do `ppu_loader` (padrão) ou inclua
> funções que cubram o fim do binário.

### `scripts\build-runtime.ps1`

- Exige `work\recomp\ppu_recomp.h`.
- Gera `work\logs\build-runtime.cmd` (com `call <env.bat|vcvars64.bat>` e `PATH`)
  e executa `cmake -G Ninja -S runtime -B <BuildDir> -DCMAKE_BUILD_TYPE=<Config>
  -DCMAKE_C_COMPILER=clang-cl -DCMAKE_CXX_COMPILER=clang-cl
  -DPS3RECOMP_DIR=sdk\ps3recomp -DRECOMP_DIR=work\recomp -DSPU_DIR=work\spu\lifted`
  seguido de `cmake --build`.
- `-NoSpu` configura `-DPORT_ENABLE_SPU=OFF` (só para diagnóstico); `-Clean` apaga o build dir antes.
- `-Jobs` padrão: `clamp(RAM livre GB / 3, 1, 6)` (evita OOM com TUs gigantes).
- Saída: `build\runtime\Gow3Recomp.exe`; log completo em `work\logs\build-runtime.log`.
- Nada do build altera `sdk\ps3recomp`: cache de shaders, FPS e aquecimento vivem em
  `runtime\main.cpp` e no launcher.

### `scripts\prepare.ps1`

É o "Preparar tudo" do launcher e a primeira parte do `build-all.ps1`:
se `work\recomp\ppu_recomp.h` não existe (ou com `-Relift`), roda `lift.ps1`
repassando `-Elf`, `-NoSpu`, `-Jobs`; em seguida roda `build-runtime.ps1`.
Se o lift existir, não refaz (use `-Relift` para forçar).

### `scripts\build-launcher.ps1`

Compila todos os `launcher\src\*.cpp` de uma vez com `clang-cl` para
`build\launcher\obj\` e linka `build\launcher\Gow3Launcher.exe`
(`/SUBSYSTEM:WINDOWS /ENTRY:wWinMainCRTStartup`, libs `user32 gdi32 gdiplus
shell32 ole32 oleaut32 comdlg32 advapi32 comctl32 shlwapi dwmapi uuid bcrypt`).
Log em `work\logs\build-launcher.log`.

### `scripts\build-all.ps1`

`prepare.ps1` (lift + runtime) e depois `build-launcher.ps1`.
`-SkipLift` pula o lift (útil quando só o runtime mudou ou o lift já existe);
`-Relift` força novo lift.

### `scripts\run.ps1`

- Sem `-Runtime`: abre `build\launcher\Gow3Launcher.exe` se existir.
- Com `-Runtime`: exige `build\runtime\Gow3Recomp.exe`, recebe `-Elf`,
  `-VfsRoot`, `-Width`, `-Height`, define `GOW3_WIDTH/GOW3_HEIGHT` e executa o
  runtime no console (log aparece direto no terminal). `GOW3_FPS`,
  `GOW3_WARMUP_SECONDS`, `GOW3_SHADER_CACHE_DIR` e `D3D12_VSYNC` podem ser
  definidos no ambiente antes de chamar (o launcher passa os três primeiros
  conforme `launcher.ini`/aba Gráficos).

### `scripts\decrypt-eboot.ps1`

`tools\decrypt_self.py <EBOOT.BIN> --keys <arquivo> -o <saída>`.
`-Keys` é obrigatório (ou `PS3_KEYS` no ambiente do Python). Sem `-EbootBin`,
procura `EBOOT.BIN` em `game\`; sem `-Out`, grava `EBOOT.ELF` ao lado do BIN.

### `scripts\setup.ps1`

- Baixa `ps3recomp-v0.20.0-win-x64.zip` e `SHA256SUMS.txt` da release do
  GitHub, confere o SHA-256 fixo
  `143CB6B9FA88C5A0B31A1E097DDBAED68C1607D3D1BF8CE1CA211E1A67260246`
  e extrai para `sdk\ps3recomp` (o ZIP traz o checkout completo: CMake do SDK,
  `runtime/`, `libs/`, `include/`, `tools/`, `templates/`).
- Cria `.venv` e instala `capstone construct tabulate tqdm pycryptodome`;
  importa os 5 módulos para confirmar ("dependencias ok").

## Arquivos gerados e o que limpar

| Caminho | Conteúdo | Pode apagar? |
|---|---|---|
| `work\meta\` | JSONs do `ppu_loader` | Sim (refeito no lift) |
| `work\recomp\` | C++ PPU + `ppu_recomp.h` + `ppu_hle_nids.cpp` | Sim (refeito no lift) |
| `work\spu\images\`, `work\spu\lifted\` | ELFs SPU extraídos e C++ SPU | Sim (refeito no lift) |
| `work\spu\lifted\spu_workloads.c` | registro das imagens SPU | Sim |
| `work\lift-state.ini` | hash/estatísticas do último lift | Sim (o launcher passa a não conferir hash) |
| `work\logs\` | logs de lift/build/runtime/launcher (`shader-optimize.log` incluído) | Sim |
| `work\shadercache\` | cache persistente de shaders D3D12 (`V_*.bin`/`P_*.bin`) | Sim (o jogo recompila; o botão **Limpar cache** remove só esses arquivos) |
| `work\shader-opt-state.ini` | estado da última otimização de shaders (SHA-256 do ELF, duração, quadros, cache) | Sim (o launcher passa a mostrar "NÃO FEITA") |
| `build\runtime\` | `Gow3Recomp.exe` e objetos CMake | Sim (`-Clean` refaz) |
| `build\launcher\Gow3Launcher.exe` | launcher compilado | Sim |
| `build\launcher\launcher.ini` | configurações do usuário | Sim (volta aos padrões) |
| `game\` | **seu dump** | Nunca versionar |
