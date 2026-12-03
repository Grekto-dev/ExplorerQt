<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# icons/clean/source: arte entregue pelo dono do projeto, byte a byte

Cada arquivo desta pasta é **exatamente** o que o dono do projeto entregou (não é editado, não passa pela verificação de clean room de `svg/`).
A versão que o aplicativo usa fica em `../svg/` e é derivada daqui; a proveniência de cada uma está em `../provenance.json` (`method: "user-supplied"`).

| Arquivo | sha256 | Entregue em | Vira | O que foi alterado na cópia de `svg/` |
|---|---|---|---|---|
| `icone-engrenagem.svg` | `734fe1d382604415bc7f1ba93b6a47682d81735b38af1292b4849bf6127da70b` | onda 22b | `svg/settings.svg`, `svg/settings.dark.svg` | só o `viewBox` (recorte na caixa de tinta); `docs/fidelity/icon-themes.md` |
| `tux-drive-owner.svg` | `ead53fb5d9cb622989470cb7c9fb4c10c07805b8d2d7bef2aaf367efe3994711` | onda 41 | `svg/drive-system.svg` (a unidade do sistema do tema Windows, no lugar do ícone que trazia o logotipo do Windows) | os dois filtros `feGaussianBlur` viraram formas (ver abaixo); `white` virou `#ffffff` |

## `tux-drive-owner.svg` (onda 41)

* **Autoria e licença (fato declarado pelo dono; o projeto não afirma nada jurídico):** o dono do projeto declara que gerou este desenho (um Tux sentado sobre um
  disco rígido cinza com LED verde, `viewBox 0 0 1254 1254`). Entra no repositório sob a licença do projeto, **GPL-2.0-or-later**.
* **Crédito cortesia:** O mascote Tux foi criado por Larry Ewing (crédito cortesia). Este SVG é um desenho do dono, não a imagem original do Tux.
  Se a licença da imagem original impõe algo a um redesenho é uma pergunta em aberto para o dono (ver o relatório da onda 41).
* **Derivação reproduzível:** `python3 tools/icons/derive_tux_drive.py --write` gera `svg/drive-system.svg` a partir deste arquivo; `--check` (usado pelo teste
  `windows-icons-contract`) falha se os dois divergirem ou se o hash deste arquivo mudar. Só há quatro mudanças:
  1. os dois `<filter>` (`shadow`, `glow`: `feGaussianBlur` 15 e 13) saem de `<defs>`: o verificador `tools/icons/cleanroom_check.py` não aceita filtros e o
     projeto pede Qt >= 6.6 (o QtSvg anterior ao 6.7 ignora o filtro e desenharia um bloco preto e um disco verde chapado);
  2. o halo do LED vira o mesmo círculo (centro e opacidade .5) com um gradiente radial que é o perfil do disco r = 48 desfocado em sigma 13 (21 paradas, raio 87);
  3. a sombra do Tux vira 14 elipses concêntricas de mesma cor (`#151515`), raios rx+d e ry+d (d = 36 ... -42) e `fill-opacity` que reproduz o perfil da borda
     desfocada (sigma 15, opacidade .38);
  4. `stop-color="white"` vira `#ffffff` (o verificador só aceita cores hexadecimais).
  Nada mais muda: mesmos caminhos, gradientes, cores e ordem. Medido contra o rsvg do original (diferença média por canal): 0,06 a 0,17 (rsvg do derivado) e 0,3 a 2,2
  (QtSvg do derivado; o QtSvg 6.8.3 do original também fica em 0,3 a 2,2: a diferença é suavização e interpolação de gradiente do renderizador, não do desenho).
* **Sem variante @16:** o mesmo desenho continua legível a 16 px (o Tux com bico e pés amarelos e o LED verde aparecem); capturas em `docs/fidelity/icon-themes.md`.
