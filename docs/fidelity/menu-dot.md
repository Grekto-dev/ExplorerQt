# Marca de opção dos menus: o ponto (onda 45)

Decisão do dono: o menu **Classificar** marca a coluna ativa e a direção (Crescente/Decrescente) com um PONTO, «como na VM» (antes: o visto ✓, commit e23e00c7).

## Medida (VM, menu Classificar da Lixeira, escuro, 100 %)

`.state/p8/w32-ref/full/menus-dark/mn-dark-lixeira-none-Classificar.png` (e `mn-dark-comum-none-Visualizar.png`, o mesmo ponto):

* caixa de **6 × 6 px** com um círculo de diâmetro 5 centrado (raio 2,5); borda do menu em x = 373 (1 px), interior a partir de 374, ponto em x = 392..397 → **18 px dentro do interior = 19 px da borda externa**; centro na vertical da linha (linhas de 32 px, ponto em y 77..82 na primeira);
* pixels (valor do canal R sobre o fundo 43): `99 99 | 171 207 207 171 | 99 207 207 207 207 99 | ...` — cobertura de um círculo R 2,5 em cima de pixels inteiros;
* **cor**: núcleo 207 sobre 44 = branco a 77,2 % (a cor secundária de texto do Windows escuro, `TextFillColorSecondary` #C5FFFFFF). **Claro: preto a 62 %, INFERIDO do token do WinUI — não há captura clara do menu Classificar (só a escura).**
* o texto da linha começa 44 px dentro do interior (o app já tem o texto em x ≈ 45 da borda externa).

## Como o app faz

`pcmanfm/explorermenudot.{h,cpp}`: um `QIconEngine` que só pinta no estado `On` (marcado). Um menu com QSS desenha o ÍCONE de uma ação marcável no lugar do visto; as oito colunas e as duas direções do `menuSorting` ganham esse ícone (`MainWindow`, junto dos `QActionGroup`). O estilo, a direção do layout (espelha em RTL: 19 px da borda direita) e o DPR (o ícone é pintado em pixels do dispositivo, `scaledPixmap`) fazem o resto. A cor segue a paleta (`ExplorerAnimation::darkMode()`).

Só o menu Classificar mudou (a barra de comandos, o submenu «Classificar» do `···` e a barra de menus compartilham o mesmo `QMenu`). As três linhas não exclusivas (Pastas primeiro, Ocultos por último, Diferenciar maiúsculas e minúsculas) e todos os outros menus do app mantêm o visto. O menu «Visualizar» do Windows também usa o ponto (`mn-dark-comum-none-Visualizar.png`: Detalhes e Painel de detalhes) — o app ainda não o desenha como o Windows; fica para outro lote.

## Teste

`explorer-sort-menu` (+ `-dpr-1.5`, `-dpr-2`, tela grande para o menu não quebrar em duas colunas): pixels do popup real, claro/escuro, LTR/RTL: caixa 6 × 6 (10..12 a 200 %), a 19 px da borda (espelhado em RTL), centrado na linha, círculo de diâmetro 5 na cor do texto a 77,2 % / 62 % (tolerância 4 % da amplitude a 100 %), nada nas linhas inativas, o ponto anda com o clique. Mutações: posição −1 px, retângulo no lugar do círculo, cor opaca → todas reprovam. RED antes: o visto (7 × 7).
