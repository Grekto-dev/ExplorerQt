## Leitura (leva 3)

- **Zíper** (`folder-zip`): redesenhado com as medidas do recorte 300 % (trilho #966A11 em y 99–119, passo dos dentes 12,4, fileira superior em y 100–112 e inferior em y 106–118, sombra #70500D à direita de cada dente, cursor com janela/barra/furo, tampa direita que sai 3 px da pasta, ink de 227 px). 256 px: SSIM 0,857 → 0,900; 96 px: 0,863 → 0,899. A 16 px o Windows desenha só 3 linhas de pixels (dentes em xadrez dourado/branco, cursor de 3 px com furo): 0,613 → 0,966. A 32 px o passo é de 4 px (pares 99/AD e CC/85712F medidos pixel a pixel): 0,826 → 0,865 (o IoU caiu de 0,968 para 0,942 por 1 px de altura na tampa; sobra a aba da pasta @32, que é a base comum). A 48 px o Windows usa passo de 2 px (não os 2,3 do 256 escalado); uma variante `@48` com passo 10,67 piorou (0,674 contra 0,721 da arte principal escalada) e foi descartada: **o zíper a 48 px segue em 0,71**.
- **Bibliotecas a 48 px**: o Windows desenha uma placa mais fina (topo 38,4–41, frente 41–44, em px) sobre a qual o conteúdo se apoia, e um conteúdo maior (folha 30 × 41, azulejo 36 × 35, disco Ø 40, filme 34 × 41) que o 256 escalado. Novos `@48` em unidades de pixel medidas nos recortes: documentos 0,549 → 0,955, imagens 0,666 → 0,870, músicas 0,566 → 0,922, vídeos 0,618 → 0,952. A 96 e 256 px seguem as artes escaladas (0,80–0,95) e a 16 px usam a arte principal (variante `@16` de biblioteca **não feita**).
- **@16 dos emblemas** (agora com a grade de pixels medida): `downloads` 0,734 → 0,938 (IoU 0,69 → 0,97: haste de 2 px, V de 2 px, barra de 2 linhas), `documents` 0,838 → 0,975, `music` 0,771 → 0,929, `desktop` 0,894 → 0,969, `pictures` 0,917 → 0,943, `videos` 0,910 → 0,976. O `home` (P2: Início) foi de 0,858 para 0,946 (escuro).
- **Sombras suaves**: o perfil vertical sob as barras de Documentos e sob a cabeça da nota mostra escurecimento de ≈ 14–22 % logo abaixo do objeto, caindo em 7–12 px. Troquei as duas cópias por três cópias empilhadas (deslocamentos 3/7/11 e opacidade 0,07 na música; 2/4/6 e 0,05 nos documentos): opacidade acumulada decrescente com a distância, sem `filter`. Músicas a 256 px: 0,948 → 0,978 (parte do ganho vem da bandeira da nota, que era menor que a medida); documentos a 256 px ficou em 0,951 (sem ganho mensurável; ΔE 1,0). Não usei gradiente contínuo porque cada forma tem uma base diferente.
- **Linhas “Claro 100 %” das pastas com emblema marrom** (`favorites`, `folder-contacts`, `folder-saved-games`, `folder-links`, `folder-searches`): conferido. Nas capturas claras de 16 e 48 px esses cinco itens aparecem como **pasta amarela lisa e mais pálida, sem emblema** (a 16 px, mais clara que a escura), enquanto as capturas escuras (100 % e 300 %, vários tamanhos) mostram os emblemas. Os recortes novos do painel de navegação claro (P2) não contêm essas pastas, então não decidem; mas mostram `downloads/documents/pictures/music/videos/desktop` em claro com emblema e SSIM 0,87–0,98 (tabela P2 abaixo), ou seja, o claro não perde emblemas em geral. Conclusão: para esses cinco itens o claro capturado é um estado de ícone ainda não carregado (marcador), não a arte final; **as linhas claras deles foram excluídas (`excl.*`)** e o desenho segue as capturas escuras. Isso é inferência, não medida: fica como UNMEASURED no claro.

## Leitura (leva 2, ainda válida)

- Pasta lisa (`folder`, `folder-empty`, `folder-with-items`, `folder-hidden`): SSIM ≈ 0,99 a 256 px, 0,96–0,99 a 96 px; ΔE do núcleo < 0,5. A 32 e 48 px, 0,93–0,95 (bordas de 1 px antialiasadas de outro jeito).
- Pastas com emblema amarelo/marrom: SSIM 0,92–0,98 a 256 px; ΔE ≈ 0,6–1,0.
- Coloridas (`desktop`, `downloads`, `documents`, `pictures`, `music`, `videos`): SSIM 0,95–0,98 a 256 px. A 48 px a referência de `documents` é mais clara que o desenho (ΔE do núcleo 7,6; SSIM 0,88): **sem explicação medida**.

## Não medido / aproximado (UNMEASURED)

- `folder-open`: **UNCAPTURED**; mesma arte da pasta fechada. `shared-folder`: **UNCAPTURED**; pasta + crachá genérico, sem métrica.
- `home` (Início): referência só a **16 px** (faixa do painel de navegação e P2 `navpane__inicio`); os tamanhos maiores são o mesmo vetor ampliado. `network` (Rede) **não é mais do d1**: ficou com o d3 (OWNERS em `merge_fragments.py`).
- `favorites` = pasta de usuário “Favoritos” com estrela (o d1 ficou com o nome); a estrela do “Acesso rápido” do painel não foi capturada.
- OneDrive (marca, `trademark_omitted`), Lixeira, Este Computador e unidades (d3): não desenhados aqui.
- Bibliotecas: `@16` não existe (SSIM 0,75–0,97 com a arte principal reduzida); 96/256 px escalados do 256 de Documentos / dos recortes de 96 px.
- Claro a 100 % só vale para `folder*`, `desktop`, `downloads`, `documents`, `pictures`, `music`, `videos`; 200 %: só pastas lisas e zíper; 300 % claro é UNCAPTURED.
- Estado selecionado/hover: a arte não muda (só o fundo da célula).
- Recortes XL a 100 % dos itens de home são miniaturas de 20–50 px: descartados; o recorte de 300 % serve de referência 256.

## Arquivos

`icons/clean/svg/*.svg` (d1), `icons/clean/fragments/d1.mapping.json` e `d1.provenance.json`, `tools/icons/drivers/d1_*.py` (`d1_baseline_leva2.json` guarda os números de antes), `tests/icons/test_clean_d1.py` (valida só os arquivos do d1, na branch ou na árvore mesclada). Nomes novos (`new:true`): `folder-hidden`, `folder-contacts`, `folder-saved-games`, `folder-links`, `folder-searches`, `library-documents`, `library-pictures`, `library-music`, `library-videos`.
