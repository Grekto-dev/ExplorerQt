# ExplorerQt — arquitetura e referência

## Escopo do primeiro marco

Fork real de `lxqt/pcmanfm-qt`, base fixada na tag **2.4.1**
(`56312ce4a0c728155a9127372bc7b84651caad08`), não uma interface web nem
um gerenciador novo com `QFileSystemModel` substituindo o motor existente.
Qt 6 + `libfm-qt` mantêm as páginas, histórico, modelos, clipboard e operações.

O novo executável chama-se `explorerqt`. O nome é provisório e não
indica vínculo com Microsoft ou LXQt. A interface é código original. Os ícones
são os glifos MIT do repositório open source `microsoft/fluentui-system-icons`
(terceiros; ver "Ícones Fluent" abaixo); não extraímos fontes, ícones,
bibliotecas, imagens de marca ou outros recursos proprietários do Windows.

## Ícones Fluent (fase 5)

* Origem: `microsoft/fluentui-system-icons` tag 1.1.346, commit
  `67e6dec1ee956af3ab4c746a2b3bb6a2e5520a44`, licença MIT (© Microsoft
  Corporation). SVGs em `icons/fluent/svg/` (cópias sem alteração), hashes
  e origem de cada arquivo em `icons/fluent/manifest.json`, texto da licença
  em `icons/fluent/LICENSE`, aviso em `icons/fluent/NOTICE`.
  `scripts/fetch_fluent_icons.py` baixa/verifica (URL+SHA fixos; `--check` é
  offline).
* Nossos: `icons/fluent/mapping.json` (nome de uso + aliases freedesktop →
  arquivo, com `approximate`/`reason` quando o Fluent não tem o glifo exato),
  `icons/fluent/palette.json` (cor por categoria, tema claro e escuro; troque
  só este arquivo para ajustar às medições) e `scripts/build_fluent_theme.py`,
  que gera deterministicamente os temas `win11-fluent` e `win11-fluent-dark`
  (troca o preenchimento #212121 pela cor da paleta).
* O CMake gera os temas na configuração (`${build}/fluent-theme`) e os
  embute no qrc `fluent_icons` (prefixo `/icons`); `Application::init()`
  inicializa o recurso e define o tema (e o fallback) antes de criar as views,
  só dentro do processo (sem tocar na configuração de tema do usuário).
  `ExplorerIcons` resolve os nomes de uso do chrome para esses SVGs;
  `ThemedSvgEngine` escolhe a variante clara/escura, gera o estado
  Disabled com opacidade 0,36 e implementa `scaledPixmap()` (dpr aplicado
  uma única vez).

## Limites de isolamento

- O gerenciador de arquivos já configurado continua como manipulador padrão de `inode/directory`.
- Não registrar nem entrar na fila de `org.freedesktop.FileManager1`.
- Não instalar autostart, ativação D-Bus genérica nem associações MIME.
- Configurações e serviço de instância única têm nomes próprios.
- Backend de desktop, alteração de papel de parede, daemon de sessão,
  automontagem e autorun não fazem parte desta aplicação.
- Nenhum `gsettings set`, modificação de applets, atalho Win+E ou
  substituição de arquivos de pacotes do sistema.
- Testes de escrita usam pastas temporárias próprias; nunca dados pessoais.

`scripts/check-isolation.py` registra/verifica metadados locais, incluindo o
proprietário do serviço FileManager1, o handler de pastas, os applets ativos,
a configuração de ícones da área de trabalho do gerenciador padrão e hashes de arquivos de associações MIME.
A baseline real fica em `.state/`, ignorada pelo Git.

## Referência observada em 2026-10-30

VM Windows, Explorer em português, `DisplayVersion=26H2`, build
`26300.9711`. É a referência específica deste projeto, não uma afirmação
sobre todos os lançamentos estáveis do Windows 11.

MCP verificado por execução de comandos e árvore UIA. Captura limpa com
`virsh screenshot`, após desaparecerem os indicadores transitórios do MCP.
Janela pedida: `(120,100)`, `1120×650`; recorte visual sem bordas invisíveis
do DWM: `(128,100)–(1232,742)`, **1104×642**.

| Região | Intervalo vertical na captura | Altura |
|---|---:|---:|
| Abas e controles da janela | 100–140 | 40 px |
| Voltar, avançar, subir, atualizar, endereço, pesquisa | 140–189 | 49 px |
| Novo, operações, Classificar, Visualizar, mais | 189–236 | 47 px |
| Barra de status | 718–742 | 24 px |

Cores amostradas dos pixels, sem estimativa por miniatura:

| Superfície | Cor |
|---|---|
| Fundo das abas inativas | `#e8e8e8` |
| Navegação | `#f8f8f8` |
| Campo de endereço | `#fdfdfd` |
| Comandos, conteúdo, lateral, status | `#ffffff` |
| Divisória horizontal | `#d6d6d6` |

A referência contém um conjunto sintético: pastas Documentos, Imagens e
Projetos; arquivos Leia-me.txt e Notas.txt. Capturas e medições brutas ficam
em `.state/reference/` e não são incorporadas como recursos da aplicação.

### Recorte da barra de endereços

A barra usa os segmentos reais do `PathBar`. Como em `d2f6a86`, se o
limite do viewport corta um ancestral, pode sobrar um fragmento visível e
clicável depois das reticências. O menu inclui esse ancestral; nenhuma
máscara remove a área clicável sem remover o widget do percurso de foco.
O teste de teclado verifica que Tab revela o segmento e Espaço navega;
isso não equivale a uma auditoria de acessibilidade com leitor de tela.

Em RTL, a camada de interface converte o deslocamento físico do viewport
para o sentido lógico da rolagem. Ela corrige a revelação do segmento ativo
depois da atualização de caminho/layout do libfm-qt, sem mudar seu backend.
Um segmento mais largo que o viewport ainda exige rolagem para ler o resto.
O menu é fechado se a posição, a área visível ou a direção usadas na
abertura ficarem obsoletas, mesmo sem mudança no valor da barra de rolagem.

## Etapas seguintes, sem promessa de paridade nesta primeira versão

1. Estrutura da janela e navegação funcional sobre os componentes upstream.
2. Lapidar sidebar, breadcrumbs, colunas, seleção, ícones e menus por
   comparação de capturas equivalentes, incluindo temas claro e escuro.
3. Páginas próprias equivalentes a Início/Este Computador, painéis de
   detalhes/visualização, opções e fluxos que fizerem sentido no Linux.
4. Acessibilidade, idiomas, testes extensivos de operações e empacotamento
   nativo. Não simular OneDrive/conta Microsoft ou letras de unidades.

Cada marco precisa compilar, abrir e ter os controles realmente exercitados.
Uma captura bonita não prova que copiar, renomear ou navegar funciona.
