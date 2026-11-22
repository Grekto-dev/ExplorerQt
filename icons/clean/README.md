# icons/clean: ícones "clean room" (tema `win11-clean`)

Conjunto próprio de SVG desenhados à mão, no estilo do Explorador do Windows 11, **experimental**: **não publicar** sem decisão do dono
(risco legal em `docs/fidelity/icons-clean.md`). Processo e regras: `docs/fidelity/icon-cleanroom-process.md`.

- `svg/` arte (`nome[@16|@32][.dark].svg`), `mapping.json` (nomes, aliases, `file`, `colored`, `sizes`), `palette.json`, `provenance.json`;
  `fragments/` + `mapping.base.json` são a entrada de `tools/icons/merge_fragments.py`; `INVENTORY_TARGETS.md` é gerado.
- O app compila este conjunto **junto** com o Fluent (`-DEXPLORER_ICON_THEME=clean`, padrão nesta branch) e escolhe em execução:
  `EXPLORER_ICON_SET=clean|fluent` > `Appearance/IconSet` (Opções de Pasta ▸ Geral ▸ "Usar ícones estilo Windows (redesenhados)") > `clean`.
  Nomes sem arte (`file` vazio) usam o Fluent automaticamente.
- Verificação: `/usr/bin/python3 tools/icons/cleanroom_check.py`, `merge_fragments.py --check`, `inventory_targets.py --check`,
  `build_clean_theme.py --check` (o CTest `clean-merged` roda tudo).
