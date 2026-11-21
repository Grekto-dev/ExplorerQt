# Opções de Pasta — lacunas conhecidas

- **"Abrir pastas em nova janela"** só vale para a ativação de um item de pasta na lista (clique/Enter/duplo clique).
  O item **Abrir** do menu de contexto, a barra de endereço, a lateral e **Abrir em nova aba** não seguem a opção
  (a decisão do menu de contexto vem do caminho legado do libfm-qt, fora da posse desta janela). O tooltip do botão diz isso.
- Se a gravação falhar (config não gravável), as escolhas já valem na sessão, mas a janela continua "suja":
  mostra o erro, Aplicar segue habilitado e OK não fecha até a gravação funcionar. Cancelar não desfaz o que já está em memória.
- `Application::updateDesktopsFromSettings(false)` é chamado ao mudar miniaturas/clique (mesmo gancho da ação legada),
  mas nesta versão é um stub sem desktop manager.
