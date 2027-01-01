# sdk/ — ps3recomp v0.20.0

Esta pasta é preenchida por `scripts\setup.ps1`, que baixa o release oficial
`ps3recomp-v0.20.0-win-x64.zip` de https://github.com/sp00nznet/ps3recomp/releases/tag/v0.20.0,
confere o SHA-256 `143CB6B9FA88C5A0B31A1E097DDBAED68C1607D3D1BF8CE1CA211E1A67260246`
e extrai o checkout completo para `sdk\ps3recomp\` (CMake do SDK, `runtime/`,
`libs/`, `include/`, `tools/`, `templates/`, `docs/`).

O SDK **não é versionado neste repositório** (`sdk/ps3recomp/` está no
`.gitignore`): rode `scripts\setup.ps1` antes do primeiro lift/build.

Licença do ps3recomp: MIT (sp00nznet).
