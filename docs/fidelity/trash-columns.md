# Lixeira: colunas «Local Original» e «Data de Exclusão» (onda 45)

Pedido do dono (resposta ao item «Para decisão do dono» de `debug6-qa2.md`): a Lixeira mostra as seis colunas do Explorador.

## 1. O que o Windows mostra (medido na VM)

Fonte: `.state/p8/w32-ref/full/cb-{dark,light}/cb-*-lixeira-cheia-varios-full.png` (Lixeira com 4 itens, Detalhes, 100 %), `commandbar-by-folder.md` (apêndice, menu Classificar).

| Ordem | Cabeçalho (pt-BR) | Largura (px) | Conteúdo |
|---|---|---|---|
| 1 | Nome | 226 | nome |
| 2 | **Local Original** | 240 | a PASTA de onde o item foi excluído (`C:\Users\Public\w32-bin`), sem o nome do arquivo |
| 3 | **Data de Exclusão** | 160 | `02/12/2026 10:41` (mesmo formato da data de modificação) |
| 4 | Tamanho | 80 | alinhado à direita |
| 5 | **Tipo de item** | 120 | (nas pastas comuns o cabeçalho é «Tipo») |
| 6 | Data de modificação | 144 | |

Larguras = distância entre os divisores do cabeçalho (x = 407, 647, 807, 887, 1007, 1151; o primeiro divisor de uma pasta comum fica em 439 com Nome = 258, o que põe o início da lista em x = 181). Só há uma captura da Lixeira em Detalhes (a largura de uma pasta do Windows é uma escolha do usuário gravada por pasta): as larguras acima são a única medida, o app as usa como padrão da Lixeira.
Os textos dos cabeçalhos têm iniciais maiúsculas («Local Original», «Data de Exclusão»): é a grafia da VM, não a do menu de contexto do app («Data de exclusão»). O menu **Classificar** da Lixeira (`mn-dark-lixeira-none-Classificar.png`) lista «Nome · Local Original · Data de Exclusão · Mais ▸»; o app mostra os mesmos nomes nas ações Proprietário / Hora da exclusão do menu (só dentro da Lixeira).

## 2. Como o app faz

* **Data de Exclusão**: o libfm já lê `trash::deletion-date` (`FileInfo::dtime()`, `ColumnFileDTime`). `ExplorerFolderProxy::data` formata com `explorerDateText` só na Lixeira. Ordenação: a data (o `lessThan` do libfm).
* **Local Original**: `trash::orig-path` não é lido pelo libfm (não se toca o libfm). `ExplorerTrashOrigins` (`pcmanfm/explorertrashorigins.{h,cpp}`) faz UMA enumeração assíncrona de `trash:///` (`GFileEnumerator`, `standard::name,trash::orig-path`, lotes de 400, prioridade baixa, no laço principal) por carga da Lixeira, e uma a mais quando uma linha pede um nome que a resposta não tinha (item que chegou depois: o debounce é de 120 ms, depois 2×, 4× … 32× o debounce, no máximo 5 vezes; depois disso o nome fica «ausente» por 30 s). A tabela é nome do item → texto da pasta, mais um *rank* de cada texto distinto (a ordenação compara dois inteiros; empates pelo nome). A coluna portadora é `ColumnFileOwner` (o libfm a esconde por padrão). O caminho exibido é a pasta (sem o último componente, `/` para itens da raiz), limpo por `explorerSafeText`.
* **Só na Lixeira**: `ExplorerFolderProxy::setSourceModel` olha a pasta do modelo (`trash:///` exato, não uma pasta dentro dela) e só então cria o enumerador. Pasta comum: um ponteiro nulo e um `bool`; nada mais.
* **Colunas e persistência**: base própria da Lixeira (`explorerTrashColumns()`: ordem, larguras e escondidas = Criação e Grupo), conjunto-padrão próprio `"trash"` no `folder-views.json` (a ordem/escondidas da Lixeira nunca viram o padrão `"details"` das outras pastas; esconder uma coluna na Lixeira não grava `Settings::HiddenColumns`), e a chave `trash:///` por pasta como nas demais.
* **Restaurar**: o app não tem caixa de «Restaurar» com «Local original» (o libfm restaura pelo `unTrashFiles` e só pergunta dos conflitos). A caixa de exclusão definitiva de um item da Lixeira já mostra «Local original:» (medida, `message-boxes.md`).

## 3. Medidas (Lixeira privada, Debug, máquina com carga ~12)

20 000 itens: a lista chega em 4–40 s (o carregamento do próprio libfm, sem relação com a coluna); com as linhas já ali, uma nova enumeração leva ~0,3–0,9 s de relógio, **67 ms de CPU nos callbacks (o mais longo 18 ms)**, a maior parada do laço de eventos foi 22 ms (parado, sem enumeração: 11 ms); ordenar por «Local Original» custa 0,25–0,65 s de CPU da thread. As pastas comuns não pagam nada (o teste confere que não há enumerador).

## 4. Testes

`nav-trash-columns` (`tests/nav/tst_trashcols.cpp`, Lixeira privada pelo `run-trashlive.sh`; o escritor externo grava `info/` e move o arquivo para `files/`, como as outras ferramentas): cabeçalho com as 6 colunas, ordem, larguras e nomes; valores (acentos, espaços, `%` e `#`, item da raiz, info sem `Path=`); ordenação por texto (natural, sem diferenciar caixa, desempate pelo nome) e por data nos dois sentidos; item que chega depois; rajada de 30 itens (poucas enumerações); Lixeira vazia; item restaurado some; persistência (largura, ordem, esconder; reiniciar; o padrão `"details"` fica intacto); 20 000 itens (CPU dos callbacks, parada do laço, ordenação). O gvfsd-trash também lista as lixeiras de OUTROS volumes montados (somente leitura): o teste só conta os itens que ele mesmo criou.
