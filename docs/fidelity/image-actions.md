# Definir como fundo de tela e Girar para a esquerda / direita (onda 37)

Os botões «Definir como fundo de tela» e «Girar para a esquerda» da barra contextual (imagem selecionada) e «Girar para a direita» (menu «···»)
eram esmaecidos («indisponível nesta versão»). Agora são ações reais. Posição, ordem e matriz da barra **não mudaram**
(`tests/commandbar/commandbar-by-folder.json`): o modelo continua decidindo o que aparece; o app só decide **se está habilitado**
(`MainWindow::syncExplorerImageActions`, `pcmanfm/explorerimageactions.cpp`) e liga as ações ao mesmo ponto de implementação.
O app não tem «Girar»/«Definir como plano de fundo» nos menus de contexto (botão direito): nada a ligar lá.

## Girar (`pcmanfm/explorerimagerotate.*`)

| Tipo | Como gira | Observações |
|---|---|---|
| **JPEG** | **sem recompressão**: os pixels (dados da varredura) ficam byte a byte; só muda a etiqueta EXIF *Orientation* | ver a decisão abaixo |
| PNG, BMP | pixels girados pelo Qt (rotação de quarto de volta exata, sem reamostragem) e regravados | formato, profundidade (8/16 bits, cinza, indexada), canal alfa, textos (tEXt/zTXt/iTXt), perfil de cor e resolução (trocada x<->y) mantidos; esquerda + direita devolve o **mesmo arquivo, byte a byte** |
| WebP, TIFF | pixels girados (WebP sem perda, qualidade 100) | **só quando o Qt em uso tem o plugin de escrita**; o Qt deste build (6.8.3 do SDK) não tem WebP nem TIFF: o botão esmaece para eles |
| GIF, SVG, ICO, HEIC/AVIF, RAW, PDF…, PNG animado, WebP animado, TIFF de várias páginas | **não gira** | tooltip «… (não suportado para este tipo de arquivo)»; numa seleção mista o botão fica ligado se ao menos uma imagem gira e as outras são listadas na caixa de aviso, por nome |

### Decisão JPEG/EXIF, com evidência

* O sistema **não tem** `jpegtran`, `exiftran` nem libjpeg com `transupp` (`which jpegtran exiftran` vazio) e nada pode ser instalado.
* Regravar o JPEG pelo Qt recomprimiria (perda de qualidade a cada giro). O Windows muda a etiqueta de orientação nas fotos com EXIF e a lê de volta ao exibir.
  Escolhido: **editar a etiqueta no segmento APP1** (a leitura do Qt com `autoTransform`, a miniatura do libfm e o painel de detalhes obedecem a ela).
* Três casos (`jpegRotateOrientation`):
  1. EXIF com *Orientation*: trocam 2 bytes (valor novo = tabela das 8 orientações, nas duas ordens de byte `II`/`MM`);
  2. EXIF **sem** a etiqueta (câmeras que a omitem): o IFD0 é copiado para o fim do bloco TIFF com a entrada nova no lugar ordenado; os deslocamentos de todos os
     outros valores (strings, sub-IFD, IFD1/miniatura) continuam válidos; só o ponteiro do cabeçalho muda e o segmento cresce;
  3. **sem EXIF**: um segmento APP1 mínimo de 36 bytes (só a orientação) depois do APP0/JFIF. O custo total da rotação é esse segmento.
* Recusa (sem tocar no arquivo): EXIF malformado, orientação fora de 1..8, bloco sem espaço (segmento > 64 KiB), JPEG que o Qt não decodifica.
* A tabela de orientações é **calculada** (matrizes 2x2) e testada contra o decodificador do Qt (`tst_imagerotate`: 8 orientações x 2 ordens de byte x 2 sentidos:
  a imagem lida com `autoTransform` é, pixel a pixel, a de antes girada; o resto do arquivo (da varredura em diante) é idêntico; girar de volta devolve os mesmos bytes).
* Não tratado (documentado): a miniatura EXIF embutida (IFD1) e um `tiff:Orientation` do XMP não são reescritos (o libfm usa a miniatura com a etiqueta nova; leitores que
  só olham o XMP podem divergir; o Windows tem a mesma limitação).

### Segurança dos dados

* **Escrita atômica**: temporário oculto `.rotate-XXXXXX` na MESMA pasta (mesmo sistema de arquivos, `mkstemp` exclusivo), mesmas permissões (`fchmod`), dono (`fchown`, melhor esforço)
  e atributos estendidos `user.*`; `fsync`; relido do disco e comparado; **o arquivo original é conferido de novo (dev, inode, tamanho, mtime ns) imediatamente antes do
  `rename(2)`**: se outro programa o mudou/trocou, nada é substituído. Qualquer falha remove o temporário e deixa o original intacto + aviso.
* **Recusados**: link simbólico (não se segue; não se gira o alvo), não-arquivo-comum, arquivo ou pasta sem permissão de escrita (somente leitura), > 512 MiB.
  Hard link: gira só este nome (os outros nomes ficam com a versão antiga: nada se perde).
