# Menu de contexto da barra lateral (fase 8, itens 5, 7 e 11)

Fonte: `.state/p8/ref/REPORT.md` §3 (medido no Windows 11 26300, pt-BR, 96 dpi, escuro e claro, com e sem Shift) e §5.
Código: `pcmanfm/explorernavmenu.{h,cpp}` (tabelas, textos, omissões, QMenu clássico) e `NavTree::contextMenuEvent/execute`
em `pcmanfm/explorerstyle_nav.cpp` (contexto do nó + execução). Teste das tabelas: `tests/navmenu/tst_navmenu.cpp`
(transcrição independente do REPORT); testes do app: `tests/nav/tst_nav.cpp` (`sidebarMenu*`, `hovering*`, `firstRow*`).

## Regras comuns
- Menu **sempre clássico** (o do Windows nesta superfície é desenhado pelo próprio Explorer): `ExplorerContextMenu::applyClassicStyle`,
  largura 36 + texto mais largo + 76 (mecanismo do ramo ctxwidth), linhas de 24 px, separador de 7 px, +10 de borda/padding
  (altura = 24·linhas + 7·separadores + 10, igual às 27 cenas do REPORT §3.2).
- Só 3 linhas têm ícone no Windows; o app só desenha ícone em *Abrir no Terminal* e *Esvaziar Lixeira*.
- Setas (▸) em *Enviar para* e *Novo* (submenus reais: destinos do Enviar para do menu de arquivos; Novo > Pasta).
- Negrito = linha padrão: *Expandir/Recolher* quando o nó tem filhos; cinza quando não tem (como no Windows).
- Linha clicada com o botão direito recebe o destaque do §3.1 (escuro: preenchimento 98,98,98 + borda 96,205,255; claro: 204,232,255 + borda preta; sobre a pasta atual: 80,80,80 + 195,195,195) enquanto o menu está aberto; a seleção da pasta atual não se move.
- Shift+clique direito: usa as tabelas "— Shift" do REPORT (Abrir em novo processo, PowerShell, Defender e a reordenação de Desafixar/Terminal). Sem captura Shift (pasta da árvore, pasta do usuário, Lixeira, biblioteca): mesma tabela sem Shift.
- Itens do Windows que o app não pode fazer são **omitidos** (nunca cinza falso); a única linha mostrada cinza é a que o Windows mostra cinza: *Expandir* sem filhos e *Esvaziar Lixeira* com a lixeira vazia.

## Matriz (REPORT §3.3 × app)
Legenda: ✔ implementado · ✖ omitido (motivo na tabela abaixo) · ◐ condicional.

| Linha do Windows | Início | Galeria¹ | Fixada | Frequente² | Árvore | Usuário | Este Comp. | Local | CD | Rede (unid.) | Rede | Lixeira | Bibl.¹ | Fundo |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Expandir / Recolher | ✔ | ✔ | ✔ | ✔ | ✔ | ✔ | ✔ | ✔ | ✔ | ✔ | ✔ | ✔ | ✔ | – |
| Abrir em nova guia / janela | ✔ | ✔ | ✔ | ✔ | ✔ | ✔ | ✔ | ✔ | ◐ montado | ✔ | ✔ | ✔ | ✔ | – |
| Fixar / Desafixar no Acesso rápido | ✖ (→ *Fixar pasta atual*) ✔ | ✖ | ✔ | ✔ | ✔ | ✔ | ✖ | ✔ | ✔ | ✔ | ✖ | ✖ | ✖ | – |
| Fixar pasta atual em Acesso rápido | ◐ pasta local | – | – | – | – | – | – | – | – | – | – | – | – | – |
| Remover do Acesso rápido | – | – | – | ✖ | – | – | – | – | – | – | – | – | – | – |
| Abrir no Terminal | – | – | ✔ | ✔ | ✔ | ✔ | – | ✔ | ✔ | ✔ | – | – | – | – |
| Copiar como caminho | – | – | ✔ | ✔ | ✔ | ✔ | – | – | – | – | – | – | – | – |
| Enviar para ▸ | – | – | ✔ | ✔ | ✔ | ✔ | – | – | – | – | – | – | ✖ | – |
| Recortar | – | – | – | – | ✔ | – | – | – | – | – | – | – | – | – |
| Copiar | – | – | ✔ | ✔ | ✔ | ✔ | – | ✔ | ✔ | ✔ | – | – | ✖ | – |
| Excluir | – | – | – | – | ✔ (→ Lixeira, diálogo existente) | ✖ | ✖ | – | – | – | ✖ | – | ✖ | – |
| Renomear | – | – | – | – | ✔ (folha, diálogo existente) | – | ✖ | ✔ | – | ✔ | – | ✖ | ✖ | – |
| Novo ▸ Pasta | – | – | ✔ | ✔ | ✔ | ✔ | – | ✔ | – | ✔ | – | – | ✖ | – |
| Propriedades | – | – | ✔ (janela do app) | ✔ | ✔ | – | ✖ | ✔ | ✔ | ✔ | ✖ | ✖ | ✖ | – |
| Ejetar | – | – | – | – | – | – | – | ◐ removível | ◐ | – | – | – | – | – |
| Desconectar-se (unidade de rede) | – | – | – | – | – | – | – | – | – | ✔ (desmonta) | – | – | – | – |
| Adicionar um local de rede | – | – | – | – | – | – | ✔ (Conectar ao servidor) | – | – | – | – | – | – | – |
| Esvaziar Lixeira | – | – | – | – | – | – | – | – | – | – | – | ✔ (cinza se vazia) | – | – |
| Expandir todas as pastas (✓) / Expandir para pasta atual (✓) | – | – | – | – | – | – | – | – | – | – | – | – | – | ✔ |
| Montar (não existe no Windows) | – | – | – | – | – | – | – | ◐ não montado | ◐ | – | – | – | – | – |

