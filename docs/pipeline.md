# Pipeline de lift e build

Todas as ferramentas ficam em `sdk\ps3recomp\tools\` (SDK `v0.20.0`) e rodam com o
Python do `.venv` criado por `scripts\setup.ps1`.

## Visão geral

```
game\data\EBOOT.ELF  (layout PC; ou game\PS3_GAME\USRDIR\EBOOT.ELF legado, ou -Elf)
        │
        ▼
[1] ppu_loader.py   EBOOT.ELF -o work\meta
        │  work\meta\<stem>.functions.json   (start/end/toc/opd de cada função PPU)
        │  work\meta\<stem>.imports.json     (imports NID por módulo)
        │  work\meta\<stem>.image.json       (segmentos/mapa de memória)
        │  work\meta\<stem>.loader.json      (entrada/OPD/TOC)
        ▼
[1b] ppu_hash.py    EBOOT.ELF -> PPU hash no formato do RPCS3
        │  hash 19724fde16a5b111b7b4d2a065f5dccaf8e01962 (EBOOT 1.03) ->
        │  scripts\patches\ppu-insn-patches-1.03.json (3 patches verificados)
        ▼
[2] ppu_lifter.py   EBOOT.ELF --functions … --hle-stubs … --chunk-lines N [-jobs N]
        │             [--insn-patches scripts\patches\ppu-insn-patches-1.03.json]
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
        gow3_spu_extra.py --elf EBOOT.ELF --spu work\spu --tools sdk\ps3recomp\tools
        │  work\spu\images\spu_XXXX_at_XXXXXXXX.elf   (ELF SPU embutidos no EBOOT)
        │  work\spu\lifted\<imagem>\spu_recomp.c
        │  work\spu\lifted\spu_workloads.c            (registro por construtor)
        │  work\spu\lifted\gow3_raw_*                 (20 módulos de job do EBOOT, LS 0x4000, imagens 110..129)
        │  work\spu\lifted\gow3_pm                    (PM WwsJob, imagem 90, FNV 0x7AE3FE49074DF128)
        │  work\spu\lifted\gow3_tmpl_52B3E0           (template PIC canônico 0x10000, --reloc, imagem 130)
        │  work\spu\lifted\{rawmods_register.c, jobmods_register.c, tmpl_register.c}
        ▼
[5] work\lift-state.ini  (elf, elf_sha256, ppu_hash, patches, ppu_chunks,
                          spu_images, chunk_lines, elapsed_seconds, finished_utc)