* **Data**: o mtime passa a ser «agora» (o Windows atualiza) e nunca igual ao segundo antigo (o cache de miniaturas do libfm é chaveado por esse segundo).
* **Thread**: um arquivo por vez em thread de trabalho (a UI não espera); com várias imagens e > 0,7 s aparece «Girando imagens… n de N» na barra de status.
  Durante a execução os botões ficam esmaecidos («… (em andamento)»); a seleção se repete sem duplicatas (`uniqueSelection`: a view do libfm pode entregar uma entrada por
  coluna selecionada e um arquivo contado 8x seria girado 8x = nada).
* **Miniaturas / lista**: o libfm já reage à troca do arquivo (`onFilesChanged` zera as miniaturas); `tst_imageactions` confere que a miniatura (PNG e JPEG, esquerda e direita) vira
  retrato **e do lado certo** (gradiente vermelho).
* **Desfazer**: o app não tem pilha de desfazer (nem para renomear/mover; o «Desfazer» do «···» do Windows não foi implementado, ver `commandbar-by-folder.md`): não foi criado.
  A inversa é «Girar para o outro lado» (bit a bit para PNG/BMP, e para JPEG com etiqueta).
* **Atalhos**: nenhum (o Windows só mostra «Ctrl+,»/«Ctrl+.» no Visualizador de Fotos; não medido no Explorador; `.state/p8/w32-ref` não traz atalho nestes botões).

## Definir como fundo de tela (`pcmanfm/explorerwallpaper.*`)

Só com **exatamente uma imagem** local de tipo ainda (JPEG, PNG, BMP, WebP, TIFF, GIF, SVG, AVIF). A matriz do Windows habilita o botão também para várias imagens (apresentação de
slides); o app define UMA imagem e deixa o botão esmaecido com «(selecione uma só imagem)».

| Ambiente (`XDG_CURRENT_DESKTOP`, senão `DESKTOP_SESSION`) | Programa e argumentos (um argumento por item, **sem shell**) |
|---|---|
| Cinnamon (`X-Cinnamon`) | `gsettings get org.cinnamon.desktop.background picture-options`; se `'none'` → `set … picture-options 'zoom'` (o «Preencher» do Windows; qualquer outra escolha do usuário fica); `set … picture-uri 'file:///…'` |
| GNOME, Budgie, Unity (`GNOME`…) | o mesmo com `org.gnome.desktop.background`; se o esquema tem `picture-uri-dark` e `org.gnome.desktop.interface color-scheme` é `prefer-dark`: também `set … picture-uri-dark` |
| MATE | `org.mate.background`: `picture-options` como acima e `set … picture-filename '<caminho>'` |
| KDE Plasma | `plasma-apply-wallpaperimage <caminho>` |
| Xfce | `xfconf-query -c xfce4-desktop -l`; para cada `/backdrop/screenN/monitor…/workspaceN/last-image` (validado por regex, no máx. 64): `-p <prop> -s <caminho>` |
| LXQt | `pcmanfm-qt --set-wallpaper <caminho>` |
| outro / ferramenta ou esquema ausente | botão esmaecido: «Definir como fundo de tela não é possível neste ambiente de área de trabalho.» |

* A existência do esquema é lida pelo GIO (`g_settings_schema_source_lookup`, sem processo); as ferramentas, no `PATH`. O Cinnamon deste computador **não tem** `picture-uri-dark`.
* URI = `QUrl::fromLocalFile(<caminho canônico>)` totalmente codificado (espaço, `#`, `%`, `?`, aspas, `\`, quebra de linha, acentos) e a aspa simples trocada por `%27`; vai dentro
  de um literal de string GVariant (`'…'`). O caminho do MATE vai como literal GVariant com `\\`, `\'` e `\uXXXX` para controles. KDE/Xfce/LXQt recebem o caminho absoluto como um único argumento.
* Nada é copiado, movido ou apagado; só arquivo local comum (`trash:///`, remoto e pasta recusados); um link vira o alvo canônico.
* `QProcess` assíncrono, cada passo com limite de 8 s (morto no limite), erro → caixa de erro do app com a primeira linha do stderr (sem caracteres de controle).
* O botão fica esmaecido enquanto o job roda.

## Testes (`tests/imageactions`)

* `imageactions-rotate`: arquivos reais num diretório privado — 8 orientações x `II`/`MM` x esquerda/direita, EXIF sem a etiqueta, sem EXIF, PNG (alfa, texto, dpi, 8/16 bits, cinza, indexado), BMP,
  recusas (GIF, APNG, SVG, texto, JPEG truncado/lixo, EXIF danificado, link, somente leitura, pasta sem escrita), disco cheio simulado (`setWriteLimitForTesting`: original e mtime intactos, sem temporário),
  arquivo trocado durante a operação, modo/dono/xattr/mtime.
* `imageactions-wallpaper`: programas **de mentira** (um script que grava o argv) por ambiente, nomes hostis (aspas, espaço, `#`, `%`, quebra de linha, `--`, `-`, unicode, `;`, `$()`, crase),
  recusas, falha, limite de tempo, UI viva durante o passo lento, e o `gsettings` **real** com `GSETTINGS_BACKEND=keyfile` num HOME privado (nunca o dconf do usuário).
* `imageactions-window`: a janela real — botões ligados/esmaecidos e dicas, o clique, a caixa de erro, miniatura, «Girar para a direita» no «···», execução única, UI viva.
* `commandbar-*`: continuam lendo a matriz medida; a linha da imagem agora espera os botões ligados.
