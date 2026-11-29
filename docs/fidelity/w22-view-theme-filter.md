# Wave 22 — modo de exibição persistente, tema, Filtro da Início

## 1. Modo de exibição (e classificação) persistente
- `pcmanfm/explorerfolderviews.*`: `<perfil>/folder-views.json` (QSaveFile = atômico, 0600, gravado NA HORA a cada escolha; no máximo 4000 pastas, as mais antigas saem primeiro). Chave = caminho (nativo ou URI) como texto: nada toca disco/rede além do próprio arquivo. Guarda o id Explorer (`xl l m s list details`; `tiles content` em Este Computador, chave `computer:///`), a coluna e a ordem da classificação.
- `[FolderView] ExplorerMode` em `settings.conf` = última escolha = padrão das pastas sem escolha própria (gravado junto, `Settings::save()`); `[FolderView] RememberViews` (padrão ligado) = “Lembrar as configurações de exibição de cada pasta” (Opções de Pasta > Modo de Exibição). Desligado: nada por pasta; o padrão global continua seguindo a última escolha.
- “Aplicar às Pastas” / “Redefinir Pastas” (Opções de Pasta) esquecem tudo o que foi lembrado por pasta; Redefinir também limpa `ExplorerMode`.
- Início não tem modos de exibição (nada a lembrar). Pastas “personalizadas” do libfm (`dir-settings.conf`) continuam como eram; o armazém novo tem prioridade para modo e classificação.
- Testes: `tests/content/tst_viewpersist.cpp` (`W22_MUTATE_NOWRITE=1` desliga a gravação: falha).

## 2. Tema: `[Appearance] Theme = system|light|dark`
- Preferências > Exibição > Tema (`themeMode`): “Usar configuração do sistema” / “Claro” / “Escuro”; vale na hora (sem OK) e é gravado na hora. `pcmanfm/explorertheme.*`: Claro/Escuro = `QStyleHints::setColorScheme` + a paleta de `ExplorerDialogSkin::paletteFor(dark)` no aplicativo (o que todas as janelas leem em `ExplorerAnimation::darkMode`); Sistema = `setColorScheme(Unknown)` + `QApplication::setPalette(QPalette())`: o Qt volta a mandar (acompanha o desktop em tempo real, como antes da preferência). `Application` aplica o valor guardado antes de qualquer janela.
- Correção encontrada pelo teste: a lista de arquivos mantinha a tinta antiga depois de uma troca ao vivo (`setStyleSheet` restaura a paleta salva): `explorerApplyContentTheme` aplica a folha antes da paleta e `View` reconfere um turno depois.
- Testes: `tests/content/tst_themepref.cpp`.

## 3. Início > Filtro (medido na VM: `.state/p8/w22-ref/filtro/RESUMO.md`)
- `pcmanfm/explorerhomefilter.*`: botão (placa 59 px + texto, funil contorno / cheio em destaque, texto “Filtro” ou o nome do tipo, chevron) e popup (224x230, 7 linhas de 32 px, bolinha 6x6, placa de hover inset 4); só aparece na Início, depois de Visualizar. O funil é desenhado no código (nem o Fluent nem o set do Windows têm um funil; o papel `filter` do Fluent são três barras).
- Filtra por TIPO (extensão) as três pílulas; com filtro ativo o grupo “Acesso rápido” some e as pílulas sobem para y=12 (viewport). O estado é da página: sair e voltar, ou nova aba, começa sem filtro, em Recentes.
- Testes: `tests/home/tst_homefilter.cpp` (pixels claro/escuro, DPR 1/1.5/2).
