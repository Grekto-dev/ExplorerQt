# Medições do Windows 11 (VM) - consolidado das 5 pastas de `w11-ref`

Origem: o agente `w11v-measure` mediu na VM Windows 11 pt-BR (tela 1440x900, DPI 96 = 100 %) em 2026-11-26 20:38-20:54 e caiu por limite de requisições (429) antes de consolidar. Esta página resume o que as capturas sustentam (pixels com PIL + leitura visual das imagens), sem religar a VM. Detalhes, hashes e ações por arquivo: `.state/p8/w11-ref/<pasta>/{MANIFEST,RESUMO}.md` e `.state/p8/w11-ref/vm/RESIDUO-NA-VM.md` (arquivos de `.state` ficam fora do git). Convenção: **NÃO MEDIDO** = não há captura; **INCONCLUSIVO** = há captura, mas ela não decide.

## 1. Erro ao abrir pasta sem acesso (texto EXATO)

Cenário: usuário administrador, ACL com DENY de leitura, Explorer escuro; duplo clique na pasta ou caminho + Enter na barra de endereço (mesmo diálogo nos dois casos).

| Parte | Medido |
|---|---|
| Título da janela | `semacesso` (só o nome da pasta) |
| Instrução principal (azul #003399, ~12 pt) | `No momento, você não tem permissão para acessar esta pasta.` |
| Texto (preto, ~9 pt) | `Clique em Continuar para obter acesso permanente a esta pasta.` |
| Botões | `Continuar` (padrão, ícone de escudo UAC, borda 1 px #0078D4) e `Cancelar` |
| Quadro | 352x185 px em (536,299), raio 8 px; barra de título 30 px; corpo #FFFFFF y 31..142; separador #DFDFDF; rodapé #F0F0F0 40 px; botões 87x21 (Continuar x 158..244, Cancelar x 253..339, y 153..173, vão 8 px, fundo #FDFDFD, borda Cancelar #D0D0D0); ícone de aviso 28x28 em (13,43); texto a x=60 |
| Esc | fecha o diálogo; a janela fica na pasta de origem (breadcrumb `f1`), item continua selecionado, sem modo de edição |
| Barra de endereço | caminho digitado + Enter => mesmo diálogo; durante a abertura: Atualizar vira «X» e a aba mostra spinner |

**O texto inferido no app NÃO bate**: `tabpage.cpp` (caso `G_IO_ERROR_PERMISSION_DENIED`) usa título «Local não disponível» e corpo «%1 não está acessível.\nAcesso negado.». O texto real é o da tabela. Ressalvas: é a variante de usuário **administrador** («Continuar» pede elevação); outras variantes (usuário padrão, rede, caminho inexistente) NÃO MEDIDO; ação de «Continuar» NÃO MEDIDO (sem equivalente imediato no Linux - decisão de produto pendente); Enter, X, atraso do diálogo e tema claro NÃO MEDIDO.

## 2. Tooltips de item (Detalhes)

| Item | Linhas (ordem) |
|---|---|
| Pasta com conteúdo | `Data da criação: 26/11/2026 20:42` / `Tamanho: 18,4 KB` / `Pastas: alfa, beta, gama` / `Arquivos: arquivo1.txt, arquivo2.txt, arquivo3.txt, ...` |
| Pasta vazia | `Data da criação: 26/11/2026 20:42` / `Pasta vazia` |
| Arquivo (.bin) | `Tipo: Arquivo BIN` / `Tamanho: 5,00 MB` / `Data de modificação: 26/11/2026 20:42` |
| Texto (.txt) | `Tipo: Documento de Texto` / `Tamanho: 11 bytes` / `Data de modificação: 26/11/2026 20:42` |
| Imagem (.png) | `Tipo de item: Arquivo PNG` / `Dimensões: 640 x 480` / `Tamanho: 4,34 KB` (sem linha de data) |

| Propriedade | Claro | Escuro |
|---|---|---|
| Fundo / borda 1 px / texto | #F9F9F9 / #E5E5E5 / #575757 | #2B2B2B / #767676 / #FFFFFF |
| Cantos | raio ≈ 3 px | retos |
| Sombra (só direita e embaixo) | 5 px (#8E8E8E -> #FCFCFC) | 4 px (#0E0E0E -> #181818) |
| Posição | (x do ponteiro, y do ponteiro + 18) | idem |
| Tamanho | altura = 15·N + 5 (N linhas); folder 279x65, vazia 188x35, imagem 155x50, grande/texto 216x50 | idem |
| Fonte | Segoe UI 9 pt (inferida; passo de linha 15 px) | idem |
| Atraso | entre 0,80 s e 1,05 s (±0,25 s, medido no escuro); fade-in < 250 ms | claro: NÃO MEDIDO |

Tamanho com 3 algarismos significativos (`18,4 KB`, `4,34 KB`, `5,00 MB`, `11 bytes`); data `dd/MM/aaaa HH:mm`. Uma série de 10 quadros (2,34 s) NÃO mostrou tooltip: INCONCLUSIVO (hover «frio»).

## 3. Caixas de seleção (opção ligada)

| | Detalhes | Ícones médios |
|---|---|---|
| Caixa | 13x13, borda 1 px #626262, raio ≈ 3 px; preenchimento #F3F3F3 (hover), #EAEAEA (ponteiro sobre ela), #005FB8 + visto branco (marcada; #196EBF com ponteiro sobre) - mesmos valores nos 2 temas | idem |
| Posição | linha: (+4,+6) do destaque 598x24; cabeçalho: 13x13 em (192,142) SEMPRE visível | (+4,+2) do canto da placa |
| Quando aparece | hover da linha ou marcada | hover da placa ou marcada |
| Destaque | hover #E5F3FF / #4D4D4D; selecionado #CCE8FF + contorno 1 px #000000 / #505050 + contorno #C3C3C3; linhas a cada 28 px (altura 24), raio ≈ 3 px | placa 74x68 (1 linha) / 74x83 (2 linhas); grade 78x84 |

NÃO MEDIDO: estado pressionado, foco por teclado, indeterminado, cabeçalho marcado, DPI != 96.

## 4. Placa de hover (Ícones médios, claro, sem caixa)

Placa #E5F3FF, **74x68 (rótulo de 1 linha) / 74x83 (2 linhas; +15 px por linha)**, raio ≈ 3 px, sem contorno/sombra. **Sem fade**: 149 quadros (dt médio 27 ms) mostram um único degrau de cor ao entrar e ao sair (< ~30 ms). Atraso absoluto após o ponteiro chegar: NÃO MEDIDO.

## 5. Exclusão («Excluir Pasta» e «Excluindo»)

| Parte | Medido |
|---|---|
| Confirmação | título `Excluir Pasta`; `Tem certeza de que deseja excluir a pasta permanentemente?`; nome `bigdel` + `Data da criação: 26/11/2026 20:51`; botões `Sim` (padrão, S sublinhado) e `Não`; 482x182 |
| Progresso (recolhido) | título `N% concluído`; linha 1 `Excluindo 30.021 itens de ` + link `f4`; status `N% concluído`; Pausar (⏸), Cancelar (✕), barra 395x15 (borda #575757, trilha #383838, fill #60CDFF), `Mais detalhes`; quadro 449x165 em (496,152), corpo #2C2C2C, raio 8 px |
| Expandido | quadro 449x287; gráfico 395x80 (grade #30383C, curva #60CDFF, área percorrida #3C5C6B, linha branca de velocidade, rótulo `Velocidade: 1.047 itens/s`); linhas `Nome:  f1127.dat` / `Tempo restante:  Calculando...` (depois `Cerca de 5 segundos`) / `Itens restantes:  27.017 (26,3 KB)`; botão `Menos detalhes` |
| Pausado | título e status `Pausado - 91% concluído`; botão vira ▶ (tooltip `Retomar a operação`); gráfico amarelo (#FCE100, área #4B4725, grade #595322); sem rótulo de velocidade. Retomar: tooltip `Pausar a operação` |
| Atraso do diálogo | entre 1,11 s e 1,40 s após confirmar (30 000 arquivos) |

NÃO MEDIDO: Cancelar/Esc/Enter no progresso, tema claro, singular/outros textos de tempo, estado pausado recolhido, tooltip de Cancelar.

## 6. Lacunas gerais
Itens 6 (menus), 7 (arquivo em uso/duplicado) e 8 (DPI) da lista original NÃO foram medidos por `w11v-measure`. Resíduo na VM e comandos de conferência/limpeza: `.state/p8/w11-ref/vm/RESIDUO-NA-VM.md`. Os 30 000 arquivos já tinham sido apagados pelo próprio agente; a pasta de fixtures e a tarefa agendada foram removidas por uma sessão posterior (2026-11-27 10:11).
