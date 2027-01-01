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
| `scripts\build-launcher.ps1` | `build\launcher\Gow3Launcher.exe` (v0.2.2, ~15,2 MB / 15.560.704 bytes; 11 fontes) compilado e linkado sem erros nem warnings; embute `launcher\assets\music.mp3` (`RCDATA 101`), `launcher\assets\hero.jpg` (`RCDATA 102`) e `scripts\update.ps1` (`RCDATA 103`) via `llvm-rc`; `hero.jpg` também é copiada para `build\launcher\assets\` |
| `Gow3Launcher.exe --self-test` | **78 passaram, 0 falharam** (ver `work\logs\selftest.txt`; o arquivo é gerado de novo a cada execução) |
| Interface do launcher | Executada de verdade com `--game` apontando para jogos sintéticos locais e sem jogo; as 5 seções foram capturadas via `PrintWindow` (Início, Mods / Dublagem, Configurações, Gráficos, Atualizações), revisadas visualmente, e os cliques de troca de aba, resolução, atualização, toast e fechar foram exercitados por mensagens Win32. O hover não foi comprovado por `PostMessage` (o `TrackMouseEvent(TME_LEAVE)` dispara `WM_MOUSELEAVE` porque o cursor físico não está na janela) — a validação de hover com cursor real não foi feita. O EXE final (v0.2.1) copiado sozinho para uma pasta vazia (só `Gow3Launcher.exe`, sem `hero.jpg` nem `assets\`) mostrou, via `PrintWindow`, a arte do Kratos embutida (`RCDATA 102`) e o botão **MÚSICA** aceso; a build v0.2.2 também foi testada sozinha em pasta vazia (seção **Atualizações**) |
| Atualizações do launcher (`update.cpp`, `scripts\update.ps1`) | `scripts\update.ps1` passou no parser do PowerShell e é ASCII puro. Verificação real contra a API do GitHub (release v0.2.1): `-Check` gravou `status=ok`, `latest=0.2.1`; o EXE v0.2.2 standalone fez a checagem automática ao abrir e gravou `work\update-state.ini`. Cliques via `PostMessage` na seção **Atualizações**: **Verificar agora** repetiu a consulta (novo `checked_utc`), o toggle gravou `update_check=0` no `launcher.ini` e a captura mostrou o toast "Você está na versão mais recente (v0.2.2)". Fluxo completo **Check → Download → Apply → restart** testado com servidor HTTP local e `GOW3_UPDATE_API` (release simulada v0.2.3): estado `tag=v0.2.3`, clique em **Baixar e atualizar**, `result.ini` com `status=ok` e SHA-256 correto, `apply.log` com `status=ok`, EXE alvo com o hash do pacote, processo antigo encerrado e nova instância iniciada do EXE atualizado. Caminho de erro de rede do `-Check` também testado (`status=error`, código 1). O download real de uma release mais nova pelo launcher não foi executado (a v0.2.2 já é a mais recente após a publicação) |
| Música de fundo (`music.cpp`, embutida) | Faixa `launcher\assets\music.mp3` (14.347.385 bytes, 8 min 39 s) embutida no EXE como `RCDATA 101`. Teste isolado com o recurso do EXE: `EmbeddedPath` extraiu um arquivo com SHA-256 idêntico ao MP3, `Start` retornou 1, MCI reportou `playing` com posição 1447 ms após 1,5 s, `Shutdown` apagou o temporário; com um WAV sintético de 600 ms, `Tick` reiniciou a faixa ao terminar. No launcher com o arquivo externo escondido: botão **MÚSICA** aceso (faixa embutida), alternar desligou/religou e gravou `music=0/1` no `launcher.ini`, e o temporário `%TEMP%\gow3-recomp-bgm-<pid>.mp3` existiu durante a execução e foi removido ao fechar |
| `scripts\decrypt-eboot.ps1` / `tools\decrypt_self.py` | Não executado com um SELF real (não há EBOOT.BIN de GOW3 nem arquivo de chaves nesta máquina). O script foi apenas verificado por análise estática e parse do PowerShell |

### Validação do lift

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

### Verificações estáticas

- Todos os `scripts\*.ps1` passam no parser do PowerShell
  (`[System.Management.Automation.Language.Parser]::ParseFile`) sem erros de sintaxe.
- Os scripts são ASCII puro (sem BOM), o que evita problemas de acentuação no
  Windows PowerShell 5.1.

## O que NÃO foi verificado (depende do dump de GOW3)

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

## Roadmap para quem tem o dump

### Fase 0 — Preparação

```powershell
powershell -ExecutionPolicy Bypass -File scripts\setup.ps1
# copie o dump: game\PS3_GAME\USRDIR\EBOOT.ELF (ou EBOOT.BIN + chaves)
powershell -ExecutionPolicy Bypass -File scripts\build-launcher.ps1
powershell -ExecutionPolicy Bypass -File scripts\run.ps1
```

No launcher: **Alterar pasta…** → pasta com `PS3_GAME`; conferir na aba Início
TITLE_ID/região e se não há avisos.

### Fase 1 — Decriptação (só se o dump só tiver `EBOOT.BIN`)

```powershell
powershell -ExecutionPolicy Bypass -File scripts\decrypt-eboot.ps1 -Keys "C:\seu\scetool_keys.txt" -EbootBin "D:\dump\PS3_GAME\USRDIR\EBOOT.BIN" -Out "D:\dump\PS3_GAME\USRDIR\EBOOT.ELF"
```

ou no launcher: **Mods / Dublagem → Chaves… → Decriptar…**.

### Fase 2 — Lift

Pelo launcher (**Mods / Dublagem → Liftar**) ou:

```powershell
powershell -ExecutionPolicy Bypass -File scripts\lift.ps1 -Elf "D:\dump\PS3_GAME\USRDIR\EBOOT.ELF" -Jobs 8
```

- Acompanhe `work\logs\lift-loader.log` e `work\logs\lift-ppu.log`.
- Se o `ppu_lifter` acusar funções problemáticas, `-FunctionsJson` aceita uma
  lista curada no formato `[{"start":"0x...","end":"0x...","toc":"0x...","opd":"0x..."}]`.
- Ao final, `work\lift-state.ini` registra SHA-256 do ELF, chunks e imagens SPU.

### Fase 3 — Build do runtime

```powershell
powershell -ExecutionPolicy Bypass -File scripts\build-runtime.ps1 -Jobs 4
```

- Log completo em `work\logs\build-runtime.log` (é grande; as linhas úteis de
  erro começam com `error:` ou `LNK`).
- Se faltar memória, reduza `-Jobs` e refaça o lift com `-ChunkLines 100000`.

### Fase 4 — Primeiro boot

```powershell
powershell -ExecutionPolicy Bypass -File scripts\run.ps1 -Runtime -Elf "D:\dump\PS3_GAME\USRDIR\EBOOT.ELF"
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

> Aviso realista: God of War III é um título grande e tecnicamente pesado.
> O lift estático e o runtime do ps3recomp dão a base, mas levar o jogo até o
> gameplay deve exigir iteração sobre HLE, RSX/GCM, SPU/SPURS e desempenho.
> Nada disso foi testado com o EBOOT real de GOW3 neste projeto.

## Ideias de curto prazo para o launcher

- Botão para abrir o `EBOOT.ELF` no Explorer a partir da aba Início.
- Perfis por TITLE_ID (resolução, flags do runtime) no `launcher.ini`.
- Aba de diagnóstico mostrando imports NIDs sem handler extraídos do log do runtime.
