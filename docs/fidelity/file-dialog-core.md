# Diálogo comum de arquivo — núcleo lógico (`explorerfdcore`) e CLI (`explorerfdcli`): regras decididas

Autor: Grekto. Lote FD-1 + FD-5 (ramo `phase8/w31-core`). Fonte do código: `pcmanfm/explorerfdcore.{h,cpp}`, `pcmanfm/explorerfdcli.{h,cpp}`; testes: `tests/filedialog/tst_fdcore.cpp`
(`fd-core`), `tests/filedialog/tst_fdcli.cpp` (`fd-cli`), `tests/test_cli.py` (`cli-boundary`).
Convenção: **MEDIDO** = visto no Windows 11 pt-BR da VM (`.state/p8/w31-ref/`, a pasta e o arquivo vêm entre parênteses) · **ESCOLHA** = regra de Linux decidida aqui
(o Windows faz outra coisa ou nada foi medido) · **INFERIDO** = dedução minha, não medida · **INCERTO** = não sei.
O núcleo só usa QtCore e **não decide nada de aparência**: devolve o *tipo* do que foi digitado (`Typed`) e, quando existe texto medido, a mensagem em `Resolved::reason`
(`QCoreApplication::translate("ExplorerFileDialog", ...)`, idioma-fonte pt-BR). Quem mostra a caixa é o rodapé (FD-2c).

## 1. Fluxo esperado pelo rodapé / pela casca

```
texto do campo ─ typedNamesForMode(texto, modo) ─> nomes
nome ─ resolveTypedWithSuffix(...)   (Salvar)   ou  resolveTyped(...)  (Abrir)   ─> Resolved
   ExistingFolder → navega (campo limpa)         Wildcard → navega até `path` e aplica `filterToApply` (filterFromWildcard) até o usuário trocar o filtro
   File → vai para o commit                      Missing*/Invalid*/TooLong/NotAllowedHere → caixa com `reason` (1ª linha da caixa = o que foi digitado, MEDIDO)
   Remote → "verificando…/não suportado"; nunca "não existe"
caminhos finais ─ commit(finalPaths, confirmações, modo, aceitar, confirmarSobrescrever, fs) ─> Result
   Accepted → devolve `paths` (na ordem de orderForReturn)       Refused → caixa com `reason`
   NeedsConfirmation / Changed → pergunta (Sim/Não, **Não** é o padrão, MEDIDO) sobre `toConfirm`, guarda `Confirmation{path, lstat no momento da pergunta}`, chama commit de novo
   Error → nada foi decidido (Fs inconclusivo / lista vazia): não aceitar
```

Ordem de retorno (**MEDIDO**, `extras`): com 3 itens selecionados o campo mostra `"apresentacao.pptx" "a.txt" "açúcar e café.txt"` (o **item com foco primeiro**, depois os outros na
ordem da lista; todos entre aspas), mas o COM devolveu `a.txt`, `açúcar e café.txt`, `apresentacao.pptx` (**ordem da lista**). Logo: `selectionFieldText(seleçãoEmOrdemDaLista, indiceDoFoco)`
monta o texto do campo; **se o usuário não editou o campo**, o rodapé chama `orderForReturn({}, seleção)` (ordem da lista); se editou, `orderForReturn(nomesDigitados, seleção)` (ordem digitada,
sem repetidos). A API congelada de `orderForReturn` não sabe se o campo foi editado: essa decisão é do chamador.

## 2. Nomes digitados

