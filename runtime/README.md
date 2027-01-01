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
  `PS3_TITLE` (título da janela), `GOW3_ELF` (ELF quando não vem por argv).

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