```

### Patches de instrução (visuais) verificados por versão

`scripts\patches\ppu-insn-patches-1.03.json` lista os patches do EBOOT 1.03
(PPU hash `19724fde16a5b111b7b4d2a065f5dccaf8e01962`), com endereço, palavra
original, palavra nova, guard e nota:

| Patch | Endereço | Original | Novo | Guard | Efeito |
|---|---|---|---|---|---|
| Disable Depth of Field | `0x001C14AC` | `0x801D0010` (`lwz r0,0x10(r29)`) | `0x38000000` (`li r0,0`) | `g_port_patch_dof` | profundidade de campo desligada |
| Disable MLAA | `0x0023137C` | `0x4BFFF8D1` (`bl 0x00230C4C`) | `0x60000000` (`nop`) | `g_port_patch_mlaa` | passe MLAA pulado; o runtime também zera a palavra de flag em `0x0052BF2C` (`0x00000001` → `0`) |
| Disable Motion Blur | `0x001C57E4` | `0x801F0010` (`lwz r0,0x10(r31)`) | `0x38000000` (`li r0,0`) | `g_port_patch_mb` | motion blur desligado |

O `ppu_lifter.py --insn-patches` confere a palavra original contra o ELF,
recusa branch/CR nos bits 16–19 da palavra nova e emite
`if (guard) { alt } else { original }` mais `extern "C" int guard;`. O
`lift.ps1` só passa a lista quando o hash PPU do ELF é o 1.03 verificado (outro
ELF gera lift sem patches). Os guards vivem em `runtime\main.cpp`
(`g_port_patch_dof`, `g_port_patch_mlaa`, `g_port_patch_mb`), valem 0 por padrão
e são ligados por `GOW3_PATCH_DOF`, `GOW3_PATCH_MLAA` e `GOW3_PATCH_MB`
(`1`/`0`, definidos pelo launcher pelos toggles da aba Gráficos). Antes de
aplicar, o runtime confere as palavras originais na memória do convidado; se o
EBOOT não for o 1.03 esperado, mostra `[boot] patches: EBOOT nao e a versao
1.03 esperada - patches desativados` e opera sem patches.

O lift de SPU é o caminho padrão (o launcher nunca passa `-NoSpu`): o runtime
compila as imagens SPU lifted (`PORT_ENABLE_SPU=ON`) e, na v0.2.9, também os
lifts extras gerados por `scripts\gow3_spu_extra.py` (o `runtime\CMakeLists.txt`
inclui `jobmods_register.c`, `rawmods_register.c` e `tmpl_register.c` quando
existem em `work\spu\lifted`). Com o jogo real o interpretador SPU não é mais
executado: `SPU_INTERP_UNLIFTED` fica desligado no boot e a execução de 360 s da
v0.2.9 teve **0 linhas `[spu-interp]`** (antes os 20 módulos de job brutos, o PM
WwsJob e o template posicional caíam no micro-passo/interpretador). O
interpretador do SDK continua no código apenas como fallback de diagnóstico
(`GOW3_ALLOW_SPU_INTERP=1`). Sem as imagens (`-NoSpu`, só para diagnóstico) o
runtime não interpreta SPU não liftado.

### `scripts\gow3_spu_extra.py` (v0.2.9)

Lê o `EBOOT.ELF` do usuário e gera em `work\spu\` (a partir dos dados do
próprio dump; nenhum byte de jogo vai para o repositório):

| Saída | Conteúdo |
|---|---|
| `work\spu\raw\modules.json` + `*.bin` + `*.functions.json` | 20 módulos de job embutidos no EBOOT (`MODULES`: EA, tamanho, entrada LS = `0x4000 + offset`; imagens 110..129) |
| `work\spu\lifted\gow3_raw_XX_XXXXXXXX\` | lift de cada módulo com `spu_lifter.py --base 0x4000 --functions ... --extra-funcs ...` (prefixo `gow3_raw_XX_XXXXXXXX_`) |
| `work\spu\lifted\rawmods_register.c` | registra os 20 módulos com `spu_overlay_register_region` (EA/tamanho/imagem) e as tabelas liftadas por construtor |
| `work\spu\pm\gow3_pm_wwsjob.bin` | PM WwsJob: 12.032 bytes em EA `0x004A0580` (base LS `0xA00`); a FNV-1a-64 do runtime (`spu_workload_fingerprint`, base `1469598103934665603`) precisa dar `0x7AE3FE49074DF128` (o script recusa outro EBOOT) |
| `work\spu\lifted\gow3_pm\`, `jobmods_register.c` | lift do PM (`--base 0xA00`, entry `0xA00`) e registro por `spu_workload_register_img(0x7AE3FE49074DF128, ..., 90, "gow3_pm_wwsjob")` (imagem 90) |
| `work\spu\tmpl\gow3_tmpl_52B3E0.bin` | template posicional: 0x600 bytes em EA `0x0052B3E0` |
| `work\spu\lifted\gow3_tmpl_52B3E0\`, `tmpl_register.c` | lift canônico em `0x10000` com `--reloc` (8 entradas extras) e registro por `spu_overlay_register_region_reloc(0x0052B3E0, 0x600, 0x10000, 130)` (imagem 130) |
| `work\spu\lifted\spu_0004_at_00493700\`, `spu_0005_at_004A6180\`, `spu_0007_at_004E0000\` | re-lift das imagens 5/6/8 do SDK acrescentando as entradas extras observadas nos logs (`EXTRA_ENTRIES`; ex.: entrada `0x16410` etc. na imagem 6) |

As entradas extras (`EXTRA_ENTRIES`) são endereços LS que o runtime do GOW3
alcançou por branch indireto sem entrada liftada (metadado de layout observado
nos logs de lift, não é dado executável). O `--only` aceita subconjuntos para
teste (`pm`, `tmpl`, `img5`, `img6`, `img8`, `raw`, ou nomes `gow3_raw_*`). O
script completo leva ~74 s nesta máquina e foi validado contra os lifts
instalados: os 25 diretórios (`gow3_pm`, `gow3_tmpl_52B3E0`, 3 imagens
re-liftadas, 20 brutos) saíram byte a byte idênticos aos de `work\spu\lifted`
(única diferença: comentários de cabeçalho em `jobmods_register.c` e
`tmpl_register.c`); `rawmods_register.c` idêntico. `scripts\lift.ps1` chama o
script no passo 4 (`lift-spu-extra.log`).

## O que cada script do projeto faz

### `scripts\lift.ps1`

1. Resolve o ELF: `-Elf` → `-GameDir` → `game\` → `game_dir` do
   `build\launcher\launcher.ini` → `launcher.ini` da raiz; procura primeiro
   `data\EBOOT.ELF`/`data\EBOOT.BIN` (layout PC), depois na raiz, em `USRDIR\` e
   em `PS3_GAME\USRDIR\` (layout legado).
2. Sanity check do binário: rejeita SELF (`SCE\0`), arquivo sem assinatura ELF e
   qualquer coisa que não seja **ELF64, big-endian, e_machine 0x15 (PPC64)**.
3. Calcula SHA-256 e o hash PPU (`scripts\ppu_hash.py`); se o hash for o do
   EBOOT 1.03 (`19724fde16a5b111b7b4d2a065f5dccaf8e01962`), passa
   `--insn-patches scripts\patches\ppu-insn-patches-1.03.json` ao lifter.
   Executa, registrando cada saída em `work\logs\lift-*.log`:
   - `ppu_loader.py` (`lift-loader.log`)
   - `ppu_lifter.py` (`lift-ppu.log`) — antes, apaga os arquivos soltos de
     `work\recomp` para não misturar TUs de lifts antigos
   - `gen_hle_nids.py` (`lift-hle-nids.log`)
   - `extract_spu_images.py` (`lift-spu-extract.log`), `build_spu_workloads.py`
     (`lift-spu.log`) e `gow3_spu_extra.py` (`lift-spu-extra.log`: PM WwsJob,
     template, 20 módulos brutos e os arquivos `*_register.c`) — pulados com
     `-NoSpu` (o `spu_images` do estado passa a contar as imagens já extraídas em
     `work\spu\images`)
4. Grava `work\lift-state.ini` (incluindo `ppu_hash` e `patches`).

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
- O build chama `apply-sdk-patches.ps1` (patch versionado do SDK pristino); FPS,
  aquecimento, layout PC de saves e patches de instrução vivem em
  `runtime\main.cpp` e no launcher. O cache persistente de shaders do backend
  D3D12 real (`rsx_d3d12_backend.c`) e o mapeamento `<root>/data/` do VFS fazem
  parte do patch do SDK.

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