| Regra | Classe | Fonte / motivo |
|---|---|---|
| Só espaços ou vazio → `Empty` (nada acontece, sem mensagem) | MEDIDO | `round2/C`: `   ` e vazio + Enter |
| Espaços nas pontas são aparados; **só U+0020** (tab/newline são caracteres de controle → `InvalidName`) | ESCOLHA | o Windows apara espaços e pontos finais (`nome. ` → `nome`); aqui o ponto final é nome válido |
| Sem aspas: o texto inteiro é **um** nome, espaços incluídos (`a b.txt`) | MEDIDO (`açúcar e café.txt` no campo) + doc | |
| Com aspas: cada nome entre aspas, separados por espaços (`"a b.txt" "c.txt"`) | MEDIDO | `extras` |
| Aspa **dentro** de um nome: dobrada (`"a""b"` = `a"b`), como CSV | ESCOLHA | no Linux `"` é caractere válido de nome; o Windows nem permite |
| Aspas desbalanceadas, texto fora das aspas (`"a" b`, `"a"b`, `a"b`) → `ok=false` | ESCOLHA | ambíguo; o chamador mostra a caixa de nome inválido ou trata como um nome só |
| `""` (nome vazio entre aspas) é descartado | ESCOLHA | |
| Mais de 10 000 nomes → `ok=false`; `Policy::maxTypedNames` (1000) vale em `resolveTypedList` (→ `TooLong`) | ESCOLHA | contra colar texto gigante |
| **Sem seleção múltipla**, `"a.txt" "b.txt"` é **um** nome (o texto inteiro, aspas e tudo) → `Arquivo não encontrado.` | MEDIDO | `round2/C-mensagens-salvar2`; `typedNamesForMode` |
| Um só nome entre aspas (`"a.txt"`) sem seleção múltipla: as aspas somem | ESCOLHA | não medido |
| Campo com 1 item selecionado mostra o **nome puro**, sem aspas | MEDIDO | `folder-light` (campo `Pasta:` recebe só o nome) |

## 3. `resolveTyped`: o que cada texto vira

Ordem das decisões (nada toca o sistema de arquivos antes de passar por 1-6): 1 vazio → 2 caracteres hostis → 3 URL/remoto → 4 `~`/variáveis → 5 tamanho → 6 normalização + componentes + curinga
→ 7 montagem remota (`Environment::isRemoteMount`) → 8 `lstat`/`stat` com prazo.

| Entrada | Resultado | Classe | Observação |
|---|---|---|---|
| nome de pasta existente (Abrir ou Salvar) | `ExistingFolder` (navegar, o campo limpa) | MEDIDO | `Documentos` + Enter navega, sem mensagem; `Policy::folderTypedInOpenNavigates=false` → `NotAllowedHere` só em Abrir |
| link para pasta | `ExistingFolder`, `path` = o **link** (último componente nunca é resolvido) | ESCOLHA / SEGURANÇA §6.3 | a vista também mostra link-para-pasta como pasta |
| arquivo existente | `File` | MEDIDO | |
| nome que não existe, pai existe, modo `AnyFile` ou Salvar | `File` (arquivo novo) | MEDIDO (Salvar `novo-sem-ext`) | |
| nome que não existe, pai existe, `ExistingFile(s)` | `MissingFile`, texto `Arquivo não encontrado.` + `Verifique o nome do arquivo e tente novamente.` | MEDIDO | `Policy::missingFileInOpenIsAnError` |
| o **pai** não existe (ou é arquivo) | `MissingFolder`, `O caminho não existe.` + `Verifique o caminho e tente novamente.` | MEDIDO | `naoexiste\sub`; no Salvar também (`x\y.txt`) |
| nome de pasta com `/` no fim que não é pasta | `MissingFolder` | ESCOLHA | |
| `*` ou `?` no último componente | `Wildcard`: `path` = pasta onde aplicar, `filterToApply` = o padrão | MEDIDO | `a?b`, `a*b`, `*.txt` filtram a lista, sem mensagem; **o filtro persiste ao navegar** (`*.log` + Enter, depois entrar em `Imagens`: `Nenhum item corresponde à pesquisa.`): é estado da vista (FD-2b), o núcleo só entrega `filterFromWildcard` |
| `pasta/*.md`, `/abs/*.md` | `Wildcard` com `path` = `pasta` | ESCOLHA | navega e filtra; pasta inexistente → `MissingFolder` |
| curinga numa pasta do caminho (`*/x`) | `InvalidName` | ESCOLHA | |
| curinga em «Selecionar pasta» | `NotAllowedHere` | ESCOLHA | não medido |
| `Policy::allowWildcards=false` | `*` e `?` são caracteres normais | ESCOLHA | |
| relativo (`a.txt`, `sub/x`) | relativo à pasta atual | MEDIDO (`Imagens` navega) | pasta atual vazia/relativa → `NotAllowedHere` |
| `..` e `.` | normalização **léxica** (`link/..` é o pai do *link*) | ESCOLHA | é o que a trilha mostra; nunca acima de `/` |
| `~` e `~/x` | pasta pessoal (`Environment::homeDir`, senão `QDir::homePath()`) | ESCOLHA | `~usuario` **não** é expandido (fica nome relativo) — §6.8 |
| `$VAR`, `${VAR}`, `%VAR%` | só com `Policy::expandEnvVars=true` (padrão **false**); variável não definida fica literal; valor com caractere de controle → `InvalidName` | ESCOLHA | §6.8; `%VAR%` existe porque o Windows (`%USERPROFILE%`) o usa |
| `file:///x`, `file://localhost/x` | caminho local (decodificado; `%00` → `InvalidName`) | ESCOLHA | |
| `file://outro/x`, `sftp://…`, `smb://…`, `https://…`, `trash:///…`, `//host/x` | `Remote` (fase 1: não suportado, **nada é consultado**) | ESCOLHA | decisão do coordenador: sem remotos; UNC do Windows (`\\srv\x`) **não** é reconhecido: é um nome com barras invertidas |
| caminho dentro de montagem remota (`Environment::isRemoteMount`) | `Remote` sem nenhuma chamada ao sistema | SEGURANÇA §6.5 | o Windows travou 4–5,5 s no UNC (MEDIDO, `round2/C-mensagens-salvar2`); aqui nunca trava |
| `Fs` inconclusivo (estouro de prazo, erro de E/S) | `Remote` («Não foi possível verificar este local a tempo.») | SEGURANÇA §6.5 | **nunca** `MissingFile` |
| FIFO, soquete, dispositivo (também por link) | `NotAllowedHere` | SEGURANÇA | abrir um FIFO bloqueia quem lê; escrever num dispositivo é perigoso |
| link quebrado | Abrir: `MissingFile`; Salvar: `NotAllowedHere` | SEGURANÇA | gravar *através* de um link quebrado cria o alvo em outro lugar |
| arquivo onde se quer pasta (modo pasta) | `NotAllowedHere` («Selecione uma pasta, não um arquivo.») | ESCOLHA | |
| pasta inexistente no modo pasta | `MissingFolder` | ESCOLHA | não medido |
| `Nome` em modo pasta que é pasta existente | `ExistingFolder`; o rodapé **aceita** (é a resposta) | INFERIDO | |

