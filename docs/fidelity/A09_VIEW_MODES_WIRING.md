# A09 — menu Visualizar

Na captura pt-BR de 18/11/2026 (`vm-light-view-full.png`), o recorte DWM da
janela é `(168,120)`, 1104×642. Os oito modos aparecem na ordem abaixo, com
passo de ~32 px, antes dos painéis e de **Mostrar**. A captura não comprova
atalhos de teclado para essas linhas.

| Item | ID A09 | Modo libfm-qt | Tamanho |
|---|---|---|---:|
| Ícones extra grandes | `xl` | Thumbnail | 256 px |
| Ícones grandes | `l` | Thumbnail | 96 px |
| Ícones médios | `m` | Icon | 48 px |
| Ícones pequenos | `s` | Compact | 16 px |
| Lista | `list` | Compact | 16 px |
| Detalhes | `details` | DetailedList | 16 px |
| Blocos | `tiles` | indisponível | — |
| Conteúdo | `content` | indisponível | — |

Os seis itens ativos passam por `explorerApplyViewMode` → `TabPage::setViewMode`
→ `MainWindow::viewModeChanged`, preservando os filtros e o estilo da vista
recriada, além da ordem Nome/Data/Tipo/Tamanho sem zebra em Detalhes. A marca
exclusiva usa o modo da aba e o tamanho para distinguir `xl`/`l`. A distinção
entre `s` e `list` precisa de um marcador na própria aba, pois ambos usam o
mesmo modo e tamanho. A configuração de visualização por pasta continua
salvando o modo libfm-qt, não um novo ID A09 nem um novo tamanho persistente.
O menu usa o passo de 32 px do estilo Qt existente e uma faixa de fundo para
indicar a linha marcada, em vez do ponto separado da captura do Windows.

**Mostrar** reutiliza as ações Linux de ocultos (`Ctrl+H`) e miniaturas.
`Ctrl+Shift+1/2/3/4` continuam selecionando, respectivamente, Icon, Thumbnail,
Compact e DetailedList com os tamanhos das Preferências. A barra de status
mantém as ações anteriores de DetailedList e Icon (o botão de ícones reflete
como Ícones médios no menu, sem mudar o tamanho configurado). Com um tamanho
personalizado, a marca indica a família do modo e não um tamanho exato.
Nenhum atalho novo foi adicionado.

## Lacunas

- Blocos e Conteúdo aparecem desabilitados: libfm-qt não fornece esses layouts.
  Os painéis de detalhes e de visualização não foram simulados nem adicionados.
- Ícones pequenos ainda fluem de cima para baixo como Lista, não da esquerda
  para a direita como no Windows. O realce do modo de ícones cobre o rótulo,
  não o conjunto ícone+rótulo, e o espaçamento da grade não é idêntico.
