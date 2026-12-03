# icons/clean: nosso redesenho (camada 2 do tema Windows)

Conjunto próprio de SVG desenhados à mão no estilo do Explorador do Windows 11, **clean room** (só capturas de tela como referência, sem traçado
automático, nenhum arquivo do Windows; regras em `docs/fidelity/icon-cleanroom-process.md`). Obra do projeto, GPL-2.0-or-later como o restante.
**Risco legal e a decisão do dono: `docs/fidelity/icons-clean.md` (fim) e `docs/fidelity/icon-themes.md`.**

- `svg/` arte (`nome[@16|@32|@48][.dark].svg`), `mapping.json` (nomes, aliases, `file`, `colored`, `sizes`), `palette.json`, `provenance.json`.
- `tools/icons/build_clean_theme.py` gera, na configuração do CMake (`CleanTheme.cmake`), os temas `win11-redrawn` e `win11-redrawn-dark`
  (`Inherits=win11-fluent[-dark]`) mais `redrawn-names.json` e `redrawn-aliases.json`; o recurso Qt `redrawn_icons` os embute **sempre**
  (`pcmanfm/CMakeLists.txt`). Ele só é consultado quando o tema de ícones **Windows** está ativo; o tema Fluent não o usa.
- Ordem no tema Windows: ícone do Hayden (baixado pelo usuário) > este redesenho > Fluent. Papel → fonte: `docs/fidelity/icon-themes.md`.
- `source/`: arte entregue pelo dono do projeto, **byte a byte** (a engrenagem de `settings` e, desde a onda 41, o Tux sobre um disco rígido que é a unidade do sistema,
  `drive-system`: no lugar do ícone baixado cujo desenho era o logotipo do Windows); o que mudou na cópia de `svg/`, o sha256 e o crédito cortesia
  do Tux estão em `source/README.md`; `tools/icons/derive_tux_drive.py --check` confere a derivação.
- Verificação: `python3 tools/icons/cleanroom_check.py` e `python3 tools/icons/build_clean_theme.py --check` (o CTest `windows-icons-contract` roda os dois).