### 3.1 Nomes: o Windows recusa, o Linux aceita (e o que fizemos)

| Texto | Windows (MEDIDO, `round2/C`) | Aqui (Linux) |
|---|---|---|
| `a<b`, `a>b`, `a"b`, `a\|b` | `O nome do arquivo não é válido.` | **válidos** (`File`) |
| `a:b` | `Unidade a: não existe.` | **válido** |
| `a?b`, `a*b` | filtra a lista | **filtra a lista** (igual; `*` e `?` são curingas, não dá para criar nome com eles pelo campo) |
| `CON`, `prn` (reservados) | `Este nome de arquivo está reservado…` | **válidos** |
| `...` | `O nome do arquivo não é válido.` | **válido** |
| `nome. ` (ponto/espaço no fim) | aceito, aparado para `nome` | espaços aparados; o **ponto fica** (`nome.` é um nome) |
| `a/b.txt` | `O nome do arquivo não é válido.` | é o **caminho** `a/b.txt` (pasta `a` + arquivo): `MissingFolder` se `a` não existe |
| `x\y.txt` | `O caminho não existe.` | **um nome** com barra invertida (válido) |
| 256 × `a` + `.txt` | `A sintaxe do nome do arquivo, do nome do diretório ou do rótulo do volume está incorreta.` | `TooLong` com o **mesmo texto**; o limite é **255 BYTES UTF-8 por componente** (não 255 caracteres) e `Policy::maxPathBytes` = 4096 no total |
| `RELATORIO.TXT` e existe `relatorio.txt` | `Confirmar Salvar como`… com o nome **existente em minúsculas** | **outro arquivo**: nenhuma pergunta, cria `RELATORIO.TXT`. Em sistema de arquivos que ignora maiúsculas (vfat, exfat, ntfs, ext4 casefold) o `lstat` acha o mesmo arquivo e a pergunta aparece com o nome **digitado** (o nome real exigiria listar a pasta: INFERIDO, não feito) |
| caractere de controle (NUL, `\n`, tab, DEL, C1), separadores de linha/parágrafo U+2028/9, bidi (U+202A-E, U+2066-9, U+200E/F, U+061C), U+200B, U+FEFF, outros de formato, substituto solto | não medido | `InvalidName` com `O nome do arquivo não é válido.`; **ZWNJ/ZWJ (U+200C/D) são aceitos** (emoji, persa); mesma regra do `explorerSafeText` |
| `.` e `..` como nome de arquivo novo | — | nunca chegam (a normalização os resolve); `validComponent` os recusa |