¹ O app não tem nó Galeria nem Bibliotecas: as tabelas existem e são testadas (cenas `galeria`, `lib-root`, `lib-item`), nenhum nó as aciona.
² O app não guarda lista de pastas frequentes; só a tabela existe.

## Tabela "omitidos" (`ExplorerNavMenu::omissionReason`)
| Linha do Windows | Motivo |
|---|---|
| Fixar em Iniciar | menu Iniciar do Windows |
| Gerenciar | console de gerenciamento do Windows |
| Mapear unidade de rede... / Desconectar unidade de rede... | letras de unidade não existem no Linux (o compartilhamento montado tem *Desconectar-se*) |
| Ligar BitLocker | criptografia de disco do Windows |
| Verificar com o Microsoft Defender... | antivírus do Windows |
| Conceder acesso a / Restaurar versões anteriores / Incluir na biblioteca | compartilhamento, VSS e bibliotecas do Windows |
| Abrir em novo processo | app de instância única (D-Bus): outro processo só repassaria o pedido |
| Abrir janela do PowerShell aqui | PowerShell é do Windows (o equivalente é *Abrir no Terminal*) |
| Formatar... | destrutivo e privilegiado, sem comando seguro e portável |
| Remover do Acesso rápido | o app não guarda pastas frequentes |
| Mostrar bibliotecas / Restaurar bibliotecas padrão / Não mostrar no painel de navegação | o app não tem bibliotecas |
| Excluir / Renomear / Propriedades em Este Computador, Rede, unidades, Lixeira | objetos do sistema; a pasta pessoal é protegida |
| Terminal / Copiar / Copiar como caminho / Enviar para / Novo em locais não locais | só existem para pastas locais |
| Fixar no Acesso rápido em locais virtuais ou volumes não montados | favoritos só guardam pastas locais |

## Execução
- Fixar/Desafixar = favoritos do libfm (`Fm::Bookmarks`, o mesmo repositório do menu de arquivos); pasta de sistema (Documentos, Downloads…) é "desafixada" ocultando o lugar (`hiddenItemSet`, persistido como antes) e "fixada" de novo reexibindo-o.
- Abrir em nova guia/janela: `SidePane::chdirRequested(1|2)` do **item clicado** (não da pasta atual).
- Excluir/Renomear usam `FileOperation::trashFiles` e `renameFile` (mesmos diálogos do menu de arquivos); Propriedades usa `showExplorerProperties` (janela própria do ramo props, API atual).

## Item 7
`NavTree::viewportEvent` define `Qt::PointingHandCursor` no viewport sobre uma linha (32 px) e remove o cursor sobre o fundo, o recuo de 13 px acima do Início, o vão do divisor e fora do painel. Nenhuma regra de fonte/QSS muda ao passar o mouse; o teste mede **pixels** (sem corrida horizontal de tinta com a cor do rótulo sob ele em hover, e o detetor é provado primeiro numa fonte sublinhada) além de varrer o QSS.

**Vão de 13 px (6 até a onda 47) / divisor**: clique esquerdo (press/release/duplo/meio), hover (preenchimento), cursor de mão e menu de contexto usam o mesmo `hitIndex` (só os 32 px de conteúdo): no vão não há hover, clique, mão nem menu (teste `thePaddingOfARowIsBackgroundForHoverClickAndCursor`).

**Teclas de acesso**: "Fixar no Acesso rápido" sai SEM tecla (`[-]`, REPORT §3.3) em C:, CD (sob o PC e na raiz) e unidade de rede, também com Shift; nos demais tipos é `&A`; "Desafixar" e "Fixar pasta atual…" conforme o REPORT. `accessKeysOfEveryCapturedSceneAreTheReportOnes` confere a sequência de teclas de cada cena capturada (transcrita do REPORT).

**Pasta pessoal**: marcada no rebuild pela identidade do item `home` (papel `Qt::UserRole+103`), não por igualdade de texto de caminho. **Enviar para**: monta o `FileInfo` só com o caminho (sem `g_file_query_info` síncrono na UI a cada clique direito; Propriedades/Renomear continuam consultando, uma vez, por ação). **Excluir/Renomear/Esvaziar Lixeira** têm teste que aciona o comando real (diálogo de confirmação/renomear, `explorerNavRunCommand`) e confere que age só sobre o caminho do nó clicado, em HOME descartável (a Lixeira usa um alvo substituto por `explorerNavSetEmptyTrashTarget`, nunca a lixeira real).

## Item 11
`kExplorerNavTopInset = 13` px desde a onda 47 (era 6, REPORT §5; o usuário pediu Início 7 px mais baixo, `bars-alignment.md` §1f; igual no claro e no escuro): a primeira linha do painel ocupa 13 + 32 px; pintura, destaque e acerto do mouse usam só os 32 px de baixo. Teste mede o topo do preenchimento da linha selecionada contra o topo do viewport em DPR 1, 1,5 e 2.
