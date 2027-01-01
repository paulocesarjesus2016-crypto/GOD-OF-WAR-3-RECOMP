# game/ — seu dump de God of War III (PS3)

Esta pasta nasce vazia e **não** é versionada (só este README). Coloque aqui a sua
própria cópia do jogo, de preferência no layout padrão do disco:

```
game\PS3_GAME\USRDIR\EBOOT.ELF      ← EBOOT já decriptado (ex.: extraído pelo RPCS3)
```

ou, se você só tiver o disco/backup criptografado:

```
game\PS3_GAME\USRDIR\EBOOT.BIN      ← SELF retail; use o launcher (Preparação → Chaves… → Decriptar…)
                                       ou scripts\decrypt-eboot.ps1 -Keys <seu arquivo scetool>
game\PS3_GAME\PARAM.SFO             ← opcional: usado para mostrar título, TITLE_ID, região e versão
```

O restante do dump (`PS3_GAME\USRDIR\...`, arquivos `.psarc`, `.pkg` internos etc.)
deve ficar no mesmo lugar: o runtime recebe como VFS a pasta **acima** de
`PS3_GAME` (ou seja, `game\`), e o jogo lê seus arquivos por ela.

TITLE_IDs reconhecidos pelo launcher: `BCUS98231` (América do Norte) e
`BCES00533` (Europa). Qualquer outro aparece com aviso, mas é aceito.

O `gow3-recomp` não baixa, não inclui e não distribui nenhum dado do jogo.