## 4. Extensão padrão (`withDefaultSuffix`, `resolveTypedWithSuffix`)

MEDIDO (`save-light`, `round2/C`; filtro `Documentos de Texto (*.txt)`, extensão padrão `txt`):
- `novo-sem-ext` + Enter → `novo-sem-ext.txt`; `CON` → `CON.txt` (aceito); `con.txt` fica `con.txt`; `...` → `....txt` (concatenação pura, 3 pontos + `.txt`).

Regra implementada: **só acrescenta quando o último componente não tem extensão** — extensão = o que vem depois do último ponto e não é vazio. Logo: `a` → `a.txt`; `...` → `....txt` (MEDIDO);
`nome.` → `nome..txt` (INFERIDO: mesma concatenação do `...`); `a.md` fica `a.md` (INFERIDO: regra conhecida do Windows, **não medida** nesta VM); `.bashrc` fica (ESCOLHA: extensão `bashrc`);
`a.d/b` → `a.d/b.txt` (ponto de pasta não conta); `x/` (pasta) não muda. Não medido: efeito de «Todos os arquivos (\*.\*)» e da troca do filtro «Tipo:» sobre a extensão (**INCERTO**;
o parâmetro `NameFilter* current` existe na API congelada e **não tem efeito**). Sufixo com `/`, controle ou bidi é ignorado (SEGURANÇA). Um ponto inicial é descartado (`.txt` = `txt`).
Pasta existente **navega** e não vira `Documentos.txt` (MEDIDO); se `nome` + sufixo é uma **pasta** existente → `NotAllowedHere`; o nome pode estourar 255 bytes com o sufixo → `TooLong`.

## 5. Sobrescrever e `commit`

| Situação | `overwritePolicy` | Classe |
|---|---|---|
| não existe | `No` | |
| arquivo comum | `AskUser` (Sim/Não, **Não** padrão e com foco, Enter = Não; título `Confirmar Salvar como`; texto `X já existe.` / `Deseja substituí-lo?`) | MEDIDO |
| arquivo **somente leitura** | `AskUser` (mesma pergunta, nenhum aviso extra) | MEDIDO (`somente-leitura.txt`) — no Linux o chamador pode falhar ao gravar; a gravação é dele |
| link para arquivo comum | `AskUser` | ESCOLHA |
| pasta, link para pasta, FIFO, soquete, dispositivo, link quebrado, link para FIFO | `Refuse` (mesmo com a confirmação desligada) | SEGURANÇA |
| `Fs` inconclusivo | `Refuse` | SEGURANÇA |
| confirmação desligada (`DontConfirmOverwrite`) | arquivo comum → `No` | |

`commit` (o passo final, SEGURANÇA §6.2): relê `lstat` de **cada** caminho no último instante; no Salvar, um arquivo que existe e exige pergunta só passa se houver uma `Confirmation` desse caminho
cuja identidade **(dev, ino, mtime em ns, tipo)** ainda é igual (`sameIdentity`); senão devolve `Changed` (mudou depois do Sim: pergunta de novo) ou `NeedsConfirmation`. `Refused` se algo for pasta/
dispositivo/FIFO (e no Abrir se o arquivo sumiu, é pasta, FIFO ou link quebrado; no modo pasta se não é pasta). `Error` com `Fs` inconclusivo ou lista vazia ou caminho não absoluto. Um caminho ruim recusa
**tudo** (nada parcial). O diálogo **não abre nem cria** o arquivo: entre o `commit` e a gravação ainda há uma janela (documentada; quem grava usa `O_EXCL`/rename atômico).

## 6. Sistema de arquivos real (`Fs::real()`)

`statx(AT_SYMLINK_NOFOLLOW)` num `pthread` desanexado com prazo (padrão 1500 ms, `setRealFsTimeoutMs`); estourou → `inconclusive` / `Listing::timedOut`, o caller **nunca** espera o travamento.
Caminho em montagem remota (`Environment::isRemoteMount`) nem cria thread. `ENOENT/ENOTDIR/EACCES/ELOOP/ENAMETOOLONG/EPERM/EINVAL` = «não está lá» (resposta); outros erros (`EIO`, `ESTALE`,
`ETIMEDOUT`…) = inconclusivo. `FileFacts::targetType/danglingLink` (acréscimo ao L0) dizem para onde o link aponta. `readable/writable` por `access()` (uid real; INCERTO com ACL/capabilities).

## 7. CLI `explorerqt --file-dialog`

Contrato: `explorerqt --file-dialog open|open-multiple|save|folder [--title T] [--dir D] [--name N] [--filter F] [--selected-filter F] [--default-suffix S] [--no-confirm-overwrite]
[--hide-filter-details] [--accept-label L] [--parent-xid N] [--remember-key K] [--multiple] [--print0|--json] [--help]`; `--opt=valor` também vale; o valor de `--opt valor` é **sempre** o próximo argumento (mesmo se começar com `-`).
Saída: um caminho por linha; `--print0`: separados por NUL; `--json`: `{"accepted":true,"files":[...],"filter":"..."}` (cancelado: `{"accepted":false,"files":[],"filter":""}`).
**Código de saída: 0 escolheu · 1 cancelou · 2 erro de uso.** Um caminho com `\n`/`\r` no modo de linhas não é representável: nada em stdout, mensagem em stderr, código 2 (use `--print0`/`--json`).
Limites: 64 argumentos; `--title` 1024 e `--selected-filter` 1024 caracteres; `--accept-label` 128; `--default-suffix` 32 (sem `/` nem controle); `--dir`/`--name` 4096 bytes; `--filter` 16384 bytes;
`--parent-xid` 1..4294967295 (decimal ou `0x…`). Recusa: opção repetida, opção desconhecida, opção sem valor, valor em opção sem valor (`--json=1`), `--` solto, palavra solta depois do modo,
`--json` com `--print0`, `--multiple` fora de `open`. Sem modo: erro de uso. Opções que não fazem sentido no modo (`--default-suffix` fora de `save`) são **ignoradas** (adaptadores mandam o mesmo pedido para
todos os modos).
Sem efeitos colaterais: sai em `main()` **antes** de `PCManFM::Application` (não registra o serviço D-Bus, não repassa à instância primária, não grava histórico, recentes ou favoritos; do perfil só LÊ
`settings.conf`);
`rememberLastFolderPerCaller=false`. **Única escrita: a memória da janela, só com `--remember-key K`** (K: letras, dígitos e `-_.{}:`, 1..80, não começa com `-` nem `.`; senão erro de uso, código 2):
`Environment::storageDir` aponta para a pasta do perfil (`--profile NAME`, padrão `default`) e `file-dialog-windows.json` guarda, por chave, tamanho/posição, largura do painel e larguras das colunas
arrastadas (§1.2 de `file-dialog-compare.md`); sem a opção, `storageDir` fica vazio e nada é lembrado. A pasta NUNCA é criada pelo CLI. Erro de uso é detectado **antes** de criar qualquer objeto Qt (não abre display).
Idioma: `EXPLORERQT_LANG`, senão o idioma salvo em `[UI] Language` do `settings.conf` do perfil padrão ou do `--profile` (leitura apenas: nada é criado nem gravado), senão o locale do sistema (C/POSIX ou sem catálogo = inglês); `pt*` usa o idioma-fonte. Vale para `explorerqt --file-dialog` (o backend de portal chama o CLI).
Testes sem GUI: `setDialogRunnerForTesting` (C++) e, só com `EXPLORER_TEST_HOOKS`, `EXPLORERQT_FD_TEST_SCRIPT` / `EXPLORERQT_FD_TEST_DUMP` (processo real, `tests/test_cli.py`).
